#pragma once

#include "Graphics/Resources/Materials/Material.h"
#include "Math/AABB.h"
#include "Math/Transform.h"
#include "Core/UID.h"

namespace MamontEngine
{
    static constexpr uint32_t INVALID_INDEX = 0xFFFFFFFF;

    enum TransformStatus : uint8_t
    {
        Clean      = 0,
        LocalDirty = 1 << 0,
        WorldDirty = 1 << 1,
    };

    struct alignas(16) Vertex
    {
        glm::vec3 Position = glm::vec3(0.0f);
        glm::vec3 Normal   = glm::vec3(0.0f);
        glm::vec2 UV       = glm::vec2{0.f};
        glm::vec4 Color    = glm::vec4(1.f);
        glm::vec4 Tangent  = glm::vec4(0.f);
    };

    struct SphereBounds
    {
        glm::vec3 Origin{glm::vec3(0.f)};
        float     Radius{0.f};
        glm::vec3 Extents{glm::vec3(0.0f)};
    };

    struct Primitive
    {
        uint32_t StartIndex{INVALID_INDEX};
        uint32_t Count{INVALID_INDEX};

        uint32_t MaterialIndex{INVALID_INDEX};

        SphereBounds Bounds;
    };

    struct Mesh
    {
        std::vector<Primitive> Primitives;

        std::string Name;
    };

    static constexpr uint32_t INVALID_NODE_INDEX = 0xFFFFFFFF;

    struct Node
    {
        uint32_t              ParentIndex{INVALID_NODE_INDEX};
        std::vector<uint32_t> Children;
        uint32_t              MeshIndex{INVALID_INDEX};

        glm::mat4 Matrix{glm::mat4(1.f)};
        glm::mat4 CurrentMatrix{glm::mat4(1.f)};
        Transform Transform;

        std::string Name;

        uint8_t Status = TransformStatus::Clean;

        void MarkDirty()
        {
            Status |= TransformStatus::LocalDirty | TransformStatus::WorldDirty;
        }
    };

    struct ModelData
    {
        std::vector<Vertex>   Vertices;
        std::vector<uint32_t> Indices;

        std::vector<Mesh> Meshes;
        std::vector<Node> Nodes;

        std::vector<UID> MaterialIDs;

        AABB Bound;
    };
} // namespace MamontEngine

namespace cereal
{
    using namespace MamontEngine;

    template <class Archive>
    void serialize(Archive &ar, Vertex &vertex)
    {
        ar(vertex.Position, vertex.Normal, vertex.UV, vertex.Color, vertex.Tangent);
    }

    template <class Archive>
    void serialize(Archive& ar, SphereBounds& bound)
    {
        ar(bound.Origin, bound.Radius, bound.Extents);
    }

    template <class Archive>
    void serialize(Archive& ar, Primitive& primitive)
    {
        ar(primitive.StartIndex, primitive.Count, primitive.MaterialIndex, primitive.Bounds);
    }

     template <class Archive>
    void serialize(Archive &ar, Mesh& mesh)
    {
         ar(mesh.Name, mesh.Primitives);
    }

    template <class Archive>
    void serialize(Archive &ar, Node &node)
    {
        ar(node.ParentIndex, node.Children, node.MeshIndex, node.Matrix, node.CurrentMatrix, node.Transform, node.Name);
    }

    template <class Archive>
    void serialize(Archive &ar, ModelData& data)
    {
        ar(data.Vertices, data.Indices, data.Meshes, data.Nodes, data.MaterialIDs, data.Bound);
    }
}