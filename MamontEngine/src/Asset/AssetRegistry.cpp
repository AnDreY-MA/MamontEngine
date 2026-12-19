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

        if (metaData.ImportKey.empty())
        {
            ME_LOG(LogAssetRegistry, Error, "Cannot register asset with empty import key");
            return false;
        }

        const AssetKey key{.SourcePath = path, .ImportKey = metaData.ImportKey};

        if (m_AssetKeyToId.contains(key))
        {
            ME_LOG(LogAssetRegistry, Error, "Asset already registered: {}", path);
            return false;
        }

        AssetMetaData normalizedMetadata = metaData;
        normalizedMetadata.SourcePath    = path;

        const auto [assetIt, assetInserted] = m_Assets.emplace(metaData.ID, std::move(normalizedMetadata));

        if (!assetInserted)
            return false;

        const auto [keyIt, keyInserted] = m_AssetKeyToId.emplace(key, metaData.ID);

        if (!keyInserted)
        {
            m_Assets.erase(assetIt);
            return false;
        }
            
        return true;
    }

    bool AssetRegistry::Unregister(const UID& id)
    {
        const auto assetIt = m_Assets.find(id);

        if (assetIt == m_Assets.end())
            return false;

        const AssetMetaData &metadata = assetIt->second;

        const AssetKey key{.SourcePath = NormalizePath(metadata.SourcePath.string()), .ImportKey = metadata.ImportKey};

        const auto keyIt = m_AssetKeyToId.find(key);

        if (keyIt == m_AssetKeyToId.end() || keyIt->second != id)
        {
            ME_LOG(LogAssetRegistry, Error, "AssetRegistry index inconsistency for UID {}", static_cast<uint64_t>(id));

            return false;
        }

        m_AssetKeyToId.erase(keyIt);
        m_Assets.erase(assetIt);

        return true;
    }

    const AssetMetaData* AssetRegistry::Find(const UID& id) const
    {
        const auto it = m_Assets.find(id);
        
        if (it == m_Assets.end())
            return nullptr;

        return &it->second;
    }

    const AssetMetaData *AssetRegistry::Find(const std::filesystem::path& inPath, std::string_view importKey) const
    {
        const std::string path = NormalizePath(inPath);
        if (path.empty() || importKey.empty())
            return nullptr;

        const AssetKey    key{
            .SourcePath = path, 
            .ImportKey = std::string(importKey)
        };

        const auto it = m_AssetKeyToId.find(key);
        if (it == m_AssetKeyToId.end())
            return nullptr;

        return Find(it->second);
    }

    bool AssetRegistry::Save(const std::filesystem::path &path) const
    {
        try
        {
            std::ofstream file(path);

            if (!file.is_open())
                return false;

            cereal::JSONOutputArchive archive(file);

            AssetRegistryData data;
            data.Assets.reserve(m_Assets.size());

            for (const auto &[id, metadata] : m_Assets)
            {
                data.Assets.push_back(metadata);
            }

            archive(cereal::make_nvp("Registry", data));

            return true;
        }
        catch (const std::exception &e)
        {
            ME_LOG(LogAssetRegistry, Error, "Failed to serialize AssetRegistry: {}", e.what());

            return false;
        }
    }
    
    bool AssetRegistry::Load(const std::filesystem::path &path)
    {
        try
        {
            std::ifstream file(path);

            if (!file.is_open())
                return false;

            cereal::JSONInputArchive archive(file);

            AssetRegistryData data;
            archive(cereal::make_nvp("Registry", data));

            if (data.Version != 1)
            {
                ME_LOG(LogAssetRegistry, Error, "Unsupported AssetRegistry version: {}", data.Version);

                return false;
            }

            std::unordered_map<UID, AssetMetaData>          loadedAssets;
            std::unordered_map<AssetKey, UID, AssetKeyHash> loadedIndex;

            loadedAssets.reserve(data.Assets.size());
            loadedIndex.reserve(data.Assets.size());

            for (auto &metadata : data.Assets)
            {
                const std::string normalizedPath = NormalizePath(metadata.SourcePath.string());

                if (normalizedPath.empty() || metadata.Type == EAssetType::None || metadata.ImportKey.empty())
                {
                    return false;
                }

                metadata.SourcePath = normalizedPath;

                const AssetKey key{.SourcePath = normalizedPath, .ImportKey = metadata.ImportKey};

                if (!loadedAssets.emplace(metadata.ID, metadata).second)
                    return false;

                if (!loadedIndex.emplace(key, metadata.ID).second)
                    return false;
            }

            m_Assets       = std::move(loadedAssets);
            m_AssetKeyToId = std::move(loadedIndex);

            return true;
        }
        catch (const std::exception &e)
        {
            ME_LOG(LogAssetRegistry, Error, "Failed to deserialize AssetRegistry: {}", e.what());

            return false;
        }
    }
}