# Rendering Pipeline

The renderer is designed around Vulkan-style explicit resource ownership, even when the null backend is active.

## Planned Frame Order

1. Visibility and scale classification

   Classify objects as galaxy-scale, stellar, planetary, atmosphere, terrain, surface object, or UI. This decides which renderer path owns the representation.

2. GPU-driven culling

   Frustum, horizon, occlusion, and distance culling should produce compact draw lists. Terrain and instance draws should be indirect where practical.

3. Depth prepass and terrain base

   Render local terrain, stations, structures, and large opaque bodies using camera-relative coordinates.

4. Planet atmosphere and oceans

   Atmospheric scattering, cloud layers, ocean BRDF, aerial perspective, and weather volumes are evaluated in planet-local frames.

5. Stellar and galaxy rendering

   Draw stars, coronas, accretion disks, nebulae, dust, and distant galaxies using analytic impostors or raymarching.

6. Volumetrics

   Nebulae, gas giants, clouds, and atmospheric fog use resolution-adaptive raymarching with temporal reprojection.

7. HDR resolve and temporal upscaling

   Tone mapping, bloom, exposure, TAA/TAAU/FSR-style upscaling hooks, and UI composition.

## Starter Backend

`RenderDevice` is the stable API. The null backend records passes and logs frame boundaries. The optional Vulkan backend creates a Vulkan instance and is the place to grow:

- Physical/logical device selection
- Swapchain
- Descriptor allocators
- Render graph resource lifetime
- Shader reflection
- Pipeline cache
- Async compute queues
- Sparse texture and buffer streaming

## Shader Prototypes

The shader files in `assets/shaders` are intentionally simple placeholders. They define the pipeline categories that should become real render features:

- atmosphere scattering
- star field compute expansion
- terrain material evaluation
- volumetric density sampling

