#include "Physics/Collision/BoxCollision.h"
#include "Core/Log.h"
#include "Graphics/DebugRenderer.h"
#include "Utils/Reflection.h"

namespace
{
    std::vector<glm::vec3> GetBoxVertices(const MamontEngine::AABB &aabb)
    {
        std::vector<glm::vec3> vertices;
        vertices.resize(8);

        // Lower
        vertices[0].x = aabb.Min.x;
        vertices[0].y = aabb.Min.y;
        vertices[0].z = aabb.Min.z;

        vertices[1].x = aabb.Min.x;
        vertices[1].z = aabb.Min.z;

        vertices[2].z = aabb.Min.z;

        vertices[3].y = aabb.Min.y;
        vertices[3].z = aabb.Min.z;

        vertices[4].x = aabb.Min.x;
        vertices[4].y = aabb.Min.y;

        vertices[5].x = aabb.Min.x;

        vertices[7].y = aabb.Min.y;

        // Upper
        vertices[1].y = aabb.Max.y;

        vertices[2].x = aabb.Max.x;
        vertices[2].y = aabb.Max.y;

        vertices[3].x = aabb.Max.x;

        vertices[4].z = aabb.Max.z;

        vertices[5].y = aabb.Max.y;
        vertices[5].z = aabb.Max.z;

        vertices[6].x = aabb.Max.x;
        vertices[6].y = aabb.Max.y;
        vertices[6].z = aabb.Max.z;

        vertices[7].x = aabb.Max.x;
        vertices[7].z = aabb.Max.z;

        return vertices;
    }

    static constexpr uint8_t FACE_INDICES[6][4] = {
            {0, 4, 5, 1}, // -X
            {3, 2, 6, 7}, // +X
            {0, 3, 7, 4}, // -Y
            {1, 5, 6, 2}, // +Y
            {0, 1, 2, 3}, // -Z
            {4, 7, 6, 5}  // +Z
    };

    static constexpr glm::vec3 FACE_NORMALS[6] = {
        {-1.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, -1.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, -1.f}, {0.f, 0.f, 1.f}
    };
} // namespace

namespace MamontEngine
{
    namespace HeroPhysics
    {
        IMPLEMENT_REFLECT_OBJECT(BoxCollision, "Box Collision")
        {
            meta.data<&BoxCollision::m_HalfExtent>(entt::hashed_string{"HalfExtent"}, "Half Extent");
        }
        FINISH_REFLECT()

        glm::mat3 BoxCollision::BuildInverseInertia(const float inMass) const
        {
            const float     factor{3.f / inMass};
            const glm::vec3 sqExtent{m_HalfExtent * m_HalfExtent};

            const glm::vec3 inverseInertial{
                    factor / (sqExtent.y + sqExtent.z),
                    factor / (sqExtent.x + sqExtent.z),
                    factor / (sqExtent.x + sqExtent.y),
            };

            glm::mat3 inertia = glm::mat3{inverseInertial.x, 0.0f, 0.0f, 0.0f, inverseInertial.y, 0.0f, 0.0f, 0.0f, inverseInertial.z};

            return inertia;
        }

        std::vector<glm::vec3> BoxCollision::GetAxes(const glm::quat &inOrientation) const
        {
            const glm::mat3 matOrientation = glm::mat3(inOrientation);

            std::vector<glm::vec3> axes;
            axes.resize(3);
            axes[0]                        = (matOrientation * glm::vec3(1.0f, 0.0f, 0.0f));
            axes[1]                        = (matOrientation * glm::vec3(0.0f, 1.0f, 0.0f));
            axes[2]                        = (matOrientation * glm::vec3(0.0f, 0.0f, 1.0f));

            return axes;
        }

        std::vector<CollisionEdge> BoxCollision::GetEdges(const glm::mat4 &inTransform) const
        {
            std::vector<CollisionEdge> edges;

            return edges;
        }

        std::pair<int, int> BoxCollision::GetMinMaxVertexInAxis(const glm::vec3 &axis) const
        {
            const auto vertices  = GetBoxVertices(GetBounds());
            int        minVertex = 0, maxVertex = 0;
            float      minCorrelation = FLT_MAX, maxCorrelation = -FLT_MAX;
            for (size_t i = 0; i < vertices.size(); ++i)
            {
                const float currentCorrelation = glm::dot(axis, vertices[i]);
                if (currentCorrelation > maxCorrelation)
                {
                    maxCorrelation = currentCorrelation;
                    maxVertex      = int(i);
                }
                if (currentCorrelation <= minCorrelation)
                {
                    minCorrelation = currentCorrelation;
                    minVertex      = int(i);
                }
            }
            return {minVertex, maxVertex};
        }

