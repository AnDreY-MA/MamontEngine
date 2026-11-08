#include "ECS/Components/SpotLightComponent.h"
#include "Utils/Reflection.h"

namespace MamontEngine
{
    IMPLEMENT_REFLECT_COMPONENT(SpotLightComponent, "SpotLightComponent")
    {
        meta.base<LightComponent>();
        meta.data<&SpotLightComponent::Color>("Color");
        meta.data<&SpotLightComponent::Intensity, entt::as_ref_t>("Intensity");
        meta.data<&SpotLightComponent::Radius, entt::as_ref_t>("Radius");
        meta.data<&SpotLightComponent::InnerAngle, entt::as_ref_t>("InnerAngle");
        meta.data<&SpotLightComponent::OuterAngle, entt::as_ref_t>("OuterAngle");
    }
    FINISH_REFLECT()
} // namespace MamontEngine
