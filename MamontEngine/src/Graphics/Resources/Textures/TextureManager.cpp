#include "Graphics/Resources/Textures/TextureManager.h"
#include <Graphics/Resources/Textures/Texture.h>
#include "Core/Engine.h"
#include "Graphics/Devices/LogicalDevice.h"

#include "Core/Log.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogTextureManager);

    void TextureManager::Init()
    {
        m_Textures.reserve(100);

        auto whiteTexture = std::shared_ptr<Texture>(CreateWhiteTexture());
        m_WhiteTextureIndex = AddTexture(whiteTexture);
    }
    
    void TextureManager::Shutdown()
    {
        m_Textures.clear();
    }

    uint32_t TextureManager::AddTexture(const std::shared_ptr<Texture> &inTexture)
    {
        std::lock_guard lock(m_TextureMutex);

        uint32_t textureId{0};

        if (!m_FreeSlots.empty())
        {
            textureId = m_FreeSlots.back();
            m_FreeSlots.pop_back();
            m_Textures[textureId] = inTexture;
        }
        else
        {
            textureId = static_cast<uint32_t>(m_Textures.size());
            m_Textures.push_back(inTexture);
        }

        auto& contextDevice = MEngine::Get().GetContextDevice();
        contextDevice.UpdateBindlessDescriptorSet(inTexture->GetDescriptorInfo(), textureId);
        inTexture->Register(textureId);

        ME_LOG(LogTextureManager, Info, "Textures size: {}", m_Textures.size());
        ME_LOG(LogTextureManager, Info, "Texture id given: {}", textureId);

        return textureId;
    }

    void TextureManager::RemoveTexture(uint32_t id)
    {
        std::shared_ptr<Texture> texture;

        {
            std::lock_guard lock(m_TextureMutex);

            if (id >= m_Textures.size() || !m_Textures[id])
                return;

            texture = std::move(m_Textures[id]);

            m_FreeSlots.push_back(id);
        }

        auto &contextDevice = MEngine::Get().GetContextDevice();

        contextDevice.Deletions.PushFunction([texture = std::move(texture)]() mutable { texture.reset(); });
    }
    
} // namespace MamontEngine
