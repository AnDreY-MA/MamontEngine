#version 460

#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_EXT_debug_printf : require

#include "include/light.glsl"
#include "include/point_shadow.glsl"

layout(location = 0) out vec3 outPos;
layout(location = 1) out vec2 outUV;
layout(location = 2) out flat uint outTextureIndex;

void main()
{
  const Vertex v = PointLightConstants.vertexBuffer.vertices[gl_VertexIndex];

  const vec4 worldPosition = PointLightConstants.Model * vec4(v.position, 1.0);
  const mat4 viewProj = PointLightConstants.LightBuffer.viewProj[PointLightConstants.BufferIndex];

  const MaterialData materialData = PointLightConstants.materialBuffer.materials[PointLightConstants.materialIndex];
  outTextureIndex = materialData.BaseColorTextureIndex;

  outPos = worldPosition.xyz;
  outUV = v.uv;

  gl_Position = viewProj * worldPosition;

}