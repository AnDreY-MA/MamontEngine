#include "Graphics/Resources/Materials/Material.h"
#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Asset/AssetImporter.h"
#include "Asset/AssetManager.h"
#include "Core/Log.h"
#include <Graphics/Resources/Texture.h>

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogMaterial);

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
            return true;

        MaterialData data;
        std::string  error;

        const std::filesystem::path path(filePath);
        
        if (!AssetArchive::Load(path, EAssetType::Material, data, static_cast<uint64_t>(ID), &error))
        {
            ME_LOG(LogMaterial, Error, "Failed to load material '{}': {}", path.string(), error);
            return false;
        }

        m_Data = std::move(data);

        if (!BuildData())
        {
            ME_LOG(LogMaterial, Error, "Failed to resolve material dependencies: {}", path.string());
            return false;
        }

        try
        {
            BufferIndex = MaterialAllocator::AllocateMaterial(Constants);
        }
        catch (const std::exception &exception)
        {
            ME_LOG(LogMaterial, Error, "Failed to allocate material GPU slot: {}", exception.what());

            return false;
        }

        m_FilePath = path;
        m_Loaded   = true;

        ME_LOG(LogMaterial, Info, "Material loaded successfully: {}", path.string());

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