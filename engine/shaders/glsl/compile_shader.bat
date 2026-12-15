@echo off
REM 手动编译 shader (CMake 构建时会自动执行同样的命令)
REM 输出到 ../, 运行时读取的是 engine/shaders/*.spv

C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O mesh.vert -o ../mesh_vert.spv
C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O mesh_gbuffer.frag -o ../mesh_gbuffer_frag.spv

C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O deferred_lighting.vert -o ../deferred_lighting_vert.spv
C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O deferred_lighting.frag -o ../deferred_lighting_frag.spv

REM 透明材质的前向渲染
C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O forward_lighting.frag -o ../forward_lighting_frag.spv

REM 方向光阴影 (depth-only)
C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O direct_light_shadow.vert -o ../direct_light_shadow_vert.spv
C:/VulkanSDK/1.4.341.1/Bin/glslc.exe -O direct_light_shadow.frag -o ../direct_light_shadow_frag.spv

pause
