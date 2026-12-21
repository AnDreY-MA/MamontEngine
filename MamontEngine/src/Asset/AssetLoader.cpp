#include "Asset/AssetLoader.h"
#include "Graphics/Resources/Models/Model.h"
#include "Graphics/Resources/Textures/Texture.h"

namespace MamontEngine
{
    template <typename T>
    T *Load(std::string_view inPath)
    {
        return nullptr;
    }

    template <typename >
    Texture *Load(std::string_view inPath)
    {
        //CreateTextureFromGltf();
        return nullptr;
    }
}