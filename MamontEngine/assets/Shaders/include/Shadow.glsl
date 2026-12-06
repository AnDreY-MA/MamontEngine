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

float filterPCF(sampler2DArrayShadow shadowMap, vec2 uv, float referenceDepth, uint cascadeIndex)
{
    if (any(greaterThan(abs(uv - 0.5), vec2(0.5)))) {
        return 1.0; 
    }

    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0).xy);
    float scale    = 1.5; // радиус 3x3; для 4x4 используйте 2.0
    vec2  step     = texelSize * scale;

    float sum   = 0.0;
    int   count = 0;

    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(float(x), float(y)) * step;

            sum += texture(shadowMap,
                           vec4(uv + offset, float(cascadeIndex), referenceDepth));
            ++count;
        }
    }

    return sum / float(count);
}

const float POINT_SHADOW_NEAR = 0.05;

float calculatePointShadow(vec3 fragPos, vec3 lightPos, float dotNL, samplerCube shadowMap, float radius)
{
    
    const vec3 fragToLight = fragPos - lightPos;
    const float radialDistance = length(fragToLight);
    if(radialDistance >= radius) return 1.0;

    const float faceDepth = max(
        max(abs(fragToLight.x), abs(fragToLight.y)),
        abs(fragToLight.z)
    );

    if (faceDepth <= POINT_SHADOW_NEAR)
        return 1.0;

    const float receiverDepth =
        (radius / (radius - POINT_SHADOW_NEAR)) *
        (1.0 - POINT_SHADOW_NEAR / faceDepth);

    const float closestDepth =
        texture(shadowMap, fragToLight).r;

    const float bias = 0.0001;

    const float resultShadow = receiverDepth - bias > closestDepth ? 0.0 : 1.0;

    return resultShadow;
}