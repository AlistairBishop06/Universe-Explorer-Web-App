cmake_minimum_required(VERSION 3.24)

project(ObservableCosmos
  VERSION 0.1.0
  DESCRIPTION "A scalable desktop universe simulation engine foundation"
  LANGUAGES CXX
)

option(OC_ENABLE_VULKAN "Build the Vulkan renderer backend. Requires Vulkan SDK." OFF)
option(OC_BUILD_TESTS "Build deterministic core tests." ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_subdirectory(src/engine)

add_executable(observable_explorer
  src/apps/Explorer/main.cpp
)

target_link_libraries(observable_explorer
  PRIVATE observable_engine
)

if (OC_ENABLE_VULKAN AND TARGET oc_shaders)
  add_custom_command(TARGET observable_explorer POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:observable_explorer>/shaders"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OC_PLANET_SURFACE_VERT_SPV}" "$<TARGET_FILE_DIR:observable_explorer>/shaders/planet_surface.vert.spv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OC_PLANET_SURFACE_FRAG_SPV}" "$<TARGET_FILE_DIR:observable_explorer>/shaders/planet_surface.frag.spv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OC_TERRAIN_MESH_VERT_SPV}" "$<TARGET_FILE_DIR:observable_explorer>/shaders/terrain_mesh.vert.spv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OC_TERRAIN_MESH_FRAG_SPV}" "$<TARGET_FILE_DIR:observable_explorer>/shaders/terrain_mesh.frag.spv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OC_SURFACE_INSTANCES_VERT_SPV}" "$<TARGET_FILE_DIR:observable_explorer>/shaders/surface_instances.vert.spv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OC_SURFACE_INSTANCES_FRAG_SPV}" "$<TARGET_FILE_DIR:observable_explorer>/shaders/surface_instances.frag.spv"
  )
endif()

if (OC_BUILD_TESTS)
  enable_testing()
  add_executable(observable_core_tests
    tests/test_generation.cpp
  )
  target_link_libraries(observable_core_tests PRIVATE observable_engine)
  add_test(NAME observable_core_tests COMMAND observable_core_tests)
endif()
