#include "Physics/Body/Rigidbody.h"
#include "Physics/Collision/CollisionShape.h"
#include "Utils/Reflection.h"

namespace MamontEngine
{
namespace HeroPhysics
{
    REFLECT_ENUM(MamontEngine::HeroPhysics::EMotionType)

    IMPLEMENT_REFLECT_ENUM(MamontEngine::HeroPhysics::EMotionType)
    {
        meta.data<MamontEngine::HeroPhysics::EMotionType::Static>("Static"_hs, "Static");
        meta.data<MamontEngine::HeroPhysics::EMotionType::Dynamic>("Dynamic"_hs, "Dynamic");
    }
    FINISH_REFLECT()

    IMPLEMENT_REFLECT_OBJECT(Rigidbody)
    {
        meta.data<&Rigidbody::m_Mass>("Mass");
        meta.data<&Rigidbody::m_GravityScale>("Gravity Scale");
        meta.data<&Rigidbody::m_Sleep>("Sleep");
        meta.data<&Rigidbody::m_MotionType>("Motion Type");
        meta.data<&Rigidbody::m_LinearVelocity>("Linear Velocity");
        meta.data<&Rigidbody::m_AngularVelocity>("Angular Velocity");
    }
    FINISH_REFLECT()

    Rigidbody::Rigidbody() 
        : m_Id()
    {
    }

    void Rigidbody::SetCollisionShape(const std::shared_ptr<CollisionShape> &inShape)
    {
        m_Shape = inShape;
        UpdateMassProperties();
    }

    glm::mat3 Rigidbody::GetInverseInertiaWorld() const
    {
        if (!IsDynamic())
            return glm::mat3(0.f);

        const glm::mat3 matRotaion{glm::mat3_cast(m_Rotation)};

        return matRotaion * m_InverseInertia * glm::transpose(matRotaion);
    }

    void Rigidbody::UpdateMassProperties()
    {
        /*if (!IsDynamic())
        {
            m_InverseMass = 0.0f;
            m_InverseInertia = glm::mat3(0.0f);
            return;
        }*/

        m_InverseMass = 1.0f / m_Mass;

        if (m_Shape)
        {
            m_InverseInertia = m_Shape->BuildInverseInertia(m_Mass);
        }
    }
}
}