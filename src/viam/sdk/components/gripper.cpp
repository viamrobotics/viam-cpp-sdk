#include <viam/sdk/components/gripper.hpp>

#include <viam/api/component/gripper/v1/gripper.pb.h>

namespace viam {
namespace sdk {

API Gripper::api() const {
    return API::get<Gripper>();
}

API API::traits<Gripper>::api() {
    return {kRDK, kComponent, "gripper"};
}

Gripper::Gripper(std::string name) : Component(std::move(name)) {}

Gripper::Gripper(const ResourceConfig& cfg) : Component(cfg) {}

namespace proto_convert_details {

void to_proto_impl<Gripper::properties>::operator()(
    const Gripper::properties& self,
    viam::component::gripper::v1::GetPropertiesResponse* proto) const {
    proto->set_percent_open_supported(self.percent_open_supported);
}

Gripper::properties
from_proto_impl<viam::component::gripper::v1::GetPropertiesResponse>::operator()(
    const viam::component::gripper::v1::GetPropertiesResponse* proto) const {
    Gripper::properties result;
    result.percent_open_supported = proto->percent_open_supported();
    return result;
}

}  // namespace proto_convert_details

}  // namespace sdk
}  // namespace viam
