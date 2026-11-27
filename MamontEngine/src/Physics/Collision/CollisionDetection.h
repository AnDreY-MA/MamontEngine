#pragma once 

#include "Physics/Collision/Manifold.h"

namespace MamontEngine
{
	namespace HeroPhysics
	{
        struct CollisionPair;

		enum class ECollisionFeature : uint8_t
		{
			FaceA, FaceB, EdgeEdge
		};

		struct CollisionData
		{
            float Penetration{FLT_MAX};
            glm::vec3 Normal{glm::vec3(0.f)};
            glm::vec3 Point{glm::vec3(0.f)};

			ECollisionFeature Feature{ECollisionFeature::FaceA};

			uint8_t AxisIndexA{0};
			uint8_t AxisIndexB{0};
		};

		//bool CheckCollision(const CollisionPair *inPair, std::vector<ContactManifold> &outResults);
        bool CheckCollision(const CollisionPair *inPair, CollisionData *collisionData);

		bool BuildCollisionManifold(Rigidbody *body1, Rigidbody *body2, CollisionData &collisionData, Manifold *manifold);
	}
}