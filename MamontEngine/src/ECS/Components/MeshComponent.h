#pragma once

#include "Graphics/Resources/Models/Model.h"
#include "ECS/Components/Component.h"

namespace MamontEngine
{
	struct MeshComponent : public Component
	{
        explicit MeshComponent()
        {
            //Mesh = std::make_shared<Model>();
        }
        MeshComponent(const MeshComponent &) = default;

        explicit MeshComponent(const std::shared_ptr<Model> &inMesh) : Mesh(inMesh)
        {
            Dirty = true;
        }

        ~MeshComponent() = default;

        std::shared_ptr<Model> Mesh;

        bool Dirty{false};

    private:
        friend class cereal::access;

       

        REFLECT();
	};
}