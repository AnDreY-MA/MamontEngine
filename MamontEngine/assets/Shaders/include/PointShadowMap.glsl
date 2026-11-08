#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_scalar_block_layout: require

#include "vertex_data.glsl"
#include "material.glsl"

layout(buffer_reference, scalar) readonly buffer PointLightBuffer {
  mat4 viewProj[];
};

layout(push_constant) uniform constants
{
  mat4 Model;
  VertexBuffer vertexBuffer;

  PointLightBuffer LightBuffer;
  uint BufferIndex;
  uint LightIndex;
  MaterialBuffer materialBuffer;
  uint materialIndex;
} PointLightConstants;