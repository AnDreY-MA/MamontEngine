#pragma once

#include "Component.h"
#include "Core/Camera.h"
#include <cereal/cereal.hpp>

namespace MamontEngine
{
    struct CameraComponent : public Component
    {
    private:
        REFLECT();

    public:
        CameraComponent() = default;

        Camera &GetCamera()
        {
            return m_Camera;
        }
        const Camera &GetCamera() const noexcept
        {
            return m_Camera;
        }

        bool IsViewTarget() const noexcept
        {
            return m_IsViewTarget;
        }

        void SetViewTarget(bool inValue) noexcept
        {
            m_IsViewTarget = inValue;
        }

        void SetPosition(const glm::vec3 &inPosition)
        {
            m_Camera.SetPosition(inPosition);
        }

        void SetRotation(const glm::quat &inRotation)
        {
            m_Camera.SetRotation(inRotation);
        }

    private:
        Camera m_Camera;

        bool m_IsViewTarget{false};

        friend class cereal::access;

        template <class Archive>
        void serialize(Archive &ar)
        {
            ar(cereal::make_nvp("ViewTarget", m_IsViewTarget));
        }
    };
}