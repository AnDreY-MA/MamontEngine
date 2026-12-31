#pragma once

namespace MamontEngine
{
    enum class EAssetType : uint8_t
    {
        None = 0,
        Model,
        Audio,
        Material,
        Texture,
        Script,
        Shader
    };
    
    [[nodiscard]] constexpr bool RequiresCooking(EAssetType type) noexcept
    {
        switch (type)
        {
            case EAssetType::Script:
                return false;

            default:
                return true;
        }
    }

    /*std::vector<std::string> GetExtensions(EAssetType type) noexcept
    {
        std::vector<std::string> outExtensions;
        return outExtensions;
    }*/
}