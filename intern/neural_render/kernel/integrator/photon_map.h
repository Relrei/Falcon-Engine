/* SPDX-FileCopyrightText: 2026 Falcon Engine
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Falcon Cycles-expansion photon mapping for caustics (11-15 本人「1~3を入れてみて実際に機能するか
 * 見てみたい」, LuxCore's PhotonGI caustic cache as the model; written for the Cycles kernel).
 *
 * At the start of a frame a photon pass sends light paths (kernel/integrator/init_from_light.h) and
 * stores a photon where a path that went through one or more nearly specular bounces reaches a nearly
 * diffuse surface (L S+ D). PathTraceWorkGPU sorts them into a hash grid. A camera path whose bounces
 * so far were all specular gathers the photons around its first nearly diffuse vertex: that gives the
 * caustics seen through glass or water (E S+ D S+ L), which light tracing cannot connect to the camera.
 * On the first hit, light tracing takes the caustics when it is on (sharper, unbiased); photon mapping
 * takes them there too when it is off. The camera paths leave out what the technique takes
 * (light_trace_camera_path_skips_light()).
 *
 *   L = strength * sum over the photons within r of f(wi, wo) * power / (pi r^2) / light paths
 *
 * Each photon is 3 float4: position, incoming direction (towards where the light came from), power,
 * with the geometric normal in their w. */

#pragma once

#include "kernel/closure/bsdf.h"
#include "kernel/integrator/init_from_light.h"

CCL_NAMESPACE_BEGIN

/* Gather only the photons whose surface normal is within about 10 degrees of the gathering one
 * (matches LuxCore PhotonGI caustic normal angle for sharper caustic edges). */
#define NR_PHOTON_NORMAL_MIN_COS 0.9848f

/* The most photons a gather looks at (photon_map_gather()). */
#define NR_PHOTON_GATHER_MAX 8192u

/* A gather where more photons than this lie within the radius narrows its radius to about this many
 * (photon_map_gather()), down to NR_PHOTON_GATHER_MIN_RADIUS of it. The frame's radius is set for
 * about as many where the photons are on average (PathTraceWorkGPU::render_photons()). */
#define NR_PHOTON_GATHER_K 64.0f
#define NR_PHOTON_GATHER_MIN_RADIUS (1.0f / 32.0f)

ccl_device_inline uint photon_map_cell_hash(const int3 c, const uint size)
{
  return (uint(c.x) * 73856093u ^ uint(c.y) * 19349663u ^ uint(c.z) * 83492791u) % size;
}

ccl_device_inline int3 photon_map_cell(const float3 P, const float cell_size)
{
  return make_int3(int(floorf(P.x / cell_size)), int(floorf(P.y / cell_size)), int(floorf(P.z / cell_size)));
}

/* Whether the caustics arrive here for the camera from light tracing and photon mapping: a vertex
 * whose closures are all nearly diffuse reflection (LuxCore likewise keeps its caustic cache to
 * diffuse materials). A vertex mixing nearly specular closures, or with transmission (rough glass,
 * translucency), is left to path tracing entirely: the light paths do not end there and the
 * camera path keeps its caustics (11-15 junkshop: its jars, a principled with transmission from
 * a texture, rough in places, got the caustics behind them twice, +0.7% of the image). */
ccl_device_inline bool photon_map_diffuse_vertex(const ccl_private ShaderData *sd)
{
  bool any = false;
  for (int i = 0; i < sd->num_closure; i++) {
    const ccl_private ShaderClosure *sc = &sd->closure[i];
    if (!CLOSURE_IS_BSDF(sc->type) || !(sc->sample_weight > 0.0f)) {
      continue;
    }
    if (bsdf_get_specular_roughness_squared(sc) < NR_LIGHT_TRACE_SPECULAR_ALPHA_SQUARED ||
        CLOSURE_IS_BSDF_TRANSMISSION(sc->type) || CLOSURE_IS_GLASS(sc->type) ||
        sc->type == CLOSURE_BSDF_TRANSLUCENT_ID)
    {
      return false;
    }
    any = true;
  }
  return any;
}

/* Next event estimation at a vertex of a camera path's open caustic chain (after its first nearly
 * diffuse vertex, with only nearly specular bounces since): a light sample through a nearly
 * specular closure here makes L S+ D, which light tracing or photon mapping carries. The share the
 * camera path keeps is the one of the nearly diffuse closures in the BSDF sampling pdf towards the
 * light, as the BSDF sampled bounce keeps a light it reaches through them only (11-15: without it,
 * the glass and the low roughness glossy of junkshop got their caustics twice, +1.4% of the image). */
