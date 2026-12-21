#pragma once

#include "Asset/Asset.h"

namespace MamontEngine
{
    enum class EMaterialPass : uint8_t
    {
        MAIN_COLOR = 0,
        Transparent,
        OTHER
    };

    enum MaterialFlags : uint32_t
    {
        MaterialFlags_HasBaseColorTexture  = 1u << 0,
        MaterialFlags_HasMetalRoughTexture = 1u << 1,
        MaterialFlags_HasNormalTexture     = 1u << 2,
        MaterialFlags_HasEmissiveTexture   = 1u << 3,
        MaterialFlags_HasOcclusionTexture  = 1u << 4
    };

    struct alignas(16) MaterialConstants
    {
        glm::vec4 ColorFactors = glm::vec4(1.0f);
        float     MetalicFactor{0.f};
        float     RoughFactor{0.f};
        uint32_t  Flags{0};

        float _pad0{0.f};
        float _pad1{0.f};

        uint32_t BaseTextureIndex{0};
        uint32_t MetalRoughTextureIndex{0};
        uint32_t NormaTextureIndex{0};
        uint32_t EmmisiveTextureIndex{0};
        uint32_t OcclusionTextureIndex{0};

        float _pad2[2];
    };

    struct MaterialData
    {
        std::string Name{"Empty Material"};

        glm::vec4 BaseColorFactor{1.f};
        float     MetallicFactor{0.f};
        float     RoughnessFactor{1.f};

        UID BaseColorTextureID{0};
        UID MetallicRoughnessTextureID{0};
        UID NormalTextureID{0};
        UID EmissiveTextureID{0};
        UID OcclusionTextureID{0};

        EMaterialPass PassType{EMaterialPass::MAIN_COLOR};
    };

    struct Material : public Asset
    {
        Material();
        ~Material();

        virtual bool Load(std::string_view filePath) override;

        void Update();

        void SetData(const MaterialData &inData);

        std::string Name;

        uint32_t BufferIndex{0};

        EMaterialPass PassType{EMaterialPass::MAIN_COLOR};

        bool IsDirty{true};

        MaterialConstants Constants;

    private:
        bool BuildData();

    private:
        MaterialData m_Data;
    };
} // namespace MamontEngine

namespace cereal
{
    template<class Archive>
    void serialize(Archive& ar, MamontEngine::MaterialData& data)
    {
        ar(
           cereal::make_nvp("Name", data.Name),
           cereal::make_nvp("BaseColorFactor", data.BaseColorFactor),
           cereal::make_nvp("MetallicFactor", data.MetallicFactor),
           cereal::make_nvp("RoughnessFactor", data.RoughnessFactor),
           cereal::make_nvp("BaseColorTextureID", data.BaseColorTextureID),
           cereal::make_nvp("MetallicRoughnessTextureID", data.MetallicRoughnessTextureID),
           cereal::make_nvp("NormalTextureID", data.NormalTextureID),
           cereal::make_nvp("EmissiveTextureID", data.EmissiveTextureID),
           cereal::make_nvp("OcclusionTextureID", data.OcclusionTextureID),
           cereal::make_nvp("PassType", data.PassType)
        );
    }
}