#include "Core/CameraSystem.h"
#include "ECS/Scene.h"
#include <ECS/Components/TransformComponent.h>
#include <ECS/Components/CameraComponent.h>

namespace MamontEngine
{
    void CameraSystem::SceneStart(Scene &scene)
    {
        m_ViewTarget = FindSceneCamera(scene);
    }

    void CameraSystem::SceneStop()
    {
        m_ViewTarget = entt::null;
    }
    
    void CameraSystem::Update(Scene &scene, const VkExtent2D &extent, float deltaTime)
    {
        if (scene.IsSimulated())
        {
            if (!IsValidCamera(scene, m_ViewTarget))
            {
                m_ViewTarget = FindSceneCamera(scene);
            }

            if (IsValidCamera(scene, m_ViewTarget))
            {
                auto &registry = scene.GetRegistry();

                const auto &transform = registry.get<TransformComponent>(m_ViewTarget);

                auto &camera = registry.get<CameraComponent>(m_ViewTarget).GetCamera();

                camera.SetPosition(transform.GetPosition());
                camera.SetRotation(transform.GetRotation());
                camera.UpdateProjection(extent);

                return;
            }
        }

        m_EditorCamera.Update(deltaTime);
        m_EditorCamera.UpdateProjection(extent);
    }

    const Camera &CameraSystem::GetActiveCamera(const Scene &scene) const
    {
        if (scene.IsSimulated() && IsValidCamera(scene, m_ViewTarget))
        {
            return scene.GetRegistry().get<CameraComponent>(m_ViewTarget).GetCamera();
        }

        return m_EditorCamera;
    }

    bool CameraSystem::SetViewTarget(const Scene &scene, entt::entity entity)
    {
        if (!IsValidCamera(scene, entity))
            return false;

        m_ViewTarget = entity;

        return true;
    }

    entt::entity CameraSystem::FindSceneCamera(const Scene &scene) const
    {
        const auto &registry = scene.GetRegistry();

        const auto cameras = registry.view<const TransformComponent, const CameraComponent>();

        entt::entity fallback = entt::null;

        for (auto &&[entity, transform, camera] : cameras.each())
        {
            if (camera.IsViewTarget())
                return entity;

            if (fallback == entt::null)
                fallback = entity;
        }

        return fallback;
    }

    bool CameraSystem::IsValidCamera(const Scene &scene, entt::entity entity) const
    {
        const auto &registry = scene.GetRegistry();

        return registry.valid(entity) && registry.all_of<TransformComponent, CameraComponent>(entity);
    }
} // namespace MamontEngine