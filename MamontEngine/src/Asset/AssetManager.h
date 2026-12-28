#pragma once

#include "Asset/Asset.h"
#include "Asset/AssetRegistry.h"

namespace MamontEngine
{
    class AssetManager
    {
    public:
        static AssetManager &Get();

        void Init(const std::filesystem::path &inPath);
        void Shutdown();

        template <typename AssetClass>
            requires std::derived_from<AssetClass, Asset>
        std::shared_ptr<AssetClass> LoadAsset(std::string_view inPath);

        template <typename AssetClass>
            requires std::derived_from<AssetClass, Asset>
        std::shared_ptr<AssetClass> LoadAsset(const UID & id);

        bool ImportAsset(const std::filesystem::path &inSourcePath);

        bool DeleteAsset(const UID &id);

        std::shared_ptr<Asset> GetAsset(const UID &id);

        template <typename AssetClass>
            requires std::derived_from<AssetClass, Asset>
        std::shared_ptr<AssetClass> GetAsset(const UID &id);

        bool UnloadAsset(const UID &id);

        AssetRegistry& GetRegistry()
        {
            return m_Registry;
        }

        static std::vector<std::string> GetExtensionsFromType(EAssetType inType);

    private:
        template <typename AssetClass>
            requires std::derived_from<AssetClass, Asset>
        std::shared_ptr<AssetClass> LoadAssetFromMetadata(const AssetMetaData &metadata);

        bool RegisterSourceAsset(const std::filesystem::path &path, EAssetType type, std::string_view importKey);

    private:
        AssetRegistry m_Registry;
        std::filesystem::path m_RegistryPath;

        std::unordered_map<UID, std::shared_ptr<Asset>> m_Assets;

        bool m_Initialized{false};
    };
}