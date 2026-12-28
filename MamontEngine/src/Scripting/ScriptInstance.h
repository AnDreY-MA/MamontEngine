#pragma once

#include "Scripting/Script.h"
#include "ECS/Entity.h"
#include <sol/forward.hpp>
#include <sol/sol.hpp>

namespace MamontEngine
{
    class ScriptInstance
	{
    public:
        ScriptInstance()  = default;
        ~ScriptInstance() = default;

        ScriptInstance(const ScriptInstance &)            = delete;
        ScriptInstance &operator=(const ScriptInstance &) = delete;

        ScriptInstance(ScriptInstance &&) noexcept            = default;
        ScriptInstance &operator=(ScriptInstance &&) noexcept = default;

        bool Initialize(sol::state &luaState, const Script &script, Entity owner);

        void BeginPlay();
        void Update(float deltaTime);
        void EndPlay();

        [[nodiscard]]
        bool IsInitialized() const noexcept
        {
            return m_Initialized;
        }
    
    private:
        template <typename... Args>
        bool CallFunction(const sol::protected_function &function, std::string_view functionName, Args&&... args);

    private:
        sol::environment m_Environment;
        sol::table       m_Table;

        sol::protected_function m_OnBegin;
        sol::protected_function m_OnUpdate;
        sol::protected_function m_OnEnd;

        Entity m_Owner;
        bool   m_Initialized{false};
	};

    struct ScriptInstanceKey
    {
        Scene       *ScenePtr{nullptr};
        entt::entity Entity{entt::null};

        bool operator==(const ScriptInstanceKey &) const = default;
    };

    struct ScriptInstanceKeyHash
    {
        size_t operator()(const ScriptInstanceKey &key) const noexcept
        {
            const size_t sceneHash  = std::hash<Scene *>{}(key.ScenePtr);
            const size_t entityHash = std::hash<entt::entity>{}(key.Entity);

            return sceneHash ^ (entityHash << 1);
        }
    };
}