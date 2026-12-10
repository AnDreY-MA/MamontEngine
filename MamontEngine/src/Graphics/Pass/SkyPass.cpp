#include "SkyPass.h"
#include "Core/Engine.h"
#include "Core/Log.h"

#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Resources/Models/Mesh.h"
#include "Graphics/Shader/ShaderModule.h"


#include "Utils//VkDestriptor.h"
#include "Utils//VkInitializers.h"
#include "Utils//VkPipelines.h"
#include "Utils/Profile.h"

namespace MamontEngine
{
    SkyPass::SkyPass()
    {
        const std::string cubePath = DEFAULT_ASSETS_DIRECTORY + "Models/cube.glb";

        m_Skybox = std::make_unique<Model>(0, cubePath);
        m_Skybox->CollectDraws(m_SkyboxContext, {});

        const RenderObject   &object        = m_SkyboxContext.OpaqueSurfaces[0];
        const VkDeviceAddress vertexAddress = object.VertexAddress;

        MEngine::Get().GetContextDevice().CreatePrefilteredCubeTexture(vertexAddress,
                                                                       [object](VkCommandBuffer cmd)
                                                                       {
                                                                           vkCmdBindIndexBuffer(cmd, object.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

                                                                           vkCmdDrawIndexed(cmd, object.IndexCount, 1, object.FirstIndex, 0, 0);
                                                                       });
    }

    SkyPass::~SkyPass()
    {
        m_SkyboxContext.Clear();
        m_Skybox.reset();
    }

    void SkyPass::CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, std::pair<VkFormat, VkFormat> inImageFormats)
    {
        const VkDevice &device = LogicalDevice::GetDevice();

        m_ImageFormats = inImageFormats;

        constexpr VkPushConstantRange matrixRange{
                .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = sizeof(GPUDrawPushConstants)};

        const VkPipelineLayoutCreateInfo skyboxlayoutInfo =
                vkinit::pipeline_layout_create_info(inDescriptorLaouts.size(), inDescriptorLaouts.data(), &matrixRange, 1);

        VkPipelineLayout skyboxLayout;
        VK_CHECK(vkCreatePipelineLayout(device, &skyboxlayoutInfo, nullptr, &skyboxLayout));

        const std::string vertPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/skybox.vert";
        const std::string fragPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/skybox.frag";

        ShaderModule vertModule(device, vertPath, EShaderStage::Vertex);
        ShaderModule fragModule(device, fragPath, EShaderStage::Fragment);

        if (!vertModule.IsValid() || !fragModule.IsValid())
        {
            Log::Error("[SkyPass] Vert module or FragModule is not valid");
            return;
        }

        VkPipelineCacheCreateInfo pipelineCacheInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        VkPipelineCache           skyPipelineCache{VK_NULL_HANDLE};
        VK_CHECK(vkCreatePipelineCache(device, &pipelineCacheInfo, nullptr, &skyPipelineCache));

        const std::vector<VkVertexInputBindingDescription>   vertexInputBindings{};
        const std::vector<VkVertexInputAttributeDescription> vertexInputAttributes{};
        const VkPipelineVertexInputStateCreateInfo           vertexInputInfo =
                vkinit::pipeline_vertex_input_state_create_info(vertexInputBindings, vertexInputAttributes);

        VkPipelines::PipelineBuilder pipelineBuilder;
        pipelineBuilder.Clear();
        pipelineBuilder.SetShaders(vertModule.GetModule(), fragModule.GetModule());
        pipelineBuilder.SetInputTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        pipelineBuilder.SetPolygonMode(VK_POLYGON_MODE_FILL);
        pipelineBuilder.SetDepthFormat(inImageFormats.second);
        pipelineBuilder.SetColorAttachmentFormat(inImageFormats.first);
        pipelineBuilder.SetVertexInput(vertexInputInfo);
        pipelineBuilder.SetLayout(skyboxLayout);
        pipelineBuilder.SetCullMode(VK_CULL_MODE_FRONT_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        pipelineBuilder.EnableDepthTest(VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        pipelineBuilder.DisableBlending();
        pipelineBuilder.SetCache(skyPipelineCache);
        //pipelineBuilder.SetMultisamplingNone();
        VkPipelineMultisampleStateCreateInfo multisampleInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisampleInfo.rasterizationSamples  = VK_SAMPLE_COUNT_4_BIT;
        multisampleInfo.sampleShadingEnable   = VK_FALSE;
        multisampleInfo.minSampleShading      = 0.25f;
        multisampleInfo.pSampleMask           = nullptr;
        multisampleInfo.alphaToCoverageEnable = VK_TRUE;
        multisampleInfo.alphaToOneEnable      = VK_TRUE;

        pipelineBuilder.SetMultisampling(multisampleInfo);

        m_Pipeline = std::make_unique<PipelineData>(pipelineBuilder.BuildPipline(device), skyboxLayout, skyPipelineCache);
        std::cerr << "[SkyPass] OpaquePipeline->Pipeline: " << m_Pipeline->Pipeline << std::endl;

    }

    void SkyPass::Render(VkCommandBuffer cmd, VkDescriptorSet globalDescriptor, const Texture &inDrawImage, const Texture &inDepthImage)
    {
        PROFILE_FUNCTION();

        /*constexpr VkCommandBufferInheritanceInfo inheritanceInfo = {
                .sType       = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
                .pNext       = nullptr,
                .renderPass  = VK_NULL_HANDLE,
                .subpass     = 0,
                .framebuffer = VK_NULL_HANDLE,
        };

        const VkCommandBufferBeginInfo bi = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, &inheritanceInfo);
        VK_CHECK(vkResetCommandBuffer(cmd, 0));
        VK_CHECK(vkBeginCommandBuffer(cmd, &bi));*/
        auto               &contextDevice = MEngine::Get().GetContextDevice();
        const RenderObject &object = m_SkyboxContext.OpaqueSurfaces[0];

        const auto &sceneBuffer = contextDevice.GetCurrentFrame().SceneDataBuffer;

        constexpr VkClearValue          clearColor      = {.color = {0.0f, 0.0f, 0.0f, 0.0f}};
        constexpr VkClearValue          clearDepth      = {.depthStencil = {1.0f, 0}};
        VkRenderingAttachmentInfo       colorAttachment = vkinit::attachment_info(inDrawImage.ImageView, &clearColor);
        colorAttachment.loadOp                          = VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAttachment.storeOp                         = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingAttachmentInfo depthAttachment = vkinit::depth_attachment_info(inDepthImage.ImageView, VK_ATTACHMENT_LOAD_OP_CLEAR, 1.f);
        depthAttachment.storeOp                         = VK_ATTACHMENT_STORE_OP_STORE;
        const VkExtent2D                extent          = {inDrawImage.ImageExtent.width, inDrawImage.ImageExtent.height};
        const VkRenderingInfo           renderInfo      = vkinit::rendering_info(extent, &colorAttachment, &depthAttachment);

        vkCmdBeginRendering(cmd, &renderInfo);
        const VkViewport viewport = {.x        = 0.0f,
                                     .y        = 0.0f,
                                     .width    = static_cast<float>(extent.width),
                                     .height   = static_cast<float>(extent.height),
                                     .minDepth = 0.0f,
                                     .maxDepth = 1.0f};

        const VkRect2D scissor = {.offset = {0, 0}, .extent = extent};

        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &scissor);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Pipeline);

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_Pipeline->Layout, 0, 1, &globalDescriptor, 0, nullptr);

        vkCmdBindIndexBuffer(cmd, object.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

        const GPUDrawPushConstants push_constants{
                .WorldMatrix  = glm::mat4(1.f),
                .SceneBuffer  = sceneBuffer.Address,
                .VertexBuffer = object.VertexAddress,
        };

        constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(GPUDrawPushConstants))};
        vkCmdPushConstants(cmd, m_Pipeline->Layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, constantsSize, &push_constants);

        vkCmdDrawIndexed(cmd, object.IndexCount, 1, object.FirstIndex, 0, 0);

        vkCmdEndRendering(cmd);
        //VK_CHECK(vkEndCommandBuffer(cmd));

    }
} // namespace MamontEngine
