#pragma once

#include <string>

#include <grpcpp/support/status.h>

#include <viam/api/common/v1/common.pb.h>

#include <viam/sdk/common/exception.hpp>
#include <viam/sdk/common/kinematics.hpp>
#include <viam/sdk/common/proto_value.hpp>

namespace viam {
namespace sdk {
namespace impl {

/// @brief Put a component's model on a GetKinematics response, named for the resource whatever
/// name it came with, since that is what a client addresses it by. Mesh bytes go out as the
/// component returned them, so leaving out the ones a request did not ask for is up to the
/// component.
void set_response_model(const KinematicModel& model,
                        const std::string& resource_name,
                        common::v1::GetKinematicsResponse* response);

/// @brief Answer a GetKinematics request for any component with a get_kinematic_model method.
/// @return OK with the typed model, OK with the raw file alone if the component has no typed
/// model but still serves the deprecated get_kinematics, and unimplemented if it has neither.
/// @throws Whatever the component throws, other than not supported.
template <typename Helper, typename Component>
::grpc::Status serve_kinematics(Helper& helper,
                                Component& component,
                                const common::v1::GetKinematicsRequest& request,
                                common::v1::GetKinematicsResponse* response) {
    const ProtoStruct extra = helper.getExtra();
    bool has_raw_file = false;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    // only some components have the deprecated get_kinematics, and its base version throws not
    // supported. For implementations that still override it, the raw byte fields go over the
    // wire to serve an older viam-server or older clients that predate the typed model.
    if constexpr (requires { component->get_kinematics(extra); }) {
        try {
            *response = to_proto(component->get_kinematics(extra));
            has_raw_file = true;
        } catch (const Exception& xcp) {
            if (xcp.condition() != ErrorCondition::k_not_supported) {
                throw;
            }
        }
    }
#pragma GCC diagnostic pop
    const kinematics_options options{request.include_collision_meshes(),
                                     request.include_visual_meshes()};
    KinematicModel model;
    try {
        model = component->get_kinematic_model(options, extra);
    } catch (const Exception& xcp) {
        if (xcp.condition() != ErrorCondition::k_not_supported) {
            throw;
        }
        // an implementation with no typed model says so with not supported. If it still serves
        // the raw file we send that alone, since failing the call here would throw away
        // kinematics the client can use. With neither to serve we answer unimplemented, which
        // viam-server knows how to fall back from, for a gripper by using its geometries.
        if (has_raw_file) {
            return ::grpc::Status::OK;
        }
        return helper.fail(::grpc::UNIMPLEMENTED, xcp.what());
    }
    set_response_model(model, component->name(), response);
    return ::grpc::Status::OK;
}

}  // namespace impl
}  // namespace sdk
}  // namespace viam
