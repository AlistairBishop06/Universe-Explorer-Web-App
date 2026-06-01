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
  terrain/PlanetTerrain.cpp
  universe/GalaxyGenerator.cpp
  universe/StarSystemGenerator.cpp
  universe/UniverseGenerator.cpp
  universe/UniverseStreamer.cpp
  visual/CameraMath.cpp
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
  find_package(Vulkan REQUIRED)
  target_sources(observable_engine PRIVATE render/VulkanRenderDevice.cpp)
  target_link_libraries(observable_engine PUBLIC Vulkan::Vulkan)
  target_compile_definitions(observable_engine PUBLIC OC_ENABLE_VULKAN=1)
else()
  target_compile_definitions(observable_engine PUBLIC OC_ENABLE_VULKAN=0)
endif()
