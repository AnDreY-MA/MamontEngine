#version 460

#include "include/input_structures.glsl"
#include "include/pbr.glsl"
#include "include/Shadow.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inTangent;
layout(location = 5) in vec3 inViewPos;

layout(location = 0) out vec4 outFragColor;

const mat4 biasMat = mat4(
    0.5, 0.0, 0.0, 0.0,
    0.0, 0.5, 0.0, 0.0,
    0.0, 0.0, 1.0, 0.0,
    0.5, 0.5, 0.0, 1.0
);

vec3 CalculalteNormal(uint hasNormalMap)
{
  if (hasNormalMap == 0)
  {
    return normalize(inNormal);
  }
  const vec4 texel = texture(bindlessTextures[nonuniformEXT(hasNormalMap)], inUV);
  vec3 tangent_normal = texel.xyz;
  if (texel.w > 0.999)
  {
    tangent_normal = tangent_normal * 2.0 - 1.0;
  }
  else
  {
    tangent_normal.xy = texel.xw * 2.0 - 1.0;
    tangent_normal.z = sqrt(1 - dot(tangent_normal.xy, tangent_normal.xy));
  }

  vec3 q1 = dFdx(inPos);
  vec3 q2 = dFdx(inPos);
  vec2 st1 = dFdx(inUV);
  vec2 st2 = dFdx(inUV);

  const vec3 N = normalize(inNormal);
  const vec3 T = normalize(q1 * st2.t - q2 * st1.t);
  const vec3 B = normalize(cross(N, T));
  const mat3 TBN = mat3(T, B, N);

  return normalize(TBN * tangent_normal);
  //return vec3(1.f);
}

