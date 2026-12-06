#include "Graphics/Pass/CascadeShadowPass.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Frustum.h"
#include "Graphics/Shader/ShaderModule.h"
#include "Graphics/Resources/Materials/MaterialAllocator.h"

#include "Core/Engine.h"
#include "Core/Camera.h"
#include "Core/TimeStep.h"
#include "Core/Log.h"

#include "Utils/VkPipelines.h"
#include "Utils/VkImages.h"
#include "Utils/VkInitializers.h"
#include <Utils/Profile.h>

#include "Math/AABB.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogCascadeShadowPass)

    CascadeShadowPass::CascadeShadowPass(VkFormat inCascadeDepthFormat, VkImage inCascadeImage) 
        : m_CascadeImage(inCascadeImage)
    {
        const VkDevice& device = LogicalDevice::GetDevice();
        for (size_t i = 0; i < CASCADECOUNT; i++)
        {
            auto layerViewInfo =
                    vkinit::imageviewCreateInfo(inCascadeDepthFormat, inCascadeImage, VK_IMAGE_ASPECT_DEPTH_BIT, 1, 1, VK_IMAGE_VIEW_TYPE_2D_ARRAY);

            layerViewInfo.subresourceRange.baseArrayLayer = static_cast<uint32_t>(i);
            layerViewInfo.subresourceRange.layerCount     = 1;

            VK_CHECK(vkCreateImageView(device, &layerViewInfo, nullptr, &m_CascadeImageViews[i]));
            std::cerr << "Cascades[" << i << "].View: " << m_CascadeImageViews[i] << std::endl;
        }

        std::cerr << "-----CascadeImageDepth: " << m_CascadeImage << "\n";
    }
    
    CascadeShadowPass::~CascadeShadowPass()
    {
        const VkDevice device = LogicalDevice::GetDevice();

        for (auto &cascadeView : m_CascadeImageViews)
        {
            vkDestroyImageView(device, cascadeView, nullptr);
        }

        m_Pipeline.reset();
    }

    void CascadeShadowPass::Render(VkCommandBuffer                             cmd,
                                 std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                                 const DrawContext                          &inDrawContext,
                                 const glm::mat4                            &viewproj)
    {
        PROFILE_FUNCTION();

        TimeStep timer{};

        const VkCommandBufferInheritanceInfo inheritanceInfo = {
                .sType       = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
                .pNext       = nullptr,
                .renderPass  = VK_NULL_HANDLE,
                .subpass     = 0,
                .framebuffer = VK_NULL_HANDLE,
        };

        const auto &sceneBuffer = MEngine::Get().GetContextDevice().GetCurrentFrame().SceneDataBuffer;

        const VkCommandBufferBeginInfo cmdSecondaryBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, &inheritanceInfo);

        constexpr VkExtent2D cascadeExtent = {.width = SHADOWMAP_SIZE, .height = SHADOWMAP_SIZE};
        const auto           materialBufferAddress{MaterialAllocator::GetBufferAddess()};

        
        VK_CHECK(vkBeginCommandBuffer(cmd, &cmdSecondaryBeginInfo));

        const auto draw = [&](const RenderObject &r, uint32_t cascadeIndex)
        {
            vkCmdBindIndexBuffer(cmd, r.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

            const GPUDrawPushConstants push_constants{.WorldMatrix    = r.Transform,
                                                      .SceneBuffer    = sceneBuffer.Address,
                                                      .VertexBuffer   = r.VertexAddress,
                                                      .MaterialBuffer = materialBufferAddress,
                                                      .CascadeIndex = cascadeIndex,
                                                      .MaterialIndex = r.MaterialIndex, 
            };

            constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(GPUDrawPushConstants))};
            vkCmdPushConstants(cmd, m_Pipeline->Layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, constantsSize, &push_constants);

            vkCmdDrawIndexed(cmd, r.IndexCount, 1, r.FirstIndex, 0, 0);
        };


        VkUtil::transition_image(cmd, m_CascadeImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 0, 1, &globalDescriptor.first, 0, nullptr);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 1, 1, &globalDescriptor.second, 0, nullptr);

        constexpr VkViewport viewport = {.x        = 0.0f,
                                         .y        = 0.0f,
                                         .width    = static_cast<float>(cascadeExtent.width),
                                         .height   = static_cast<float>(cascadeExtent.height),
                                         .minDepth = 0.0f,
                                         .maxDepth = 1.0f};

        constexpr VkRect2D scissor = {.offset = {0, 0}, .extent = cascadeExtent};

        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        vkCmdSetDepthBias(cmd, 1.25f, 0.f, 1.75f);

        JobSystem::Context cascadeContext;
        JobSystem::Context objectContext;

        /*JobSystem::Dispatch(cascadeContext,
                            m_CascadeImageViews.size(),
                            64,
                            [&](const JobSystem::JobDispatchArgs &argsCascade)
                            {
                                const VkRenderingAttachmentInfo depthAttachment =
                                        vkinit::depth_attachment_info(m_CascadeImageViews[argsCascade.JobIndex], VK_ATTACHMENT_LOAD_OP_CLEAR);

                                const VkRenderingInfo renderCascadeInfo = vkinit::rendering_info(cascadeExtent, nullptr, &depthAttachment);

                                vkCmdBeginRendering(cmd, &renderCascadeInfo);

                                JobSystem::Dispatch(objectContext,
                                                    inDrawContext.OpaqueSurfaces.size(),
                                                    128,
                                                    [&](const JobSystem::JobDispatchArgs &args)
                                                    {
                                                        draw(inDrawContext.OpaqueSurfaces[args.JobIndex], argsCascade.JobIndex);

                                    });

                                JobSystem::Wait(objectContext);

                                vkCmdEndRendering(cmd);
                            });*/

        //JobSystem::Wait(cascadeContext);

        for (uint32_t i = 0; i < m_CascadeImageViews.size(); ++i)
        {
            const VkRenderingAttachmentInfo depthAttachment   = vkinit::depth_attachment_info(m_CascadeImageViews[i], VK_ATTACHMENT_LOAD_OP_CLEAR);
            const auto                     &frustumPlane      = m_CascadeFrustumPlanes[i];
            const VkRenderingInfo           renderCascadeInfo = vkinit::rendering_info(cascadeExtent, nullptr, &depthAttachment);

            vkCmdBeginRendering(cmd, &renderCascadeInfo);

            for (const auto &object : inDrawContext.OpaqueSurfaces)
            {
                if (IsNodeVisible(frustumPlane, object.Transform, object.SphereBound))
                {
                    draw(object, i);
                }
            }

            vkCmdEndRendering(cmd);
        }
        JobSystem::Wait(cascadeContext);
        VkUtil::transition_image(cmd, m_CascadeImage, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        VK_CHECK(vkEndCommandBuffer(cmd));

        timer.Update();
    }

    void CascadeShadowPass::Render(std::span<VkCommandBuffer>                  commandBuffers,
                                   std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                                   const DrawContext                          &inDrawContext,
                                   const glm::mat4                            &viewproj)
    {
        PROFILE_FUNCTION();
        TimeStep timer{};

        const auto &sceneBuffer           = MEngine::Get().GetContextDevice().GetCurrentFrame().SceneDataBuffer;
        const auto  sceneAddress          = sceneBuffer.Address;
        const auto  materialBufferAddress = MaterialAllocator::GetBufferAddess();
        const auto  cameraFrustumPlane    = ExtractFrustumPlanes(viewproj);

        constexpr VkExtent2D cascadeExtent = {SHADOWMAP_SIZE, SHADOWMAP_SIZE};

        static constexpr VkCommandBufferInheritanceInfo inheritanceInfo = {
                .sType       = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
                .pNext       = nullptr,
                .renderPass  = VK_NULL_HANDLE,
                .subpass     = 0,
                .framebuffer = VK_NULL_HANDLE,
        };

        for (uint32_t cascadeIndex = 0; cascadeIndex < CASCADECOUNT; ++cascadeIndex)
        {
            JobSystem::Execute(
                    cascadeContext,
                    [this,
                     cascadeIndex,
                     cmd             = commandBuffers[cascadeIndex],
                     frustumPlane    = m_CascadeFrustumPlanes[cascadeIndex],
                     depthAttachment = vkinit::depth_attachment_info(m_CascadeImageViews[cascadeIndex], VK_ATTACHMENT_LOAD_OP_CLEAR),
                     globalDescriptor,
                     &inDrawContext,
                     sceneAddress,
                     cameraFrustumPlane,
                     materialBufferAddress](const JobSystem::JobDispatchArgs &)
                    {
                        VK_CHECK(vkResetCommandBuffer(cmd, 0));

                        const VkCommandBufferBeginInfo bi = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, &inheritanceInfo);
                        VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
                        VkUtil::transition_image_aspect(cmd,
                                                        m_CascadeImage,
                                                        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                                        VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL,
                                                        VK_IMAGE_ASPECT_DEPTH_BIT, 1, CASCADECOUNT);

                        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Pipeline);
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 0, 1, &globalDescriptor.first, 0, nullptr);
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 1, 1, &globalDescriptor.second, 0, nullptr);

                        constexpr VkViewport viewport = {
                                .x = 0.f, .y = 0.f, .width = float(SHADOWMAP_SIZE), .height = float(SHADOWMAP_SIZE), .minDepth = 0.f, .maxDepth = 1.f};
                        constexpr VkRect2D scissor = {{0, 0}, {SHADOWMAP_SIZE, SHADOWMAP_SIZE}};

                        vkCmdSetViewport(cmd, 0, 1, &viewport);
                        vkCmdSetScissor(cmd, 0, 1, &scissor);
                        vkCmdSetDepthBias(cmd, 1.25f, 0.f, 1.75f);

                        const VkRenderingInfo renderCascadeInfo = vkinit::rendering_info(cascadeExtent, nullptr, &depthAttachment);
                        vkCmdBeginRendering(cmd, &renderCascadeInfo);

                        for (const auto &object : inDrawContext.OpaqueSurfaces)
                        {
                            if (!IsNodeVisible(frustumPlane, object.Transform, object.SphereBound))
                                continue;

                            vkCmdBindIndexBuffer(cmd, object.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

                            const GPUDrawPushConstants push_constants{
                                    .WorldMatrix    = object.Transform,
                                    .SceneBuffer    = sceneAddress,
                                    .VertexBuffer   = object.VertexAddress,
                                    .MaterialBuffer = materialBufferAddress,
                                    .CascadeIndex   = cascadeIndex,
                                    .MaterialIndex  = object.MaterialIndex,
                            };
                            vkCmdPushConstants(cmd,
                                               m_Pipeline->Layout,
                                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                               0,
                                               sizeof(push_constants),
                                               &push_constants);
                            vkCmdDrawIndexed(cmd, object.IndexCount, 1, object.FirstIndex, 0, 0);
                        }

                        vkCmdEndRendering(cmd);
                        VkUtil::transition_image_aspect(cmd, m_CascadeImage, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL,
                                                        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                                        VK_IMAGE_ASPECT_DEPTH_BIT,
                                                        1,
                                                        CASCADECOUNT);
                        VK_CHECK(vkEndCommandBuffer(cmd));
                    });
        }
        //std::this_thread::sleep_for(std::chrono::nanoseconds(1));
        //ME_LOG(LogCascadeShadowPass, Info, "Cascade jobs submitted");
        JobSystem::Wait(cascadeContext);
        //ME_LOG(LogCascadeShadowPass, Info, "Cascade jobs completed");

        timer.Update();
    }

    void CascadeShadowPass::UpdateCascade(const Camera *inCamera, const glm::vec3 &inLightDirection)
    {
        PROFILE_FUNCTION();

        std::array<float, CASCADECOUNT> cascadeSplits{};

        const float nearClip{inCamera->GetNearClip()};
        const float farClip{inCamera->GetFarClip()};
        const float clipRange{farClip - nearClip};

        const float minZ = nearClip;
        const float maxZ = nearClip + clipRange;

        const float range = maxZ - minZ;
        const float ratio = maxZ / minZ;

        constexpr float cascadeSplitLambda{0.95f};
        const glm::mat4 inverseCamera = glm::inverse(inCamera->GetProjection() * inCamera->GetViewMatrix());
        const glm::vec3 lightDirection = glm::normalize(inLightDirection);

        float lastSplitDist = 0.f;
        for (size_t i = 0; i < CASCADECOUNT; i++)
        {
            {
                const float p       = (i + 1) / static_cast<float>(CASCADECOUNT);
                const float log     = minZ * std::pow(ratio, p);
                const float uniform = minZ + range * p;
                const float d       = cascadeSplitLambda * (log - uniform) + uniform;
                cascadeSplits[i]    = (d - nearClip) / clipRange;
            }

            const float                    splitDist      = cascadeSplits[i];
            std::array<glm::vec3, 8> frustumCorners = {
                    glm::vec3(-1.0f, 1.0f, 0.0f),
                    glm::vec3(1.0f, 1.0f, 0.0f),
                    glm::vec3(1.0f, -1.0f, 0.0f),
                    glm::vec3(-1.0f, -1.0f, 0.0f),
                    glm::vec3(-1.0f, 1.0f, 1.0f),
                    glm::vec3(1.0f, 1.0f, 1.0f),
                    glm::vec3(1.0f, -1.0f, 1.0f),
                    glm::vec3(-1.0f, -1.0f, 1.0f),
            };

            for (uint32_t j = 0; j < 8; j++)
            {
                glm::vec4 corner = inverseCamera * glm::vec4(frustumCorners[j], 1.f);
                corner /= corner.w;
                frustumCorners[j]         = glm::vec3(corner);
            }

            for (uint32_t j = 0; j < 4; j++)
            {
                const glm::vec3 dist  = frustumCorners[j + 4] - frustumCorners[j];
                frustumCorners[j + 4] = frustumCorners[j] + (dist * splitDist);
                frustumCorners[j]     = frustumCorners[j] + (dist * lastSplitDist);
            }

            glm::vec3 frustumCenter = glm::vec3(0.f);
            for (uint32_t j = 0; j < 8; j++)
            {
                frustumCenter += frustumCorners[j];
            }
            frustumCenter /= 8.f;

            float radius = 0.f;
            for (uint32_t j = 0; j < 8; j++)
            {
                const float distance = glm::length(frustumCorners[j] - frustumCenter);
                radius               = glm::max(radius, distance);
            }
            
            const glm::mat4 lightViewMatrix = glm::lookAtRH(frustumCenter - lightDirection * radius, frustumCenter, glm::vec3(0.f, 1.f, 0.f));
            glm::mat4 lightOrthoMatrix = glm::orthoRH_ZO(-radius, radius, -radius, radius, 0.005f, radius * 2.f);
            lightOrthoMatrix[1][1] *= -1.0f;
            
            m_Cascade[i].DepthSplit         = (nearClip + splitDist * clipRange) * -1.f;
            m_Cascade[i].ViewProjectMatrix = lightOrthoMatrix * lightViewMatrix;
            m_CascadeFrustumPlanes[i]       = ExtractFrustumPlanes(m_Cascade[i].ViewProjectMatrix);

            lastSplitDist = splitDist;
        }

    }
       
    void CascadeShadowPass::CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, VkFormat inImageFormat)
    {
        constexpr VkPushConstantRange matrixRange{
                .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = sizeof(GPUDrawPushConstants)};
        const VkDevice device = LogicalDevice::GetDevice();

        const VkPipelineLayoutCreateInfo layoutInfo =
                vkinit::pipeline_layout_create_info(static_cast<uint32_t>(inDescriptorLaouts.size()), inDescriptorLaouts.data(), &matrixRange);

        VkPipelineLayout layout;
        VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout));

        const std::string vertPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/cascade_shadow.vert";
        const std::string fragPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/cascade_shadow.frag";

        ShaderModule vertModule(device, vertPath, EShaderStage::Vertex);
        ShaderModule fragModule(device, fragPath, EShaderStage::Fragment);

        const std::vector<VkVertexInputBindingDescription>   vertexInputBindings{};
        const std::vector<VkVertexInputAttributeDescription> vertexInputAttributes{};
        const VkPipelineVertexInputStateCreateInfo           vertexInputInfo =
                vkinit::pipeline_vertex_input_state_create_info(vertexInputBindings, vertexInputAttributes);

        VkPipelines::PipelineBuilder pipelineBuilder;
        pipelineBuilder.Clear();
        pipelineBuilder.SetVertexInput(vertexInputInfo);
        pipelineBuilder.SetPolygonMode(VK_POLYGON_MODE_FILL);
        pipelineBuilder.SetLayout(layout);
        pipelineBuilder.SetShaders(vertModule.GetModule(), fragModule.GetModule());
        pipelineBuilder.SetInputTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        pipelineBuilder.EnableDepthTest(true, VK_COMPARE_OP_LESS);
        pipelineBuilder.SetDepthFormat(inImageFormat);
        pipelineBuilder.SetMultisamplingNone();
        pipelineBuilder.SetCullMode(VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        pipelineBuilder.DisableBlending();
        pipelineBuilder.SetDepthBiasEnable(VK_TRUE);
        //pipelineBuilder.EnableDepthClamp(VK_TRUE);
        /*pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_DEPTH_BIAS);
        pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_DEPTH_BIAS);
        pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE);
        pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE);
        pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE);
        pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_CULL_MODE);*/

        VkPipeline shadowPipeline = pipelineBuilder.BuildPipline(device, 0);
        std::cerr << "[CascadeShadowPass] OpaquePipeline->Pipeline: " << shadowPipeline << std::endl;

        std::cerr << "Direct shadowPipeline, Layout: " << layout << std::endl;

        m_Pipeline = std::make_unique<PipelineData>(shadowPipeline, layout);
    }

} // namespace MamontEngine