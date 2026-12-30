/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#include "bvh/bvh.h"

#include "device/device.h"

#include "scene/attribute.h"
#include "scene/bake.h"
#include "scene/integrator.h"
#include "scene/camera.h"
#include "scene/falcon_cluster_lod.h"
#include "scene/film.h"
#include "util/log.h"
#include "scene/geometry.h"
#include "scene/hair.h"
#include "scene/light.h"
#include "scene/mesh.h"
#include "scene/object.h"
#include "scene/osl.h"
#include "scene/pointcloud.h"
#include "scene/scene.h"
#include "scene/shader.h"
#include "scene/shader_nodes.h"

#include "util/progress.h"
#include "util/string.h"

CCL_NAMESPACE_BEGIN

void GeometryManager::device_update_mesh(Device * /*unused*/,
                                         DeviceScene *dscene,
                                         Scene *scene,
                                         Progress &progress)
{
  /* Count. */
  size_t tri_size = 0;

  size_t curve_size = 0;
  size_t curve_segment_size = 0;

  size_t point_size = 0;

  for (Geometry *geom : scene->geometry) {
    if (geom->is_mesh() || geom->is_volume()) {
      Mesh *mesh = static_cast<Mesh *>(geom);

      tri_size += mesh->num_triangles();
    }
    else if (geom->is_hair()) {
      Hair *hair = static_cast<Hair *>(geom);

      curve_size += hair->num_curves();
      curve_segment_size += hair->num_segments();
    }
    else if (geom->is_pointcloud()) {
      PointCloud *pointcloud = static_cast<PointCloud *>(geom);
      point_size += pointcloud->num_points();
    }
  }

  /* Fill in all the arrays. */
  if (tri_size != 0) {
    progress.set_status("Updating Mesh", "Computing normals");

    uint *tri_shader = dscene->tri_shader.alloc(tri_size);
    packed_uint3 *tri_vindex = dscene->tri_vindex.alloc(tri_size);

    const bool copy_all_data = dscene->tri_shader.need_realloc() ||
                               dscene->tri_vindex.need_realloc();

    for (Geometry *geom : scene->geometry) {
      if (geom->is_mesh() || geom->is_volume()) {
        Mesh *mesh = static_cast<Mesh *>(geom);

        if (mesh->shader_is_modified() || mesh->smooth_is_modified() ||
            mesh->triangles_is_modified() || copy_all_data)
        {
          mesh->pack_shaders(scene, &tri_shader[mesh->prim_offset]);
        }

        if (mesh->triangles_is_modified() || copy_all_data) {
          mesh->pack_triangles(&tri_vindex[mesh->prim_offset]);
        }

        if (progress.get_cancel()) {
          return;
        }
      }
    }

    /* vertex coordinates */
    progress.set_status("Updating Mesh", "Copying Mesh to device");

    dscene->tri_shader.copy_to_device_if_modified();
    dscene->tri_vindex.copy_to_device_if_modified();
  }

  /* Falcon cycles-cluster: zeroed hit counts per triangle when they are recorded for the next
   * render (FALCON_CLUSTER_LOD_HEAT_OUT). Read back in Scene::free_memory. */
  if (tri_size != 0 && FalconClusterLod::heat_count_enabled(scene)) {
    float *heat = dscene->falcon_cluster_heat.alloc(5 * tri_size);
    std::fill_n(heat, 5 * tri_size, 0.0f);
    dscene->falcon_cluster_heat.copy_to_device();
    dscene->data.integrator.falcon_cluster_heat = FalconClusterLod::heat_light_enabled() ? 2 : 1;
    /* Caustic landings with their casters: [0] the count, then three triangles each. */
    const int caustic_cap = FalconClusterLod::heat_light_enabled() ?
                                FalconClusterLod::caustic_capacity() :
                                0;
    if (caustic_cap > 0) {
      uint *pairs = dscene->falcon_cluster_caustic.alloc(1 + 3 * size_t(caustic_cap));
      std::fill_n(pairs, 1 + 3 * size_t(caustic_cap), 0u);
      dscene->falcon_cluster_caustic.copy_to_device();
    }
    else {
      dscene->falcon_cluster_caustic.free();
    }
    dscene->data.integrator.falcon_caustic_cap = caustic_cap;
    /* Bounding sphere of the scene, where sun and sky rays start (falcon_heat_light.h). */
    BoundBox bounds = BoundBox::empty;
    for (const Object *object : scene->objects) {
      if (object->bounds.valid()) {
        bounds.grow(object->bounds);
      }
    }
    const float3 center = bounds.valid() ? bounds.center() : zero_float3();
    dscene->data.integrator.falcon_heat_cx = center.x;
    dscene->data.integrator.falcon_heat_cy = center.y;
    dscene->data.integrator.falcon_heat_cz = center.z;
    dscene->data.integrator.falcon_heat_r = bounds.valid() ? max(len(bounds.size()) * 0.5f, 1e-3f) :
                                                             1.0f;
    FalconClusterLod::heat_place(scene);
  }
  else {
    dscene->falcon_cluster_heat.free();
    dscene->data.integrator.falcon_cluster_heat = 0;
    dscene->falcon_cluster_caustic.free();
    dscene->data.integrator.falcon_caustic_cap = 0;
  }

  /* Falcon cycles-cluster: surface cache (FALCON_SURFACE_CACHE, film/falcon_surface_cache.h).
   * The cells start empty whenever the geometry changes; changes of only lights or shaders do not
   * empty them (not handled yet). The reference point of the cell sizes is the camera at this
   * update, kept while the camera moves, so the cells stay valid. */
  {
    KernelIntegrator &ki = dscene->data.integrator;
    /* A bake with scene.cycles.bake_spatial_cache (a lightmap bake, 11-24 本人「一旦空間
     * キャッシュもやってみて」): on all triangles, cells of a fixed size. */
    const bool bake_cache = scene->bake_manager->get_baking() &&
                            scene->integrator->get_use_bake_spatial_cache();
    const int mode = bake_cache ? 2 : FalconClusterLod::surface_cache_mode();
    if (mode > 0 && tri_size != 0) {
      int bits = bake_cache ? 23 : 20;
      if (const char *e = getenv("FALCON_SURFACE_CACHE_SIZE")) {
        bits = clamp(atoi(e), 10, 26);
      }
      const size_t n = size_t(1) << bits;
      uint *keys = dscene->falcon_sc_key.alloc(n);
      std::fill_n(keys, n, 0u);
      dscene->falcon_sc_key.copy_to_device();
      /* Two per cell: the direct part and the indirect part (film/falcon_surface_cache.h). */
      float4 *data = dscene->falcon_sc_data.alloc(2 * n);
      std::fill_n(data, 2 * n, zero_float4());
      dscene->falcon_sc_data.copy_to_device();

      const size_t words = (tri_size + 31) / 32;
      uint *coarse = dscene->falcon_sc_coarse.alloc(words);
      std::fill_n(coarse, words, 0u);
      const size_t num_coarse = FalconClusterLod::surface_cache_fill_coarse(scene, coarse, tri_size);
      dscene->falcon_sc_coarse.copy_to_device();

      const Camera *cam = scene->camera;
      const float3 cam_pos = transform_get_column(&cam->cameratoworld, 3);
      const int res = max(max(cam->get_full_width(), cam->get_full_height()), 1);
      const float pixel_angle = 2.0f * tanf(0.5f * cam->get_fov()) / float(res);
      float cell_px = 8.0f, min_samples = 16.0f, clamp_value = 10.0f;
      int min_bounce = 1;
      if (const char *e = getenv("FALCON_SURFACE_CACHE_CELL_PX")) {
        cell_px = max(float(atof(e)), 0.1f);
      }
      if (const char *e = getenv("FALCON_SURFACE_CACHE_MIN")) {
        min_samples = max(float(atof(e)), 1.0f);
      }
      if (const char *e = getenv("FALCON_SURFACE_CACHE_BOUNCE")) {
        min_bounce = max(atoi(e), 1);
      }
      if (const char *e = getenv("FALCON_SURFACE_CACHE_CLAMP")) {
        clamp_value = max(float(atof(e)), 0.0f);
      }
      ki.falcon_sc = mode;
      ki.falcon_sc_mask = int(n - 1);
      ki.falcon_sc_bounce = min_bounce;
      ki.falcon_sc_coarse_words = int(words);
      ki.falcon_sc_min = min_samples;
      ki.falcon_sc_cell = bake_cache ? -max(scene->integrator->get_bake_spatial_cache_cell(), 1e-3f) :
                                       cell_px * pixel_angle;
      /* No cap in a bake: the light bounced off a sunlit floor is far above it, and capping it
       * took half the indirect light of the room (11-24: 118 -> 62 in the door view). */
      ki.falcon_sc_clamp = bake_cache ? 0.0f : clamp_value;
      ki.falcon_sc_cam_x = cam_pos.x;
      ki.falcon_sc_cam_y = cam_pos.y;
      ki.falcon_sc_cam_z = cam_pos.z;
      LOG_INFO << "Falcon surface cache: mode " << mode << ", " << n << " cells ("
               << string_human_readable_size(n * (sizeof(uint) + sizeof(float4))) << "), cell "
               << cell_px << " px at the distance, lookups from bounce " << min_bounce
               << " with at least " << min_samples << " samples, " << num_coarse
               << " triangles cut coarsest";
    }
    else {
      dscene->falcon_sc_key.free();
      dscene->falcon_sc_data.free();
      dscene->falcon_sc_coarse.free();
      ki.falcon_sc = 0;
    }
  }

  /* Falcon cycles-cluster: what the FALCON_VIEW passes show (falcon_view.h). */
  KernelIntegrator &kintegrator = dscene->data.integrator;
  kintegrator.falcon_view = 0;
  if (tri_size != 0 && FalconClusterLod::view_enabled()) {
    float *view = dscene->falcon_view.alloc(size_t(FALCON_VIEW_STRIDE) * tri_size);
    std::fill_n(view, size_t(FALCON_VIEW_STRIDE) * tri_size, 0.0f);
    FalconClusterLod::view_fill(scene, view, tri_size);
    dscene->falcon_view.copy_to_device();
    const char *bvh_scale = getenv("FALCON_VIEW_BVH_SCALE");
    kintegrator.falcon_view_bvh_scale = bvh_scale ? float(atof(bvh_scale)) : 1e-6f;
    kintegrator.falcon_view = 1;
    FalconClusterLod::view_offsets(scene);
  }
  else {
    dscene->falcon_view.free();
  }

  if (curve_segment_size != 0) {
    progress.set_status("Updating Mesh", "Copying Curves to device");

    KernelCurve *curves = dscene->curves.alloc(curve_size);
    KernelCurveSegment *curve_segments = dscene->curve_segments.alloc(curve_segment_size);

    const bool copy_all_data = dscene->curves.need_realloc() ||
                               dscene->curve_segments.need_realloc();

    for (Geometry *geom : scene->geometry) {
      if (geom->is_hair()) {
        Hair *hair = static_cast<Hair *>(geom);

        const bool curve_data_modified = hair->curve_shader_is_modified() ||
                                         hair->curve_first_key_is_modified();

        if (!curve_data_modified && !copy_all_data) {
          continue;
        }

        hair->pack_curves(
            scene, &curves[hair->prim_offset], &curve_segments[hair->curve_segment_offset]);
        if (progress.get_cancel()) {
          return;
        }
      }
    }

    dscene->curves.copy_to_device_if_modified();
    dscene->curve_segments.copy_to_device_if_modified();
  }

  if (point_size != 0) {
    progress.set_status("Updating Mesh", "Copying Point clouds to device");

    uint *points_shader = dscene->points_shader.alloc(point_size);

    for (Geometry *geom : scene->geometry) {
      if (geom->is_pointcloud()) {
        PointCloud *pointcloud = static_cast<PointCloud *>(geom);
        pointcloud->pack(scene, &points_shader[pointcloud->prim_offset]);
        if (progress.get_cancel()) {
          return;
        }
      }
    }

    dscene->points_shader.copy_to_device();
  }
}

CCL_NAMESPACE_END
