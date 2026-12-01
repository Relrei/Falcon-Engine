/* SPDX-FileCopyrightText: 2026 Falcon
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Falcon cycles-cluster: render passes to look at the clusters, the ray hits and the cost of the
 * rays (2026-11-13 本人「くらすたーを可視化したり、光線とBVHの動きを見れる描画モードが欲しい」
 * 「３つが切り替えや同時に見えるようにしてほしい」).
 *
 * On with FALCON_VIEW=1 and color AOVs of these names in the view layer (any subset):
 * - falcon_cluster: each cluster in its own color, shaded by the facing ratio. Gray: not
 *                   clustered. With FALCON_VIEW, meshes the cut would not make smaller are still
 *                   replaced by their finest clusters (the same triangles) to be shown.
 * - falcon_level:   the tree level of the cluster: blue 0 (finest), cyan 1, green 2, yellow 3,
 *                   red 4 and coarser.
 * - falcon_heat:    the hits of the first render that chose the cut (FALCON_CLUSTER_LOD_HEAT_IN),
 *                   on a log scale, each up to its most hit cluster: red from the lights, green
 *                   from the camera side, blue where caustics land. Dark: no hits (or no file).
 * - falcon_bvh:     the time the GPU spent finding ray hits, in clock cycles times
 *                   FALCON_VIEW_BVH_SCALE (default 1e-6) per sample: red all rays of the path
 *                   (shadow rays too, with OptiX), green the shadow rays, blue the number of
 *                   rays / 16. The alpha holds the camera ray time. OptiX traverses the BVH in the
 *                   RT cores, so the nodes visited are not counted; the time includes the any-hit
 *                   work of alpha cut-outs and transparent shadows. clock64 counts per SM.
 * The data per triangle is filled by FalconClusterLod::view_fill (scene/falcon_cluster_lod.cpp).
 * Being AOVs, the passes can be picked in the viewport (Render Pass) and the image editor, and
 * shown together in several viewports or in the compositor.
 */

#pragma once

#include "kernel/film/aov_passes.h"
#include "kernel/integrator/surface_shader.h"
#include "kernel/integrator/falcon_heat_light.h"
#include "util/color.h"

CCL_NAMESPACE_BEGIN

#define FALCON_VIEW_STRIDE 6

ccl_device_inline float3 falcon_view_ramp(const float t)
{
  /* Blue, cyan, green, yellow, red. */
  const float x = clamp(t, 0.0f, 1.0f) * 4.0f;
  if (x < 1.0f) {
    return make_float3(0.0f, x, 1.0f);
  }
  if (x < 2.0f) {
    return make_float3(0.0f, 1.0f, 2.0f - x);
  }
  if (x < 3.0f) {
    return make_float3(x - 2.0f, 1.0f, 0.0f);
  }
  return make_float3(1.0f, 4.0f - x, 0.0f);
}

