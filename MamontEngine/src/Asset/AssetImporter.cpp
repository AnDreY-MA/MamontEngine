#include "Asset/AssetImporter.h"
#include "Asset/AssetManager.h"
#include <cctype>

#include <Graphics/Resources/Models/Mesh.h>
#include <Graphics/Resources/Materials/Material.h>
#include <Graphics/Resources/Textures/Texture.h>

#include "Utils/Serialization.h"

#include "Core/Log.h"

#include <fastgltf/core.hpp>
#include <fastgltf/types.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/parser.hpp>
#include <fastgltf/glm_element_traits.hpp>
#include "stb_image.h"

#include <Audio/Sound.h>

namespace
{
    std::string GetLowercaseExtension(const std::filesystem::path &path)
    {
        std::string extension = path.extension().string();

        std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        return extension;
    }

    std::filesystem::path GetCookedPath(const std::filesystem::path &sourcePath, const std::filesystem::path &outputDirectory)
    {
        return outputDirectory / (sourcePath.stem().string() + ".mmesh");
    }

    std::filesystem::path GetMaterialCookedPath(const std::filesystem::path &sourcePath, const std::filesystem::path &outputDirectory, std::string_view name)
    {
        return outputDirectory / std::format("M_{}_{}.mmat", sourcePath.stem().string(), name.data());
    }

    std::optional<uint64_t> CalculateFileHash(const std::filesystem::path &inPath)
    {
        std::ifstream file(inPath, std::ios::binary);

        if (!file.is_open())
            return std::nullopt;

        constexpr uint64_t OFFSET_BASIS = 14695981039346656037ull;
        constexpr uint64_t PRIME        = 1099511628211ull;

        uint64_t hash = OFFSET_BASIS;
        char     buffer[8192];

        while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0)
        {
            for (std::streamsize i = 0; i < file.gcount(); ++i)
            {
                hash ^= static_cast<uint8_t>(buffer[i]);
                hash *= PRIME;
            }
        }

        if (file.bad())
            return std::nullopt;

