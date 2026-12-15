#include "Asset/AssetManager.h"
#include <fstream>
#include <filesystem>
#include "Core/Log.h"
#include <Graphics/Resources/Models/Model.h>

namespace
{
    std::string NormalizePath(std::string_view inPath)
    {
        const std::filesystem::path path{std::string(inPath)};

        return std::filesystem::absolute(path).lexically_normal().generic_string();
    }
}

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogAssetManager);

    static std::shared_ptr<Asset> DeserializeAsset(std::string_view inPath)
    {
        std::shared_ptr<Asset> asset = nullptr;

        if (!std::filesystem::exists(std::filesystem::path(inPath.data())))
        {
            Log::Warn("Asset Manager: asset path {} not exists", inPath.data());
            return nullptr;
        }

        std::ifstream              file(inPath.data(), std::ios::binary);
        /*cereal::BinaryInputArchive archive(file);
        archive(*asset);*/

        return asset;
    }

    AssetManager &AssetManager::Get()
    {
        static AssetManager isntance;
        return isntance;
    }

    void AssetManager::Init(const std::filesystem::path &inPath)
    {
        if (m_Initialized)
        {
            ME_LOG(LogAssetManager, Warning, "Manager is already initialized");
            return;
        }

        m_RegistryPath = inPath;

        if (std::filesystem::exists(m_RegistryPath))
        {
            if (!m_Registry.Load(m_RegistryPath))
            {
                ME_LOG(LogAssetManager, Error, "Failed to load AssetRegistry: {}", m_RegistryPath.string());
                return;
            }
        }

        m_Initialized = true;
    }

    void AssetManager::Shutdown()
    {
        if (!m_Initialized)
            return;
        
        if (!m_Registry.Save(m_RegistryPath))
        {
            ME_LOG(LogAssetManager, Error, "Failed to Save AssetRegistry: {}", m_RegistryPath.string());
        }

        m_Assets.clear();
        m_Initialized = false;
    }

    std::shared_ptr<Asset> AssetManager::GetAsset(const UID &id)
    {
        const auto it = m_Assets.find(id);
        
        return it != m_Assets.end() ? it->second : nullptr;
    }

    template <typename AssetClass>
    std::shared_ptr<AssetClass> AssetManager::LoadAsset(std::string_view inPath)
    {
        static_assert(std::is_base_of_v<Asset, AssetClass>, "AssetClass must derive from Asset");
        
        const std::string      path{NormalizePath(inPath)};

        if (!std::filesystem::exists(path))
        {
            ME_LOG(LogAssetManager, Error, "Asset file does not exist: {}", path);
            return nullptr;
        }

        if (const AssetMetaData *metadata = m_Registry.FindByPath(path); metadata)
        {
            return LoadAssetFromMetadata<AssetClass>(*metadata);
        }

        auto asset = std::make_shared<AssetClass>();

        if (!asset->Load(path))
        {
            ME_LOG(LogAssetManager, Error, "Failed to load asset: {}", path);
            return nullptr;
        }

        const AssetMetaData newMetadata{
            .ID = asset->GetID(), 
            .Type = asset->GetType(), 
            .SourcePath = path, 
            .CookedPath = {}
        };

        if (!m_Registry.Register(newMetadata))
        {
            ME_LOG(LogAssetManager, Error, "Failed to register asset: {}", path);
            return nullptr;
        }

        m_Assets.emplace(newMetadata.ID, asset);

        return asset;
    }

    template <typename AssetClass>
    std::shared_ptr<AssetClass> AssetManager::LoadAsset(const UID &id)
    {
        static_assert(std::is_base_of_v<Asset, AssetClass>, "AssetClass must derive from Asset");

        const AssetMetaData *metadata = m_Registry.Find(id);
        
        if (!metadata)
        {
            ME_LOG(LogAssetManager, Error, "Asset id {} was not found in registry", static_cast<uint64_t>(id));
            return nullptr;
        }

        return LoadAssetFromMetadata<AssetClass>(*metadata);
    }

    template <typename AssetClass>
    std::shared_ptr<AssetClass> AssetManager::GetAsset(const UID &id)
    {
        static_assert(std::is_base_of_v<Asset, AssetClass>, "AssetClass must derive from Asset");

        auto asset = GetAsset(id);

        const auto result = asset != nullptr ? std::dynamic_pointer_cast<AssetClass>(asset) : nullptr;
        
        return result;
    }

    template <typename AssetClass>
    std::shared_ptr<AssetClass> AssetManager::LoadAssetFromMetadata(const AssetMetaData &metadata)
    {
        static_assert(std::is_base_of_v<Asset, AssetClass>, "AssetClass must derive from Asset");

        if (const auto it = m_Assets.find(metadata.ID); it != m_Assets.end())
        {
            auto cached = std::dynamic_pointer_cast<AssetClass>(it->second);

            if (!cached)
            {
                ME_LOG(LogAssetManager, Error, "Cached asset type mismatch for UID {}", static_cast<uint64_t>(metadata.ID));
            }

            return cached;
        }

        auto asset = std::make_shared<AssetClass>();

        if (asset->GetType() != metadata.Type)
        {
            ME_LOG(LogAssetManager, Error, "Asset type mismatch for UID {}", static_cast<uint64_t>(metadata.ID));

            return nullptr;
        }

        asset->ID         = metadata.ID;
        asset->m_FilePath = metadata.SourcePath;

        if (!asset->Load(metadata.SourcePath.string()))
        {
            ME_LOG(LogAssetManager, Error, "Failed to load asset: {}", metadata.SourcePath.string());

            return nullptr;
        }

        m_Assets.emplace(metadata.ID, asset);

        return asset;
    }

    bool AssetManager::UnloadAsset(const UID &id)
    {
        const auto it = m_Assets.find(id);

        if (it == m_Assets.end())
            return false;

        m_Assets.erase(it);
        return true;
    }

    std::vector<std::string> AssetManager::GetExtensionsFromType(EAssetType inType)
    {
        std::vector<std::string> outExtensions;

        switch (inType)
        {
            case EAssetType::Model:
                outExtensions.push_back(".glb");
                outExtensions.push_back(".gltf");
                break;
            case EAssetType::Audio:
                outExtensions.push_back(".ogg");
                break;
            case EAssetType::Script:
                outExtensions.push_back(".lua");
                break;
            default:
                break;
        }

        return outExtensions;
    }

} // namespace MamontEngine

template std::shared_ptr<MamontEngine::Model> MamontEngine::AssetManager::LoadAsset<MamontEngine::Model>(std::string_view);
template std::shared_ptr<MamontEngine::Model> MamontEngine::AssetManager::LoadAsset<MamontEngine::Model>(const UID& id);