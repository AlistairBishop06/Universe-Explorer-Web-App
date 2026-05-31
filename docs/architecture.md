# Engine Architecture

Observable Cosmos is organized as a simulation engine, not a single gameplay scene. The main rule is that astronomical identity, simulation state, and render-local coordinates are separate concepts.

## Runtime Layers

1. Application shell

   Owns startup, command-line options, module lifetime, frame stepping, and shutdown. The desktop app will eventually host a native window, UI layer, input routing, telemetry overlay, and editor hooks.

2. Core simulation

   Stores entities, high-level object identity, orbital state, generated metadata, and active streaming state. Simulation code works in stable reference frames and double-precision local coordinates, never in GPU float world space.

3. Procedural universe

   Generates galaxy summaries, star catalog windows, star systems, planets, terrain chunks, stations, and future interiors from deterministic seeds. Generation functions are pure where practical so they can run on background threads, GPU compute, or offline tools.

4. Streaming

   Converts observer position, velocity, and view scale into prioritized requests. Nearby terrain patches, star-system details, local structures, volumetrics, and UI search data are generated asynchronously and promoted when complete.

5. Rendering

   Consumes render packets expressed relative to the current camera origin. Render code gets compact float-friendly data after culling and scale selection. It should not own universe generation or object identity.

6. Tooling/editor

   Future C# or Rust utilities can inspect generated content, bake shader variants, validate catalog imports, author city/station grammars, and profile streaming budgets.

## Key Module Contracts

- `math/Coordinate.*`: stable astronomical positions and conversion to camera-relative render coordinates.
- `universe/GalaxyGenerator.*`: deterministic star distributions without storing full galaxies.
- `universe/StarSystemGenerator.*`: plausible planets and orbital layouts from a star seed.
- `terrain/PlanetTerrain.*`: spherical terrain LOD keys and procedural patch data.
- `render/RenderDevice.*`: renderer-independent frame submission.
- `jobs/ThreadPool.*`: background procedural work.
- `ecs/Registry.*`: simulation entity/component storage.

## Data Ownership

- Persistent identity is lightweight: seeds, catalog IDs, hierarchical addresses, orbital elements.
- Dense generated data is transient: terrain meshes, volumetric bricks, city blocks, vegetation clusters.
- GPU resources are renderer-owned and streamable.
- Simulation state is authoritative in CPU double precision or hierarchical integer coordinates.

## Scale Transitions

The engine should not crossfade between disconnected scenes. Instead it changes the active representation:

- Observable universe: sparse catalog proxies and large-scale density fields.
- Galaxy: analytic spiral density, star samples, nebula volumes, galactic center proxy.
- Star system: resolved stars, planets, moons, belts, stations, local dust.
- Planet: atmosphere, terrain quadtree, clouds, ocean, weather fields.
- Surface/interior: local physics frame, collision, structures, caves, cities.

All levels are generated from the same object identity and seeds so transitions can refine detail without invalidating what the player saw at the previous scale.

