/* SPDX-FileCopyrightText: 2026 Falcon
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Falcon cycles-cluster: rays from the lights for the hit counts (2026-11-12 本人「双方向を
 * 認識できるようにcyclesカスタムできる？」「進めて」).
 *
 * Only while the hits are counted with FALCON_CLUSTER_LOD_HEAT_LIGHT (integrator
 * falcon_cluster_heat == 2): every odd sample starts from a light instead of the camera and
 * then bounces like any path. Its hits go to the light counts (and the caustic counts after a
 * mirror, glass or glossy bounce), not to the camera ones, and its shadow rays are not counted.
 * The image of that render is not meant to be looked at.
 *
 * The light is picked by a rough power: lamps by their strength, the sun and the sky by their
 * strength times the area of the scene's bounding disk. Mesh lights (emission shaders on
 * objects) are not sampled. Sun and sky rays start on a disk around the scene's bounding sphere
 * (integrator falcon_heat_cx/cy/cz/r). */

#pragma once

#include "kernel/globals.h"
#include "kernel/light/background.h"
#include "kernel/sample/mapping.h"

#include "util/hash.h"

CCL_NAMESPACE_BEGIN

ccl_device_inline bool falcon_heat_is_light_sample(KernelGlobals kg, const uint sample)
{
  return kernel_data.integrator.falcon_cluster_heat == 2 && (sample & 1u);
}

ccl_device_inline float falcon_heat_light_weight(KernelGlobals kg, const ccl_global KernelLight *klight)
{
  const float s = (fabsf(klight->strength[0]) + fabsf(klight->strength[1]) +
                   fabsf(klight->strength[2])) *
                  (1.0f / 3.0f);
  const float r = kernel_data.integrator.falcon_heat_r;
  switch (klight->type) {
    case LIGHT_POINT:
    case LIGHT_SPOT:
    case LIGHT_AREA:
      return s;
    case LIGHT_SUN:
      return s * M_PI_F * r * r;
    case LIGHT_BACKGROUND:
      return s * M_PI_F * M_PI_F * r * r;
    default:
      return 0.0f;
  }
}

/* Replaces the camera ray by a ray leaving a light. Returns false when there is no light. */
ccl_device bool falcon_heat_light_ray(KernelGlobals kg,
                                      const uint rng_pixel,
                                      const uint sample,
                                      ccl_private Ray *ray)
{
  const int num_lights = kernel_data.integrator.num_lights;
  if (num_lights == 0) {
    return false;
  }
  const uint seed = hash_uint2(rng_pixel, sample);
  const float u_pick = hash_uint2_to_float(seed, 1u);
  const float2 u_pos = make_float2(hash_uint2_to_float(seed, 2u), hash_uint2_to_float(seed, 3u));
  const float2 u_dir = make_float2(hash_uint2_to_float(seed, 4u), hash_uint2_to_float(seed, 5u));

  float total = 0.0f;
  for (int i = 0; i < num_lights; i++) {
    total += falcon_heat_light_weight(kg, &kernel_data_fetch(lights, i));
  }
  if (!(total > 0.0f)) {
    return false;
  }
  int index = num_lights - 1;
  float acc = 0.0f;
  const float target = u_pick * total;
  for (int i = 0; i < num_lights; i++) {
    acc += falcon_heat_light_weight(kg, &kernel_data_fetch(lights, i));
    if (target < acc) {
      index = i;
      break;
    }
  }
  const ccl_global KernelLight *klight = &kernel_data_fetch(lights, index);

  const float3 center = make_float3(kernel_data.integrator.falcon_heat_cx,
                                    kernel_data.integrator.falcon_heat_cy,
                                    kernel_data.integrator.falcon_heat_cz);
  const float radius = kernel_data.integrator.falcon_heat_r;

  /* Each light sample sends about one ray per pixel. A ray covers its share of the light's rays
   * (a spot on the sun/sky disk, a part of the solid angle of a lamp), so textures are read at
   * the matching level instead of the finest one (2026-11-13: with zero differentials the
   * texture cache loaded full resolution tiles, +3.4 GB and 27x slower on Bistro). */
  const float inv_rays = 1.0f / fmaxf(kernel_data.cam.width * kernel_data.cam.height, 1.0f);

  float3 P, D;
  float tmax = FLT_MAX;
  float pdf;
  float dP = 0.0f, dD = 0.0f;
  switch (klight->type) {
    case LIGHT_POINT:
    case LIGHT_SPOT: {
      P = klight->co + klight->spot.radius * sample_uniform_sphere(u_pos);
      if (klight->type == LIGHT_SPOT) {
        float cos_theta;
        D = sample_uniform_cone(klight->spot.dir,
                                1.0f - klight->spot.cos_half_spot_angle,
                                u_dir,
                                &cos_theta,
                                &pdf);
        dD = sqrtf(M_2PI_F * (1.0f - klight->spot.cos_half_spot_angle) * inv_rays);
      }
      else {
        D = sample_uniform_sphere(u_dir);
        dD = sqrtf(M_4PI_F * inv_rays);
      }
      break;
    }
    case LIGHT_AREA: {
      P = klight->co + klight->area.axis_u * (klight->area.len_u * (u_pos.x - 0.5f)) +
          klight->area.axis_v * (klight->area.len_v * (u_pos.y - 0.5f));
      sample_cos_hemisphere(klight->area.dir, u_dir, &D, &pdf);
      dD = sqrtf(M_PI_F * inv_rays);
      break;
    }
    case LIGHT_SUN:
    case LIGHT_BACKGROUND: {
      if (klight->type == LIGHT_SUN) {
        D = klight->co; /* The direction the sunlight travels. */
      }
      else {
        /* Direction towards the sky, by the importance map when there is one. */
        const float3 to_sky = (kernel_data.background.map_res_x > 0) ?
                                  background_map_sample(kg, u_dir, &pdf) :
                                  sample_uniform_sphere(u_dir);
        D = -to_sky;
      }
      float3 a, b;
      make_orthonormals(D, &a, &b);
      const float2 disk = sample_uniform_disk(u_pos) * radius;
      P = center - D * (2.0f * radius) + a * disk.x + b * disk.y;
      tmax = 4.0f * radius;
      dP = radius * sqrtf(M_PI_F * inv_rays);
      break;
    }
    default:
      return false;
  }

  ray->P = P;
  ray->D = normalize(D);
  ray->tmin = 0.0f;
  ray->tmax = tmax;
#ifdef __RAY_DIFFERENTIALS__
  ray->dP = differential_make_compact(dP);
  ray->dD = differential_make_compact(dD);
#endif
  return true;
}

CCL_NAMESPACE_END
