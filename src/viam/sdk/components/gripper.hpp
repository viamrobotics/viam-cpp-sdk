/// @file components/gripper.hpp
///
/// @brief Defines a `Gripper` component
#pragma once

#include <string>

#include <viam/sdk/common/kinematics.hpp>
#include <viam/sdk/common/proto_convert.hpp>
#include <viam/sdk/common/proto_value.hpp>
#include <viam/sdk/resource/stoppable.hpp>

namespace viam {
namespace component {
namespace gripper {
namespace v1 {

class GetPropertiesResponse;

}  // namespace v1
}  // namespace gripper
}  // namespace component
}  // namespace viam

namespace viam {
namespace sdk {

/// @defgroup Gripper Classes related to the Gripper component.

/// @class Gripper gripper.hpp "components/gripper.hpp"
/// @brief A `Gripper` represents a physical robotic gripper.
/// @ingroup Gripper
///
/// This acts as an abstract parent class to be inherited from by any drivers representing
/// specific gripper implementations. This class cannot be used on its own.
class Gripper : public Component, public Stoppable {
   public:
    /// @struct holding_status
    /// @brief whether the gripper is holding something (along with other contextual info)
    struct holding_status {
        bool is_holding_something = false;
        ProtoStruct meta;
    };

    /// @struct properties
    /// @brief Optional features that the specific gripper supports
    struct properties {
        /// True if the gripper supports `set_percent_open` and `get_percent_open`
        bool percent_open_supported = false;
        friend bool operator==(const properties&, const properties&) = default;
    };

    /// @brief Open the gripper.
    inline void open() {
        return open({});
    }

    /// @brief Open the gripper.
    /// @param extra Any additional arguments to the method.
    virtual void open(const ProtoStruct& extra) = 0;

    /// @brief Instruct the gripper to grab.
    /// @return bool indicating if the gripper grabbed something.
    inline bool grab() {
        return grab({});
    }

    /// @brief Instruct the gripper to grab.
    /// @param extra Any additional arguments to the method.
    /// @return bool indicating if the gripper grabbed something.
    virtual bool grab(const ProtoStruct& extra) = 0;

    /// @brief Reports whether the gripper is holding onto a object (alongside other information).
    /// @return holding_status (see `holding_status` struct for more info).
    inline holding_status is_holding_something() {
        return holding_status({});
    }

    /// @brief Reports whether the gripper is holding onto a object (alongside other information).
    /// @param extra Any additional arguments to the method.
    /// @return holding_status (see `holding_status` struct for more info).
    virtual holding_status is_holding_something(const ProtoStruct& extra) = 0;

    /// @brief Move the gripper to a fractional opening and block until the move finishes.
    /// @param percent_open Target opening from 0.0 (fully closed, where `grab` goes) to 1.0
    /// (fully open, where `open` goes). `stop` cancels the move.
    inline void set_percent_open(double percent_open) {
        return set_percent_open(percent_open, {});
    }

    /// @brief Move the gripper to a fractional opening and block until the move finishes.
    /// @param percent_open Target opening from 0.0 (fully closed, where `grab` goes) to 1.0
    /// (fully open, where `open` goes). `stop` cancels the move.
    /// @param extra Any additional arguments to the method.
    virtual void set_percent_open(double percent_open, const ProtoStruct& extra) = 0;

    /// @brief Get the current fractional opening of the gripper.
    /// @return The opening from 0.0 (fully closed, where `grab` goes) to 1.0 (fully open,
    /// where `open` goes).
    inline double get_percent_open() {
        return get_percent_open({});
    }

    /// @brief Get the current fractional opening of the gripper.
    /// @param extra Any additional arguments to the method.
    /// @return The opening from 0.0 (fully closed, where `grab` goes) to 1.0 (fully open,
    /// where `open` goes).
    virtual double get_percent_open(const ProtoStruct& extra) = 0;

    /// @brief Returns the properties of the gripper, which indicate which optional features
    /// the gripper supports.
    inline properties get_properties() {
        return get_properties({});
    }

    /// @brief Returns the properties of the gripper, which indicate which optional features
    /// the gripper supports.
    /// @param extra Any additional arguments to the method.
    virtual properties get_properties(const ProtoStruct& extra) = 0;

    /// @brief Reports if the gripper is in motion.
    virtual bool is_moving() = 0;

    /// @brief Get the status of the gripper.
    /// @return A `ProtoStruct` containing the status of the gripper.
    virtual ProtoStruct get_status() = 0;

    /// @brief Send/receive arbitrary commands to the resource.
    /// @param Command the command to execute.
    /// @return The result of the executed command.
    virtual ProtoStruct do_command(const ProtoStruct& command) = 0;

    /// @brief Returns `GeometryConfig`s associated with the calling arm
    inline std::vector<GeometryConfig> get_geometries() {
        return get_geometries({});
    }

    /// @brief Returns `GeometryConfig`s associated with the calling arm
    /// @param extra Any additional arguments to the method
    virtual std::vector<GeometryConfig> get_geometries(const ProtoStruct& extra) = 0;

    /// @brief Get the kinematic model of the gripper.
    /// @param options Which mesh payloads to include in the response.
    /// @param extra Any additional arguments to the method.
    /// @return The gripper's links, joints and output frames.
    /// @throws Exception with ErrorCondition::k_not_supported unless overridden, since a
    /// gripper is not required to have a kinematic model. The server answers that condition as
    /// unimplemented, so an override should throw it only to say there is no model.
    virtual KinematicModel get_kinematic_model(const kinematics_options& options,
                                               const ProtoStruct& extra);

    /// @brief Get the kinematic model of the gripper.
    /// @param options Which mesh payloads to include in the response.
    /// @return The gripper's links, joints and output frames.
    inline KinematicModel get_kinematic_model(const kinematics_options& options = {}) {
        return get_kinematic_model(options, {});
    }

    API api() const override;

   protected:
    explicit Gripper(std::string name);

    explicit Gripper(const ResourceConfig& cfg);
};

template <>
struct API::traits<Gripper> {
    static API api();
};

namespace proto_convert_details {

template <>
struct to_proto_impl<Gripper::properties> {
    void operator()(const Gripper::properties&,
                    viam::component::gripper::v1::GetPropertiesResponse*) const;
};

template <>
struct from_proto_impl<viam::component::gripper::v1::GetPropertiesResponse> {
    Gripper::properties operator()(
        const viam::component::gripper::v1::GetPropertiesResponse*) const;
};

}  // namespace proto_convert_details

}  // namespace sdk
}  // namespace viam
