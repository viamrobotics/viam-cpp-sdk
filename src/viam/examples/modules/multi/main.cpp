#include <atomic>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <viam/sdk/common/exception.hpp>
#include <viam/sdk/common/instance.hpp>
#include <viam/sdk/common/proto_value.hpp>
#include <viam/sdk/components/encoder.hpp>
#include <viam/sdk/components/motor.hpp>
#include <viam/sdk/config/resource.hpp>
#include <viam/sdk/log/logging.hpp>
#include <viam/sdk/module/service.hpp>
#include <viam/sdk/registry/registry.hpp>
#include <viam/sdk/resource/multi_resource.hpp>

using namespace viam::sdk;

// `Motor` and `Encoder` both declare `get_properties(const ProtoStruct&)`, with different return
// types. One class cannot override both, so each is overridden in its own intermediate class, and
// the intermediates are the bases of the multi-API resource below.
struct MotorPart : Motor {
    using Motor::Motor;

    Motor::properties get_properties(const ProtoStruct&) final {
        return {.position_reporting = true};
    }
};

struct EncoderPart : Encoder {
    using Encoder::Encoder;

    Encoder::properties get_properties(const ProtoStruct&) final {
        return {.ticks_count_supported = true, .angle_degrees_supported = false};
    }
};

// Implements a simulated motor with a built-in encoder as a single resource which serves both the
// motor and the encoder API under one name. Both APIs report the same underlying position.
class EncodedMotor : public MultiResource<MotorPart, EncoderPart> {
   public:
    explicit EncodedMotor(const ResourceConfig& cfg) : MultiResource(cfg) {
        auto itr = cfg.attributes().find("ticks_per_rotation");
        if (itr != cfg.attributes().end()) {
            ticks_per_rotation_ = *itr->second.get<double>();
        }

        VIAM_RESOURCE_LOG(*this, info) << "ticks per rotation: " << ticks_per_rotation_;
    }

    static std::vector<std::string> validate(const ResourceConfig& cfg) {
        auto itr = cfg.attributes().find("ticks_per_rotation");
        if (itr != cfg.attributes().end()) {
            const double* ticks = itr->second.get<double>();
            if (!ticks || *ticks <= 0.0) {
                throw Exception("ticks_per_rotation must be a positive number");
            }
        }

        return {};
    }

    // Methods which `Motor` and `Encoder` declare identically are overridden once, for both APIs.

    ProtoStruct do_command(const ProtoStruct& command) override {
        return command;
    }

    ProtoStruct get_status() override {
        return {};
    }

    std::vector<GeometryConfig> get_geometries(const ProtoStruct&) override {
        throw Exception("method not supported");
    }

    // Motor API

    void set_power(double power_pct, const ProtoStruct&) override {
        power_pct_ = power_pct;
    }

    void go_for(double, double revolutions, const ProtoStruct&) override {
        revolutions_ = revolutions_ + revolutions;
    }

    void go_to(double, double position_revolutions, const ProtoStruct&) override {
        revolutions_ = position_revolutions;
    }

    void set_rpm(double rpm, const ProtoStruct&) override {
        power_pct_ = rpm == 0.0 ? 0.0 : 1.0;
    }

    void reset_zero_position(double offset, const ProtoStruct&) override {
        revolutions_ = -offset;
    }

    Motor::position get_position(const ProtoStruct&) override {
        return revolutions_;
    }

    Motor::power_status get_power_status(const ProtoStruct&) override {
        const double power_pct = power_pct_;
        return {.is_on = power_pct != 0.0, .power_pct = power_pct};
    }

    bool is_moving() override {
        return power_pct_ != 0.0;
    }

    void stop(const ProtoStruct&) override {
        power_pct_ = 0.0;
    }

    // Encoder API

    Encoder::position get_position(const ProtoStruct&, Encoder::position_type type) override {
        if (type == Encoder::position_type::angle_degrees) {
            throw Exception("encoder does not support angle_degrees");
        }

        return {.value = static_cast<float>(revolutions_ * ticks_per_rotation_),
                .type = Encoder::position_type::ticks_count};
    }

    void reset_position(const ProtoStruct&) override {
        revolutions_ = 0.0;
    }

   private:
    double ticks_per_rotation_{1.0};
    std::atomic<double> revolutions_{0.0};
    std::atomic<double> power_pct_{0.0};
};

int main(int argc, char** argv) try {
    // Every Viam C++ SDK program must have one and only one Instance object which is created before
    // any other C++ SDK objects and stays alive until all Viam C++ SDK objects are destroyed.
    Instance inst;

    VIAM_MODULE_LOG(info) << "Starting up multi-API module";

    // No API is passed here: the model is registered under the API of every base of the type
    // which the constructor returns, in this case motor and encoder.
    std::shared_ptr<ModelRegistration> mr = std::make_shared<ModelRegistration>(
        Model("viam", "multi", "encoded-motor"),
        [](Dependencies, ResourceConfig cfg) { return std::make_unique<EncodedMotor>(cfg); },
        &EncodedMotor::validate);

    std::vector<std::shared_ptr<ModelRegistration>> mrs = {mr};
    auto my_mod = std::make_shared<ModuleService>(argc, argv, mrs);
    my_mod->serve();

    return EXIT_SUCCESS;
} catch (const viam::sdk::Exception& ex) {
    std::cerr << "main failed with exception: " << ex.what() << "\n";
    return EXIT_FAILURE;
}
