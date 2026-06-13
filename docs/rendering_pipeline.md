# Rendering Pipeline

The renderer uses Vulkan-style explicit resource ownership while preserving the null
and Win32 software paths for headless operation and fallback rendering.

## Frame Order

1. Visibility and scale classification

   Classify objects as galaxy-scale, stellar, planetary, atmosphere, terrain, surface
   object, or UI. This decides which renderer path owns the representation.

2. Terrain visibility and streaming

   CPU quadtree selection applies horizon/frustum tests and screen-space error.
   Missing patches are generated asynchronously, with ready ancestors used until their
   descendants arrive.

3. Background planet pass

   Render atmosphere, liquid ocean, cloud shell, and gas-giant backgrounds. The pass
   writes analytic depth for spherical surfaces so terrain can correctly replace the
   sea-level sphere where land rises above it.

4. Terrain and surface objects

   Draw indexed camera-relative cube-sphere patches with depth testing, followed by
   deterministic instanced vegetation, rocks, and ice formations.

5. Software HUD composition

   The native overlay displays navigation data and terrain streaming diagnostics.

## Current Vulkan Backend

`RenderDevice` remains the stable headless API. The explorer has a Win32 Vulkan
presentation path for atmosphere and surface bands with:

- physical/logical device and queue selection;
- Win32 surface and swapchain presentation;
- persistent per-frame uniform buffers and synchronization;
- per-swapchain depth images and depth-tested terrain/object pipelines;
- camera-relative indexed cube-sphere terrain rendering;
- batched staging uploads into device-local vertex/index/instance buffers;
- procedural terrain materials and generated normals;
- spherical oceans with Fresnel/specular response and animated waves;
- deterministic moving cloud coverage and terrain cloud shadows;
- instanced surface objects with projected-size culling;
- patch, cache, job, triangle, instance, and frame-time diagnostics;
- software presentation fallback for non-planetary scale bands.

Terrain is generated off the render thread. The render thread promotes completed
meshes, builds one staging batch for newly visible patches, and submits one transfer
command buffer before the frame draw on the same graphics queue. Transfer fences are
polled on later frames; the CPU does not wait for each upload. `vkDeviceWaitIdle` is
limited to resize and shutdown.

## Shaders

The current shader groups in `assets/shaders` are:

- `planet_surface.*`: atmosphere, ocean, cloud-shell, and gas-giant background;
- `terrain_mesh.*`: streamed terrain projection and world-space material evaluation;
- `surface_instances.*`: deterministic billboard surface objects.

The next renderer work is neighbor-balanced LOD/stitch variants, a persistent upload
ring, GPU indirect patch/instance culling, sparse virtual textures, volumetric clouds,
shoreline/underwater rendering, and integration of every scale band into one Vulkan
render graph.
