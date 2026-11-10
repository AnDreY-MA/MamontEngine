#include "Editor.h"

#include <ECS/Components/TransformComponent.h>
#include <Panels/LogPanel.h>
#include "Core/ContextDevice.h"
#include "Core/Engine.h"
#include "ECS/Entity.h"
#include "EditorUtils/EditorUtils.h"
#include "EditorUtils/IconsMaterialsDesign.h"
#include "Fonts/MaterialDesign.h"
#include "ImGuizmo.h"
#include "Panels/SceneSettingsPanel.h"
#include "Panels/ViewportPanel.h"
#include "imgui.h"
#include "Utils/Reflection.h"
#include <Panels/FileBrowserPanel.h>
#include <entt/tools/davey.hpp>
#include "Core/Log.h"
#include <glm/gtx/string_cast.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/euler_angles.hpp>

namespace
{
    class PanelRegestry
    {
    public:
        using CreateFn = void(*)();
        struct Entry
        {
            std::string_view Name;
            std::uint32_t    ID;

            CreateFn Create;
        };

    private:
        std::vector<Entry> m_Panels;

    public:
        static PanelRegestry& Instance()
        {
            static PanelRegestry inst;
            return inst;
        }

        template<typename T>
        void Register()
        {
            const auto id   = static_cast<uint32_t>(typeid(T).hash_code());
            const auto name = typeid(T).name();
            for (const auto &p : m_Panels)
            {
                if (p.ID == id)
                    return;
            }

            m_Panels.push_back({name, id, []() 
                { return MamontEditor::Editor::Get()->AddPanel<T>(); }
                });
        }

        std::span<Entry> GetEntries()
        {
            return m_Panels;
        }
    };
}

#define REGISTERPANEL(TYPE) PanelRegestry::Instance().Register<TYPE>();

namespace MamontEditor
{
    const std::string DEFAULT_LAYOUT_FILE = "DefaultPanelLayout.ini";
    const std::string panelsIni           = DEFAULT_ASSETS_DIRECTORY + DEFAULT_LAYOUT_FILE;

    Editor        *Editor::s_Instance = nullptr;

    Editor::Editor()
    {
        s_Instance = this;
    }

    Editor::~Editor()
    {
        ImGui::SaveIniSettingsToDisk(panelsIni.c_str());

        s_Instance = nullptr;
        m_Panels.clear();
    }

    Editor *Editor::Get()
    {
        return s_Instance;
    }

    void Editor::Init()
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

        io.Fonts->AddFontDefault();
        static const ImWchar icons_ranges[] = {(ImWchar)ICON_PLAY, 0};
        ImFontConfig         icons_config;
        icons_config.MergeMode        = true;
        icons_config.PixelSnapH       = true;
        icons_config.GlyphMinAdvanceX = 13.0f;

        //ImGui::LoadIniSettingsFromDisk(panelsIni.c_str());

        fmt::println("Editor init");

        m_Panels.reserve(5);
        AddPanel<SceneHierarchyPanel>();
        AddPanel<InspectorPanel>();
        AddPanel<StatisticsPanel>();
        AddPanel<LogPanel>();
        AddPanel<FileBrowserPanel>();
        //AddPanel<ViewportPanel>();
        REGISTERPANEL(SceneHierarchyPanel);
        REGISTERPANEL(InspectorPanel);
        REGISTERPANEL(StatisticsPanel);
        REGISTERPANEL(LogPanel);
        REGISTERPANEL(FileBrowserPanel);
        REGISTERPANEL(SceneSettingsPanel);

        AddIconFont();

