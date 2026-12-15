#pragma once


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

    struct Material : public NonCopyable
    {
        Material();
        ~Material();

        std::string Name{std::string("Empty Material")};

        struct alignas(16) MaterialConstants
        {
            glm::vec4 ColorFactors = glm::vec4(1.0f);
            float     MetalicFactor{0.f};
            float     RoughFactor{0.f};
            uint32_t  Flags{0};

            float _pad0{0.f};
            float _pad1{0.f};

            int BaseTextureIndex{0};
            int MetalRoughTextureIndex{0};
            int NormaTextureIndex{0};
            int EmmisiveTextureIndex{0};
            int OcclusionTexture{0};

            float _pad2[2];
        } Constants;

        uint32_t BufferIndex{0};

        EMaterialPass PassType{EMaterialPass::MAIN_COLOR};

        bool IsDirty{true};

    private:
        friend class cereal::access;

        template <class Archive>
        void serialize(Archive &ar)
        {
            ar(cereal::make_nvp("MaterialPass", PassType));
        }
    };
} // namespace MamontEngine