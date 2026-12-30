# Falcon Engine: license and third-party notice

Falcon Engine is a personal custom build based on Blender (https://www.blender.org).
It is not affiliated with, nor endorsed by, the Blender Foundation or NVIDIA.

## License

- Falcon Engine as a whole is licensed under the **GNU General Public License, Version 3**,
  the same as Blender. Full text: [doc/license/GPL3-license.txt](doc/license/GPL3-license.txt)
- **Files newly written for Falcon Engine are under the Apache License 2.0** (list below). You may
  reuse those files on their own under that license. Built together with Blender, the result is
  under the GPL.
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

## Modified version

Falcon Engine is a modified version of Blender 5.3.0 (tag `v5.3.0`), changed by Relrei in 2026.
`intern/neural_render` is a copy of `intern/cycles` with further changes. Source files of Blender and
Cycles that were changed carry the line "Modified for Falcon Engine by Relrei, 2026." at the top.

## Files under the Apache License 2.0 written for Falcon Engine

```
Falcon Engine
Copyright 2026 Relrei
https://github.com/Relrei/Falcon-Engine
```

Licensed under the Apache License, Version 2.0. Full text:
[doc/license/Apache2-license.txt](doc/license/Apache2-license.txt). If you distribute these files or
works based on them, keep the notices above, include the license text, and state in the files you
change that you changed them.

**A request (not a condition of the license):** if you use this code, or build on it with or without
AI tools, please credit "Falcon Engine (Relrei)" with a link to
https://github.com/Relrei/Falcon-Engine.

The files:

- `build_files/build_environment/linux/falcon_rocky8.Dockerfile`
- `build_files/build_environment/linux/falcon_rocky8_build.sh`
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
- `intern/neural_render/kernel/integrator/light_path_start.h`
- `intern/neural_render/kernel/integrator/photon_map.h`
- `intern/neural_render/scene/falcon_cluster_lod.cpp`
- `intern/neural_render/scene/falcon_cluster_lod.h`
- `intern/neural_render/scene/vg/vg_build.cpp`
- `intern/neural_render/scene/vg/vg_format.h`
- `scripts/startup/bl_operators/blend_exchange.py`
- `scripts/startup/bl_operators/import_other_blender.py`
- `scripts/startup/bl_ui/space_userpref_falcon.py`

Three of them contain or closely follow code of others, who are named at the top of the file:

- `intern/falcon_ngx_dlopen/ngx_dlopen.cpp`: based on the DLSS denoiser of Cycles
  (NVIDIA Corporation, Blender Foundation; Apache License 2.0)
- `intern/neural_render/kernel/integrator/falcon_surface_cache_shade.h` and
  `intern/neural_render/kernel/integrator/light_path_start.h`: parts follow the Cycles kernel
  (Blender Foundation; Apache License 2.0)

The light tracing and photon mapping (`init_from_light.h`, `photon_map.h`) follow the scheme of
LuxCoreRender (https://github.com/LuxCoreRender/LuxCore, Apache License 2.0). The code was written
for the Cycles kernel.

### Change from the zlib License

In v0.7.4, 21 of these files were marked with the zlib License. They are now under the Apache
License 2.0. Copies of v0.7.4 that you already have stay under the terms they came with, with one
correction: `ngx_dlopen.cpp` and `falcon_surface_cache_shade.h` should have been marked Apache
License 2.0 in v0.7.4 too, because they contain code from Cycles.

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
