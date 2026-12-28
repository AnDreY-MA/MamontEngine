#pragma once

#include "Graphics/Resources/Models/Model.h"
#include "ECS/Components/Component.h"
#include "Asset/AssetHandle.h"

namespace MamontEngine
{
	struct MeshComponent : public Component
	{
        AssetHandle<Model> Mesh;

    private:
        REFLECT();
	};
}