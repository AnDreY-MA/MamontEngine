#include "Physics/Collision/CollisionDetection.h"
#include "Physics/Body/Rigidbody.h"
#include "Physics/Collision/BoxCollision.h"
#include "Physics/Collision/Broadphase/Broadphase.h"
#include "Physics/Collision/SphereCollision.h"

#include <glm/gtx/norm.hpp>

#include "Core/Log.h"
#include "Graphics/DebugRenderer.h"

#include "Utils/Profile.h"

namespace
{
    std::array<glm::vec3, 3> GetCollisionAxes(const glm::quat &inOrientation)
    {
        std::array<glm::vec3, 3> axes{};

        glm::mat3 objectOrientation = glm::mat3(inOrientation);
        axes[0]                     = (objectOrientation * glm::vec3(1.0f, 0.f, 0.f));
        axes[1]                     = (objectOrientation * glm::vec3(0.0f, 1.f, 0.f));
        axes[2]                     = (objectOrientation * glm::vec3(0.0f, 0.f, 1.f));

        return axes;
    }

    struct ClippedPolygon
    {
        static constexpr uint32_t MAX_VERTICES{8};

        std::array<glm::vec3, MAX_VERTICES> Vertices;
        uint32_t                            VertexCount{0};
    };
} // namespace

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogCollisionDetection);

    namespace HeroPhysics
    {
        static constexpr float EPSILON = glm::epsilon<float>();

        struct Edge
        {
            glm::vec3 Start;
            glm::vec3 End;
        };

        static uint32_t ClipPolygonPlane(std::span<const glm::vec3> input, const Plane &plane, std::span<glm::vec3> output, float epsilon = 1e-5f)
        {
            if (input.empty())
                return 0;

            uint32_t outputCount{0};

            const auto signedDistance = [&plane, epsilon](const glm::vec3 &point) -> float { return glm::dot(plane.Normal, point) - plane.Distance + epsilon; };

            const auto isInside = [](float distance) -> bool { return distance >= 0.f; };

            const auto appendUnique = [&](const glm::vec3 &point) -> void {
                if (outputCount >= output.size())
                    return;

                if (outputCount > 0)
                {
                    const glm::vec3 delta = output[outputCount - 1] - point;

                    if (glm::length2(delta) <= epsilon * epsilon)
                        return;
                }

                output[outputCount++] = point;
            };

            glm::vec3 start{input.back()};
            float     startDistance = signedDistance(start);

            for (const auto end : input)
            {
                const float endDistance = signedDistance(end);

                const bool startInside = isInside(startDistance);
                const bool endInside   = isInside(endDistance);

                if (startInside && endInside)
                {
                    appendUnique(end);
                }
                else if (startInside && !endInside)
                {
                    const float t{startDistance / (startDistance - endDistance)};
                    appendUnique(glm::mix(start, end, t));
                }
                else if (!startInside && endInside)
                {
                    const float t{startDistance / (startDistance - endDistance)};
                    appendUnique(glm::mix(start, end, t));
                    appendUnique(end);
                }

                start = end;
                startDistance = endDistance;
            }

            if (outputCount > 1)
            {
                const glm::vec3 delta = output[0] - output[outputCount - 1];

                if (glm::length2(delta) <= epsilon * epsilon)
                {
                    --outputCount;
                }
            }

            return outputCount;
        }

        static ClippedPolygon ClipPolygon(const ReferencePolygon& reference, const ReferencePolygon& incident)
        {
            ClippedPolygon result{};

            if (incident.FaceCount < 3 || reference.FaceCount < 3)
                return {};

            std::array<glm::vec3, ClippedPolygon::MAX_VERTICES> bufferA{};
            std::array<glm::vec3, ClippedPolygon::MAX_VERTICES> bufferB{};

            std::copy_n(incident.Faces, incident.FaceCount, bufferA.begin());

            uint32_t vertexCount{incident.FaceCount};

            for (uint32_t planeIndex = 0; planeIndex < reference.PlaneCount; ++planeIndex)
            {
                const Plane &plane = reference.AdjacentPlanes[planeIndex];

                const uint32_t clippedCount = ClipPolygonPlane(std::span<const glm::vec3>{bufferA.data(), vertexCount},
                    plane, bufferB);

                if (clippedCount == 0)
                    return result;

                std::swap(bufferA, bufferB);
                vertexCount = clippedCount;
            }

            std::copy_n(bufferA.begin(), vertexCount, result.Vertices.begin());
            result.VertexCount = vertexCount;
            return result;
        }

        bool CheckCollisionAxis(
                const glm::vec3 inAxis, Rigidbody *body1, Rigidbody *body2, const CollisionShape *shape1, const CollisionShape *shape2, 
            CollisionData *outCollisionData, ECollisionFeature feature, uint8_t axisIndexA,uint8_t axisIndexB);

        static bool CheckCollisionBoxBox(const CollisionPair *inPair, CollisionData *outCollisionData)
        {
            const auto &body1 = inPair->Object1;
            const auto &body2 = inPair->Object2;

            const auto &shape1 = inPair->Object1->GetShape();
            const auto &shape2 = inPair->Object2->GetShape();

            const auto &axes1 = shape1->GetAxes(inPair->Object1->GetRotation());
            const auto &axes2 = shape2->GetAxes(inPair->Object2->GetRotation());

            outCollisionData->Penetration = FLT_MAX;
            outCollisionData->Normal      = glm::vec3(0.f);
            outCollisionData->Point       = glm::vec3(0.f);

            for (uint8_t i = 0; i < axes1.size(); ++i)
            {
                if (!CheckCollisionAxis(axes1[i], body1, body2, shape1, shape2, outCollisionData, ECollisionFeature::FaceA, i, 0))
                {
                    return false;
                }
            }

            for (uint8_t i = 0; i < axes2.size(); ++i)
            {
                if (!CheckCollisionAxis(axes2[i], body1, body2, shape1, shape2, outCollisionData, ECollisionFeature::FaceB, 0, i))
                {
                    return false;
                }
            }

            for (uint8_t i = 0; i < axes1.size(); ++i)
            {
                for (uint8_t j = 0; j < axes2.size(); ++j)
                {
                    const glm::vec3 axis = glm::cross(axes1[i], axes2[j]);

                    if (glm::length2(axis) <= EPSILON * EPSILON)
                        continue;

                    if (!CheckCollisionAxis(axis, body1, body2, shape1, shape2, outCollisionData, ECollisionFeature::EdgeEdge, i, j))
                    {
                        return false;
                    }

                }
            }

            return true;
        }

        static bool CheckSpherSphere(const CollisionPair *inPair, CollisionData *collisionData)
        {
            auto body1 = inPair->Object1;
            auto body2 = inPair->Object2;

            if (!body1 || !body2)
                return false;

            const auto sphere1 = static_cast<const SphereCollision*>(body1->GetShape());
            const auto sphere2 = static_cast<const SphereCollision*>(body2->GetShape());
            if (!sphere1 || !sphere2)
                return false;

            glm::vec3   axis = body2->GetPosition() - body1->GetPosition();
            const float sumRadii{sphere1->GetRadius() + sphere2->GetRadius()};
            const float sumRadiiSquared = sumRadii * sumRadii;
            const float distSquared     = glm::length2(axis);
            if (distSquared > sumRadiiSquared)
                return false;

            collisionData->Normal      = glm::normalize(axis);
            collisionData->Penetration = sumRadii - glm::sqrt(distSquared);
            collisionData->Point       = body1->GetPosition() + axis * 0.5f;

            return true;
        }

        static uint32_t AddFaceContacts(const ClippedPolygon& clipped, const ReferencePolygon& refPolygon, Rigidbody* body1, Rigidbody* body2, 
            const glm::vec3& contactNormal, Manifold& manifold)
        {
            if (refPolygon.FaceCount == 0)
                return 0;

            const glm::vec3 &refPoint = refPolygon.Faces[0];
            const glm::vec3 &refNormal = refPolygon.Normal;

            uint32_t contactCount = 0;

            for (uint32_t i = 0; i < clipped.VertexCount; ++i)
            {
                const glm::vec3 &incidentPoint = clipped.Vertices[i];
                const float      separation    = glm::dot(refNormal, incidentPoint - refPoint);

                if (separation > EPSILON)
                    continue;

                const float penetration = std::max(0.f, -separation);

                const glm::vec3 contactPosition = incidentPoint - refNormal * (separation * 0.5f);
                
                const ContactPoint contact{
                    .Penetration = penetration, .Normal = contactNormal, 
                    .RelativePos1 = contactPosition - body1->GetPosition(),
                    .RelativePos2 = contactPosition - body2->GetPosition()
                };

                if (manifold.AddContact(contact))
                    ++contactCount;
                else
                    break;
            }

            return contactCount;
        }

        static Edge GetSupportEdge(const BoxCollision &box, const glm::mat4 &worldTransform, uint32_t edgeAxisIndex, const glm::vec3 &supportDirection)
        {
            const glm::vec3 &halfExtent{box.GetHalfExtent()};
            const glm::mat3  rotation{glm::mat3(worldTransform)};

            glm::vec3 localStart{glm::vec3(0.f)};
            glm::vec3 localEnd{glm::vec3(0.f)};

            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                if (axis == edgeAxisIndex)
                    continue;

                const glm::vec3 worldAxis = rotation[axis];
                const float     sign      = glm::dot(worldAxis, supportDirection) >= 0.f ? 1.f : -1.f;

                localStart[axis] = halfExtent[axis] * sign;
                localEnd[axis]   = halfExtent[axis] * sign;
            }

            localStart[edgeAxisIndex] = -halfExtent[edgeAxisIndex];
            localEnd[edgeAxisIndex]   = halfExtent[edgeAxisIndex];

            return Edge{glm::vec3(worldTransform * glm::vec4(localStart, 1.f)), glm::vec3(worldTransform * glm::vec4(localEnd, 1.f))};
        }

        static void ClosestPointOnEdge(const Edge &edge1, const Edge &edge2, glm::vec3 &outPoint1, glm::vec3 &outPoint2)
        {
            const glm::vec3 direction1 = edge1.End - edge1.Start;
            const glm::vec3 direction2 = edge2.End - edge2.Start;
            const glm::vec3 r          = edge1.Start - edge2.Start;

            const float a = glm::dot(direction1, direction1);
            const float e = glm::dot(direction2, direction2);
            const float f = glm::dot(direction2, r);

            float s{0.f};
            float t{0.f};

            if (a <= EPSILON && e <= EPSILON)
            {
                outPoint1 = edge1.Start;
                outPoint2 = edge2.Start;
                return;
            }

            if (a <= EPSILON)
            {
                t = glm::clamp(f / e, 0.f, 1.f);
            }
            else
            {
                const float c = glm::dot(direction1, r);
                if (e <= EPSILON)
                {
                    s = glm::clamp(-c / a, 0.f, 1.f);
                }
                else
                {
                    const float b = glm::dot(direction1, direction2);
                    const float denominator = a * e - b * b;

                    if (denominator > EPSILON)
                    {
                        s = glm::clamp((b * f - c * e) / denominator, 0.f, 1.f);
                    }

                    t = (b * s + f) / e;

                    if (t < 0.f)
                    {
                        t = 0.f;
                        s = glm::clamp(-c / a, 0.f, 1.f);
                    }
                    else if (t > 1.f)
                    {
                        t = 1.f;
                        s = glm::clamp((b - c) / a, 0.f, 1.f);
                    }
                }
            }

            outPoint1 = edge1.Start + direction1 * s;
            outPoint2 = edge2.Start + direction2 * t;
        }

        bool CheckCollision(const CollisionPair *inPair, CollisionData *collisionData)
        {
            const auto &shape1 = inPair->Object1->GetShape();
            const auto &shape2 = inPair->Object2->GetShape();

            if (!shape1 || !shape2)
            {
                ME_LOG(LogCollisionDetection, Warning, "Shapes is not valid!");
                return false;
            }

            const EShapeType type1 = shape1->GetShapeType();
            const EShapeType type2 = shape2->GetShapeType();

            if (type1 == EShapeType::Box)
            {
                if (type2 == EShapeType::Box)
                {
                    return CheckCollisionBoxBox(inPair, collisionData);
                }
            }

            return CheckSpherSphere(inPair, collisionData);
        }

        bool BuildCollisionManifold(Rigidbody *body1, Rigidbody *body2, CollisionData &collisionData, Manifold *manifold)
        {
            if (!manifold)
                return false;

            const auto shape1 = body1->GetShape();
            const auto shape2 = body2->GetShape();

            const BoxCollision *box1 = static_cast<const BoxCollision *>(shape1);
            const BoxCollision *box2 = static_cast<const BoxCollision *>(shape2);

            constexpr float EPSILON{glm::epsilon<float>()};

            if (glm::length2(collisionData.Normal) <= EPSILON * EPSILON)
            {
                ME_LOG(LogCollisionDetection, Warning, "length normal less sq epsilon");
                return false;
            }

            const glm::vec3 contactNormal = glm::normalize(collisionData.Normal);

            switch (collisionData.Feature)
            {
                case ECollisionFeature::FaceA:
                case ECollisionFeature::FaceB:
                {
                    ReferencePolygon poly1, poly2;
                    shape1->GetIncindentRefPolygon(body1->GetWorldTransform(), collisionData.Normal, poly1);
                    shape2->GetIncindentRefPolygon(body2->GetWorldTransform(), -collisionData.Normal, poly2);

                    const ReferencePolygon *reference{nullptr};
                    const ReferencePolygon *incident{nullptr};

                    if (collisionData.Feature == ECollisionFeature::FaceA)
                    {
                        reference = &poly1;
                        incident = &poly2;
                    }
                    else
                    {
                        reference = &poly2;
                        incident = &poly1;
                    }
                    
                    const ClippedPolygon clipped = ClipPolygon(*reference, *incident);

                    if (clipped.VertexCount == 0)
                    {
                        ME_LOG(LogCollisionDetection, Warning, "clipped.VertexCount == 0");
                        return false;
                    }

                    return AddFaceContacts(clipped, *reference, body1, body2, contactNormal, *manifold) > 0;
                }
                
                case ECollisionFeature::EdgeEdge:
                {
                    const Edge edge1 = GetSupportEdge(*box1, body1->GetWorldTransform(), collisionData.AxisIndexA, contactNormal);

                    const Edge edge2 = GetSupportEdge(*box2, body2->GetWorldTransform(), collisionData.AxisIndexB, -contactNormal);

                    glm::vec3 point1{};
                    glm::vec3 point2{};

                    ClosestPointOnEdge(edge1, edge2, point1, point2);

                    const glm::vec3 contactPosition = (point1 + point2) * 0.5f;

                    ContactPoint contact{};
                    contact.Penetration = collisionData.Penetration;
                    contact.Normal      = contactNormal;

                    contact.RelativePos1 = contactPosition - body1->GetPosition();

                    contact.RelativePos2 = contactPosition - body2->GetPosition();


                    return manifold->AddContact(contact);
                }
            }

            return false;
        }

        bool CheckCollisionAxis(
                const glm::vec3 inAxis, Rigidbody *body1, Rigidbody *body2, const CollisionShape *shape1, const CollisionShape *shape2, CollisionData *outCollisionData, 
            ECollisionFeature feature, uint8_t axisIndexA,uint8_t axisIndexB)
        {
            const float axisLengthSquared = glm::length2(inAxis);
            if (axisLengthSquared <= EPSILON * EPSILON)
                return true;

            const glm::vec3 normolizedAxis = inAxis * glm::inversesqrt(axisLengthSquared);

            const auto [min1, max1] = shape1->GetMinMaxVertexOnAxis(body1->GetWorldTransform(), normolizedAxis);
            const auto [min2, max2] = shape2->GetMinMaxVertexOnAxis(body2->GetWorldTransform(), normolizedAxis);

            const float minCorrelation1 = glm::dot(normolizedAxis, min1);
            const float maxCorrelation1 = glm::dot(normolizedAxis, max1);

            const float minCorrelation2 = glm::dot(normolizedAxis, min2);
            const float maxCorrelation2 = glm::dot(normolizedAxis, max2);

            if (minCorrelation1 > maxCorrelation2 || minCorrelation2 > maxCorrelation1)
            {
                return false;
            }

            const float penetration1 = maxCorrelation1 - minCorrelation2;
            const float penetration2 = maxCorrelation2 - minCorrelation1;

            const float     penetration = std::min(penetration1, penetration2);
            const glm::vec3 normal      = penetration1 < penetration2 ? normolizedAxis : -normolizedAxis;

            if (penetration < outCollisionData->Penetration)
            {
                outCollisionData->Penetration = penetration;
                outCollisionData->Normal      = normal;

                outCollisionData->Feature      = feature;
                outCollisionData->AxisIndexA = axisIndexA;
                outCollisionData->AxisIndexB = axisIndexB;
            }

            return true;
        }
    } // namespace HeroPhysics
} // namespace MamontEngine
