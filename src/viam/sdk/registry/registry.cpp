#include <viam/sdk/registry/registry.hpp>

#include <exception>
#include <memory>
#include <string>
#include <unordered_map>

#include <google/protobuf/descriptor.h>
#include <google/protobuf/struct.pb.h>
#include <grpcpp/channel.h>
#include <grpcpp/ext/proto_server_reflection_plugin.h>

#include <viam/sdk/common/exception.hpp>
#include <viam/sdk/common/private/instance.hpp>
#include <viam/sdk/components/private/arm_client.hpp>
#include <viam/sdk/components/private/arm_server.hpp>
#include <viam/sdk/components/private/audio_in_client.hpp>
#include <viam/sdk/components/private/audio_in_server.hpp>
#include <viam/sdk/components/private/audio_out_client.hpp>
#include <viam/sdk/components/private/audio_out_server.hpp>
#include <viam/sdk/components/private/base_client.hpp>
#include <viam/sdk/components/private/base_server.hpp>
#include <viam/sdk/components/private/board_client.hpp>
#include <viam/sdk/components/private/board_server.hpp>
#include <viam/sdk/components/private/button_client.hpp>
#include <viam/sdk/components/private/button_server.hpp>
#include <viam/sdk/components/private/camera_client.hpp>
#include <viam/sdk/components/private/camera_server.hpp>
#include <viam/sdk/components/private/encoder_client.hpp>
#include <viam/sdk/components/private/encoder_server.hpp>
#include <viam/sdk/components/private/gantry_client.hpp>
#include <viam/sdk/components/private/gantry_server.hpp>
#include <viam/sdk/components/private/generic_client.hpp>
#include <viam/sdk/components/private/generic_server.hpp>
#include <viam/sdk/components/private/gripper_client.hpp>
#include <viam/sdk/components/private/gripper_server.hpp>
#include <viam/sdk/components/private/motor_client.hpp>
#include <viam/sdk/components/private/motor_server.hpp>
#include <viam/sdk/components/private/movement_sensor_client.hpp>
#include <viam/sdk/components/private/movement_sensor_server.hpp>
#include <viam/sdk/components/private/pose_tracker_client.hpp>
#include <viam/sdk/components/private/pose_tracker_server.hpp>
#include <viam/sdk/components/private/power_sensor_client.hpp>
#include <viam/sdk/components/private/power_sensor_server.hpp>
#include <viam/sdk/components/private/sensor_client.hpp>
#include <viam/sdk/components/private/sensor_server.hpp>
#include <viam/sdk/components/private/servo_client.hpp>
#include <viam/sdk/components/private/servo_server.hpp>
#include <viam/sdk/components/private/switch_client.hpp>
#include <viam/sdk/components/private/switch_server.hpp>
#include <viam/sdk/resource/resource.hpp>
#include <viam/sdk/resource/resource_api.hpp>
#include <viam/sdk/services/private/discovery_client.hpp>
#include <viam/sdk/services/private/discovery_server.hpp>
#include <viam/sdk/services/private/framesystem_client.hpp>
#include <viam/sdk/services/private/generic_client.hpp>
#include <viam/sdk/services/private/generic_server.hpp>
#include <viam/sdk/services/private/mlmodel_client.hpp>
#include <viam/sdk/services/private/mlmodel_server.hpp>
#include <viam/sdk/services/private/motion_client.hpp>
#include <viam/sdk/services/private/motion_server.hpp>
#include <viam/sdk/services/service.hpp>