void main()
{
    MaterialBuffer matbuffer = MaterialBuffer(PushConstants.materialBuffer + PushConstants.materialIndex);
    const MaterialData materialData = matbuffer.materials;

    const vec3 N = CalculalteNormal(materialData.NormalTextureIndex);

    const vec3 viewDirection = normalize(PushConstants.sceneData.cameraPosition - inPos);
    const vec3 R = reflect(-viewDirection, N);

    const vec4 baseColorTexture = texture(bindlessTextures[nonuniformEXT(materialData.BaseColorTextureIndex)], inUV);
    const vec3 albedo = srgbToLinear(baseColorTexture.rgb * materialData.colorFactors.rgb * inColor.rgb);

    const vec4 baseColor = baseColorTexture * materialData.colorFactors * inColor;

    const vec4 metallicRoughness = texture(bindlessTextures[nonuniformEXT(materialData.MetalRoughTextureIndex)], inUV);
    const float metallic = metallicRoughness.b * materialData.metallicFactor;
    const float roughness = clamp(metallicRoughness.g * materialData.roughnessFactor, 0.089, 1.0);
    const float alphaRoughness = roughness * roughness;


    const vec3 F0 = mix(vec3(0.04), albedo, metallic);

    const vec3 specularColor = mix(F0, albedo, metallic);

    const float reflectance = max(max(specularColor.r, specularColor.g), specularColor.b);
    const float reflectance90 = clamp(reflectance * 25.0, 0.0, 1.0);
    const vec3 specularEnviromentR0 = specularColor.rgb;
    const vec3 specularEnviromentR90 = vec3(1.0, 1.0, 1.0) * reflectance90;
    const vec3 diffuseColor = albedo * (vec3(1.0) - F0) * (1.0 - metallic);

    PBRData pbrData;
    pbrData.N = N;
  
    pbrData.roughness = roughness;
    pbrData.metallic = metallic;
    pbrData.alphaRoughness = alphaRoughness;
    pbrData.albedo = albedo;
    pbrData.reflectance0 = specularEnviromentR0;
    pbrData.reflectance90 = specularEnviromentR90;
    pbrData.diffuseColor = diffuseColor;
    pbrData.specularColor = specularColor;
    pbrData.F0 = F0;

    vec3 lightColor = vec3(0.0);

    // Direction Light
    if (bool(lightData.IsActive))
    {
        //const uint cascadeIndex = GetCascadeIndex(inViewPos);

        uint cascadeIndex = 0;
        for (uint i = 0; i < SHADOW_MAP_CASCADE_COUNT - 1; ++i)
        {
            if (inViewPos.z < lightData.Cascades[i].DepthSplit)
            {
                cascadeIndex = i + 1;
            }
        }

        const vec3 l = normalize(-lightData.DirectLight.Direction);

        const vec3 H = normalize(viewDirection + l);
        const float dotNL = clamp(dot(N, l), 0.001, 1.0);

        const vec4 shadowCoord = (biasMat * lightData.Cascades[cascadeIndex].ProjView) * vec4(inPos, 1.0);

        const float shadow = filterPCF(shadowMap,  shadowCoord / shadowCoord.w, cascadeIndex);
        float atten = 1.0;
        lightColor +=
            (GetLightContribution(pbrData, N, viewDirection, l, H, lightData.DirectLight.Color)) * ( atten * dotNL * shadow);

        const float dotNV = abs(dot(N, viewDirection));
        const vec3 ibl = GetIBLContribution(pbrData, N, R, lightData.DirectLight.Color, dotNV, samplerBRDFLUT, samplerPrefilteredMap, irradianceMap);

        lightColor += ibl;
    }

    for (uint i = 0; i < lightData.PointLightNum; ++i)
    {
        const PointLight pointLight = lightData.PointLights[i];
        const float attenuation = pointLight.Attenuation;
        const vec3 c = pointLight.Color;
        const vec3 l = normalize(pointLight.Position - inPos);

        const vec3 H = normalize(viewDirection + l);

        const float dotNL = clamp(dot(N, l), 0.001, 1.0);

        const float shadow = calculatePointShadow(inPos, pointLight.Position, dotNL, pointLightShadowSamplers[i], pointLight.Radius);
        const float atten = CalculateAttenuation(inPos, pointLight.Position, pointLight.Radius) * attenuation;

        lightColor += (GetLightContribution(pbrData, N, viewDirection, l, H, c)) * (atten * dotNL * shadow);
    }

    for (uint i = 0; i < lightData.SpotLightNum; ++i)
    {
        const SpotLight spotLight = lightData.SpotLights[i];

        const vec3 toLight = spotLight.Position - inPos;
        const float dist = distance(spotLight.Position, inPos);
        const vec3 L = normalize(toLight);
        
        const float angularAttenuation = CalculateSpotLightAttenuation(L, spotLight.Direction, spotLight.InnerAngle, spotLight.OuterAngle);

        const float distanceAttenuation = CalcualteDistanceAttenuation(dist, spotLight.Radius);

        const vec4 shadowCoord = (biasMat * lightData.SpotLightViewProj[i]) * vec4(inPos, 1.0);
        const float shadow = textureProj(spotShadowMap[i], shadowCoord / shadowCoord.w, vec2(0.0));

        const vec3 H = normalize(viewDirection + L);
        const float dotNL = clamp(dot(N, L), 0.001, 1.0);

        lightColor += GetLightContribution(pbrData, N, viewDirection, L, H, spotLight.Color) * (distanceAttenuation * angularAttenuation * dotNL * shadow);

    }

    //lightColor += prefilteredColor;
    if (materialData.EmmisiveTextureIndex != 0)
    {
        const vec4 emissive = texture(bindlessTextures[nonuniformEXT(materialData.EmmisiveTextureIndex)], inUV);
        lightColor += emissive.rgb;
    }

    vec3 finalColor = lightColor;
    finalColor = ACESTonemap(finalColor);
    finalColor = gammaCorrect(finalColor, GAMMA);

    outFragColor = vec4(finalColor, baseColor.a);

}
