#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <ostream>
#include <typeinfo>
#include <unordered_set>
#include <utility>

#define BOOST_TEST_MODULE test module test_robot
#include <boost/test/included/unit_test.hpp>

#include <viam/sdk/common/pose.hpp>
#include <viam/sdk/common/utils.hpp>
#include <viam/sdk/components/camera.hpp>
#include <viam/sdk/components/motor.hpp>
#include <viam/sdk/rpc/dial.hpp>
#include <viam/sdk/services/framesystem.hpp>
#include <viam/sdk/tests/mocks/camera_mocks.hpp>
#include <viam/sdk/tests/mocks/generic_mocks.hpp>
#include <viam/sdk/tests/mocks/mock_motor.hpp>
#include <viam/sdk/tests/mocks/mock_robot.hpp>
#include <viam/sdk/tests/test_utils.hpp>

BOOST_TEST_DONT_PRINT_LOG_VALUE(viam::sdk::RobotClient::frame_system_config)
BOOST_TEST_DONT_PRINT_LOG_VALUE(viam::sdk::RobotClient::operation)

namespace viam {
namespace sdktests {
namespace robot {

using namespace viam::sdk;

BOOST_AUTO_TEST_SUITE(test_robot)

// Basically a copy of the client_to_mock_pipeline test utility. This version
// has multiple mock resources and gives the passed in test case access to both
// the robot client and the mock robot service.
template <typename F>
void robot_client_to_mocks_pipeline(F&& test_case,
                                    const Options& options = Options(0, std::nullopt)) {
    // Create a ResourceManager. Add a few mock resources to the
    // ResourceManager. Create a Server. Create a MockRobotService from the
    // ResourceManager and Server. Start the Server.
    auto rm = std::make_shared<ResourceManager>();
    rm->add({API::get<GenericComponent>(), "", "mock_generic"},
            generic::MockGenericComponent::get_mock_generic());
    rm->add({API::get<Motor>(), "", "mock_motor"}, motor::MockMotor::get_mock_motor());
    rm->add({API::get<Camera>(), "", "mock_camera"}, camera::MockCamera::get_mock_camera());
    auto server = std::make_shared<sdk::Server>();
    MockRobotService service(rm, *server);
    server->start();

    // Create a RobotClient to the MockRobotService over an established
    // in-process gRPC channel.
    auto test_server = TestServer(server);
    auto grpc_channel = test_server.grpc_in_process_channel();
    auto client = RobotClient::with_channel(ViamChannel(grpc_channel), options);

    // Run the passed-in test case on the created stack and give access to the
    // created RobotClient and MockRobotService.
    std::forward<F>(test_case)(client, service);
}

BOOST_AUTO_TEST_CASE(test_registering_resources) {
    auto& registry = Registry::get();

    // To test with mock resources we need to be able to create them, which means registering
    // constructors. This tests that we register correctly.
    Model camera_model("fake", "fake", "mock_camera");
    std::shared_ptr<ModelRegistration> cr = std::make_shared<ModelRegistration>(
        API::get<Camera>(),
        camera_model,
        [](Dependencies, ResourceConfig cfg) { return camera::MockCamera::get_mock_camera(); },
        [](ResourceConfig cfg) -> std::vector<std::string> { return {}; });
    registry.register_model(cr);

    Model generic_model("fake", "fake", "mock_generic");
    std::shared_ptr<ModelRegistration> gr = std::make_shared<ModelRegistration>(
        API::get<GenericComponent>(),
        generic_model,
        [](Dependencies, ResourceConfig cfg) {
            return generic::MockGenericComponent::get_mock_generic();
        },
        [](ResourceConfig cfg) -> std::vector<std::string> { return {}; });
    registry.register_model(gr);

    Model motor_model("fake", "fake", "mock_motor");
    std::shared_ptr<ModelRegistration> mr = std::make_shared<ModelRegistration>(
        API::get<Motor>(),
        motor_model,
        [](Dependencies, ResourceConfig cfg) { return motor::MockMotor::get_mock_motor(); },
        [](ResourceConfig cfg) -> std::vector<std::string> { return {}; });
    registry.register_model(mr);

    BOOST_CHECK(registry.lookup_model(API::get<Camera>(), camera_model));
    BOOST_CHECK(registry.lookup_model(API::get<GenericComponent>(), generic_model));
    BOOST_CHECK(registry.lookup_model(API::get<Motor>(), motor_model));
}

BOOST_AUTO_TEST_CASE(test_resource_names) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            std::vector<Name> names = client->resource_names();
            auto mocks = mock_resource_names_response();

