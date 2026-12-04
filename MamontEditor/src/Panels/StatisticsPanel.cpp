#include "StatisticsPanel.h"
#include "Core/Engine.h"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"

namespace MamontEditor
{
    StatisticsPanel::StatisticsPanel(const std::string &inName) : EditorPanel(inName)
    {

    }

    void StatisticsPanel::GuiRender()
    {
        if (OnBegin())
        {
            const ImGuiIO &io = ImGui::GetIO();
            const auto    &engine{MamontEngine::MEngine::Get()};

            const MamontEngine::RenderStats &stats = engine.GetStats();
            ImGui::Text("Framerate: %f ms", io.Framerate);
            ImGui::Text("RenderTime: %f ms", stats.RenderTime);

            ImGui::Separator();

            ImGui::Text("Draw mesh time: %f ms", stats.MeshDrawTime);
            ImGui::Text("Draw shadows: %f ms", stats.ShadowsDrawTime);
            ImGui::Text("Draw object count: %i", stats.DrawObjectCount);

            m_IsHovered = ImGui::IsWindowHovered();

            if (ImGui::BeginChild("Lighting"))
            {
                const auto &lightData = engine.GetSceneRenderer()->GetLightData();
                ImGui::Text("Directional Light: %d", lightData.HasDirectionLight);
                ImGui::Text("Point Light count: %i", lightData.PointLightingCount);
                ImGui::Text("Spot Light count: %i", lightData.SpotLightCount);
            }
            ImGui::EndChild();


            OnEnd();
        }
    }

    bool StatisticsPanel::IsHovered() const
    {
        return m_IsHovered;
    }
} // namespace MamontEditor
