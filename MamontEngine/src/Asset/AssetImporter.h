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
    struct MaterialData;
    struct TextureData;
    struct GltfTextureIDs;
    class AssetRegistry;

    struct AssetImportContext
    {
        const std::filesystem::path &SourcePath;
        const std::filesystem::path &OutputDirectory;
        const AssetRegistry         &Registry;

        uint64_t SourceHash{0};

        AssetImportResult ImportedAssets;
    };

    bool ValidateModelData(const ModelData &data);

    bool ValidateTextureData(const TextureData &data);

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
        
        static std::optional<ModelData> LoadModelData(const fastgltf::Asset       &inAsset, AssetImportContext &context);

        static bool LoadGeometry(const fastgltf::Asset &inAsset, ModelData& modelData);
        static bool LoadNodes(const fastgltf::Asset &inAsset, ModelData& modelData);
        static bool LoadMaterials(const fastgltf::Asset       &inAsset, ModelData &modelData, std::span<const GltfTextureIDs> textureIDs, AssetImportContext &context);
        static bool LoadTextures(const fastgltf::Asset &asset, std::vector<GltfTextureIDs> &textureIDs, AssetImportContext &context);
    };

    class MaterialImporter
    {
    public:
        static std::optional<AssetMetaData> Import(const MaterialData          &data,
                                                   const AssetImportContext& context,
                                                   UID                          assetID,
                                                   std::string                  importKey);
    };

    class TextureImporter
    {
    public:
        static bool CanImport(const std::filesystem::path &inPath);

        static std::optional<AssetMetaData> Import(const TextureData &data, const AssetImportContext &context, UID assetID, std::string importKey);
    };

    class SoundImporter
    {
    public:
        static bool CanImport(const std::filesystem::path &inPath);

        static std::optional<AssetImportResult> Import(const std::filesystem::path &inSourcePath, const std::filesystem::path &inOutputDirectory);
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