#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_viewport_layer_array : require
#extension GL_EXT_debug_printf : require

#include "include/Light.glsl"
#include "include/PointShadowMap.glsl"


layout(location = 0) in vec4 inPos;
layout(location = 1) in vec2 inUV;

void main()
{
	const PointLight currentLight = lightData.PointLights[PointLightConstants.LightIndex];
	const vec3 lightVec = inPos.xyz - currentLight.Position;

	MaterialBuffer matbuffer = MaterialBuffer(PointLightConstants.materialBuffer + PointLightConstants.materialIndex);
	const MaterialData materialData = matbuffer.materials;
	const float alpha = texture(bindlessTextures[nonuniformEXT(materialData.BaseColorTextureIndex)], inUV).a;
	if (alpha < 0.5) {
		discard;
	}

	const float distanceToLight = length(inPos.xyz - currentLight.Position);
	gl_FragDepth = distanceToLight / currentLight.Radius;
  
}