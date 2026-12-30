# Falcon Engine v0.7.4

[日本語](README.md) | English

I started building this on my own about half a year ago, around May 2026, after a render of a car scene (a GTR) took 40 hours. I wanted to find some way to make rendering faster.
Development focuses on Linux for now. Windows will follow step by step (some features will be NVIDIA only), and macOS support is planned too, but that is still a long way off…
I had not planned to release it at first, but when DLSS Ray Reconstruction came to Blender, I decided to release it as open source.
(Honestly, I wanted to try selling it… but it would be hard to support. I use an RTX 3080, and this custom build gets the most out of RTX 30 series cards and newer, so I wanted to share it. RTX 20 series cards should work too on the technical side. GTX cards are not supported, and Radeon is not supported yet either.)

## Overview

No prebuilt executables are distributed. Once you build it on your own PC, you can start it directly and use it as it is. I am also making a dedicated launcher (Falcon Launcher), but it is still in development and not yet ready for practical use.

## What Falcon Engine has now

- A path to render with the DLSS Ray Reconstruction denoiser (it cannot be bundled because of its license, so you need to download it once yourself)
- Several features of the demo versions have been taken out for now; I plan to improve them and bring them back (VSE)
- Bidirectional light transport built on Cycles, so photon mapping can be used

As said above, I develop on Linux, so Linux inevitably comes first. I will work on Windows and macOS step by step (I am short on storage, so it is slow going).

## Sample images

Rendered from my own test scenes with development builds (November 2026). In the split images, the left side is path tracing and the right side is Cycles-expansion bidirectional, 60 seconds each.

**Caustics from glass spheres and a drinking glass**

![Caustics from glass spheres and a drinking glass](docs/images/caustics-glass.jpg)

**Caustics under a water surface**

![Caustics under a water surface](docs/images/caustics-water.jpg)

**Caustics inside a ring**

![Caustics inside a ring](docs/images/caustics-ring.jpg)

**Central light and glass shapes**

![Central light and glass shapes](docs/images/caustics-center-light.jpg)

**Colored bottles by a window**

![Colored bottles by a window](docs/images/caustics-window.jpg)

**Dispersion through a prism**

![Dispersion through a prism](docs/images/dispersion-prism.jpg)

**Caustics Override (Glow 1, radius 8; an artistic setting, not physically accurate)**

![Caustics Override (Glow 1, radius 8; an artistic setting, not physically accurate)](docs/images/override-glow.jpg)

## Planned

Planned additions (the overall order is in [ROADMAP.md](ROADMAP.md), Japanese only):

- VSE
- Several new render engines
- GPU-computed simulations
- Optimizing the existing structure
- Faster sculpting
- Clusters with virtual geometry

There is much more, but these are the parts that are more or less decided at a rough level.
Please understand that development may stop suddenly for financial reasons.

In the future, I would also like add-ons that I make myself to be installable through the launcher:

- Real camera play
- Render scheduling through the launcher (in development)
- Data export to the Godot engine (undecided)

## Relation to the official Blender, and reporting bugs

Rather than going off on its own route, this custom build keeps the official Blender as its base while laying its own track alongside it. Compatibility problems may come up. If they do, please report them in [Issues](../../issues), not to the official Blender. This custom build has nothing to do with the official Blender; it is a personal custom build.
Some data also has to be downloaded and put in place by you, because of its license. Thank you for your understanding.

## Building and usage

- Launcher (Falcon Launcher, in development): https://github.com/Relrei/Falcon-Launcher
- How to build (what you need, and the NVIDIA pages to get it from): [docs/BUILD.md](docs/BUILD.md)
- Features and usage: [docs/USAGE.md](docs/USAGE.md)
- README of the original Blender: [README.blender.md](README.blender.md)
- Version records: [VERSIONS.md](VERSIONS.md) (Japanese only)
- Falcon 6, in development: [FALCON6.md](FALCON6.md) (Japanese only)
- Guide for AI tools: [AGENTS.md](AGENTS.md) (mostly Japanese)

No prebuilt binaries are distributed. You compile it on your own PC.
CUDA, OptiX and DLSS are made by NVIDIA and are not in this repository. Get them yourself from NVIDIA's pages, agreeing to their licenses.

NVIDIA, DLSS, OptiX and CUDA are trademarks of NVIDIA Corporation. Blender is a trademark of the Blender Foundation.
This build is not affiliated with, nor endorsed by, NVIDIA or the Blender Foundation.

## License

Falcon Engine as a whole is licensed under the [GNU GPL Version 3](doc/license/GPL3-license.txt), the same as Blender.
Files newly written for Falcon Engine are under the Apache License 2.0 (listed in [NOTICE.md](NOTICE.md)): free to use, but when you distribute them, keep the copyright notices, include the license text, and state in the files you change that you changed them. Changes made to files of Blender and Cycles stay under the license of the original file.
Other individual files may have a different but compatible license (the parts derived from Cycles are mostly Apache License 2.0). See the `SPDX-License-Identifier` line at the top of each file.
Details are in [NOTICE.md](NOTICE.md).

A request (not a condition of the license): if you use this code, or build on it with AI or other tools, please credit "Falcon Engine (Relrei)" with a link to this repository.
