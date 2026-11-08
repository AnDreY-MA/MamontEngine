#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_scalar_block_layout: require

#include "vertex_data.glsl"
#include "material.glsl"

layout(push_constant) uniform constants
{
	mat4 Model;
	VertexBuffer vertexBuffer;

	uint LightIndex;

	MaterialBuffer materialBuffer;
	uint materialIndex;

	mat4 viewProj;
} SpotShadowConstants;