namespace viam {
namespace sdk {

ResourceServerRegistration::ResourceServerRegistration(
    const google::protobuf::ServiceDescriptor* service_descriptor)
    : service_descriptor_(service_descriptor) {}

ResourceServerRegistration::~ResourceServerRegistration() = default;
ResourceClientRegistration::~ResourceClientRegistration() = default;

ModelRegistration::ModelRegistration(
    API api,
    Model model,
    std::function<std::shared_ptr<Resource>(Dependencies, ResourceConfig)> constructor)
    : construct_resource(throw_on_null(std::move(constructor))),
      validate(default_validator),
      model_(std::move(model)),
      apis_{std::move(api)} {}

ModelRegistration::ModelRegistration(
    API api,
    Model model,
    std::function<std::shared_ptr<Resource>(Dependencies, ResourceConfig)> constructor,
    std::function<std::vector<std::string>(ResourceConfig)> validator)
    : construct_resource(throw_on_null(std::move(constructor))),
      validate(std::move(validator)),
      model_(std::move(model)),
      apis_{std::move(api)} {}

const API& ModelRegistration::api() const {
    return apis_.front();
};

const std::vector<API>& ModelRegistration::apis() const {
    return apis_;
}

const Model& ModelRegistration::model() const {
    return model_;
};

std::function<std::shared_ptr<Resource>(Dependencies, ResourceConfig)>
ModelRegistration::throw_on_null(
    std::function<std::shared_ptr<Resource>(Dependencies, ResourceConfig)> constructor) {
    return [constructor = std::move(constructor)](Dependencies deps, ResourceConfig cfg) {
        std::string name = cfg.name();
        std::shared_ptr<Resource> resource = constructor(std::move(deps), std::move(cfg));
        if (!resource) {
            throw Exception("constructor returned null for resource " + name);
        }
        return resource;
    };
}

Resource& ModelRegistration::subresource_serving(MultiResourceBase& multi, const API& api) {
    for (const MultiResourceBase::subresource& sub : multi.subresources()) {
        if (sub.api() == api) {
            return sub.resource;
        }
    }

    throw Exception("constructed resource does not serve API " + api.to_string());
}

Registry& Registry::get() {
    static Registry& result = Instance::current(Instance::Creation::open_existing).impl_->registry;

    return result;
}

void Registry::register_model(std::shared_ptr<const ModelRegistration> resource) {
    // viam-server treats a model offered under several APIs as one resource serving all of them,
    // which only a single registration of a MultiResource provides.
    for (const auto& registered : resources_) {
        if (registered.second->model() == resource->model()) {
            throw Exception(ErrorCondition::k_duplicate_registration,
                            "Cannot register model " + resource->model().to_string() +
                                " as it has already been registered; to serve one model under "
                                "several APIs, register a single MultiResource");
        }
    }

    for (const API& api : resource->apis()) {
        resources_.emplace(api.to_string() + "/" + resource->model().to_string(), resource);
    }
}

void Registry::register_resource_server_(
    API api, std::shared_ptr<ResourceServerRegistration> resource_registration) {
    if (server_apis_.find(api) != server_apis_.end()) {
        const std::string err =
            "Cannot register server API" + api.to_string() + " as it has already been registered";
        throw Exception(ErrorCondition::k_duplicate_registration, err);
    }

    server_apis_.emplace(std::move(api), std::move(resource_registration));
}

void Registry::register_resource_client_(
    API api, std::shared_ptr<ResourceClientRegistration> resource_registration) {
    if (client_apis_.find(api) != client_apis_.end()) {
        const std::string err =
            "Cannot register client API" + api.to_string() + " as it has already been registered";
        throw Exception(ErrorCondition::k_duplicate_registration, err);
    }

    client_apis_.emplace(std::move(api), std::move(resource_registration));
}

std::shared_ptr<const ModelRegistration> Registry::lookup_model_inlock_(
    const std::string& name, const std::lock_guard<std::mutex>&) const {
    if (resources_.find(name) == resources_.end()) {
        return nullptr;
    }

    return resources_.at(name);
}

std::shared_ptr<const ModelRegistration> Registry::lookup_model(const std::string& name) const {
    const std::lock_guard<std::mutex> lock(lock_);
    return lookup_model_inlock_(name, lock);
}

std::shared_ptr<const ModelRegistration> Registry::lookup_model(const API& api,
                                                                const Model& model) const {
    const std::lock_guard<std::mutex> lock(lock_);
    const std::string name = api.to_string() + "/" + model.to_string();
    return lookup_model_inlock_(name, lock);
}

std::shared_ptr<const ResourceServerRegistration> Registry::lookup_resource_server(
    const API& api) const {
    const std::lock_guard<std::mutex> lock(lock_);
    if (server_apis_.find(api) == server_apis_.end()) {
        return nullptr;
    }

    return server_apis_.at(api);
}

std::shared_ptr<const ResourceClientRegistration> Registry::lookup_resource_client(
    const API& api) const {
    const std::lock_guard<std::mutex> lock(lock_);
    if (client_apis_.find(api) == client_apis_.end()) {
        return nullptr;
    }

    return client_apis_.at(api);
}

const google::protobuf::ServiceDescriptor* Registry::get_service_descriptor_(
    const char* service_full_name) {
    const google::protobuf::DescriptorPool* p = google::protobuf::DescriptorPool::generated_pool();
    const google::protobuf::ServiceDescriptor* sd = p->FindServiceByName(service_full_name);
    if (!sd) {
        throw Exception("Unable to get service descriptor");
    }
    return sd;
}

const std::unordered_map<API, std::shared_ptr<const ResourceServerRegistration>>&
Registry::registered_resource_servers() const {
    return server_apis_;
}

const std::unordered_map<std::string, std::shared_ptr<const ModelRegistration>>&
Registry::registered_models() const {
    return resources_;
}

const google::protobuf::ServiceDescriptor* ResourceServerRegistration::service_descriptor() const {
    return service_descriptor_;
}

void Registry::register_resources() {
    // Register all components
    register_resource<impl::ArmClient, impl::ArmServer>();
    register_resource<impl::AudioInClient, impl::AudioInServer>();
    register_resource<impl::AudioOutClient, impl::AudioOutServer>();
    register_resource<impl::BaseClient, impl::BaseServer>();
    register_resource<impl::BoardClient, impl::BoardServer>();
    register_resource<impl::ButtonClient, impl::ButtonServer>();
    register_resource<impl::CameraClient, impl::CameraServer>();
    register_resource<impl::EncoderClient, impl::EncoderServer>();
    register_resource<impl::GantryClient, impl::GantryServer>();
    register_resource<impl::GenericComponentClient, impl::GenericComponentServer>();
    register_resource<impl::GripperClient, impl::GripperServer>();
    register_resource<impl::MotorClient, impl::MotorServer>();
    register_resource<impl::MovementSensorClient, impl::MovementSensorServer>();
    register_resource<impl::PoseTrackerClient, impl::PoseTrackerServer>();
    register_resource<impl::PowerSensorClient, impl::PowerSensorServer>();
    register_resource<impl::SensorClient, impl::SensorServer>();
    register_resource<impl::ServoClient, impl::ServoServer>();
    register_resource<impl::SwitchClient, impl::SwitchServer>();

    // Register all services
    register_resource<impl::DiscoveryClient, impl::DiscoveryServer>();
    // The frame system has no server side here: its RPCs are served by viam-server's
    // RobotService, so there is nothing for a module to host and only the client is registered.
    register_resource_client<impl::FrameSystemClient>();
    register_resource<impl::GenericServiceClient, impl::GenericServiceServer>();
    register_resource<impl::MLModelServiceClient, impl::MLModelServiceServer>();
    register_resource<impl::MotionClient, impl::MotionServer>();
}

void Registry::initialize() {
    register_resources();
    grpc::reflection::InitProtoReflectionServerBuilderPlugin();
}

}  // namespace sdk
}  // namespace viam
