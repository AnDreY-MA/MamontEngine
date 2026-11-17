#include "SceneRenderer.h"
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/transform.hpp>
#include "Core/Engine.h"
#include "Core/Log.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/DirectionLightComponent.h"
#include "ECS/Components/PointLightComponent.h"
#include "ECS/Components/SpotLightComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Scene.h"
#include "Graphics/DebugRenderer.h"
#include "Graphics/Frustum.h"
#include "Graphics/Pass/CascadeShadowPass.h"
#include "Graphics/Pass/SpotShadowPass.h"
#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Graphics/Resources/Models/Model.h"
#include "Physics/Collision/BoxCollision.h"
#include "Physics/Collision/SphereCollision.h"
#include "Utils/Profile.h"
#include "Utils/VkImages.h"
#include "Utils/VkInitializers.h"
#include "Utils/VkPipelines.h"

namespace
{
    std::vector<glm::vec3> GetBoxVertices(const MamontEngine::AABB &aabb)
    {
        std::vector<glm::vec3> vertices;
        vertices.resize(8);

        // Lower
        vertices[0].x = aabb.Min.x;
        vertices[0].y = aabb.Min.y;
        vertices[0].z = aabb.Min.z;

        vertices[1].x = aabb.Min.x;
        vertices[1].z = aabb.Min.z;

        vertices[2].z = aabb.Min.z;

        vertices[3].y = aabb.Min.y;
        vertices[3].z = aabb.Min.z;

        vertices[4].x = aabb.Min.x;
        vertices[4].y = aabb.Min.y;

        vertices[5].x = aabb.Min.x;

        vertices[7].y = aabb.Min.y;

        // Upper
        vertices[1].y = aabb.Max.y;

        vertices[2].x = aabb.Max.x;
        vertices[2].y = aabb.Max.y;

        vertices[3].x = aabb.Max.x;

        vertices[4].z = aabb.Max.z;

        vertices[5].y = aabb.Max.y;
        vertices[5].z = aabb.Max.z;

        vertices[6].x = aabb.Max.x;
        vertices[6].y = aabb.Max.y;
        vertices[6].z = aabb.Max.z;

        vertices[7].x = aabb.Max.x;
        vertices[7].z = aabb.Max.z;

        return vertices;
    }
} // namespace

namespace MamontEngine
{
    constexpr int MAX_RENDER_OBJECTS = 10000;
    SceneRenderer::SceneRenderer(const std::shared_ptr<Scene>             &inScene,
                                 const std::shared_ptr<CascadeShadowPass> &inDirectPass,
                                 const std::shared_ptr<SpotShadowPass>    &inSpotPass)
        : m_Scene(inScene), m_DirectShadowPass(inDirectPass), m_SpotShadowPass(inSpotPass)
    {
        m_EditorCamera = std::make_shared<Camera>();
        m_ActiveCamera = m_EditorCamera;

        m_DrawContext.OpaqueSurfaces.reserve(MAX_RENDER_OBJECTS);
        m_DrawContext.TransparentSurfaces.reserve(MAX_RENDER_OBJECTS / 2);

        auto &registry = m_Scene->GetRegistry();
        registry.on_construct<DirectionLightComponent>().connect<&SceneRenderer::OnDirectLightAdded>(*this);
        registry.on_destroy<DirectionLightComponent>().connect<&SceneRenderer::OnDirectLightRemoved>(*this);
        registry.on_construct<PointLightComponent>().connect<&SceneRenderer::OnPointLightAdded>(*this);
        registry.on_destroy<PointLightComponent>().connect<&SceneRenderer::OnPointLightRemoved>(*this);
        registry.on_construct<SpotLightComponent>().connect<&SceneRenderer::OnSpotLightAdded>(*this);
        registry.on_destroy<SpotLightComponent>().connect<&SceneRenderer::OnSpotLightRemoved>(*this);
    }

