param(
  [switch]$Vulkan,
  [switch]$Release
)

$ErrorActionPreference = "Stop"

$buildType = if ($Release) { "Release" } else { "Debug" }
$buildDir = if ($Vulkan) { "build/vulkan" } else { "build/default" }
$enableVulkan = if ($Vulkan) { "ON" } else { "OFF" }

cmake -S . -B $buildDir -DOC_ENABLE_VULKAN=$enableVulkan -DOC_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=$buildType
cmake --build $buildDir --config $buildType
ctest --test-dir $buildDir --output-on-failure -C $buildType

