#pragma once

#include <ECS/SceneRenderer.h>
#include "Camera.h"
#include "ContextDevice.h"
#include "FrameData.h"
#include "Graphics/ImGuiRenderer.h"
#include "Graphics/Renderer.h"
#include "Graphics/Resources/Materials/MaterialManager.h"
#include "ImGuiLayer.h"
#include "InputSystem.h"
#include "Physics/PhysicsSystem.h"
#include "Scripting/ScriptSystem.h"
#include "Window.h"
#include "CameraSystem.h"

namespace MamontEngine
{
    class Scene;
    class TimeStep;
    class AudioSystem;
    class Log;

    struct FrameStats
    {
        double FrameTime{0.0};
        double UpdateTime{0.0};

        double FPS{0.0};
    };

    class MEngine
    {
    public:
        MEngine();
        ~MEngine();
        void Init();
        void Run();
        void Cleanup();

        static MEngine &Get();

        const TracyVkCtx &GetTracyContext() const
        {
            return m_ContextDevice->GetCurrentFrame().TracyContext;
        }

        VkContextDevice &GetContextDevice()
        {
            return *m_ContextDevice;
        }
        const VkContextDevice &GetContextDevice() const
        {
            return *m_ContextDevice;
        }

        const RenderStats &GetStats() const
        {
            return m_Renderer->GetStats();
        }

        const MemoryStats &GetGPUMemoryStats() const
        {
            return m_Renderer->GetGPUMemoryStats();
        }

        std::shared_ptr<Scene> &GetScene()
        {
            return m_Scene;
        }

        std::shared_ptr<SceneRenderer> &GetSceneRenderer() const
        {
            return m_Renderer->GetSceneRenderer();
        }

        void ReloadShaders();

        const WindowCore *GetMainWindow() const
        {
            return m_Window.get();
        }

        inline HeroPhysics::PhysicsSystem *GetPhysicsSytem() const
        {
            return m_PhysicsSystem.get();
        }

        inline ScriptSystem *GetScriptSystem() const
        {
            return m_ScriptSystem.get();
        }

        AudioSystem &GetAudioSystem() const;

        void PushGuiLayer(ImGuiLayer *inLayer);

        struct Stats
        {
            double FrameTime{0.0};
            double FPS{0.f};
        };

        inline const Stats &GetEngineStats() const
        {
            return m_Stats;
        }

        inline CameraSystem &GetCameraSystem()
        {
            return m_CameraSystem;
        }

        inline const CameraSystem &GetCameraSystem() const
        {
            return m_CameraSystem;
        }

    private:
        void InitImgui();
        void UpdateScene(float inDeltaTime);

    private:
        bool m_IsInitialized{false};
        bool m_StopRendering{false};
        bool m_IsResizeRequested{false};
        bool m_IsFreezeRendering{false};

        std::shared_ptr<WindowCore> m_Window;

        CameraSystem m_CameraSystem;

        std::unique_ptr<Renderer>     m_Renderer;
        std::shared_ptr<ImGuiLayer>   m_GuiLayer;
        std::unique_ptr<Log>          m_Log;
        std::unique_ptr<ScriptSystem> m_ScriptSystem;
        std::unique_ptr<InputSystem>  m_InputSystem;

        std::unique_ptr<AudioSystem> m_AudioSystem;

        std::unique_ptr<HeroPhysics::PhysicsSystem> m_PhysicsSystem;

        std::unique_ptr<VkContextDevice> m_ContextDevice;

        FuncFrameQueue m_MainDeletionQueue;

        std::shared_ptr<Scene> m_Scene;

        std::chrono::microseconds m_DeltaTime{0};
        uint64_t                  m_LastFrameTime{0};

        Stats m_Stats;

        TimeStep *m_TimeStep;
    };
} // namespace MamontEngine