        return hash;
    }


    constexpr auto Gltf_SupportedExtensions = fastgltf::Extensions::KHR_texture_transform | fastgltf::Extensions::KHR_texture_basisu |
                                         fastgltf::Extensions::KHR_mesh_quantization | fastgltf::Extensions::KHR_materials_variants |
                                         fastgltf::Extensions::EXT_meshopt_compression;

    constexpr auto Gltf_Options = fastgltf::Options::AllowDouble | fastgltf::Options::LoadExternalBuffers | fastgltf::Options::LoadExternalImages |
                                 fastgltf::Options::GenerateMeshIndices;
}

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogAssetImporter);

    bool ValidateModelData(const MamontEngine::ModelData &data)
    {
        using namespace MamontEngine;

        if (data.Vertices.empty())
        {
            ME_LOG(LogAssetImporter, Error, "Model has no vertices");
            return false;
        }

        if (data.Indices.empty())
        {
            ME_LOG(LogAssetImporter, Error, "Model has no indices");
            return false;
        }

        if (data.Meshes.empty())
        {
            ME_LOG(LogAssetImporter, Error, "Model has no meshes");
            return false;
        }

        for (size_t meshIndex = 0; meshIndex < data.Meshes.size(); ++meshIndex)
        {
            const Mesh &mesh = data.Meshes[meshIndex];

            for (size_t primitiveIndex = 0; primitiveIndex < mesh.Primitives.size(); ++primitiveIndex)
            {
                const Primitive &primitive = mesh.Primitives[primitiveIndex];

                if (primitive.StartIndex > data.Indices.size() || primitive.Count > data.Indices.size() - primitive.StartIndex)
                {
                    ME_LOG(LogAssetImporter,
                           Error,
                           "Invalid primitive range: Mesh={}, Primitive={}, Start={}, Count={}, Indices={}",
                           meshIndex,
                           primitiveIndex,
                           primitive.StartIndex,
                           primitive.Count,
                           data.Indices.size());

                    return false;
                }

                if (primitive.MaterialIndex != INVALID_INDEX && primitive.MaterialIndex >= data.MaterialIDs.size())
                {
                    ME_LOG(LogAssetImporter,
                           Error,
                           "Invalid material index: Mesh={}, Primitive={}, MaterialIndex={}, MaterialIDs={}",
                           meshIndex,
                           primitiveIndex,
                           primitive.MaterialIndex,
                           data.MaterialIDs.size());

                    return false;
                }
            }
        }

        for (size_t nodeIndex = 0; nodeIndex < data.Nodes.size(); ++nodeIndex)
        {
            const Node &node = data.Nodes[nodeIndex];

            if (node.MeshIndex != INVALID_INDEX && node.MeshIndex >= data.Meshes.size())
            {
                ME_LOG(LogAssetImporter, Error, "Invalid mesh index: Node={}, MeshIndex={}, Meshes={}", nodeIndex, node.MeshIndex, data.Meshes.size());

                return false;
            }

            if (node.ParentIndex != INVALID_NODE_INDEX && node.ParentIndex >= data.Nodes.size())
            {
                ME_LOG(LogAssetImporter, Error, "Invalid parent index: Node={}, ParentIndex={}", nodeIndex, node.ParentIndex);

                return false;
            }

            for (uint32_t child : node.Children)
            {
                if (child >= data.Nodes.size())
                {
                    ME_LOG(LogAssetImporter, Error, "Invalid child index: Node={}, Child={}", nodeIndex, child);

                    return false;
                }
            }
        }

        return true;
    }

    bool ValidateTextureData(const TextureData &data)
    {
        if (data.Width == 0 || data.Height == 0)
            return false;

        constexpr size_t bytesPerPixel = 4;
        constexpr size_t maxSize       = std::numeric_limits<size_t>::max();

        const size_t width  = data.Width;
        const size_t height = data.Height;

        if (width > maxSize / bytesPerPixel / height)
            return false;

        const size_t expectedSize = width * height * bytesPerPixel;

        return data.Pixels.size() == expectedSize;
    }

    static UID ResolveAssetID(const AssetRegistry &registry, const std::filesystem::path &sourcePath, std::string_view importKey)
    {
        if (const auto *metadata = registry.Find(sourcePath, importKey))
        {
            return metadata->ID;
        }

        return UID{};
    }

    static std::optional<TextureData> MakeTextureData(stbi_uc *pixels, int width, int height)
    {
        const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> image(pixels, stbi_image_free);

        if (!image || width <= 0 || height <= 0)
            return std::nullopt;

        const size_t w = static_cast<size_t>(width);
        const size_t h = static_cast<size_t>(height);

        constexpr size_t bytesPerPixel = 4;
        constexpr size_t maxSize       = std::numeric_limits<size_t>::max();

        if (w > maxSize / bytesPerPixel / h)
            return std::nullopt;

        const size_t dataSize = w * h * bytesPerPixel;

        TextureData data{
            .Width = static_cast<uint32_t>(width), 
            .Height = static_cast<uint32_t>(height)
        };

        data.Pixels.assign(image.get(), image.get() + dataSize);

        return data;
    }

    static std::optional<TextureData> DecodeImageFromMemory(const void *bytes, size_t size)
    {
        if (!bytes || size == 0 || size > std::numeric_limits<int>::max())
        {
            return std::nullopt;
        }

        int width{0};
        int height{0};
        int channels{0};

        auto *pixels = stbi_load_from_memory(static_cast<const stbi_uc *>(bytes), static_cast<int>(size), &width, &height, &channels, STBI_rgb_alpha);

        return MakeTextureData(pixels, width, height);
    }

    static std::optional<TextureData> DecodeImageFromFile(const std::filesystem::path &path)
    {
        int width{0};
        int height{0};
        int channels{0};

        auto *pixels = stbi_load(path.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);

        return MakeTextureData(pixels, width, height);
    }

    static std::optional<TextureData> DecodeImageFromGltf(const fastgltf::Asset &asset, const fastgltf::Image &image, const std::filesystem::path &sourcePath)
    {
        using Result = std::optional<TextureData>;

        return std::visit(fastgltf::visitor{[&](const fastgltf::sources::URI &source) -> Result
                                            {
                                                if (source.fileByteOffset != 0 || !source.uri->isLocalPath())
                                                {
                                                    return std::nullopt;
                                                }

                                                const auto &uri = *source.uri;

                                                const std::filesystem::path imagePath{std::string{uri.path().begin(), uri.path().end()}};

                                                return DecodeImageFromFile(sourcePath.parent_path() / imagePath);
                                            },

                                            [&](const fastgltf::sources::BufferView &source) -> Result
                                            {
                                                if (source.bufferViewIndex >= asset.bufferViews.size())
                                                    return std::nullopt;

                                                const auto &view = asset.bufferViews[source.bufferViewIndex];

                                                if (view.bufferIndex >= asset.buffers.size())
                                                    return std::nullopt;

                                                const auto &buffer = asset.buffers[view.bufferIndex];

                                                return std::visit(
                                                        [&](const auto &storage) -> Result
                                                        {
                                                            if constexpr (requires {
                                                                              storage.bytes.data();
                                                                              storage.bytes.size();
                                                                          })
                                                            {
                                                                const size_t size   = storage.bytes.size();
                                                                const size_t offset = view.byteOffset;
                                                                const size_t length = view.byteLength;

                                                                if (length == 0 || offset > size || length > size - offset)
                                                                {
                                                                    return std::nullopt;
                                                                }

                                                                return DecodeImageFromMemory(storage.bytes.data() + offset, length);
                                                            }
                                                            else
                                                            {
                                                                return std::nullopt;
                                                            }
                                                        },
                                                        buffer.data);
                                            },

                                            [](const auto &source) -> Result
                                            {
                                                if constexpr (requires {
                                                                  source.bytes.data();
                                                                  source.bytes.size();
                                                              })
                                                {
                                                    return DecodeImageFromMemory(source.bytes.data(), source.bytes.size());
                                                }
                                                else
                                                {
                                                    return std::nullopt;
                                                }
                                            }},
                          image.data);
    }
    
    static ETextureFilter ConvertFilter(fastgltf::Filter filter)
    {
        switch (filter)
        {
            case fastgltf::Filter::Nearest:
            case fastgltf::Filter::NearestMipMapNearest:
            case fastgltf::Filter::NearestMipMapLinear:
                return ETextureFilter::Nearest;

            default:
                return ETextureFilter::Linear;
        }
    }

    static ETextureWrap ConvertWrap(fastgltf::Wrap wrap)
    {
        switch (wrap)
        {
            case fastgltf::Wrap::ClampToEdge:
                return ETextureWrap::ClampToEdge;

            case fastgltf::Wrap::MirroredRepeat:
                return ETextureWrap::MirroredRepeat;

            default:
                return ETextureWrap::Repeat;
        }
    }

    static SamplerData ConvertSampler(const fastgltf::Sampler &sampler)
    {
        SamplerData data;
        data.MinFilter = ConvertFilter(sampler.minFilter.value_or(fastgltf::Filter::Linear));
        data.MagFilter = ConvertFilter(sampler.magFilter.value_or(fastgltf::Filter::Linear));
        data.WrapU     = ConvertWrap(sampler.wrapS);
        data.WrapV     = ConvertWrap(sampler.wrapT);

        return data;
    }

    struct GltfTextureIDs
    {
        UID Linear{0};
        UID SRGB{0};

        [[nodiscard]]
        UID Get(EColorSpace colorSpace) const
        {
            return colorSpace == EColorSpace::SRGB ? SRGB : Linear;
        }
    };

    struct GltfTextureUsage
    {
        bool Linear{false};
        bool SRGB{false};
    };

    static std::vector<GltfTextureUsage> CollectTextureUsage(const fastgltf::Asset &asset)
    {
        std::vector<GltfTextureUsage> usage(asset.textures.size());

        const auto mark = [&](const auto &textureInfo, EColorSpace colorSpace)
        {
            if (!textureInfo)
                return;

            const size_t index = textureInfo->textureIndex;

            if (index >= usage.size())
            {
                ME_LOG(LogAssetImporter, Error, "Invalid material texture index: {}", index);
                return;
            }

            if (colorSpace == EColorSpace::SRGB)
                usage[index].SRGB = true;
            else
                usage[index].Linear = true;
        };

        for (const auto &material : asset.materials)
        {
            mark(material.pbrData.baseColorTexture, EColorSpace::SRGB);

            mark(material.emissiveTexture, EColorSpace::SRGB);

            mark(material.pbrData.metallicRoughnessTexture, EColorSpace::Linear);

            mark(material.normalTexture, EColorSpace::Linear);

            mark(material.occlusionTexture, EColorSpace::Linear);
        }

        return usage;
    }


    template <typename TextureInfo>
    static bool ResolveTextureID(const TextureInfo &textureInfo, std::span<const GltfTextureIDs> textureIDs, EColorSpace colorSpace, UID &outID)
    {
        outID = UID{0};

        if (!textureInfo.has_value())
            return true;

        const size_t index = textureInfo->textureIndex;

        if (index >= textureIDs.size())
        {
            ME_LOG(LogAssetImporter, Error, "Invalid texture index: {}", index);

            return false;
        }

        outID = textureIDs[index].Get(colorSpace);

        if (!outID)
        {
            ME_LOG(LogAssetImporter, Error, "Texture {} was not imported", index);

            return false;
        }

        return true;
    }

    struct CookedAssetHeader
    {
        static constexpr uint32_t MAGIC           = 0x4D414D45;
        static constexpr uint32_t CURRENT_VERSION = 1;

        uint32_t Magic   = MAGIC;
        uint32_t Version = CURRENT_VERSION;

        EAssetType Type     = EAssetType::Model;
        uint64_t        AssetUID = 0;

        template <class Archive>
        void serialize(Archive &ar)
        {
            ar(Magic, Version, Type, AssetUID);
        }
    };

    template <typename T>
    bool AssetArchive::Save(const std::filesystem::path &inPath, EAssetType inType, uint64_t inUID, const T &inData, std::string *outError)
    {
        try
        {
            if (const auto parent = inPath.parent_path(); !parent.empty())
            {
                std::filesystem::create_directories(parent);
            }

            std::ofstream file(inPath, std::ios::binary | std::ios::trunc);

            if (!file.is_open())
            {
                SetError(outError, "Failed to open file for writing.");
                return false;
            }

            CookedAssetHeader header;
            header.Type     = inType;
            header.AssetUID = inUID;

            {
                cereal::BinaryOutputArchive archive(file);
                archive(header, inData);
            }

            file.flush();

            if (!file.good())
            {
                SetError(outError, "Failed to write cooked asset.");
                return false;
            }

            return true;
        }
        catch (const std::exception &e)
        {
            SetError(outError, e.what());
            return false;
        }
    }

    template <typename T>
    bool AssetArchive::Load(const std::filesystem::path &inPath,
                            EAssetType                   inExpectedType,
                            T                           &outData,
                            std::optional<uint64_t>      inExpectedUID,
                            std::string                 *outError)
    {
        try
        {
            if (!std::filesystem::exists(inPath))
            {
                SetError(outError, "Cooked asset file does not exist.");
                return false;
            }

            constexpr uintmax_t HEADER_SIZE = sizeof(uint32_t) * 3 + sizeof(uint64_t);

            const uintmax_t fileSize = std::filesystem::file_size(inPath);

            if (fileSize < HEADER_SIZE)
            {
                SetError(outError, "Cooked asset file is too small.");
                return false;
            }

            std::ifstream file(inPath, std::ios::binary);

            if (!file.is_open())
            {
                SetError(outError, "Failed to open cooked asset.");
                return false;
            }

            CookedAssetHeader header;
            T                 loadedData{};

            {
                cereal::BinaryInputArchive archive(file);

                archive(header);

                if (header.Magic != CookedAssetHeader::MAGIC)
                {
                    SetError(outError, "Invalid cooked asset magic.");
                    return false;
                }

                if (header.Version != CookedAssetHeader::CURRENT_VERSION)
                {
                    SetError(outError, "Unsupported cooked asset version.");
                    return false;
                }

                if (header.Type != inExpectedType)
                {
                    SetError(outError, "Cooked asset type mismatch.");
                    return false;
                }

                if (inExpectedUID.has_value() && header.AssetUID != *inExpectedUID)
                {
                    SetError(outError, "Cooked asset UID mismatch.");
                    return false;
                }

                archive(loadedData);
            }

            outData = std::move(loadedData);
            return true;
        }
        catch (const std::exception &e)
        {
            SetError(outError, e.what());
            return false;
        }
    }

    

    bool AssetImporter::CanImport(const std::filesystem::path &inPath)
    {
        return ModelImporter::CanImport(inPath);
    }

    std::optional<AssetImportResult> AssetImporter::Import(const std::filesystem::path &inSourcePath, const std::filesystem::path &inOutputDirectory)
    {
        if (!std::filesystem::exists(inSourcePath) || !std::filesystem::is_regular_file(inSourcePath))
        {
            return std::nullopt;
        }

        if (ModelImporter::CanImport(inSourcePath))
            return ModelImporter::Import(inSourcePath, inOutputDirectory);
        else if (SoundImporter::CanImport(inSourcePath))
            return SoundImporter::Import(inSourcePath, inOutputDirectory);

        ME_LOG(LogAssetImporter, Error, "No importer found for file {}", inSourcePath.string());

        return std::nullopt;
    }

    bool ModelImporter::CanImport(const std::filesystem::path &inPath)
    {
        const std::string extension = GetLowercaseExtension(inPath);

        return extension == ".gltf" || extension == ".glb";
    }
    std::optional<AssetImportResult> ModelImporter::Import(const std::filesystem::path &inSourcePath, const std::filesystem::path &inOutputDirectory)
    {
        if (!CanImport(inSourcePath))
        {
            ME_LOG(LogAssetImporter, Error, "Unsupported asset format: {}", inSourcePath.string());
            return std::nullopt;
        }

        std::error_code ec;

        if (!std::filesystem::is_regular_file(inSourcePath, ec) || ec)
        {
            ME_LOG(LogAssetImporter, Error, "Invalid source file: {}", inSourcePath.string());
            return std::nullopt;
        }

        try
        {
            const auto sourceHash = CalculateFileHash(inSourcePath);

            if (!sourceHash.has_value())
            {
                ME_LOG(LogAssetImporter, Error, "Failed to calculate source hash: {}", inSourcePath.string());
                return std::nullopt;
            }

            fastgltf::Parser parser(Gltf_SupportedExtensions);

            auto gltfFile = fastgltf::MappedGltfFile::FromPath(inSourcePath);

            if (!gltfFile)
            {
                ME_LOG(LogAssetImporter, Error, "Failed to map glTF file: {}", inSourcePath.string());
                return std::nullopt;
            }

            const auto type = fastgltf::determineGltfFileType(gltfFile.get());

            if (type != fastgltf::GltfType::glTF && type != fastgltf::GltfType::GLB)
            {
                ME_LOG(LogAssetImporter, Error, "Invalid glTF file type: {}", inSourcePath.string());
                return std::nullopt;
            }

            auto loadResult = type == fastgltf::GltfType::glTF ? parser.loadGltf(gltfFile.get(), inSourcePath.parent_path(), Gltf_Options)
                                                                : parser.loadGltfBinary(gltfFile.get(), inSourcePath.parent_path(), Gltf_Options);

            if (!loadResult)
            {
                ME_LOG(LogAssetImporter, Error, "Failed to parse glTF: {}", fastgltf::to_underlying(loadResult.error()));
                return std::nullopt;
            }

            const fastgltf::Asset asset = std::move(loadResult.get());

            const auto &registry = AssetManager::Get().GetRegistry();

            AssetImportContext importContext{.SourcePath      = inSourcePath,
                                                .OutputDirectory = inOutputDirectory,
                                                .Registry        = registry,
                                                .SourceHash      = sourceHash.value(),
                                                .ImportedAssets  = {}};

            auto modelData = LoadModelData(asset, importContext);

            if (!modelData.has_value())
            {
                ME_LOG(LogAssetImporter, Error, "Failed to load model data: {}", inSourcePath.string());
                return std::nullopt;
            }

            if (!ValidateModelData(modelData.value()))
            {
                ME_LOG(LogAssetImporter, Error, "Invalid model data: {}", inSourcePath.string());
                return std::nullopt;
            }

            std::filesystem::create_directories(inOutputDirectory);

            const std::filesystem::path cookedPath = GetCookedPath(inSourcePath, inOutputDirectory);

            if (std::filesystem::exists(cookedPath))
            {
                ME_LOG(LogAssetImporter, Error, "Cooked asset already exists: {}", cookedPath.string());
                return std::nullopt;
            }

            const UID uid = ResolveAssetID(registry, inSourcePath, "model");

            std::string error;

            if (!AssetArchive::Save(cookedPath, EAssetType::Model, static_cast<uint64_t>(uid), modelData.value(), &error))
            {
                ME_LOG(LogAssetImporter, Error, "Failed to save cooked model: {}", error);
                return std::nullopt;
            }

            AssetMetaData metadata{.ID           = uid,
                                   .Type         = EAssetType::Model,
                                   .SourcePath   = inSourcePath.lexically_normal(),
                                   .CookedPath   = cookedPath.lexically_normal(),
                                   .SourceHash   = sourceHash.value(),
                                   .Version      = 1,
                                   .ImportKey    = "model",
                                   .Dependencies = modelData->MaterialIDs};
            NormalizeDependecies(metadata.Dependencies);

            importContext.ImportedAssets.emplace_back(std::move(metadata));

            ME_LOG(LogAssetImporter, Info, "Model imported successfully: {}", inSourcePath.string());

            return std::move(importContext.ImportedAssets);
        }
        catch (const std::exception &e)
        {
            ME_LOG(LogAssetImporter, Error, "Model import failed: {}", e.what());
            return std::nullopt;
        }
    }
    
    std::optional<ModelData> ModelImporter::LoadModelData(const fastgltf::Asset       &inAsset, AssetImportContext &context)
    {
        ModelData result;

        if (!LoadGeometry(inAsset, result))
            return std::nullopt;

        if (!LoadNodes(inAsset, result))
            return std::nullopt;

        std::vector<GltfTextureIDs> textureIDs;
        if (!LoadTextures(inAsset, textureIDs, context))
            return std::nullopt;

        if (!LoadMaterials(inAsset, result, textureIDs, context))
            return std::nullopt;
        

        return result;
    }
    
    bool ModelImporter::LoadGeometry(const fastgltf::Asset &inAsset, ModelData &modelData)
    {
        modelData.Meshes.reserve(inAsset.meshes.size());

        constexpr uint32_t INVALID_INDEX = 0xFFFFFFFF;

        for (const fastgltf::Mesh &sourceMesh : inAsset.meshes)
        {
            Mesh mesh;
            mesh.Name = sourceMesh.name;
            mesh.Primitives.reserve(sourceMesh.primitives.size());
             
            for (const auto &sourcePrimitive : sourceMesh.primitives)
            {
                const auto positionAttribute = sourcePrimitive.findAttribute("POSITION");

                if (positionAttribute == sourcePrimitive.attributes.end())
                {
                    ME_LOG(LogAssetImporter, Error, "Primitive has no POSITION attribute.");

                    return false;
                }

                const fastgltf::Accessor &positionAccessor = inAsset.accessors[positionAttribute->accessorIndex];

                const size_t vertexCount = positionAccessor.count;

                if (vertexCount == 0)
                {
                    ME_LOG(LogAssetImporter, Error, "Primitive has an empty POSITION accessor.");

                    return false;
                }

                if (modelData.Vertices.size() > UINT32_MAX || vertexCount > UINT32_MAX - modelData.Vertices.size())
                {
                    ME_LOG(LogAssetImporter, Error, "Model vertex count exceeds uint32_t range.");

                    return false;
                }

                if (modelData.Indices.size() > UINT32_MAX)
                {
                    ME_LOG(LogAssetImporter, Error, "Model index count exceeds uint32_t range.");

                    return false;
                }

                const uint32_t baseVertex = static_cast<uint32_t>(modelData.Vertices.size());

                Primitive primitive{};
                primitive.StartIndex = static_cast<uint32_t>(modelData.Indices.size());

// ToDo: replace for sourcePrimitive.materialIndex
                primitive.MaterialIndex = INVALID_INDEX;

                if (sourcePrimitive.materialIndex.has_value())
                {
                    const size_t materialIndex = sourcePrimitive.materialIndex.value();

                    if (materialIndex >= inAsset.materials.size() || materialIndex >= INVALID_INDEX)
                    {
                        ME_LOG(LogAssetImporter, Error, "Primitive has invalid material index: {}", materialIndex);
                        return false;
                    }

                    primitive.MaterialIndex = static_cast<uint32_t>(materialIndex);
                }

                ME_LOG(LogAssetImporter,
                       Info,
                       "LoadGeometry: Mesh='{}', HasMaterial={}, "
                       "MaterialIndex={}, MaterialsCount={}",
                       mesh.Name,
                       sourcePrimitive.materialIndex.has_value(),
                       primitive.MaterialIndex,
                       inAsset.materials.size());

                modelData.Vertices.resize(modelData.Vertices.size() + vertexCount);

                fastgltf::iterateAccessorWithIndex<glm::vec3>(inAsset,
                                                              positionAccessor,
                                                              [&](const glm::vec3 &position, size_t index)
                                                              { modelData.Vertices[baseVertex + index].Position = position; });

                const auto validateAttributeCount = [&](const auto &attribute, const char *attributeName) -> bool
                {
                    if (attribute == sourcePrimitive.attributes.end())
                        return true;

                    const auto &accessor = inAsset.accessors[attribute->accessorIndex];

                    if (accessor.count != vertexCount)
                    {
                        ME_LOG(LogAssetImporter, Error, "Attribute {} count differs from POSITION count.", attributeName);

                        return false;
                    }

                    return true;
                };

                const auto normalAttribute = sourcePrimitive.findAttribute("NORMAL");

                if (!validateAttributeCount(normalAttribute, "NORMAL"))
                    return false;

                if (normalAttribute != sourcePrimitive.attributes.end())
                {
                    const auto &accessor = inAsset.accessors[normalAttribute->accessorIndex];

                    fastgltf::iterateAccessorWithIndex<glm::vec3>(
                            inAsset, accessor, [&](const glm::vec3 &normal, size_t index) { modelData.Vertices[baseVertex + index].Normal = normal; });
                }

                const auto uvAttribute = sourcePrimitive.findAttribute("TEXCOORD_0");

                if (!validateAttributeCount(uvAttribute, "TEXCOORD_0"))
                    return false;

                if (uvAttribute != sourcePrimitive.attributes.end())
                {
                    const auto &accessor = inAsset.accessors[uvAttribute->accessorIndex];

                    fastgltf::iterateAccessorWithIndex<glm::vec2>(
                            inAsset, accessor, [&](const glm::vec2 &uv, size_t index) { modelData.Vertices[baseVertex + index].UV = uv; });
                }

                const auto colorAttribute = sourcePrimitive.findAttribute("COLOR_0");

                if (!validateAttributeCount(colorAttribute, "COLOR_0"))
                    return false;

                if (colorAttribute != sourcePrimitive.attributes.end())
                {
                    const auto &accessor = inAsset.accessors[colorAttribute->accessorIndex];

                    if (accessor.type == fastgltf::AccessorType::Vec3)
                    {
                        fastgltf::iterateAccessorWithIndex<glm::vec3>(inAsset,
                                                                      accessor,
                                                                      [&](const glm::vec3 &color, size_t index)
                                                                      { modelData.Vertices[baseVertex + index].Color = glm::vec4(color, 1.0f); });
                    }
                    else if (accessor.type == fastgltf::AccessorType::Vec4)
                    {
                        fastgltf::iterateAccessorWithIndex<glm::vec4>(
                                inAsset, accessor, [&](const glm::vec4 &color, size_t index) { modelData.Vertices[baseVertex + index].Color = color; });
                    }
                    else
                    {
                        ME_LOG(LogAssetImporter, Error, "Unsupported COLOR_0 accessor type.");

                        return false;
                    }
                }

                const auto tangentAttribute = sourcePrimitive.findAttribute("TANGENT");

                if (!validateAttributeCount(tangentAttribute, "TANGENT"))
                    return false;

                if (tangentAttribute != sourcePrimitive.attributes.end())
                {
                    const auto &accessor = inAsset.accessors[tangentAttribute->accessorIndex];

                    fastgltf::iterateAccessorWithIndex<glm::vec4>(
                            inAsset, accessor, [&](const glm::vec4 &tangent, size_t index) { modelData.Vertices[baseVertex + index].Tangent = tangent; });
                }

                if (sourcePrimitive.indicesAccessor.has_value())
                {
                    const auto &accessor = inAsset.accessors[*sourcePrimitive.indicesAccessor];

                    if (accessor.count > UINT32_MAX - modelData.Indices.size())
                    {
                        ME_LOG(LogAssetImporter, Error, "Model index count exceeds uint32_t range.");

                        return false;
                    }

                    primitive.Count = static_cast<uint32_t>(accessor.count);

                    fastgltf::iterateAccessor<uint32_t>(inAsset,
                                                        accessor,
                                                        [&](uint32_t index)
                                                        {
                                                            if (index >= vertexCount)
                                                            {
                                                                throw std::runtime_error("Primitive index exceeds vertex count.");
                                                            }

                                                            modelData.Indices.push_back(baseVertex + index);
                                                        });
                }
                else
                {
                    if (vertexCount > UINT32_MAX - modelData.Indices.size())
                        return false;

                    primitive.Count = static_cast<uint32_t>(vertexCount);

                    for (uint32_t index = 0; index < vertexCount; ++index)
                    {
                        modelData.Indices.push_back(baseVertex + index);
                    }
                }

                const glm::vec3 firstPosition = modelData.Vertices[baseVertex].Position;

                glm::vec3 minPosition = firstPosition;
                glm::vec3 maxPosition = firstPosition;

                for (size_t i = 1; i < vertexCount; ++i)
                {
                    const glm::vec3 &position = modelData.Vertices[baseVertex + i].Position;

                    minPosition = glm::min(minPosition, position);
                    maxPosition = glm::max(maxPosition, position);
                }

                //primitive.LocalBounds.Min = minPosition;
                //primitive.LocalBounds.Max = maxPosition;

                primitive.Bounds.Origin = (minPosition + maxPosition) * 0.5f;

                primitive.Bounds.Extents = (maxPosition - minPosition) * 0.5f;

                primitive.Bounds.Radius = glm::length(primitive.Bounds.Extents);

                mesh.Primitives.push_back(std::move(primitive));
            }

            modelData.Meshes.push_back(std::move(mesh));
        }

        if (modelData.Vertices.empty())
        {
            ME_LOG(LogAssetImporter, Error, "Imported model contains no geometry.");

            return false;
        }

        glm::vec3 minPosition = modelData.Vertices.front().Position;
        glm::vec3 maxPosition = modelData.Vertices.front().Position;

        for (const Vertex &vertex : modelData.Vertices)    
        {
            minPosition = glm::min(minPosition, vertex.Position);
            maxPosition = glm::max(maxPosition, vertex.Position);
        }

        modelData.Bound.Min = minPosition;
        modelData.Bound.Max = maxPosition;

        return true;
    }
    
    bool ModelImporter::LoadNodes(const fastgltf::Asset &inAsset, ModelData &modelData)
    {
        const size_t sizeNodes{inAsset.nodes.size()};
        modelData.Nodes.reserve(sizeNodes);

        for (uint32_t i = 0; i < sizeNodes; ++i)
        {
            const fastgltf::Node &node = inAsset.nodes[i];

            Node newNode{};
            newNode.Name = node.name;

            if (node.meshIndex.has_value())
            {
                newNode.MeshIndex = node.meshIndex.value();
            }

            std::visit(fastgltf::visitor{[&](const fastgltf::TRS &transform)
                                         {
                                             newNode.Transform.Position =
                                                     glm::vec3(transform.translation[0], transform.translation[1], transform.translation[2]);
                                             newNode.Transform.Rotation = glm::eulerAngles(
                                                     glm::quat(transform.rotation[3], transform.rotation[0], transform.rotation[1], transform.rotation[2]));
                                             newNode.Transform.Scale = glm::vec3(transform.scale[0], transform.scale[1], transform.scale[2]);
                                             newNode.Matrix          = newNode.Transform.Matrix();
                                         },

                                         [&](const fastgltf::math::fmat4x4 &matrix)
                                         {
                                             for (glm::length_t column = 0; column < 4; ++column)
                                             {
                                                 for (glm::length_t row = 0; row < 4; ++row)
                                                 {
                                                     newNode.Matrix[column][row] = matrix[column][row];
                                                 }
                                             }
                                         }},
                       node.transform);

            modelData.Nodes.push_back(newNode);
        }

        for (uint32_t i = 0; i < sizeNodes; ++i)
        {
            const fastgltf::Node &gltfNode    = inAsset.nodes[i];
            auto                 &currentNode = modelData.Nodes[i];

            for (const auto &child : gltfNode.children)
            {
                modelData.Nodes[i].Children.push_back(child);
                modelData.Nodes[child].ParentIndex = i;
            }
        }

        std::vector<uint32_t> order;
        order.reserve(sizeNodes);
        std::vector<uint8_t> visited(sizeNodes, 0);

        std::function<void(uint32_t)> visit = [&](uint32_t idx)
        {
            if (visited[idx])
                return;
            visited[idx] = 1;
            order.push_back(idx);

            for (uint32_t child : modelData.Nodes[idx].Children)
            {
                visit(child);
            }
        };

        for (uint32_t i = 0; i < sizeNodes; ++i)
        {
            if (modelData.Nodes[i].ParentIndex == INVALID_NODE_INDEX)
            {
                visit(i);
            }
        }

        std::vector<uint32_t> remap(sizeNodes);
        std::vector<Node>     sorted;
        sorted.reserve(sizeNodes);
        for (uint32_t oldIdx : order)
        {
            remap[oldIdx] = static_cast<uint32_t>(sorted.size());
            sorted.push_back(std::move(modelData.Nodes[oldIdx]));
        }

        for (Node &node : sorted)
        {
            if (node.ParentIndex != INVALID_NODE_INDEX)
                node.ParentIndex = remap[node.ParentIndex];
            for (uint32_t &child : node.Children)
                child = remap[child];
        }

        modelData.Nodes = std::move(sorted);

        return true;
    }

    bool ModelImporter::LoadMaterials(const fastgltf::Asset       &inAsset,
                                      ModelData                         &modelData,
                                      std::span<const GltfTextureIDs> textureIDs,
                                      AssetImportContext                &context)
    {
        modelData.MaterialIDs.clear();
        modelData.MaterialIDs.reserve(inAsset.materials.size());

        for (size_t i = 0; i < inAsset.materials.size(); ++i)
        {
            const auto &material = inAsset.materials[i];
            const auto &pbr      = material.pbrData;

            MaterialData data{};
            data.Name = material.name.empty() == false ? material.name : std::format("{}", i); 

            data.BaseColorFactor = glm::vec4{pbr.baseColorFactor[0], pbr.baseColorFactor[1], pbr.baseColorFactor[2], pbr.baseColorFactor[3]};

            data.MetallicFactor  = pbr.metallicFactor;
            data.RoughnessFactor = pbr.roughnessFactor;

            data.PassType = material.alphaMode == fastgltf::AlphaMode::Blend ? EMaterialPass::Transparent : EMaterialPass::MAIN_COLOR;

            // Base Color
            if (!ResolveTextureID(pbr.baseColorTexture, textureIDs, EColorSpace::SRGB, data.BaseColorTextureID))
            {
                ME_LOG(LogAssetImporter, Info, "LoadMaterials: Failed resolve base color texture");
                return false;
            }

            // Metallic Roughness
            if (!ResolveTextureID(pbr.metallicRoughnessTexture, textureIDs, EColorSpace::Linear, data.MetallicRoughnessTextureID))
            {
                ME_LOG(LogAssetImporter, Info, "LoadMaterials: Failed resolve matroughness texture");

                return false;
            }

            // Normal
            if (!ResolveTextureID(material.normalTexture, textureIDs, EColorSpace::Linear, data.NormalTextureID))
            {
                ME_LOG(LogAssetImporter, Info, "LoadMaterials: Failed resolve normal texture");

                return false;
            }

            // Emissive
            if (!ResolveTextureID(material.emissiveTexture, textureIDs, EColorSpace::SRGB, data.EmissiveTextureID))
            {
                ME_LOG(LogAssetImporter, Info, "LoadMaterials: Failed resolve emmisive texture");
                return false;
            }

            // Occlusion
            if (!ResolveTextureID(material.occlusionTexture, textureIDs, EColorSpace::Linear, data.OcclusionTextureID))
            {
                ME_LOG(LogAssetImporter, Info, "LoadMaterials: Failed resolve base color texture");
                return false;
            }

            const std::string importKey = std::format("material:{}", i);

            const UID assetID = ResolveAssetID(context.Registry, context.SourcePath, importKey);

            auto metadata = MaterialImporter::Import(data, context, assetID, importKey);

            if (!metadata.has_value())
            {
                ME_LOG(LogAssetImporter, Error, "Failed to import material: {}", i);
                return false;
            }

            context.ImportedAssets.push_back(std::move(metadata.value()));

            modelData.MaterialIDs.push_back(assetID);
        }

        return true;
    }

    bool ModelImporter::LoadTextures(const fastgltf::Asset &asset, std::vector<GltfTextureIDs> &textureIDs, AssetImportContext &context)
    {
        textureIDs.clear();
        textureIDs.resize(asset.textures.size());

        const auto usage = CollectTextureUsage(asset);

        for (size_t i = 0; i < asset.textures.size(); ++i)
        {
            const auto &texture = asset.textures[i];

            if (!usage[i].Linear && !usage[i].SRGB)
                continue;

            if (!texture.imageIndex || *texture.imageIndex >= asset.images.size())
            {
                ME_LOG(LogAssetImporter, Error, "Invalid image index for texture {}", i);

                return false;
            }

            const auto &image = asset.images[texture.imageIndex.value()];

            auto data = DecodeImageFromGltf(asset, image, context.SourcePath);

            if (!data.has_value())
            {
                ME_LOG(LogAssetImporter, Error, "Failed to decode texture {}", i);

                return false;
            }

            if (!texture.name.empty())
            {
                data->Name = texture.name;
            }
            else if (!image.name.empty())
            {
                data->Name = image.name;
            }
            else
            {
                data->Name = std::format("{}", i);
            }

            if (texture.samplerIndex.has_value())
            {
                const auto samplerIndex = texture.samplerIndex.value();  
                if (samplerIndex >= asset.samplers.size())
                {
                    ME_LOG(LogAssetImporter, Error, "Invalid sampler index for texture {}", i);
                    return false;
                }

                data->Sampler = ConvertSampler(asset.samplers[samplerIndex]);
            }

            const auto importVariant = [&](EColorSpace colorSpace, UID &outID) -> bool
            {
                data->ColorSpace = colorSpace;

                const std::string importKey = std::format("texture:{}:{}", i, colorSpace == EColorSpace::SRGB ? "srgb" : "linear");

                const UID id = ResolveAssetID(context.Registry, context.SourcePath, importKey);

                auto metadata = TextureImporter::Import(data.value(), context, id, importKey);

                if (!metadata.has_value())
                    return false;

                context.ImportedAssets.push_back(std::move(metadata.value()));

                outID = id;

                return true;
            };

            if (usage[i].Linear)
            {
                if (!importVariant(EColorSpace::Linear, textureIDs[i].Linear))
                {
                    return false;
                }
            }

            if (usage[i].SRGB)
            {
                if (!importVariant(EColorSpace::SRGB, textureIDs[i].SRGB))
                {
                    return false;
                }
            }
        }

        return true;
    }
    
