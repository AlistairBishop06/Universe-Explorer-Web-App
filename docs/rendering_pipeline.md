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

## Current Backend

`RenderDevice` remains the stable headless API. The explorer also has a Win32 Vulkan presentation path used for atmosphere and surface bands. It currently provides:

- Physical/logical device and queue selection
- Win32 surface and swapchain presentation
- Persistent per-frame uniform buffers and synchronization
- Camera-relative procedural planet intersection on the GPU
- Planet-specific terrain, material, atmosphere, lighting, fog, and tone mapping
- Software presentation fallback for non-planetary scale bands

The next renderer work is to move the same terrain profile into streamed cube-sphere meshes, add depth-backed surface objects, and integrate all scale bands into one Vulkan render graph.

## Shaders

The shader files in `assets/shaders` define the current and planned pipeline categories:

- procedural planetary surface and atmosphere rendering
- star field compute expansion
- terrain material evaluation
- volumetric density sampling
