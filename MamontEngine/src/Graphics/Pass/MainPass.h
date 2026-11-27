#pragma once

#include <Graphics/RenderData.h>

namespace MamontEngine
{
    struct PipelineData;
    struct FrustumPlane;
    class Texture;

    class MainPass final
    {
    public:
        explicit MainPass();
        virtual ~MainPass() = default;

        void Render(VkCommandBuffer cmd, std::pair<VkDescriptorSet, VkDescriptorSet> globalDescriptor, std::pair<const Texture&,const Texture&> inImages,
                            const DrawContext                                                          &inDrawContext,
                            const FrustumPlane                                                            &inFrustum);

        void CreatePipeline(std::span<const VkDescriptorSetLayout> inDescriptorLaouts, std::pair < VkFormat, VkFormat> inImageFormats);

        inline uint32_t GetDrawCount() const
        {
            return m_DrawObjectCount;
        }

    private:
        std::unique_ptr<PipelineData> m_OpaquePipeline;
        std::unique_ptr<PipelineData> m_TransperentPipeline;

        uint32_t m_DrawObjectCount{0};
    };
} // namespace MamontEngine
