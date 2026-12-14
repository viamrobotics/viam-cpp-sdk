#define BOOST_TEST_MODULE test module test_module
#include <viam/sdk/module/service.hpp>

#include <pthread.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <boost/test/included/unit_test.hpp>
#include <grpcpp/create_channel.h>
#include <grpcpp/security/credentials.h>

#include <viam/api/module/v1/module.grpc.pb.h>
#include <viam/api/module/v1/module.pb.h>

#include <viam/sdk/components/motor.hpp>
#include <viam/sdk/components/sensor.hpp>
#include <viam/sdk/config/resource.hpp>
#include <viam/sdk/registry/registry.hpp>
#include <viam/sdk/rpc/server.hpp>
#include <viam/sdk/services/framesystem.hpp>
#include <viam/sdk/tests/mocks/mock_motor.hpp>
#include <viam/sdk/tests/mocks/mock_multi_resource.hpp>
#include <viam/sdk/tests/mocks/mock_robot.hpp>
#include <viam/sdk/tests/test_utils.hpp>

namespace viam {
namespace sdktests {
namespace module {

using namespace viam::sdk;

// A sensor that remembers the dependencies every instance was constructed with, so a test can
// see exactly what ModuleService handed to the model constructor.
class DepsSensor : public Sensor {
   public:
    DepsSensor(Dependencies deps, const ResourceConfig& cfg) : Sensor(cfg) {
        const std::lock_guard<std::mutex> lock(lock_());
        constructed_().push_back(std::move(deps));
        live_().push_back(this);
        ctor_log_channels_().push_back(log_detail::logger_access::logger(*this).channel());
    }

    ~DepsSensor() override {
        const std::lock_guard<std::mutex> lock(lock_());
        auto& live = live_();
        live.erase(std::remove(live.begin(), live.end(), this), live.end());
    }

    static std::vector<Dependencies> constructed() {
        const std::lock_guard<std::mutex> lock(lock_());
        return constructed_();
    }

    // Log channel as seen from inside each constructor, in construction order.
    static std::vector<std::string> ctor_log_channels() {
        const std::lock_guard<std::mutex> lock(lock_());
        return ctor_log_channels_();
    }

    // Log channels of every instance still alive, so a test can see what ModuleService named them.
    static std::vector<std::string> live_log_channels() {
        const std::lock_guard<std::mutex> lock(lock_());
        std::vector<std::string> channels;
        for (const DepsSensor* s : live_()) {
            channels.push_back(log_detail::logger_access::logger(*s).channel());
        }
        return channels;
    }

    ProtoStruct do_command(const ProtoStruct& command) override {
        return command;
    }
    ProtoStruct get_status() override {
        return {};
    }
    std::vector<GeometryConfig> get_geometries(const ProtoStruct&) override {
        return {};
    }
    ProtoStruct get_readings(const ProtoStruct&) override {
        return {};
    }

   private:
    static std::mutex& lock_() {
        static std::mutex lock;
        return lock;
    }
    static std::vector<Dependencies>& constructed_() {
        static std::vector<Dependencies> constructed;
        return constructed;
    }
    static std::vector<DepsSensor*>& live_() {
        static std::vector<DepsSensor*> live;
        return live;
    }
    static std::vector<std::string>& ctor_log_channels_() {
        static std::vector<std::string> channels;
        return channels;
    }
};

// Runs ModuleService::serve on its own thread and stops it again on destruction, so a failed
// assertion in the test body unwinds through here instead of terminating on a joinable thread.
class ServeThread {
   public:
    explicit ServeThread(ModuleService& module) : thread_([&module] { module.serve(); }) {}

    ~ServeThread() {
        // serve blocks in sigwait for SIGTERM, so aim the signal at that thread alone: the parent
        // server's grpc threads were created before ModuleService blocked SIGTERM and a process
        // wide signal could land on one of them and kill the test.
        pthread_kill(thread_.native_handle(), SIGTERM);
        thread_.join();
    }