// Material
    std::optional<AssetMetaData> MaterialImporter::Import(const MaterialData &data, const AssetImportContext &context, UID assetID, std::string importKey)
    {
        if (!assetID)
        {
            ME_LOG(LogAssetImporter, Error, "Invalid Material UID");
            return std::nullopt;
        }

        std::error_code ec;

        const auto &sourcePath = context.SourcePath;
        const auto &outputDirectory = context.OutputDirectory;

        if (!std::filesystem::is_regular_file(sourcePath, ec) || ec)
        {
            ME_LOG(LogAssetImporter, Error, "Material source file does not exist: {}", sourcePath.string());
            return std::nullopt;
        }

        std::filesystem::create_directories(outputDirectory, ec);

        if (ec)
        {
            ME_LOG(LogAssetImporter, Error, "Failed to create material output directory: {}", ec.message());
            return std::nullopt;
        }

        const std::filesystem::path cookedPath = outputDirectory / std::format("M_{}_{}.mmat", sourcePath.stem().string(), data.Name);

        if (std::filesystem::exists(cookedPath, ec) || ec)
        {
            ME_LOG(LogAssetImporter, Error, "Material cooked file already exists or cannot be checked: {}", cookedPath.string());
            return std::nullopt;
        }

        if (!AssetArchive::Save(cookedPath, EAssetType::Material, static_cast<uint64_t>(assetID), data))
        {
            ME_LOG(LogAssetImporter, Error, "Failed to save material: {}", cookedPath.string());
            return std::nullopt;
        }

        const std::vector<UID> textureIDs{
            data.BaseColorTextureID, data.MetallicRoughnessTextureID, data.NormalTextureID, data.EmissiveTextureID, data.OcclusionTextureID
        };

        AssetMetaData metadata{.ID         = assetID,
                               .Type       = EAssetType::Material,
                               .SourcePath = sourcePath,
                               .CookedPath = cookedPath,
                               .SourceHash = context.SourceHash,
                               .Version    = 1,
                               .ImportKey  = std::move(importKey),
                               .Dependencies = textureIDs
        };
        NormalizeDependecies(metadata.Dependencies);

        ME_LOG(LogAssetImporter, Info, "Material imported successfully: {}", cookedPath.string());

        return metadata;
    }

    bool TextureImporter::CanImport(const std::filesystem::path &inPath)
    {
        const std::string extension = GetLowercaseExtension(inPath);

        return extension == ".png" || extension == ".jpeg" || ".ktx";
    }