ccl_device float photon_map_nee_kept_share(KernelGlobals kg,
                                           ccl_private ShaderData *sd,
                                           const float3 wo)
{
  float pdf_all = 0.0f;
  float pdf_rough = 0.0f;
  for (int i = 0; i < sd->num_closure; i++) {
    const ccl_private ShaderClosure *sc = &sd->closure[i];
    if (!CLOSURE_IS_BSDF(sc->type) || !(sc->sample_weight > 0.0f)) {
      continue;
    }
    float pdf = 0.0f;
    bsdf_eval(kg, sd, sc, wo, &pdf);
    const float w = pdf * sc->sample_weight;
    pdf_all += w;
    if (bsdf_get_specular_roughness_squared(sc) >= NR_LIGHT_TRACE_SPECULAR_ALPHA_SQUARED) {
      pdf_rough += w;
    }
  }
  return (pdf_all > 0.0f) ? pdf_rough / pdf_all : 1.0f;
}

/* Photon pass: store a photon at this nearly diffuse vertex of a light path. */
/* Caustics Override Dispersion (11-21 本人「分散(マテリアルの分散とは別)RGBでの分離する方も使えるように」):
 * each light path of the photon pass carries one of red, green and blue, chosen from its pixel and
 * sample, so the same along the path. */
ccl_device_inline int photon_map_dispersion_channel(ConstIntegratorState state)
{
  return int(hash_uint2(INTEGRATOR_STATE(state, path, rng_pixel),
                        INTEGRATOR_STATE(state, path, sample) ^ 0x2c1b3c6du) %
             3u);
}

/* The refracting closures of this vertex of a light path of the photon pass bend the path's
 * channel more or less: the index of refraction minus 1 times 1 - 0.2 Dispersion for red, as it is
 * for green, 1 + 0.2 Dispersion for blue (the closure IOR is already 1 / IOR on a back face).
 * Past 0.2 Dispersion = 0.5 red goes on as 0.25 / (0.2 Dispersion), so that it never stops bending
 * (the higher limit of 11-23 本人「上限上げたい」; the same up to 2.5 as before). */
ccl_device_inline void photon_map_disperse(KernelGlobals kg,
                                           ConstIntegratorState state,
                                           ccl_private ShaderData *sd)
{
  const float x = 0.2f * kernel_data.integrator.nr_caustic_dispersion;
  const int channel = photon_map_dispersion_channel(state);
  const float scale = (channel == 2) ? 1.0f + x :
                      (channel == 1) ? 1.0f :
                      (x <= 0.5f)    ? 1.0f - x :
                                       0.25f / x;
  for (int c = 0; c < sd->num_closure; c++) {
    ccl_private ShaderClosure *sc = &sd->closure[c];
    if (!(CLOSURE_IS_GLASS(sc->type) || CLOSURE_IS_REFRACTION(sc->type))) {
      continue;
    }
    ccl_private MicrofacetBsdf *bsdf = (ccl_private MicrofacetBsdf *)sc;
    const float eta = bsdf->ior;
    if (eta > 1.0f) {
      bsdf->ior = 1.0f + (eta - 1.0f) * scale;
    }
    else if (eta > 0.0f && eta < 1.0f) {
      bsdf->ior = 1.0f / (1.0f + (1.0f / eta - 1.0f) * scale);
    }
  }
}

