#version 450

#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout: require

//#include "include/input_structures.glsl"
#include "include/scene_data.glsl"

struct DebugPoint
{
    vec3 position;
    vec4 color;
    float size;
};

#define MAX_POINTS 64

layout(buffer_reference, scalar) readonly buffer PointBuffer
{
    DebugPoint debugPoints[MAX_POINTS];
};

layout(push_constant) uniform constants
{
    SceneDataBuffer sceneData;
    PointBuffer PointData;
} PointDataConstants;


layout(location = 0) out vec4 outColor;

void main()
{
	const uint pointIndex = gl_VertexIndex / 6;
	const uint vertexIndex = gl_VertexIndex % 6;

    const DebugPoint point = PointDataConstants.PointData.debugPoints[pointIndex];

	const vec2 corners[6] = vec2[](
        vec2(-0.5, -0.5),
        vec2( 0.5, -0.5),
        vec2( 0.5,  0.5),

        vec2(-0.5, -0.5),
        vec2( 0.5,  0.5),
        vec2(-0.5,  0.5)
    );

    const vec2 corner = corners[vertexIndex];

    vec4 position = PointDataConstants.sceneData.viewproj * vec4(point.position, 1.0);

    position.xy += corner * point.size;

    gl_Position = position;
    outColor = point.color;
}