// Texture
    std::optional<AssetMetaData> TextureImporter::Import(const TextureData &data, const AssetImportContext &context, UID assetID, std::string importKey)
    {
        if (!assetID || importKey.empty())
            return std::nullopt;

        if (!ValidateTextureData(data))
        {
            ME_LOG(LogAssetImporter, Error, "Invalid texture data");
            return std::nullopt;
        }

        std::error_code ec;

        std::filesystem::create_directories(context.OutputDirectory, ec);

        if (ec)
        {
            ME_LOG(LogAssetImporter, Error, "Failed to create output directory: {}", ec.message());
            return std::nullopt;
        }

        const auto cookedPath = context.OutputDirectory / std::format("T_{}_{}.mtex", context.SourcePath.stem().string(), data.Name);

        if (std::filesystem::exists(cookedPath, ec) || ec)
        {
            ME_LOG(LogAssetImporter, Error, "Cooked texture already exists or cannot be checked: {}", cookedPath.generic_string());
            return std::nullopt;
        }

        std::string error;
        if (!AssetArchive::Save(cookedPath, EAssetType::Texture, static_cast<uint64_t>(assetID), data, &error))
        {
            ME_LOG(LogAssetImporter, Error, "Failed to save texture: {}", error);
            return std::nullopt;
        }

        const auto metadata = AssetMetaData{
            .ID         = assetID,
            .Type       = EAssetType::Texture,
            .SourcePath = context.SourcePath.lexically_normal(),
            .CookedPath = cookedPath.lexically_normal(),
            .SourceHash = context.SourceHash,
            .Version    = 1,
            .ImportKey  = std::move(importKey)
        };

        return metadata;
    }

    bool SoundImporter::CanImport(const std::filesystem::path &inPath)
    {
        const std::string extension = GetLowercaseExtension(inPath);
        return extension == ".ogg" || extension == ".wav" || extension == ".mp3" || extension == ".flac";
    }

    std::optional<AssetImportResult> SoundImporter::Import(const std::filesystem::path &inSourcePath, const std::filesystem::path &inOutputDirectory)
    {
        std::ifstream file(inSourcePath, std::ios::binary | std::ios::ate);

        if (!file.is_open())
        {
            ME_LOG(LogAssetImporter, Error, "Failed to open sound: {}", inSourcePath.string());
            return std::nullopt;
        }

        const auto fileSize = file.tellg();

        if (fileSize <= 0 || fileSize > std::numeric_limits<unsigned int>::max())
        {
            ME_LOG(LogAssetImporter, Error, "Invalid sound file size: {}", inSourcePath.string());

            return std::nullopt;
        }

        SoundData soundData{};
        soundData.Data.resize(static_cast<size_t>(fileSize));

        file.seekg(0, std::ios::beg);

        if (!file.read(reinterpret_cast<char *>(soundData.Data.data()), static_cast<std::streamsize>(fileSize)))
        {
            ME_LOG(LogAssetImporter, Error, "Failed to read sound: {}", inSourcePath.string());

            return std::nullopt;
        }

        {
            SoLoud::Wav validator;
            const auto validatorResult = validator.loadMem(soundData.Data.data(), static_cast<unsigned int>(soundData.Data.size()), false, false);

            if (validatorResult != SoLoud::SO_NO_ERROR)
            {
                ME_LOG(LogAssetImporter, Error, "Invalid sound '{}': code {}", inSourcePath.string(), static_cast<int>(validatorResult));
                return std::nullopt;
            }
        }

        const UID assetID;

        const auto cookedPath = inOutputDirectory / fmt::format("S_{}.msound", inSourcePath.stem().string());

        if (!AssetArchive::Save(cookedPath, EAssetType::Audio, assetID, soundData))
        {
            return std::nullopt;
        }

        AssetMetaData metadata{
            .ID         = assetID,
            .Type       = EAssetType::Audio,
            .SourcePath = inSourcePath,
            .CookedPath = cookedPath,
            .Version    = 1,
            .ImportKey  = "sound"
        };

        AssetImportResult result;
        result.emplace_back(std::move(metadata));

        return result;
    }

} // namespace MamontEngine

