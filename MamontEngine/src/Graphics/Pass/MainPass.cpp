#include "MainPass.h"
#include "Core/ContextDevice.h"
#include "Core/Engine.h"
#include "Core/JobSystem.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Graphics/Shader/ShaderModule.h"
#include "Graphics/Vulkan/Pipelines/PipelineData.h"
#include "Utils//VkDestriptor.h"
#include "Utils//VkInitializers.h"
#include "Utils//VkPipelines.h"
#include "Utils/Profile.h"
#include "Graphics/DebugRenderer.h"

namespace MamontEngine
{
    MainPass::MainPass()
    {
    }

    void MainPass::Render(VkCommandBuffer                             cmd,
                          std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                          std::pair<const Texture &, const Texture &> inImages,
                          const DrawContext                          &inDrawContext,
                          const FrustumPlane                         &inFrustum)
    {
        PROFILE_FUNCTION();

        auto& contextDevice = MEngine::Get().GetContextDevice();


        const VkExtent2D extent{inImages.first.ImageExtent.width, inImages.first.ImageExtent.height};

        constexpr VkClearValue          clearColor      = {.color = {0.0f, 0.0f, 0.0f, 0.0f}};
        constexpr VkClearValue          clearDepth      = {.depthStencil = {1.0f, 0}};
        VkRenderingAttachmentInfo colorAttachment = vkinit::attachment_info(inImages.first.ImageView, nullptr);
        colorAttachment.loadOp                          = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAttachment.storeOp                         = VK_ATTACHMENT_STORE_OP_DONT_CARE; // MSAA-вложение не нужно
        colorAttachment.resolveImageView                = contextDevice.MultiSampleTexture.ResolveTexture.ImageView;
        colorAttachment.resolveMode                     = VK_RESOLVE_MODE_AVERAGE_BIT;
        colorAttachment.resolveImageLayout              = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; 
        VkRenderingAttachmentInfo depthAttachment = vkinit::depth_attachment_info(inImages.second.ImageView, VK_ATTACHMENT_LOAD_OP_CLEAR, 1.f);

        const VkRenderingInfo renderInfo = vkinit::rendering_info(extent, &colorAttachment, &depthAttachment);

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
        vkCmdSetDepthBias(cmd, 0, 0, 0);

        constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(GPUDrawPushConstants))};

        const auto &sceneBuffer = MEngine::Get().GetContextDevice().GetFrameAt(0).SceneDataBuffer;

        const auto materialBufferAddress{MaterialAllocator::GetBufferAddess()};

        const auto draw = [&](const RenderObject &r, VkPipelineLayout layout) -> void
        {
            vkCmdBindIndexBuffer(cmd, r.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);

            const GPUDrawPushConstants push_constants{.WorldMatrix    = r.Transform,
                                                      .SceneBuffer    = sceneBuffer.Address,
                                                      .VertexBuffer   = r.VertexAddress,
                                                      .MaterialBuffer = materialBufferAddress,
                                                      .MaterialIndex  = r.MaterialIndex};

            vkCmdPushConstants(cmd, m_OpaquePipeline->Layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, constantsSize, &push_constants);

            vkCmdDrawIndexed(cmd, r.IndexCount, 1, r.FirstIndex, 0, 0);
        };

        m_DrawObjectCount = 0;

        JobSystem::Context ctx;

        const auto drawObjects = [&](const std::vector<RenderObject> &objects, VkPipelineLayout layout) -> void
        {
            JobSystem::Dispatch(ctx,
                                objects.size(),
                                256,
                                [&, objects](const JobSystem::JobDispatchArgs &args)
                                {
                                    PROFILE_ZONE("Draw Object");
                                    const auto &object = objects[args.JobIndex];
                                    if (IsNodeVisible(inFrustum, object.Transform, object.SphereBound))
                                    {
                                        draw(object, layout);
                                        m_DrawObjectCount++;
                                    }
                                });
        };

        if (!inDrawContext.OpaqueSurfaces.empty())
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_OpaquePipeline->Pipeline);

            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_OpaquePipeline->Layout, 0, 1, &globalDescriptor.first, 0, nullptr);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_OpaquePipeline->Layout, 1, 1, &globalDescriptor.second, 0, nullptr);

            drawObjects(inDrawContext.OpaqueSurfaces, m_OpaquePipeline->Layout);
        }

        if (!inDrawContext.TransparentSurfaces.empty())
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TransperentPipeline->Pipeline);

            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TransperentPipeline->Layout, 0, 1, &globalDescriptor.first, 0, nullptr);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TransperentPipeline->Layout, 1, 1, &globalDescriptor.second, 0, nullptr);

            drawObjects(inDrawContext.TransparentSurfaces, m_TransperentPipeline->Layout);
        }

        JobSystem::Wait(ctx);

        vkCmdEndRendering(cmd);

    }

    void MainPass::CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, std::pair<VkFormat, VkFormat> inImageFormats)
    {
        const VkDevice &device = LogicalDevice::GetDevice();

        const std::string meshFragPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/mesh_frag.glsl";
        const std::string meshVertPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/mesh_vert.glsl";

        ShaderModule fragmentModule(device, meshFragPath, EShaderStage::Fragment);
        ShaderModule vertexModule(device, meshVertPath, EShaderStage::Vertex);

        constexpr VkPushConstantRange matrixRange{
                .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = sizeof(GPUDrawPushConstants)};

        const VkPipelineLayoutCreateInfo mesh_layout_info =
                vkinit::pipeline_layout_create_info(inDescriptorLaouts.size(), inDescriptorLaouts.data(), &matrixRange, 1);

        VkPipelineLayout newLayout;
        VK_CHECK(vkCreatePipelineLayout(device, &mesh_layout_info, nullptr, &newLayout));

        VkPipelineCacheCreateInfo pipelineCacheInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        VkPipelineCache           opacPipelineCache{VK_NULL_HANDLE};
        VK_CHECK(vkCreatePipelineCache(device, &pipelineCacheInfo, nullptr, &opacPipelineCache));

        const std::vector<VkVertexInputBindingDescription>   vertexInputBindings{};
        const std::vector<VkVertexInputAttributeDescription> vertexInputAttributes{};
        const VkPipelineVertexInputStateCreateInfo           vertexInputInfo =
                vkinit::pipeline_vertex_input_state_create_info(vertexInputBindings, vertexInputAttributes);

        VkPipelines::PipelineBuilder pipelineBuilder;
        pipelineBuilder.SetShaders(vertexModule.GetModule(), fragmentModule.GetModule());
        //pipelineBuilder.SetVertexInput({});
        pipelineBuilder.SetInputTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        pipelineBuilder.SetPolygonMode(VK_POLYGON_MODE_FILL);
        pipelineBuilder.SetCullMode(VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        //pipelineBuilder.SetMultisamplingNone();
        VkPipelineMultisampleStateCreateInfo multisampleInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisampleInfo.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT;
        multisampleInfo.sampleShadingEnable  = VK_FALSE;
        multisampleInfo.minSampleShading     = 0.25f;
        multisampleInfo.pSampleMask          = nullptr;
        multisampleInfo.alphaToCoverageEnable = VK_TRUE;
        multisampleInfo.alphaToOneEnable      = VK_TRUE;

        pipelineBuilder.SetMultisampling(multisampleInfo);
        pipelineBuilder.DisableBlending();
        pipelineBuilder.EnableDepthTest(VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        pipelineBuilder.SetColorAttachmentFormat(inImageFormats.first);
        pipelineBuilder.SetDepthFormat(inImageFormats.second);
        pipelineBuilder.SetLayout(newLayout);
        pipelineBuilder.SetCache(opacPipelineCache);

        const VkPipeline opaquePipeline = pipelineBuilder.BuildPipline(device);
        m_OpaquePipeline                = std::make_unique<PipelineData>(opaquePipeline, newLayout, opacPipelineCache);

        std::cerr << "[MainPass] OpaquePipeline->Pipeline: " << m_OpaquePipeline->Pipeline << std::endl;
        std::cerr << "[MainPass] OpaquePipeline->Pipeline, newLayout: " << newLayout << std::endl;


        // Transparent
        {
            VkPipelineCache transPipelineCache{VK_NULL_HANDLE};
            VK_CHECK(vkCreatePipelineCache(device, &pipelineCacheInfo, nullptr, &transPipelineCache));
            VkPipelineLayout transparentLayout;
            VK_CHECK(vkCreatePipelineLayout(device, &mesh_layout_info, nullptr, &transparentLayout));
            pipelineBuilder.SetLayout(transparentLayout);
            pipelineBuilder.EnableBlendingAdditive();
            pipelineBuilder.SetCache(transPipelineCache);

            m_TransperentPipeline = std::make_unique<PipelineData>(pipelineBuilder.BuildPipline(device), transparentLayout, transPipelineCache);
            std::cerr << "TransparentPipeline->Pipeline: " << m_TransperentPipeline->Pipeline << std::endl;
            std::cerr << "TransparentPipeline->Pipeline, layout: " << m_TransperentPipeline->Layout << std::endl;
        }
    }
} // namespace MamontEngine
