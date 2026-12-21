#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Utils/VkDestriptor.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Utils/Utilities.h"
#include "Graphics/Devices/PhysicalDevice.h"
#include "Graphics/Vulkan/Buffers/Buffer.h"
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Math/Color.h"
#include "Graphics/Vulkan/ImmediateContext.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogMaterialAllocator);

    namespace MaterialAllocator
    {
        VkDeviceSize                AlignedMaterialSize{0};
        AllocatedBuffer g_Buffer;
        std::array<AllocatedBuffer, FRAME_OVERLAP> stagingBuffers{};

        constexpr size_t MAX_MATERIALS = 2 * 1024;
        constexpr size_t materialConstSize = sizeof(MaterialConstants);


        std::vector<uint32_t> g_Free;

        uint32_t g_NextIndex{0};

        void Init()
        {   
            const VkDevice& device = LogicalDevice::GetDevice();

            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(PhysicalDevice::GetDevice(), &properties);
            const size_t minAlignment = static_cast<size_t>(properties.limits.minStorageBufferOffsetAlignment);

            AlignedMaterialSize = Utils::AlignUp(materialConstSize, minAlignment);
            const size_t maxMaterialsByLimit = properties.limits.maxStorageBufferRange / AlignedMaterialSize;
            const size_t actualMaxMaterials  = std::min(MAX_MATERIALS, maxMaterialsByLimit);

            g_Buffer.Create(actualMaxMaterials * materialConstSize,
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                            VMA_MEMORY_USAGE_GPU_ONLY);

            for (auto& sBuffer : stagingBuffers)
            {
                sBuffer = CreateStagingBuffer(g_Buffer.Info.size);
            }
        }

        void Destroy()
        {
            for (auto &sBuffer : stagingBuffers)
            {
                sBuffer.Destroy();
            }

            g_Buffer.Destroy();
            g_Free.clear();
        }

        uint32_t AllocateMaterial(const MaterialConstants &constants)
        {
            uint32_t index = 0;
            if (!g_Free.empty())
            {
                index = g_Free.back();
                g_Free.pop_back();
            }
            else
            {
                if (g_NextIndex >= MAX_MATERIALS)
                {
                    ME_LOG(LogMaterialAllocator, Error, "Material Allocator: max materials reached!");
                    return INVALID_INDEX;
                }
                    
                index = g_NextIndex++;
            }

            Update(index, constants);

            return index;
        }

        void Free(const Material *material)
        {
            if (!material)
                return;
            
            const uint32_t index = material->BufferIndex;
            if (index == INVALID_INDEX || index >= MAX_MATERIALS)
                return;

            g_Free.push_back(material->BufferIndex);
        }

        void Update(uint32_t bufferIndex, const MaterialConstants &constants)
        {
            if (bufferIndex == INVALID_INDEX)
                return;

            const auto       currentFrame = MEngine::Get().GetContextDevice().GetFrame();
            AllocatedBuffer &staging      = stagingBuffers[currentFrame];

            memcpy(staging.Info.pMappedData, &constants, materialConstSize);

            ImmediateContext::ImmediateSubmit(
                    [&](VkCommandBuffer cmd)
                    {
                        const VkBufferCopy copy{.srcOffset = 0, 
                            .dstOffset = bufferIndex * materialConstSize, 
                            .size = materialConstSize
                        };
                        vkCmdCopyBuffer(cmd, staging.Buffer, g_Buffer.Buffer, 1, &copy);
                    });
        }

        VkDeviceAddress GetBufferAddess()
        {
            return g_Buffer.Address;
        }

    } // namespace MaterialAllocator
} // namespace MamontEngine
