#pragma once

#include "Core/UID.h"
#include <mutex>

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

		uint32_t AddTexture(const std::shared_ptr<Texture> &inTexture);
        void     RemoveTexture(uint32_t id);

		std::weak_ptr<Texture> GetTexture(uint32_t id) const
        {
            std::lock_guard lock(m_TextureMutex);
            if (id >= m_Textures.size())
                return {};

            return m_Textures[id];
        }

		inline uint32_t GetWhiteTexture() const { return m_WhiteTextureIndex; }

		inline size_t GetSize() const noexcept
        {
            return m_Textures.size();
        }
		
	private:
        std::vector<std::shared_ptr<Texture>> m_Textures;

        std::vector<uint32_t> m_FreeSlots;

		mutable std::mutex m_TextureMutex;

		uint32_t m_WhiteTextureIndex{0};
	};
}