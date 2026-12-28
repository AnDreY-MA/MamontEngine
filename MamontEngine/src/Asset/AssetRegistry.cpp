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

        const std::string sourcePath = NormalizePath(metaData.SourcePath);
        const std::string cookedPath = NormalizePath(metaData.CookedPath);

        const bool hasSource       = !sourcePath.empty();
        const bool hasCooked       = !cookedPath.empty();
        const bool hasImportKey    = !metaData.ImportKey.empty();
        const bool requiresCooking = RequiresCooking(metaData.Type);

        if (requiresCooking && !hasCooked)
        {
            ME_LOG(LogAssetRegistry, Error, "Asset requires a cooked file");
            return false;
        }

        if (!requiresCooking && (hasCooked || !hasSource))
        {
            ME_LOG(LogAssetRegistry, Error, "Invalid source asset paths");
            return false;
        }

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

        if (hasCooked && m_CookedPathToId.contains(cookedPath))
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

            if (hasCooked)
            {
                m_CookedPathToId.emplace(cookedPath, metaData.ID);
            }

            if (hasSource)
            {
                m_AssetKeyToId.emplace(key, metaData.ID);
            }
        }
        catch (...)
        {
            m_Assets.erase(metaData.ID);

            if (hasCooked)
            {
                m_CookedPathToId.erase(cookedPath);
            }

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
            return false;

        if (HasDependents(id))
        {
            ME_LOG(LogAssetRegistry, Warning, "Cannot unregister asset {}: it has dependents", static_cast<uint64_t>(id));

            return false;
        }

        const auto &metadata = it->second;

        const std::string sourcePath = NormalizePath(metadata.SourcePath);
        const std::string cookedPath = NormalizePath(metadata.CookedPath);

        const AssetKey key{.SourcePath = sourcePath, .ImportKey = metadata.ImportKey};

        if (!cookedPath.empty())
        {
            m_CookedPathToId.erase(cookedPath);
        }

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

    std::span<const UID> AssetRegistry::GetDependencies(const UID &id) const
    {
        const auto it = m_Assets.find(id);
        if (it == m_Assets.end())
            return {};

        return it->second.Dependencies;
    }

    std::span<const UID> AssetRegistry::GetDependents(const UID &id) const
    {
        std::vector<UID> result;

        if (!Contains(id))
            return result;

        for (const auto &[assetID, metadata] : m_Assets)
        {
            if (std::ranges::find(metadata.Dependencies, id) != metadata.Dependencies.end())
                result.emplace_back(assetID);
        }

        return result;
    }

    std::span<const UID> AssetRegistry::GetTransitiveDependencies(const UID &id) const
    {
        std::vector<UID> result;

        if (!Contains(id))
            return result;

        std::unordered_set<UID> visited;

        const auto visit = [&](const auto &self, const UID &currentID) -> void
        {
            const auto dependencies = GetDependencies(currentID);

            if (dependencies.empty())
                return;

            for (const UID &dependencyID : dependencies)
            {
                if (!visited.emplace(dependencyID).second)
                    continue;

                result.emplace_back(dependencyID);
                self(self, dependencyID);
            }
        };

        visit(visit, id);

        return result;
    }

    bool AssetRegistry::HasDependents(const UID &id) const
    {
        if (!Contains(id))
            return false;

        for (const auto &[assetID, metadata] : m_Assets)
        {
            if (std::ranges::find(metadata.Dependencies, id) != metadata.Dependencies.end())
                return true;
        }

        return false;
    }

    std::vector<const AssetMetaData *> AssetRegistry::GetAssetsByType(EAssetType type) const
    {
        std::vector<const AssetMetaData *> result;

        for (const auto& [id, metadata] : m_Assets)
        {
            if (metadata.Type == type)
            {
                result.push_back(&metadata);
            }
        }

        return result;
    }

    bool AssetRegistry::Save(const std::filesystem::path &path) const
    {
        try
        {
            if (!ValidateDependencies())
            {
                ME_LOG(LogAssetRegistry, Error, "Cannot save AssetRegistry with invalid dependencies");
                return false;
            }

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
            if (!loadedRegistry.ValidateDependencies())
            {
                ME_LOG(LogAssetRegistry, Error, "AssetRegistry contains invalid dependencies: {}", path.string());
                return false;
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

    bool AssetRegistry::ValidateDependencies() const
    {
        enum class EVisitState : uint8_t
        {
            Unvisited,
            Visiting,
            Visited
        };

        std::unordered_map<UID, EVisitState> states;
        states.reserve(m_Assets.size());

        const auto isValidDependencyType = [](EAssetType source, EAssetType dependency)
        {
            switch (source)
            {
                case EAssetType::Model:
                    return dependency == EAssetType::Material;

                case EAssetType::Material:
                    return dependency == EAssetType::Texture;

                case EAssetType::Texture:
                    return false;

                default:
                    return false;
            }
        };

        for (const auto &[id, metadata] : m_Assets)
        {
            states.emplace(id, EVisitState::Unvisited);

            for (const UID &dependencyID : metadata.Dependencies)
            {
                if (!dependencyID)
                {
                    ME_LOG(LogAssetRegistry, Error, "Asset {} contains invalid dependency UID", static_cast<uint64_t>(id));
                    return false;
                }

                const auto dependencyIt = m_Assets.find(dependencyID);

                if (dependencyIt == m_Assets.end())
                {
                    ME_LOG(LogAssetRegistry,
                           Error,
                           "Asset {} references missing dependency {}",
                           static_cast<uint64_t>(id),
                           static_cast<uint64_t>(dependencyID));
                    return false;
                }

                if (!isValidDependencyType(metadata.Type, dependencyIt->second.Type))
                {
                    ME_LOG(LogAssetRegistry,
                           Error,
                           "Invalid dependency type: asset {} (type {}) references asset {} (type {})",
                           static_cast<uint64_t>(id),
                           static_cast<uint32_t>(metadata.Type),
                           static_cast<uint64_t>(dependencyID),
                           static_cast<uint32_t>(dependencyIt->second.Type));
                    return false;
                }
            }
        }

        std::function<bool(const UID &)> visit = [&](const UID &id) -> bool
        {
            auto &state = states.at(id);

            if (state == EVisitState::Visiting)
                return false;

            if (state == EVisitState::Visited)
                return true;

            state = EVisitState::Visiting;

            const auto &metadata = m_Assets.at(id);

            for (const UID &dependencyID : metadata.Dependencies)
            {
                if (!visit(dependencyID))
                {
                    ME_LOG(LogAssetRegistry, Error, "Dependency cycle detected at asset {}", static_cast<uint64_t>(dependencyID));
                    return false;
                }
            }

            state = EVisitState::Visited;
            return true;
        };

        for (const auto &[id, metadata] : m_Assets)
        {
            if (states.at(id) == EVisitState::Unvisited && !visit(id))
                return false;
        }

        return true;
    }
}