/* First opaque surface of a camera path: write the cluster, level and heat passes. */
ccl_device_inline void falcon_view_write_surface(KernelGlobals kg,
                                                 ConstIntegratorState state,
                                                 const uint32_t path_flag,
                                                 const ccl_private ShaderData *sd,
                                                 ccl_global float *ccl_restrict render_buffer)
{
  if (!kernel_data.integrator.falcon_view || render_buffer == nullptr) {
    return;
  }
  if (!(path_flag & PATH_RAY_TRANSPARENT_BACKGROUND) || (path_flag & PATH_RAY_SINGLE_PASS_DONE)) {
    return;
  }
  if ((sd->runtime_flag & (SR_TRANSPARENT | SR_RAY_PORTAL)) && average(surface_shader_alpha(sd)) < 0.5f) {
    return;
  }
  if (falcon_heat_is_light_sample(kg, INTEGRATOR_STATE(state, path, sample))) {
    return;
  }
  const float facing = 0.35f + 0.65f * fabsf(dot(sd->N, sd->wi));
  float3 cluster = make_float3(0.5f, 0.5f, 0.5f) * facing;
  float3 level = cluster;
  float3 heat = zero_float3();
  if ((sd->type & PRIMITIVE_TRIANGLE) && sd->prim != PRIM_NONE) {
    const int base = FALCON_VIEW_STRIDE * sd->prim;
    const uint hash = __float_as_uint(kernel_data_fetch(falcon_view, base + 0));
    if (hash != 0) {
      const float hue = float(hash & 0xffffu) * (1.0f / 65535.0f);
      const float sat = 0.5f + 0.5f * float((hash >> 16) & 0xffu) * (1.0f / 255.0f);
      cluster = hsv_to_rgb(make_float3(hue, sat, 1.0f)) * facing;
      level = falcon_view_ramp(kernel_data_fetch(falcon_view, base + 1) * 0.25f) * facing;
      heat = make_float3(kernel_data_fetch(falcon_view, base + 3),
                         kernel_data_fetch(falcon_view, base + 2),
                         kernel_data_fetch(falcon_view, base + 4));
    }
  }
  if (kernel_data.integrator.falcon_view_cluster >= 0) {
    film_write_aov_pass_color(kg, state, render_buffer, kernel_data.integrator.falcon_view_cluster, cluster);
  }
  if (kernel_data.integrator.falcon_view_level >= 0) {
    film_write_aov_pass_color(kg, state, render_buffer, kernel_data.integrator.falcon_view_level, level);
  }
  if (kernel_data.integrator.falcon_view_heat >= 0) {
    film_write_aov_pass_color(kg, state, render_buffer, kernel_data.integrator.falcon_view_heat, heat);
  }
}

/* Clock for timing the hit search, 0 where there is none. */
ccl_device_forceinline long long falcon_view_clock()
{
#if defined(__KERNEL_CUDA__) || defined(__KERNEL_OPTIX__)
  return clock64();
#else
  return 0;
#endif
}

/* After the closest hit of a path segment: add its time to the falcon_bvh pass. */
ccl_device_inline void falcon_view_write_ray(KernelGlobals kg,
                                             ConstIntegratorState state,
                                             const long long cycles,
                                             ccl_global float *ccl_restrict render_buffer)
{
  if (!kernel_data.integrator.falcon_view || kernel_data.integrator.falcon_view_bvh < 0 ||
      render_buffer == nullptr)
  {
    return;
  }
  if (falcon_heat_is_light_sample(kg, INTEGRATOR_STATE(state, path, sample))) {
    return;
  }
  const float t = float(cycles) * kernel_data.integrator.falcon_view_bvh_scale;
  const bool camera = INTEGRATOR_STATE(state, path, bounce) == 0 &&
                      INTEGRATOR_STATE(state, path, transparent_bounce) == 0;
  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  /* Not through film_write_aov_pass_color: its fourth number counts the writes. */
  ccl_global float *pass = buffer + kernel_data.film.pass_aov_color +
                           kernel_data.integrator.falcon_view_bvh;
  film_write_pass_float4(pass, make_float4(t, 0.0f, 1.0f / 16.0f, camera ? t : 0.0f));
}

/* After the hit search of a shadow ray (OptiX only: the shadow kernel has the render buffer
 * there through the launch parameters). */
ccl_device_inline void falcon_view_write_shadow(KernelGlobals kg,
                                                ConstIntegratorShadowState state,
                                                const long long cycles)
{
#ifdef __KERNEL_OPTIX__
  if (!kernel_data.integrator.falcon_view || kernel_data.integrator.falcon_view_bvh < 0 ||
      kernel_params.render_buffer == nullptr)
  {
    return;
  }
  if (falcon_heat_is_light_sample(kg, INTEGRATOR_STATE(state, shadow_path, sample))) {
    return;
  }
  const float t = float(cycles) * kernel_data.integrator.falcon_view_bvh_scale;
  ccl_global float *buffer = film_pass_pixel_render_buffer_shadow(
      kg, state, kernel_params.render_buffer);
  ccl_global float *pass = buffer + kernel_data.film.pass_aov_color +
                           kernel_data.integrator.falcon_view_bvh;
  film_write_pass_float4(pass, make_float4(t, t, 1.0f / 16.0f, 0.0f));
#else
  (void)kg;
  (void)state;
  (void)cycles;
#endif
}

CCL_NAMESPACE_END
