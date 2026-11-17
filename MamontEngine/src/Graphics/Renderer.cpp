#include "Renderer.h"
#include "Core/ContextDevice.h"

#include "Graphics/ImGuiRenderer.h"
#include "Utils/VkImages.h"
#include "Utils/VkInitializers.h"
#include "Utils/VkPipelines.h"
#include "Core/Window.h"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/glm.hpp"

#include "Graphics/Vulkan/Allocator.h"
#include "Utils/Profile.h"
#include "vulkan/vk_enum_string_helper.h"
#include "Graphics/Vulkan/ImmediateContext.h"
#include "Graphics/Resources/Models/Model.h"
#include <execution>
#include "Core/Log.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Pass/CascadeShadowPass.h"
#include "Graphics/Pass/PointShadowPass.h"
#include "Graphics/Pass/SpotShadowPass.h"
#include "Graphics/Pass/PickPass.h"
#include "Graphics/Pass/SkyPass.h"
#include "Graphics/DebugRenderer.h"
#include "Graphics/Vulkan/Pipelines/RenderPipeline.h"
#include "ECS/SceneRenderer.h"
// #define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
#include <Core/TimeStep.h>

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogRenderer);
    const std::string RootDirectories = PROJECT_ROOT_DIR;

    Renderer::Renderer(VkContextDevice &inDeviceContext, const std::shared_ptr<WindowCore> &inWindow) 
        : m_DeviceContext(inDeviceContext), m_Window(inWindow)
    {
        m_SkyPass = std::make_unique<SkyPass>();

        const std::array<VkDescriptorSetLayout, 2> layouts = {m_DeviceContext.GPUSceneDataDescriptorLayout, m_DeviceContext.RenderDescriptorLayout};

        m_CascadeShadowPass = std::make_shared<CascadeShadowPass>(m_DeviceContext.CascadeDepthImage.ImageFormat, m_DeviceContext.CascadeDepthImage.Image);

        m_PointShadowPass = std::make_unique<PointShadowPass>(m_DeviceContext.PointLightShadowMaps);

        m_SpotShadowPass = std::make_shared<SpotShadowPass>();

        //m_PickPass = std::make_unique<PickPass>();
        InitPipelines();

    }

    Renderer::~Renderer()
    {
        m_SceneRenderer.reset();
        m_SkyPass.reset();
        DestroyPipelines();
        DebugRenderer::Destroy();
    }

    void Renderer::InitSceneRenderer(const std::shared_ptr<Scene> &inScene)
    {
        m_SceneRenderer = std::make_shared<SceneRenderer>(inScene, m_CascadeShadowPass, m_SpotShadowPass);
    }

    void Renderer::InitImGuiRenderer(const std::shared_ptr<ImGuiLayer>& inLayer)
    {
        m_ImGuiRenderer = std::make_unique<ImGuiRenderer>(m_DeviceContext, m_Window->GetWindow(), m_DeviceContext.Swapchain.GetImageFormat(), inLayer);
    }

    void Renderer::InitPipelines()
    {
        const VkDevice device = LogicalDevice::GetDevice();
        vkDeviceWaitIdle(device);

        TimeStep timer{};

        const std::pair<VkFormat, VkFormat> inImageFormats{m_DeviceContext.DrawImage.ImageFormat, m_DeviceContext.DepthImage.ImageFormat};

        const std::array<VkDescriptorSetLayout, 2> layouts{m_DeviceContext.GPUSceneDataDescriptorLayout, m_DeviceContext.BindlessDescriptorLayout};
        const std::array<VkDescriptorSetLayout, 1> skyLayouts{m_DeviceContext.GPUSceneDataDescriptorLayout};

        JobSystem::Context ctxPipelines;

        if (m_RenderPipeline)
        {
            m_RenderPipeline.reset();
        }

        JobSystem::Execute(ctxPipelines, [&](auto& args) {
                               m_RenderPipeline = std::make_shared<RenderPipeline>(device, layouts, inImageFormats);
            });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_SkyPass->CreatePipeline(skyLayouts, inImageFormats); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_CascadeShadowPass->CreatePipeline(layouts, m_DeviceContext.CascadeDepthImage.ImageFormat); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_PointShadowPass->CreatePipeline(layouts, m_DeviceContext.CascadeDepthImage.ImageFormat); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_SpotShadowPass->CreatePipeline(layouts, m_DeviceContext.CascadeDepthImage.ImageFormat); });
        
        
        JobSystem::Wait(ctxPipelines);
        DebugRenderer::Init(device, layouts);
        timer.Update();

        ME_LOG(LogRenderer, Info, "Init pipelines of time: {}", timer.GetMillis());

    }

    void Renderer::Render()
    {
        PROFILE_ZONE("Renderer::Render");

        if (!m_DeviceContext.BeginFrame())
        {
            return;
        }

        const auto &currentFrame = m_DeviceContext.GetCurrentFrame();

        const VkExtent2D& swapchainExtent = m_DeviceContext.Swapchain.GetExtent();
        m_DrawExtent                     = swapchainExtent;
        const uint32_t swapchainImageIndex    = m_DeviceContext.Swapchain.GetCurrentImageIndex();

        VkCommandBuffer cmd = currentFrame.MainCommandBuffer;
        UpdateUniformBuffers();

        VK_CHECK(vkResetCommandBuffer(cmd, 0));

        const VkCommandBufferBeginInfo cmdBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
        VK_CHECK(vkBeginCommandBuffer(cmd, &cmdBeginInfo));

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkUtil::PipelineBarrier(
                cmd, m_DeviceContext.DepthImage.Image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

        
        if (const auto &lightData = m_SceneRenderer->GetLightData(); 
            lightData.HasDirectionLight || lightData.PointLightingCount > 0 || lightData.SpotLightCount > 0)
        {
            VkCommandBuffer shadowCommandBuffer = currentFrame.ShadowCommandBuffer;

            RenderShadows(shadowCommandBuffer);
            vkCmdExecuteCommands(cmd, 1, &shadowCommandBuffer);
        }

        DrawMain(cmd);

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkUtil::PipelineBarrier(
                cmd, m_DeviceContext.DepthImage.Image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        VkImage currentSwapchainImage = m_DeviceContext.Swapchain.GetImageAt(swapchainImageIndex);
        VkUtil::PipelineBarrier(cmd, currentSwapchainImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

        //VkUtil::copy_image_to_image(cmd, m_DeviceContext.DrawImage.Image, currentSwapchainImage, m_DrawExtent, m_DeviceContext.Swapchain.GetExtent());

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        VkUtil::PipelineBarrier(cmd, currentSwapchainImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        // ImGui

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        VkCommandBuffer uiCommandBuffer = currentFrame.UICommandBuffer;
        m_ImGuiRenderer->Draw(uiCommandBuffer, m_DeviceContext.Swapchain.GetImageView(swapchainImageIndex), m_DrawExtent);

        // End ImGui

        vkCmdExecuteCommands(cmd, 1, &uiCommandBuffer);
        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        VkUtil::PipelineBarrier(cmd, currentSwapchainImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);


        VK_CHECK(vkEndCommandBuffer(cmd));

        m_DeviceContext.EndFrame(cmd);
    }

    void Renderer::DrawMain(VkCommandBuffer inCmd)
    {
        PROFILE_VK_ZONE(m_DeviceContext.GetCurrentFrame().TracyContext, inCmd, "Draw Main");

        const auto start = std::chrono::high_resolution_clock::now();

        DrawGeometry(inCmd);

        const auto end     = std::chrono::high_resolution_clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

        m_Stats.MeshDrawTime = elapsed.count() / 1000.f;
    }

    void Renderer::DrawGeometry(VkCommandBuffer inCmd)
    {
        const auto &currentFrame = m_DeviceContext.GetCurrentFrame();
        PROFILE_VK_ZONE(currentFrame.TracyContext, inCmd, "Draw Geometry");

        m_SkyPass->Render(inCmd, currentFrame.GlobalDescriptor, m_DeviceContext.DrawImage, m_DeviceContext.DepthImage);

        const VkExtent2D &extent = m_Window->GetExtent();

        constexpr VkClearValue                    clearColor      = {.color = {0.0f, 0.0f, 0.0f, 0.0f}};
        constexpr VkClearValue           clearDepth      = {.depthStencil = {1.0f, 0}};
        const VkRenderingAttachmentInfo colorAttachment = vkinit::attachment_info(m_DeviceContext.DrawImage.ImageView, nullptr);
        const VkRenderingAttachmentInfo       depthAttachment = vkinit::depth_attachment_info(m_DeviceContext.DepthImage.ImageView, VK_ATTACHMENT_LOAD_OP_CLEAR, 1.f);

        const VkRenderingInfo renderInfo = vkinit::rendering_info(extent, &colorAttachment, &depthAttachment);

        vkCmdBeginRendering(inCmd, &renderInfo);

        SetViewportScissor(inCmd, m_DrawExtent);
        vkCmdSetDepthBias(inCmd, 0, 0, 0);

        const std::pair<VkDescriptorSet, VkDescriptorSet> descriptors{currentFrame.GlobalDescriptor, m_DeviceContext.BindlessDescritporSet};

        m_SceneRenderer->Render(inCmd, descriptors, m_RenderPipeline.get());

        vkCmdEndRendering(inCmd);

        m_Stats.DrawObjectCount = m_SceneRenderer->GetDrawObjectCount();

        /*stats.DrawCallCount = 0;
        stats.TriangleCount = 0;*/
    }

    void Renderer::SetViewportScissor(VkCommandBuffer cmd, const VkExtent2D &inExtent) const
    {
        const VkViewport viewport = {.x        = 0.0f,
                                     .y        = 0.0f,
                                     .width    = static_cast<float>(inExtent.width),
                                     .height   = static_cast<float>(inExtent.height),
                                     .minDepth = 0.0f,
                                     .maxDepth = 1.0f};

        const VkRect2D scissor = {.offset = {0, 0}, .extent = inExtent};

        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
    }

    void Renderer::RenderShadows(VkCommandBuffer inCmd)
    {
        PROFILE_FUNCTION();

        const auto start = std::chrono::high_resolution_clock::now();
        const auto &currentFrame = m_DeviceContext.GetCurrentFrame();

        const auto &lightData = m_SceneRenderer->GetLightData();

        const std::pair<VkDescriptorSet, VkDescriptorSet> descriptors{currentFrame.GlobalDescriptor, m_DeviceContext.BindlessDescritporSet};
        
        if (lightData.HasDirectionLight)
        {
            PROFILE_ZONE("Cascade Shadow Pass");

            m_CascadeShadowPass->Render(inCmd, descriptors, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetGPUSceneData().Viewproj);
        }
        
        if (lightData.PointLightingCount > 0)
        {
            PROFILE_ZONE("Point Shadow Pass");

            m_PointShadowPass->Render(inCmd, descriptors, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetGPUSceneData().Viewproj);
        }

        if (lightData.SpotLightCount > 0)
        {
            PROFILE_ZONE("Spot Shadow Pass");

            m_SpotShadowPass->Render(inCmd, descriptors, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetGPUSceneData().Viewproj);
        }

        const auto end     = std::chrono::high_resolution_clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

        m_Stats.ShadowsDrawTime = elapsed.count() / 1000.f;

    }

    void Renderer::UpdateUniformBuffers()
    {
        PROFILE_ZONE("Update uniform buffers");

        auto &currentFrame = m_DeviceContext.GetCurrentFrame();

        // Scene Buffer
        {
            PROFILE_ZONE("Update uniform buffers: Scene Buffer");

            const GPUSceneData &sceneData = m_SceneRenderer->GetGPUSceneData();
            currentFrame.SceneDataBuffer.Copy(&sceneData);
        }        

        // Light Data Buffer
        {
            PROFILE_ZONE("Update uniform buffers: Light Data Buffer");

            const LightData &lightData = m_SceneRenderer->GetLightData();
            currentFrame.LightDataBuffer.Copy(&lightData);
        }

    }

    const MemoryStats &Renderer::GetGPUMemoryStats() const
    {
        VmaBudget budget{};
        Allocator::GetHeapBudgets(&budget);
        MemoryStats gpuMemoryStats;
        gpuMemoryStats.MemoryUsed = budget.usage;
        gpuMemoryStats.MemoryAllocated = budget.budget;

        /*for (uint32_t i = 0; i < Allocator::GetHeapCount(); ++i)
        {
            gpuMemoryStats.MemoryUsed += m_GpuHeapBudgets[i].usage;
            gpuMemoryStats.MemoryAllocated += m_GpuHeapBudgets[i].budget;
        }*/

        return gpuMemoryStats;
    }

    void Renderer::UpdateSceneRenderer(float inDeltaTime)
    {
        PROFILE_FUNCTION();

        m_SceneRenderer->Update(m_Window->GetExtent(), inDeltaTime);

        m_CascadeShadowPass->UpdateCascade(m_SceneRenderer->GetCamera(), m_SceneRenderer->GetLightData().DirectLight.Direction);

        m_PointShadowPass->UpdateLights(m_SceneRenderer->GetCamera(), m_SceneRenderer->GetLightData());
        //m_SpotShadowPass->UpdateLights(m_SceneRenderer->GetLightData());

    }

    void Renderer::DestroyPipelines()
    {
        m_RenderPipeline.reset();
    }   

} // namespace MamontEngine