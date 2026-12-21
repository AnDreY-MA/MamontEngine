#include "Model.h"
#include <expected>
#include <glm/gtx/quaternion.hpp>
#include <stb/include/stb_image.h>
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Core/ContextDevice.h"
#include "Core/TimeStep.h"

#include "Utils/Utilities.h"

#include <meshoptimizer.h>

#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Graphics/Resources/Materials/MaterialManager.h"
#include "Graphics/Resources/Textures/TextureManager.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Resources/Textures/Texture.h"
#include "Graphics/Vulkan/Allocator.h"
#include "Graphics/RenderData.h"
#include "Graphics/Frustum.h"

#include <fastgltf/core.hpp>
#include <fastgltf/types.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/parser.hpp>
#include <fastgltf/glm_element_traits.hpp>

#include <ranges>

#include "Asset/AssetManager.h"
#include "Asset/AssetImporter.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogModel);

    Model::Model()
    {
        m_Type = EAssetType::Model;
    }

    Model::Model(UID inID) 
        : Asset(inID)
    {
        m_Type = EAssetType::Model;
    }

    Model::~Model()
    {
        Clear();
    }

    void Model::Clear()
    {
        m_Loaded = false;

        const VkBuffer indexBuffer = std::exchange(Buffer.IndexBuffer.Buffer, VK_NULL_HANDLE);

        const VmaAllocation indexAllocation = std::exchange(Buffer.IndexBuffer.Allocation, VK_NULL_HANDLE);

        const VkBuffer vertexBuffer = std::exchange(Buffer.VertexBuffer.Buffer, VK_NULL_HANDLE);

        const VmaAllocation vertexAllocation = std::exchange(Buffer.VertexBuffer.Allocation, VK_NULL_HANDLE);

        if (vertexBuffer != VK_NULL_HANDLE && vertexAllocation != VK_NULL_HANDLE)
        {
            MEngine::Get().GetContextDevice().GetCurrentFrame().FrameQueue.PushFunction(
                    [vertexBuffer, vertexAllocation]()
                    {
                        vmaDestroyBuffer(Allocator::GetAllocator(), vertexBuffer, vertexAllocation);
                    });
        }

        if (indexBuffer != VK_NULL_HANDLE && indexAllocation != VK_NULL_HANDLE)
        {
            MEngine::Get().GetContextDevice().GetCurrentFrame().FrameQueue.PushFunction(
                    [indexBuffer, indexAllocation]() { vmaDestroyBuffer(Allocator::GetAllocator(), indexBuffer, indexAllocation); });
        }

        m_Nodes.clear();

        m_Textures.clear();

        m_Materials.clear();

        m_Meshes.clear();
    }

    void Model::CollectDraws(DrawContext &inContext, const FrustumPlane &inFrustumPlane)
    {
        for (auto &material : m_Materials)
        {
            if (!material || !material->IsDirty)
                continue;

            material->Update();
        }

        for (const Node &node : m_Nodes)
        {
            if (node.MeshIndex == INVALID_INDEX || node.MeshIndex >= m_Meshes.size())
            {
                ME_LOG(LogModel, Error, "CollectDraws: invalid mesh index");
                continue;
            }

            const Mesh      &currentMesh = m_Meshes[node.MeshIndex];
            const glm::mat4 &nodeMatrix  = node.CurrentMatrix;

            for (const Primitive &primitive : currentMesh.Primitives)
            {
                if (primitive.MaterialIndex == INVALID_INDEX)
                {
                    // Use default white material.
                    ME_LOG(LogModel, Error, "primitive.MaterialIndex == INVALID_INDEX");
                }
                else if (primitive.MaterialIndex >= m_Materials.size())
                {
                    ME_LOG(LogModel,
                           Error,
                           "CollectDraws: Invalid material index. "
                           "MaterialIndex={}, MaterialsCount={}",
                           primitive.MaterialIndex,
                           m_Materials.size());
                }

                const auto &material =
                        primitive.MaterialIndex == INVALID_INDEX ? MaterialManager::Get().GetWhiteMaterial()  : m_Materials[primitive.MaterialIndex];

                if (!material)
                {
                    ME_LOG(LogModel, Error, "CollectDraws: material is not valid");

                    continue;
                }

                if (!IsNodeVisible(inFrustumPlane, nodeMatrix, primitive.Bounds))
                    continue;

                const RenderObject def{.IndexBuffer   = Buffer.IndexBuffer.Buffer,
                                       .VertexAddress = Buffer.VertexBuffer.Address,
                                       .IndexCount    = primitive.Count,
                                       .FirstIndex    = primitive.StartIndex,
                                       .MaterialIndex = material->BufferIndex,
                                       .SphereBound   = primitive.Bounds,
                                       .Transform     = nodeMatrix,
                                       .Id            = ID};

                if (material->PassType == EMaterialPass::Transparent)
                    inContext.TransparentSurfaces.push_back(def);
                else
                    inContext.OpaqueSurfaces.push_back(def);
            }
        }
    }

    void Model::UpdateTransform(const glm::mat4 &inTransform)
    {
        for (auto &node : m_Nodes)
        {
            if (node.ParentIndex != INVALID_NODE_INDEX)
                continue;

            node.CurrentMatrix = inTransform * node.Matrix;
            node.Status |= TransformStatus::WorldDirty;
        }

        for (auto &node : m_Nodes)
        {
            if (!(node.Status & TransformStatus::WorldDirty))
                continue;

            if (node.ParentIndex != INVALID_NODE_INDEX)
            {
                node.CurrentMatrix = m_Nodes[node.ParentIndex].CurrentMatrix * node.Matrix;
            }
            
            for (uint32_t child : node.Children)
            {
                m_Nodes[child].Status |= TransformStatus::WorldDirty;
            }

            node.Status = TransformStatus::Clean;
        }
    }

    bool Model::Load(std::string_view filePath)
    {
        if (m_Loaded)
        {
            return true;
        }

        ME_LOG(LogModel, Info, "Textures size: {}", TextureManager::GetInstance().GetSize());

        ModelData   data;
        std::string error;

        if (!AssetArchive::Load(std::filesystem::path{filePath}, EAssetType::Model, data, static_cast<uint64_t>(GetID()), &error))
        {
            ME_LOG(LogModel, Error, "Failed to load model '{}': {}", filePath, error);

            return false;
        }

        if (!ValidateModelData(data))
        {
            ME_LOG(LogModel, Error, "Failed Validate ModelData");
            return false;
        }

        

        std::vector<std::shared_ptr<Material>> materials;
        materials.reserve(data.MaterialIDs.size());

        auto &assetManager = AssetManager::Get();

        for (const UID materialID : data.MaterialIDs)
        {
            auto material = assetManager.LoadAsset<Material>(materialID);

            if (!material || !material->IsLoaded())
            {
                ME_LOG(LogModel, Error, "Failed to load material {} for model '{}'", static_cast<uint64_t>(materialID), filePath);
                return false;
            }

            materials.emplace_back(std::move(material));
        }

        

        Buffer.Create(data.Indices, data.Vertices);

        m_Materials = std::move(materials);
        m_Meshes      = std::move(data.Meshes);
        m_Nodes       = std::move(data.Nodes);
        m_Bound       = data.Bound;

        m_Loaded = true;
        IsDirty  = true;

        ME_LOG(LogModel, Info, "Textures size: {}", TextureManager::GetInstance().GetSize());

        return true;
    }

    void Model::LoadImages(const fastgltf::Asset &asset)
    {
        m_Textures.clear();
        m_Textures.resize(asset.textures.size());
        TimeStep timer{};

        JobSystem::Context texContext;

        for (size_t i = 0; i < asset.textures.size(); ++i)
        {
            const auto &textureGltf = asset.textures[i];

            JobSystem::Execute(texContext,
                               [i, textureGltf, &asset, this](const JobSystem::JobDispatchArgs &args)
                               {
                                   const auto  texture = std::shared_ptr<Texture>(CreateTextureFromGltf(asset, textureGltf));

                                   if (texture)
                                   {
                                       ME_LOG(LogModel, Info, "Loaded texture: {}, size: {}", textureGltf.name, texture->Info.size);

                                       m_Textures[i] = std::move(texture);
                                   }
                                   else
                                   {
                                       ME_LOG(LogModel, Error, "Failed to load image : {}", textureGltf.name);
                                   }
                               });
        }

        JobSystem::Wait(texContext);
        timer.Update();
        ME_LOG(LogModel, Info, "Textures loaded: {}", timer.GetMillis());
    }

    void Model::LoadMaterials(const fastgltf::Asset &inFileAsset)
    {
        m_Materials.reserve(inFileAsset.materials.size());

        auto getTexture = [&](const fastgltf::TextureInfo &textureInfo) -> std::shared_ptr<Texture>
        {
            const std::size_t textureIndex = textureInfo.textureIndex;

            if (textureIndex >= inFileAsset.textures.size())
            {
                ME_LOG(LogModel, Warning, "glTF texture index is out of range: {}", textureIndex);
                return {};
            }

            const auto &texture = inFileAsset.textures[textureIndex];

            if (!texture.imageIndex.has_value())
            {
                ME_LOG(LogModel, Warning, "glTF texture has no image index: {}", textureIndex);
                return {};
            }

            const std::size_t imageIndex = texture.imageIndex.value();

            if (imageIndex >= m_Textures.size())
            {
                ME_LOG(LogModel, Warning, "Loaded image index is out of range: {}", imageIndex);
                return {};
            }

            return m_Textures[imageIndex];
        };

        for (const fastgltf::Material &mat : inFileAsset.materials)
        {
            MaterialConstants constants = {
                    .ColorFactors = glm::vec4(
                            mat.pbrData.baseColorFactor[0], mat.pbrData.baseColorFactor[1], mat.pbrData.baseColorFactor[2], mat.pbrData.baseColorFactor[3]),
                    .MetalicFactor = mat.pbrData.metallicFactor,
                    .RoughFactor   = mat.pbrData.roughnessFactor};

            const EMaterialPass passType = mat.alphaMode == fastgltf::AlphaMode::Blend ? EMaterialPass::Transparent : EMaterialPass::MAIN_COLOR;

            if (mat.pbrData.baseColorTexture.has_value())
            {
                if (auto texture = getTexture(mat.pbrData.baseColorTexture.value()); texture)
                {
                    constants.BaseTextureIndex     = TextureManager::GetInstance().AddTexture(texture);
                    constants.Flags |= MaterialFlags_HasBaseColorTexture;
                }
            }

            if (mat.pbrData.metallicRoughnessTexture.has_value())
            {
                if (auto texture = getTexture(mat.pbrData.metallicRoughnessTexture.value()); texture)
                {
                    constants.MetalRoughTextureIndex          = TextureManager::GetInstance().AddTexture(texture);
                    constants.Flags |= MaterialFlags_HasMetalRoughTexture;
                }
            }

            if (mat.normalTexture.has_value())
            {
                if (auto texture = getTexture(mat.normalTexture.value()); texture)
                {
                    constants.NormaTextureIndex = TextureManager::GetInstance().AddTexture(texture);
                    constants.Flags |= MaterialFlags_HasNormalTexture;
                }
            }
            
            if (mat.emissiveTexture.has_value())
            {
                if (auto texture = getTexture(mat.emissiveTexture.value()); texture)
                {
                    constants.EmmisiveTextureIndex = TextureManager::GetInstance().AddTexture(texture);
                    constants.Flags |= MaterialFlags_HasEmissiveTexture;
                }
            }

            if (mat.occlusionTexture.has_value())
            {
                if (auto texture = getTexture(mat.occlusionTexture.value()); texture)
                {
                    constants.OcclusionTextureIndex = TextureManager::GetInstance().AddTexture(texture);
                    constants.Flags            |= MaterialFlags_HasOcclusionTexture;
                }
            }

            auto newMat  = std::shared_ptr<Material>(MaterialManager::Get().CreateMaterial(passType, constants));
            m_Materials.push_back(newMat);
        }
    }

    void Model::LoadNodes(const fastgltf::Asset &inFileAsset)
    {
        const size_t sizeNodes{inFileAsset.nodes.size()};
        m_Nodes.reserve(sizeNodes);

        for (uint32_t i = 0; i < sizeNodes; ++i)
        {
            const fastgltf::Node &node    = inFileAsset.nodes[i];

            Node newNode{};
            newNode.Name = node.name;

            if (node.meshIndex.has_value())
            {
                newNode.MeshIndex = node.meshIndex.value();
            }

            std::visit(fastgltf::visitor{
                [&](const fastgltf::TRS &transform)
                                         {
                                             newNode.Transform.Position =
                                                     glm::vec3(transform.translation[0], transform.translation[1], transform.translation[2]);
                                             newNode.Transform.Rotation =
                                                     glm::eulerAngles(glm::quat(transform.rotation[3], transform.rotation[0], transform.rotation[1], transform.rotation[2]));
                                             newNode.Transform.Scale = glm::vec3(transform.scale[0], transform.scale[1], transform.scale[2]);
                                             newNode.Matrix = newNode.Transform.Matrix();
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

            m_Nodes.push_back(newNode);
        }

        for (uint32_t i = 0; i < sizeNodes; ++i)
        {
            const fastgltf::Node &gltfNode    = inFileAsset.nodes[i];
            auto                 &currentNode = m_Nodes[i];

            for (const auto &child : gltfNode.children)
            {
                m_Nodes[i].Children.push_back(child);
                m_Nodes[child].ParentIndex = i;
            }
        }

        //Sort 
        std::vector<uint32_t> order;
        order.reserve(sizeNodes);
        std::vector<uint8_t> visited(sizeNodes, 0);

        std::function<void(uint32_t)> visit = [&](uint32_t idx)
        {
            if (visited[idx])
                return;
            visited[idx] = 1;
            order.push_back(idx);

            for (uint32_t child : m_Nodes[idx].Children)
            {
                visit(child);
            }
        };

        for (uint32_t i = 0; i < sizeNodes; ++i)
        {
            if (m_Nodes[i].ParentIndex == INVALID_NODE_INDEX)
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
            sorted.push_back(std::move(m_Nodes[oldIdx]));
        }

        for (Node &node : sorted)
        {
            if (node.ParentIndex != INVALID_NODE_INDEX)
                node.ParentIndex = remap[node.ParentIndex];
            for (uint32_t &child : node.Children)
                child = remap[child];
        }

        m_Nodes = std::move(sorted);
    }

    void Model::LoadMesh(const fastgltf::Asset &inFileAsset)
    {
        std::vector<uint32_t> indices;
        std::vector<Vertex>   vertices;
        m_Meshes.reserve(inFileAsset.meshes.size());
        for (const fastgltf::Mesh &mesh : inFileAsset.meshes)
        {
            Mesh newmesh{};
            newmesh.Name                    = mesh.name;
            newmesh.Primitives.reserve(mesh.primitives.size());
            for (const auto& p : mesh.primitives)
            {
                const auto indice = p.indicesAccessor.has_value() ? p.indicesAccessor.value() : 0;
                Primitive  newPrimitive{};
                newPrimitive.StartIndex                = static_cast<uint32_t>(indices.size());
                newPrimitive.Count                     = static_cast<uint32_t>(inFileAsset.accessors[indice].count);

                const size_t initial_vtx = vertices.size();

                {
                    const fastgltf::Accessor &indexaccessor = inFileAsset.accessors[indice];
                    indices.reserve(indices.size() + indexaccessor.count);

                    fastgltf::iterateAccessor<std::uint32_t>(
                            inFileAsset, indexaccessor, [&](const std::uint32_t idx) { indices.push_back(idx + initial_vtx); });
                }

                std::size_t baseColorTexcoordIndex{0};

                if (p.materialIndex.has_value())
                {
                    const auto &material = inFileAsset.materials[p.materialIndex.value()];
                    const auto &baseColorTexture = material.pbrData.baseColorTexture;
                    if (baseColorTexture.has_value())
                    {
                        if (baseColorTexture->transform && baseColorTexture->transform->texCoordIndex.has_value())
                        {
                            baseColorTexcoordIndex = baseColorTexture->transform->texCoordIndex.value();
                        }
                        else
                        {
                            baseColorTexcoordIndex = material.pbrData.baseColorTexture->texCoordIndex;
                        }
                    }
                }
                
                if (const auto pos = p.findAttribute("POSITION"); 
                    pos != p.attributes.end())
                {
                    const fastgltf::Accessor &posAccessor = inFileAsset.accessors[pos->accessorIndex];
                    vertices.resize(vertices.size() + posAccessor.count);

                    fastgltf::iterateAccessorWithIndex<glm::vec3>(inFileAsset,
                                                                  posAccessor,
                                                                  [&](const glm::vec3 &v, const size_t index)
                                                                  {
                                                                      Vertex newvtx;
                                                                      newvtx.Position               = v;
                                                                      vertices[initial_vtx + index] = newvtx;
                                                                  });
                }

                
                if (const auto normals = p.findAttribute("NORMAL"); 
                    normals != p.attributes.end())
                {
                    const auto &accessor = inFileAsset.accessors[normals->accessorIndex];

                    fastgltf::iterateAccessorWithIndex<glm::vec3>(inFileAsset,
                                                                  accessor,
                                                                  [&](const glm::vec3 &v, size_t index) { vertices[initial_vtx + index].Normal = v; });
                }

                const std::string texcoordAttributeName = std::string("TEXCOORD_") + std::to_string(baseColorTexcoordIndex);
                if (const auto uv = p.findAttribute(texcoordAttributeName); uv != p.attributes.end())
                {
                    const auto &accessor         = inFileAsset.accessors[uv->accessorIndex];
                    fastgltf::iterateAccessorWithIndex<glm::vec2>(
                            inFileAsset, accessor, [&](const glm::vec2 &v, size_t index) { vertices[initial_vtx + index].UV = v; });
                }

                
                if (const auto colors = p.findAttribute("COLOR_0"); 
                    colors != p.attributes.end())
                {
                    const auto &accessor = inFileAsset.accessors[colors->accessorIndex];
                    fastgltf::iterateAccessorWithIndex<glm::vec4>(inFileAsset, accessor,
                                                                  [&](const glm::vec4 &v, size_t index) { vertices[initial_vtx + index].Color = v; });
                }
                
                if (const auto tangents = p.findAttribute("TANGENT"); tangents != p.attributes.end())
                {
                    const auto &accessor = inFileAsset.accessors[tangents->accessorIndex];

                    fastgltf::iterateAccessorWithIndex<glm::vec4>(inFileAsset, accessor,
                                                                  [&](const glm::vec4 &v, size_t index) { vertices[initial_vtx + index].Tangent = v; });
                }
    
                newPrimitive.MaterialIndex = p.materialIndex.has_value() ? static_cast<uint32_t>(p.materialIndex.value()) : 0;                

                auto minpos = vertices[initial_vtx].Position;
                auto maxpos = vertices[initial_vtx].Position;
                for (size_t i = initial_vtx; i < vertices.size(); ++i)
                {
                    minpos = glm::min(minpos, vertices[i].Position);
                    maxpos = glm::max(maxpos, vertices[i].Position);
                }

                newPrimitive.Bounds.Origin = (minpos + maxpos) / 2.f;
                newPrimitive.Bounds.Extents = (maxpos - minpos) / 2.f;
                newPrimitive.Bounds.Radius = glm::length(newPrimitive.Bounds.Extents);

                newmesh.Primitives.push_back(std::move(newPrimitive));
            }
            m_Meshes.push_back(std::move(newmesh));
        }

        const auto pos = [&vertices]() {
                glm::vec3 minpos = vertices[0].Position;
                glm::vec3 maxpos = vertices[0].Position;
                for (size_t i = 0; i < vertices.size(); ++i)
                {
                    minpos = glm::min(minpos, vertices[i].Position);
                    maxpos = glm::max(maxpos, vertices[i].Position);
                }
                return std::pair{minpos, maxpos};
        }();

        m_Bound = AABB(pos.first, pos.second);

        Buffer.Create(indices, vertices);
    }
} // namespace MamontEngine
