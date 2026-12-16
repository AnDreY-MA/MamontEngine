#pragma once

#include "Graphics/Vulkan/Buffers/Buffer.h"

namespace MamontEngine
{
    struct Vertex;

    struct MeshBuffer
    {
        AllocatedBuffer IndexBuffer;
        AllocatedBuffer VertexBuffer;
        
        void Create(std::span<const uint32_t> inIndices, std::span<const Vertex> inVertices);
    };
}
