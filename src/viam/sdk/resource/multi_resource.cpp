#include <viam/sdk/resource/multi_resource.hpp>

namespace viam {
namespace sdk {

MultiResourceBase::~MultiResourceBase() = default;

std::vector<MultiResourceBase::subresource> subresources_of(Resource& resource) {
    if (auto* multi = dynamic_cast<MultiResourceBase*>(&resource)) {
        return multi->subresources();
    }

    return {{resource}};
}

Stoppable* stoppable_of(Resource& resource) {
    if (auto* multi = dynamic_cast<MultiResourceBase*>(&resource)) {
        return multi->stoppable();
    }

    return dynamic_cast<Stoppable*>(&resource);
}

std::vector<API> apis_of(const std::shared_ptr<Resource>& resource) {
    std::vector<API> apis;
    for (const MultiResourceBase::subresource& sub : subresources_of(*resource)) {
        apis.push_back(sub.api());
    }
    return apis;
}

}  // namespace sdk
}  // namespace viam
