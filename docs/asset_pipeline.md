# Asset Pipeline

Most content should be generated, but the engine still needs a professional asset pipeline.

## Static Inputs

- Scientific catalogs: stars, exoplanets, galaxies, nebulae, named bodies.
- Shader sources and compiled variants.
- Fonts, UI icons, color maps, material lookup tables.
- Hand-authored grammar packs for architecture, stations, cities, and interiors.

## Generated Outputs

- Terrain height/material tiles.
- Volumetric density bricks.
- Star and galaxy impostor buffers.
- Procedural city/station block caches.
- Search indexes and metadata caches.

## Future Tooling

The `tools/asset_pipeline` folder is reserved for a C# or Rust CLI that can:

- Import catalog data into stable binary chunks.
- Compile shader permutations.
- Validate deterministic generation outputs.
- Build virtual texture pages.
- Package grammar libraries.
- Produce regression fixtures for streaming tests.

