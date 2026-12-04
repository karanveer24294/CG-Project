# Procedural Noise and Textures (CG_04, Team 11)

Real-time OpenGL implementation of Ken Perlin's *An Image Synthesizer* pipeline,
plus the proposed extensions, experiment harness and analysis tools.

* **Keshav Singh** (`keshav24300@iiitd.ac.in`)
* **Karanveer Singh** (`karanveer24294@iiitd.ac.in`)

## What is implemented

### Noise core (`shaders/noise.glsl`)

* Integer-hash value noise in 2D and 3D.
* Gradient (Perlin) noise in 2D and 3D, with both the original cubic
  `3t² - 2t³` fade and Perlin's improved quintic `6t⁵ - 15t⁴ + 10t³` fade.
* Hash-based simplex noise in 2D and 3D (no permutation table).
* fBm `Σ pⁱ n(2ⁱx)` and turbulence `Σ pⁱ |n(2ⁱx)|`, with adjustable octave
  count, persistence and lacunarity.
* Domain warping `f(p + w(p))`.
* Finite-difference fBm gradients used for bump mapping.

### Demos (press `1` … `4`)

1. **Material gallery** — marble, wood and cloud materials on spheres, a
   stone cube with noise-driven bump mapping, and a brick wall using the
   original `brick_texture()` material. Time animates the cloud surface.
2. **fBm terrain** — displaced grid mesh, finite-difference normals, height and
   slope colouring (water, sand, grass, rock, snow), directional lighting and
   atmospheric fog.
3. **Noise laboratory** — full-screen view of raw base noise, fBm, turbulence,
   domain-warped fBm, fBm gradient magnitude or a colour ramp.
4. **Bump mapping / animation** — a single object using the selected material,
   with adjustable bump strength and a perturbed-normal debug view.

Controls:

| Input | Action |
| --- | --- |
| `1` `2` `3` `4` | switch demo |
| mouse drag | orbit camera |
| right-drag / wheel | pan / zoom |
| `B` | toggle bump mapping |
| `Space` | pause/resume animation |
| `R` | reset camera |
| `N` | show perturbed normals (demo 4) |
| `F` | save a screenshot to `screenshots/` |

All material and terrain textures are computed in fragment/vertex shaders from
object-space coordinates; only mesh positions, normals and UVs are uploaded.

### Experiment harness

The harness renders a controlled fBm test image into an offscreen framebuffer
and sweeps:

* base noise type: value, Perlin, simplex;
* octave count `N = 1 … 12`;
* persistence `p ∈ {0.3, 0.5, 0.7}`;
* base frequency `f ∈ {2, 4, 8}`;
* fade curve: cubic or quintic.

For every configuration it records GPU time with OpenGL timer queries, exports
a binary PPM image, and computes RMSE against the 12-octave reference. Results
are written to `measurements.csv`.

The sweep can be started from the **Experiment harness** panel in the UI, or
headlessly:

```bash
./Project --experiment experiments/run \
  --resolution 512 --frames 20 --warmup 3 \
  --types 0,1,2 --persistences 0.3,0.5,0.7 \
  --frequencies 2,4,8 --fades 0,1
```

Useful smaller run:

```bash
./Project --experiment experiments/quick \
  --resolution 256 --frames 10 \
  --types 1 --persistences 0.5 --frequencies 4 --fades 0
```

### Analysis tool (`noise_analysis`)

`src/analyze.cpp` is a standalone C++ tool (no OpenGL dependency):

```bash
# Radial + angular power spectra for one image, plus optional RMSE
./noise_analysis experiments/run/images/perlin_quintic_p0.50_f4.0_N08.ppm \
  --radial spectra/radial.csv \
  --angular spectra/angular.csv \
  --rmse experiments/run/images/perlin_quintic_p0.50_f4.0_N12.ppm

# Batch analysis: spectral slope and anisotropy for every exported image
./noise_analysis --batch experiments/run
```

It performs a 2D FFT with a Hann window, computes the radially and angularly
averaged power spectrum, fits a log-log slope to the radial spectrum, and writes
`experiments/run/analysis/spectra.csv`. RMSE can be checked for any pair of
same-sized PPM images.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
```

Dependencies: C++17, OpenGL 3.3 core, GLFW, GLEW, GLM, Dear ImGui (already in
`depends/`).

Run:

```bash
./Project
```

The analysis binary is built alongside the viewer:

```bash
./noise_analysis --help
```

## Single-demo captures

For report figures or smoke tests, render a demo into a fixed-size offscreen
target:

```bash
./Project --demo 1 --screenshot figures/demo1.ppm --width 1600 --height 1000
./Project --demo 2 --screenshot figures/demo2.ppm --width 1600 --height 1000
./Project --demo 3 --screenshot figures/demo3.ppm --width 1600 --height 1000
./Project --demo 4 --screenshot figures/demo4.ppm --width 1600 --height 1000
```

## Source layout

| Path | Purpose |
| --- | --- |
| `src/main.cpp` | demos, camera, UI, experiment controls |
| `src/mesh.cpp`, `src/mesh.h` | sphere, cube, plane and terrain-grid meshes |
| `src/experiment.cpp`, `src/experiment.h` | sweep runner, FBO, timer queries, PPM export, RMSE |
| `src/analyze.cpp` | standalone FFT/spectrum/RMSE analysis tool |
| `src/utils.cpp`, `src/utils.h` | window, GL loader, shader loading with `#include` |
| `shaders/noise.glsl` | shared noise library |
| `shaders/scene.*` | material rendering and bump mapping |
| `shaders/terrain.*` | displaced terrain |
| `shaders/screen.*` | noise laboratory and experiment test image |

## Notes and simplifications

* An integer hash replaces Perlin's permutation table, as proposed.
* The implementation runs in real time on the GPU rather than in an offline
  shading language.
* Octave fading by pixel footprint (optional in the proposal) is not enabled by
  default; the aliasing discussion is covered by the experiment rather than an
  automatic band-limit.
* The experiment test image is rendered at a fixed offscreen resolution so the
  measurements are independent of window size and vsync.
