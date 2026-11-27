#pragma once

#include "Component.h"
#include "Physics/Collision/BoxCollision.h"

namespace MamontEngine
{
	struct BoxCollisionComponent : public Component
	{
        REFLECT()
    public:
        BoxCollisionComponent()
        {
            Box = std::make_shared<HeroPhysics::BoxCollision>();
		}

        std::shared_ptr<HeroPhysics::BoxCollision> Box;

    private:
        friend class cereal::access;

        template <class Archive>
        void serialize(Archive &ar)
        {
            ar(Box);
        }
	};
}