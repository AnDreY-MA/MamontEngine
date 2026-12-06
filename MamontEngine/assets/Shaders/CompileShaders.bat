cd /D "%~dp0"
set mypath =%cd%
@echo Compiling shaders in %mypath% to spv

set D:/Apps/VulkandSDK/bin/glslc.exe

glslc.exe -fshader-stage=frag mesh_frag.glsl -o mesh_frag.spv
glslc.exe -fshader-stage=vert mesh_vert.glsl -o mesh_vert.spv

glslc.exe -fshader-stage=frag point_light_shadow.frag -o point_light_shadow.frag.spv
glslc.exe -fshader-stage=vert point_light_shadow.vert -o point_light_shadow.vert.spv

glslc.exe -fshader-stage=frag cascade_shadow.frag -o cascade_shadow.frag.spv
glslc.exe -fshader-stage=vert cascade_shadow.vert -o cascade_shadow.vert.spv

glslc.exe -fshader-stage=frag spot_shadow.frag -o spot_shadow.frag.spv
glslc.exe -fshader-stage=vert spot_shadow.vert -o spot_shadow.vert.spv

glslc.exe -fshader-stage=frag debug_draw.frag -o debug_draw.frag.spv
glslc.exe -fshader-stage=vert debug_draw.vert -o debug_draw.vert.spv

glslc.exe -fshader-stage=frag skybox.frag -o skybox.frag.spv
glslc.exe -fshader-stage=vert skybox.vert -o skybox.vert.spv

glslc.exe -fshader-stage=frag prefilterenvmap.frag -o prefilterenvmap.frag.spv
glslc.exe -fshader-stage=vert filtercube.vert -o filtercube.vert.spv

glslc.exe -fshader-stage=frag genbrdflut.frag -o genbrdflut.frag.spv
glslc.exe -fshader-stage=vert genbrdflut.vert -o genbrdflut.vert.spv

pause