#pragma once

#include "Core/UID.h"

namespace MamontEngine
{
    class Texture;

	class TextureManager
	{
    public:
		static TextureManager& GetInstance()
		{
            static TextureManager instance;
            return instance;
		}

		void Init();
        void Shutdown();

		uint32_t AddTexture(std::shared_ptr<Texture> &inTexture);
        void     RemoveTexture();

		std::weak_ptr<Texture> GetTexture(uint32_t id) const
        {
            return m_Textures[id];
        }

		inline uint32_t GetWhiteTexture() const { return m_WhiteTextureIndex; }
		
		inline VkSampler& GetDefaultSampler()
        {
            return m_DefaultSampler;
        }

	private:
        std::vector<std::shared_ptr<Texture>> m_Textures;

		VkSampler m_DefaultSampler{VK_NULL_HANDLE};

		uint32_t m_WhiteTextureIndex{0};

	};
}