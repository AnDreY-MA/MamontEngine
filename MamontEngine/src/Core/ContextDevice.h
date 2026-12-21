#pragma once

#include "Core/FrameData.h"

#include "Graphics/Resources/Textures/Texture.h"
#include "Graphics/RenderData.h"
#include "Graphics/Devices/PhysicalDevice.h"
#include "Graphics/Resources/Models/Mesh.h"
#include "Graphics/Vulkan/Swapchain.h"

#include "Utils/Profile.h"

namespace MamontEngine
{
    class WindowCore;
    struct AllocatedImage;

    struct VkContextDevice
    {
        explicit VkContextDevice(WindowCore *inWindow);

        ~VkContextDevice();

        bool BeginFrame();
        
        bool EndFrame(VkCommandBuffer cmd);

        void DestroyFrameData();

        void ResizeSwapchain(const VkExtent2D &inNewExtent);

        void BindBindlessDescriptorSet(VkCommandBuffer cmd, VkPipelineLayout layout);

        void UpdateBindlessDescriptorSet(const VkDescriptorImageInfo inImageInfo, uint32_t id);

        FrameData       &GetCurrentFrame();
        const FrameData &GetCurrentFrame() const;

        inline FrameData &GetFrameAt(const size_t inIndex)
        {
            return m_Frames.at(inIndex);
        }

        void IncrementFrameNumber();

        inline size_t GetFrame() const
        {
            return m_FrameNumber;
        }

        VkQueue GetGraphicsQueue() const
        {
            return m_GraphicsQueue;
        }

        uint32_t GetGraphicsQueueFamily() const
        {
            return m_GraphicsQueueFamily;
        }

        VkInstance GetInstance() const
        {
            return Instance;
        }

        inline bool IsResizeRequest() const
        {
            return m_IsResizeRequested;
        }

        std::vector<VkSemaphore> RenderCompleteSemaphores{};

        Texture DrawImage;
        Texture DepthImage;

        Texture IdTexture;

        Texture CascadeDepthImage;
        std::array<Texture, MAX_POINT_LIGHT> PointLightShadowMaps;
        std::vector<VkImageView>             PointShadowMapImageViews;
        std::array<Texture, MAX_SPOT_LIGHT>  SpotShadowImages;

        MSwapchain Swapchain;

        VkSemaphore TimelineSemaphore{VK_NULL_HANDLE};
        uint64_t    TimelineSemaphoreValue{0};
        uint64_t    GraphicsFinished{0};
        uint64_t    AllFinished{0};

        DescriptorAllocatorGrowable GlobalDescriptorAllocator;

        VkDescriptorSetLayout GPUSceneDataDescriptorLayout{VK_NULL_HANDLE};

        VkSampler ImGuiSceneSampler{VK_NULL_HANDLE};

        VkDescriptorPool BindlessDescriptorPool{VK_NULL_HANDLE};
        VkDescriptorSetLayout BindlessDescriptorLayout{VK_NULL_HANDLE};
        VkDescriptorSet  BindlessDescritporSet{VK_NULL_HANDLE};

        struct MultiSampleTarget
        {
            Texture ResolveTexture;

            VkSampleCountFlagBits Samples{VK_SAMPLE_COUNT_4_BIT};

        } MultiSampleTexture;

        VkQueryPool QueryPool{VK_NULL_HANDLE};

        FuncFrameQueue Deletions;

        void            InitDescriptors();

        void CreatePrefilteredCubeTexture(VkDeviceAddress vertexAddress, std::function<void(VkCommandBuffer cmd)> &&inDrawSkyboxFunc);

    private:
#pragma region Initialize functions
        void InitSwapchain(const VkExtent2D &inWindowExtent);

        void InitImage();
        void InitShadowImages();

        void InitCommands();

        void InitSyncStructeres();

        void InitSceneBuffers();

        void InitTracyContext();

        void InitBindlessDescriptor();
#pragma endregion

#pragma region Destroy functions
        void DestroyImages();
        void DestroyShadowImages();

        void DestroyCommands();

        void DestroySyncStructeres();

        void DestroyDescriptors();
        void DestroyBindlessDescriptor();

        void DestroySceneBuffers();
#pragma endregion

        VkFormat GetSupportedDepthFormat(bool checkSamplingSupport);

    private:
        std::array<FrameData, FRAME_OVERLAP> m_Frames{};
        size_t                               m_FrameNumber{0};
        uint64_t                             m_AbsoluteFrame{0};

        VkInstance               Instance{VK_NULL_HANDLE};
        VkDebugUtilsMessengerEXT DebugMessenger{VK_NULL_HANDLE};
        VkSurfaceKHR             Surface{VK_NULL_HANDLE};

        VkQueue  m_GraphicsQueue{VK_NULL_HANDLE};
        uint32_t m_GraphicsQueueFamily{0};
        std::unique_ptr<Texture> m_BRDFUTTexture;
        std::unique_ptr<Texture> m_PrefilteredCubeTexture;
        std::unique_ptr<Texture> m_IrradianceTexture;
        std::unique_ptr<Texture> m_SkyboxTexture;

        bool m_IsResizeRequested{true};

        struct TracyInfo
        {
            VkCommandPool                                      CommandPool{VK_NULL_HANDLE};
            VkCommandBuffer                                    CommandBuffer{VK_NULL_HANDLE};
            PFN_vkGetPhysicalDeviceCalibrateableTimeDomainsEXT GetPhysicalDeviceCalibrateableTimeDomainsEXT = nullptr;
            PFN_vkGetCalibratedTimestampsEXT                   GetCalibratedTimestampsEXT                   = nullptr;
        } m_TracyInfo;
    };
} // namespace MamontEngine
