#include "BoxCollisionComponent.h"
#include "Utils/Reflection.h"

namespace MamontEngine
{
    IMPLEMENT_REFLECT_COMPONENT(BoxCollisionComponent, "Box Collision Component")
    {
        meta.base<Component>();
        meta.data<&BoxCollisionComponent::Box, entt::as_ref_t>("Box");
    }
    FINISH_REFLECT()

}