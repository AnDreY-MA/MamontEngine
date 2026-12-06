#version 460

#include "include/light.glsl"
#include "include/point_shadow.glsl"


layout(location = 0) in vec3 inPos;
layout(location = 1) in vec2 inUV;
layout(location = 2) in flat uint inTextureIndex;

void main()
{
	//const PointLight currentLight = lightData.PointLights[PointLightConstants.LightIndex];

	const float alpha = texture(bindlessTextures[nonuniformEXT(inTextureIndex)], inUV).a;
	if (alpha < 0.5) {
		discard;
	}

	//const float distanceToLight = length(inPos - currentLight.Position);
	//gl_FragDepth = distanceToLight / currentLight.Radius;
  
}