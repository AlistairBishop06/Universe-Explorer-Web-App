# Observable Cosmos

Observable Cosmos is a C++ engine foundation for a desktop universe simulator inspired by large-scale space exploration software, while staying legally distinct. The current deliverable is not a finished Space Engine clone; it is a buildable foundation with the core architecture, deterministic generation, precision model, streaming seams, terrain LOD scaffolding, and renderer abstractions needed to grow into that class of application.

## Architectural Goals

- C++20 core with data-oriented modules and explicit ownership.
- Vulkan-first renderer interface, with an optional Vulkan backend and a null backend for portable core development.
- Entity component system for simulation state.
- Deterministic procedural universe generation from stable 64-bit seeds.
- Hierarchical astronomical coordinates with floating-origin render conversion.
- Background generation and streaming through a job system.
- Planet terrain based on spherical cube-face quadtrees.
- Clear module boundaries for physics, generation, rendering, streaming, terrain, camera, tooling, and editor work.

## Build

```powershell
cmake -S . -B build/default -DOC_ENABLE_VULKAN=ON -DOC_BUILD_TESTS=ON
cmake --build build/default --config Debug
ctest --test-dir build/default -C Debug --output-on-failure
```

This requires the Vulkan SDK, including `glslc`, for the GPU planetary renderer. A software-only build remains available:

```powershell
cmake -S . -B build/software -DOC_ENABLE_VULKAN=OFF -DOC_BUILD_TESTS=ON
cmake --build build/software --config Debug
```

The starter executable is `observable_explorer`. By default it opens a native Windows visual explorer window backed by the deterministic universe generator. Use `--headless` to run the original bootstrap pass that initializes the engine, generates a deterministic galaxy sample, creates a star system, evaluates terrain LOD, and records renderer frame passes.

## Run

```powershell
.\build\default\bin\Debug\observable_explorer.exe
```

Useful options:

```powershell
.\build\default\bin\Debug\observable_explorer.exe --stars 8192 --seed 42 --width 1600 --height 900
.\build\default\bin\Debug\observable_explorer.exe --vulkan
.\build\default\bin\Debug\observable_explorer.exe --software
.\build\default\bin\Debug\observable_explorer.exe --headless
```

Current visual controls:

- `W` / `S`: fly forward/back through the current scale band
- `A` / `D`: strafe relative to the camera
- `Space` / `Ctrl`: move along local planetary up/down near a surface
- hold right mouse and drag, or use arrow keys: look around
- `Q` / `E`: cycle galaxies in universe view, systems in galaxy view, or planets in system/orbit view
- `T`: smooth travel toward the selected target
- `1` / `2` / `3` / `4` / `5` / `6`: travel to universe, galaxy, star-system, planetary orbit, atmosphere, or surface scale
- `P` or the HUD button: pause/resume simulation time
- mouse wheel: adjust camera speed
- `R`: reset view
- `Esc`: close

Scale behavior:

- The top-level view now renders thousands of deterministic galaxy proxies across a large universe-scale volume.
- Flying or travelling into a selected galaxy switches to the detailed generated star catalog for that galaxy.
- Flying near any generated star dot now resolves that star into a deterministic solar system.
- Inside a resolved system, flying near a planet makes that planet the active planetary target.
- The transition is representation-based: galaxy proxy to generated galaxy star field to star-system orbits to planet-scale sphere, atmosphere, and ground-level view.
- Atmosphere and surface bands use a Vulkan swapchain and a camera-relative procedural planet shader rather than the old CPU block renderer.
- Surface terrain is deterministic per planet and varies with radius/gravity, planet material class, silicate and ice fractions, temperature, hydrosphere, atmosphere, and precipitation.
- Planetary travel keeps the selected galaxy/system/planet locked and follows its live orbit during descent.

Current limitations:

- Galaxy and star-system views still use the Win32 software presenter; Vulkan currently owns atmosphere and surface rendering.
- Surface terrain is a GPU-evaluated implicit heightfield. Crack-free cube-sphere mesh streaming, virtual textures, vegetation, structures, and wheel/foot collision are future milestones.
- Atmospheres include density-based scattering and aerial fog, but clouds, weather simulation, ocean waves, and physically calibrated multi-scattering are not implemented.
- Surface exploration is a free-flight camera with terrain clearance, not a character walking or vehicle simulation.

## Folder Structure

```text
assets/
  data/                 Static catalog and generated cache placeholders
  shaders/              GLSL shader prototypes for future Vulkan pipelines
cmake/                  CMake helper modules
docs/                   Architecture, roadmap, precision, rendering notes
scripts/                Developer build scripts
src/
  apps/Explorer/        Desktop explorer bootstrap application
  editor/               Future editor/tooling shell
  engine/
    camera/             Scale-aware flight camera
    core/               Application, config, logging, common types
    ecs/                ECS registry skeleton
    jobs/               Thread pool for background generation
    math/               Units, vectors, deterministic RNG, coordinates, noise
    physics/            Orbital mechanics approximations
    render/             Renderer interface, frame graph, null/Vulkan backends
    terrain/            Planetary terrain LOD and procedural patch generation
    universe/           Galaxy, star, planet, and streaming systems
tests/                  Determinism and scale-system smoke tests
tools/asset_pipeline/   Offline asset pipeline notes and future CLI location
```

## Current Scope

Implemented starter systems:

- Hierarchical coordinate strategy using integer light-year sectors plus local double-precision meters.
- Floating-origin render conversion relative to the active observer.
- ECS registry with type-erased component storage.
- Thread pool suitable for asynchronous streaming jobs.
- Deterministic spiral galaxy star sampling.
- Stellar classification and plausible mass/radius/luminosity ranges.
- Star-system generation with habitable-zone-aware planet placement.
- Keplerian orbit approximation.
- Planetary cube-sphere quadtree LOD selection and procedural height samples.
- Win32 Vulkan swapchain renderer for procedural atmosphere and surface exploration.
- Deterministic climate/material-driven terrain shared by camera collision and GPU rendering.

The hard parts are deliberately represented as expandable interfaces rather than toy tricks: windowing, swapchain management, GPU-driven draw submission, atmospheric scattering, volumetrics, black-hole lensing, city/interior generation, and multiplayer are planned in the roadmap.

## Design Notes

- [Architecture](docs/architecture.md)
- [Coordinate Precision Strategy](docs/precision_strategy.md)
- [Rendering Pipeline](docs/rendering_pipeline.md)
- [Development Roadmap](docs/roadmap.md)
- [Asset Pipeline](docs/asset_pipeline.md)
