/* SPDX-FileCopyrightText: 2026 Falcon
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Falcon cycles-cluster: software clusters (2026-11-12 本人「ソフトウェアクラスター感じかな」
 * 「cycles-cluster 枝に足す」).
 *
 * A static mesh is turned into a cluster LOD tree (virtual-geometry's vg_build, meshoptimizer),
 * and the triangles Cycles sees are replaced by a cut of that tree chosen by the projected error
 * from the render camera. The BVH (any layout, with or without CLAS) is then built over the fewer
 * triangles. Nothing is hidden: clusters out of view are kept, only coarser with distance, so
 * rays that leave the screen still hit geometry.
 *
 * On from the render settings panel (FalconClusterSettings, 2026-11-23) or when the environment
 * has FALCON_CLUSTER_LOD=<pixels> (the allowed error in pixels, e.g. 1; wins over the panel).
 * The cut is chosen when the mesh is synced (F12: every render; viewport: when the mesh changes,
 * and again after the camera moved and stopped when cutting again is on, see live_samples()).
 *
 * Trees are saved on disk and read back when the same mesh comes again
 * (FALCON_CLUSTER_LOD_CACHE=<dir>, 0 for off; default ~/.cache/falcon-cluster-lod, at most
 * FALCON_CLUSTER_LOD_CACHE_MAXSIZE bytes, 4 GiB). The shading normal error counts relative to the
 * size of each merged group (FALCON_CLUSTER_LOD_NORMAL=<k>, default 0.5), so smooth shiny
 * surfaces keep their reflections.
 *
 * Choosing the cut by where rays go (2026-11-12 本人「当たる回数に応じてレベルを引き上げる」
 * 「0~5段階」): a first, short render with FALCON_CLUSTER_LOD_HEAT_OUT=<file> counts the ray hits
 * of each triangle on the device (camera and mirror/glass rays 1, rough reflections 1/4, after a
 * diffuse bounce 1/16) and writes them per cluster when the scene is freed. A second render with
 * FALCON_CLUSTER_LOD_HEAT_IN=<file> gives each group of clusters its own allowed screen error,
 * one step (half the pixels) finer per doubling of its hits per sample
 * (FALCON_CLUSTER_LOD_HEAT_SCALE scales the hits other than direct and through mirrors/glass,
 * default 1). The steps are kept growing up the
 * tree, so the cut stays free of cracks. Meshes whose tree is not in the file keep the camera rule.
 *
 * The light side (2026-11-12 本人「低解像度での双方向を利用した事前の場所把握」): Cycles traces
 * no paths from the lights, so the first render also counts the surfaces that block shadow rays
 * (what casts the shadows that are seen), scaled by FALCON_CLUSTER_LOD_HEAT_SHADOW_SCALE
 * (default 1). The first render may be smaller than the second: the hits are scaled by the ratio
 * of their pixels.
 *
 * Rays from the lights (2026-11-12 本人「双方向を認識できるようにcyclesカスタムできる？」):
 * with FALCON_CLUSTER_LOD_HEAT_LIGHT=1 the odd samples of the first render start from a lamp,
 * the sun or the sky instead of the camera (kernel/integrator/falcon_heat_light.h). Their hits
 * count as light hits (FALCON_CLUSTER_LOD_HEAT_LIGHT_SCALE, default 1), and the hits after a
 * mirror, glass or glossy bounce are also written as where caustics land (not used for the cut
 * yet).
 *
 * Bounds by the distance to the camera (2026-11-12 本人「カメラとの距離である程度レベルに制限を
 * 設けたい」): the allowed error goes from FALCON_CLUSTER_LOD_HEAT_FINE pixels (most hits, default
 * FALCON_CLUSTER_LOD) to FALCON_CLUSTER_LOD_HEAT_COARSE pixels (no hits, default fine * 2^5;
 * or FALCON_CLUSTER_LOD_HEAT_LEVELS steps). The error is measured on the screen, so near
 * clusters stay fine even without hits and far clusters stay coarse even with many hits.
 */

#pragma once

#include "util/unique_ptr.h"

CCL_NAMESPACE_BEGIN

/* Numbers per triangle of the FALCON_VIEW data. */
#define FALCON_VIEW_STRIDE 6

class Mesh;
class Scene;
struct FalconClusterLodState;

/* The cluster settings of the render settings panel (2026-11-23 本人「オンオフで切り替えれるように」
 * 「一時的に新規項目追加してそこで管理」「距離によるクラスターの調整や制限ポリゴン数を自由に」).
 * Set by the Blender sync; an environment variable that is set (FALCON_CLUSTER_LOD and the
 * others, used by the test scripts) still wins over its setting. */
struct FalconClusterSettings {
  bool enabled = false;
  /* Allowed screen error in pixels. */
  float pixels = 1.0f;
  /* Distance limits in meters (0 = off): finest nearer than near_m; up to far_pixels farther
   * than far_m. */
  float near_m = 0.0f;
  float far_m = 0.0f;
  float far_pixels = 32.0f;
  /* Most triangles of all meshes together (each mesh once, instances not counted). 0 = no limit:
   * the allowed error is widened until the meshes fit. */
  int max_triangles = 0;
  /* Viewport: cut again after this many samples once the camera stopped (0 = keep the cut). */
  int live_samples = 0;
  float live_move = 0.05f;
  /* Weight of the shading normal error when building the trees. */
  float normal = 0.5f;

