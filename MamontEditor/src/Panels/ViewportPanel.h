#pragma once

#include "EditorPanel.h"

namespace MamontEditor
{
    class ViewportPanel final : public EditorPanel
    {
    public:
        explicit ViewportPanel(const std::string &inName = "Viewport");

        ~ViewportPanel();

        virtual void GuiRender() override;

        virtual bool IsHovered() const override;

        void Resize();

    private:
        VkDescriptorSet m_DrawImage{VK_NULL_HANDLE};
    };
} // namespace MamontEditor
