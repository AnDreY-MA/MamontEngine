#pragma once

#include <entt/entt.hpp>
#include "Core/UID.h"
#include "Core/Camera.h"
#include "Utils/Serializer.h"
#include "ECS/Components/MeshComponent.h"
#include <cereal/cereal.hpp>
#include <cereal/archives/portable_binary.hpp>
#include "Core/JobSystem.h"

namespace MamontEngine
{
    class Entity;
    struct VkContextDevice;

	class Scene
    {
    public:
        explicit Scene();

        ~Scene();

        void Save();
        void Load();

        Entity CreateEntity(std::string_view inName = std::string_view());

        void StartScene();
        void StopScene();

        void Update(const float deltaTime);

        template <typename T>
        void RemoveComponent(Entity inEntity)
        {
            m_Registry.remove<T>(inEntity);
        }
        template <>
        void RemoveComponent<MeshComponent>(Entity inEntity);

        void DestroyEntity(Entity inEntity);

        entt::registry &GetRegistry()
        {
            return m_Registry;
        }

        const entt::registry &GetRegistry() const
        {
            return m_Registry;
        }
        Entity GetEntity(UID Id);

        inline bool IsSimulated() const { return !m_IsPaused; }
        void SelectEntity(entt::entity inEntity)
        {
            m_EntitySelected = inEntity;
        }

        inline entt::entity GetSelectedEntity() const
        {
            return m_EntitySelected;
        }

    private:
        Entity CreateEntity(UID inId, std::string_view inName);

        void Clear();

        bool Save(std::string_view inFile);

        bool Load(std::string_view inFile);

        void OnEntityDestroyed(entt::registry &registry, entt::entity entity);
        void OnTransformUpdated(entt::registry &registry, entt::entity entity);

        void OnScriptCompAdded(entt::registry &registry, entt::entity entity);


    private:
        entt::registry     m_Registry;
        JobSystem::Context updateContext;

        entt::entity m_EntitySelected{entt::null};

        bool m_IsPaused{true};

        friend class Entity;
        friend class SceneHierarchyPanel;
        //friend void SceneHierarchyPanel::SelectEntity(const Entity &);

        template <typename Archive>
        friend void save(Archive &archive, const Scene &scene)
        {
        }

        template <typename Archive>
        friend void load(Archive& archive, Scene& scene)
        {

        }
    
	};

} // namespace MamontEngine
