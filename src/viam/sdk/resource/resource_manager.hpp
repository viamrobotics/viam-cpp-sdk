/// @file resource/resource_manager.hpp
///
/// @brief Defines a general-purpose resource manager.
#pragma once

#include <memory>
#include <mutex>
#include <type_traits>
#include <unordered_map>

#include <viam/sdk/resource/resource.hpp>
#include <viam/sdk/resource/resource_api.hpp>

namespace viam {
namespace sdk {

/// @class ResourceManager
/// @brief Defines a resource manager for use by anything that tracks resources.
class ResourceManager {
   public:
    ResourceManager() = default;

    /// @brief Returns the resource registered under @p name.
    /// @param name The API, remote and name of the desired resource; all must match.
    /// @return The resource, or null if there is no such resource.
    std::shared_ptr<Resource> resource(const Name& name);

    /// @brief Returns a resource after dynamically downcasting to `T`.
    /// @param name of the desired resource.
    /// @return The resource, or null if `resource(name)` is null or is not a `T`.
    template <typename T>
    std::shared_ptr<T> resource(const Name& name) {
        static_assert(std::is_base_of<Resource, T>::value, "T is not derived from Resource");
        return std::dynamic_pointer_cast<T>(resource(name));
    }

    /// @brief Replaces all resources in the manager.
    /// @param resources The resources to replace with.
    void replace_all(const std::unordered_map<Name, std::shared_ptr<Resource>>& resources);

    /// @brief Adds a single resource to the manager.
    /// @param name The name of the resource.
    /// @param resource The resource being added.
    /// @throws `Exception` if @p name is already in use or its name part is empty.
    void add(const Name& name, std::shared_ptr<Resource> resource);

    /// @brief Remodes a single resource from the manager.
    /// @param name The name of the resource to remove.
    void remove(const Name& name);

    /// @brief Returns a reference to the existing resources within the manager.
    const std::unordered_map<Name, std::shared_ptr<Resource>>& resources() const;

   private:
    std::mutex lock_;
    std::unordered_map<Name, std::shared_ptr<Resource>> resources_;

    void do_add(const Name& name, std::shared_ptr<Resource> resource);
    void do_remove(const Name& name);
};

}  // namespace sdk
}  // namespace viam
