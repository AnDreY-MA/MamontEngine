#pragma once

#include "Graphics/Resources/Materials/Material.h"

namespace MamontEngine
{
    namespace MaterialAllocator
    {
        void      Init();
        void      Destroy();

        uint32_t AllocateMaterial(const MaterialConstants &constants);

        void Free(const Material *material);

        void Update(uint32_t bufferIndex, const MaterialConstants &constants);

        VkDeviceAddress GetBufferAddess();

    }
} // namespace MamontEngine
