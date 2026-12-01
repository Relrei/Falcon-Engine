/* SPDX-FileCopyrightText: 2026 Falcon Engine
 *
 * SPDX-License-Identifier: Apache-2.0 */

/* Falcon cycles-cluster: surface cache (FALCON_SURFACE_CACHE, 2026-11-16 本人「LOD外はレベルを
 * 最大にして低ポリにしてサーフェイスキャッシュを使ってサポート」「サーフェイスキャッシュはコードだけ
 * 進めて後で回してみて」). Written from the general idea of a radiance cache in world-space hashed
 * cells; no code of other caches was used.
 *
 * Cells: a hash of the position quantized to a size that grows with the distance to the camera
 * (falcon_sc_cell * distance, rounded to a power of two) and of the octant of the normal. Each
 * cell keeps the sum of the outgoing radiance estimates (rgb) and their count, over all samples
 * since the scene last changed (a running mean, view independent: only mostly diffuse surfaces
 * are stored or looked up).
 *
 * 11-24, two parts per cell (data[2 slot] and data[2 slot + 1]): with one remembered cell, the
 * cell of a vertex lost all the light from beyond the next diffuse vertex whenever the path went
 * on there (its cell not ready), while its count had grown: the means held mostly the direct
 * light (a room rendered with the cache: 108 -> 87, a door 70 -> 34). Now:
 *  - direct: what reaches the film from the vertex until the next diffuse vertex (its lights
 *    through shadow rays, the emission and background hit by its bounce), over every visit;
 *  - indirect: what comes from the next diffuse vertex on, over the visits whose path brought all
 *    of it: either a lookup there, or the whole rest of the path ("tail": the path keeps the cell
 *    and writes all that follows into its indirect part). At a next diffuse vertex whose cell is
 *    not ready, a path in the direct stage becomes the tail of its cell (one half, carrying twice
 *    what follows) or moves to the new cell (an indirect sample of nothing for the old one). A
 *    path ending in the direct stage is an indirect sample of nothing too. Every visit thus
 *    counts one indirect sample of the same weight (11-24: leaving the moves out made the tails
 *    count half of the zeros, the room 0.71 times as bright in the indirect light; now 1.00).
 * The remembered slot: -1 none, slot >= 0 the direct stage, -2 - slot the tail.
 *
 * Recording: a path remembers the cell of its last mostly diffuse vertex and its throughput on
 * arrival there. Every contribution written to the film after it (emission, lights, background,
 * direct light through shadow paths, and cache lookups further on) divided by that throughput is
 * an estimate of the radiance leaving that vertex towards the previous one, and is added to the
 * cell; the count grows by one per stored vertex. Lookups feeding later recordings carry the
 * bounces beyond, so the cells converge to the full multi-bounce radiance.
 *
 * Lookup: at a mostly diffuse vertex at least falcon_sc_bounce bounces deep (on triangles cut at
 * their coarsest level only with mode 1, on all with mode 2), a cell with at least falcon_sc_min
 * samples ends the path with throughput * mean radiance. */

#pragma once

#include "kernel/globals.h"
#include "kernel/types.h"

#include "kernel/integrator/state.h"
#include "kernel/util/colorspace.h"

#include "util/atomic.h"
#include "util/hash.h"

CCL_NAMESPACE_BEGIN

#define FALCON_SC_PROBES 8

ccl_device_inline uint falcon_sc_cas(ccl_global uint *p, const uint old_val, const uint new_val)
{
#if defined(__KERNEL_CUDA__) || defined(__KERNEL_HIP__) || defined(__KERNEL_OPTIX__)
  return atomicCAS((unsigned int *)p, old_val, new_val);
#elif !defined(__KERNEL_GPU__)
  return atomic_cas_uint32((uint32_t *)p, old_val, new_val);
#else
  /* Not written for Metal and oneAPI: never insert. */
  (void)p;
  (void)old_val;
  (void)new_val;
  return ~0u;
#endif
}

ccl_device_inline uint falcon_sc_hash(KernelGlobals kg,
                                      const float3 P,
                                      const float3 N,
                                      ccl_private uint *check)
{
  const float3 cam = make_float3(kernel_data.integrator.falcon_sc_cam_x,
                                 kernel_data.integrator.falcon_sc_cam_y,
                                 kernel_data.integrator.falcon_sc_cam_z);
  /* A negative cell: that size in metres everywhere (a bake: no camera to measure from,
   * scene.cycles.bake_spatial_cache). */
  const float cell = kernel_data.integrator.falcon_sc_cell;
  const float size = (cell < 0.0f) ? -cell : fmaxf(cell * fmaxf(len(P - cam), 1e-2f), 1e-5f);
  const int level = clamp(int(floorf(log2f(size))), -60, 60);
  const float inv_s = exp2f(float(-level));
  const int ix = int(floorf(P.x * inv_s));
  const int iy = int(floorf(P.y * inv_s));
  const int iz = int(floorf(P.z * inv_s));
  const uint nb = (N.x >= 0.0f ? 1u : 0u) | (N.y >= 0.0f ? 2u : 0u) | (N.z >= 0.0f ? 4u : 0u);
  const uint h = hash_uint4(uint(ix), uint(iy), uint(iz), uint(level + 64) * 8u + nb);
  *check = hash_uint2(h, 0x9e3779b9u) | 1u;
  return h;
}

