#include "Physics/PhysicsSystem.h"
#include "Core/Log.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Components/TagComponent.h"
#include "Physics/Body/Rigidbody.h"
#include "Physics/Collision/CollisionShape.h"
#include "Physics/Collision/Broadphase/BruteForceBroadphase.h"
#include "Physics/Collision/CollisionDetection.h"
#include "Utils/Profile.h"
#include "Math/Transform.h"
#include "Utils/Reflection.h"

#include "Graphics/DebugRenderer.h"

#include <glm/gtx/string_cast.hpp>

namespace
{
    glm::quat QuatMulVec3(const glm::quat &quat, const glm::vec3 vector)
    {
        glm::quat result{};

        result.w = -(quat.x * vector.x) - (quat.y * vector.y) - (quat.z * vector.z);

        result.x = (quat.w * vector.x) + (vector.y * quat.z) - (vector.z * quat.y);
        result.y = (quat.w * vector.y) + (vector.z * quat.x) - (vector.x * quat.z);
        result.z = (quat.w * vector.z) + (vector.x * quat.y) - (vector.y * quat.x);

        return result;
    }

    static constexpr float M_EPSILON = 0.000001f;
} // namespace

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogPhysicsSystem);

    namespace HeroPhysics
    {
        constexpr uint32_t MAX_SUBSTEPS = 5;

        PhysicsSystem::PhysicsSystem(const PhysicsSettings &settings) 
            : m_Gravity(settings.Gravity), m_MaxBodiesCount(settings.MaxBodyCount)
        {
            m_Rigidbodies.resize(m_MaxBodiesCount);
            //m_BodiesFreeList.reserve(m_MaxBodiesCount);

            m_Broadphase = std::make_unique<BruteForceBroadphase>();

            s_UpdateTimestep = 1.0f / 60.0f;
        }

        PhysicsSystem::~PhysicsSystem()
        {
            m_Rigidbodies.clear();

            for (auto *&body : m_Rigidbodies)
            {
                delete body;
            }
        }

        void PhysicsSystem::Update(const float inDeltaTime)
        {
            PROFILE_FUNCTION();
            //DebugRenderer::DrawPoint(glm::vec3(1.f), 1.1f);


            if (m_IsPaused) return;

            m_AccumulateTime += inDeltaTime;
            for (uint32_t step = 0; (m_AccumulateTime + M_EPSILON >= s_UpdateTimestep) && step < MAX_SUBSTEPS; ++step)
            {
                std::vector<CollisionPair> pairs;
                //pairs.reserve(m_RigidbodyCount);

                m_Broadphase->FindCollisionPairs(m_Rigidbodies, pairs, m_RigidbodyCount);

                Narrowphase(pairs);

                UpdateRigidbodies(s_UpdateTimestep);

                m_AccumulateTime -= s_UpdateTimestep;
            }

            for (uint32_t bodyIndex = 0; bodyIndex < m_RigidbodyCount; bodyIndex++)
            {
                auto &body = m_Rigidbodies[bodyIndex];
                if (!body)
                    continue;

                body->m_Force  = glm::vec3(0.f);
                body->m_Torque = glm::vec3(0.f);
            }

            if (m_AccumulateTime + M_EPSILON >= s_UpdateTimestep)
            {
                m_AccumulateTime = std::fmod(m_AccumulateTime, s_UpdateTimestep);
            }
        }

        void PhysicsSystem::UpdateRigidbodies(float inDeltaTime)
        {
            PROFILE_FUNCTION();

            for (uint32_t bodyIndex = 0; bodyIndex < m_RigidbodyCount; bodyIndex++)
            {
                auto &body = m_Rigidbodies[bodyIndex];
                if (!body)
                    continue;
                if (!body->IsStatic())
                {
                    IntegrateVelocity(body, inDeltaTime);
                }
            }

            for (uint32_t bodyIndex = 0; bodyIndex < m_RigidbodyCount; bodyIndex++)
            {
                auto &body = m_Rigidbodies[bodyIndex];
                if (!body)
                    continue;

                if (!body->IsStatic())
                {
                    IntegratePosition(body, inDeltaTime);
                }
            }

            
        }

        void PhysicsSystem::IntegrateVelocity(Rigidbody *body, const float deltaTime)
        {
            const glm::vec3 acceleration{m_Gravity * body->m_GravityScale + body->m_Force * body->GetInverseMass()};
            body->m_LinearVelocity += acceleration * deltaTime;

            const glm::mat3 inverseInertia = body->GetInverseInertiaWorld();

            const glm::vec3 angularAcceleration = inverseInertia * body->m_Torque;
            body->m_AngularVelocity += angularAcceleration * deltaTime;

            body->m_AngularVelocity *= body->m_AngularFactor;

            const float linierDamping{0.01f};
            const float angularDamping{0.01f};

            body->m_LinearVelocity *= (1.0f - linierDamping);
            body->m_AngularVelocity *= (1.0f - angularDamping);
        }

        void PhysicsSystem::IntegratePosition(Rigidbody *body, const float deltaTime)
        {
            body->m_Position += body->m_LinearVelocity * deltaTime;

            const float angularSpeed{glm::length(body->m_AngularVelocity)};
            if (angularSpeed > M_EPSILON)
            {
                const float angle{angularSpeed * deltaTime};
                const glm::vec3 axis{body->m_AngularVelocity / angularSpeed};

                const glm::quat deltaRotation{glm::angleAxis(angle, axis)};

                body->m_Rotation = glm::normalize(deltaRotation * body->m_Rotation);
            }
        }

        void PhysicsSystem::Narrowphase(std::span<CollisionPair> inPair)
        {
            for (auto& pair : inPair)
            {
                auto body1 = pair.Object1;
                auto body2 = pair.Object2;

                if (!body1 || !body2)
                    continue;

                CollisionData collisionData{};
                if (!CheckCollision(&pair, &collisionData))
                {
                    ME_LOG(LogPhysicsSystem, Warning, "Check collision false");
                    continue;
                }
                else
                {
                    ME_LOG(LogPhysicsSystem, Info, "Check collision return true");
                    ME_LOG(LogPhysicsSystem, Info, "Collision data: penetration: {}, normal: {}", collisionData.Penetration, glm::to_string(collisionData.Normal));
                }

                if (m_ManifoldsCount > MAX_MANIFOLDS)
                {
                    ME_LOG(LogPhysicsSystem, Warning, "Max manifold count is reached");
                    break;
                }

                Manifold &manifold = m_Manifolds[m_ManifoldsCount];
                manifold.Init(body1, body2);

                if (BuildCollisionManifold(body1, body2, collisionData, &manifold))
                {
                    ResolveContacts(pair, &collisionData);

                    continue;
                }


                m_ManifoldsCount++;
            }
        }

        void PhysicsSystem::ResolveContacts(const CollisionPair &inPair, const CollisionData *inCollisionData)
        {
            const auto     &body1{inPair.Object1};
            const auto     &body2{inPair.Object2};
            const glm::vec3 relativeVelocity = body2->GetLinearVelocity() - body1->GetLinearVelocity();

            const float velocityAlongNormal{glm::dot(relativeVelocity, inCollisionData->Normal)};
            if (velocityAlongNormal > 0)
                return;

            const float restitution = std::min(body1->GetRestitution(), body2->GetRestitution());

            float scalarImpulse = -(1.0f + restitution) * velocityAlongNormal;
            scalarImpulse /= body1->GetInverseMass() + body2->GetInverseMass();

            const glm::vec3 impulse = inCollisionData->Normal * scalarImpulse;

            if (!body1->IsKinematic() || !body1->IsStatic())
            {
                body1->m_LinearVelocity -= impulse * body1->GetInverseMass();
            }
            if (!body2->IsKinematic() || !body2->IsStatic())
            {
                body2->m_LinearVelocity += impulse * body2->GetInverseMass();
            }

            const float percent{0.02f};
            const float slop = 0.01f;

            const glm::vec3 correction = std::max(inCollisionData->Penetration - slop, 0.0f) * percent * inCollisionData->Normal /
                                         (body1->GetInverseMass() + body2->GetInverseMass());

            if (!body1->IsKinematic() || !body1->IsStatic())
            {
                body1->m_Position -= correction * body1->GetInverseMass();
            }
            if (!body2->IsKinematic() || !body2->IsStatic())
            {
                body2->m_Position += correction * body2->GetInverseMass();
            }
        }

        void PhysicsSystem::SetPause(bool inValue)
        {
            for (uint32_t i = 0; i < m_RigidbodyCount; ++i)
            {
                auto &body = m_Rigidbodies[i];
                body->UpdateMassProperties();
            }

            m_IsPaused = inValue;
        }

        Rigidbody *PhysicsSystem::CreateBody()
        {
            if (m_BodiesFreeList.size() > 0)
            {
                Rigidbody *body = m_BodiesFreeList.back();
                m_BodiesFreeList.pop_back();
                Log::Info("Create body from freelist");
                return body;
            }

            if (m_RigidbodyCount < m_MaxBodiesCount)
            {
                Rigidbody *&body = m_Rigidbodies[m_RigidbodyCount];
                body             = new Rigidbody();
                ++m_RigidbodyCount;
                Log::Info("Create body: {}", (uint64_t)body->GetID());
                return body;
            }

            return nullptr;
        }

        void PhysicsSystem::DestroyBody(Rigidbody *body)
        {
            if (body)
            {
                Log::Info("Destroy Body");
                m_BodiesFreeList.push_back(body);
            }
        }

    } // namespace HeroPhysics
} // namespace MamontEngine
