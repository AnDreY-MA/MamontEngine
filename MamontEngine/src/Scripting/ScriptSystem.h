#pragma once

#include "Scripting/ScriptInstance.h"

namespace sol
{
    class state;
}

namespace MamontEngine
{
    class Scene;

    class ScriptSystem
    {
    public:
        ScriptSystem();
        ~ScriptSystem();

        void OnSceneStart(Scene &scene);
        void OnSceneUpdate(Scene &scene, float deltaTime);
        void OnSceneStop(Scene &scene);

        void OnScriptAdded(Scene &scene, entt::entity entity);
        void OnScriptRemoved(Scene &scene, entt::entity entity);

        inline sol::state &GetState() { return *m_State; }

    private:
        using ScriptInstances = std::unordered_map<entt::entity, ScriptInstance>;

        struct SceneRuntime
        {
            ScriptInstances                  Instances;
            std::unordered_set<entt::entity> PendingAdditions;
            std::unordered_set<entt::entity> PendingRemovals;
        };

        void CreateInstance(Scene &scene, SceneRuntime &runtime, entt::entity entity);

        void DestroyInstance(SceneRuntime &runtime, entt::entity entity);

        void ProcessPendingOperations(Scene &scene, SceneRuntime &runtime);


    private:

        sol::state *m_State{nullptr};
        std::unordered_map<Scene *, SceneRuntime>    m_Scenes;
    };
}