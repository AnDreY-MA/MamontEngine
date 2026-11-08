#pragma once

#include "Core/JobSystem.h"
#include "Graphics/RenderData.h"

namespace MamontEngine
{
    struct VkContextDevice;
    class WindowCore;
    class ImGuiRenderer;
    struct DrawContext;
    class Camera;
    class Scene;
    class Model;
    class PickPass;
    class SkyPass;
    class ImGuiLayer;
    class RenderPipeline;
    class SceneRenderer;

    class CascadeShadowPass;
    class PointShadowPass;
    class SpotShadowPass;

    struct RenderStats
    {
        float FrameTime{0.f};
        float SceneUpdateTime{0.f};
        float MeshDrawTime{0.f};
        float ShadowsDrawTime{0.f};
        int   DrawObjectCount{0};
        int   TriangleCount{0};
        int   DrawCallCount{0};
    };

    struct MemoryStats
    {
        size_t MemoryUsed{0};
        size_t MemoryAllocated{0};
    };

    class Renderer : public NonMovable
	{
    public:
        Renderer(VkContextDevice &inDeviceContext, const std::shared_ptr<WindowCore>& inWindow);
        ~Renderer();

        void InitSceneRenderer(const std::shared_ptr<Scene> &inScene);
        void InitImGuiRenderer(const std::shared_ptr<ImGuiLayer>& inLayer);

        void InitPipelines();
        void DestroyPipelines();

        void Render();

        void UpdateSceneRenderer(float inDeltaTime);

        inline const RenderStats& GetStats() const
        {
            return m_Stats;
        }

        const MemoryStats &GetGPUMemoryStats() const;

        std::shared_ptr<SceneRenderer>& GetSceneRenderer()
        {
            return m_SceneRenderer;
        }

    private:
        void DrawMain(VkCommandBuffer inCmd);
        void DrawGeometry(VkCommandBuffer inCmd);
        //void DrawSkybox(VkCommandBuffer inCmd);

        void RenderShadows(VkCommandBuffer inCmd);

        void SetViewportScissor(VkCommandBuffer cmd, const VkExtent2D &inExtent) const;

        void UpdateUniformBuffers();


	private:
        VkContextDevice &m_DeviceContext;

        std::shared_ptr<SceneRenderer> m_SceneRenderer;

        std::unique_ptr<ImGuiRenderer> m_ImGuiRenderer;

        std::shared_ptr<WindowCore> m_Window;

        std::shared_ptr<RenderPipeline> m_RenderPipeline;

        std::shared_ptr<CascadeShadowPass> m_CascadeShadowPass;
        std::unique_ptr<PointShadowPass> m_PointShadowPass;
        std::shared_ptr<SpotShadowPass>    m_SpotShadowPass;
        std::unique_ptr<PickPass>        m_PickPass;
        std::unique_ptr<SkyPass>         m_SkyPass;

        VkExtent2D m_DrawExtent;
        float      m_RenderScale{1.f};

        RenderStats m_Stats;

	};
}