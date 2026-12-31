#include "ViewportPanel.h"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "Core/Engine.h"
#include "Core/ContextDevice.h"
#include <Graphics/Devices/LogicalDevice.h>
#include <ImGuizmo.h>
#include "Editor.h"
#include <ECS/Components/TransformComponent.h>
#include <ECS/Components/Hierarchy.h>

namespace MamontEditor
{
    ViewportPanel::ViewportPanel(const std::string &inName) 
        : EditorPanel(inName)
    {

    }

    ViewportPanel::~ViewportPanel()
    {
        ImGui_ImplVulkan_RemoveTexture(m_DrawImage);
    }

    void ViewportPanel::GuiRender()
    {
        using namespace MamontEngine;

        if (m_DrawImage == VK_NULL_HANDLE)
        {
            return;
        }

        static ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
        static ImGuizmo::MODE      mode      = ImGuizmo::WORLD;

        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar;

        auto &ContextDevice = MamontEngine::MEngine::Get().GetContextDevice();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        if (OnBegin(flags))
        {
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

            const ImVec2 viewportPos  = ImGui::GetCursorScreenPos();
            const ImVec2 viewportSize = ImGui::GetMainViewport()->Size;
            ImGui::Image((ImTextureID)m_DrawImage, viewportSize);

            if (auto entitySelected = Editor::Get()->GetSelectedEntity(); entitySelected)
            {
                ImGuizmo::SetOrthographic(false);

                ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
                ImGuizmo::SetRect(viewportPos.x, viewportPos.y, viewportSize.x, viewportSize.y);

                const auto& scene = Editor::Get()->GetSceneContext();

                const auto &camera   = MEngine::Get().GetCameraSystem().GetActiveCamera(*scene);
                const auto &registry = scene->GetRegistry();

                const glm::mat4 camerView        = camera.GetViewMatrix();
                glm::mat4       cameraProjection = camera.GetProjection();
                cameraProjection[1][1] *= -1.f;

                auto &transformComponent = entitySelected.GetComponent<TransformComponent>();

                float delta[16];

                glm::mat4 worldMatrix = transformComponent.Matrix();

                if (ImGuizmo::Manipulate(glm::value_ptr(camerView), glm::value_ptr(cameraProjection), operation, mode, glm::value_ptr(worldMatrix), nullptr))
                {
                    glm::mat4 localMatrix = worldMatrix;

                    if (const auto *hierarchy = registry.try_get<Hierarchy>(entitySelected); hierarchy && hierarchy->HasParent())
                    {
                        const auto *parentTransform = registry.try_get<TransformComponent>(hierarchy->Parent);

                        if (parentTransform)
                        {
                            localMatrix = glm::inverse(parentTransform->Matrix()) * worldMatrix;
                        }
                    }

                    transformComponent.SetMatrix(localMatrix);
                }
            }

        }

        ImGui::PopStyleVar(2);
        OnEnd();
    }
    
    bool ViewportPanel::IsHovered() const
    {
        return ImGui::IsWindowHovered();
    }

    void ViewportPanel::Resize()
    {
        auto &contextDevice = MamontEngine::MEngine::Get().GetContextDevice();
        m_DrawImage = ImGui_ImplVulkan_AddTexture(contextDevice.ImGuiSceneSampler, contextDevice.MultiSampleTexture.ResolveTexture.ImageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
}