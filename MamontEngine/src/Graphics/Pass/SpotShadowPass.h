#pragma once

#include "Graphics/Pass/RenderPass.h"

namespace MamontEngine
{
    struct LightData;

	class SpotShadowPass : public RenderPass
	{
    public:
        SpotShadowPass();
        ~SpotShadowPass();

		virtual void Render(VkCommandBuffer                             cmd,
                            std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor,
                            const DrawContext                          &inDrawContext,
                            const glm::mat4                            &viewproj) override;

        void CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, VkFormat inImageFormat);

		void UpdateLights(const LightData& inLightData);

        const std::array<glm::mat4, MAX_SPOT_LIGHT>& GetLightViewProj() const
        {
            return m_ViewProjs;
        }

	private:
        std::array<glm::mat4, MAX_SPOT_LIGHT> m_ViewProjs;

        uint32_t m_LightCount{0};
	};
}