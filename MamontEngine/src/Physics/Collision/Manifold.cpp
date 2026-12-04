#include "Manifold.h"
#include "Physics/Body/Rigidbody.h"
#include "Graphics/DebugRenderer.h"

namespace MamontEngine
{
    namespace HeroPhysics
    {
        Manifold::Manifold() : 
            m_Body1(nullptr), m_Body2(nullptr)
        {

        }

        Manifold::~Manifold()
        {

        }
        void Manifold::DebugDraw()
        {
            if (m_ContactCount == 0)
                return;

            for (uint32_t i = 0; i < m_ContactCount; ++i)
            {
                auto &contact = m_Contacts[i];
                const auto global1 = m_Body1->GetPosition() + contact.RelativePos1;
                const auto global2 = m_Body2->GetPosition() + contact.RelativePos2;

                //DebugRenderer::DrawLine(global1, global2);
                DebugRenderer::DrawPoint(global1, 0.05f);
                DebugRenderer::DrawPoint(global2, 0.05f);
            }
        }
    }
} // namespace MamontEngine