ccl_device_forceinline void photon_map_store(KernelGlobals kg,
                                             ConstIntegratorState state,
                                             const ccl_private ShaderData *sd)
{
  if (!photon_map_diffuse_vertex(sd) || kernel_data_array(nr_photon_counter) == nullptr) {
    return;
  }
  const Spectrum power = INTEGRATOR_STATE(state, path, throughput);
  if (!(average(power) > 0.0f) || !isfinite_safe(average(power))) {
    return;
  }
  /* A full storage keeps a random part of the photons (reservoir sampling: the n-th takes a random
   * slot with probability capacity / n), which stands for all of them by the count found
   * (PathTraceWorkGPU::render_photons()). Keeping the first ones kept the short paths and gave too
   * bright caustics (11-15: the window test with 1000 photons asked for, 2.80 against 2.51). Two
   * photons taking a slot at the same time may mix theirs, seldom enough to leave. */
  const uint capacity = uint(kernel_data.integrator.nr_photon_capacity);
  uint index = atomic_fetch_and_add_uint32(&kernel_data_array(nr_photon_counter)[0], 1);
  if (index >= capacity) {
    index = hash_uint2(index, 0x5bd1e995u) % (index + 1);
    if (index >= capacity) {
      return;
    }
  }
  float3 rgb = spectrum_to_rgb(power);
  if (kernel_data.integrator.nr_caustic_dispersion > 0.0f) {
    /* Only the path's channel, three times: the three channels of the paths add up to white. */
    const int channel = photon_map_dispersion_channel(state);
    rgb = make_float3(channel == 0 ? 3.0f * rgb.x : 0.0f,
                      channel == 1 ? 3.0f * rgb.y : 0.0f,
                      channel == 2 ? 3.0f * rgb.z : 0.0f);
  }
  ccl_global float4 *photon = kernel_data_array(nr_photons) + 3 * index;
  /* The geometric normal, facing where the photon came from, goes in the w of the three. */
  photon[0] = make_float4(sd->P.x, sd->P.y, sd->P.z, sd->Ng.x);
  photon[1] = make_float4(sd->wi.x, sd->wi.y, sd->wi.z, sd->Ng.y);
  photon[2] = make_float4(rgb.x, rgb.y, rgb.z, sd->Ng.z);

  /* The light tracing guide learns from the photons too. */
  const uint guide_cell = INTEGRATOR_STATE(state, path, nr_light_guide_cell);
  if (guide_cell != NR_LIGHT_GUIDE_NONE && kernel_data_array(nr_light_guide_hist) != nullptr) {
    atomic_add_and_fetch_float(&kernel_data_array(nr_light_guide_hist)[guide_cell], average(power));
  }
}

/* Bake photon GI (NR_BIDIR_BAKE_GI_FLAG): the light leaving this nearly diffuse vertex towards the
 * path from all the photons within the radius (direct and indirect light alike), a plain disc:
 *
 *   L = sum over the photons within r of f(wi, wo) * power / (pi r^2) / light paths
 *
 * Without the looks of the caustic gather (spread, glow, sharpness, line boost, strength). */
ccl_device Spectrum photon_map_gather_gi(KernelGlobals kg, ccl_private ShaderData *sd)
{
  const float r = kernel_data.integrator.nr_photon_radius;
  const uint size = uint(kernel_data.integrator.nr_photon_grid_size);
  if (!(r > 0.0f) || size == 0 || kernel_data_array(nr_photon_cells) == nullptr) {
    return zero_spectrum();
  }
  const float r2 = r * r;
  const int3 base = photon_map_cell(sd->P, r);
  const ccl_global uint *cells = kernel_data_array(nr_photon_cells);
  const ccl_global float4 *photons = kernel_data_array(nr_photons);

  uint buckets[27];
  int num_buckets = 0;
  uint total = 0;
  for (int dz = -1; dz <= 1; dz++) {
    for (int dy = -1; dy <= 1; dy++) {
      for (int dx = -1; dx <= 1; dx++) {
        const uint h = photon_map_cell_hash(make_int3(base.x + dx, base.y + dy, base.z + dz), size);
        bool seen = false;
        for (int b = 0; b < num_buckets; b++) {
          seen |= (buckets[b] == h);
        }
        if (!seen) {
          buckets[num_buckets++] = h;
          total += cells[h + 1] - cells[h];
        }
      }
    }
  }
  if (total == 0) {
    return zero_spectrum();
  }
  /* At most NR_PHOTON_GATHER_MAX looked at, every stride-th one weighted by the stride. */
  const uint stride = (total + NR_PHOTON_GATHER_MAX - 1) / NR_PHOTON_GATHER_MAX;
  uint next = (stride > 1) ? hash_uint3(__float_as_uint(sd->P.x),
                                        __float_as_uint(sd->P.y),
                                        __float_as_uint(sd->P.z)) %
                                 stride :
                             0;
  uint offset = 0;
  Spectrum sum = zero_spectrum();
  for (int b = 0; b < num_buckets; b++) {
    const uint start = cells[buckets[b]];
    const uint len = cells[buckets[b] + 1] - start;
    for (; next < offset + len; next += stride) {
      const uint i = start + (next - offset);
      const float4 p = photons[3 * i];
      const float3 d = make_float3(p.x, p.y, p.z) - sd->P;
      if (dot(d, d) > r2) {
        continue;
      }
      const float4 w = photons[3 * i + 1];
      const float4 q = photons[3 * i + 2];
      if (dot(make_float3(p.w, w.w, q.w), sd->Ng) < NR_PHOTON_NORMAL_MIN_COS) {
        continue;
      }
      const float3 wi = make_float3(w.x, w.y, w.z);
      const float cos_in = dot(wi, sd->N);
      if (!(fabsf(cos_in) > 1e-4f)) {
        continue;
      }
      Spectrum f = zero_spectrum();
      for (int c = 0; c < sd->num_closure; c++) {
        const ccl_private ShaderClosure *sc = &sd->closure[c];
        if (!CLOSURE_IS_BSDF(sc->type)) {
          continue;
        }
        float pdf = 0.0f;
        f += bsdf_eval(kg, sd, sc, wi, &pdf) * sc->weight;
      }
      /* bsdf_eval() includes the cosine, which the arriving power already has. */
      sum += f * rgb_to_spectrum(make_float3(q.x, q.y, q.z)) / fabsf(cos_in);
    }
    offset += len;
  }
  return sum * (float(stride) * kernel_data.integrator.nr_photon_inv_paths / (M_PI_F * r2));
}

