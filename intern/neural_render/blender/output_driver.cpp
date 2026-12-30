/* SPDX-FileCopyrightText: 2021-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#include "blender/output_driver.h"

#include "BLI_listbase.hh"
#include "IMB_imbuf_types.hh"
#include "RE_engine.h"

CCL_NAMESPACE_BEGIN

BlenderOutputDriver::BlenderOutputDriver(blender::RenderEngine &b_engine) : b_engine_(b_engine) {}

BlenderOutputDriver::~BlenderOutputDriver() = default;

bool BlenderOutputDriver::read_render_tile(const Tile &tile)
{
  /* Get render result. */
  blender::RenderResult *b_rr = RE_engine_begin_result(&b_engine_,
                                                       tile.offset.x,
                                                       tile.offset.y,
                                                       tile.size.x,
                                                       tile.size.y,
                                                       tile.layer.c_str(),
                                                       tile.view.c_str());

  /* Can happen if the intersected rectangle gives 0 width or height. */
  if (b_rr == nullptr) {
    return false;
  }

  /* layer will be missing if it was disabled in the UI */
  if (b_rr->layers.is_empty()) {
    return false;
  }

  blender::RenderLayer *b_rlay = b_rr->layers.first();

  /* Copy each pass.
   * TODO:copy only the required ones for better performance? */
  for (blender::RenderPass &b_pass : b_rlay->passes) {
    if (b_pass.ibuf && b_pass.ibuf->float_data()) {
      const float *rect = b_pass.ibuf->float_data();
      tile.set_pass_pixels(b_pass.name, b_pass.channels, rect);
    }
    else {
      blender::Array<float> rect(int64_t(b_pass.channels) * b_pass.rectx * b_pass.recty, 0.0f);
      tile.set_pass_pixels(b_pass.name, b_pass.channels, rect.data());
    }
  }

  RE_engine_end_result(&b_engine_, b_rr, false, false, false);

  return true;
}

bool BlenderOutputDriver::update_render_tile(const Tile &tile)
{
  if (discard_writes_) {
    return true;
  }

  /* Use final write for preview renders, otherwise render result wouldn't be updated
   * quickly on Blender side. For all other cases we use the display driver. */
  if (b_engine_.flag & blender::RE_ENGINE_PREVIEW) {
    write_render_tile(tile);
    return true;
  }

  /* Don't highlight full-frame tile. */
  if (!(tile.size == tile.full_size)) {
    RE_engine_tile_highlight_clear_all(&b_engine_);
    RE_engine_tile_highlight_set(
        &b_engine_, tile.offset.x, tile.offset.y, tile.size.x, tile.size.y, true);
  }

  return false;
}

void BlenderOutputDriver::write_bake_dump(const Tile &tile)
{
  /* Light group passes have three channels (no alpha). */
  vector<float> pixels(static_cast<size_t>(tile.size.x) * tile.size.y * 3);
  for (const string &name : bake_dump_names_) {
    if (!tile.get_pass_pixels(name, 3, pixels.data())) {
      continue;
    }
    const string path = bake_dump_dir_ + "/" + name + ".f32";
    FILE *f = fopen(path.c_str(), "r+b");
    if (f == nullptr) {
      f = fopen(path.c_str(), "w+b");
    }
    if (f == nullptr) {
      continue;
    }
    const int32_t header[2] = {tile.full_size.x, tile.full_size.y};
    fseek(f, 0, SEEK_SET);
    fwrite(header, sizeof(int32_t), 2, f);
    for (int y = 0; y < tile.size.y; y++) {
      const long offset = long(sizeof(header)) +
                          (long(tile.offset.y + y) * tile.full_size.x + tile.offset.x) * 3 *
                              long(sizeof(float));
      fseek(f, offset, SEEK_SET);
      fwrite(pixels.data() + size_t(y) * tile.size.x * 3, sizeof(float), size_t(tile.size.x) * 3, f);
    }
    fclose(f);
  }
}

void BlenderOutputDriver::write_render_tile(const Tile &tile)
{
  if (discard_writes_) {
    return;
  }

  RE_engine_tile_highlight_clear_all(&b_engine_);

  if (!bake_dump_dir_.empty()) {
    write_bake_dump(tile);
  }

  /* Get render result. */
  blender::RenderResult *b_rr = RE_engine_begin_result(&b_engine_,
                                                       tile.offset.x,
                                                       tile.offset.y,
                                                       tile.size.x,
                                                       tile.size.y,
                                                       tile.layer.c_str(),
                                                       tile.view.c_str());

  /* Can happen if the intersected rectangle gives 0 width or height. */
  if (b_rr == nullptr) {
    return;
  }

  /* Layer will be missing if it was disabled in the UI. */
  if (b_rr->layers.is_empty()) {
    return;
  }

  blender::RenderLayer *b_rlay = b_rr->layers.first();

  vector<float> pixels(static_cast<size_t>(tile.size.x) * tile.size.y * 4);

  /* Copy each pass. */
  for (blender::RenderPass &b_pass : b_rlay->passes) {
    if (!tile.get_pass_pixels(b_pass.name, b_pass.channels, pixels.data())) {
      memset(pixels.data(), 0, pixels.size() * sizeof(float));
    }
    if (b_pass.ibuf && b_pass.ibuf->float_data()) {
      float *rect = b_pass.ibuf->float_data_for_write();
      const size_t size_in_bytes = sizeof(float) * b_pass.rectx * b_pass.recty * b_pass.channels;
      memcpy(rect, pixels.data(), size_in_bytes);
    }
  }

  RE_engine_end_result(&b_engine_, b_rr, false, false, true);
}

CCL_NAMESPACE_END
