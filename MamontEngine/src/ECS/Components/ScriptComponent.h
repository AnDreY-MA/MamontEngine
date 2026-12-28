#pragma once

#include "Component.h"
#include <sol/forward.hpp>
#include "ECS/Entity.h"
#include "Asset/AssetHandle.h"
#include "Scripting/Script.h"

namespace MamontEngine
{
    class Script;

	struct ScriptComponent : public Component
	{
        REFLECT()
    public:
        ScriptComponent() = default;
        ~ScriptComponent()         = default;

        AssetHandle<Script> ScriptAsset;
	};
}

namespace cereal
{
    template<typename Archive>
    void serialize(Archive& ar, MamontEngine::ScriptComponent& scriptComponent)
    {
        ar(cereal::make_nvp("Script", scriptComponent.ScriptAsset));
    }
}