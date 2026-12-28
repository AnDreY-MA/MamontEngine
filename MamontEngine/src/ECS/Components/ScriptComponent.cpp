#include "ECS/Components/ScriptComponent.h"
#include <sol/sol.hpp>
#include "Core/Engine.h"
#include "Utils/Reflection.h"
#include "Core/Log.h"

namespace MamontEngine
{
    IMPLEMENT_REFLECT_COMPONENT(ScriptComponent, "ScriptComponent")
    {
        meta.base<Component>();
        meta.data<&ScriptComponent::ScriptAsset, entt::as_ref_t>("Script"_hs).custom<EAssetType>(EAssetType::Script);
    }
    FINISH_REFLECT()
}