# Falcon Engine: license and third-party notice

Falcon Engine is a personal custom build based on Blender (https://www.blender.org).
It is not affiliated with, nor endorsed by, the Blender Foundation or NVIDIA.

## License

- Falcon Engine as a whole is licensed under the **GNU General Public License, Version 3**,
  the same as Blender. Full text: [doc/license/GPL3-license.txt](doc/license/GPL3-license.txt)
- **Files newly written for Falcon Engine are under the zlib License** (list below). You may reuse those
  files on their own under that license. Built together with Blender, the result is under the GPL.
- Files of Blender and Cycles that Falcon Engine modifies keep their original license, including the
  modified lines.
- Individual files may have a different but compatible license. The `SPDX-License-Identifier`
  line at the top of each file tells which one applies.
- Cycles (`intern/cycles`) and Cycles-expansion (`intern/neural_render`, derived from Cycles) are
  mostly Apache License 2.0. Some files in them are BSD-3-Clause, MIT or Zlib.
- The license texts are in [doc/license](doc/license) and
  [intern/neural_render/doc/license](intern/neural_render/doc/license).
- Copyright of the original code stays with the Blender Authors, the Blender Foundation and the
  other holders named in each file.

## Files under the zlib License

Copyright (c) 2026 Relrei (Falcon Engine)

This software is provided 'as-is', without any express or implied warranty. In no event will the
authors be held liable for any damages arising from the use of this software.

Permission is granted to anyone to use this software for any purpose, including commercial
applications, and to alter it and redistribute it freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the
   original software. If you use this software in a product, an acknowledgment in the product
   documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being
   the original software.
3. This notice may not be removed or altered from any source distribution.

**A request (not a condition of the license):** if you use this code, or build on it with or without
AI tools, please credit "Falcon Engine (Relrei)" with a link to
https://github.com/Relrei/Falcon-Engine.

The files:

- `intern/falcon_ngx_dlopen/CMakeLists.txt`
- `intern/falcon_ngx_dlopen/ngx_dlopen.cpp`
- `intern/neural_render/blender/addon/fake_fast_caustics_node.py`
- `intern/neural_render/blender/addon/light_mixer.py`
- `intern/neural_render/integrator/bidirectional.cpp`
- `intern/neural_render/integrator/bidirectional.h`
- `intern/neural_render/kernel/film/falcon_surface_cache.h`
- `intern/neural_render/kernel/integrator/falcon_heat_light.h`
- `intern/neural_render/kernel/integrator/falcon_surface_cache_shade.h`
- `intern/neural_render/kernel/integrator/falcon_view.h`
- `intern/neural_render/kernel/integrator/init_from_light.h`
- `intern/neural_render/kernel/integrator/photon_map.h`
- `intern/neural_render/scene/falcon_cluster_lod.cpp`
- `intern/neural_render/scene/falcon_cluster_lod.h`
- `intern/neural_render/scene/vg/vg_build.cpp`
- `intern/neural_render/scene/vg/vg_format.h`
- `scripts/startup/bl_operators/blend_exchange.py`
- `scripts/startup/bl_operators/import_other_blender.py`
- `scripts/startup/bl_ui/space_userpref_falcon.py`
- `build_files/build_environment/linux/falcon_rocky8_build.sh`
- `build_files/build_environment/linux/falcon_rocky8.Dockerfile`

## Files written for Falcon Engine that stay under Apache License 2.0

Parts of these files follow the Cycles code closely.

- `intern/neural_render/kernel/integrator/light_path_start.h`

## NVIDIA components

- The CUDA Toolkit, the OptiX SDK and the DLSS SDK / runtime are **not included** in this repository.
  Get them yourself from NVIDIA's pages, agreeing to their licenses. See [docs/BUILD.md](docs/BUILD.md).
- Some source files inherited from Cycles carry an NVIDIA copyright line. They are open source,
  under the license written in each file.

## Binaries

No prebuilt binaries of Falcon Engine are distributed. This notice covers the source code only.

## Trademarks

Blender is a trademark of the Blender Foundation. NVIDIA, RTX, CUDA, OptiX and DLSS are trademarks
of NVIDIA Corporation.
