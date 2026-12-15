#define BOOST_TEST_MODULE test module test_multi_resource
#include <viam/sdk/resource/multi_resource.hpp>

#include <memory>
#include <string>
#include <vector>

#include <boost/test/included/unit_test.hpp>

#include <viam/sdk/common/exception.hpp>
#include <viam/sdk/components/base.hpp>
#include <viam/sdk/components/encoder.hpp>
#include <viam/sdk/components/motor.hpp>
#include <viam/sdk/components/sensor.hpp>
#include <viam/sdk/components/servo.hpp>
#include <viam/sdk/config/resource.hpp>
#include <viam/sdk/registry/registry.hpp>
#include <viam/sdk/resource/resource_api.hpp>
#include <viam/sdk/resource/stoppable.hpp>
#include <viam/sdk/rpc/server.hpp>
#include <viam/sdk/tests/mocks/mock_motor.hpp>
#include <viam/sdk/tests/mocks/mock_multi_resource.hpp>
#include <viam/sdk/tests/mocks/mock_sensor.hpp>
#include <viam/sdk/tests/test_utils.hpp>

namespace viam {
namespace sdktests {
namespace multi_resource {

using namespace viam::sdk;

namespace {

struct TwoStoppablesNoOverride : MultiResource<Motor, Base> {
    using MultiResource::MultiResource;
};

struct StoppingMotor : Motor {
    using Motor::Motor;
    void stop(const ProtoStruct&) override {}
};

struct StoppingBase : Base {
    using Base::Base;
    void stop(const ProtoStruct&) override {}
};

struct TwoStoppablesPerPartOverride : MultiResource<StoppingMotor, StoppingBase> {
    using MultiResource::MultiResource;
};

struct TwoStoppablesOneOverride : MultiResource<Motor, Base> {
    using MultiResource::MultiResource;
    void stop(const ProtoStruct&) override {}
};

struct OneStoppablePrivateOverride : MultiResource<Motor, Encoder> {
    using MultiResource::MultiResource;

