# Development Roadmap

## Milestone 0: Foundation

- Buildable C++20 engine library and explorer executable.
- Hierarchical coordinate system and camera-relative render conversion.
- ECS skeleton.
- Thread pool.
- Deterministic galaxy and star-system generation.
- Planet terrain LOD keys and procedural patch generation.
- Renderer interface with null backend and optional Vulkan instance bootstrap.

## Milestone 1: MVP Explorer

- Native desktop window and input.
- Vulkan swapchain and HDR render target.
- Free-flight camera with speed scaling from walking to superluminal travel.
- Star field renderer from generated galaxy samples.
- Resolved star-system view with planets and orbits.
- Search/bookmark/teleport command palette.
- Basic time controls.

## Milestone 2: Planetary Landing

- GPU procedural planetary surface and atmosphere pass.
- Planet-local free-flight camera and terrain clearance.
- Climate/material-driven deterministic terrain profiles.
- Stable target tracking through orbit-to-surface travel.
- Cube-sphere terrain mesh generation.
- Crack-free quadtree LOD.
- Horizon and frustum culling.
- Procedural terrain materials and normals.
- Atmosphere and ocean rendering.
- Asynchronous patch streaming, cache budgets, and GPU staging uploads.
- Deterministic surface-object instancing and streaming diagnostics.
- Smooth transition from orbit to surface.
- Body-local gravity and walking/flying controls.

## Milestone 3: Advanced Generation

- Nebula volumes and dust lanes.
- Gas giant raymarching.
- Volumetric weather fields and cloud simulation beyond the current cloud shell.
- Mesh-based biome and vegetation rendering beyond current billboard instances.
- Asteroid belts, rings, cometary objects.
- Procedural cities, caves, stations, and megastructure grammars.
- Scientific information panels backed by generated metadata.

## Milestone 4: High-End Rendering

- GPU-driven draw submission.
- Async compute terrain/material generation.
- Temporal antialiasing and upscaling.
- Black-hole lensing approximation.
- Star coronas and accretion disks.
- Sparse virtual textures for terrain.
- Volumetric temporal reprojection.

## Milestone 5: Tooling

- C# or Rust catalog/import tools.
- Shader build pipeline.
- Generated-content inspector.
- LOD and streaming profiler.
- Asset validation and packaging.
- Editor panels for biome, city, station, and material grammars.

## Multiplayer Expansion Ideas

- Deterministic shared universe seeds.
- Server-authoritative discoveries, bookmarks, and constructed structures.
- Interest management by hierarchical coordinate frames.
- Snapshot replication in local frames.
- Async persistence for named systems, cities, stations, and player-built objects.

## Major Risks

- Precision bugs between nested frames.
- Terrain LOD cracks and popping during high-speed descent.
- Procedural generation costs exceeding streaming budgets.
- GPU memory pressure from terrain, atmospheres, and volumetrics.
- Scientific plausibility drifting into arbitrary content without validation.
- UI complexity around searching and navigating astronomical hierarchies.
