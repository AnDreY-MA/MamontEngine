#pragma once
#include "ShaderCompiler.h"

namespace MamontEngine
{
	class ShaderModule
	{
    public:
        ShaderModule() = default;
        ShaderModule(VkDevice device, std::string_view path, EShaderStage stage);
        ~ShaderModule();

        inline bool IsValid() const{ return m_Module != VK_NULL_HANDLE; }

        inline VkShaderModule GetModule() const { return m_Module; }

	private:
        VkShaderModule m_Module{VK_NULL_HANDLE};
        VkDevice       m_Device;
	};
}