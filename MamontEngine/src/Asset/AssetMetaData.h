#pragma once

#include "Asset/AssetType.h"
#include "Core/UID.h"
#include <filesystem>

namespace MamontEngine
{
    struct AssetMetaData
    {
        UID        ID{0};
        EAssetType Type{EAssetType::None};

        std::filesystem::path SourcePath;
        std::filesystem::path CookedPath;

        uint64_t SourceHash{0};
        uint32_t Version{1};

        std::string ImportKey;

        std::vector<UID> Dependencies;

        inline bool HasCookedFile() const noexcept
        {
            return !CookedPath.empty();
        }

        inline const std::filesystem::path& GetRuntimePath() const noexcept
        {
            return HasCookedFile() ? CookedPath : SourcePath;
        }
    };

    struct AssetRegistryData
    {
        uint32_t                   Version{1};
        std::vector<AssetMetaData> Assets;
    }; 

    struct AssetKey
    {
        std::string SourcePath;
        std::string ImportKey;

        bool operator==(const AssetKey &) const = default;
    };

    struct AssetKeyHash
    {
        size_t operator()(const AssetKey& key) const noexcept
        {
            const size_t pathHash = std::hash<std::string>{}(key.SourcePath);
            const size_t importHash = std::hash<std::string>{}(key.ImportKey);

            return pathHash ^ (importHash << 1);
        }
    };

    inline void NormalizeDependecies(std::vector<UID>& inDependencies)
    {
        std::erase_if(inDependencies, [](const UID &id) { 
            return !static_cast<bool>(id); 
        });

        std::ranges::sort(inDependencies);

        const auto duplicates = std::ranges::unique(inDependencies);
        inDependencies.erase(duplicates.begin(), duplicates.end());
    }
}

namespace cereal
{
    template <typename Archive>
    void serialize(Archive &archive, MamontEngine::AssetRegistryData& data)
    {
        archive(cereal::make_nvp("Version", data.Version), cereal::make_nvp("Assets", data.Assets));
    }

    template <typename Archive>
    void save(Archive &archive, const MamontEngine::AssetMetaData &data)
    {
        const std::string source = data.SourcePath.string();
        const std::string cooked = data.CookedPath.string();
        archive(cereal::make_nvp("ID", data.ID),
                cereal::make_nvp("Type", data.Type),
                cereal::make_nvp("SourcePath", source),
                cereal::make_nvp("CookedPath", cooked),
                cereal::make_nvp("ImportKey", data.ImportKey),
                cereal::make_nvp("Dependencies", data.Dependencies)
        );
    }
    template <typename Archive>
    void load(Archive &archive, MamontEngine::AssetMetaData &data)
    {
        std::string source;
        std::string cooked;
        archive(cereal::make_nvp("ID", data.ID),
                cereal::make_nvp("Type", data.Type),
                cereal::make_nvp("SourcePath", source),
                cereal::make_nvp("CookedPath", cooked),
                cereal::make_nvp("ImportKey", data.ImportKey),
                cereal::make_nvp("Dependencies", data.Dependencies)
        );

        data.SourcePath = std::filesystem::path{source};
        data.CookedPath = std::filesystem::path{cooked};
    }
}