   private:
    std::thread thread_;
};

// Dials the module socket and sends Ready, waiting for the module to start listening.
std::unique_ptr<viam::module::v1::ModuleService::Stub> connect_and_ready(
    const std::string& module_sock, const std::string& parent_sock = {}) {
    auto stub = viam::module::v1::ModuleService::NewStub(
        grpc::CreateChannel("unix:" + module_sock, grpc::InsecureChannelCredentials()));

    grpc::ClientContext ctx;
    ctx.set_wait_for_ready(true);
    ctx.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(30));

    viam::module::v1::ReadyRequest request;
    request.set_raw_parent_address(parent_sock);

    viam::module::v1::ReadyResponse response;

    const auto status = stub->Ready(&ctx, request, &response);

    BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
    BOOST_CHECK(response.ready());

    return stub;
}

// Stands up a MockRobotService as the parent on one unix socket and a ModuleService on another,
// then drives the module over gRPC the way viam-server does: Ready first, then whatever the test
// case sends through the module stub it is handed.
template <typename F>
void module_to_mock_parent_pipeline(const std::vector<API>& apis,
                                    const Model& model,
                                    F&& test_case) {
    char dir_template[] = "/tmp/viam_cpp_sdk_test_module_XXXXXX";
    BOOST_REQUIRE(mkdtemp(dir_template));
    const std::string dir(dir_template);
    const std::string parent_sock = dir + "/parent.sock";
    const std::string module_sock = dir + "/module.sock";

    const scope_exit cleanup([&] {
        unlink(parent_sock.c_str());
        unlink(module_sock.c_str());
        rmdir(dir.c_str());
    });

    // the mock parent only reports resources whose model is registered, like test_robot does
    const Model motor_model("fake", "fake", "mock_motor");
    if (!Registry::get().lookup_model(API::get<Motor>(), motor_model)) {
        Registry::get().register_model(std::make_shared<ModelRegistration>(
            API::get<Motor>(), motor_model, [](Dependencies, ResourceConfig) {
                return motor::MockMotor::get_mock_motor();
            }));
    }

    auto rm = std::make_shared<ResourceManager>();
    rm->add({API::get<Motor>(), "", "mock_motor"}, motor::MockMotor::get_mock_motor());
    auto parent_server = std::make_shared<sdk::Server>();
    robot::MockRobotService parent(rm, *parent_server);
    parent_server->add_listening_port("unix:" + parent_sock);
    parent_server->start();

    {
        ModuleService module(module_sock);
        for (const API& api : apis) {
            module.add_model_from_registry(api, model);
        }
        // ModuleService blocked SIGTERM on this thread when it was constructed and the serving
        // thread inherits that mask, which is what lets serve pick the signal up with sigwait.
        ServeThread serving(module);

        const auto stub = connect_and_ready(module_sock, parent_sock);
        std::forward<F>(test_case)(*stub, parent);
    }

    parent_server->shutdown();
}

template <typename F>
void module_to_mock_parent_pipeline(const Model& model, F&& test_case) {
    module_to_mock_parent_pipeline({API::get<Sensor>()}, model, std::forward<F>(test_case));
}

grpc::Status add_resource(viam::module::v1::ModuleService::StubInterface& stub,
                          const ResourceConfig& cfg) {
    grpc::ClientContext ctx;
    viam::module::v1::AddResourceRequest request;
    *request.mutable_config() = to_proto(cfg);
    viam::module::v1::AddResourceResponse response;
    return stub.AddResource(&ctx, request, &response);
}

grpc::Status remove_resource(viam::module::v1::ModuleService::StubInterface& stub,
                             const Name& name) {
    grpc::ClientContext ctx;
    viam::module::v1::RemoveResourceRequest request;
    request.set_name(name.to_string());
    viam::module::v1::RemoveResourceResponse response;
    return stub.RemoveResource(&ctx, request, &response);
}

BOOST_AUTO_TEST_CASE(test_framesystem_seeded_into_dependencies) {
    Model model("viam", "test", "deps_sensor");
    Registry::get().register_model(std::make_shared<ModelRegistration>(
        API::get<Sensor>(), model, [](Dependencies deps, ResourceConfig cfg) {
            return std::make_shared<DepsSensor>(std::move(deps), cfg);
        }));

    module_to_mock_parent_pipeline(
        model, [&](viam::module::v1::ModuleService::StubInterface& stub, robot::MockRobotService&) {
            ResourceConfig cfg("sensor", "deps_sensor", "rdk", {}, "rdk:component:sensor", model);
            const Name motor_name = Name::from_string("rdk:component:motor/mock_motor");

            auto check_deps = [&](const Dependencies& deps) {
                // the frame system rides along with the one dependency viam-server actually sent
                BOOST_REQUIRE_EQUAL(deps.size(), 2);
                BOOST_CHECK(deps.find(motor_name) != deps.end());

                auto fs = deps.find(FrameSystem::public_name());
                BOOST_REQUIRE(fs != deps.end());
                auto frame_system = std::dynamic_pointer_cast<FrameSystem>(fs->second);
                BOOST_REQUIRE(frame_system);

                // and it is wired to the parent, not a placeholder
                BOOST_CHECK_EQUAL(frame_system->get_pose("mock_motor"),
                                  robot::mock_get_pose_response("world"));
            };

            {
                grpc::ClientContext ctx;
                viam::module::v1::AddResourceRequest request;
                *request.mutable_config() = to_proto(cfg);
                request.add_dependencies(motor_name.to_string());
                viam::module::v1::AddResourceResponse response;
                const auto status = stub.AddResource(&ctx, request, &response);
                BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            }

            auto constructed = DepsSensor::constructed();
            BOOST_REQUIRE_EQUAL(constructed.size(), 1);
            check_deps(constructed.back());

            {
                grpc::ClientContext ctx;
                viam::module::v1::RemoveResourceRequest request;
                request.set_name(cfg.resource_name().to_string());
                viam::module::v1::RemoveResourceResponse response;
                const auto status = stub.RemoveResource(&ctx, request, &response);
                BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            }
            {
                grpc::ClientContext ctx;
                viam::module::v1::AddResourceRequest request;
                *request.mutable_config() = to_proto(cfg);
                request.add_dependencies(motor_name.to_string());
                viam::module::v1::AddResourceResponse response;
                const auto status = stub.AddResource(&ctx, request, &response);
                BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            }

            constructed = DepsSensor::constructed();
            BOOST_REQUIRE_EQUAL(constructed.size(), 2);
            check_deps(constructed.back());
        });
}

BOOST_AUTO_TEST_CASE(test_resource_log_channel) {
    Model model("viam", "test", "log_channel_sensor");
    Registry::get().register_model(std::make_shared<ModelRegistration>(
        API::get<Sensor>(), model, [](Dependencies deps, ResourceConfig cfg) {
            return std::make_shared<DepsSensor>(std::move(deps), cfg);
        }));

    module_to_mock_parent_pipeline(
        model, [&](viam::module::v1::ModuleService::StubInterface& stub, robot::MockRobotService&) {
            ResourceConfig cfg("sensor", "sensor-1", "rdk", {}, "rdk:component:sensor", model);

            // RDK names modular resource loggers <module>.<rdk:type:subtype/name>; the module
            // name defaults because VIAM_MODULE_NAME is unset under test.
            const std::string expected =
                std::string(default_module_name()) + ".rdk:component:sensor/sensor-1";

            // Sensor(cfg) names the channel before the derived ctor body runs, and the name
            // survives ModuleService's own post-construction naming.
            const std::size_t already_built = DepsSensor::ctor_log_channels().size();
            auto check_channel = [&](std::size_t constructed) {
                const auto in_ctor = DepsSensor::ctor_log_channels();
                BOOST_REQUIRE_EQUAL(in_ctor.size(), already_built + constructed);
                BOOST_CHECK_EQUAL(in_ctor.back(), expected);

                const auto live = DepsSensor::live_log_channels();
                BOOST_REQUIRE_EQUAL(live.size(), 1);
                BOOST_CHECK_EQUAL(live.front(), expected);
            };

            {
                grpc::ClientContext ctx;
                viam::module::v1::AddResourceRequest request;
                *request.mutable_config() = to_proto(cfg);
                viam::module::v1::AddResourceResponse response;
                const auto status = stub.AddResource(&ctx, request, &response);
                BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            }
            check_channel(1);

            {
                grpc::ClientContext ctx;
                viam::module::v1::RemoveResourceRequest request;
                request.set_name(cfg.resource_name().to_string());
                viam::module::v1::RemoveResourceResponse response;
                const auto status = stub.RemoveResource(&ctx, request, &response);
                BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            }
            {
                grpc::ClientContext ctx;
                viam::module::v1::AddResourceRequest request;
                *request.mutable_config() = to_proto(cfg);
                viam::module::v1::AddResourceResponse response;
                const auto status = stub.AddResource(&ctx, request, &response);
                BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            }
            check_channel(2);
        });
}

BOOST_AUTO_TEST_CASE(test_multi_api_resource_add_and_remove) {
    using multi_resource::MockSensorServo;

    Model model("viam", "test", "sensor_servo");
    const auto reg = std::make_shared<ModelRegistration>(
        model, [](const Dependencies&, const ResourceConfig& cfg) {
            return std::make_shared<MockSensorServo>(cfg);
        });
    Registry::get().register_model(reg);

    module_to_mock_parent_pipeline(
        reg->apis(),
        model,
        [&](viam::module::v1::ModuleService::StubInterface& stub, robot::MockRobotService&) {
            // viam-server configures and removes a multi-API resource under one of its APIs.
            ResourceConfig cfg("servo", "multi", "rdk", {}, "rdk:component:servo", model);
            const int stops_before = MockSensorServo::stop_count();

            auto status = add_resource(stub, cfg);
            BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 1);

            status = add_resource(stub, cfg);
            BOOST_CHECK(!status.ok());
            BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 1);

            status = remove_resource(stub, cfg.resource_name());
            BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            BOOST_CHECK_EQUAL(MockSensorServo::stop_count(), stops_before + 1);
            // Zero only if every API's manager let go of the resource.
            BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 0);

