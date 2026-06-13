add_library(observable_engine STATIC
  camera/ScaleCamera.cpp
  core/Application.cpp
  jobs/ThreadPool.cpp
  math/Coordinate.cpp
  math/Noise.cpp
  platform/NativeWindow.cpp
  physics/Orbit.cpp
  render/FrameGraph.cpp
  render/NullRenderDevice.cpp
  render/RenderDevice.cpp
  terrain/PlanetHeightfield.cpp
  terrain/PlanetTerrain.cpp
  terrain/PlanetTerrainStreamer.cpp
  universe/GalaxyGenerator.cpp
  universe/StarSystemGenerator.cpp
  universe/UniverseGenerator.cpp
  universe/UniverseStreamer.cpp
  visual/CameraMath.cpp
  visual/SurfaceExplorerRenderer.cpp
  visual/UniverseView.cpp
)

target_include_directories(observable_engine
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_features(observable_engine PUBLIC cxx_std_20)

if (MSVC)
  target_compile_options(observable_engine PRIVATE /W4 /permissive-)
else()
  target_compile_options(observable_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

if (WIN32)
  target_link_libraries(observable_engine PUBLIC User32 Gdi32)
endif()

if (OC_ENABLE_VULKAN)
  if (DEFINED ENV{VULKAN_SDK})
    list(APPEND CMAKE_PREFIX_PATH "$ENV{VULKAN_SDK}")
  endif()
  find_package(Vulkan QUIET)
  if (NOT Vulkan_FOUND)
    message(WARNING "Vulkan SDK not found. Disabling OC_ENABLE_VULKAN. Install the LunarG Vulkan SDK and reconfigure.")
    set(OC_ENABLE_VULKAN OFF CACHE BOOL "Build the Vulkan renderer backend. Requires Vulkan SDK." FORCE)
  endif()
endif()

if (OC_ENABLE_VULKAN)
  target_sources(observable_engine PRIVATE
    render/VulkanExplorerRenderer.cpp
    render/VulkanRenderDevice.cpp
  )
  target_link_libraries(observable_engine PUBLIC Vulkan::Vulkan)
  target_compile_definitions(observable_engine PUBLIC OC_ENABLE_VULKAN=1)

  set(OC_SHADER_OUTPUT_DIR "${CMAKE_BINARY_DIR}/shaders")
  file(MAKE_DIRECTORY "${OC_SHADER_OUTPUT_DIR}")
  target_compile_definitions(observable_engine PRIVATE OC_SHADER_OUTPUT_DIR="${OC_SHADER_OUTPUT_DIR}")

  find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
  set(PLANET_SURFACE_VERT_GLSL "${CMAKE_SOURCE_DIR}/assets/shaders/planet_surface.vert.glsl")
  set(PLANET_SURFACE_FRAG_GLSL "${CMAKE_SOURCE_DIR}/assets/shaders/planet_surface.frag.glsl")
  set(PLANET_SURFACE_VERT_SPV "${OC_SHADER_OUTPUT_DIR}/planet_surface.vert.spv")
  set(PLANET_SURFACE_FRAG_SPV "${OC_SHADER_OUTPUT_DIR}/planet_surface.frag.spv")
  set(TERRAIN_MESH_VERT_GLSL "${CMAKE_SOURCE_DIR}/assets/shaders/terrain_mesh.vert.glsl")
  set(TERRAIN_MESH_FRAG_GLSL "${CMAKE_SOURCE_DIR}/assets/shaders/terrain_mesh.frag.glsl")
  set(TERRAIN_MESH_VERT_SPV "${OC_SHADER_OUTPUT_DIR}/terrain_mesh.vert.spv")
  set(TERRAIN_MESH_FRAG_SPV "${OC_SHADER_OUTPUT_DIR}/terrain_mesh.frag.spv")
  set(SURFACE_INSTANCES_VERT_GLSL "${CMAKE_SOURCE_DIR}/assets/shaders/surface_instances.vert.glsl")
  set(SURFACE_INSTANCES_FRAG_GLSL "${CMAKE_SOURCE_DIR}/assets/shaders/surface_instances.frag.glsl")
  set(SURFACE_INSTANCES_VERT_SPV "${OC_SHADER_OUTPUT_DIR}/surface_instances.vert.spv")
  set(SURFACE_INSTANCES_FRAG_SPV "${OC_SHADER_OUTPUT_DIR}/surface_instances.frag.spv")

  if (GLSLC)
    add_custom_command(
      OUTPUT "${PLANET_SURFACE_VERT_SPV}"
      COMMAND "${GLSLC}" -fshader-stage=vert "${PLANET_SURFACE_VERT_GLSL}" -o "${PLANET_SURFACE_VERT_SPV}"
      DEPENDS "${PLANET_SURFACE_VERT_GLSL}"
      COMMENT "Compiling planet_surface.vert.glsl"
    )
    add_custom_command(
      OUTPUT "${PLANET_SURFACE_FRAG_SPV}"
      COMMAND "${GLSLC}" -fshader-stage=frag "${PLANET_SURFACE_FRAG_GLSL}" -o "${PLANET_SURFACE_FRAG_SPV}"
      DEPENDS "${PLANET_SURFACE_FRAG_GLSL}"
      COMMENT "Compiling planet_surface.frag.glsl"
    )
    add_custom_command(
      OUTPUT "${TERRAIN_MESH_VERT_SPV}"
      COMMAND "${GLSLC}" -fshader-stage=vert "${TERRAIN_MESH_VERT_GLSL}" -o "${TERRAIN_MESH_VERT_SPV}"
      DEPENDS "${TERRAIN_MESH_VERT_GLSL}"
      COMMENT "Compiling terrain_mesh.vert.glsl"
    )
    add_custom_command(
      OUTPUT "${TERRAIN_MESH_FRAG_SPV}"
      COMMAND "${GLSLC}" -fshader-stage=frag "${TERRAIN_MESH_FRAG_GLSL}" -o "${TERRAIN_MESH_FRAG_SPV}"
      DEPENDS "${TERRAIN_MESH_FRAG_GLSL}"
      COMMENT "Compiling terrain_mesh.frag.glsl"
    )
    add_custom_command(
      OUTPUT "${SURFACE_INSTANCES_VERT_SPV}"
      COMMAND "${GLSLC}" -fshader-stage=vert "${SURFACE_INSTANCES_VERT_GLSL}" -o "${SURFACE_INSTANCES_VERT_SPV}"
      DEPENDS "${SURFACE_INSTANCES_VERT_GLSL}"
      COMMENT "Compiling surface_instances.vert.glsl"
    )
    add_custom_command(
      OUTPUT "${SURFACE_INSTANCES_FRAG_SPV}"
      COMMAND "${GLSLC}" -fshader-stage=frag "${SURFACE_INSTANCES_FRAG_GLSL}" -o "${SURFACE_INSTANCES_FRAG_SPV}"
      DEPENDS "${SURFACE_INSTANCES_FRAG_GLSL}"
      COMMENT "Compiling surface_instances.frag.glsl"
    )
    add_custom_target(oc_shaders DEPENDS
      "${PLANET_SURFACE_VERT_SPV}"
      "${PLANET_SURFACE_FRAG_SPV}"
      "${TERRAIN_MESH_VERT_SPV}"
      "${TERRAIN_MESH_FRAG_SPV}"
      "${SURFACE_INSTANCES_VERT_SPV}"
      "${SURFACE_INSTANCES_FRAG_SPV}"
    )
    add_dependencies(observable_engine oc_shaders)
  else()
    message(WARNING "glslc not found; planetary Vulkan shaders must be compiled manually into ${OC_SHADER_OUTPUT_DIR}")
  endif()

  set(OC_PLANET_SURFACE_VERT_SPV "${PLANET_SURFACE_VERT_SPV}" PARENT_SCOPE)
  set(OC_PLANET_SURFACE_FRAG_SPV "${PLANET_SURFACE_FRAG_SPV}" PARENT_SCOPE)
  set(OC_TERRAIN_MESH_VERT_SPV "${TERRAIN_MESH_VERT_SPV}" PARENT_SCOPE)
  set(OC_TERRAIN_MESH_FRAG_SPV "${TERRAIN_MESH_FRAG_SPV}" PARENT_SCOPE)
  set(OC_SURFACE_INSTANCES_VERT_SPV "${SURFACE_INSTANCES_VERT_SPV}" PARENT_SCOPE)
  set(OC_SURFACE_INSTANCES_FRAG_SPV "${SURFACE_INSTANCES_FRAG_SPV}" PARENT_SCOPE)
  set(OC_SHADER_RUNTIME_DIR "${OC_SHADER_OUTPUT_DIR}" PARENT_SCOPE)
else()
  target_compile_definitions(observable_engine PUBLIC OC_ENABLE_VULKAN=0)
endif()
