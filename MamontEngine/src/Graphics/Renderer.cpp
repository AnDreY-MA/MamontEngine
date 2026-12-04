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
#include "Graphics/Pass/MainPass.h"
#include "Graphics/Pass/CascadeShadowPass.h"
#include "Graphics/Pass/PointShadowPass.h"
#include "Graphics/Pass/SpotShadowPass.h"
#include "Graphics/Pass/PickPass.h"
#include "Graphics/Pass/SkyPass.h"
#include "Graphics/DebugRenderer.h"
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

        m_MainPass = std::make_unique<MainPass>();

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

        const std::pair<VkFormat, VkFormat> imageFormats{m_DeviceContext.DrawImage.ImageFormat, m_DeviceContext.DepthImage.ImageFormat};

        const std::array<VkDescriptorSetLayout, 2> layouts{m_DeviceContext.GPUSceneDataDescriptorLayout, m_DeviceContext.BindlessDescriptorLayout};
        const std::array<VkDescriptorSetLayout, 1> skyLayouts{m_DeviceContext.GPUSceneDataDescriptorLayout};

        JobSystem::Context ctxPipelines;

        JobSystem::Execute(ctxPipelines, [&](auto& args) { m_MainPass->CreatePipeline(layouts, imageFormats);
            });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_SkyPass->CreatePipeline(skyLayouts, imageFormats); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_CascadeShadowPass->CreatePipeline(layouts, m_DeviceContext.CascadeDepthImage.ImageFormat); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_PointShadowPass->CreatePipeline(layouts, m_DeviceContext.CascadeDepthImage.ImageFormat); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { m_SpotShadowPass->CreatePipeline(layouts, m_DeviceContext.CascadeDepthImage.ImageFormat); });
        JobSystem::Execute(ctxPipelines, [&](auto &args) { DebugRenderer::Init(); });
        
        
        JobSystem::Wait(ctxPipelines);
        
        timer.Update();

        ME_LOG(LogRenderer, Info, "Init pipelines of time: {}", timer.GetMillis());

    }

    void Renderer::Render()
    {
        PROFILE_FUNCTION();

        TimeStep timer{};

        if (!m_DeviceContext.BeginFrame())
        {
            return;
        }

        const auto &currentFrame = m_DeviceContext.GetCurrentFrame();

        const VkExtent2D &swapchainExtent  = m_DeviceContext.Swapchain.GetExtent();
        m_DrawExtent                       = swapchainExtent;
        const uint32_t swapchainImageIndex = m_DeviceContext.Swapchain.GetCurrentImageIndex();

        VkCommandBuffer cmd = currentFrame.MainCommandBuffer;
        UpdateUniformBuffers();

        VK_CHECK(vkResetCommandBuffer(cmd, 0));

        const VkCommandBufferBeginInfo cmdBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
        VK_CHECK(vkBeginCommandBuffer(cmd, &cmdBeginInfo));

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        VkUtil::transition_image(
                cmd, m_DeviceContext.DepthImage.Image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

        VkCommandBuffer skyCommandBuffer = currentFrame.BackgroundBuffer;
        m_SkyPass->Render(cmd, currentFrame.GlobalDescriptor, m_DeviceContext.DrawImage, m_DeviceContext.DepthImage);

        bool executeShadows{false};

        std::vector<VkCommandBuffer> secondaryBuffers;

        if (const auto &lightData = m_SceneRenderer->GetLightData();
            lightData.HasDirectionLight || lightData.PointLightingCount > 0 || lightData.SpotLightCount > 0)
        {
            JobSystem::Execute(m_ContextPasses,
                               [this, currentFrame, &secondaryBuffers](const JobSystem::JobDispatchArgs &args)
                {
                    VkCommandBuffer shadowCommandBuffer = currentFrame.CascadeShadowCmdBuffers[0];

                    RenderShadows(secondaryBuffers);
                });
            executeShadows = true;
        }

        DrawMain(cmd);

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkUtil::transition_image(
                cmd, m_DeviceContext.DepthImage.Image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        VkImage currentSwapchainImage = m_DeviceContext.Swapchain.GetImageAt(swapchainImageIndex);
        VkUtil::PipelineBarrier(cmd, currentSwapchainImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

        // VkUtil::copy_image_to_image(cmd, m_DeviceContext.DrawImage.Image, currentSwapchainImage, m_DrawExtent, m_DeviceContext.Swapchain.GetExtent());

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        VkUtil::PipelineBarrier(cmd, currentSwapchainImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        // ImGui

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        VkCommandBuffer uiCommandBuffer = currentFrame.UICommandBuffer;

        JobSystem::Execute(m_ContextPasses,
                           [this, uiCommandBuffer, swapchainImageIndex](const JobSystem::JobDispatchArgs &args)
            {
                m_ImGuiRenderer->Draw(uiCommandBuffer, m_DeviceContext.Swapchain.GetImageView(swapchainImageIndex), m_DrawExtent);
            });

        JobSystem::Wait(m_ContextPasses);

        secondaryBuffers.push_back(uiCommandBuffer);

        //vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, m_DeviceContext.QueryPool, 0);
        vkCmdExecuteCommands(cmd, static_cast<uint32_t>(secondaryBuffers.size()), secondaryBuffers.data());
        //vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, m_DeviceContext.QueryPool, 1);

        VkUtil::PipelineBarrier(cmd, m_DeviceContext.DrawImage.Image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

        VkUtil::PipelineBarrier(cmd, currentSwapchainImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        VK_CHECK(vkEndCommandBuffer(cmd));
        m_DeviceContext.EndFrame(cmd);

        timer.Update();
        m_Stats.RenderTime = timer.GetMillis();

        //vkCmdResetQueryPool(cmd, m)
    }

    void Renderer::DrawMain(VkCommandBuffer inCmd)
    {
        const auto &currentFrame = m_DeviceContext.GetCurrentFrame();

        PROFILE_VK_ZONE(currentFrame.TracyContext, inCmd, "Draw Main");

        const auto start = std::chrono::steady_clock::now();

        const std::pair<VkDescriptorSet, VkDescriptorSet> descriptors{currentFrame.GlobalDescriptor, m_DeviceContext.BindlessDescritporSet};
        const std::pair<const Texture &, const Texture &> images{m_DeviceContext.DrawImage, m_DeviceContext.DepthImage};

        m_MainPass->Render(inCmd, descriptors, images, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetCamera()->GetFrustum());

        const auto end     = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

        m_Stats.MeshDrawTime = elapsed.count() / 1000.f;
        m_Stats.DrawObjectCount = m_MainPass->GetDrawCount();

        DebugRenderer::Render(inCmd, images);
    }

    void Renderer::RenderShadows(std::vector<VkCommandBuffer> &outCommandBuffers)
    {
        PROFILE_FUNCTION();

        const auto  start        = std::chrono::steady_clock::now();
        auto &currentFrame = m_DeviceContext.GetCurrentFrame();

        const auto &lightData = m_SceneRenderer->GetLightData();

        const std::pair<VkDescriptorSet, VkDescriptorSet> descriptors{currentFrame.GlobalDescriptor, m_DeviceContext.BindlessDescritporSet};
        
        if (lightData.HasDirectionLight)
        {
            m_CascadeShadowPass->Render(
                    currentFrame.CascadeShadowCmdBuffers, descriptors, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetGPUSceneData().Viewproj);

            for (auto &buffer : currentFrame.CascadeShadowCmdBuffers)
            {
                outCommandBuffers.push_back(buffer);
            }
        }
        
        if (lightData.PointLightingCount > 0)
        {
            m_PointShadowPass->Render(currentFrame.PointShadowCmdBuffer, descriptors, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetGPUSceneData().Viewproj);
            outCommandBuffers.push_back(currentFrame.PointShadowCmdBuffer);

        }

        if (lightData.SpotLightCount > 0)
        {
            m_SpotShadowPass->Render(currentFrame.SpotShadowCmdBuffer, descriptors, m_SceneRenderer->GetDrawContext(), m_SceneRenderer->GetGPUSceneData().Viewproj);
            outCommandBuffers.push_back(currentFrame.SpotShadowCmdBuffer);
        }

        const auto end     = std::chrono::steady_clock::now();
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

} // namespace MamontEngine