#define SHADOW_MAP_CASCADE_COUNT 3
#define SHADOW_OPACITY 0.5

#define ambient 0.1

float textureProj(sampler2D shadowMap, vec4 shadowCoord, vec2 offset)
{
    float shadow = 1.0;
    float bias = 0.001;
    const float shadowAmbient = 0.3;

    if (shadowCoord.z > 0.0 && shadowCoord.z < 1.0) {
        const float dist = texture(shadowMap, vec2(shadowCoord.xy + offset)).r;
        if (shadowCoord.w > 0 && dist < shadowCoord.z - bias) {
            shadow = shadowAmbient;
        }
    }
    return shadow;
}


float textureProj(sampler2DArray shadowMap, vec4 shadowCoord, vec2 offset, uint cascadeIndex)
{
  float shadow = 1.0;
  float bias = 0.005;
  const float shadowAmbient = 0.3;

  if (shadowCoord.z > 0.0 && shadowCoord.z < 1.0) {
    const float dist = texture(shadowMap, vec3(shadowCoord.st + offset, cascadeIndex)).r;
    if (shadowCoord.w > 0 && dist < shadowCoord.z - bias) {
      shadow = shadowAmbient;
    }
  }
  return shadow;
}

float filterPCF(sampler2DArray shadowMap, vec4 sc, uint cascadeIndex)
{
  ivec2 texDim = textureSize(shadowMap, 0).xy;
  float scale = 0.75;
  float dx = scale * 1.0 / float(texDim.x);
  float dy = scale * 1.0 / float(texDim.y);

  float shadowFactor = 0.0;
  int count = 0;
  int range = 1;

  for (int x = -range; x <= range; x++) {
    for (int y = -range; y <= range; y++) {
      shadowFactor += textureProj(shadowMap, sc, vec2(dx * x, dy * y), cascadeIndex);
      count++;
    }
  }
  return shadowFactor / count;
}


float calculatePointShadow(vec3 fragPos, vec3 lightPos, float dotNL, samplerCube shadowMap, float radius)
{
    const vec3 fragToLight = fragPos - lightPos;

    const float currentDepth = length(fragToLight);
    const float bias = max(0.05 * (1.0 - dotNL), 0.05);

    float closestDepth = texture(shadowMap, fragToLight).r;
    closestDepth *= radius;

    const float shadow = currentDepth - bias > closestDepth ? 0.0 : 1.0;
  
    return shadow;
}
