#version 460

#include "include/input_structures.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in flat uint inTextureIndex;

void main()
{
    /*const float alpha = texture(bindlessTextures[nonuniformEXT(inTextureIndex)], inUV).a;
    if (alpha < 0.5) {
        discard;
    }*/
}