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

    void Model::CollectDraws(DrawContext &inContext, const FrustumPlane &inFrustumPlane, const glm::mat4& worldMatrix)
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
            const glm::mat4 &nodeMatrix  = worldMatrix * node.CurrentMatrix;

            for (const Primitive &primitive : currentMesh.Primitives)
            {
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

        return true;
    }

} // namespace MamontEngine