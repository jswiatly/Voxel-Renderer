cmake_minimum_required(VERSION 3.24)
project(VoxelRenderer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Vulkan REQUIRED COMPONENTS glslc)

include(FetchContent)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.3
)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.92.8-docking
)
FetchContent_Declare(VulkanMemoryAllocator
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG        v3.4.0
)
FetchContent_Declare(tracy
    GIT_REPOSITORY https://github.com/wolfpld/tracy.git
    GIT_TAG        v0.14.1
    GIT_SHALLOW    TRUE
)
FetchContent_Declare(tinyobjloader
    GIT_REPOSITORY https://github.com/tinyobjloader/tinyobjloader.git
    GIT_TAG v2.0.0rc13
)

option(VOXEL_PROFILING "Build with Tracy profiler instrumentation" ON)
set(TRACY_ENABLE ${VOXEL_PROFILING} CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(glfw glm imgui VulkanMemoryAllocator tracy tinyobjloader)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC glfw Vulkan::Vulkan)

add_executable(VoxelRenderer
    src/main.cpp
    src/core/Time.cpp
    src/core/Window.cpp
    src/core/Debug.cpp
    src/core/VulkanContext.cpp
    src/renderer/Vertex.cpp
    src/scene/Sky.cpp
    src/scene/Terrain.cpp
    src/core/Swapchain.cpp
    src/core/Texture.cpp
    src/core/InputHandler.cpp
    src/core/Pipeline.cpp
    src/core/Mesh.cpp
    src/core/ImGuiLayer.cpp
    src/core/Renderer.cpp
    src/core/Engine.cpp
    src/scene/Skybox.cpp
    src/scene/Water.cpp
    src/scene/PlayerBlock.cpp
    src/scene/World.cpp
    src/scene/PlayerController.cpp
    src/worldgen/TerrainGeneratorNew.cpp
    src/worldgen/FeatureGenerator.cpp
    src/worldgen/ImprovedPerlin.cpp
    src/worldgen/OctavePerlin.cpp
    src/worldgen/SurfaceGenerator.cpp
    src/worldgen/CaveGenerator.cpp
    src/tools/Benchmark.cpp
    src/scene/Entity.cpp
    src/scene/ObjLoader.cpp
)

target_include_directories(VoxelRenderer PRIVATE src)

target_link_libraries(VoxelRenderer PRIVATE
    Vulkan::Vulkan
    glfw
    glm::glm
    imgui
    GPUOpen::VulkanMemoryAllocator
    Tracy::TracyClient
    tinyobjloader
)

find_program(CLANG_UML_EXECUTABLE NAMES clang-uml clang-uml.exe HINTS
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/clang-uml/bin"
    "$ENV{ProgramFiles}/clang-uml/bin"
)

if(CLANG_UML_EXECUTABLE)
    add_custom_target(uml
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/docs/diagrams
        COMMAND ${CLANG_UML_EXECUTABLE} --config ${CMAKE_CURRENT_SOURCE_DIR}/.clang-uml --progress
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM
    )

    add_custom_target(uml-mermaid
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/docs/diagrams
        COMMAND ${CLANG_UML_EXECUTABLE} --config ${CMAKE_CURRENT_SOURCE_DIR}/.clang-uml --progress --generator mermaid
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM
    )
endif()

set(SHADER_OUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)

add_custom_command(
    OUTPUT ${SHADER_OUT_DIR}/vert.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
    COMMAND Vulkan::glslc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/shader.vert -o ${SHADER_OUT_DIR}/vert.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/shader.vert
    COMMENT "Compiling shader.vert"
)
add_custom_command(
    OUTPUT ${SHADER_OUT_DIR}/frag.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
    COMMAND Vulkan::glslc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/shader.frag -o ${SHADER_OUT_DIR}/frag.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/shader.frag
    COMMENT "Compiling shader.frag"
)

add_custom_command(
    OUTPUT ${SHADER_OUT_DIR}/sky_vert.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
    COMMAND Vulkan::glslc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/sky.vert -o ${SHADER_OUT_DIR}/sky_vert.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/sky.vert
    COMMENT "Compiling sky.vert"
)

add_custom_command(
    OUTPUT ${SHADER_OUT_DIR}/sky_frag.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
    COMMAND Vulkan::glslc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/sky.frag -o ${SHADER_OUT_DIR}/sky_frag.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/sky.frag
    COMMENT "Compiling sky.frag"
)

add_custom_command(
    OUTPUT ${SHADER_OUT_DIR}/water_vert.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
    COMMAND Vulkan::glslc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/water.vert -o ${SHADER_OUT_DIR}/water_vert.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/water.vert
    COMMENT "Compiling water.vert"
)

add_custom_command(
    OUTPUT ${SHADER_OUT_DIR}/water_frag.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
    COMMAND Vulkan::glslc ${CMAKE_CURRENT_SOURCE_DIR}/shaders/water.frag -o ${SHADER_OUT_DIR}/water_frag.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/water.frag
    COMMENT "Compiling water.frag"
)

add_custom_target(Shaders DEPENDS
    ${SHADER_OUT_DIR}/vert.spv ${SHADER_OUT_DIR}/frag.spv
    ${SHADER_OUT_DIR}/sky_vert.spv ${SHADER_OUT_DIR}/sky_frag.spv
    ${SHADER_OUT_DIR}/water_vert.spv ${SHADER_OUT_DIR}/water_frag.spv)
add_dependencies(VoxelRenderer Shaders)

add_custom_command(TARGET VoxelRenderer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${SHADER_OUT_DIR}
        $<TARGET_FILE_DIR:VoxelRenderer>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/textures
        $<TARGET_FILE_DIR:VoxelRenderer>/textures
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/fonts
        $<TARGET_FILE_DIR:VoxelRenderer>/fonts
)