            // The order of resource names is unspecified.
            const auto by_string = [](const Name& lhs, const Name& rhs) {
                return lhs.to_string() < rhs.to_string();
            };
            std::sort(names.begin(), names.end(), by_string);
            std::sort(mocks.begin(), mocks.end(), by_string);
            BOOST_TEST(names == mocks, boost::test_tools::per_element());
        });
}

// This test ensures that the functions in the `mock_robot` files have the same fields for both
// the proto and custom type versions.
BOOST_AUTO_TEST_CASE(test_frame_system_config) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            auto configs = mock_config_response();
            auto config1 = configs[0];
            auto config2 = configs[1];
            auto protos = mock_proto_config_response();
            auto proto1 = protos[0];
            auto proto2 = protos[1];

            BOOST_CHECK_EQUAL(config1.frame.reference_frame, proto1.frame().reference_frame());
            BOOST_CHECK_EQUAL(config1.frame.pose_in_observer_frame.pose.coordinates.x,
                              proto1.frame().pose_in_observer_frame().pose().x());
            BOOST_CHECK_EQUAL(config1.frame.pose_in_observer_frame.pose.orientation.o_x,
                              proto1.frame().pose_in_observer_frame().pose().o_x());
            BOOST_CHECK_EQUAL(config1.frame.pose_in_observer_frame.pose.theta,
                              proto1.frame().pose_in_observer_frame().pose().theta());
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
            BOOST_CHECK_EQUAL(to_proto(config1.kinematics).SerializeAsString(),
                              proto1.kinematics().SerializeAsString());
#pragma GCC diagnostic pop
            BOOST_REQUIRE(config1.model);
            BOOST_REQUIRE(proto1.has_model());
            BOOST_CHECK(*config1.model == from_proto(proto1.model()));

            BOOST_CHECK_EQUAL(config2.frame.reference_frame, proto2.frame().reference_frame());
            BOOST_CHECK_EQUAL(config2.frame.pose_in_observer_frame.pose.coordinates.x,
                              proto2.frame().pose_in_observer_frame().pose().x());
            BOOST_CHECK_EQUAL(config2.frame.pose_in_observer_frame.pose.orientation.o_x,
                              proto2.frame().pose_in_observer_frame().pose().o_x());
            BOOST_CHECK_EQUAL(config2.frame.pose_in_observer_frame.pose.theta,
                              proto2.frame().pose_in_observer_frame().pose().theta());
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
            BOOST_CHECK_EQUAL(to_proto(config2.kinematics).SerializeAsString(),
                              proto2.kinematics().SerializeAsString());
#pragma GCC diagnostic pop
            BOOST_CHECK(!config2.model);
            BOOST_CHECK(!proto2.has_model());
        });
}

BOOST_AUTO_TEST_CASE(test_get_frame_system_config) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            auto mock_fs_config = mock_config_response();
            auto fs_config = client->get_frame_system_config();

            BOOST_TEST(mock_fs_config == fs_config, boost::test_tools::per_element());
        });
}

// This test ensures that the functions in the `mock_robot` files have the same fields for both
// the proto and custom type versions.
BOOST_AUTO_TEST_CASE(test_operation) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            auto ops = mock_operations_response();
            auto op1 = ops[0];
            auto op2 = ops[1];
            auto protos = mock_proto_operations_response();
            auto proto1 = protos[0];
            auto proto2 = protos[1];

            BOOST_CHECK_EQUAL(op1.id, proto1.id());
            BOOST_CHECK_EQUAL(op1.method, proto1.method());
            BOOST_CHECK_EQUAL(*op1.session_id, proto1.session_id());
            BOOST_CHECK_EQUAL(op2.id, proto2.id());
            BOOST_CHECK_EQUAL(op2.method, proto2.method());
            BOOST_CHECK_EQUAL(*op2.session_id, proto2.session_id());
        });
}

BOOST_AUTO_TEST_CASE(test_get_operations) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            auto ops = client->get_operations();
            auto mock_ops = mock_operations_response();

            BOOST_TEST(ops == mock_ops, boost::test_tools::per_element());
        });
}

BOOST_AUTO_TEST_CASE(test_transform_pose) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            pose_in_frame pif;
            auto pose = client->transform_pose(pif, "", {});
            auto mock_pose = mock_transform_response();

            BOOST_CHECK_EQUAL(pose, mock_pose);
        });
}

