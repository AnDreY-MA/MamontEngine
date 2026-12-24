#include "Engine.h"

#include "Core/Event/EventSystem.h"
#include "Core/JobSystem.h"
#include "Core/Log.h"
#include "Core/TimeStep.h"

#include "ECS/Entity.h"
#include "ECS/Components/TransformComponent.h"

#include "Utils/Profile.h"
#include "Utils/Reflection.h"

#include "tracy/public/TracyClient.cpp"

#include "Graphics/Resources/Materials/MaterialAllocator.h"
#include "Graphics/Resources/Textures/TextureManager.h"
#include "Graphics/Resources/Models/Model.h"
#include "Graphics/Devices/LogicalDevice.h"
#include "Graphics/Devices/PhysicalDevice.h"
#include "Graphics/Vulkan/Swapchain.h"
#include "Utils/Serialization.h"


#include "Audio/AudioSystem.h"
#include "Asset/AssetManager.h"
#include "Asset/AssetImporter.h"

namespace MamontEngine
{
    MEngine       *loadedEngine         = nullptr;

    MEngine       &MEngine::Get()
    {
        return *loadedEngine;
    }

    MEngine::MEngine() = default;
    MEngine::~MEngine() = default;

    const std::string RootDirectories = PROJECT_ROOT_DIR;

    static void InputMessagesCallback(void* event, void* userData)
    {
        auto *input = static_cast<InputSystem *>(userData);
        input->OnEvent(event);
    }

    void MEngine::Init()
    {
        assert(loadedEngine == nullptr);
        loadedEngine = this;

        m_Log        = std::make_unique<Log>();

        m_TimeStep = new TimeStep();

        m_Window = std::make_shared<WindowCore>();
        m_InputSystem = std::make_unique<InputSystem>();
        m_Window->RegisterMessagesCallbacks(InputMessagesCallback, m_InputSystem.get());

        m_ContextDevice = std::make_unique<VkContextDevice>(m_Window.get());

        JobSystem::Init();

        AssetManager::Get().Init(DEFAULT_ASSETS_DIRECTORY + "AssetRegistry.json");
        TextureManager::GetInstance().Init();

        m_Scene      = std::make_shared<Scene>();

        JobSystem::Context contextJobs;
        JobSystem::Execute(contextJobs, [](auto args) { 
            MaterialManager::Get().Init();
        });

        JobSystem::Execute(contextJobs, [this](auto args)
            {
                m_Renderer = std::make_unique<Renderer>(*m_ContextDevice.get(), m_Window);
                m_Renderer->InitSceneRenderer(m_Scene);
                InitImgui();

            });

        JobSystem::Execute(contextJobs,
                           [this](auto args) { 
                                m_PhysicsSystem = std::make_unique<HeroPhysics::PhysicsSystem>();
                           });
        
        JobSystem::Wait(contextJobs);

        m_ScriptSystem = std::make_unique<ScriptSystem>();

        m_AudioSystem = std::make_unique<AudioSystem>();

        m_IsInitialized = true;

        m_MainDeletionQueue.PushFunction([&]() { 
            m_ContextDevice->DestroyFrameData(); 
        });
    }

    void MEngine::Run()
    {
        PROFILE_SETTHREADNAME("Main Thread");

        

        while (!m_Window->IsRequestQuit())
        {
            m_TimeStep->Update();
            const auto deltaTime = static_cast<float>(m_TimeStep->GetSeconds());
            ImGuiIO   &io        = ImGui::GetIO();
            io.DeltaTime         = deltaTime;

            InputSystem::Get().NewFrame();

            m_Window->PollEvents();
            
            if (m_Window->IsMinimized())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                continue;
            }

            if (m_ContextDevice->IsResizeRequest())
            {
                m_Renderer->Resize(m_Window->Resize());
            }
            else
            {
                m_PhysicsSystem->Update(deltaTime);

                UpdateScene(deltaTime);

                m_Renderer->Render();
            }
        }
    }

    void MEngine::Cleanup()
    {
        if (m_IsInitialized)
        {
            VkDevice &device = LogicalDevice::GetDevice();
            vkDeviceWaitIdle(device);
            
            m_Window->UnregisterMessagesCallbacks(InputMessagesCallback);

            m_GuiLayer->Deactivate();
            m_GuiLayer.reset();

            ImGui_ImplVulkan_Shutdown();

            AssetManager::Get().Shutdown();

            m_Scene.reset();
            
            m_Renderer.reset();

            MaterialManager::Get().Shutdown();

            TextureManager::GetInstance().Shutdown();

            m_MainDeletionQueue.Flush();

            m_Window.reset();

            m_ContextDevice.reset();

            JobSystem::Shutdown();

            m_Log.reset();

            delete m_TimeStep;
        }

        loadedEngine = nullptr;
    }

    void MEngine::UpdateScene(float inDeltaTime)
    {
        PROFILE_FUNCTION();


        m_Renderer->UpdateSceneRenderer(inDeltaTime);

        m_Scene->Update(inDeltaTime);
    }

    void MEngine::InitImgui()
    {
        m_GuiLayer->Init();

        m_Renderer->InitImGuiRenderer(m_GuiLayer);

        //m_MainDeletionQueue.PushFunction([]() { ImGui_ImplVulkan_Shutdown(); });
    }

    void MEngine::PushGuiLayer(ImGuiLayer *inLayer)
    {
        m_GuiLayer = std::shared_ptr<ImGuiLayer>(inLayer);
    }

    void MEngine::ReloadShaders()
    {
        m_ContextDevice->GetCurrentFrame().FrameQueue.PushFunction([&]() {
                    m_Renderer->InitPipelines();
            });
    }

    AudioSystem &MEngine::GetAudioSystem() const
    {
        return *m_AudioSystem.get();
    }
} // namespace MamontEngine