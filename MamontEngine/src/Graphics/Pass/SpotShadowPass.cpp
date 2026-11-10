#include "Graphics/Pass/SpotShadowPass.h"

#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Devices/PhysicalDevice.h"

#include <Graphics/Shader/ShaderModule.h>
#include "Graphics/Resources/Materials/MaterialAllocator.h"

#include "Utils/VkPipelines.h"
#include "Utils/VkImages.h"
#include "Utils/VkInitializers.h"

#include "Utils/Profile.h"

#include "Core/Engine.h"
#include "Core/Log.h"
#include "Utils/Utilities.h"

#include "Graphics/DebugRenderer.h";


namespace MamontEngine
{
    struct SpotShadowPushConstant
    {
        glm::mat4       WorldMatrix{glm::mat4(1.f)};
        VkDeviceAddress VertexBuffer{0};
        VkDeviceAddress MaterialBuffer{0};
        uint32_t        MaterialIndex{0};
        uint32_t        LightIndex{0};
        float           _pad0;
    };

    SpotShadowPass::SpotShadowPass()
    {
        
    }

    SpotShadowPass::~SpotShadowPass()
    {
    
    }

    void SpotShadowPass::Render(VkCommandBuffer                             cmd,
                                std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                                const DrawContext                          &inDrawContext,
                                const glm::mat4                            &viewproj)
    {
        PROFILE_FUNCTION();

        const auto &contexDevice = MEngine::Get().GetContextDevice();
        const auto materialBufferAddress{MaterialAllocator::GetBufferAddess()};

        const auto &currentFrame = contexDevice.GetCurrentFrame();

        const auto draw = [&](const RenderObject &r, uint32_t lightIndex)
        {
            vkCmdBindIndexBuffer(cmd, r.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

            const SpotShadowPushConstant pushConstants{
                .WorldMatrix  = r.Transform,
                .VertexBuffer = r.VertexAddress,
                .MaterialBuffer = materialBufferAddress,
                .MaterialIndex = r.MaterialIndex,
                .LightIndex = lightIndex
            };

            constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(SpotShadowPushConstant))};
            vkCmdPushConstants(cmd, m_Pipeline->Layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, constantsSize, &pushConstants);

            vkCmdDrawIndexed(cmd, r.IndexCount, 1, r.FirstIndex, 0, 0);
        };

        const VkCommandBufferInheritanceRenderingInfo inheritanceDynamicInfo{
            .sType                 = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO,
            .viewMask              = 0,
            .colorAttachmentCount  = 0,
            .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT,
            .rasterizationSamples  = VK_SAMPLE_COUNT_1_BIT
        };

        const VkCommandBufferInheritanceInfo inheritanceInfo = {
                .sType       = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
                .pNext       = &inheritanceDynamicInfo,
                .renderPass  = VK_NULL_HANDLE,
                .subpass     = 0,
                .framebuffer = VK_NULL_HANDLE,
        };

