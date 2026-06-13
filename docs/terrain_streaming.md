# Terrain Streaming

## Patch Identity

Each terrain patch is addressed by planet seed, cube face, quadtree level, and
two-dimensional tile coordinates. Six normalized cube faces form the planet. Height,
climate, material inputs, normals, and surface-object placement are deterministic
functions of the planet description and spherical sample position.

Shared patch edges evaluate the same global face coordinates. Generated meshes add a
downward skirt on all four edges so temporary parent/child LOD differences do not
expose gaps.

## Selection And Generation

`PlanetTerrainGenerator::selectVisibleLod` starts at all six face roots and applies:

- horizon culling against the observer direction and altitude;
- camera-forward/FOV rejection;
- projected geometric-error refinement;
- maximum level and visible-patch budgets.

`PlanetTerrainStreamer` runs mesh generation through `ThreadPool`. Requests are
prioritized from coarse ancestors toward desired leaves. A ready ancestor remains
renderable while a child is pending, so descent refines an existing planet instead of
swapping to a separate scene. CPU meshes are cached with a configurable limit and
least-recently-used eviction.

## GPU Promotion

Completed visible patches are packed into one host-visible staging buffer per update.
A single transfer command buffer copies the batch into device-local vertex, index, and
instance buffers. The transfer is submitted before the draw on the graphics queue and
is retired by polling its fence on later frames; the CPU does not wait for each upload.

Terrain vertices contain a unit sphere position, generated normal, height, moisture,
temperature, and material blend. The vertex shader reconstructs a camera-relative
planet position without sending astronomical absolute coordinates to the GPU.

## Materials And Objects

The terrain fragment shader performs deterministic world-space procedural material
sampling. Elevation, slope, moisture, temperature, planet type, silicate/ice metadata,
and generated noise blend rock, soil, sand, vegetation, snow, ice, lava, and ocean-floor
colors.

Liquid-compatible planets render a smooth spherical ocean at sea level with Fresnel
reflection, sunlight specular response, animated waves, and atmospheric fog. A moving
deterministic cloud shell is visible from orbit and the ground, and the same coverage
function darkens terrain.

High-detail patches deterministically place vegetation, rocks, and ice formations only
on suitable dry slopes and climates. These are submitted as instanced billboards and
discarded when their projected size is sub-pixel.

## Current Limits

- Skirts cover LOD differences; neighbor balancing and stitched index buffers are not implemented.
- Materials are procedural and world-space, not sparse virtual textures.
- Clouds are a shell approximation, not volumetric weather.
- Oceans do not yet implement shoreline foam, terrain-depth color, or underwater rendering.
- Surface instances are billboards without collision or mesh-LOD assets.
- Patch and instance draw submission is direct; GPU indirect culling is future work.