template bool MamontEngine::AssetArchive::Load<MamontEngine::ModelData>(const std::filesystem::path &inPath,
                                                          MamontEngine::EAssetType     inExpectedType,
                                                                        MamontEngine::ModelData     &outData,
                                                          std::optional<uint64_t>      inExpectedUID,
                                                          std::string                 *outError);
template bool MamontEngine::AssetArchive::Load<MamontEngine::MaterialData>(const std::filesystem::path &inPath,
                                                             EAssetType                   inExpectedType,
                                                             MamontEngine::MaterialData  &outData,
                                                             std::optional<uint64_t>      inExpectedUID,
                                                             std::string                 *outError);
template bool MamontEngine::AssetArchive::Load<MamontEngine::TextureData>(const std::filesystem::path &inPath,
                                                                          MamontEngine::EAssetType     inExpectedType,
                                                                          MamontEngine::TextureData   &outData,
                                                                          std::optional<uint64_t>      inExpectedUID,
                                                                          std::string                 *outError);
template bool MamontEngine::AssetArchive::Load<MamontEngine::SoundData>(const std::filesystem::path &inPath,
                                                                          MamontEngine::EAssetType     inExpectedType,
                                                                          MamontEngine::SoundData   &outData,
                                                                          std::optional<uint64_t>      inExpectedUID,
                                                                          std::string                 *outError);
