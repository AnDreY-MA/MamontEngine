#include "AssetBrowserPanel.h"
#include "imgui/plugins/L2DFileDialog.h"

#include "EditorUtils/IconsMaterialsDesign.h"
#include "Core/Log.h"

#include <ImGuiFileDialog.h>
#include "Asset/AssetManager.h"

namespace fs = std::filesystem;

namespace
{
    std::string ToLower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    MamontEngine::EAssetType ExtensionToType(const std::string &extension)
    {
        using namespace MamontEngine;

        if (extension == ".mmesh")
            return EAssetType::Model;
        if (extension == ".mtex" || extension == ".png" || extension == ".jpg")
            return EAssetType::Texture;
        if (extension == ".mmat")
            return EAssetType::Material;
        if (extension == ".lua")
            return EAssetType::Script;
        if (extension == ".glsl" || extension == ".frag" || extension == ".vert")
            return EAssetType::Shader;
        if (extension == ".msound")
            return EAssetType::Audio;

        return EAssetType::None; 
    }

    const char *TypeToString(MamontEngine::EAssetType type)
    {
        using namespace MamontEngine;

        switch (type)
        {
            case EAssetType::Model:
                return "Model";
            case EAssetType::Texture:
                return "Texture";
            case EAssetType::Material:
                return "Material";
            case EAssetType::Script:
                return "Script";
            case EAssetType::Shader:
                return "Shader";
            case EAssetType::Audio:
                return "Audio";
            default:
                return "File";
        }
    }
}

namespace MamontEditor
{
    using namespace MamontEngine;

    static constexpr EAssetType allTypes[] = {EAssetType::Model,
                                   EAssetType::Texture,
                                   EAssetType::Material,
                                   EAssetType::Audio,
                                   EAssetType::Script,
                                   EAssetType::Shader,
                                   EAssetType::Texture /*, EAssetType::Scene*/};
     

    AssetBrowserPanel::AssetBrowserPanel()
        : EditorPanel("Asset Browser"), m_RootDirectory(DEFAULT_ASSETS_DIRECTORY), m_CurrentDirectory(DEFAULT_ASSETS_DIRECTORY)
    {
    }

    AssetBrowserPanel::~AssetBrowserPanel()
    {
    }

