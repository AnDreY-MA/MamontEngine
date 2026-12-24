#include "Asset/AssetManager.h"
#include "Asset/AssetImporter.h"

#include <fstream>
#include <filesystem>

#include "Core/Log.h"

#include <Graphics/Resources/Models/Model.h>
#include <Graphics/Resources/Textures/Texture.h>
#include <Graphics/Resources/Textures/TextureManager.h>
#include <Graphics/Resources/Materials/Material.h>


namespace
{
    std::string NormalizePath(std::string_view inPath)
    {
        const std::filesystem::path path{std::string(inPath)};

        return path.lexically_normal().generic_string();
    }
}

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogAssetManager);

    AssetManager &AssetManager::Get()
    {
        static AssetManager isntance;
        return isntance;
    }

    template<typename T>
    struct AssetTraits;

    template<>
    struct AssetTraits<Model>
    {
        static constexpr std::string_view ImportKey = "model";
    };

    template <>
    struct AssetTraits<Texture>
    {
        static constexpr std::string_view ImportKey = "texture";
    };

    template <>
    struct AssetTraits<Material>
    {
        static constexpr std::string_view ImportKey = "material";
    };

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

    bool AssetManager::ImportAsset(const std::filesystem::path &inSourcePath)
    {
        const auto outDirectory{inSourcePath.parent_path()};

        auto importResult = AssetImporter::Import(inSourcePath, outDirectory);
        if (!importResult.has_value())
        {
            ME_LOG(LogAssetManager, Error, "Import asset failed: {}", inSourcePath.generic_string());
            return false;
        }

        const auto &importedAssets = importResult.value();

        if (importedAssets.empty())
        {
            ME_LOG(LogAssetManager, Error, "Importer returned no assets: {}", inSourcePath.generic_string());
            return false;
        }

        for (const auto &metadata : importedAssets)
        {
            if (!m_Registry.Register(metadata))
            {
                ME_LOG(LogAssetManager, Warning, "Failed register asset, source path: {}", metadata.SourcePath.generic_string());
                return false;
            }
        }

        return true;
    }

    std::shared_ptr<Asset> AssetManager::GetAsset(const UID &id)
    {
        const auto it = m_Assets.find(id);
        
        return it != m_Assets.end() ? it->second : nullptr;
    }

    template <typename AssetClass>
        requires std::derived_from<AssetClass, Asset>
    std::shared_ptr<AssetClass> AssetManager::LoadAsset(std::string_view inPath)
    {
        const std::string      path{NormalizePath(inPath)};

        if (!std::filesystem::exists(path))
        {
            ME_LOG(LogAssetManager, Error, "Asset file does not exist: {}", path);
            return nullptr;
        }

        constexpr std::string_view importKey = AssetTraits<AssetClass>::ImportKey;
        const AssetMetaData       *metadata  = m_Registry.FindByCookedPath(path);
        if (!metadata)
        {
            ME_LOG(LogAssetManager, Error, "Asset is not registere: {}", path);
            return nullptr;
        }

        return LoadAssetFromMetadata<AssetClass>(*metadata);

        /*auto asset = std::make_shared<AssetClass>();

        if (!asset->Load(path))
        {
            ME_LOG(LogAssetManager, Error, "Failed to load asset: {}", path);
            return nullptr;
        }

        const AssetMetaData newMetadata{
            .ID = asset->GetID(), 
            .Type = asset->GetType(), 
            .SourcePath = path, 
            .CookedPath = {},
            .ImportKey = std::string(importKey)
        };

        if (!m_Registry.Register(newMetadata))
        {
            ME_LOG(LogAssetManager, Error, "Failed to register asset: {}", path);
            return nullptr;
        }

        m_Assets.emplace(newMetadata.ID, asset);

        return asset;*/
    }

    template <typename AssetClass>
        requires std::derived_from<AssetClass, Asset>
    std::shared_ptr<AssetClass> AssetManager::LoadAsset(const UID &id)
    {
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

        std::error_code ec;

        if (!std::filesystem::is_regular_file(metadata.CookedPath, ec) || ec)
        {
            ME_LOG(LogAssetManager, Error, "Cooked asset file does not exist: {}", metadata.CookedPath.string());

            return nullptr;
        }

        asset->ID         = metadata.ID;
        asset->m_FilePath = metadata.CookedPath;

        if (!asset->Load(metadata.CookedPath.string()))
        {
            ME_LOG(LogAssetManager, Error, "Failed to load cooked asset: {}", metadata.CookedPath.string());

            return nullptr;
        }

        if constexpr (std::same_as<AssetClass, Texture>)
        {
            TextureManager::GetInstance().AddTexture(asset);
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
                outExtensions.push_back(".mmesh");
                //outExtensions.push_back(".gltf");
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
template std::shared_ptr<MamontEngine::Material> MamontEngine::AssetManager::LoadAsset<MamontEngine::Material>(std::string_view);
template std::shared_ptr<MamontEngine::Material> MamontEngine::AssetManager::LoadAsset<MamontEngine::Material>(const UID &id);
template std::shared_ptr<MamontEngine::Texture> MamontEngine::AssetManager::LoadAsset<MamontEngine::Texture>(std::string_view);
template std::shared_ptr<MamontEngine::Texture> MamontEngine::AssetManager::LoadAsset<MamontEngine::Texture>(const UID &id);
