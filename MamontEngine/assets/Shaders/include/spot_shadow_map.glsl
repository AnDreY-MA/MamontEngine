#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_scalar_block_layout: require

#include "vertex_data.glsl"
#include "material.glsl"

layout(push_constant) uniform constants
{
	mat4 render_matrix;
	VertexBuffer vertexBuffer;

	MaterialBuffer materialBuffer;
	uint materialIndex;

	uint LightIndex;
	float _pad0;
} SpotShadowConstants;