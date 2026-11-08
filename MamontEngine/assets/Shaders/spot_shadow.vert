#version 460

#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_EXT_debug_printf : require

#include "include/Light.glsl"
#include "include/spot_shadow_map.glsl"

layout(location = 0) out vec4 outPos;
layout(location = 1) out vec2 outUV;

void main()
{
	const Vertex v = SpotShadowConstants.vertexBuffer.vertices[gl_VertexIndex];

	const vec4 worldPosition = SpotShadowConstants.Model * vec4(v.position, 1.0);

	outPos = worldPosition;
	outUV = v.uv;

	const mat4 spotProjView = lightData.SpotLightViewProj[SpotShadowConstants.LightIndex];
	if(gl_VertexIndex == 0)
	{
		debugPrintfEXT("SpotShadow, worldPosition: %v4f", spotProjView * worldPosition);
	}

	gl_Position = spotProjView * worldPosition;
}