# Particle Life

A small **particle-life** simulation written in modern C++ with [SFML 3](https://www.sfml-dev.org/),
built as a hands-on way to learn C++, CMake, and CUDA. Many simple particles, a
handful of "species", and a single asymmetric attraction matrix are enough to
produce surprisingly lifelike, self-organising behaviour.

It ships with two interchangeable simulation backends:

- **CPU** — a uniform spatial grid (neighbourhood search).
- **GPU** — the same grid ported to **CUDA**, for hundreds of thousands of particles.

Switch between them live with a keypress and watch the title bar.

<!-- ------------------------------------------------------------------ -->
<!-- FIGURE PLACEHOLDER                                                  -->
<!-- Replace with docs/preview.gif (preferred) or docs/preview.png.      -->
<!-- It should show:                                                     -->
<!--   * the simulation window mid-run, with several coloured species    -->
<!--     forming clusters / chasing patterns (not a uniform soup),       -->
<!--   * the title bar visible, showing the active backend               -->
<!--     e.g. "Particle Life  -  GPU (CUDA, grid)",                      -->
<!--   * ideally an animated GIF (a few seconds) so the motion and       -->
<!--     self-organisation are visible, not just a static frame.         -->
<!-- ------------------------------------------------------------------ -->
![Particle Life preview](docs/preview.gif)

---

## How it works

Each particle has a **type** (colour). For every ordered pair of types `(i, j)`
an **attraction matrix** entry says how strongly type `i` is pulled toward type
`j` — positive attracts, negative repels. The matrix is **not symmetric**, so
red can chase blue while blue flees red. That asymmetry is what creates motion.

Forces act only within a radius `rMax`, with a short-range repulsive core (so
particles never collapse into a point). The world is a **torus**: it wraps
seamlessly at every edge.

---

## Requirements

| Component | Notes |
|-----------|-------|
| **CMake** ≥ 3.21 | build system |
| **Visual Studio 2022** (or Build Tools) | MSVC host compiler |
| **vcpkg** | fetches SFML + nlohmann-json (via the manifest `vcpkg.json`) |
| **CUDA Toolkit** ≥ 12 | only needed for the GPU backend |

Set the `VCPKG_ROOT` environment variable to your vcpkg checkout so the preset
can find its toolchain file.

---

## Build

```bash
# Configure (downloads dependencies via vcpkg on first run)
cmake --preset default

# Build
cmake --build build --config Debug      # or: --config Release for performance
```

The executable is written to `build/Debug/particle_life.exe`.

> **GPU note.** The build targets CUDA architecture `89` (Ada / RTX 40-series).
> If your GPU differs, change `CMAKE_CUDA_ARCHITECTURES` in `CMakeLists.txt`
> (e.g. `86` for RTX 30-series), or set it to `native` to auto-detect.
>
> On VS **Build Tools** the CUDA toolkit path is pinned in `CMakePresets.json`
> via `"toolset": "cuda=..."`; update that line if your CUDA version changes.

---

## Run

```bash
./build/Debug/particle_life.exe                 # uses config.json
./build/Debug/particle_life.exe my-config.json  # or a custom config
```

### Controls

| Key | Action |
|-----|--------|
| `Space` | pause / resume |
| `R` | new random world (fresh attraction matrix + positions) |
| `N` | re-scatter particles (keep the matrix) |
| `G` | toggle **CPU ⇄ GPU** backend |
| `L` | reload `config.json` from disk |
| `Esc` | quit |

---

## Configuration

All tunables live in [`config.json`](config.json) and reload live with `L`:

| Field | Meaning |
|-------|---------|
| `window.width` / `height` / `frameRateLimit` | window + frame cap |
| `particles.typeCount` | number of species |
| `particles.particlesPerType` | particles per species |
| `particles.radius` | dot size in pixels |
| `useGpu` | start on GPU (`true`) or CPU (`false`); also toggled with `G` |
| `physics.dt` | timestep |
| `physics.friction` | velocity damping (0–1) |
| `physics.rMax` | interaction radius |
| `physics.beta` | size of the repulsive core (fraction of `rMax`) |
| `physics.forceFactor` | global strength multiplier |
| `colors` | one `[r, g, b]` per species |
| `attraction` | the matrix; set to `null` / omit for a random one |

---

## Project structure

```
src/
  Particle.hpp       data for one particle (position, velocity, type)
  Config.hpp         all tunable settings + random matrix generation
  ConfigIO.hpp/.cpp  load Config from a JSON file
  ISimulation.hpp    interface shared by both backends
  Simulation.hpp/.cpp   CPU backend (spatial grid)
  GpuSimulation.hpp/.cu CUDA backend (spatial grid via Thrust sort)
  main.cpp           window, input, render loop, backend selection
CMakeLists.txt       build definition (C++ and CUDA)
CMakePresets.json    configure preset (generator, vcpkg, CUDA toolset)
vcpkg.json           dependency manifest (sfml, nlohmann-json)
config.json          runtime settings
```

---

## License

MIT — see `LICENSE`.
