#include "Graphics/Vulkan/Buffers/Buffer.h"
#include <cstring>
#include "Graphics/Vulkan/Allocator.h"
#include "Graphics/Vulkan/ImmediateContext.h"
#include "Graphics/Devices/LogicalDevice.h"


namespace MamontEngine
{
    AllocatedBuffer::~AllocatedBuffer()
    {
    }

    void AllocatedBuffer::Create(const size_t inAllocSize, const VkBufferUsageFlags inUsage, const VmaMemoryUsage inMemoryUsage)
    {
        const VkBufferCreateInfo bufferInfo = {
                .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 
                .pNext = nullptr, 
                .size = inAllocSize != 0 ? inAllocSize : 1, 
                .usage = inUsage
        };

        const VmaAllocationCreateInfo vmaAllocInfo = {
                .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT,
                .usage = inMemoryUsage,
        };
        VK_CHECK(vmaCreateBuffer(Allocator::GetAllocator(), &bufferInfo, &vmaAllocInfo, &Buffer, &Allocation, &Info));
        if (inUsage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
        {
            const VkBufferDeviceAddressInfo addressInfo{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = Buffer};
            Address = vkGetBufferDeviceAddress(LogicalDevice::GetDevice(), &addressInfo);
        }
    }

    void AllocatedBuffer::Destroy()
    {
        if (IsValid())
        {
            vmaDestroyBuffer(Allocator::GetAllocator(), Buffer, Allocation);
            Buffer     = VK_NULL_HANDLE;
            Allocation = VK_NULL_HANDLE;
            Info       = {};
        }
    }

    void AllocatedBuffer::Copy(const void *inSrc) const
    {
        memcpy(Info.pMappedData, inSrc, Info.size);
    }

    void AllocatedBuffer::Copy(const void *inSrc, size_t size, size_t offset) const
    {
        void *dst = static_cast<char *>(Info.pMappedData) + offset;
        memcpy(dst, inSrc, size);
    }

    void *AllocatedBuffer::GetMappedData() const
    {
        return Info.pMappedData;
    }

    AllocatedBuffer CreateStagingBuffer(const size_t inAllocationSize)
    {
        AllocatedBuffer newBuffer;
        newBuffer.Create(inAllocationSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
        return newBuffer;
    }

    void CopyDataToDynamicBuffer(AllocatedBuffer *targetBuffer, const void *inData, AllocatedBuffer *stagingBuffer, VkDeviceSize dstOffset)
    {
        bool isCustomStaging{false};
        if (stagingBuffer == nullptr)
        {
            isCustomStaging = true;
            *stagingBuffer = CreateStagingBuffer((size_t)targetBuffer->Info.size);
        }

        memcpy(stagingBuffer->Info.pMappedData, inData, targetBuffer->Info.size);

        ImmediateContext::ImmediateSubmit(
                [&](VkCommandBuffer cmd)
                {
                    const auto bufferBarrier1 = VkBufferMemoryBarrier2{
                            .sType         = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
                            .srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                            .srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT,
                            .dstStageMask  = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                            .dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
                            .buffer        = targetBuffer->Buffer,
                            .offset        = 0,
                            .size          = VK_WHOLE_SIZE,
                    };

                    const auto dependencyInfo = VkDependencyInfo{
                            .sType                    = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                            .bufferMemoryBarrierCount = 1,
                            .pBufferMemoryBarriers    = &bufferBarrier1,
                    };
                    vkCmdPipelineBarrier2(cmd, &dependencyInfo);

                    const VkBufferCopy copy = {.srcOffset = 0, .dstOffset = dstOffset, .size = targetBuffer->Info.size};

                    vkCmdCopyBuffer(cmd, stagingBuffer->Buffer, targetBuffer->Buffer, 1, &copy);

                    const auto bufferBarrier2 = VkBufferMemoryBarrier2{
                            .sType         = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
                            .srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT,
                            .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
                            .dstStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                            .dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT,
                            .buffer        = targetBuffer->Buffer,
                            .offset        = 0,
                            .size          = VK_WHOLE_SIZE,
                    };
                    const auto dependencyInfo2 = VkDependencyInfo{
                            .sType                    = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                            .bufferMemoryBarrierCount = 1,
                            .pBufferMemoryBarriers    = &bufferBarrier2,
                    };
                    vkCmdPipelineBarrier2(cmd, &dependencyInfo2);
                });

        if (isCustomStaging)
        {
            stagingBuffer->Destroy();
        }
    }
} // namespace MamontEngine

