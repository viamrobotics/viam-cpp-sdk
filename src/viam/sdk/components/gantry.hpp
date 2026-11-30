/// @file components/gantry.hpp
///
/// @brief Defines a `Gantry` component
#pragma once

#include <viam/sdk/common/kinematics.hpp>
#include <viam/sdk/resource/stoppable.hpp>

namespace viam {
namespace sdk {

/// @defgroup Gantry Classes related to the Gantry component

/// @class Gantry gantry.hpp "components/gantry.hpp"
/// @brief A `Gantry` represents a physical gantry and can be used for controlling gantries of N
/// axes.
/// @ingroup Gantry
///
/// This acts as an abstract parent class to be inherited from by any drivers representing
/// specific gantry implementations. This class cannot be used on its own.
class Gantry : public Component, public Stoppable {
   public:
    /// @struct movement_coordinate
    /// @brief A coordinate for moving a single axis of a gantry to a desired position at a
    /// requested speed.
    struct movement_coordinate {
        /// @brief A position for the axis of the gantry to move to, in millimeters.
        double position_mm = 0.0;

        /// @brief A speed in millimeters per second for the gantry to move at respective to the
        /// axis.
        double speed_mm_per_sec = 0.0;
    };

    /// @brief Get the positions of the axes of the gantry in millimeters.
    inline std::vector<double> get_position() {
        return get_position({});
    }

    /// @brief Get the positions of the axes of the gantry in millimeters.
    /// @param extra Any additional arguments to the method
    virtual std::vector<double> get_position(const ProtoStruct& extra) = 0;

    /// @brief Move the axes of the gantry to the desired positions (mm) at the requested speeds
    /// (mm/sec).
    /// @param coordinates A vector whose entries represent the position and speed pairs for each
    /// axis.
    inline void move_to_position(const std::vector<movement_coordinate>& coordinates) {
        move_to_position(coordinates, {});
    }

    /// @brief Move the axes of the gantry to the desired positions (mm) at the requested speeds
    /// (mm/sec).
    /// @param coordinates A vector whose entries represent the position and speed pairs for each
    /// axis.
    /// @param extra Any additional arguments to the method
    virtual void move_to_position(const std::vector<movement_coordinate>& coordinates,
                                  const ProtoStruct& extra) = 0;

    /// @brief Run the homing sequence of the gantry to re-calibrate the axes with respect to the
    /// limit switches.
    /// @return Whether the gantry has run the homing sequence successfully.
    inline bool home() {
        return home({});
    }

    /// @brief Run the homing sequence of the gantry to re-calibrate the axes with respect to the
    /// limit switches.
    /// @param extra Any additional arguments to the method
    /// @return Whether the gantry has run the homing sequence successfully.
    virtual bool home(const ProtoStruct& extra) = 0;

    /// @brief Get the lengths of the axes of the gantry in millimeters.
    inline std::vector<double> get_lengths() {
        return get_lengths({});
    }

    /// @brief Get the lengths of the axes of the gantry in millimeters.
    /// @param extra Any additional arguments to the method
    virtual std::vector<double> get_lengths(const ProtoStruct& extra) = 0;

    /// @brief Reports if the gantry is in motion.
    virtual bool is_moving() = 0;

    /// @brief Get the status of the gantry.
    /// @return A `ProtoStruct` containing the status of the gantry.
    virtual ProtoStruct get_status() = 0;

    /// @brief Send/receive arbitrary commands to the resource.
    /// @param Command the command to execute.
    /// @return The result of the executed command.
    virtual ProtoStruct do_command(const ProtoStruct& command) = 0;

    /// @brief Returns `GeometryConfig`s associated with the calling gantry
    inline std::vector<GeometryConfig> get_geometries() {
        return get_geometries({});
    }

    /// @brief Returns `GeometryConfig`s associated with the calling gantry
    /// @param extra Any additional arguments to the method
    virtual std::vector<GeometryConfig> get_geometries(const ProtoStruct& extra) = 0;

    /// @brief Get the kinematic model of the gantry.
    /// @param options Which mesh payloads to include in the response.
    /// @param extra Any additional arguments to the method.
    /// @return The gantry's links, joints and output frames.
    /// @throws Exception with ErrorCondition::k_not_supported from an implementation that has no
    /// typed model to serve. The server then sends the raw file from get_kinematics alone if
    /// that is overridden, and answers unimplemented if it is not.
    virtual KinematicModel get_kinematic_model(const kinematics_options& options,
                                               const ProtoStruct& extra) = 0;

    /// @brief Get the kinematic model of the gantry.
    /// @param options Which mesh payloads to include in the response.
    /// @return The gantry's links, joints and output frames.
    inline KinematicModel get_kinematic_model(const kinematics_options& options = {}) {
        return get_kinematic_model(options, {});
    }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    /// @brief Get the kinematics data associated with the gantry as a raw file.
    /// @param extra Any additional arguments to the method.
    /// @return A variant of kinematics data; URDF variants may include meshes by filepath.
    /// @throws Exception with `ErrorCondition::k_not_supported` unless overridden.
    [[deprecated("use get_kinematic_model")]] virtual KinematicsData get_kinematics(
        const ProtoStruct& extra);

    /// @brief Get the kinematics data associated with the gantry as a raw file.
    /// @return A variant of kinematics data, with the type indicating the format of the data.
    [[deprecated("use get_kinematic_model")]] KinematicsData get_kinematics();
#pragma GCC diagnostic pop

    API api() const override;

   protected:
    using Component::Component;
};

template <>
struct API::traits<Gantry> {
    static API api();
};

}  // namespace sdk
}  // namespace viam