            status = remove_resource(stub, cfg.resource_name());
            BOOST_CHECK(!status.ok());

            status = add_resource(stub, cfg);
            BOOST_REQUIRE_MESSAGE(status.ok(), status.error_message());
            BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 1);
        });

    BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 0);
}

BOOST_AUTO_TEST_CASE(test_add_resource_without_registration) {
    Model model("viam", "test", "deps_sensor_registered");
    Registry::get().register_model(std::make_shared<ModelRegistration>(
        API::get<Sensor>(), model, [](Dependencies deps, ResourceConfig cfg) {
            return std::make_shared<DepsSensor>(std::move(deps), cfg);
        }));

    module_to_mock_parent_pipeline(
        model, [&](viam::module::v1::ModuleService::StubInterface& stub, robot::MockRobotService&) {
            ResourceConfig cfg("sensor",
                               "unregistered",
                               "rdk",
                               {},
                               "rdk:component:sensor",
                               Model("viam", "test", "not_registered"));

            const auto status = add_resource(stub, cfg);
            BOOST_CHECK_EQUAL(status.error_code(), grpc::StatusCode::INTERNAL);
        });
}

BOOST_AUTO_TEST_CASE(test_module_address_env_preferred_over_argv) {
    char dir_template[] = "/tmp/viam_cpp_sdk_test_module_XXXXXX";
    BOOST_REQUIRE(mkdtemp(dir_template));
    const std::string dir(dir_template);
    const std::string env_sock = dir + "/env.sock";
    std::string arg_sock = dir + "/arg.sock";

    const scope_exit cleanup([&] {
        unsetenv("VIAM_MODULE_ADDRESS");
        unsetenv("VIAM_NO_MODULE_PARENT");
        unlink(env_sock.c_str());
        rmdir(dir.c_str());
    });

    // Ready would otherwise try to dial a parent that this test does not stand up.
    BOOST_REQUIRE_EQUAL(setenv("VIAM_NO_MODULE_PARENT", "true", 1), 0);
    BOOST_REQUIRE_EQUAL(setenv("VIAM_MODULE_ADDRESS", env_sock.c_str(), 1), 0);

    char exe[] = "module";
    char* argv[] = {exe, arg_sock.data()};
    ModuleService module(2, argv, {});
    ServeThread serving(module);

    const auto stub = connect_and_ready(env_sock);
    BOOST_CHECK_NE(access(arg_sock.c_str(), F_OK), 0);
}

}  // namespace module
}  // namespace sdktests
}  // namespace viam