    void AssetBrowserPanel::GuiRender()
    {
        if (!OnBegin())
            return;

        if (m_Dirty)
        {
            ScanCurrentDirectory();
        }

        ImGui::BeginChild("##tree", ImVec2(240.f, 0.f), ImGuiChildFlags_Borders);
        DrawDirectoryTree(m_RootDirectory, true);
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("##right", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
        {
            DrawToolbar();
            DrawBreadcrumb();
            DrawContentArea();
        }
        ImGui::EndChild();
        OnEnd();

        if (ImGuiFileDialog::Instance()->display("ChooseFileKey"))
        {
            if (ImGuiFileDialog::Instance()->isOk())
            {
                const std::string fileName = ImGuiFileDialog::Instance()->getFilePathName();
                const std::string filePath = ImGuiFileDialog::Instance()->getCurrentPath();
                AssetManager::Get().ImportAsset(fileName);
            }
            ImGuiFileDialog::Instance()->close();
        }
    }

    void AssetBrowserPanel::Refresh()
    {
        m_Dirty = true;
    }

    void AssetBrowserPanel::SetCurrentPath(std::string_view inPath)
    {
        
    }

    void AssetBrowserPanel::ScanDirectory(const Path &dir, std::vector<Entry> &out)
    {
        out.clear();

        std::error_code error;

        for (const auto& de : fs::directory_iterator(dir, error))
        {
            if (error)
                break;

            Entry entry{
                    .Path        = de.path(),
                    .FullName = de.path().filename().string(),
                    .IsDirectory = de.is_directory(error),
            };

            if (entry.IsDirectory)
            {
                entry.Name = entry.FullName;
                entry.Type = MamontEngine::EAssetType::None;
            }
            else
            {
                entry.Extension = ToLower(de.path().extension().string());
                entry.Name      = de.path().stem().string();
                entry.Type      = ExtensionToType(entry.Extension);
            }
            out.push_back(std::move(entry));
        }

        std::sort(out.begin(),
                  out.end(),
                  [](const Entry &a, const Entry &b)
                  {
                      if (a.IsDirectory != b.IsDirectory)
                          return a.IsDirectory;
                      return ToLower(a.FullName) < ToLower(b.FullName);
            });
    }

    void AssetBrowserPanel::ScanCurrentDirectory()
    {
        std::error_code error;
        if (!fs::is_directory(m_CurrentDirectory, error))
            return;
        ScanDirectory(m_CurrentDirectory, m_Entries);
        m_Dirty = false;
    }

    void AssetBrowserPanel::DrawDirectoryTree(const Path &dir, bool isRoot)
    {
        std::error_code error;

        std::vector<fs::path> subDirs;
        for (const auto& de : fs::directory_iterator(dir, error))
        {
            if (error)
                break;
            if (de.is_directory(error))
            {
                subDirs.push_back(de.path());
            }
        }

        std::sort(subDirs.begin(), subDirs.end());

        const bool isSelected = m_CurrentDirectory == dir;
        const std::string name       = dir.filename().string();
        const std::string label      = name + "###dir_" + dir.generic_string();

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (isSelected)
            flags |= ImGuiTreeNodeFlags_Selected;
        if (isRoot)
            flags |= ImGuiTreeNodeFlags_DefaultOpen;
        if (subDirs.empty())
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

        const bool isOpen = ImGui::TreeNodeEx(label.c_str(), flags);

        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        {
            NavigateTo(dir);
        }

        if (isOpen && !subDirs.empty())
        {
            for (const auto& sub : subDirs)
            {
                DrawDirectoryTree(sub, false);
            }
            ImGui::TreePop();
        }

    }
    
    void AssetBrowserPanel::NavigateTo(const Path &directory)
    {
        std::error_code error;
        if (fs::is_directory(directory, error))
        {
            m_CurrentDirectory = directory;
            m_SelectedAsset.reset();
            m_Dirty = true;
        }
    }

    void AssetBrowserPanel::DrawToolbar()
    {
        const float availForSearch = std::clamp(ImGui::GetContentRegionAvail().x - 320.0f, 80.0f, 220.0f);
        ImGui::SetNextItemWidth(availForSearch);
        //ImGui::InputTextWithHint("##search", "Search...", &m_SearchFilter);

        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);

        const char *filterLabel = (m_FilterType < 0) ? "All Types" : TypeToString(static_cast<EAssetType>(m_FilterType));
        if (ImGui::BeginCombo("##typefilter", filterLabel))
        {
            if (ImGui::Selectable("All Types", m_FilterType == -1))
                m_FilterType = -1;

            for (EAssetType t : allTypes)
            {
                const int i = static_cast<int>(t);
                if (ImGui::Selectable(TypeToString(t), m_FilterType == i))
                    m_FilterType = i;
            }
            ImGui::EndCombo();
        }

        ImGui::SameLine();
        if (ImGui::Button("Refresh"))
            Refresh();

        ImGui::SameLine();
        ImGui::Checkbox("Folders", &m_ShowDirectories);

        ImGui::SameLine();
        if (ImGui::Button("Import"))
        {
            IGFD::FileDialogConfig config;
            config.path = m_RootDirectory.generic_string();
            config.flags = ImGuiFileDialogFlags_Modal;
            ImGuiFileDialog::Instance()->openDialog("ChooseFileKey", "Choose a File", ".*", config);
        }

    }

    void AssetBrowserPanel::DeleteFile(const Path &path)
    {
        fs::remove(path);
        Refresh();
    }

    void AssetBrowserPanel::DrawBreadcrumb()
    {
        std::error_code ec;
        const fs::path  rel = fs::relative(m_CurrentDirectory, m_RootDirectory, ec);
        std::string     txt = m_RootDirectory.filename().string();
        if (!rel.empty() && rel != ".")
            txt += " / " + rel.generic_string();
        ImGui::TextUnformatted(txt.c_str());
    }

    void AssetBrowserPanel::DrawContentArea()
    {
        ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);

        const float labelHeight = ImGui::GetTextLineHeightWithSpacing() * 1.f;
        const float cardWidth   = m_ThumbnailSize;
        const float cardHeight  = m_ThumbnailSize + labelHeight;

        const float availWidth = ImGui::GetContentRegionAvail().x;
        const float spacing    = ImGui::GetStyle().ItemSpacing.x;
        const int   columns    = std::max(1, static_cast<int>((availWidth + spacing) / (cardWidth + spacing)));

        int col = 0;
        for (const Entry &entry : m_Entries)
        {
            if (!PassesFilter(entry))
                continue;

            ImGui::PushID(entry.Path.string().c_str());
            DrawEntryCard(entry);
            ImGui::PopID();

            if (++col < columns)
                ImGui::SameLine();
            else
                col = 0;
        }