        GetPanel<FileBrowserPanel>()->SetCurrentPath(DEFAULT_ASSETS_DIRECTORY);
    }

    void Editor::Deactivate()
    {
        m_Panels.clear();
        ImGui_ImplVulkan_RemoveTexture(m_DrawImage);

    }

    void Editor::Resize()
    {

    }

    void Editor::Begin()
    {
        ImGui_ImplVulkan_NewFrame();

        ImGui_ImplSDL3_NewFrame();

        if (m_DrawImage == VK_NULL_HANDLE)
        {
            auto &contextDevice = MamontEngine::MEngine().Get().GetContextDevice();
            m_DrawImage = ImGui_ImplVulkan_AddTexture(
                    contextDevice.ImGuiSceneSampler, contextDevice.DrawImage.ImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }

        ImGui::NewFrame();
        ImGui::DockSpaceOverViewport(ImGui::GetID("MyDockSpace"), ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
        ImGuizmo::BeginFrame();

    }

    void Editor::End()
    {
        const ImGuiIO &io = ImGui::GetIO();

        ImGui::Render();
        //ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);

        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
        {
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
        }
    }

    void Editor::ImGuiRender()
    {
        PROFILE_ZONE("Editor render");

        Begin();

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            bool panelHovered = false;
            for (const auto &[id, panel] : m_Panels)
            {
                if (panel->IsHovered())
                {
                    panelHovered = true;
                    break;
                }
            }
            if (!panelHovered)
            {
                const ImVec2 mousePos = ImGui::GetMousePos();
                //PickObject(mousePos);
            }
        }

        DrawMainPanel();

        DrawViewport();

        std::vector<uint32_t> idPanelsDelete;
        
        for (auto &[hash, panel] : m_Panels)
        {
            if (!panel->IsOpened())
            {
                idPanelsDelete.push_back(hash);
                continue;

            }

            panel->GuiRender();
        }

        for (const auto& id : idPanelsDelete)
        {
            m_Panels.erase(id);
        }

        //auto &registry = GetSceneContext()->GetRegistry();
        //entt::davey(registry);

        End();
    }
    
    void Editor::DrawMainPanel()
    {
        if (ImGui::BeginMainMenuBar())
        {
            if (ImGui::BeginMenu("File"))
            {
                if (ImGui::MenuItem("Save", "Ctrl+S"))
                {
                    GetSceneContext()->Save();
                }

                if (ImGui::MenuItem("Load"))
                {
                    GetSceneContext()->Load();
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Panels"))
            {
                for (auto &panel : PanelRegestry::Instance().GetEntries())
                {
                    const bool  isExist = m_Panels.contains(panel.ID);
                    if (isExist)
                        continue;

                    std::string panelNameRaw{panel.Name};
                    panelNameRaw.erase(0, 20);
                    if (ImGui::MenuItem(panelNameRaw.c_str()))
                    {
                        panel.Create();
                    }
                }

                ImGui::EndMenu();
            }

            ImGui::SameLine((ImGui::GetWindowContentRegionMax().x * 0.5f) - (1.5f * (ImGui::GetFontSize() + ImGui::GetStyle().ItemSpacing.x)));

            auto &scene = GetSceneContext();

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.2f, 0.7f, 0.0f));

            if (ImGui::Button(ICON_PLAY))
            {
                GetSceneContext()->StartScene();
            }

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Play");
            }

            ImGui::SameLine();

            if (scene && scene->IsSimulated())
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 0.f, 0.0f, .5f));
            }
            if (ImGui::Button(ICON_STOP))
            {
                GetSceneContext()->StopScene();
            }

            if (scene && scene->IsSimulated())
            {
                ImGui::PopStyleColor();
            }

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Stop");
            }

            ImGui::PopStyleColor();

            ImGui::EndMainMenuBar();
        }

    }

    void Editor::DrawViewport()
    {
        using namespace MamontEngine;

        if (m_DrawImage == VK_NULL_HANDLE)
        {
            auto &contextDevice = MEngine::Get().GetContextDevice();
            m_DrawImage =
                    ImGui_ImplVulkan_AddTexture(contextDevice.ImGuiSceneSampler, contextDevice.DrawImage.ImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        static ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
        static ImGuizmo::MODE      mode      = ImGuizmo::WORLD;

        
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
        {
            if (ImGui::IsKeyPressed(ImGuiKey_Q))
            {
                operation = ImGuizmo::TRANSLATE;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_W))
            {
                operation = ImGuizmo::ROTATE;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_E))
            {
                operation = ImGuizmo::SCALE;
            }
        }
        
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoScrollbar);

        const ImVec2 viewportPos  = ImGui::GetCursorScreenPos();
        const ImVec2 viewportSize = ImGui::GetMainViewport()->Size;
        ImGui::Image((ImTextureID)m_DrawImage, viewportSize);
        
        if (auto selectedEntity = GetPanel<SceneHierarchyPanel>()->GetSelectedEntity(); selectedEntity)
        {
            ImGuizmo::SetOrthographic(false);

            ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
            ImGuizmo::SetRect(viewportPos.x, viewportPos.y, viewportSize.x, viewportSize.y);
            
            const auto camera = MEngine::Get().GetSceneRenderer()->GetCamera();
            auto      &registry = MEngine::Get().GetScene()->GetRegistry();

            const glm::mat4 camerView       = camera->GetViewMatrix();
            glm::mat4 cameraProjection = camera->GetProjection();
            cameraProjection[1][1] *= -1.f;

            auto &transformComponent = selectedEntity.GetComponent<TransformComponent>();

            float delta[16];

            auto transformMatrix = transformComponent.Matrix();

            if (ImGuizmo::Manipulate(glm::value_ptr(camerView), glm::value_ptr(cameraProjection), operation, mode, glm::value_ptr(transformMatrix), delta))
            {
                registry.patch<TransformComponent>(selectedEntity, [transformMatrix](TransformComponent &transform) { 
                    transform.SetMatrix(transformMatrix);
                    transform.SetDirty(true); 
                });
            }
            
        }

        ImGui::End();
        ImGui::PopStyleVar();
    }

    void Editor::PickObject(const ImVec2 &inMousePostion)
    {
        using namespace MamontEngine;

       /* const uint64_t pickID = MEngine::Get().TryPickObject({inMousePostion.x, inMousePostion.y});

        auto &Scene = GetSceneContext();
        if (pickID != 0)
        {
            GetPanel<SceneHierarchyPanel>()->SelectEntity(Scene->GetEntity(pickID));
        }*/
    }

    template <typename T>
    void Editor::AddPanel()
    {
        m_Panels.emplace(typeid(T).hash_code(), std::make_unique<T>());
    }

    void Editor::AddIconFont()
    {
        ImGuiIO &io = ImGui::GetIO();

        constexpr ImWchar icons_ranges[] = {ICON_MIN_MDI, ICON_MAX_MDI, 0};
        ImFontConfig      icons_config;
        icons_config.MergeMode     = true;
        icons_config.PixelSnapH    = true;
        icons_config.GlyphOffset.y = 1.0f;
        icons_config.OversampleH = icons_config.OversampleV = 1;
        icons_config.GlyphMinAdvanceX                       = 4.0f;
        icons_config.SizePixels                             = 12.0f;

        constexpr float fontSize{16.f};

        io.Fonts->AddFontFromMemoryCompressedTTF(MaterialDesign_compressed_data, MaterialDesign_compressed_size, fontSize, &icons_config, icons_ranges);
    }
} // namespace MamontEditor
