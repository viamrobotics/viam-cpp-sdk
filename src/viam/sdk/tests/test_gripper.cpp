#define BOOST_TEST_MODULE test module test_gripper

#include <boost/test/included/unit_test.hpp>

#include <viam/sdk/components/gripper.hpp>
#include <viam/sdk/tests/mocks/mock_gripper.hpp>
#include <viam/sdk/tests/test_utils.hpp>

BOOST_TEST_DONT_PRINT_LOG_VALUE(std::vector<viam::sdk::GeometryConfig>)

BOOST_TEST_DONT_PRINT_LOG_VALUE(viam::sdk::ProtoValue)

namespace viam {
namespace sdktests {

using namespace gripper;
using namespace viam::sdk;

BOOST_AUTO_TEST_SUITE(test_gripper)

BOOST_AUTO_TEST_CASE(mock_get_api) {
    const MockGripper gripper("mock_gripper");
    auto api = gripper.api();
    auto static_api = API::get<Gripper>();

    BOOST_CHECK_EQUAL(api, static_api);
    BOOST_CHECK_EQUAL(static_api.resource_subtype(), "gripper");
}

BOOST_AUTO_TEST_CASE(test_open) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [&](Gripper& client) {
        client.open();
        BOOST_CHECK(mock->peek_open_called);
    });
}

BOOST_AUTO_TEST_CASE(test_grab) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [](Gripper& client) { BOOST_CHECK(client.grab()); });
}

BOOST_AUTO_TEST_CASE(test_is_holding_something) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [](Gripper& client) {
        const ProtoStruct extra = {
            {"BEEP", "BOOP"},
        };
        Gripper::holding_status holding_status = client.is_holding_something(extra);
        BOOST_CHECK_EQUAL(holding_status.is_holding_something, false);
        BOOST_CHECK_EQUAL(holding_status.meta["BEEP"], ProtoValue("BOOP"));
    });
}

BOOST_AUTO_TEST_CASE(test_set_percent_open) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [&](Gripper& client) {
        const ProtoStruct extra = {
            {"BEEP", "BOOP"},
        };
        client.set_percent_open(0.25, extra);
        BOOST_CHECK_EQUAL(mock->peek_percent_open, 0.25);
        BOOST_CHECK_EQUAL(mock->peek_extra["BEEP"], ProtoValue("BOOP"));

        client.set_percent_open(0.75);
        BOOST_CHECK_EQUAL(mock->peek_percent_open, 0.75);
    });
}

BOOST_AUTO_TEST_CASE(test_get_percent_open) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [&](Gripper& client) {
        mock->peek_percent_open = 0.4;
        BOOST_CHECK_EQUAL(client.get_percent_open(), 0.4);

        const ProtoStruct extra = {
            {"BEEP", "BOOP"},
        };
        mock->peek_percent_open = 1.0;
        BOOST_CHECK_EQUAL(client.get_percent_open(extra), 1.0);
        BOOST_CHECK_EQUAL(mock->peek_extra["BEEP"], ProtoValue("BOOP"));
    });
}

BOOST_AUTO_TEST_CASE(test_get_properties) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [&](Gripper& client) {
        const Gripper::properties expected{/*percent_open_supported=*/true};
        BOOST_CHECK(client.get_properties() == expected);

        const ProtoStruct extra = {
            {"BEEP", "BOOP"},
        };
        BOOST_CHECK(client.get_properties(extra) == expected);
        BOOST_CHECK_EQUAL(mock->peek_extra["BEEP"], ProtoValue("BOOP"));
    });
}

BOOST_AUTO_TEST_CASE(test_stop) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [&](Gripper& client) {
        mock->peek_stop_called = false;
        client.stop();
        BOOST_CHECK(mock->peek_stop_called);
    });
}

BOOST_AUTO_TEST_CASE(test_is_moving) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock,
                                     [](Gripper& client) { BOOST_CHECK(!client.is_moving()); });
}

BOOST_AUTO_TEST_CASE(test_do_command) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [](Gripper& client) {
        ProtoStruct expected = fake_map();

        ProtoStruct command = fake_map();
        ProtoStruct result_map = client.do_command(command);

        BOOST_CHECK(result_map.at("test") == expected.at("test"));
    });
}

BOOST_AUTO_TEST_CASE(test_get_geometries) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [](Gripper& client) {
        const auto& geometries = client.get_geometries();
        BOOST_CHECK_EQUAL(geometries, fake_geometries());
    });
}

BOOST_AUTO_TEST_CASE(test_get_status) {
    std::shared_ptr<MockGripper> mock = MockGripper::get_mock_gripper();
    client_to_mock_pipeline<Gripper>(mock, [](Gripper& client) {
        const ProtoStruct status = client.get_status();
        const ProtoStruct expected = fake_status();
        BOOST_CHECK(status.at("is_moving") == expected.at("is_moving"));
    });
}

BOOST_AUTO_TEST_SUITE_END()
}  // namespace sdktests
}  // namespace viam
