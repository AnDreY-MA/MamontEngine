#pragma once

#include "Asset/AssetType.h"
#include "Core/UID.h"
#include <filesystem>

namespace MamontEngine
{
    struct AssetMetaData
    {
        UID        ID;
        EAssetType Type{EAssetType::None};

        std::filesystem::path SourcePath;
        std::filesystem::path CookedPath;

        uint64_t SourceHash{0};
        uint32_t Veersion{1};

    private:
        friend class cereal::access;
        template <typename Archive>
        void save(Archive &archive) const
        {
            const std::string source = SourcePath.generic_string();
            const std::string cooked = CookedPath.generic_string();
            archive(cereal::make_nvp("ID", ID),
                    cereal::make_nvp("Type", Type),
                    cereal::make_nvp("SourcePath", source),
                    cereal::make_nvp("CookedPath", cooked)
            );
        }
        template <typename Archive>
        void load(Archive &archive)
        {
            std::string source;
            std::string cooked;
            archive(cereal::make_nvp("ID", ID),
                    cereal::make_nvp("Type", Type),
                    cereal::make_nvp("SourcePath", source),
                    cereal::make_nvp("CookedPath", cooked)
            );

            SourcePath = std::filesystem::path{source};
            CookedPath = std::filesystem::path{cooked};
        }
    };

    struct AssetRegistryData
    {
        uint32_t                   Version{1};
        std::vector<AssetMetaData> Assets;

    private:
        friend class cereal::access;

        template <typename Archive>
        void serialize(Archive &archive)
        {
            archive(cereal::make_nvp("Version", Version), cereal::make_nvp("Assets", Assets));
        }
    };
}