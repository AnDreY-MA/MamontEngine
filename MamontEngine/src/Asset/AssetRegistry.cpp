#include "Asset/AssetRegistry.h"
#include "Core/Log.h"
#include <fstream>

namespace
{
    std::string NormalizePath(std::filesystem::path inPath)
    {
        return inPath.lexically_normal().generic_string();
    }
} // namespace

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogAssetRegistry);

    bool AssetRegistry::Register(const AssetMetaData& metaData)
    {
        if (!metaData.ID)
        {
            return false;
        }

        if (metaData.Type == EAssetType::None)
        {
            ME_LOG(LogAssetRegistry, Error, "Cannot register asset with none type");
            return false;
        }

        const std::string path = NormalizePath(metaData.SourcePath);

        if (path.empty())
        {
            ME_LOG(LogAssetRegistry, Error, "Cannot registry with empty path");
            return false;
        }

        if (m_Assets.contains(metaData.ID))
        {
            ME_LOG(LogAssetRegistry, Error, "Asset already registered");
            return false;
        }

        if (m_PathToId.contains(path))
        {
            ME_LOG(LogAssetRegistry, Error, "Asset already registered: {}", path);
            return false;
        }

        AssetMetaData normalizedMetadata = metaData;
        normalizedMetadata.SourcePath    = path;

        m_Assets.emplace(metaData.ID, std::move(normalizedMetadata));
        m_PathToId.emplace(path, metaData.ID);

        return true;
    }

    bool AssetRegistry::Unregister(const UID& id)
    {
        const auto it = m_Assets.find(id);
        if (it == m_Assets.end())
            return false;

        const std::string path = NormalizePath(it->second.SourcePath);

        m_PathToId.erase(path);
        m_Assets.erase(it);

        return true;
    }

    const AssetMetaData* AssetRegistry::Find(const UID& id) const
    {
        const auto it = m_Assets.find(id);
        
        if (it == m_Assets.end())
            return nullptr;

        return &it->second;
    }

    const AssetMetaData* AssetRegistry::FindByPath(std::filesystem::path inPath) const
    {
        const std::string path = NormalizePath(inPath);

        const auto it = m_PathToId.find(path);
        if (it == m_PathToId.end())
            return nullptr;

        return Find(it->second);
    }

    bool AssetRegistry::Save(const std::filesystem::path &inPath) const
    {
        std::ofstream file(inPath, std::ios::binary);
        if (!file.is_open())
            return false;

        cereal::JSONOutputArchive archive(file);

        AssetRegistryData data;
        data.Assets.reserve(m_Assets.size());

        for (const auto& [id, metadata] : m_Assets)
        {
            data.Assets.push_back(metadata);
        }

        archive(cereal::make_nvp("Registry", data));


        return file.good();
    }
    
    bool AssetRegistry::Load(const std::filesystem::path &inPath)
    {
        std::ifstream file(inPath, std::ios::binary);
        if (!file.is_open())
            return false;

        try
        {
            cereal::JSONInputArchive archive(file);
            AssetRegistryData        data;
            archive(cereal::make_nvp("Registry", data));

            if (data.Version != 1)
            {
                return false;
            }

            AssetRegistry newRegistry;

            for (const AssetMetaData &metadata : data.Assets)
            {
                if (!newRegistry.Register(metadata))
                {
                    ME_LOG(LogAssetRegistry, Error, "Failed to register asset metadata");
                    return false;
                }
            }

            m_Assets   = std::move(newRegistry.m_Assets);
            m_PathToId = std::move(newRegistry.m_PathToId);

            return true;
        }
        catch (const cereal::Exception &exception)
        {
            ME_LOG(LogAssetRegistry, Error, "Failed to load Asset Registry: {}", exception.what());

            return false;
        }

    }
}