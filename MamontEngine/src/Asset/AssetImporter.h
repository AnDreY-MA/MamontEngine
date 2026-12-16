#pragma once

#include "Asset/AssetMetaData.h"

namespace fastgltf
{
    class Asset;
}

namespace MamontEngine
{
	using AssetImportResult = std::vector<AssetMetaData>;

    struct ModelData;

    bool ValidateModelData(const ModelData &data);

	class AssetImporter
	{
    public:
		static bool CanImport(const std::filesystem::path &inPath);

        static std::optional<AssetImportResult> Import(const std::filesystem::path &inSourcePath, const std::filesystem::path &inOutputDirectory);
	};

	class ModelImporter
    {
    public:
        static bool CanImport(const std::filesystem::path &inPath);

        static std::optional<AssetImportResult> Import(const std::filesystem::path &inSourcePath, const std::filesystem::path &inOutputDirectory);

    private:
        
        static std::optional<ModelData> LoadModelData(const fastgltf::Asset &inAsset);
        static bool LoadGeometry(const fastgltf::Asset &inAsset, ModelData& modelData);
        static bool LoadNodes(const fastgltf::Asset &inAsset, ModelData& modelData);
    };

    class AssetArchive
    {
    public:
        template <typename T>
        static bool Save(const std::filesystem::path &inPath, EAssetType inType, uint64_t inUID, const T &inData, std::string *outError = nullptr);

        template <typename T>
        static bool Load(const std::filesystem::path &inPath,
                         EAssetType                   inExpectedType,
                         T                           &outData,
                         std::optional<uint64_t>      inExpectedUID = std::nullopt,
                         std::string                 *outError      = nullptr);

    private:
        static void SetError(std::string *outError, const std::string &inMessage)
        {
            if (outError)
            {
                *outError = inMessage;
            }
        }
    };
}