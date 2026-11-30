#pragma once

#include "Math/AABB.h"
#include "Math/Color.h"

namespace MamontEngine
{
    class Texture;

    struct LineInfo
    {
        glm::vec3 P1{0.f};
        glm::vec3 P2{0.f};
        Color     Color;

        LineInfo() = default;

        LineInfo(const glm::vec3 pos1, const glm::vec3 &pos2, const MamontEngine::Color &inColor) : P1(pos1), P2(pos1), Color(inColor)
        {
        }
    };

    namespace DebugRenderer
    {
        void Init();
        void Destroy();
        void Update();

        void Render(VkCommandBuffer inCmd, const std::pair<const Texture &, const Texture &> images);

        void ClearVertex();

        void DrawPoint(const glm::vec3 inPostion, const float size, const Color &inColor = Color::RED);

        void DrawLine(const glm::vec3 &inStart, const glm::vec3 &inEnd, const Color &inColor = Color::WHITE, float inWidth = 1.f);

        void Draw(const AABB &inBox, const Color &inColor = Color::WHITE, float width = 1.f);

        void DrawFrustum(const glm::mat4 &invViewProj, const Color & = Color::WHITE);

        void DrawSphere(const glm::vec3 &inCenter, const float inRadius, const Color &inColor = Color::WHITE);

        void DrawCircle(const glm::vec3 &inCenter, const glm::vec3 inNormal, const float inRadius, const Color &inColor = Color::WHITE);

        void DrawCone(const glm::vec3 &apex, const glm::vec3 &direction, float range, float halfAngleRad, const Color &color);

        VkDeviceAddress GetVertexBufferAdress();

        uint32_t GetVertexCount();
    } // namespace DebugRenderer
} // namespace MamontEngine