/* Camera path: the caustic radiance at this vertex from the photons around it, through its nearly
 * diffuse closures. */
ccl_device Spectrum photon_map_gather(KernelGlobals kg, ccl_private ShaderData *sd, const uint sample)
{
  const float r = kernel_data.integrator.nr_photon_radius;
  const uint size = uint(kernel_data.integrator.nr_photon_grid_size);
  if (!(r > 0.0f) || size == 0 || kernel_data_array(nr_photon_cells) == nullptr) {
    return zero_spectrum();
  }
  const float r2 = r * r;
  /* Caustic Spread (11-18 本人「折り返しの量は維持しつつ強度を上げて、範囲も」): gather around a point
   * moved along the surface, Gaussian with sigma (spread - 1) times the radius. The same photons a
   * gather (a wider radius took 1.6 times as long at 2); the samples average it. The move is the same
   * for every pixel of a sample, so that neighbouring pixels read neighbouring photons (a move of
   * its own per pixel scattered the reads: 13% slower at 2). */
  float3 P = sd->P;
  float spread = kernel_data.integrator.nr_caustic_spread;
  /* Caustics Override Glow (11-21 本人「くっきり見える筋と薄く広がる感じ」): besides the caustic
   * itself, Glow times its light blurred Glow Radius photon radii wide. Each gather is one or the
   * other, chosen per pixel (one for the whole frame flickered between them), weighted so that the
   * samples add up to both. The fold lines are not blurred, unlike Caustic Spread. */
  const float glow = kernel_data.integrator.nr_caustic_glow;
  float glow_weight = 1.0f;
  bool is_glow = false;
  if (glow > 0.0f) {
    /* Cap glow probability at 0.5 so the sharp caustic keeps at least 50% of samples (weight <= 2)
     * instead of starving and producing extreme fireflies at high glow values. */
    const float q = clamp(glow / (1.0f + glow), 0.05f, 0.50f);
    const float u = float(hash_uint3(__float_as_uint(sd->P.x) ^ sample,
                                     __float_as_uint(sd->P.y),
                                     __float_as_uint(sd->P.z) ^ 0x68bc21ebu) >>
                          8) *
                    (1.0f / 16777216.0f);
    is_glow = (u < q);
    glow_weight = is_glow ? glow / q : 1.0f / (1.0f - q);
    if (is_glow) {
      spread = 1.0f + kernel_data.integrator.nr_caustic_glow_radius;
    }
  }
  if (spread > 1.0f) {
    const uint h = is_glow ?
                       hash_uint3(__float_as_uint(sd->P.x) ^ (sample * 0x9E3779B1u),
                                  __float_as_uint(sd->P.y) ^ 0x5bd1e995u,
                                  __float_as_uint(sd->P.z) ^ (sample * 0x85ebca6bu)) :
                       hash_uint(sample * 0x9E3779B1u + 0x5bd1e995u);
    const float u1 = (float(h & 0xffffu) + 0.5f) * (1.0f / 65536.0f);
    const float u2 = float(h >> 16) * (1.0f / 65536.0f);
    float3 T, B;
    make_orthonormals(sd->Ng, &T, &B);
    const float rad = (spread - 1.0f) * r * sqrtf(-2.0f * logf(u1));
    P += rad * (cosf(M_2PI_F * u2) * T + sinf(M_2PI_F * u2) * B);
  }
  const int3 base = photon_map_cell(P, r);
  const ccl_global uint *cells = kernel_data_array(nr_photon_cells);
  const ccl_global float4 *photons = kernel_data_array(nr_photons);

  /* The neighbouring cells, each bucket once: two cells hashed to the same bucket would count its
   * photons twice. */
  uint buckets[27];
  int num_buckets = 0;
  uint total = 0;
  for (int dz = -1; dz <= 1; dz++) {
    for (int dy = -1; dy <= 1; dy++) {
      for (int dx = -1; dx <= 1; dx++) {
        const uint h = photon_map_cell_hash(make_int3(base.x + dx, base.y + dy, base.z + dz), size);
        bool seen = false;
        for (int b = 0; b < num_buckets; b++) {
          seen |= (buckets[b] == h);
        }
        if (!seen) {
          buckets[num_buckets++] = h;
          total += cells[h + 1] - cells[h];
        }
      }
    }
  }
  if (total == 0) {
    return zero_spectrum();
  }

  /* At most NR_PHOTON_GATHER_MAX photons are looked at: with more (the core of a focused caustic),
   * every stride-th one from a random start, weighted by the stride. Cutting the rest off lost their
   * light (11-15: the caustic seen through the window test's glass ball, 1.74 against 2.99). */
  /* With Caustic Spread the caustics are blurred, so fewer photons a gather do: at most
   * NR_PHOTON_GATHER_MAX / (4 spread^2), at least 256. A wider caustic has more pixels gathering, and
   * looking at them all took 1.5 times as long at 2 (11-18 the center test, photon mapping only). */
  const uint gather_max = (spread > 1.0f) ?
                              max(256u, uint(float(NR_PHOTON_GATHER_MAX) / (4.0f * spread * spread))) :
                              NR_PHOTON_GATHER_MAX;
  const uint stride = (total + gather_max - 1) / gather_max;
  uint next = (stride > 1) ? hash_uint3(__float_as_uint(sd->P.x),
                                        __float_as_uint(sd->P.y),
                                        __float_as_uint(sd->P.z) ^ __float_as_uint(sd->wi.x)) %
                                 stride :
                             0;
  const uint first = next;

  /* The radius of this gather: where the photons crowd (the core of a focused caustic, of a sun
   * through glass), narrowed to about NR_PHOTON_GATHER_K of the photons looked at, which keeps that
   * core sharp; the frame's radius elsewhere (11-15: the window test, RMSE 1.34 to 1.31; the sky
   * test's floor seen through its ball is no measure, its reference has fireflies there even at
   * 1024 samples). The photons counted are the ones the gather below would take, but for the
   * closures. */
  uint within = 0;
  {
    uint offset = 0;
    for (int b = 0; b < num_buckets; b++) {
      const uint start = cells[buckets[b]];
      const uint len = cells[buckets[b] + 1] - start;
      for (; next < offset + len; next += stride) {
        const uint i = start + (next - offset);
        const float4 p = photons[3 * i];
        const float3 d = make_float3(p.x, p.y, p.z) - P;
        if (dot(d, d) <= r2 &&
            dot(make_float3(p.w, photons[3 * i + 1].w, photons[3 * i + 2].w), sd->Ng) >=
                NR_PHOTON_NORMAL_MIN_COS)
        {
          within++;
        }
      }
      offset += len;
    }
  }
  if (within == 0) {
    return zero_spectrum();
  }
  /* Average photons per gather for this frame (stored in nr_caustic_pad1), so crowd-based
   * Override features (Line Boost, Folds Only, Sharpness) stay responsive even when the gather
   * radius is clamped by scene extent or shrunk progressively. */
  const float avg_k = (kernel_data.integrator.nr_caustic_pad1 > 0.0f) ?
                          kernel_data.integrator.nr_caustic_pad1 :
                          NR_PHOTON_GATHER_K;
  /* Caustics Override Sharpness: a narrower gather, and a smaller narrowest one where the photons
   * crowd, for thinner fold lines (and more noise). Not for the glow (glow keeps full r to stay
   * smooth without spikes when jitter hits a caustic core). */
  const float sharpness = is_glow ? 0.0f : kernel_data.integrator.nr_caustic_sharpness;
  const float r_gather = is_glow ?
                             r :
                             (((float(within) > avg_k) ?
                                   r * fmaxf(sqrtf(avg_k / float(within)),
                                             NR_PHOTON_GATHER_MIN_RADIUS * (1.0f - 0.75f * sharpness)) :
                                   r) *
                              (1.0f - 0.6f * sharpness));
  const float r2_gather = r_gather * r_gather;
  /* Caustics Override Line Boost: brighter where the photons crowd more than avg_k in
   * the frame's radius (the fold lines and the focus), by the photon density to the power of half
   * the boost; the rest stays as it is. Not for the glow. */
  float line_boost = 1.0f;
  if (!is_glow && kernel_data.integrator.nr_caustic_line_boost > 0.0f) {
    const float crowd = float(within) * float(stride) / avg_k;
    if (crowd > 1.0f) {
      line_boost = fminf(powf(crowd, 0.5f * kernel_data.integrator.nr_caustic_line_boost),
                         4096.0f);
    }
  }
  /* Caustics Override Dispersion, Folds Only: the photons keep their colour where they crowd more
   * than avg_k in the frame's radius (as for Line Boost), fully from 4 times that, and
   * give plain light (the mean of their three channels) where they do not, and in the glow. */
  float fold_colour = 1.0f;
  if ((kernel_data.integrator.bidirectional_pad1 & NR_BIDIR_DISPERSION_FOLDS_FLAG) &&
      kernel_data.integrator.nr_caustic_dispersion > 0.0f)
  {
    const float crowd = float(within) * float(stride) / avg_k;
    fold_colour = is_glow ? 0.0f : clamp((crowd - 1.0f) * (1.0f / 3.0f), 0.0f, 1.0f);
  }

  next = first;
  uint offset = 0;
  Spectrum sum = zero_spectrum();
  for (int b = 0; b < num_buckets; b++) {
    const uint start = cells[buckets[b]];
    const uint len = cells[buckets[b] + 1] - start;
    for (; next < offset + len; next += stride) {
      const uint i = start + (next - offset);
      const float4 p = photons[3 * i];
      const float3 d = make_float3(p.x, p.y, p.z) - P;
      if (dot(d, d) > r2_gather) {
        continue;
      }
      const float4 w = photons[3 * i + 1];
      const float4 q = photons[3 * i + 2];
      /* Only the photons of a surface facing the same way: not the ones on the other side of a
       * thin object, or of a nearby surface at an angle (11-15 junkshop: the photons under its
       * table cloth, thinner than the radius, lit its top; LuxCore keeps them apart likewise). */
      if (dot(make_float3(p.w, w.w, q.w), sd->Ng) < NR_PHOTON_NORMAL_MIN_COS) {
        continue;
      }
      const float3 wi = make_float3(w.x, w.y, w.z);
      const float cos_in = dot(wi, sd->N);
      if (!(fabsf(cos_in) > 1e-4f)) {
        continue;
      }
      Spectrum f = zero_spectrum();
      for (int c = 0; c < sd->num_closure; c++) {
        const ccl_private ShaderClosure *sc = &sd->closure[c];
        if (!CLOSURE_IS_BSDF(sc->type) ||
            bsdf_get_specular_roughness_squared(sc) < NR_LIGHT_TRACE_SPECULAR_ALPHA_SQUARED)
        {
          continue;
        }
        float pdf = 0.0f;
        f += bsdf_eval(kg, sd, sc, wi, &pdf) * sc->weight;
      }
      /* Normalized Jensen cone filter (3*(1 - d/r)): integrates to 1.0 over the gather disc and
       * avoids the grainy per-photon pinprick noise caused by sharp Gaussian core spikes. */
      const float dist_ratio = sqrtf(dot(d, d) / max(r2_gather, 1e-10f));
      const float cone_w = max(1.0f - dist_ratio, 0.0f);
      const float edge_w = 3.0f * cone_w;
      /* bsdf_eval() includes the cosine, which the arriving power already has. */
      float3 rgb = make_float3(q.x, q.y, q.z);
      if (fold_colour < 1.0f) {
        const float plain = (rgb.x + rgb.y + rgb.z) * (1.0f / 3.0f);
        rgb = plain + fold_colour * (rgb - make_float3(plain, plain, plain));
      }
      sum += f * rgb_to_spectrum(rgb) * (edge_w / fabsf(cos_in));
    }
    offset += len;
  }
  sum *= float(stride) * glow_weight * line_boost;
  return sum * (kernel_data.integrator.nr_photon_inv_paths * kernel_data.integrator.nr_photon_strength /
                (M_PI_F * r2_gather));
}

CCL_NAMESPACE_END
