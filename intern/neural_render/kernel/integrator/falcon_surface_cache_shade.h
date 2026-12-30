/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 * SPDX-FileCopyrightText: 2026 Relrei
 *
 * SPDX-License-Identifier: Apache-2.0 */

/* Falcon cycles-cluster: surface cache lookup and store at a surface vertex
 * (film/falcon_surface_cache.h). */

#pragma once

#include "kernel/film/falcon_surface_cache.h"
#include "kernel/film/light_passes.h"

CCL_NAMESPACE_BEGIN

/* At a mostly diffuse vertex deep enough (and on a triangle cut at its coarsest level with mode
 * 1): a cell with enough samples ends the path with throughput * its mean radiance. True when the
 * path ends here. After the emission of this vertex is written (the cells hold what leaves a
 * vertex beyond its own emission). */
ccl_device_inline bool falcon_sc_lookup(KernelGlobals kg,
                                        IntegratorState state,
                                        const ccl_private ShaderData *sd,
                                        ccl_global float *ccl_restrict render_buffer)
{
  const int mode = kernel_data.integrator.falcon_sc;
  if (!mode) {
    return false;
  }
  if (int(INTEGRATOR_STATE(state, path, bounce)) < kernel_data.integrator.falcon_sc_bounce) {
    return false;
  }
  if (mode == 1 && !((sd->type & PRIMITIVE_TRIANGLE) && falcon_sc_coarse(kg, sd->prim))) {
    return false;
  }
  if (!falcon_sc_diffuse(sd)) {
    return false;
  }
  const int slot = falcon_sc_find(kg, sd->P, sd->N, false);
  if (slot < 0) {
    return false;
  }
  const float4 dd = kernel_data_fetch(falcon_sc_data, 2 * slot);
  const float4 di = kernel_data_fetch(falcon_sc_data, 2 * slot + 1);
  const float min_samples = kernel_data.integrator.falcon_sc_min;
  if (!(dd.w >= min_samples) || !(di.w >= fmaxf(0.25f * min_samples, 1.0f))) {
    return false;
  }
  const Spectrum L = rgb_to_spectrum(make_float3(dd.x, dd.y, dd.z) / dd.w +
                                     make_float3(di.x, di.y, di.z) / di.w);

  Spectrum contribution = INTEGRATOR_STATE(state, path, throughput) * L;
  film_clamp_light(kg, &contribution, INTEGRATOR_STATE(state, path, bounce));
  /* Feeds the indirect part of the cell of the previous stored vertex, carrying the bounces
   * beyond: a whole indirect sample in the direct stage (counted), the end of the tail else. */
  const int remembered = INTEGRATOR_STATE(state, path, falcon_sc_slot);
  if (remembered != -1 && kernel_data.integrator.falcon_sc) {
    const float3 Lr = falcon_sc_radiance(
        kg, contribution, INTEGRATOR_STATE(state, path, falcon_sc_throughput));
    if (remembered >= 0) {
      falcon_sc_add_part(kg, remembered, 1, Lr, 1.0f);
    }
    else {
      falcon_sc_add_part(kg, -2 - remembered, 1, Lr, 0.0f);
    }
    /* Counted: the end of the path must not count it again (falcon_sc_path_end). */
    INTEGRATOR_STATE_WRITE(state, path, falcon_sc_slot) = -1;
  }

  ccl_global float *buffer = film_pass_pixel_render_buffer(kg, state, render_buffer);
  const PathRayVisibility path_visibility = INTEGRATOR_STATE(state, path, visibility);
  const uint32_t path_flag = INTEGRATOR_STATE(state, path, flag);
  const int sample = INTEGRATOR_STATE(state, path, sample);
  film_write_combined_pass(kg, path_visibility, path_flag, sample, contribution, buffer);
  /* The light passes too (as for the emission seen after a bounce, the diffuse or glossy indirect
   * pass of the path): a bake writes only these (11-24, the spatial cache of the lightmap bake). */
  film_write_emission_or_background_pass(
      kg, state, contribution, buffer, kernel_data.film.pass_emission, LIGHTGROUP_NONE);
  return true;
}

/* Remember this vertex for the contributions after it (before the direct light and the bounce
 * change the throughput). Vertices that are not mostly diffuse keep the previous one. */
ccl_device_inline void falcon_sc_store(KernelGlobals kg,
                                       IntegratorState state,
                                       const ccl_private ShaderData *sd)
{
  if (!kernel_data.integrator.falcon_sc || !falcon_sc_diffuse(sd)) {
    return;
  }
  /* The baked point of a bake is not stored: the bake makes it a white diffuse for the
   * camera ray (the bounces see the material), so its light is not that of the surface. */
  if (kernel_data.bake.use && INTEGRATOR_STATE(state, path, bounce) == 0) {
    return;
  }
  const int remembered = INTEGRATOR_STATE(state, path, falcon_sc_slot);
  if (remembered < -1) {
    /* The tail of a cell: everything after goes to it. */
    return;
  }
  if (remembered >= 0) {
    /* The next diffuse vertex of a path in the direct stage, its cell not ready (else the lookup
     * ended the path): the tail of the old cell, or (one half) on to the new cell. */
    const uint h = hash_uint3(__float_as_uint(sd->P.x) ^ __float_as_uint(sd->P.z),
                              uint(INTEGRATOR_STATE(state, path, sample)),
                              uint(INTEGRATOR_STATE(state, path, bounce)) * 0x9e3779b9u +
                                  __float_as_uint(sd->P.y));
    /* Either way one indirect sample of the old cell: the tail (one half) carries twice what
     * follows (its remembered throughput halved), the move to the new cell nothing. Before
     * (11-24), a move left the sample out while the paths ending in the direct stage counted
     * nothing at full weight: the tails, the only samples with light, had half the weight of the
     * zeros (a room rendered with the cache 108 -> 103, a door 70 -> 59). */
    falcon_sc_add_part(kg, remembered, 1, zero_float3(), 1.0f);
    if (h & 1u) {
      INTEGRATOR_STATE_WRITE(state, path, falcon_sc_slot) = -2 - remembered;
      INTEGRATOR_STATE_WRITE(state, path, falcon_sc_throughput) =
          0.5f * INTEGRATOR_STATE(state, path, falcon_sc_throughput);
      return;
    }
  }
  const int slot = falcon_sc_find(kg, sd->P, sd->N, true);
  INTEGRATOR_STATE_WRITE(state, path, falcon_sc_slot) = slot;
  if (slot >= 0) {
    INTEGRATOR_STATE_WRITE(state, path, falcon_sc_throughput) = INTEGRATOR_STATE(
        state, path, throughput);
    falcon_sc_add_part(kg, slot, 0, zero_float3(), 1.0f);
  }
}

CCL_NAMESPACE_END
