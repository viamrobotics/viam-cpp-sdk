#include <memory>
#include <optional>
#include <string>

#include <viam/sdk/common/instance.hpp>
#include <viam/sdk/common/proto_value.hpp>
#include <viam/sdk/components/encoder.hpp>
#include <viam/sdk/components/motor.hpp>
#include <viam/sdk/log/logging.hpp>
#include <viam/sdk/robot/client.hpp>
#include <viam/sdk/rpc/dial.hpp>

using namespace viam::sdk;

// Usage: multi_module_client [ticks_per_rotation | absent]
// Pass the configured ticks_per_rotation (default 100), or `absent` to instead check that the
// resource is not served under any API.
int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "100";
    // Every Viam C++ SDK program must have one and only one Instance object which is created before
    // any other C++ SDK objects and stays alive until all Viam C++ SDK objects are destroyed.
    Instance inst;

    const char* uri = "http://localhost:8080/";  // replace with your URI if connecting securely
    ViamChannel::Options channel_options;
    channel_options.set_allow_insecure_downgrade(true);  // set to false if connecting securely

    std::optional<ViamChannel::Options> opts(channel_options);
    std::string address(uri);
    Options options(1, opts);

    std::shared_ptr<RobotClient> robot = RobotClient::at_address(address, options);

    VIAM_SDK_LOG(info) << "Resources";
    for (const Name& resource : robot->resource_names()) {
        VIAM_SDK_LOG(info) << resource;
    }

    if (mode == "absent") {
        for (const Name& resource : robot->resource_names()) {
            if (resource.name() == "encoded1") {
                VIAM_SDK_LOG(error) << "still served: " << resource;
                return EXIT_FAILURE;
            }
        }

        return EXIT_SUCCESS;
    }

    const double ticks_per_rotation = std::stod(mode);

    // One resource, configured once, is reachable through each API it serves.
    auto motor = robot->resource_by_name<Motor>("encoded1");
    if (!motor) {
        VIAM_SDK_LOG(error) << "could not get 'encoded1' as a motor";
        return EXIT_FAILURE;
    }

    auto encoder = robot->resource_by_name<Encoder>("encoded1");
    if (!encoder) {
        VIAM_SDK_LOG(error) << "could not get 'encoded1' as an encoder";
        return EXIT_FAILURE;
    }

    if (!motor->get_properties().position_reporting) {
        VIAM_SDK_LOG(error) << "unexpected motor properties";
        return EXIT_FAILURE;
    }

    if (!encoder->get_properties().ticks_count_supported) {
        VIAM_SDK_LOG(error) << "unexpected encoder properties";
        return EXIT_FAILURE;
    }

    const ProtoStruct command{{"hello", "world"}};
    if (motor->do_command(command) != command || encoder->do_command(command) != command) {
        VIAM_SDK_LOG(error) << "unexpected do_command result";
        return EXIT_FAILURE;
    }

    // Moving through the motor API is visible through the encoder API.
    motor->go_for(60.0, 2.5);

    const Motor::position revolutions = motor->get_position();
    const Encoder::position ticks = encoder->get_position();
    VIAM_SDK_LOG(info) << "motor position: " << revolutions << " revolutions";
    VIAM_SDK_LOG(info) << "encoder position: " << ticks.value << " ticks";

    if (revolutions != 2.5 || ticks.value != static_cast<float>(2.5 * ticks_per_rotation)) {
        VIAM_SDK_LOG(error) << "motor and encoder disagree on position";
        return EXIT_FAILURE;
    }

    // Resetting through the encoder API is visible through the motor API.
    encoder->reset_position();
    if (motor->get_position() != 0.0) {
        VIAM_SDK_LOG(error) << "encoder reset not visible through motor";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