  bool operator==(const FalconClusterSettings &o) const
  {
    return enabled == o.enabled && pixels == o.pixels && near_m == o.near_m && far_m == o.far_m &&
           far_pixels == o.far_pixels && max_triangles == o.max_triangles &&
           live_samples == o.live_samples && live_move == o.live_move && normal == o.normal;
  }
  bool operator!=(const FalconClusterSettings &o) const
  {
    return !(*this == o);
  }
};

class FalconClusterLod {
 public:
  /* Reads FALCON_CLUSTER_LOD. Returns null when off or not built in. Call after the camera and
   * the objects are updated. */
  static unique_ptr<FalconClusterLod> begin(Scene *scene);

  /* The settings of the panel (process wide; the last sync wins). */
  static void set_settings(const FalconClusterSettings &settings);
  static FalconClusterSettings get_settings();

  /* Triangle limit (FalconClusterSettings::max_triangles): call measure() on every modified mesh
   * (thread safe, builds or loads the trees, changes nothing but putting back meshes cut before),
   * then fit_budget(), then apply() as usual. Only with the camera rule (not with ray hits). */
  bool wants_budget() const;
  void measure(Mesh *mesh);
  void fit_budget();

  /* Replace the triangles of `mesh` by a cut of its cluster tree. Thread safe. Skips meshes with
   * motion, subdivision, true displacement or few triangles, and meshes already cut. */
  void apply(Mesh *mesh);

  /* Drops cached trees not used in this update and logs a summary. */
  void end();

  /* FALCON_CLUSTER_LOD and FALCON_CLUSTER_LOD_HEAT_OUT are set: record ray hits per triangle. */
  static bool heat_out_enabled();

  /* Also FALCON_CLUSTER_LOD_HEAT_LIGHT=1: odd samples start from the lights. */
  static bool heat_light_enabled();
  /* Caustic landings recorded with their casters while counting hits from the lights
   * (FALCON_CLUSTER_LOD_CAUSTIC_CAP, default 4M: 48 MiB; water-caustic at 25% had 1.9M). */
  static int caustic_capacity();

  /* Reads the hits back from the device and writes them per cluster to
   * FALCON_CLUSTER_LOD_HEAT_OUT. Call while the device data is still there. */
  static void save_heat(Scene *scene);

  /* Notes where each cut mesh's triangles start in the hit counts. Call when they are
   * allocated, after the meshes are packed. */
  static void heat_place(Scene *scene);

  /* FALCON_VIEW=1: AOV passes falcon_cluster, falcon_level, falcon_heat and falcon_bvh show the
   * clusters, their levels, the ray hits that chose them and the cost of the rays
   * (kernel/integrator/falcon_view.h). */
  static bool view_enabled();

  /* Writes FALCON_VIEW_STRIDE numbers per triangle: the cluster color (hash bits), the tree
   * level (0 finest, 1 coarsest), hits on a log scale (camera side, from the lights, caustics),
   * and 1 when the cut was chosen by hits. Levels are counts (0 finest), hits are each scaled to
   * their most hit cluster. Zeros for triangles not in a cut. */
  static void view_fill(Scene *scene, float *data, size_t num_triangles);
  /* Where the FALCON_VIEW passes are written (color AOV offsets, -1 when absent). Set with the
   * geometry, and again by the film when the passes change (a viewport switching its AOV). */
  static void view_offsets(Scene *scene);

  /* Cutting again when the viewport camera moves (2026-11-16 本人「動作プレビュー等の軽量化を
   * 優先的に」「崩れないこと」): FALCON_CLUSTER_LOD_LIVE=<samples> keeps each cut mesh's
   * original triangles and attributes in host memory. Once the viewport has rendered that many
   * samples since its last reset (the camera has stopped) and the camera has moved by more than
   * FALCON_CLUSTER_LOD_LIVE_MOVE meters (default 0.05) or changed its field of view, the session
   * puts the originals back and cuts them again from the trees kept in memory. 0 (default) is
   * off: the cut stays as chosen when the mesh was synced. */
  static int live_samples();
  /* The camera of `scene` moved since its meshes were last cut. */
  static bool live_wants_recut(Scene *scene);
  /* Tag the meshes `scene` cut, so its next update cuts them again from the kept originals. With
   * FALCON_CLUSTER_LOD_OFFSCREEN, first takes the ray hits of the `samples` rendered since the
   * camera stopped, for the cut. */
  static void live_tag_recut(Scene *scene, int samples);
  /* FALCON_CLUSTER_LOD_OFFSCREEN with FALCON_CLUSTER_LOD_LIVE in a viewport: hits are counted
   * while rendering and used at the next stop. */
  static bool live_offscreen(const Scene *scene);
  /* Hits are counted per triangle (the prepass of FALCON_CLUSTER_LOD_HEAT_OUT, or live_offscreen). */
  static bool heat_count_enabled(const Scene *scene);
  /* Zero the counted hits when the samples start over (the camera moved). */
  static void live_heat_reset(Scene *scene);

  /* Surface cache (FALCON_SURFACE_CACHE=<mode>, film/falcon_surface_cache.h): 0 off, 1 lookups on
   * triangles cut at their coarsest level, 2 lookups on all mostly diffuse surfaces. */
  static int surface_cache_mode();
  /* Sets one bit per triangle cut at its coarsest level (by prim index); returns their number. */
  static size_t surface_cache_fill_coarse(Scene *scene, uint *bits, size_t num_triangles);

  ~FalconClusterLod();

 private:
  FalconClusterLod();
  void cut(Mesh *mesh, bool measure_only);
  unique_ptr<FalconClusterLodState> state;
};

CCL_NAMESPACE_END
