#include "Graphics/DebugRenderer.h"
#include <Utils/Profile.h>
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Resources/Models/Mesh.h"
#include "Graphics/Resources/Textures/Texture.h"
#include "Graphics/Vulkan/Allocator.h"
#include "Graphics/Vulkan/Buffers/Buffer.h"
#include "Graphics/Vulkan/Pipelines/PipelineData.h"
#include "Graphics/Shader/ShaderModule.h"

#include "Utils//VkPipelines.h"
#include "Utils//VkDestriptor.h"
#include "Utils//VkInitializers.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogDebugRenderer);

    namespace DebugRenderer
    {
        constexpr uint32_t MAX_VERTEX_COUNT      = 1024;
        constexpr uint32_t MAX_DEBUG_POINT_COUNT = 64;

        struct DebugPoint
        {
            glm::vec3 Position;
            glm::vec4 Color;
            float     Size;
        };

        struct DebugPushData
        {
            VkDeviceAddress SceneBuffer;
            VkDeviceAddress VertexBuffer;
        };

        struct  LineVertex
        {
            alignas(16) glm::vec3 Position;
            alignas(16) glm::vec4 Color;
        };

        static std::vector<LineVertex> s_Vertices;

        static AllocatedBuffer                      s_LineBuffer;
        uint32_t                             m_VerticesCount{0};
        static std::unique_ptr<PipelineData> s_DebugDrawPipeline;
        static std::unique_ptr<PipelineData> s_PointPipeline;
        static std::vector<DebugPoint>       s_Points;
        static AllocatedBuffer               s_PointBuffer;

        void Init()
        {
            const VkDevice &device = LogicalDevice::GetDevice();
            
            const VkPipelineVertexInputStateCreateInfo           vertexInputInfo = vkinit::pipeline_vertex_input_state_create_info({}, {});

            {
                s_LineBuffer.Create(sizeof(LineVertex) * MAX_VERTEX_COUNT,
                                    VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_2_SHADER_DEVICE_ADDRESS_BIT,
                                    VMA_MEMORY_USAGE_CPU_TO_GPU);

                const std::string meshFragPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/debug_draw.frag";
                const std::string meshVertPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/debug_draw.vert";

                ShaderModule fragmentModule(device, meshFragPath, EShaderStage::Fragment);
                ShaderModule vertexModule(device, meshVertPath, EShaderStage::Vertex);
                if (!fragmentModule.IsValid() || !vertexModule.IsValid())
                {
                    ME_LOG(LogDebugRenderer, Warning, "Debug Line modules is not valid");
                    return;
                }

                constexpr VkPushConstantRange matrixRange{
                        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = sizeof(DebugPushData)};

                const VkPipelineLayoutCreateInfo layoutInfo = vkinit::pipeline_layout_create_info(0, nullptr, &matrixRange, 1);
                VkPipelineLayout                 debugLayout;
                VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &debugLayout));

                VkPipelines::PipelineBuilder pipelineBuilder;

                pipelineBuilder.SetShaders(vertexModule.GetModule(), fragmentModule.GetModule());
                pipelineBuilder.SetLayout(debugLayout);
                pipelineBuilder.SetVertexInput(vertexInputInfo);
                pipelineBuilder.SetInputTopology(VK_PRIMITIVE_TOPOLOGY_LINE_LIST);
                pipelineBuilder.SetPolygonMode(VK_POLYGON_MODE_FILL);
                pipelineBuilder.SetCullMode(VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE);
                pipelineBuilder.EnableDepthTest(VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
                pipelineBuilder.SetDepthFormat(VK_FORMAT_D32_SFLOAT);
                pipelineBuilder.SetColorAttachmentFormat(VK_FORMAT_B8G8R8A8_UNORM);
                pipelineBuilder.DisableBlending();
                pipelineBuilder.SetMultisamplingNone();
                pipelineBuilder.m_DepthStencil.depthWriteEnable = VK_FALSE;
                s_DebugDrawPipeline                             = std::make_unique<PipelineData>(pipelineBuilder.BuildPipline(device), debugLayout);

                std::cerr << "DebugDrawPipeline: " << s_DebugDrawPipeline->Pipeline << std::endl;
            }

            {
                const std::string meshFragPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/debug_draw.frag";
                const std::string meshVertPath = DEFAULT_ASSETS_DIRECTORY + "Shaders/debug_point.vert";

                ShaderModule fragmentModule(device, meshFragPath, EShaderStage::Fragment);
                ShaderModule vertexModule(device, meshVertPath, EShaderStage::Vertex);
                if (!fragmentModule.IsValid() || !vertexModule.IsValid())
                {
                    ME_LOG(LogDebugRenderer, Warning, "Point modules is not valid");
                    return;
                }

                constexpr VkPushConstantRange matrixRange{
                        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, .offset = 0, .size = sizeof(DebugPushData)};

                const VkPipelineLayoutCreateInfo layoutInfo =
                        vkinit::pipeline_layout_create_info(0, nullptr, &matrixRange, 1);
                VkPipelineLayout pointLayout;
                VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &pointLayout));
                
                VkPipelines::PipelineBuilder pointBuilder;
                pointBuilder.SetShaders(vertexModule.GetModule(), fragmentModule.GetModule());
                pointBuilder.SetLayout(pointLayout);
                pointBuilder.SetVertexInput(vertexInputInfo);

                pointBuilder.SetInputTopology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
                pointBuilder.SetPolygonMode(VK_POLYGON_MODE_FILL);
                pointBuilder.SetCullMode(VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE);
                pointBuilder.SetDepthFormat(VK_FORMAT_D32_SFLOAT);
                pointBuilder.SetColorAttachmentFormat(VK_FORMAT_B8G8R8A8_UNORM);

                pointBuilder.EnableDepthTest(VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
                pointBuilder.DisableBlending();
                pointBuilder.SetMultisamplingNone();

                pointBuilder.m_DepthStencil.depthWriteEnable = VK_FALSE;

                s_PointPipeline = std::make_unique<PipelineData>(pointBuilder.BuildPipline(device), pointLayout);

                s_Points.reserve(MAX_DEBUG_POINT_COUNT);
                s_PointBuffer.Create(sizeof(DebugPoint) * MAX_DEBUG_POINT_COUNT,
                                     VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                     VMA_MEMORY_USAGE_CPU_TO_GPU);
                std::cerr << "s_PointPipeline: " << s_PointPipeline->Pipeline << std::endl;

            }
        }

        void Destroy()
        {
            s_Vertices.clear();
            s_LineBuffer.Destroy();
            s_DebugDrawPipeline.reset();
            s_PointPipeline.reset();
            s_PointBuffer.Destroy();
        }

        void Update()
        {
            m_VerticesCount = static_cast<uint32_t>(s_Vertices.size());
            if (m_VerticesCount > 0)
            {
                const VkDeviceSize bufferSize = m_VerticesCount * sizeof(LineVertex);
                s_LineBuffer.Copy(s_Vertices.data(), bufferSize);
            }

            if (const auto size = s_Points.size(); size > 0)
            {
                s_PointBuffer.Copy(s_Points.data(), size * sizeof(DebugPoint));
            }
        }

        void Render(VkCommandBuffer inCmd, const std::pair<const Texture &, const Texture &> images)
        {
            PROFILE_FUNCTION();

            const auto draw = [&](VkPipeline pipeline, VkPipelineLayout layout, uint32_t vertexCount, const void* constantData, uint32_t constantSize)
                {
                    vkCmdBindPipeline(inCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                    vkCmdPushConstants(inCmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, constantSize, constantData);
                    vkCmdDraw(inCmd, vertexCount, 1, 0, 0);
                };

            const VkExtent2D extent{images.first.ImageExtent.width, images.first.ImageExtent.height};

            constexpr VkClearValue          clearColor      = {.color = {0.0f, 0.0f, 0.0f, 0.0f}};
            constexpr VkClearValue          clearDepth      = {.depthStencil = {1.0f, 0}};
            VkRenderingAttachmentInfo colorAttachment = vkinit::attachment_info(images.first.ImageView, nullptr);
            colorAttachment.loadOp                          = VK_ATTACHMENT_LOAD_OP_LOAD;
            const VkRenderingAttachmentInfo depthAttachment = vkinit::depth_attachment_info(images.second.ImageView, VK_ATTACHMENT_LOAD_OP_CLEAR, 1.f);

            const VkRenderingInfo renderInfo = vkinit::rendering_info(extent, &colorAttachment, &depthAttachment);

            vkCmdBeginRendering(inCmd, &renderInfo);

            const VkViewport viewport = {.x        = 0.0f,
                                         .y        = 0.0f,
                                         .width    = static_cast<float>(extent.width),
                                         .height   = static_cast<float>(extent.height),
                                         .minDepth = 0.0f,
                                         .maxDepth = 1.0f};

            const VkRect2D scissor = {.offset = {0, 0}, .extent = extent};

            vkCmdSetViewport(inCmd, 0, 1, &viewport);
            vkCmdSetScissor(inCmd, 0, 1, &scissor);
            vkCmdSetDepthBias(inCmd, 0, 0, 0);

            const auto &sceneBuffer = MEngine::Get().GetContextDevice().GetCurrentFrame().SceneDataBuffer;
            
            if (const auto sizePoint = s_Points.size(); sizePoint > 0)
            {
                constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(DebugPushData))};
                const DebugPushData debugPushconstants{.SceneBuffer = sceneBuffer.Address, .VertexBuffer = s_PointBuffer.Address};

                draw(s_PointPipeline->Pipeline, s_PointPipeline->Layout, static_cast<uint32_t>(s_Points.size()) * 6, &debugPushconstants, constantsSize);
            }

            if (m_VerticesCount > 0)
            {
                const DebugPushData debugPushconstants{
                        .SceneBuffer  = sceneBuffer.Address,
                        .VertexBuffer = s_LineBuffer.Address,
                };
                constexpr uint32_t constantsSize{static_cast<uint32_t>(sizeof(DebugPushData))};

                draw(s_DebugDrawPipeline->Pipeline, s_DebugDrawPipeline->Layout, m_VerticesCount, &debugPushconstants, constantsSize);
            }


            vkCmdEndRendering(inCmd);
        }

        void ClearVertex()
        {
            m_VerticesCount = 0;
            s_Vertices.clear();
            //s_Points.clear();
        }

        void DrawPoint(const glm::vec3 inPostion, const float size, const Color &inColor)
        {
            const auto point = DebugPoint{
                inPostion, inColor.ToVector4(), size
            };
            s_Points.emplace_back(point);
        }

        void DrawLine(const glm::vec3 &inStart, const glm::vec3 &inEnd, const Color &inColor, float inWidth)
        {
            const auto startVertex = LineVertex{.Position = inStart, .Color = inColor.ToVector4()};
            s_Vertices.push_back(startVertex);
            const auto endVertex = LineVertex{.Position = inEnd, .Color = inColor.ToVector4()};
            s_Vertices.push_back(endVertex);
        }

        void Draw(const AABB &inBox, const Color &inColor, float width)
        {
            PROFILE_FUNCTION();

            const glm::vec3 &min = inBox.Min;
            const glm::vec3 &max = inBox.Max;

            const glm::vec3 v[8] = {{min.x, min.y, min.z},
                                    {max.x, min.y, min.z},
                                    {max.x, max.y, min.z},
                                    {min.x, max.y, min.z},
                                    {min.x, min.y, max.z},
                                    {max.x, min.y, max.z},
                                    {max.x, max.y, max.z},
                                    {min.x, max.y, max.z}};

            constexpr int edges[12][2] = {
                {0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}
            };

            for (const auto &e : edges)
            {
                DrawLine(v[e[0]], v[e[1]], inColor, width);
            }
        }

        void DrawFrustum(const glm::mat4 &invViewProj, const Color &color)
        {
            constexpr glm::vec3 corners[] = {glm::vec3(-1, -1, 0),
                                         glm::vec3(+1, -1, 0),
                                         glm::vec3(+1, +1, 0),
                                         glm::vec3(-1, +1, 0),
                                         glm::vec3(-1, -1, 1),
                                         glm::vec3(+1, -1, 1),
                                         glm::vec3(+1, +1, 1),
                                         glm::vec3(-1, +1, 1)};

            glm::vec3 pp[8];

            for (size_t i = 0; i < 8; ++i)
            {
                const glm::vec4 q = invViewProj * glm::vec4(corners[i], 1.f);
                pp[i]             = glm::vec3(q.x / q.w, q.y / q.w, q.z / q.w);
            }

            DrawLine(pp[0], pp[4], color);
            DrawLine(pp[1], pp[5], color);
            DrawLine(pp[2], pp[6], color);
            DrawLine(pp[3], pp[7], color);
            // near
            DrawLine(pp[0], pp[1], color);
            DrawLine(pp[1], pp[2], color);
            DrawLine(pp[2], pp[3], color);
            DrawLine(pp[3], pp[0], color);
            // x
            DrawLine(pp[0], pp[2], color);
            DrawLine(pp[1], pp[3], color);
            // far
            DrawLine(pp[4], pp[5], color);
            DrawLine(pp[5], pp[6], color);
            DrawLine(pp[6], pp[7], color);
            DrawLine(pp[7], pp[4], color);
            // x
            DrawLine(pp[4], pp[6], color);
            DrawLine(pp[5], pp[7], color);
        }

        void DrawSphere(const glm::vec3 &inCenter, const float inRadius, const Color &inColor)
        {
            if (inRadius <= 0.f)
                return;

            constexpr float TWO_PI = glm::two_pi<float>();
            constexpr uint32_t segments = 12;

            for (int i = 1; i < segments; ++i)
            {
                const float phi = glm::pi<float>() * i / segments;
                const float y   = inRadius * std::cos(phi);
                const float r   = inRadius * std::sin(phi);

                glm::vec3 prev(inCenter.x + r, inCenter.y + y, inCenter.z);

                for (int j = 1; j <= segments; ++j)
                {
                    const float     theta = 2.0f * glm::pi<float>() * j / segments;
                    const glm::vec3 cur(inCenter.x + r * std::cos(theta), inCenter.y + y, inCenter.z + r * std::sin(theta));

                    DrawLine(prev, cur, inColor);
                    prev = cur;
                }
            }

            for (int i = 0; i < segments; ++i)
            {
                const float theta = glm::pi<float>() * i / segments; 

                glm::vec3 prev;
                for (int j = 0; j <= segments * 2; ++j)
                {
                    const float phi = glm::pi<float>() * j / segments; 
                    const float y   = inRadius * std::cos(phi);
                    const float r   = inRadius * std::sin(phi);

                    const glm::vec3 cur(inCenter.x + r * std::cos(theta), inCenter.y + y, inCenter.z + r * std::sin(theta));

                    if (j > 0)
                        DrawLine(prev, cur, inColor);
                    prev = cur;
                }
            }
        }

        void DrawCircle(const glm::vec3 &inCenter, const glm::vec3 inNormal, const float inRadius, const Color &inColor)
        {
            if (inRadius <= 0.0f)
                return;

            constexpr uint32_t segments = 16;

            const glm::vec3 worldUp = std::abs(inNormal.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            const glm::vec3 right   = glm::normalize(glm::cross(inNormal, worldUp));
            const glm::vec3 up      = glm::cross(right, inNormal);

            glm::vec3 prev = inCenter + right * inCenter;

            for (int i = 1; i <= segments; ++i)
            {
                const float     theta = 2.0f * glm::pi<float>() * i / segments;
                const glm::vec3 cur   = inCenter + right * std::cos(theta) * inRadius + up * std::sin(theta) * inRadius;
                DrawLine(prev, cur, inColor);
                prev = cur;
            }
        }

        void DrawCone(const glm::vec3 &apex, const glm::vec3 &direction, float range, float halfAngleRad, const Color &color)
        {
            if (range <= 0.0f)
                return;

            constexpr int segments = 16;

            if (halfAngleRad <= 0.0f || halfAngleRad >= glm::half_pi<float>())
                return;

            if (glm::length2(direction) < 1e-6f)
                return;

            const glm::vec3 axis       = glm::normalize(direction);
            const glm::vec3 baseCenter = apex + axis * range;
            const float     baseRadius = range * std::tan(halfAngleRad);

            const glm::vec3 worldUp = std::abs(axis.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            const glm::vec3 right   = glm::normalize(glm::cross(axis, worldUp));
            const glm::vec3 up      = glm::cross(right, axis);

            std::vector<glm::vec3> circlePoints(segments);
            for (int i = 0; i < segments; ++i)
            {
                const float theta = 2.0f * glm::pi<float>() * i / segments;
                circlePoints[i]   = baseCenter + right * std::cos(theta) * baseRadius + up * std::sin(theta) * baseRadius;
            }
            for (int i = 0; i < segments; ++i)
                DrawLine(circlePoints[i], circlePoints[(i + 1) % segments], color);

            DrawLine(apex, baseCenter, color);

            const int radialStep = std::max(1, segments / 4);
            for (int i = 0; i < segments; i += radialStep)
                DrawLine(apex, circlePoints[i], color);
        }

        VkDeviceAddress GetVertexBufferAdress()
        {
            return s_LineBuffer.Address;
        }

        uint32_t GetVertexCount()
        {
            return m_VerticesCount;
        }
    } // namespace DebugRenderer
} // namespace MamontEngine
