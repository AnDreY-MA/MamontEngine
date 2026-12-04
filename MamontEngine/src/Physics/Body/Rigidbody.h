#pragma once

#include "Core/UID.h"
#include "Utils/MetaReflection.h"

namespace MamontEngine
{
    namespace HeroPhysics
    {
        enum class EMotionType
        {
            Static = 0,
            Dynamic,
            Kinematic
        };
        // REFLECT_ENUM(EMotionType)

        class CollisionShape;

        class Rigidbody final : public NonCopyable
        {
            REFLECT()

        public:
            Rigidbody();
            ~Rigidbody() = default;

            inline UID GetID() const
            {
                return m_Id;
            }

            inline const glm::vec3 &GetPosition() const
            {
                return m_Position;
            }
            inline const glm::quat &GetRotation() const
            {
                return m_Rotation;
            }

            inline glm::mat4 GetWorldTransform() const
            {
                return glm::translate(m_Position) * glm::mat4(m_Rotation);
            }

            inline const glm::vec3 &GetLinearVelocity() const
            {
                return m_LinearVelocity;
            }
            inline const glm::vec3 &GetAngularVelocity() const
            {
                return m_AngularVelocity;
            }

            inline const glm::vec3 &GetTorque() const
            {
                return m_Torque;
            }

            inline const glm::mat3 &GetInverseInertia() const
            {
                return m_InverseInertia;
            }

            glm::mat3 GetInverseInertiaWorld() const;

            inline float GetMass() const
            {
                return m_Mass;
            }

            inline float GetInverseMass() const
            {
                return m_InverseMass;
            }

            inline float GetAngularFactor() const
            {
                return m_AngularFactor;
            }

            inline float GetRestitution() const
            {
                return m_Restitution;
            }

            inline float GetFriction() const
            {
                return m_Friction;
            }

            inline const CollisionShape* GetShape() const
            {
                return m_Shape.get();
            }

            void SetMotionType(EMotionType inType)
            {
                if (m_MotionType == inType)
                    return;

                m_MotionType = inType;
                UpdateMassProperties();
            }

            void SetCollisionShape(const std::shared_ptr<CollisionShape> &inShape);

            inline void SetPosition(const glm::vec3 &inValue)
            {
                m_Position = inValue;
            }

            inline void SetRotation(const glm::quat &inValue)
            {
                m_Rotation = inValue;
            }

            inline void SetLinearVelocity(const glm::vec3 &inValue)
            {
                m_LinearVelocity = inValue;
            }

            inline void SetAngularVelocity(const glm::vec3 &inValue)
            {
                m_AngularVelocity = inValue;
            }

            inline void SetMass(float inMass)
            {
                m_Mass = glm::clamp(inMass, 0.1f, inMass);
                UpdateMassProperties();
            }

            inline void AddForce(const glm::vec3& force)
            {
                if (!IsDynamic())
                    return;
                
                m_Force += force;
                m_Sleep = false;
            }
            inline void AddTorque(const glm::vec3& torque)
            {
                if (!IsDynamic())
                    return;
                
                m_Torque += torque;
                m_Sleep = false;
            }

            inline void AddImpulse(const glm::vec3 &impulse, const glm::vec3 &relativePosition)
            {
                if (!IsDynamic())
                    return;

                m_LinearVelocity += impulse * GetInverseMass();
                m_AngularVelocity += GetInverseInertiaWorld() * glm::cross(relativePosition, impulse);
            }

            inline void AddAngularImpulse(const glm::vec3& impulse)
            {
                if (!IsDynamic())
                    return;
                
                m_AngularVelocity += GetInverseInertiaWorld() * impulse;
            }

            inline bool IsStatic() const
            {
                return m_MotionType == EMotionType::Static;
            }

            inline bool IsKinematic() const
            {
                return m_MotionType == EMotionType::Kinematic;
            }

            inline bool IsDynamic() const
            {
                return m_MotionType == EMotionType::Dynamic;
            }

            inline bool IsSleep() const
            {
                return m_Sleep;
            }

        private:
            void UpdateMassProperties();

        private:
            std::shared_ptr<CollisionShape> m_Shape;

            glm::vec3 m_Position{glm::vec3(0.f)};
            glm::quat m_Rotation{glm::quat(1.0f, 0.f, 0.f, 0.f)};

            EMotionType m_MotionType{EMotionType::Dynamic};

            glm::vec3 m_LinearVelocity{glm::vec3(0.f)};
            glm::vec3 m_AngularVelocity{glm::vec3(0.f)};

            glm::vec3 m_Force{glm::vec3(0.f)};
            glm::vec3 m_Torque{glm::vec3(0.f)};

            glm::mat3 m_InverseInertia{glm::mat3(1.f)};

            float m_Mass{1.f};
            float m_InverseMass{1.f};

            float m_Friction{0.5f};

            float m_AngularFactor{1.f};

            float m_LinearDamping{0.1f};
            float m_AngularDamping{0.1f};

            float m_Restitution{0.0f};
            float m_GravityScale{1.0f};
            bool  m_Sleep{false};

            UID m_Id;

            friend class PhysicsSystem;
        };
    } // namespace HeroPhysics
} // namespace MamontEngine
