#pragma once

#include "Graphics/Pass/RenderPass.h"
#include "Graphics/Frustum.h"

namespace MamontEngine
{
    class Camera;
    class PipelineData;
    class Texture;

    class PointShadowPass : public RenderPass
    {
    public:
        PointShadowPass(std::array<Texture, MAX_POINT_LIGHT>& inShadowCubeImages);
        ~PointShadowPass();

        virtual void Render(VkCommandBuffer                             cmd,
                            std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                            const DrawContext                          &inDrawContext,
                            const glm::mat4                            &viewproj) override;

        virtual void Render(std::span<VkCommandBuffer>                  commandBuffers,
                            std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                            const DrawContext                          &inDrawContext,
                            const glm::mat4                            &viewproj) override;

        void CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, VkFormat inImageFormat);

        void UpdateLights(const Camera* inCamera, const LightData& inLightData);


    private:
        std::array<glm::mat4, MAX_POINT_LIGHT * SHADOW_FACE_NUM> m_ShadowFaceCubes;

        std::array<Texture, MAX_POINT_LIGHT>& shadowCubeImages;

        std::array<AllocatedBuffer, FRAME_OVERLAP> m_Buffer;
        std::array<AllocatedBuffer, FRAME_OVERLAP> m_StagingBuffers;

        std::array<FrustumPlane, MAX_POINT_LIGHT * SHADOW_FACE_NUM> m_FrustumFaces; 

        uint32_t m_LightCount{0};
    };
} // namespace MamontEngine
