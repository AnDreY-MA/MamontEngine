#pragma once

#include "Asset/Asset.h"

namespace fastgltf
{
    class Asset;
    class Image;
    class Texture;
}

namespace MamontEngine
{
    static constexpr uint32_t INVALID_BIND_ID = std::numeric_limits<uint32_t>::max();

    enum class ETextureFilter : uint8_t
    {
        Linear, Nearest
    };

    enum class ETextureWrap : uint8_t
    {
        Repeat = 0, MirroredRepeat, ClampToEdge 
    };

    enum class EColorSpace : uint8_t
    {
        Linear, SRGB
    };

    struct SamplerData
    {
        ETextureFilter MinFilter{ETextureFilter::Linear};
        ETextureFilter MagFilter{ETextureFilter::Linear};

        ETextureWrap WrapU{ETextureWrap::Repeat};
        ETextureWrap WrapV{ETextureWrap::Repeat};
    };

    struct TextureData
    {
        uint32_t Width{0};
        uint32_t Height{0};
        uint32_t Channels{4};

        SamplerData Sampler;

        std::vector<uint8_t> Pixels;

        std::string Name{std::string("EmptyName")};
        
        EColorSpace ColorSpace{EColorSpace::Linear};
    };

    class Texture : public Asset
    {
    public:
        Texture();
        ~Texture();

        VkImage           Image{VK_NULL_HANDLE};
        VkImageView       ImageView{VK_NULL_HANDLE};
        VkSampler         Sampler{VK_NULL_HANDLE};
        VmaAllocation     Allocation{VK_NULL_HANDLE};
        VmaAllocationInfo Info;
        VkExtent3D        ImageExtent{0, 0, 0};
        VkFormat          ImageFormat{VK_FORMAT_UNDEFINED};
        VkImageLayout     Layout{VK_IMAGE_LAYOUT_UNDEFINED};

        virtual bool Load(std::string_view filePath) override;

        void Load(const void             *inData,
                  const VkExtent3D &inSize,
                  VkFormat          inFormat,
                  VkImageUsageFlags inUsage,
                  const bool        inIsMipMapped = false,
                  VkSampler         inSampler     = VK_NULL_HANDLE);

        void Destroy();

        // For bindless descriptor
        void Register(uint32_t inValue);
        void Unregister();

        void Create(const VkExtent3D  &inSize,
                    VkFormat           inFormat,
                    VkImageUsageFlags  inUsage,
                    const bool         inIsMipMapped = false,
                    uint32_t           arrayLayers   = 1,
                    VkImageCreateFlags inCreateFlags = 0,
                    VkSampler          inSampler     = VK_NULL_HANDLE,
                    VkSampleCountFlagBits inSamples = VK_SAMPLE_COUNT_1_BIT);

        VkDescriptorImageInfo GetDescriptorInfo() const
        {
            const VkDescriptorImageInfo info {
                .sampler = Sampler, .imageView = ImageView, .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};

            return info;
        }

        inline uint32_t GetBindID() const noexcept { return m_BindId; }

        inline bool IsRegistered() const noexcept
        {
            return m_BindId != INVALID_BIND_ID;
        }

    private:
        uint32_t m_BindId{INVALID_BIND_ID};
    };

    Texture *LoadCubeMapTexture(const std::string &inFileName, VkFormat inFormat);

    std::shared_ptr<Texture> CreateWhiteTexture();
    Texture* CreateErrorTexture();

    Texture *
    GeneratePrefilteredCube(VkDeviceAddress vertexAddress, std::function<void(VkCommandBuffer cmd)> &inDrawSkyboxFunc, const Texture &inEnvironmentTexture);
    Texture *
    GenerateIrradianceTexture(VkDeviceAddress vertexAddress, std::function<void(VkCommandBuffer cmd)> &inDrawSkyboxFunc, const Texture &inEnvironmentTexture);

    Texture *GenerateBRDFLUT();

    Texture *CreateTextureFromGltf(const fastgltf::Asset &asset, const fastgltf::Texture &gltfTexture);

} // namespace MamontEngine

namespace cereal
{
    template <class Archive>
    void serialize(Archive& ar, MamontEngine::SamplerData& data)
    {
        ar(data.MinFilter, data.MagFilter, data.WrapU, data.WrapV);
    }

    template<class Archive>
    void serialize(Archive& ar, MamontEngine::TextureData& data)
    {
        ar(data.Width, data.Height, data.Channels, data.ColorSpace, data.Pixels, data.Name, data.Sampler);
    }
}