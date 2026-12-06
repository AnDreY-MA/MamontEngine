#extension GL_EXT_scalar_block_layout: require

#define MAX_POINT_LIGHT 8
#define MAX_SPOT_LIGHT 8
#define SHADOW_FACE_NUM 6

//#include "pbr.glsl"

struct PointLight
{
    vec3 Position;
    float padding0;

    vec3 Color;
    float padding1;

    float Radius;
    float Attenuation;
    uint CastShadow;
    float padding2;
};

struct SpotLight
{
    vec3 Position;
    float padding0;

    vec3 Direction;
    float padding1;

    vec3 Color;
    float padding2;

    float Radius;
    float InnerAngle;
    float OuterAngle;
    uint CastShadow;
};

struct DirectionLight
{
	vec3 Color;
    float pad0;
	vec3 Direction;
	uint CastShadow;
};

struct Cascade
{
	mat4 ProjView;
	float DepthSplit;
};

layout(set = 0, binding = 6) uniform samplerCube pointLightShadowSamplers[MAX_POINT_LIGHT];
layout(set = 0, binding = 7) uniform sampler2D spotShadowMap[MAX_SPOT_LIGHT];

layout(std430, set = 0, binding = 1) uniform LightDataUBO {
    DirectionLight DirectLight;
  
    uint HasDirectionLight;

    PointLight PointLights[MAX_POINT_LIGHT];
    uint PointLightNum;

    SpotLight SpotLights[MAX_SPOT_LIGHT];
    uint SpotLightNum;

    Cascade Cascades[4]; // Cascade Count

    mat4 SpotLightViewProj[MAX_SPOT_LIGHT];
} lightData;

float CalcualteDistanceAttenuation(float dist, float range)
{
	if(range <= 0) return 0.0;

	const float d = clamp(1.0 - pow((dist / range), 4.0), 0.0, 1.0);
	return d / (dist * dist);
}

float CalculateAngularAttenuation(vec3 lightDirection, vec3 l, vec2 scaleOffset)
{
  const float cd = dot(lightDirection, l);
  float result = clamp(cd * scaleOffset.x + scaleOffset.y, 0.0, 1.0);
  result *= result;

  return result;
}

float CalculateAttenuation(vec3 pos, vec3 lightPos, float lightRadius)
{
  const float dist = length(lightPos - pos);
  const float atten = CalcualteDistanceAttenuation(dist, lightRadius);
  return atten;
}

vec3 CalculatePointLight(PointLight light, vec3 fragPos, float dotNL, vec3 v, vec3 l, vec3 diffuseColor, float roughness, float metallic, vec3 f0, float occlusion)
{
  const vec3 h = normalize(v + l);

  vec3 result = vec3(1.0);
  
  return result;
}

float CalculateSpotLightAttenuation(vec3 lightDirection, vec3 spotDirection, float innerConeAngle, float outerConeAngle)
{
    const float cosAngle = dot(-lightDirection, normalize(spotDirection));
    const float cosInner = cos(innerConeAngle);
    const float cosOuter = cos(outerConeAngle);

    const float spotAttenuation = smoothstep(cosOuter, cosInner, cosAngle);
    
    return spotAttenuation;
}