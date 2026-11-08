#version 460

#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_EXT_debug_printf : require

#include "include/Light.glsl"
#include "include/PointShadowMap.glsl"

layout(location = 0) out vec4 outPos;
layout(location = 1) out vec2 outUV;

void main()
{
  const Vertex v = PointLightConstants.vertexBuffer.vertices[gl_VertexIndex];

  const vec4 worldPosition = PointLightConstants.Model * vec4(v.position, 1.0);
  const mat4 viewProj = PointLightConstants.LightBuffer.viewProj[PointLightConstants.BufferIndex];

  outPos = worldPosition;
  outUV = v.uv;

  if(gl_VertexIndex == 0)
  {
	debugPrintfEXT("PointShadow viewProj 0 = %v4f", viewProj[0]);
	debugPrintfEXT("PointShadow viewProj 1 = %v4f", viewProj[1]);
	debugPrintfEXT("PointShadow viewProj 2 = %v4f", viewProj[2]);
	debugPrintfEXT("PointShadow viewProj 3 = %v4f", viewProj[3]);
  }

  gl_Position = viewProj * worldPosition;

}