        const VkCommandBufferBeginInfo cmdSecondaryBeginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, &inheritanceInfo);
        VK_CHECK(vkBeginCommandBuffer(cmd, &cmdSecondaryBeginInfo));

        constexpr VkExtent2D extent       = {.width = SHADOWMAP_DIMENSION, .height = SHADOWMAP_DIMENSION};

        for (uint32_t i = 0; i < m_LightCount; ++i)
        {
            const Texture &shadowImage = contexDevice.SpotShadowImages[i];
            VkUtil::transition_image(cmd, shadowImage.Image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

            VkRenderingAttachmentInfo depthAttachment = vkinit::depth_attachment_info(shadowImage.ImageView, VK_ATTACHMENT_LOAD_OP_CLEAR);
            depthAttachment.clearValue.depthStencil         = {1.f, 0};
            depthAttachment.loadOp                          = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depthAttachment.storeOp                         = VK_ATTACHMENT_STORE_OP_STORE;

            const VkRenderingInfo renderCascadeInfo = vkinit::rendering_info(extent, nullptr, &depthAttachment);

            vkCmdBeginRendering(cmd, &renderCascadeInfo);

            const VkViewport viewport = {.x        = 0.0f,
                                         .y        = 0.0f,
                                         .width    = static_cast<float>(extent.width),
                                         .height   = static_cast<float>(extent.height),
                                         .minDepth = 0.0f,
                                         .maxDepth = 1.0f};

            const VkRect2D scissor = {.offset = {0, 0}, .extent = extent};

            vkCmdSetViewport(cmd, 0, 1, &viewport);
            vkCmdSetScissor(cmd, 0, 1, &scissor);
            vkCmdSetDepthBias(cmd, 1.25f, 0.0f, 1.75f);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 0, 1, &globalDescriptor.first, 0, nullptr);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 1, 1, &globalDescriptor.second, 0, nullptr);

            for (const auto &object : inDrawContext.OpaqueSurfaces)
            {
                draw(object, i);
            }

            vkCmdEndRendering(cmd);

            VkUtil::transition_image(cmd, shadowImage.Image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
        }

        VK_CHECK(vkEndCommandBuffer(cmd));
    }

    void SpotShadowPass::CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, VkFormat inImageFormat)
    {
        constexpr VkPushConstantRange matrixRange{
                .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = sizeof(SpotShadowPushConstant)};

        const VkDevice &device = LogicalDevice::GetDevice();

        const VkPipelineLayoutCreateInfo layoutInfo =
                vkinit::pipeline_layout_create_info(static_cast<uint32_t>(inDescriptorLaouts.size()), inDescriptorLaouts.data(), &matrixRange, 1);

        VkPipelineLayout layout;
        VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout));

        const std::string pointFragmentShadowPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/spot_shadow.frag";
        const std::string pointShadowVertPath     = DEFAULT_ASSETS_DIRECTORY + "Shaders/spot_shadow.vert";

        ShaderModule fragModule(device, pointFragmentShadowPath, EShaderStage::Fragment);
        ShaderModule vertModule(device, pointShadowVertPath, EShaderStage::Vertex);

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
        pipelineBuilder.EnableDepthTest(true, VK_COMPARE_OP_LESS_OR_EQUAL);
        pipelineBuilder.SetDepthFormat(VK_FORMAT_D32_SFLOAT);
        pipelineBuilder.SetMultisamplingNone();
        pipelineBuilder.SetCullMode(VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        pipelineBuilder.DisableBlending();
        pipelineBuilder.EnableDepthClamp(VK_TRUE);
        pipelineBuilder.AddDynamicState(VK_DYNAMIC_STATE_DEPTH_BIAS);

        VkPipeline pointPipeline = pipelineBuilder.BuildPipline(device, 0);

        std::cerr << "spotPipeline: " << pointPipeline << std::endl;
        std::cerr << "spotPipeline, Layout: " << layout << std::endl;

        m_Pipeline = std::make_unique<PipelineData>(pointPipeline, layout);

        pipelineBuilder.Clear();
    }

    void SpotShadowPass::UpdateLights(const LightData &inLightData)
    {
        m_LightCount = inLightData.SpotLightCount;

        for (uint32_t i = 0; i < m_LightCount; ++i)
        {
            const SpotLight &light = inLightData.SpotLights[i];
            const float      fov       = std::clamp(2.0f * light.OuterAngle, glm::radians(1.0f), glm::radians(179.0f));
            const float      aspect = 1.0f;
            const glm::vec3  direction = glm::normalize(light.Direction);

            glm::mat4 proj = glm::perspectiveRH_ZO(fov, aspect, 0.05f, light.Radius);
            proj[1][1] *= -1.f;

            const glm::mat4 view = glm::lookAtRH(light.Position, light.Position + direction, UP_VECTOR);

            m_ViewProjs[i] =  proj * view;
            glm::vec3 start{light.Position};
            glm::vec3 end{8.f};
            DebugRenderer::DrawLine(light.Position, light.Position + direction);
        }
    }

} // namespace MamontEngine