/* The cell of P, N, or -1. With insert, an empty slot on the way is taken. */
ccl_device_inline int falcon_sc_find(KernelGlobals kg,
                                     const float3 P,
                                     const float3 N,
                                     const bool insert)
{
  uint check;
  const uint h = falcon_sc_hash(kg, P, N, &check);
  const uint mask = uint(kernel_data.integrator.falcon_sc_mask);
  ccl_global uint *keys = &kernel_data_array(falcon_sc_key)[0];
  for (uint i = 0; i < FALCON_SC_PROBES; i++) {
    const uint slot = (h + i) & mask;
    const uint k = keys[slot];
    if (k == check) {
      return int(slot);
    }
    if (k == 0u) {
      if (!insert) {
        return -1;
      }
      const uint prev = falcon_sc_cas(&keys[slot], 0u, check);
      if (prev == 0u || prev == check) {
        return int(slot);
      }
    }
  }
  return -1;
}

/* Mostly diffuse: at least 80 % of the closure sample weight in diffuse closures. */
ccl_device_inline bool falcon_sc_diffuse(const ccl_private ShaderData *sd)
{
  float diffuse = 0.0f, other = 0.0f;
  for (int i = 0; i < sd->num_closure; i++) {
    const ccl_private ShaderClosure *sc = &sd->closure[i];
    if (CLOSURE_IS_BSDF_DIFFUSE(sc->type)) {
      diffuse += sc->sample_weight;
    }
    else if (CLOSURE_IS_BSDF_OR_BSSRDF(sc->type)) {
      other += sc->sample_weight;
    }
  }
  return diffuse > 0.0f && diffuse >= 0.8f * (diffuse + other);
}

ccl_device_inline bool falcon_sc_coarse(KernelGlobals kg, const int prim)
{
  if (prim < 0 || uint(prim >> 5) >= uint(kernel_data.integrator.falcon_sc_coarse_words)) {
    return false;
  }
  return (kernel_data_array(falcon_sc_coarse)[prim >> 5] >> (prim & 31)) & 1u;
}

ccl_device_inline float3 falcon_sc_radiance(KernelGlobals kg,
                                             const Spectrum contribution,
                                             const Spectrum throughput_at_vertex)
{
  const float3 c = spectrum_to_rgb(contribution);
  const float3 t = spectrum_to_rgb(throughput_at_vertex);
  float3 L = make_float3(t.x > 1e-8f ? c.x / t.x : 0.0f,
                         t.y > 1e-8f ? c.y / t.y : 0.0f,
                         t.z > 1e-8f ? c.z / t.z : 0.0f);
  if (!isfinite_safe(L.x + L.y + L.z) || L.x + L.y + L.z < 0.0f) {
    return zero_float3();
  }
  /* Keep single fireflies from spoiling a cell for long. */
  const float cap = kernel_data.integrator.falcon_sc_clamp;
  const float m = fmaxf(L.x, fmaxf(L.y, L.z));
  if (cap > 0.0f && m > cap) {
    L *= cap / m;
  }
  return L;
}

/* Add L (and count to the count) to the direct (part 0) or indirect (part 1) sums of a cell. */
ccl_device_inline void falcon_sc_add_part(
    KernelGlobals kg, const int slot, const int part, const float3 L, const float count)
{
  ccl_global float *d = (ccl_global float *)&kernel_data_array(falcon_sc_data)[2 * slot + part];
  if (L.x + L.y + L.z > 0.0f) {
    atomic_add_and_fetch_float(d + 0, L.x);
    atomic_add_and_fetch_float(d + 1, L.y);
    atomic_add_and_fetch_float(d + 2, L.z);
  }
  if (count != 0.0f) {
    atomic_add_and_fetch_float(d + 3, count);
  }
}

/* Add a contribution written to the film to the cell of the vertex it passed through: to its
 * direct part in the direct stage, to its indirect part in the tail. */
ccl_device_inline void falcon_sc_add(KernelGlobals kg,
                                     const int remembered,
                                     const Spectrum contribution,
                                     const Spectrum throughput_at_vertex)
{
  if (remembered == -1) {
    return;
  }
  const float3 L = falcon_sc_radiance(kg, contribution, throughput_at_vertex);
  if (remembered >= 0) {
    falcon_sc_add_part(kg, remembered, 0, L, 0.0f);
  }
  else {
    falcon_sc_add_part(kg, -2 - remembered, 1, L, 0.0f);
  }
}

/* A path ending in the direct stage of a cell (Russian roulette, an escape, the last bounce): a
 * whole indirect sample of nothing. Without it the indirect means were those of the surviving
 * paths, whose throughput carries 1 / the continuation probability (11-24: 108 -> 126). */
ccl_device_inline void falcon_sc_path_end(KernelGlobals kg, IntegratorState state)
{
  if (!kernel_data.integrator.falcon_sc) {
    return;
  }
  const int remembered = INTEGRATOR_STATE(state, path, falcon_sc_slot);
  if (remembered >= 0 && uint(remembered) <= uint(kernel_data.integrator.falcon_sc_mask)) {
    falcon_sc_add_part(kg, remembered, 1, zero_float3(), 1.0f);
  }
  INTEGRATOR_STATE_WRITE(state, path, falcon_sc_slot) = -1;
}

ccl_device_inline void falcon_sc_record_path(KernelGlobals kg,
                                             ConstIntegratorState state,
                                             const Spectrum contribution)
{
  if (!kernel_data.integrator.falcon_sc) {
    return;
  }
  falcon_sc_add(kg,
                INTEGRATOR_STATE(state, path, falcon_sc_slot),
                contribution,
                INTEGRATOR_STATE(state, path, falcon_sc_throughput));
}

ccl_device_inline void falcon_sc_record_shadow(KernelGlobals kg,
                                               ConstIntegratorShadowState state,
                                               const Spectrum contribution)
{
  if (!kernel_data.integrator.falcon_sc) {
    return;
  }
  falcon_sc_add(kg,
                INTEGRATOR_STATE(state, shadow_path, falcon_sc_slot),
                contribution,
                INTEGRATOR_STATE(state, shadow_path, falcon_sc_throughput));
}

CCL_NAMESPACE_END