BOOST_AUTO_TEST_CASE(test_get_pose) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            // the short overload asks for the world frame with nothing else attached
            auto pose = client->get_pose("mock_motor");
            BOOST_CHECK_EQUAL(pose, mock_get_pose_response("world"));

            auto request = service.last_get_pose_request();
            BOOST_CHECK_EQUAL(request.component_name(), "mock_motor");
            BOOST_CHECK_EQUAL(request.destination_frame(), "world");
            BOOST_CHECK_EQUAL(request.supplemental_transforms_size(), 0);
            BOOST_CHECK_EQUAL(request.extra().fields_size(), 0);

            WorldState::transform extra_frame;
            extra_frame.reference_frame = "extra-frame";
            extra_frame.pose_in_observer_frame = pose_in_frame("world", default_pose());
            pose = client->get_pose("mock_motor", "mock_camera", {extra_frame}, fake_map());
            BOOST_CHECK_EQUAL(pose, mock_get_pose_response("mock_camera"));

            request = service.last_get_pose_request();
            BOOST_CHECK_EQUAL(request.component_name(), "mock_motor");
            BOOST_CHECK_EQUAL(request.destination_frame(), "mock_camera");
            BOOST_REQUIRE_EQUAL(request.supplemental_transforms_size(), 1);
            BOOST_CHECK_EQUAL(request.supplemental_transforms(0).reference_frame(), "extra-frame");
            BOOST_CHECK(from_proto(request.extra()) == fake_map());
        });
}

BOOST_AUTO_TEST_CASE(test_transform_pcd) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            const std::vector<unsigned char> pcd = {'i', 'n', 'p', 'u', 't', 0x00, 0xff};
            auto transformed = client->transform_pcd(pcd, "mock_camera", "world");
            BOOST_CHECK(transformed == mock_transform_pcd_response());

            auto request = service.last_transform_pcd_request();
            BOOST_CHECK_EQUAL(request.point_cloud_pcd(), bytes_to_string(pcd));
            BOOST_CHECK_EQUAL(request.source(), "mock_camera");
            BOOST_CHECK_EQUAL(request.destination(), "world");
        });
}

BOOST_AUTO_TEST_CASE(test_get_machine_status) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            auto status = client->get_machine_status();
            auto mock_status = mock_machine_status_response();

            BOOST_CHECK(status == mock_status);
        });
}

BOOST_AUTO_TEST_CASE(test_stop_all) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            std::shared_ptr<Resource> rb = service.resource_manager()->resource(
                {API::get<Motor>(), "", "mock_motor"});
            auto motor = std::dynamic_pointer_cast<motor::MockMotor>(rb);
            BOOST_CHECK(motor);

            motor->set_power(10.0);
            BOOST_CHECK_EQUAL(motor->get_power_status().power_pct, 10.0);

            // stop all should stop the motor, setting its power to 0.0
            client->stop_all();
            BOOST_CHECK_EQUAL(motor->get_power_status().power_pct, 0.0);
        });
}

BOOST_AUTO_TEST_CASE(test_close_interrupts_interval_waits) {
    const std::chrono::seconds interval{60};
    Options options(static_cast<unsigned int>(interval.count()), std::nullopt);
    options.set_check_every_interval(interval);

    const auto start = std::chrono::steady_clock::now();
    robot_client_to_mocks_pipeline([](std::shared_ptr<RobotClient>, MockRobotService&) {}, options);
    BOOST_CHECK(std::chrono::steady_clock::now() - start < interval / 2);
}

BOOST_AUTO_TEST_CASE(test_get_resource) {
    robot_client_to_mocks_pipeline(
        [](std::shared_ptr<RobotClient> client, MockRobotService& service) -> void {
            auto mock_motor = client->resource_by_name<Motor>("mock_motor");
            BOOST_CHECK(mock_motor);

            // test not just that we can get the motor, but that the motor service has been
            // appropriately registered such that we can actually use it.
            BOOST_CHECK(!mock_motor->is_moving());
        });
}

BOOST_AUTO_TEST_CASE(test_get_frame_system) {
    robot_client_to_mocks_pipeline([](std::shared_ptr<RobotClient> client,
                                      MockRobotService& service) -> void {
        // the frame system is never in resource_names, yet resource_by_name hands it out
        auto names = client->resource_names();
        BOOST_CHECK(std::find(names.begin(), names.end(), FrameSystem::public_name()) ==
                    names.end());

        auto frame_system = client->resource_by_name<FrameSystem>(FrameSystem::kPublicName);
        BOOST_REQUIRE(frame_system);
        BOOST_CHECK(frame_system->get_resource_name() == FrameSystem::public_name());

        auto untyped = client->resource_by_name(FrameSystem::public_name());
        BOOST_CHECK(std::dynamic_pointer_cast<FrameSystem>(untyped));

        // and it goes over the same connection as the robot client itself
        BOOST_CHECK_EQUAL(frame_system->get_pose("mock_motor"), mock_get_pose_response("world"));
        BOOST_TEST(frame_system->get_frame_system_config() == mock_config_response(),
                   boost::test_tools::per_element());
    });
}

BOOST_AUTO_TEST_SUITE_END()

}  // namespace robot
}  // namespace sdktests
}  // namespace viam
