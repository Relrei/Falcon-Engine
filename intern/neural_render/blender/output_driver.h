/* SPDX-FileCopyrightText: 2021-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#pragma once

#include "session/output_driver.h"

namespace blender {
struct RenderEngine;
}

CCL_NAMESPACE_BEGIN

class BlenderOutputDriver : public OutputDriver {
 public:
  explicit BlenderOutputDriver(blender::RenderEngine &b_engine);
  ~BlenderOutputDriver() override;

  void write_render_tile(const Tile &tile) override;
  bool update_render_tile(const Tile &tile) override;
  bool read_render_tile(const Tile &tile) override;

  /* Neural Rendering: the DLSS pre-roll passes only warm the history inside DLSS, their picture
   * is replaced by the kept pass, so it is not written into the render result. */
  void set_discard_writes(const bool discard)
  {
    discard_writes_ = discard;
  }

  /* Falcon Cycles-expansion: a bake that also writes the passes named here (the light
   * group Combined passes) to <dir>/<name>.f32: two int32 (full width, height), then RGB floats in
   * the order of the bake's pixels. Empty dir: off. */
  void set_bake_dump(const string &dir, const vector<string> &names)
  {
    bake_dump_dir_ = dir;
    bake_dump_names_ = names;
  }

 protected:
  void write_bake_dump(const Tile &tile);

  blender::RenderEngine &b_engine_;
  bool discard_writes_ = false;
  string bake_dump_dir_;
  vector<string> bake_dump_names_;
};

CCL_NAMESPACE_END
