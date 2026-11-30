#version 450

#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require

#include "include/scene_data.glsl"

layout(location = 0) out vec4 outColor;

struct DebugVertex {
	vec3 position;
	vec4 color;
}; 

layout(scalar, buffer_reference, std430) readonly buffer VertexBuffer{ 
	DebugVertex vertices[];
};

layout(push_constant) uniform constants
{
    SceneDataBuffer sceneData;
    VertexBuffer vertexData;
} PushConstants;

void main()
{
  const DebugVertex v = PushConstants.vertexData.vertices[gl_VertexIndex];

  outColor = v.color;

  gl_Position = PushConstants.sceneData.viewproj * vec4(v.position, 1.0);;

}