        std::pair<glm::vec3, glm::vec3> BoxCollision::GetMinMaxVertexOnAxis(const glm::mat4 &inWorldTransform, const glm::vec3 &axis) const
        {
            const glm::mat3 rotation{glm::mat3(inWorldTransform)};
            const glm::vec3 localAxis = glm::transpose(rotation) * axis;

            const glm::vec3 localMax{
                localAxis.x >= 0.f ? m_HalfExtent.x : -m_HalfExtent.x,
                localAxis.y >= 0.f ? m_HalfExtent.y : -m_HalfExtent.y,
                localAxis.z >= 0.f ? m_HalfExtent.z : -m_HalfExtent.z,
            };
            const glm::vec3 localMin = -localMax;

            const glm::vec3 worldMin = glm::vec3(inWorldTransform * glm::vec4(localMin, 1.f));
            const glm::vec3 worldMax = glm::vec3(inWorldTransform * glm::vec4(localMax, 1.f));

            /*const auto vertices = GetBoxVertices(GetBounds());

            const auto [minVertex, maxVertex] = GetMinMaxVertexInAxis(localAxis);

            std::pair<glm::vec3, glm::vec3> result;

            result.first  = inWorldTransform * glm::vec4(vertices[minVertex], 1.f);
            result.second = inWorldTransform * glm::vec4(vertices[maxVertex], 1.f);*/

            return {worldMin, worldMax};
        }

        struct Line
        {
            glm::vec3 Start;
            glm::vec3 End;
        };

        void BoxCollision::GetIncindentRefPolygon(const glm::mat4 &inWorldTransform, const glm::vec3 &axis, ReferencePolygon &outRefPolygon) const
        {
            outRefPolygon = {};

            const glm::mat3 rotation{glm::mat3(inWorldTransform)};
            const glm::vec3 localAxis{glm::transpose(rotation) * axis};

            const glm::vec3 absAxis{glm::abs(localAxis)};

            uint32_t axisIndex{0};
            if (absAxis.y > absAxis.x)
                axisIndex = 1;

            if (absAxis.z > absAxis[axisIndex])
                axisIndex = 2;

            const bool isPositive{localAxis[axisIndex] >= 0.f};

            const uint32_t faceIndex = axisIndex * 2 + (isPositive ? 1 : 0);

            const auto vertices = GetBoxVertices(GetBounds());

            for (uint32_t i = 0; i < 4; ++i)
            {
                const glm::vec3 localVertex{vertices[FACE_INDICES[faceIndex][i]]};

                outRefPolygon.Faces[i] = glm::vec3(inWorldTransform * glm::vec4(localVertex, 1.f));
            }

            outRefPolygon.Normal = glm::normalize(rotation * FACE_NORMALS[faceIndex]);

            outRefPolygon.FaceCount = 4;

            for (uint32_t i = 0; i < 4; ++i)
            {
                const glm::vec3 &current = outRefPolygon.Faces[i];
                const glm::vec3 &next = outRefPolygon.Faces[(i + 1) % 4];

                const glm::vec3 edge = next - current;

                const glm::vec3 inNormal = glm::normalize(glm::cross(outRefPolygon.Normal, edge));

                Plane &plane = outRefPolygon.AdjacentPlanes[i];
                plane.Normal = inNormal;
                plane.Distance = glm::dot(inNormal, current);
            }

            outRefPolygon.PlaneCount = 4;

            //std::array<Line, 12> edges{};

            /*for (size_t i = 0; i < 12; ++i)
            {
                const Line line{.Start = vertices[indicesEdges[i][0]], .End = vertices[indicesEdges[i][1]]};
                edges[i] = line;
            }*/

            /*for (const auto &edge : edges)
            {
                DebugRenderer::DrawLine(glm::vec3(0.1f), glm::vec3(5.f), Color::RED);
            }*/
        }
    } // namespace HeroPhysics
} // namespace MamontEngine
