#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include <viam/sdk/common/proto_value.hpp>
#include <viam/sdk/components/sensor.hpp>
#include <viam/sdk/components/servo.hpp>
#include <viam/sdk/config/resource.hpp>
#include <viam/sdk/log/logging.hpp>
#include <viam/sdk/resource/multi_resource.hpp>
#include <viam/sdk/spatialmath/geometry.hpp>

namespace viam {
namespace sdktests {
namespace multi_resource {

// One resource serving the sensor and servo APIs. Counts live instances and `stop` calls so a
// test can see how often it was constructed, destroyed and stopped.
class MockSensorServo : public sdk::MultiResource<sdk::Sensor, sdk::Servo> {
   public:
    explicit MockSensorServo(const sdk::ResourceConfig& cfg) : MultiResource(cfg) {
        ++live_count();
        VIAM_RESOURCE_LOG(*this, debug) << "constructed";
    }

    ~MockSensorServo() override {
        --live_count();
    }

    static std::atomic<int>& live_count() {
        static std::atomic<int> count{0};
        return count;
    }

    static std::atomic<int>& stop_count() {
        static std::atomic<int> count{0};
        return count;
    }

    sdk::ProtoStruct do_command(const sdk::ProtoStruct& command) override {
        return command;
    }

    sdk::ProtoStruct get_status() override {
        return {};
    }

    std::vector<sdk::GeometryConfig> get_geometries(const sdk::ProtoStruct&) override {
        return {};
    }

    sdk::ProtoStruct get_readings(const sdk::ProtoStruct&) override {
        return {};
    }

    void move(uint32_t angle_deg, const sdk::ProtoStruct&) override {
        angle_deg_ = angle_deg;
    }

    sdk::Servo::position get_position(const sdk::ProtoStruct&) override {
        return angle_deg_;
    }

    bool is_moving() override {
        return false;
    }

    void stop(const sdk::ProtoStruct&) override {
        ++stop_count();
    }

   private:
    uint32_t angle_deg_{0};
};

}  // namespace multi_resource
}  // namespace sdktests
}  // namespace viam
