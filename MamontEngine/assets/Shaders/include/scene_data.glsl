#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require

struct SceneData
{
	mat4 view;
  mat4 proj;
  mat4 viewproj;
  vec3 cameraPosition;

  float farPlane;
};

layout(buffer_reference, scalar) readonly buffer SceneDataBuffer {
  mat4 view;
  mat4 proj;
  mat4 viewproj;
  vec3 cameraPosition;

  float farPlane;
} sceneDataBuffer;