#include <Graphics/Vulkan/Allocator.h>

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

namespace MamontEngine
{
namespace Allocator
{
    VmaAllocator g_memoryAllocator = VK_NULL_HANDLE;

    VmaAllocator GetAllocator()
    {
        return g_memoryAllocator;
    }

    void Init(const VmaAllocatorCreateInfo& create_info)
    {
        assert(g_memoryAllocator == VK_NULL_HANDLE);
   
        VK_CHECK(vmaCreateAllocator(&create_info, &g_memoryAllocator));
    }

    void Destroy()
    {
        assert(g_memoryAllocator != VK_NULL_HANDLE);
        VmaTotalStatistics stats;
        vmaCalculateStatistics(g_memoryAllocator, &stats);
        fmt::println("VmaAllocator: Total device memory leaked: {} bytes", stats.total.statistics.allocationBytes);
        vmaDestroyAllocator(g_memoryAllocator);
        g_memoryAllocator = VK_NULL_HANDLE;

    }

    void GetHeapBudgets(VmaBudget *outBudgetData)
    {
        vmaGetHeapBudgets(g_memoryAllocator, outBudgetData);
    }

    uint32_t GetHeapCount()
    {
        const VkPhysicalDeviceMemoryProperties *memoryProperties = nullptr;

        vmaGetMemoryProperties(g_memoryAllocator, &memoryProperties);

        return memoryProperties->memoryHeapCount;
    }
}
}