        ImGui::EndChild();
    }


    void AssetBrowserPanel::DrawEntryCard(const Entry &entry)
    {
        const float  labelHeight = ImGui::GetTextLineHeightWithSpacing() * 1.f;
        const ImVec2 cardSize(m_ThumbnailSize, m_ThumbnailSize + labelHeight);
        const ImVec2 pos = ImGui::GetCursorScreenPos();

        ImDrawList *dl = ImGui::GetWindowDrawList();

        const bool selected =
                entry.IsDirectory ? (m_SelectedDirectory && *m_SelectedDirectory == entry.Path) : (m_SelectedAsset && *m_SelectedAsset == entry.Path);

        const ImU32 bgColor     = selected ? IM_COL32(58, 104, 148, 220) : IM_COL32(38, 38, 38, 180);
        const ImU32 borderColor = selected ? IM_COL32(120, 180, 255, 255) : IM_COL32(70, 70, 70, 200);

        dl->AddRectFilled(pos, ImVec2(pos.x + cardSize.x, pos.y + cardSize.y), bgColor, 4.0f);
        dl->AddRect(pos, ImVec2(pos.x + cardSize.x, pos.y + cardSize.y), borderColor, 4.0f);

        // Thumbnail area
        const float  pad = 6.0f;
        const ImVec2 tMin(pos.x + pad, pos.y + pad);
        const ImVec2 tMax(pos.x + m_ThumbnailSize - pad, pos.y + m_ThumbnailSize - pad);

        ImU32 thumbColor;
        if (entry.IsDirectory)
            thumbColor = IM_COL32(210, 180, 70, 255);
        else
        {
            switch (entry.Type)
            {
                case EAssetType::Model:
                    thumbColor = IM_COL32(70, 140, 210, 255);
                    break;
                case EAssetType::Texture:
                    thumbColor = IM_COL32(210, 90, 90, 255);
                    break;
                case EAssetType::Material:
                    thumbColor = IM_COL32(140, 200, 70, 255);
                    break;
/*                case EAssetType::Scene:
                    thumbColor = IM_COL32(210, 150, 70, 255);
                    break;*/
                default:
                    thumbColor = IM_COL32(90, 90, 90, 255);
                    break;
            }
        }
        dl->AddRectFilled(tMin, tMax, thumbColor, 3.0f);

        const char  *typeLabel = entry.IsDirectory ? "DIR" : TypeToString(entry.Type);
        const ImVec2 textSize  = ImGui::CalcTextSize(typeLabel);
        dl->AddText(ImVec2(tMin.x + (tMax.x - tMin.x - textSize.x) * 0.5f, tMin.y + (tMax.y - tMin.y - textSize.y) * 0.5f), IM_COL32(0, 0, 0, 255), typeLabel);

        std::string displayName  = entry.Name;
        const float maxNameWidth = cardSize.x - pad * 2.0f;
        if (ImGui::CalcTextSize(displayName.c_str()).x > maxNameWidth)
        {
            const std::string suffix = "...";
            while (!displayName.empty() && ImGui::CalcTextSize((displayName + suffix).c_str()).x > maxNameWidth)
            {
                displayName.pop_back();
            }
            displayName += suffix;
        }
        dl->AddText(ImVec2(pos.x + pad, pos.y + m_ThumbnailSize + 2.0f), IM_COL32(220, 220, 220, 255), displayName.c_str());

        ImGui::InvisibleButton("##card", cardSize);

        if (ImGui::IsItemClicked())
        {
            if (entry.IsDirectory)
            {
                m_SelectedDirectory = entry.Path;
                m_SelectedAsset.reset();
            }
            else
            {
                m_SelectedAsset = entry.Path;
                m_SelectedDirectory.reset();
            }

            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                if (entry.IsDirectory)
                    NavigateTo(entry.Path);
                else if (m_OnAssetActivated)
                    m_OnAssetActivated(entry.Path);
            }
        }

        // Drag-drop
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
        {
            const std::string pathStr = entry.Path.string();
            ImGui::SetDragDropPayload("ASSET_PATH", pathStr.c_str(), pathStr.size() + 1);
            ImGui::TextUnformatted(entry.FullName.c_str());
            ImGui::EndDragDropSource();
        }

        // Context menu
        if (ImGui::BeginPopupContextItem())
        {
            ImGui::TextDisabled("%s", entry.FullName.c_str());
            ImGui::Separator();
            if (ImGui::MenuItem("Delete"))
            {
                DeleteFile(entry.Path);
            }

            if (ImGui::MenuItem(entry.IsDirectory ? "Open" : "Activate"))
            {
                if (entry.IsDirectory)
                    NavigateTo(entry.Path);
                else if (m_OnAssetActivated)
                    m_OnAssetActivated(entry.Path);
            }
            if (ImGui::MenuItem("Copy Path"))
                ImGui::SetClipboardText(entry.Path.string().c_str());
            ImGui::EndPopup();
        }
    }

    bool AssetBrowserPanel::PassesFilter(const Entry &entry) const
    {
        if (!m_SearchFilter.empty())
        {
            const std::string needle = ToLower(m_SearchFilter);
            const std::string hay    = ToLower(entry.FullName);
            if (hay.find(needle) == std::string::npos)
                return false;
        }

        if (entry.IsDirectory)
            return m_ShowDirectories;

        if (m_FilterType >= 0 && static_cast<int>(entry.Type) != m_FilterType)
            return false;

        return true;
    }
}