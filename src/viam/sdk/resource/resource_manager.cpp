#include <viam/sdk/resource/resource_manager.hpp>

#include <exception>
#include <memory>
#include <string>
#include <unordered_map>

#include <viam/sdk/common/exception.hpp>
#include <viam/sdk/log/logging.hpp>
#include <viam/sdk/resource/resource.hpp>
#include <viam/sdk/resource/resource_api.hpp>

namespace viam {
namespace sdk {

std::shared_ptr<Resource> ResourceManager::resource(const Name& name) {
    const std::lock_guard<std::mutex> lock(lock_);

    const auto res_it = resources_.find(name);
    if (res_it == resources_.end()) {
        return nullptr;
    }
    return res_it->second;
}

void ResourceManager::replace_all(
    const std::unordered_map<Name, std::shared_ptr<Resource>>& resources) {
    const std::lock_guard<std::mutex> lock(lock_);
    resources_.clear();

    for (const auto& resource : resources) {
        try {
            do_add(resource.first, resource.second);
        } catch (std::exception& exc) {
            VIAM_SDK_LOG(error) << "Error replacing all resources" << exc.what();
            return;
        }
    }
}

void ResourceManager::do_add(const Name& name, std::shared_ptr<Resource> resource) {
    if (name.name().empty()) {
        throw Exception("Empty name used for resource: " + name.to_string());
    }

    if (!resources_.emplace(name, std::move(resource)).second) {
        throw Exception(ErrorCondition::k_duplicate_resource,
                        "Attempted to add resource that already existed: " + name.to_string());
    }
}

void ResourceManager::add(const Name& name, std::shared_ptr<Resource> resource) {
    const std::lock_guard<std::mutex> lock(lock_);
    do_add(name, std::move(resource));
}

void ResourceManager::do_remove(const Name& name) {
    if (resources_.erase(name) == 0) {
        throw Exception(
            ErrorCondition::k_resource_not_found,
            "Attempted to remove resource " + name.to_string() + " but it didn't exist!");
    }
}

void ResourceManager::remove(const Name& name) {
    const std::lock_guard<std::mutex> lock(lock_);
    try {
        do_remove(name);
    } catch (std::exception& exc) {
        VIAM_SDK_LOG(error) << "unable to remove resource: " << exc.what();
    }
}

const std::unordered_map<Name, std::shared_ptr<Resource>>& ResourceManager::resources() const {
    return resources_;
}

}  // namespace sdk
}  // namespace viam
