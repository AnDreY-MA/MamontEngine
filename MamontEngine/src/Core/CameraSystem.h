#pragma once

#include "Core/Camera.h"
#include <entt/entt.hpp>

namespace MamontEngine
{
    class Scene;

    class CameraSystem
    {
    public:
        void SceneStart(Scene &scene);
        void SceneStop();

        void Update(Scene &scene, const VkExtent2D &extent, float deltaTime);

        Camera &GetEditorCamera() noexcept
        {
            return m_EditorCamera;
        }

        const Camera &GetActiveCamera(const Scene &scene) const;

        bool SetViewTarget(const Scene &scene, entt::entity entity);

        [[nodiscard]] entt::entity GetViewTarget() const noexcept;

    private:
        entt::entity FindSceneCamera(const Scene &scene) const;

        bool IsValidCamera(const Scene &scene, entt::entity entity) const;

    private:
        Camera m_EditorCamera;

        entt::entity m_ViewTarget{entt::null};
    };
} // namespace MamontEngine