   private:
    void stop(const ProtoStruct&) override {}
};

using registry_detail::unambiguously_stoppable;

static_assert(!unambiguously_stoppable<TwoStoppablesNoOverride>);
static_assert(!unambiguously_stoppable<TwoStoppablesPerPartOverride>);
static_assert(unambiguously_stoppable<TwoStoppablesOneOverride>);
static_assert(unambiguously_stoppable<OneStoppablePrivateOverride>);
static_assert(unambiguously_stoppable<MockSensorServo>);
static_assert(unambiguously_stoppable<MultiResource<Sensor, Encoder>>);
static_assert(unambiguously_stoppable<Motor>);
static_assert(unambiguously_stoppable<Sensor>);
static_assert(unambiguously_stoppable<Resource>);

std::vector<API> sensor_servo_apis() {
    return {API::get<Sensor>(), API::get<Servo>()};
}

ResourceConfig config_for(const API& api, const std::string& name, const Model& model) {
    return {api.resource_subtype(), name, "rdk", {}, api.to_string(), model};
}

std::shared_ptr<MockSensorServo> make_sensor_servo(const std::string& name) {
    return std::make_shared<MockSensorServo>(
        config_for(API::get<Sensor>(), name, Model("viam", "test", "sensor_servo")));
}

std::shared_ptr<Resource> managed(Server& server, const API& api, const std::string& name) {
    return server.lookup_resource_server(api)->resource_manager()->resource({api, "", name});
}

}  // namespace

BOOST_AUTO_TEST_CASE(test_apis) {
    BOOST_CHECK(MockSensorServo::apis() == sensor_servo_apis());

    const auto multi = make_sensor_servo("multi");
    BOOST_CHECK(multi->Sensor::api() == API::get<Sensor>());
    BOOST_CHECK(multi->Servo::api() == API::get<Servo>());
    BOOST_CHECK_EQUAL(multi->name(), "multi");
    BOOST_CHECK_EQUAL(multi->Sensor::name(), multi->Servo::name());
}

BOOST_AUTO_TEST_CASE(test_helpers_on_multi_resource) {
    const auto multi = make_sensor_servo("multi");
    const std::shared_ptr<Resource> sensor_part = std::shared_ptr<Sensor>(multi);
    const std::shared_ptr<Resource> servo_part = std::shared_ptr<Servo>(multi);
    BOOST_REQUIRE(sensor_part.get() != servo_part.get());

    for (const std::shared_ptr<Resource>& part : {sensor_part, servo_part}) {
        BOOST_CHECK(apis_of(part) == sensor_servo_apis());

        const auto subs = subresources_of(*part);
        BOOST_REQUIRE_EQUAL(subs.size(), 2);
        BOOST_CHECK(&subs[0].resource.get() == sensor_part.get());
        BOOST_CHECK(&subs[1].resource.get() == servo_part.get());

        BOOST_CHECK(as_type<Sensor>(part).get() == multi.get());
        BOOST_CHECK(as_type<Servo>(part).get() == multi.get());
        BOOST_CHECK(!as_type<Motor>(part));

        BOOST_CHECK(stoppable_of(*part) == static_cast<Stoppable*>(multi.get()));
    }

    BOOST_CHECK(!as_type<Sensor>(nullptr));
}

BOOST_AUTO_TEST_CASE(test_helpers_on_single_api_resource) {
    const std::shared_ptr<Resource> motor = motor::MockMotor::get_mock_motor();
    BOOST_CHECK(apis_of(motor) == std::vector<API>{API::get<Motor>()});

    const auto subs = subresources_of(*motor);
    BOOST_REQUIRE_EQUAL(subs.size(), 1);
    BOOST_CHECK(&subs[0].resource.get() == motor.get());

    BOOST_CHECK(as_type<Motor>(motor));
    BOOST_CHECK(!as_type<Sensor>(motor));
    BOOST_CHECK(stoppable_of(*motor) == dynamic_cast<Stoppable*>(motor.get()));

    const std::shared_ptr<Resource> sensor = sensor::MockSensor::get_mock_sensor();
    BOOST_CHECK(!stoppable_of(*sensor));
}

BOOST_AUTO_TEST_CASE(test_stop_reaches_resource_once) {
    const auto multi = make_sensor_servo("multi");
    const std::shared_ptr<Resource> sensor_part = std::shared_ptr<Sensor>(multi);

    const int before = MockSensorServo::stop_count();
    stoppable_of(*sensor_part)->stop();
    BOOST_CHECK_EQUAL(MockSensorServo::stop_count(), before + 1);
}

BOOST_AUTO_TEST_CASE(test_registration_deduces_apis) {
    const Model model("viam", "test", "sensor_servo");

    const ModelRegistration multi(model, [](const Dependencies&, const ResourceConfig& cfg) {
        return std::make_unique<MockSensorServo>(cfg);
    });
    BOOST_CHECK(multi.apis() == sensor_servo_apis());

    const ModelRegistration single(model, [](const Dependencies&, const ResourceConfig&) {
        return motor::MockMotor::get_mock_motor();
    });
    BOOST_CHECK(single.apis() == std::vector<API>{API::get<Motor>()});

    const ModelRegistration explicit_api(
        API::get<Sensor>(), model, [](const Dependencies&, const ResourceConfig&) {
            return sensor::MockSensor::get_mock_sensor();
        });
    BOOST_CHECK(explicit_api.apis() == std::vector<API>{API::get<Sensor>()});
}

BOOST_AUTO_TEST_CASE(test_registration_constructs_part_serving_config_api) {
    const Model model("viam", "test", "sensor_servo");
    const ModelRegistration reg(model, [](const Dependencies&, const ResourceConfig& cfg) {
        return std::make_shared<MockSensorServo>(cfg);
    });

    for (const API& api : sensor_servo_apis()) {
        const std::shared_ptr<Resource> part =
            reg.construct_resource({}, config_for(api, "multi", model));
        BOOST_REQUIRE(part);
        BOOST_CHECK(part->api() == api);
        BOOST_CHECK(apis_of(part) == sensor_servo_apis());
    }

    BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 0);
}

BOOST_AUTO_TEST_CASE(test_registration_rejects_null_from_constructor) {
    const Model model("viam", "test", "null");

    const ModelRegistration multi(model, [](const Dependencies&, const ResourceConfig&) {
        return std::shared_ptr<MockSensorServo>();
    });
    BOOST_CHECK_THROW(multi.construct_resource({}, config_for(API::get<Sensor>(), "null", model)),
                      Exception);

    const ModelRegistration single(model, [](const Dependencies&, const ResourceConfig&) {
        return std::shared_ptr<motor::MockMotor>();
    });
    BOOST_CHECK_THROW(single.construct_resource({}, config_for(API::get<Motor>(), "null", model)),
                      Exception);

    const ModelRegistration explicit_api(API::get<Sensor>(),
                                         model,
                                         [](const Dependencies&, const ResourceConfig&) {
                                             return std::shared_ptr<Resource>();
                                         });
    BOOST_CHECK_THROW(
        explicit_api.construct_resource({}, config_for(API::get<Sensor>(), "null", model)),
        Exception);
}

BOOST_AUTO_TEST_CASE(test_registry_registers_model_once) {
    const Model multi_model("viam", "test", "registered_sensor_servo");
    Registry::get().register_model(std::make_shared<ModelRegistration>(
        multi_model, [](const Dependencies&, const ResourceConfig& cfg) {
            return std::make_shared<MockSensorServo>(cfg);
        }));

    const auto as_sensor = Registry::get().lookup_model(API::get<Sensor>(), multi_model);
    BOOST_REQUIRE(as_sensor);
    BOOST_CHECK(as_sensor == Registry::get().lookup_model(API::get<Servo>(), multi_model));

    const Model split_model("viam", "test", "sensor_then_motor");
    Registry::get().register_model(std::make_shared<ModelRegistration>(
        split_model, [](const Dependencies&, const ResourceConfig&) {
            return sensor::MockSensor::get_mock_sensor();
        }));

    // A second registration of the model is rejected even under an API not yet taken.
    BOOST_CHECK_THROW(
        Registry::get().register_model(std::make_shared<ModelRegistration>(
            split_model,
            [](const Dependencies&, const ResourceConfig&) {
                return motor::MockMotor::get_mock_motor();
            })),
        Exception);
    BOOST_CHECK(!Registry::get().lookup_model(API::get<Motor>(), split_model));

    BOOST_CHECK_THROW(
        Registry::get().register_model(std::make_shared<ModelRegistration>(
            split_model,
            [](const Dependencies&, const ResourceConfig&) {
                return sensor::MockSensor::get_mock_sensor();
            })),
        Exception);
}

BOOST_AUTO_TEST_CASE(test_server_adds_every_part) {
    Server server;
    const auto multi = make_sensor_servo("multi");

    // Adding through any one part adds all of them.
    server.add_resource(std::shared_ptr<Servo>(multi));

    const auto sensor_part = managed(server, API::get<Sensor>(), "multi");
    const auto servo_part = managed(server, API::get<Servo>(), "multi");
    BOOST_REQUIRE(sensor_part);
    BOOST_REQUIRE(servo_part);
    BOOST_CHECK(sensor_part.get() == static_cast<Sensor*>(multi.get()));
    BOOST_CHECK(servo_part.get() == static_cast<Servo*>(multi.get()));
    BOOST_CHECK(!managed(server, API::get<Motor>(), "multi"));
}

BOOST_AUTO_TEST_CASE(test_server_rolls_back_partial_add) {
    Server server;

    const auto existing = make_sensor_servo("taken");
    server.lookup_resource_server(API::get<Servo>())
        ->resource_manager()
        ->add({API::get<Servo>(), "", "taken"}, std::shared_ptr<Servo>(existing));

    BOOST_CHECK_THROW(server.add_resource(std::shared_ptr<Sensor>(make_sensor_servo("taken"))),
                      Exception);

    BOOST_CHECK(!managed(server, API::get<Sensor>(), "taken"));
    BOOST_CHECK(managed(server, API::get<Servo>(), "taken").get() ==
                static_cast<Servo*>(existing.get()));
    BOOST_CHECK_EQUAL(MockSensorServo::live_count(), 1);
}

}  // namespace multi_resource
}  // namespace sdktests
}  // namespace viam
