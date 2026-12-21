#include "Graphics/Resources/Materials/Material.h"
#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Asset/AssetImporter.h"
#include "Asset/AssetManager.h"
#include "Core/Log.h"
#include <Graphics/Resources/Textures/Texture.h>
#include <Graphics/Resources/Textures/TextureManager.h>



namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogMaterial);

namespace
{
    using namespace MamontEngine;

    bool ResolveTexture(UID textureID, uint32_t fallbackIndex, uint32_t &outIndex)
    {
        if (!textureID)
        {
            outIndex = fallbackIndex;
            return true;
        }

        auto texture = AssetManager::Get().LoadAsset<Texture>(textureID);

        if (!texture || !texture->IsLoaded())
        {
            ME_LOG(LogMaterial, Error, "Failed to load texture: {}", static_cast<uint64_t>(textureID));

            return false;
        }

        const uint32_t bindIndex = texture->GetBindID();

        if (bindIndex == std::numeric_limits<uint32_t>::max())
        {
            return false;
        }

        outIndex = bindIndex;
        return true;
    }
} // namespace

    Material::Material()
    {
        m_Type = EAssetType::Material;
    }

    Material::~Material()
    {
        if (BufferIndex != INVALID_INDEX)
        {
            MaterialAllocator::Free(this);
            BufferIndex = INVALID_INDEX;
        }
    }

    bool Material::Load(std::string_view filePath)
    {
        if (m_Loaded)
        {
            return true;
        }

        MaterialData data;
        std::string  error;

        if (!AssetArchive::Load(std::filesystem::path{filePath}, EAssetType::Material, data, static_cast<uint64_t>(GetID()), &error))
        {
            ME_LOG(LogMaterial, Error, "Failed to load material '{}': {}", filePath, error);

            return false;
        }

        MaterialConstants constants{
            .ColorFactors  = data.BaseColorFactor,
            .MetalicFactor = data.MetallicFactor,
            .RoughFactor   = data.RoughnessFactor
        };

        const auto &textures = TextureManager::GetInstance();

        if (!ResolveTexture(data.BaseColorTextureID, 0, constants.BaseTextureIndex) ||

            !ResolveTexture(data.MetallicRoughnessTextureID, 0, constants.MetalRoughTextureIndex) ||

            !ResolveTexture(data.NormalTextureID, 0, constants.NormaTextureIndex) ||

            !ResolveTexture(data.EmissiveTextureID, 0, constants.EmmisiveTextureIndex) ||

            !ResolveTexture(data.OcclusionTextureID, 0, constants.OcclusionTextureIndex))
        {
            ME_LOG(LogMaterial, Error, "Failed resolve textures");
            return false;
        }

        const auto bufferIndex = MaterialAllocator::AllocateMaterial(constants);

        if (!bufferIndex)
        {
            ME_LOG(LogMaterial, Error, "Failed to allocate material buffer slot");
            return false;
        }

        Name      = std::move(data.Name);
        PassType    = data.PassType;
        BufferIndex = bufferIndex;

        Constants = constants;

        IsDirty  = true;
        m_Loaded = true;

        return true;
    }

    void Material::Update()
    {
        if (!m_Loaded || BufferIndex == INVALID_INDEX || !IsDirty)
            return;

        MaterialAllocator::Update(BufferIndex, Constants);

        IsDirty = false;
    }

    void Material::SetData(const MaterialData &inData)
    {
        m_Data = inData;

        PassType = inData.PassType;

        PassType = inData.PassType;

        Constants.ColorFactors  = inData.BaseColorFactor;
        Constants.MetalicFactor = inData.MetallicFactor;
        Constants.RoughFactor   = inData.RoughnessFactor;

        IsDirty = true;
    }
    bool Material::BuildData()
    {
        auto resolveTexture = [](const UID& textureID) -> int
        {
            if (!textureID)
                return -1;

            auto texture = AssetManager::Get().LoadAsset<Texture>(textureID);

            if (!texture || !texture->IsLoaded())
                return -1;

            const uint32_t bindID = texture->GetBindID();

            if (bindID == INVALID_BIND_ID)
                return -1;

            return static_cast<int>(bindID);
        };

        Constants = {};

        Constants.ColorFactors  = m_Data.BaseColorFactor;
        Constants.MetalicFactor = m_Data.MetallicFactor;
        Constants.RoughFactor   = m_Data.RoughnessFactor;

        Constants.BaseTextureIndex = resolveTexture(m_Data.BaseColorTextureID);

        Constants.MetalRoughTextureIndex = resolveTexture(m_Data.MetallicRoughnessTextureID);

        Constants.NormaTextureIndex = resolveTexture(m_Data.NormalTextureID);

        Constants.EmmisiveTextureIndex = resolveTexture(m_Data.EmissiveTextureID);

        Constants.OcclusionTextureIndex = resolveTexture(m_Data.OcclusionTextureID);

        PassType = m_Data.PassType;

        return true;
    }
}