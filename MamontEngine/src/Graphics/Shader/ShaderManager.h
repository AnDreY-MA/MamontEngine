#pragma once

#include "ShaderModule.h"
#include <mutex>

namespace MamontEngine
{
	class ShaderManager
    {
    public:
        using Callback = std::function<void(const ShaderModule&)>;

        static ShaderManager& Get()
        {
            static ShaderManager instance;
            return instance;
        }

        void LoadAsync(std::string_view inPath, Callback callback);

        std::optional<ShaderModule> GetModule(std::string_view key)
        {
            std::lock_guard lock(m_Mutex);
            if (!m_Shaders.contains(key.data()))
            {
                return std::nullopt;
            }
            auto &shader = m_Shaders[key.data()];
            return shader;
        }

    private:
        std::unordered_map<std::string, ShaderModule> m_Shaders;

        std::mutex m_Mutex;
    };
}