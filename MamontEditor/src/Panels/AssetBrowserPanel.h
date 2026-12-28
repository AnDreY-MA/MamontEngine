#pragma once

#include "EditorPanel.h"
#include "Asset/AssetType.h"
#include <filesystem>

namespace MamontEditor
{
	class AssetBrowserPanel final : public EditorPanel
	{
        using Path = std::filesystem::path;
    public:
        explicit AssetBrowserPanel();
        ~AssetBrowserPanel();

        virtual void GuiRender() override;

        void Refresh();

        const std::filesystem::path &GetCurrentDirectory() const
        {
            return m_CurrentDirectory;
        }
        std::optional<std::filesystem::path> GetSelectedAsset() const
        {
            return m_SelectedAsset;
        }
        std::optional<std::filesystem::path> GetSelectedDirectory() const
        {
            return m_SelectedDirectory;
        }

        void SetCurrentPath(std::string_view inPath);

        using AssetCallback = std::function<void(const std::filesystem::path&)>;

	private:
        struct Entry
        {
            std::filesystem::path Path;
            std::string Name;
            std::string FullName;
            std::string Extension;
            MamontEngine::EAssetType  Type;
            bool        IsDirectory{false};
        };

        void ScanDirectory(const Path &dir, std::vector<Entry> &out);
        void ScanCurrentDirectory();

        void DrawDirectoryTree(const Path &dir, bool isRoot);

        void NavigateTo(const Path &directory);
        void DrawEntryCard(const Entry &entry);
        void DrawContentArea();
        void DrawBreadcrumb();
        void DrawToolbar();

        void DeleteFile(const Path &path);

        bool PassesFilter(const Entry &entry) const;

        Path m_RootDirectory;
        Path m_CurrentDirectory;

        std::optional<Path> m_SelectedAsset;
        std::optional<Path> m_SelectedDirectory;

        std::vector<Entry> m_Entries;
        bool               m_Dirty{true};

        std::string m_SearchFilter;
        int         m_FilterType{-1};
        bool        m_ShowDirectories{true};
        float       m_ThumbnailSize{96.0f};

        AssetCallback m_OnAssetActivated;
	};
}