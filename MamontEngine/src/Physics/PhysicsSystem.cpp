#include "Physics/PhysicsSystem.h"
#include "Core/Log.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Components/NameComponent.h"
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

    float CalculateEffectiveMass(
            float invMass1, float invMass2, const glm::mat3 &invI1, const glm::mat3 &invI2, const glm::vec3 &r1, const glm::vec3 &r2, const glm::vec3 &axis)
    {
        const glm::vec3 r1xa = glm::cross(r1, axis);
        const glm::vec3 r2xa = glm::cross(r2, axis);

        return invMass1 + invMass2 + glm::dot(axis, glm::cross(invI1 * r1xa, r1)) + glm::dot(axis, glm::cross(invI2 * r2xa, r2));
    }

    static constexpr float M_EPSILON = 0.000001f;

    constexpr int   kVelocityIterations   = 12;
    constexpr float kRestitutionThreshold = 1.0f;
    constexpr float kStaticFrictionEps    = 1e-4f;
    constexpr float kMinDenominator       = 1e-10f;

    constexpr float kPositionPercent    = 0.2f;
    constexpr float kPositionSlop       = 0.005f;
    constexpr float kMaxPositionCorrect = 0.2f;

} // namespace

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogPhysicsSystem);

    namespace HeroPhysics
    {
        constexpr uint32_t MAX_SUBSTEPS = 3;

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

            if (m_IsPaused) return;

            m_AccumulateTime += inDeltaTime;
            for (uint32_t step = 0; (m_AccumulateTime + M_EPSILON >= s_UpdateTimestep) && step < MAX_SUBSTEPS; ++step)
            {
                std::vector<CollisionPair> pairs;
                //pairs.reserve(m_RigidbodyCount);

                m_Broadphase->FindCollisionPairs(m_Rigidbodies, pairs, m_RigidbodyCount);

                Narrowphase(pairs);

                ResolveContacts();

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

            //body->m_AngularVelocity *= body->m_AngularFactor;

            const float linierDamping{0.01f};
            const float angularDamping{0.01f};

            body->m_LinearVelocity *= std::exp(-linierDamping * deltaTime);
            body->m_AngularVelocity *= std::exp(-angularDamping * deltaTime);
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
            m_ManifoldsCount = 0;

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

                if (m_ManifoldsCount > MAX_MANIFOLDS)
                {
                    ME_LOG(LogPhysicsSystem, Warning, "Max manifold count is reached");
                    break;
                }

                Manifold &manifold = m_Manifolds[m_ManifoldsCount];
                manifold.Init(body1, body2);

                if (BuildCollisionManifold(body1, body2, collisionData, &manifold))
                {
                    manifold.DebugDraw();
                    m_ManifoldsCount++;
                }
            }
        }

        void PhysicsSystem::ResolveContacts()
        {
            if (m_ManifoldsCount ==0)
                return;

            for (int iter = 0; iter < kVelocityIterations; ++iter)
            {
                for (uint32_t i = 0; i < m_ManifoldsCount; ++i)
                {
                    auto &manifold = m_Manifolds[i];
                    auto *body1    = manifold.GetBody1();
                    auto *body2    = manifold.GetBody2();
                    if (!body1 || !body2)
                        continue;

                    for (const auto &contact : manifold.GetContacts())
                    {
                        ResolveContactVelocity(body1, body2, contact);
                    }
                }

            }

            for (uint32_t i = 0; i < m_ManifoldsCount; ++i)
            {
                auto &manifold = m_Manifolds[i];
                auto *body1    = manifold.GetBody1();
                auto *body2    = manifold.GetBody2();
                if (!body1 || !body2)
                    continue;

                for (const auto &contact : manifold.GetContacts())
                {
                    ResolveContactPosition(body1, body2, contact);
                }
            }

        }

        void PhysicsSystem::ResolveContact(Rigidbody *body1, Rigidbody *body2, const ContactPoint &inContactPoint)
        {   
            const glm::vec3 velocity1 = body1->GetLinearVelocity() + glm::cross(body1->GetAngularVelocity(), inContactPoint.RelativePos1);
            const glm::vec3 velocity2 = body2->GetLinearVelocity() + glm::cross(body2->GetAngularVelocity(), inContactPoint.RelativePos2);

            const glm::vec3 relativeVelocity{velocity2 - velocity1};

            const float velocityAlongNormal{glm::dot(relativeVelocity, inContactPoint.Normal)};

            if (velocityAlongNormal > 0.f)
            {
                ME_LOG(LogPhysicsSystem, Warning, "velocityAlongNormal > 0.f");
                return;
            }
            const float inverseMass1 = body1->GetInverseMass();
            const float inverseMass2 = body2->GetInverseMass();

            const glm::mat3 inverseInertia1 = body1->GetInverseInertiaWorld();

            const glm::mat3 inverseInertia2 = body2->GetInverseInertiaWorld();

            const glm::vec3 r1CrossNormal{glm::cross(inContactPoint.RelativePos1, inContactPoint.Normal)};
            const glm::vec3 r2CrossNormal{glm::cross(inContactPoint.RelativePos2, inContactPoint.Normal)};

            const float angularTerm1{glm::dot(inContactPoint.Normal, glm::cross(inverseInertia1 * r1CrossNormal, inContactPoint.RelativePos1))};
            const float angularTerm2{glm::dot(inContactPoint.Normal, glm::cross(inverseInertia2 * r2CrossNormal, inContactPoint.RelativePos2))};

            const float denominator = inverseMass1 + inverseMass2 + angularTerm1 + angularTerm2;
            if (denominator <= glm::epsilon<float>())
            {
                ME_LOG(LogPhysicsSystem, Warning, "denominator <= glm::epsilon<float>()");
                return;
            }
            const float totalMass{body1->GetInverseMass() + body2->GetInverseMass()};

            if (totalMass == 0.f)
            {
                ME_LOG(LogPhysicsSystem, Warning, "totalMass == 0.f");
                return;
            }
            const float restitution = std::min(body1->GetRestitution(), body2->GetRestitution());

            constexpr float kRestitutionThreshold = 1.0f; // м/с
            const float     effectiveRestitution  = (std::abs(velocityAlongNormal) < kRestitutionThreshold) ? 0.0f : restitution;

            const float impulseMagnitude = -(1.f + effectiveRestitution) * velocityAlongNormal / denominator;

            const glm::vec3 impulse = inContactPoint.Normal * impulseMagnitude;

            body1->AddImpulse(-impulse, inContactPoint.RelativePos1);
            body2->AddImpulse(impulse, inContactPoint.RelativePos2);

            const float percent{0.1f};
            const float slop = 0.01f;
            const float      depth{std::fmaxf(inContactPoint.Penetration - slop, 0.0f)};
            const float      scalar     = depth / totalMass;
            const glm::vec3 correction = inContactPoint.Normal * scalar * percent;

            if (body1->IsDynamic())
            {
                body1->m_Position -= correction * body1->GetInverseMass();
            }
            if (body2->IsDynamic())
            {
                body2->m_Position += correction * body2->GetInverseMass();
            }
        }

        void PhysicsSystem::ResolveContactVelocity(Rigidbody *body1, Rigidbody *body2, const ContactPoint &inContactPoint)
        {
            const float inverseMass1 = body1->GetInverseMass();
            const float inverseMass2 = body2->GetInverseMass();
            const float invMass      = inverseMass1 + inverseMass2;

            if (invMass < kMinDenominator)
                return;

            const glm::vec3 &relativePos1 = inContactPoint.RelativePos1;
            const glm::vec3 &relativePos2 = inContactPoint.RelativePos2;
            const glm::vec3 normal       = inContactPoint.Normal;

            const glm::vec3 velocity1 = body1->GetLinearVelocity() + glm::cross(body1->GetAngularVelocity(), relativePos1);
            const glm::vec3 velocity2 = body2->GetLinearVelocity() + glm::cross(body2->GetAngularVelocity(), relativePos2);

            const glm::vec3 relativeVelocity = velocity2 - velocity1;

            const float velocityNormal = glm::dot(relativeVelocity, normal);
            if (velocityNormal > 0.f)
                return;

            const float restitution = (std::abs(velocityNormal) < kRestitutionThreshold) ? 0.f : std::min(body1->GetRestitution(), body2->GetRestitution());

            const glm::mat3 invInertia1 = body1->GetInverseInertiaWorld();
            const glm::mat3 invInertia2 = body2->GetInverseInertiaWorld();

            const float kn = CalculateEffectiveMass(inverseMass1, inverseMass2, invInertia1, invInertia2, relativePos1, relativePos2, normal);
            if (kn < kMinDenominator)
                return;

            const float normalizeImpulse = -(1.f + restitution) * velocityNormal / kn;
            const glm::vec3 jn               = normal * normalizeImpulse;

            body1->AddImpulse(-jn, relativePos1);
            body2->AddImpulse(jn, relativePos2);

            /*const glm::vec3 v1f     = body1->GetLinearVelocity() + glm::cross(body1->GetAngularVelocity(), relativePos1);
            const glm::vec3 v2f     = body2->GetLinearVelocity() + glm::cross(body2->GetAngularVelocity(), relativePos2);
            const glm::vec3 relVelF = v2f - v1f;

            const glm::vec3 tangentVel   = relVelF - glm::dot(relVelF, normal) * normal;
            const float     tangentSpeed = glm::length(tangentVel);

            if (tangentSpeed < kStaticFrictionEps)
                return; 

            const glm::vec3 t = tangentVel / tangentSpeed;

            const float kt = CalculateEffectiveMass(inverseMass1, inverseMass2, invInertia1, invInertia2, relativePos1, relativePos2, t);
            if (kt < kMinDenominator)
                return;

            float jt = -tangentSpeed / kt;

            const float mu    = std::sqrt(body1->GetFriction() * body2->GetFriction());
            const float maxJt = mu * normalizeImpulse;
            jt                = glm::clamp(jt, -maxJt, maxJt);

            const glm::vec3 Jt = t * jt;
            body1->AddImpulse(-Jt, relativePos1);
            body2->AddImpulse(Jt, relativePos2);*/

        }
        void PhysicsSystem::ResolveContactPosition(Rigidbody *body1, Rigidbody *body2, const ContactPoint &inContactPoint)
        {
            const float invMass1   = body1->GetInverseMass();
            const float invMass2   = body2->GetInverseMass();
            const float invMassSum = invMass1 + invMass2;

            if (invMassSum < kMinDenominator)
                return;

            const float penetration = inContactPoint.Penetration - kPositionSlop;
            if (penetration <= 0.f)
                return;

            const float clampedPenetration = std::min(penetration, kMaxPositionCorrect);
            const float scalar             = kPositionPercent * clampedPenetration / invMassSum;

            const glm::vec3 correction = inContactPoint.Normal * scalar;

            if (body1->IsDynamic())
                body1->SetPosition(body1->GetPosition() - correction * invMass1);

            if (body2->IsDynamic())
                body2->SetPosition(body2->GetPosition() + correction * invMass2);
        }

        void PhysicsSystem::SetPause(bool inValue)
        {
            if (!inValue)
            {
                for (uint32_t i = 0; i < m_RigidbodyCount; ++i)
                {
                    auto &body = m_Rigidbodies[i];
                    body->UpdateMassProperties();
                }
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