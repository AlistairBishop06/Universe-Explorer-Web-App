# Coordinate Precision Strategy

The engine uses a hierarchical floating-origin model:

- Large position is stored as integer sectors.
- Fine position is stored as double-precision local meters inside a sector.
- Rendering receives camera-relative coordinates only.
- Simulation systems can attach objects to nested reference frames: galaxy, star system, body orbit, body-fixed surface, interior cell.

## Default Sector Size

The starter code uses one light-year sectors. A 64-bit signed sector index covers vastly beyond the observable universe while keeping local double precision usable for sub-meter work inside the sector. Planetary and surface systems add smaller local frames rather than relying on one universal coordinate for every calculation.

```text
UniversalPosition
  sector: int64 x/y/z, measured in light-year cells
  local:  double x/y/z meters, normalized around the cell center
```

## Render Conversion

Every frame, render packets are converted using:

```text
relative = (object.sector - camera.sector) * sectorSize + object.local - camera.local
```

Only nearby objects are submitted as ordinary meshes. Distant stars, galaxies, and nebulae use specialized impostor, analytic, or raymarched representations. This prevents large absolute positions from entering GPU float transforms.

## Rebase Rules

- The camera position is normalized whenever local meters leave the sector half-extent.
- Planetary terrain uses body-local frames centered on a body anchor.
- Surface walking uses a tangent-frame origin that can be shifted frequently without affecting the parent astronomical position.
- Interior generation uses cell coordinates relative to a structure anchor.

## Why This Is Not Just Double Precision Everywhere

Double precision can represent astronomical distances, but subtracting two huge values to produce a meter-scale render coordinate loses detail. The engine stores big and small terms separately and subtracts them before float conversion. GPU data should be local, compact, and explicitly tied to the current observer frame.

