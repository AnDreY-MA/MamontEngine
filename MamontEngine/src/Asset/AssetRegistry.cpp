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

    bool AssetRegistry::Register(const AssetMetaData &metaData)
    {
        if (!metaData.ID || metaData.Type == EAssetType::None)
        {
            ME_LOG(LogAssetRegistry, Error, "Invalid asset metadata");
            return false;
        }

        const std::string cookedPath = NormalizePath(metaData.CookedPath);

        const std::string sourcePath = NormalizePath(metaData.SourcePath);

        if (cookedPath.empty())
        {
            ME_LOG(LogAssetRegistry, Error, "Asset has empty cooked path");
            return false;
        }

        const bool hasSource    = !sourcePath.empty();
        const bool hasImportKey = !metaData.ImportKey.empty();

        if (hasSource != hasImportKey)
        {
            ME_LOG(LogAssetRegistry, Error, "Incomplete asset import metadata");
            return false;
        }

        if (m_Assets.contains(metaData.ID))
        {
            ME_LOG(LogAssetRegistry, Error, "Asset ID already registered: {}", static_cast<uint64_t>(metaData.ID));
            return false;
        }

        if (m_CookedPathToId.contains(cookedPath))
        {
            ME_LOG(LogAssetRegistry, Error, "Cooked path already registered: {}", cookedPath);
            return false;
        }

        const AssetKey key{.SourcePath = sourcePath, .ImportKey = metaData.ImportKey};

        if (hasSource && m_AssetKeyToId.contains(key))
        {
            ME_LOG(LogAssetRegistry, Error, "Source asset already registered: {}, {}", sourcePath, metaData.ImportKey);
            return false;
        }

        AssetMetaData normalized = metaData;

        normalized.SourcePath = sourcePath;
        normalized.CookedPath = cookedPath;

        try
        {
            m_Assets.emplace(metaData.ID, std::move(normalized));

            m_CookedPathToId.emplace(cookedPath, metaData.ID);

            if (hasSource)
            {
                m_AssetKeyToId.emplace(key, metaData.ID);
            }
        }
        catch (...)
        {
            m_Assets.erase(metaData.ID);
            m_CookedPathToId.erase(cookedPath);

            if (hasSource)
            {
                m_AssetKeyToId.erase(key);
            }

            throw;
        }

        return true;
    }

    bool AssetRegistry::Unregister(const UID &id)
    {
        const auto it = m_Assets.find(id);

        if (it == m_Assets.end())
        {
            return false;
        }

        const auto &metadata = it->second;

        const std::string cookedPath = NormalizePath(metadata.CookedPath);
        const std::string sourcePath = NormalizePath(metadata.SourcePath);

        const AssetKey key{.SourcePath = sourcePath, .ImportKey = metadata.ImportKey};

        m_CookedPathToId.erase(cookedPath);

        if (!sourcePath.empty() && !metadata.ImportKey.empty())
        {
            m_AssetKeyToId.erase(key);
        }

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

    const AssetMetaData *AssetRegistry::FindByCookedPath(const std::filesystem::path &inPath) const
    {
        const std::string path = NormalizePath(inPath);
        if (path.empty())
        {
            return nullptr;
        }

        const auto it = m_CookedPathToId.find(path);
        if (it == m_CookedPathToId.end())
        {
            return nullptr;
        }

        return Find(it->second);
    }

    bool AssetRegistry::Save(const std::filesystem::path &path) const
    {
        try
        {
            std::ofstream file(path);

            if (!file.is_open())
            {
                ME_LOG(LogAssetRegistry, Error, "Failed to open AssetRegistry: {}", path.string());

                return false;
            }

            AssetRegistryData data;
            data.Assets.reserve(m_Assets.size());

            for (const auto &[id, metadata] : m_Assets)
            {
                data.Assets.push_back(metadata);
            }

            {
                cereal::JSONOutputArchive archive(file);
                archive(cereal::make_nvp("Registry", data));
            }

            file.close();

            if (file.fail())
            {
                ME_LOG(LogAssetRegistry, Error, "Failed to write AssetRegistry: {}", path.string());

                return false;
            }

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

            AssetRegistry loadedRegistry;

            loadedRegistry.m_Assets.reserve(data.Assets.size());
            loadedRegistry.m_AssetKeyToId.reserve(data.Assets.size());
            loadedRegistry.m_CookedPathToId.reserve(data.Assets.size());

            for (const auto &metadata : data.Assets)
            {
                if (!loadedRegistry.Register(metadata))
                {
                    ME_LOG(LogAssetRegistry, Error, "Failed to restore asset: {}", static_cast<uint64_t>(metadata.ID));

                    return false;
                }
            }

            *this = std::move(loadedRegistry);

            return true;
        }
        catch (const std::exception &e)
        {
            ME_LOG(LogAssetRegistry, Error, "Failed to deserialize AssetRegistry: {}", e.what());

            return false;
        }
    }
}