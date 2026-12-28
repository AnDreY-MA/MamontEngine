#include "MeshComponent.h"
#include "Utils/Reflection.h"
#include "Asset/AssetManager.h"

namespace MamontEngine
{
    IMPLEMENT_REFLECT_COMPONENT(MeshComponent, "Mesh Component")
    {
        meta.data<&MeshComponent::Mesh, entt::as_ref_t>("Model"_hs).custom<EAssetType>(EAssetType::Model);
    }
    FINISH_REFLECT()

}