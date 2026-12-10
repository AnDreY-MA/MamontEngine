#pragma once

#include "Utils/VkDestriptor.h"
#include "Graphics/RenderData.h"
#include "Graphics/Vulkan/Buffers/Buffer.h"
#include "tracy/TracyVulkan.hpp"

namespace MamontEngine
{
    struct FuncFrameQueue
    {
    public:
        void PushFunction(std::function<void()> &&inFunction)
        {
            deletors.push_back(std::move(inFunction));
        }

        void Flush()
        {
            for (auto it = deletors.rbegin(); it != deletors.rend(); it++)
            {
                (*it)();
            }

            deletors.clear();
        }

    private:
        std::deque<std::function<void()>> deletors;
    };


    struct FrameData
    {
        VkSemaphore SwapchainSemaphore{VK_NULL_HANDLE};
        //VkSemaphore RenderSemaphore{VK_NULL_HANDLE};

        VkFence RenderFence{VK_NULL_HANDLE};

        VkCommandPool   CommandPool{VK_NULL_HANDLE};
        VkCommandBuffer MainCommandBuffer{VK_NULL_HANDLE};

        // Secondory 
        std::array<VkCommandPool, CASCADECOUNT>   CascadeShadowPools;
        std::array<VkCommandBuffer, CASCADECOUNT> CascadeShadowCmdBuffers;

        VkCommandPool PointShadowPool;
        VkCommandBuffer PointShadowCmdBuffer;

        VkCommandPool SpotShadowPool;
        VkCommandBuffer SpotShadowCmdBuffer;

        VkCommandPool   UIPool{VK_NULL_HANDLE};
        VkCommandBuffer UICommandBuffer{VK_NULL_HANDLE};
        VkCommandBuffer BackgroundBuffer{VK_NULL_HANDLE};

        FuncFrameQueue               FrameQueue;
        DescriptorAllocatorGrowable FrameDescriptors;
        VkDescriptorSet             GlobalDescriptor{VK_NULL_HANDLE};
        VkDescriptorSet             ViewportDescriptor{VK_NULL_HANDLE};
        
        AllocatedBuffer SceneDataBuffer;
        AllocatedBuffer LightDataBuffer;

        //AllocatedBuffer CascadeMatrixBuffer;

        TracyVkCtx TracyContext = nullptr;

    };
}