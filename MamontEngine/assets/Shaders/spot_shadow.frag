#version 460

#include "include/Light.glsl"
#include "include/spot_shadow_map.glsl"

layout(location = 0) in vec4 inPos;
layout(location = 1) in vec2 inUV;

void main()
{
	MaterialBuffer matbuffer = MaterialBuffer(SpotShadowConstants.materialBuffer + SpotShadowConstants.materialIndex);
	const MaterialData materialData = matbuffer.materials;

    //const float alpha = texture(bindlessTextures[nonuniformEXT(materialData.BaseColorTextureIndex)], inUV).a;
    //if (alpha < 0.5) discard;

	const SpotLight currentLight = lightData.SpotLights[SpotShadowConstants.LightIndex];

	const float distanceToLight = length(inPos.xyz - currentLight.Position);
	gl_FragDepth = distanceToLight / currentLight.Radius;
}