    SceneRenderer::~SceneRenderer()
    {
        auto &registry = m_Scene->GetRegistry();
        registry.on_construct<DirectionLightComponent>().disconnect<&SceneRenderer::OnDirectLightAdded>(*this);
        registry.on_destroy<DirectionLightComponent>().disconnect<&SceneRenderer::OnDirectLightRemoved>(*this);
        registry.on_construct<PointLightComponent>().disconnect<&SceneRenderer::OnPointLightAdded>(*this);
        registry.on_destroy<PointLightComponent>().disconnect<&SceneRenderer::OnPointLightRemoved>(*this);
        registry.on_construct<SpotLightComponent>().disconnect<&SceneRenderer::OnSpotLightAdded>(*this);
        registry.on_destroy<SpotLightComponent>().disconnect<&SceneRenderer::OnSpotLightRemoved>(*this);

        m_DrawContext.Clear();
    }

    void SceneRenderer::Render(VkCommandBuffer inCmd, std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor, const RenderPipeline *inRenderPipeline)
    {
        PROFILE_ZONE("SceneRenderer::Render");

        vkCmdBindPipeline(inCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, inRenderPipeline->OpaquePipeline->Pipeline);

        vkCmdBindDescriptorSets(inCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, inRenderPipeline->OpaquePipeline->Layout, 0, 1, &globalDescriptor.first, 0, nullptr);
        vkCmdBindDescriptorSets(inCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, inRenderPipeline->OpaquePipeline->Layout, 1, 1, &globalDescriptor.second, 0, nullptr);

        constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(GPUDrawPushConstants))};

        const auto &sceneBuffer = MEngine::Get().GetContextDevice().GetFrameAt(0).SceneDataBuffer;

        const auto materialBufferAddress{MaterialAllocator::GetBufferAddess()};

        const auto draw = [&](const RenderObject &r)
        {
            vkCmdBindIndexBuffer(inCmd, r.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

            const GPUDrawPushConstants push_constants{.WorldMatrix    = r.Transform,
                                                      .SceneBuffer    = sceneBuffer.Address,
                                                      .VertexBuffer   = r.VertexAddress,
                                                      .MaterialBuffer = materialBufferAddress,
                                                      .MaterialIndex  = r.MaterialIndex};

            vkCmdPushConstants(inCmd,
                               inRenderPipeline->OpaquePipeline->Layout,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0,
                               constantsSize,
                               &push_constants);

            vkCmdDrawIndexed(inCmd, r.IndexCount, 1, r.FirstIndex, 0, 0);
        };

        m_DrawObjectCount = 0;

        JobSystem::Context ctx;

        const auto drawObjects = [&](std::span<const RenderObject> objects) -> void
        {
            /*for (const auto &object : objects)
            {
                if (IsNodeVisible(m_EditorCamera->GetFrustum(), object.Transform, object.SphereBound))
                {
                    draw(object);
                    m_DrawObjectCount++;
                }
            }*/
            JobSystem::Dispatch(ctx,
                                objects.size(),
                                256,
                                [&, objects](const JobSystem::JobDispatchArgs &args)
                                {
                                    const auto &object = objects[args.JobIndex];
                                    if (IsNodeVisible(m_EditorCamera->GetFrustum(), object.Transform, object.SphereBound))
                                    {
                                        draw(object);
                                        m_DrawObjectCount++;
                                    }
                                });
        };



        // Opaque Draw
        if (!m_DrawContext.OpaqueSurfaces.empty())
        {
            drawObjects(m_DrawContext.OpaqueSurfaces);
        }
        /*for (const auto &object : m_DrawContext.OpaqueSurfaces)
        {
            if (IsNodeVisible(m_EditorCamera->GetFrustum(), object.Transform, object.SphereBound))
            {
                draw(object);
                m_DrawObjectCount++;
            }
        }*/

        if (!m_DrawContext.TransparentSurfaces.empty())
        {
            drawObjects(m_DrawContext.TransparentSurfaces);
        }
        JobSystem::Wait(ctx);

        /* const auto& meshView = m_Scene->GetRegistry().view<MeshComponent>();
         for (const auto& [entity, mesh] : meshView.each())
         {
             const auto& model = mesh.Mesh;
             if (!model)
                 continue;


         }
         const glm::mat4 viewProj         = m_Camera->GetProjection() * m_Camera->GetViewMatrix();
         const FrustumPlane    frustumPlane = ExtractFrustumPlanes(viewProj);*/

        if (m_DrawCollisionBounds)
        {
            DebugRenderer::Render(inCmd);
        }

        /*for (const auto &r : transp_draws)
        {
            draw(m_DrawContext.TransparentSurfaces[r]);
        }*/
    }

    void SceneRenderer::Update(const VkExtent2D &inWindowExtent, float inDeltaTime)
    {
        PROFILE_FUNCTION();

        ClearDrawContext();
        DebugRenderer::ClearVertex();

        auto      &sceneRegistry = m_Scene->GetRegistry();
        bool       hasAnotherView{false};
        glm::mat4  view{glm::mat4(1.f)};
        glm::mat4  projection{glm::mat4(1.f)};
        const bool isSimulated = m_Scene->IsSimulated();
        if (isSimulated)
        {
            for (const auto &camerasView = sceneRegistry.view<const TransformComponent, CameraComponent>();
                 auto &&[entity, transform, cameraComp] : camerasView.each())
            {
                if (cameraComp.IsViewTarget())
                {
                    auto &camera = cameraComp.GetCamera();
                    if (m_ActiveCamera != camera)
                    {
                        m_ActiveCamera = camera;
                    }

                    m_SceneData.CameraPosition = transform.GetPosition();
                    camera->SetPosition(transform.GetPosition());
                    camera->SetRotation(transform.GetRotation());
                    cameraComp.UpdateProj(inWindowExtent);
                    view       = cameraComp.GetView();
                    projection = cameraComp.GetProjection();

                    hasAnotherView = true;
                    continue;
                }
            }
        }

        if (!hasAnotherView)
        {
            if (m_ActiveCamera != m_EditorCamera)
            {
                m_ActiveCamera = m_EditorCamera;
            }

            m_EditorCamera->Update(inDeltaTime);

            m_EditorCamera->UpdateProjection(inWindowExtent);
            view                       = m_EditorCamera->GetViewMatrix();
            projection                 = m_EditorCamera->GetProjection();
            m_SceneData.CameraPosition = m_EditorCamera->GetPosition();
        }

        m_SceneData.View     = view;
        m_SceneData.Proj     = projection;
        m_SceneData.Viewproj = projection * view;
        // m_SceneData.NearPlane      = m_EditorCamera->GetNearClip();
        m_SceneData.FarPlane = m_EditorCamera->GetFarClip();

        /*{
            const auto &viewPointLight = sceneRegistry.view<const PointLightComponent>();
            m_LightData.PointLightingCount                = viewPointLight.size();
        }*/

        if (m_LightData.HasDirectionLight)
        {
            const auto &viewDirectionLight = sceneRegistry.view<const DirectionLightComponent, const TransformComponent>();

            viewDirectionLight.each(
                    [&](const DirectionLightComponent &ligth, const TransformComponent &transform)
                    {
                        m_LightData.DirectLight.Direction = transform.GetForwardVector();
                        m_LightData.DirectLight.Color     = ligth.GetColor();
                        auto shadowPass                   = m_DirectShadowPass.lock();
                        m_LightData.Cascade               = shadowPass->GetCascades();
                    });
        }

        else
        {
            m_LightData.DirectLight.Color     = glm::vec3(0.3f, 0.3f, 0.3f);
            m_LightData.DirectLight.Direction = glm::vec3(.0f);
        }

        if (m_LightData.PointLightingCount > 0)
        {
            const auto &viewPointLight = sceneRegistry.view<const PointLightComponent, TransformComponent>();

            uint32_t indexLight = 0;
            viewPointLight.each(
                    [&](const PointLightComponent &ligthComponent, const TransformComponent &transform)
                    {
                        auto &light       = m_LightData.PointLights[indexLight];
                        light.Color       = ligthComponent.GetColor();
                        light.Radius      = ligthComponent.GetRadius();
                        light.Position    = transform.GetPosition();
                        light.Attenuation = ligthComponent.GetAttenuation();
                        ++indexLight;
                    });
        }
        const auto &viewSpotLight  = sceneRegistry.view<const SpotLightComponent, const TransformComponent>();
        m_LightData.SpotLightCount = viewSpotLight.size_hint();

        if (m_LightData.SpotLightCount > 0)
        {
            auto spotPass = m_SpotShadowPass.lock();

            uint32_t indexLight = 0;
            viewSpotLight.each(
                    [&](const SpotLightComponent &ligthComponent, const TransformComponent &transform)
                    {
                        auto &light      = m_LightData.SpotLights[indexLight];
                        light.Position   = transform.GetPosition();
                        light.Direction  = transform.GetForwardVector();
                        light.Color      = ligthComponent.GetColor();
                        light.Radius     = ligthComponent.Radius;
                        light.InnerAngle = glm::radians(ligthComponent.InnerAngle);
                        light.OuterAngle = glm::radians(ligthComponent.OuterAngle);
                        ++indexLight;
                    });
            spotPass->UpdateLights(m_LightData);
            m_LightData.SpotLightViewProj = spotPass->GetLightViewProj();
        }

        JobSystem::Context ctxMesh;

        auto meshes = sceneRegistry.view<MeshComponent, TransformComponent>();
        for (auto &&[entity, meshComponent, transform] : meshes.each())
        {
            if (meshComponent.Mesh != nullptr)
            {
                meshComponent.Mesh->CollectDraws(m_DrawContext);

                if (meshComponent.Mesh->IsDirty || transform.IsDirty())
                {
                    meshComponent.Mesh->UpdateTransform(transform.Matrix());
                    meshComponent.Mesh->IsDirty = false;
                }
            }
        }


        static bool      stopPlane   = false;
        static glm::mat4 invViewProj = glm::mat4(1.f);
        if (m_DrawCollisionBounds)
        {
            /* const auto viewCollisions = sceneRegistry.view<TransformComponent, HeroPhysics::BoxCollision>();
             for (auto [entity, transform, collision] : viewCollisions.each())
             {
                 DebugRenderer::Draw(collision.GetBounds().Transform(transform.Matrix()), Color::GREEN);
             }

             const auto viewSphereCollisions = sceneRegistry.view<TransformComponent, HeroPhysics::SphereCollision>();
             for (auto [entity, transform, collision] : viewSphereCollisions.each())
             {
                 DebugRenderer::Draw(collision.GetBounds().Transform(transform.Matrix()), Color::BLUE);
             }*/


            /*if (stopPlane == false)
            {
                invViewProj = glm::inverse(m_SceneData.Viewproj);
                stopPlane   = true;
            }

            DebugRenderer::DrawFrustum(invViewProj);*/

            // DebugRenderer::DrawLine(glm::vec3(1), glm::vec3(5));

            DebugRenderer::Update();
        }
    }

    void SceneRenderer::OnDirectLightAdded(entt::registry &registry, entt::entity entity)
    {
        if (m_LightData.HasDirectionLight >= 1)
        {
            Log::Warn("OnDirectLightAdded: already have direct light");
            return;
        }

        const auto directLightView = registry.view<DirectionLightComponent>();
        Log::Info("OnDirectLightChanged, empty: {}", directLightView.size());

        m_LightData.HasDirectionLight = 1;
    }

    void SceneRenderer::OnDirectLightRemoved(entt::registry &registry, entt::entity entity)
    {
        const auto directLightView = registry.view<DirectionLightComponent>();

        m_LightData.HasDirectionLight = 0;
    }

    void SceneRenderer::OnPointLightAdded(entt::registry &registry, entt::entity entity)
    {
        if (m_LightData.PointLightingCount > MAX_POINT_LIGHT)
        {
            Log::Warn("OnPointLightAdded: point light more than constant MAX_POINT_LIGHT");
            return;
        }

        m_LightData.PointLightingCount += 1;
    }

    void SceneRenderer::OnPointLightRemoved(entt::registry &registry, entt::entity entity)
    {
        m_LightData.PointLightingCount -= 0;
    }

    void SceneRenderer::OnSpotLightAdded(entt::registry &registry, entt::entity entity)
    {
        /*if (m_LightData.PointLightingCount > MAX_POINT_LIGHT)
        {
            Log::Warn("OnPointLightAdded: point light more than constant MAX_POINT_LIGHT");
            return;
        }*/

        // m_LightData.SpotLightCount += 1;
    }

    void SceneRenderer::OnSpotLightRemoved(entt::registry &registry, entt::entity entity)
    {
        // m_LightData.SpotLightCount -= 0;
    }

} // namespace MamontEngine
