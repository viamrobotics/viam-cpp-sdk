/// @file resource/multi_resource.hpp
///
/// @brief Defines `MultiResource`, a base class for one resource which serves several APIs.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <boost/callable_traits/class_of.hpp>

#include <viam/sdk/config/resource.hpp>
#include <viam/sdk/resource/resource.hpp>
#include <viam/sdk/resource/resource_api.hpp>
#include <viam/sdk/resource/stoppable.hpp>

namespace viam {
namespace sdk {

/// @class MultiResourceBase multi_resource.hpp "resource/multi_resource.hpp"
/// @brief Type-erased view of a resource which serves several APIs under one name.
class MultiResourceBase {
   public:
    /// @brief The part of a multi-API resource which serves a single API.
    struct subresource {
        std::reference_wrapper<Resource> resource;

        /// @brief Returns the API which `resource` serves.
        API api() const {
            return resource.get().api();
        }
    };

    virtual ~MultiResourceBase();

    /// @brief Returns one entry per API served.
    virtual std::vector<subresource> subresources() = 0;

    /// @brief Returns the resource as a `Stoppable`, or null if no part of it is one.
    /// @remark Where several parts are `Stoppable`, registration requires a single `stop` override
    /// in the most derived class, so stopping through any one part stops the whole resource.
    virtual Stoppable* stoppable() = 0;
};

/// @brief Returns the parts of @p resource, one per API served.
/// @param resource Any resource, including any single part of a `MultiResourceBase`.
/// @return The subresources of a `MultiResourceBase`, otherwise one entry for @p resource itself.
std::vector<MultiResourceBase::subresource> subresources_of(Resource& resource);

/// @brief Reports the APIs served by @p resource.
/// @return One API per entry of `subresources_of(*resource)`.
std::vector<API> apis_of(const std::shared_ptr<Resource>& resource);

/// @brief Returns @p resource as a `Stoppable`, or null if it is not one.
/// @param resource Any resource, including any single part of a `MultiResourceBase`.
Stoppable* stoppable_of(Resource& resource);

/// @brief Extracts the part of a possibly multi-API resource which is a `T`.
/// @tparam T An API class such as `Sensor`.
/// @return A pointer sharing ownership with @p resource, or null if no part of it is a `T`.
template <typename T>
std::shared_ptr<T> as_type(const std::shared_ptr<Resource>& resource) {
    if (!resource) {
        return nullptr;
    }

    for (const MultiResourceBase::subresource& sub : subresources_of(*resource)) {
        if (auto* typed = dynamic_cast<T*>(&sub.resource.get())) {
            return {resource, typed};
        }
    }

    return nullptr;
}

namespace multi_resource_detail {

// `&R::api` names the class which declares the final `api()`, not `R` itself.
template <typename R>
using api_class = boost::callable_traits::class_of_t<decltype(&R::api)>;

template <typename R>
API api_of() {
    static_assert(!std::is_same_v<api_class<R>, Resource>,
                  "cannot deduce an API: type does not derive from an API class such as Sensor");
    return API::get<api_class<R>>();
}

template <typename R>
Stoppable* as_stoppable(R* resource) {
    if constexpr (std::is_base_of_v<Stoppable, R>) {
        return resource;
    } else {
        return nullptr;
    }
}

}  // namespace multi_resource_detail

/// @class MultiResource multi_resource.hpp "resource/multi_resource.hpp"
/// @brief Base class for a single resource which serves the API of each of its bases.
///
/// Each of `R, Rs...` is an API class such as `Sensor`, or a class derived from one. All bases are
/// constructed from the same `ResourceConfig`, so they share one name and one log channel.
///
/// Each base keeps its own `api()` and `get_resource_name()`, so a call on the derived class must
/// name the base, as in `x.Sensor::api()`.
///
/// A method declared with the same signature and return type by several bases, such as
/// `do_command`, is overridden once in the derived class. Where two bases declare the same
/// signature with different return types, as with `Arm::get_properties` and
/// `Motor::get_properties`, override each in an intermediate class and pass those intermediates as
/// the bases:
/// @code
/// struct MyArm : Arm {
///     using Arm::Arm;
///     Arm::properties get_properties(const ProtoStruct& extra) override;
/// };
/// struct MyMotor : Motor {
///     using Motor::Motor;
///     Motor::properties get_properties(const ProtoStruct& extra) override;
/// };
/// class MyMotorArm : public MultiResource<MyArm, MyMotor> { ... };
/// @endcode
///
/// A `MultiResource` does not convert implicitly to `Resource`, but does to `MultiResourceBase`.
template <typename R, typename... Rs>
class MultiResource : public MultiResourceBase, public R, public Rs... {
   public:
    /// @brief Returns the API of each base, in declaration order.
    static std::vector<API> apis() {
        return {multi_resource_detail::api_of<R>(), multi_resource_detail::api_of<Rs>()...};
    }

    std::string name() const override {
        return R::name();
    }

    std::vector<subresource> subresources() override {
        return {subresource_for<R>(), subresource_for<Rs>()...};
    }

    Stoppable* stoppable() override {
        for (Stoppable* part : {multi_resource_detail::as_stoppable<R>(this),
                                multi_resource_detail::as_stoppable<Rs>(this)...}) {
            if (part) {
                return part;
            }
        }

        return nullptr;
    }

   protected:
    explicit MultiResource(const ResourceConfig& cfg) : R(cfg), Rs(cfg)... {}

   private:
    template <typename Base>
    subresource subresource_for() {
        Base* base = this;
        return {*base};
    }
};

}  // namespace sdk
}  // namespace viam
