#pragma once

#include "Core/UID.h"
#include "AssetMetaData.h"

namespace MamontEngine
{
	class AssetRegistry
	{
    public:
        bool Register(const AssetMetaData &metaData); 
        bool Unregister(const UID &id);

        [[nodiscard]] const AssetMetaData *Find(const UID &id) const;
        [[nodiscard]] const AssetMetaData *Find(const std::filesystem::path& inPath, std::string_view importKey) const;
        [[nodiscard]] const AssetMetaData *FindByCookedPath(const std::filesystem::path& inPath) const;

        [[nodiscard]] std::span<const UID> GetDependencies(const UID &id) const;
        [[nodiscard]] std::span<const UID> GetDependents(const UID &id) const;
        [[nodiscard]] std::span<const UID> GetTransitiveDependencies(const UID &id) const;
        [[nodiscard]] bool                 HasDependents(const UID &id) const;

        [[nodiscard]] std::vector<const AssetMetaData *> GetAssetsByType(EAssetType type) const;

        bool Save(const std::filesystem::path &inPath) const;

        bool Load(const std::filesystem::path &inPath);

        inline bool Contains(const UID &id) const { return m_Assets.contains(id); }

        [[nodiscard]] bool ValidateDependencies() const;

        inline void Clear()
        {
            m_Assets.clear();
            m_AssetKeyToId.clear();
            m_CookedPathToId.clear();
        }

	private:
        std::unordered_map<UID, AssetMetaData> m_Assets;
        std::unordered_map<AssetKey, UID, AssetKeyHash> m_AssetKeyToId;

        std::unordered_map<std::string, UID> m_CookedPathToId;
	};
}