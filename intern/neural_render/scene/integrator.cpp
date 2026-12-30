/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#include "device/device.h"

#include "scene/background.h"
#include "scene/bake.h"
#include "scene/camera.h"
#include "scene/film.h"
#include "scene/integrator.h"
#include "scene/falcon_cluster_lod.h"
#include "scene/light.h"
#include "scene/object.h"
#include "scene/scene.h"
#include "scene/shader.h"
#include "scene/stats.h"
#include "scene/tabulated_sobol.h"
#include "scene/volume.h"

#include "kernel/types.h"

#include "util/hash.h"
#include "util/log.h"
#include "util/task.h"
#include "util/time.h"

#include <cstdlib>

CCL_NAMESPACE_BEGIN

/* Halton sequence generator using only integer numbers.
 * See https://doi.org/10.1016/0010-4655(91)90064-R for details. */
static float halton(int &a, int &b, int base)
{
  int x = b - a;
  if (x == 1) {
    a = 1;
    b *= base;
  }
  else {
    int y = b / base;
    while (x <= y) {
      y /= base;
    }
    a = (1 + base) * y - x;
  }
  return static_cast<float>(a) / static_cast<float>(b);
}
float2 HaltonSequence::next()
{
  return make_float2(halton(a2, b2, 2) - 0.5f, halton(a3, b3, 3) - 0.5f);
}

NODE_DEFINE(Integrator)
{
  NodeType *type = NodeType::add("integrator", create);

  SOCKET_INT(min_bounce, "Min Bounce", 0);
  SOCKET_INT(max_bounce, "Max Bounce", 7);

  SOCKET_INT(max_diffuse_bounce, "Max Diffuse Bounce", 7);
  SOCKET_INT(max_glossy_bounce, "Max Glossy Bounce", 7);
  SOCKET_INT(max_transmission_bounce, "Max Transmission Bounce", 7);
  SOCKET_INT(max_volume_bounce, "Max Volume Bounce", 7);

  SOCKET_INT(transparent_min_bounce, "Transparent Min Bounce", 0);
  SOCKET_INT(transparent_max_bounce, "Transparent Max Bounce", 7);

#ifdef WITH_CYCLES_DEBUG
  static NodeEnum direct_light_sampling_type_enum;
  direct_light_sampling_type_enum.insert("multiple_importance_sampling",
                                         DIRECT_LIGHT_SAMPLING_MIS);
  direct_light_sampling_type_enum.insert("forward_path_tracing", DIRECT_LIGHT_SAMPLING_FORWARD);
  direct_light_sampling_type_enum.insert("next_event_estimation", DIRECT_LIGHT_SAMPLING_NEE);
  SOCKET_ENUM(direct_light_sampling_type,
              "Direct Light Sampling Type",
              direct_light_sampling_type_enum,
              DIRECT_LIGHT_SAMPLING_MIS);
#endif

  SOCKET_INT(ao_bounces, "AO Bounces", 0);
  SOCKET_FLOAT(ao_factor, "AO Factor", 0.0f);
  SOCKET_FLOAT(ao_distance, "AO Distance", FLT_MAX);
  SOCKET_FLOAT(ao_additive_factor, "AO Additive Factor", 0.0f);

  SOCKET_BOOLEAN(volume_ray_marching, "Biased", false);
  SOCKET_INT(volume_max_steps, "Volume Max Steps", 1024);
  SOCKET_FLOAT(volume_step_rate, "Volume Step Rate", 1.0f);

  static NodeEnum guiding_distribution_enum;
  guiding_distribution_enum.insert("PARALLAX_AWARE_VMM", GUIDING_TYPE_PARALLAX_AWARE_VMM);
  guiding_distribution_enum.insert("DIRECTIONAL_QUAD_TREE", GUIDING_TYPE_DIRECTIONAL_QUAD_TREE);
  guiding_distribution_enum.insert("VMM", GUIDING_TYPE_VMM);

  static NodeEnum guiding_directional_sampling_type_enum;
  guiding_directional_sampling_type_enum.insert("MIS",
                                                GUIDING_DIRECTIONAL_SAMPLING_TYPE_PRODUCT_MIS);
  guiding_directional_sampling_type_enum.insert("RIS", GUIDING_DIRECTIONAL_SAMPLING_TYPE_RIS);
  guiding_directional_sampling_type_enum.insert("ROUGHNESS",
                                                GUIDING_DIRECTIONAL_SAMPLING_TYPE_ROUGHNESS);

  SOCKET_BOOLEAN(use_guiding, "Guiding", false);
  SOCKET_BOOLEAN(deterministic_guiding, "Deterministic Guiding", true);
  SOCKET_BOOLEAN(use_surface_guiding, "Surface Guiding", true);
  SOCKET_FLOAT(surface_guiding_probability, "Surface Guiding Probability", 0.5f);
  SOCKET_BOOLEAN(use_volume_guiding, "Volume Guiding", true);
  SOCKET_FLOAT(volume_guiding_probability, "Volume Guiding Probability", 0.5f);
  SOCKET_INT(guiding_training_samples, "Training Samples", 128);
  SOCKET_BOOLEAN(use_guiding_direct_light, "Guide Direct Light", true);
  SOCKET_BOOLEAN(use_guiding_mis_weights, "Use MIS Weights", true);
  SOCKET_ENUM(guiding_distribution_type,
              "Guiding Distribution Type",
              guiding_distribution_enum,
              GUIDING_TYPE_PARALLAX_AWARE_VMM);
  SOCKET_ENUM(guiding_directional_sampling_type,
              "Guiding Directional Sampling Type",
              guiding_directional_sampling_type_enum,
              GUIDING_DIRECTIONAL_SAMPLING_TYPE_RIS);
  SOCKET_FLOAT(guiding_roughness_threshold, "Guiding Roughness Threshold", 0.05f);

  SOCKET_BOOLEAN(caustics_reflective, "Reflective Caustics", true);
  SOCKET_BOOLEAN(caustics_refractive, "Refractive Caustics", true);
  SOCKET_FLOAT(filter_glossy, "Filter Glossy", 1.0f);

  SOCKET_BOOLEAN(use_direct_light, "Use Direct Light", true);
  SOCKET_BOOLEAN(use_indirect_light, "Use Indirect Light", true);
  SOCKET_BOOLEAN(use_diffuse, "Use Diffuse", true);
  SOCKET_BOOLEAN(use_glossy, "Use Glossy", true);
  SOCKET_BOOLEAN(use_transmission, "Use Transmission", true);
  SOCKET_BOOLEAN(use_emission, "Use Emission", true);

  SOCKET_INT(seed, "Seed", 0);

  SOCKET_FLOAT(sample_clamp_direct, "Sample Clamp Direct", 0.0f);
  SOCKET_FLOAT(sample_clamp_indirect, "Sample Clamp Indirect", 10.0f);
  SOCKET_BOOLEAN(motion_blur, "Motion Blur", false);

  SOCKET_INT(aa_samples, "AA Samples", 0);
  SOCKET_BOOLEAN(use_sample_subset, "Use Sample Subset", false);
  SOCKET_INT(sample_subset_offset, "Sample Subset Offset", 0);
  SOCKET_INT(sample_subset_length, "Sample Subset Length", MAX_SAMPLES);

  SOCKET_BOOLEAN(use_adaptive_sampling, "Use Adaptive Sampling", true);
  SOCKET_FLOAT(adaptive_threshold, "Adaptive Threshold", 0.01f);
  SOCKET_INT(adaptive_min_samples, "Adaptive Min Samples", 0);

  SOCKET_BOOLEAN(use_light_tree, "Use light tree to optimize many light sampling", true);
  SOCKET_FLOAT(light_sampling_threshold, "Light Sampling Threshold", 0.0f);

  static NodeEnum sampling_pattern_enum;
  sampling_pattern_enum.insert("sobol_burley", SAMPLING_PATTERN_SOBOL_BURLEY);
  sampling_pattern_enum.insert("tabulated_sobol", SAMPLING_PATTERN_TABULATED_SOBOL);
  sampling_pattern_enum.insert("blue_noise_pure", SAMPLING_PATTERN_BLUE_NOISE_PURE);
  sampling_pattern_enum.insert("blue_noise_round", SAMPLING_PATTERN_BLUE_NOISE_ROUND);
  sampling_pattern_enum.insert("blue_noise_first", SAMPLING_PATTERN_BLUE_NOISE_FIRST);
  SOCKET_ENUM(sampling_pattern,
              "Sampling Pattern",
              sampling_pattern_enum,
              SAMPLING_PATTERN_TABULATED_SOBOL);
  SOCKET_FLOAT(scrambling_distance, "Scrambling Distance", 1.0f);

  SOCKET_BOOLEAN(use_bidirectional, "Bidirectional", false);
  SOCKET_BOOLEAN(use_bidirectional_auto, "Bidirectional Automatic", true);
  SOCKET_INT(bidirectional_photons, "Bidirectional Photons", 1000000);
  SOCKET_FLOAT(bidirectional_photon_strength, "Bidirectional Photon Strength", 1.0f);
  SOCKET_FLOAT(bidirectional_caustic_spread, "Bidirectional Caustic Spread", 1.0f);
  SOCKET_FLOAT(bidirectional_line_boost, "Bidirectional Line Boost", 0.0f);
  SOCKET_FLOAT(bidirectional_sharpness, "Bidirectional Sharpness", 0.0f);
  SOCKET_FLOAT(bidirectional_glow, "Bidirectional Glow", 0.0f);
  SOCKET_FLOAT(bidirectional_glow_radius, "Bidirectional Glow Radius", 8.0f);
  SOCKET_FLOAT(bidirectional_dispersion, "Bidirectional Dispersion", 0.0f);
  SOCKET_BOOLEAN(use_bidirectional_light_tracing, "Bidirectional Light Tracing", true);
  SOCKET_BOOLEAN(use_bidirectional_photon_mapping, "Bidirectional Photon Mapping", false);
  SOCKET_BOOLEAN(use_bidirectional_manifold, "Bidirectional Manifold Walks", false);
  SOCKET_INT(bidirectional_max_light_bounces, "Bidirectional Max Light Bounces", 8);
  SOCKET_BOOLEAN(use_bidirectional_photon_cache, "Keep Photon Map", true);
  SOCKET_BOOLEAN(use_bidirectional_photons_first_hit, "Photons On The First Hit", false);
  SOCKET_BOOLEAN(use_bidirectional_dispersion_folds, "Dispersion On Folds Only", false);
  SOCKET_BOOLEAN(use_bake_photon_gi, "Bake Photon GI", false);
  SOCKET_BOOLEAN(use_bake_spatial_cache, "Bake Spatial Cache", false);
  SOCKET_FLOAT(bake_spatial_cache_cell, "Bake Spatial Cache Cell", 0.03f);
  SOCKET_BOOLEAN(use_fast_caustics, "Fast Caustics", false);
  SOCKET_FLOAT(fast_caustics_strength, "Fast Caustics Strength", 1.5f);
  SOCKET_FLOAT(fast_caustics_dispersion, "Fast Caustics Dispersion", 0.5f);
  SOCKET_FLOAT(fast_caustics_focus, "Fast Caustics Focus", 1.2f);
  SOCKET_INT(fast_caustics_folds, "Fast Caustics Folds", 2);
  SOCKET_FLOAT(fast_caustics_ripple, "Fast Caustics Ripple", 0.0f);
  SOCKET_BOOLEAN(use_sms_caustics, "Use SMS Caustics", true);
  SOCKET_INT(sms_max_iterations, "SMS Max Iterations", 24);
  SOCKET_FLOAT(sms_cone_angle, "SMS Cone Angle", 0.70f);
  SOCKET_FLOAT(sms_direct_ratio, "SMS Direct Seed Ratio", 0.50f);
  SOCKET_INT(mnee_max_iterations, "MNEE Max Iterations", 64);
  SOCKET_FLOAT(mnee_solver_threshold, "MNEE Solver Threshold", 0.001f);

  SOCKET_BOOLEAN(use_pixel_jitter, "Use Pixel Jitter", false);
  SOCKET_INT(nr_glass_samples, "Neural Rendering Glass Samples", 0);
  SOCKET_BOOLEAN(use_custom_pixel_jitter_sample, "Use custom pixel jitter sample value", false);
  SOCKET_FLOAT_ARRAY(
      custom_pixel_jitter_sample, "Custom pixel jitter sample overwrite value", array<float>());

  static NodeEnum denoiser_type_enum;
  denoiser_type_enum.insert("none", DENOISER_NONE);
  denoiser_type_enum.insert("optix", DENOISER_OPTIX);
  denoiser_type_enum.insert("openimagedenoise", DENOISER_OPENIMAGEDENOISE);
  denoiser_type_enum.insert("dlss", DENOISER_DLSS);

  static NodeEnum denoiser_prefilter_enum;
  denoiser_prefilter_enum.insert("none", DENOISER_PREFILTER_NONE);
  denoiser_prefilter_enum.insert("fast", DENOISER_PREFILTER_FAST);
  denoiser_prefilter_enum.insert("accurate", DENOISER_PREFILTER_ACCURATE);

  static NodeEnum denoiser_quality_enum;
  denoiser_quality_enum.insert("high", DENOISER_QUALITY_HIGH);
  denoiser_quality_enum.insert("balanced", DENOISER_QUALITY_BALANCED);
  denoiser_quality_enum.insert("fast", DENOISER_QUALITY_FAST);

  /* Default to accurate denoising with OpenImageDenoise. For interactive viewport
   * it's best use OptiX and disable the normal pass since it does not always have
   * the desired effect for that denoiser. */
  SOCKET_BOOLEAN(use_denoise, "Use Denoiser", false);
  SOCKET_ENUM(denoiser_type, "Denoiser Type", denoiser_type_enum, DENOISER_OPENIMAGEDENOISE);
  SOCKET_INT(denoise_start_sample, "Start Sample to Denoise", 0);
  SOCKET_INT(denoiser_passes, "Denoiser Passes", DENOISER_PASS_ALBEDO | DENOISER_PASS_NORMAL);
  SOCKET_ENUM(denoiser_prefilter,
              "Denoiser Prefilter",
              denoiser_prefilter_enum,
              DENOISER_PREFILTER_ACCURATE);
  SOCKET_BOOLEAN(denoise_use_gpu, "Denoise on GPU", true);
  SOCKET_ENUM(denoiser_quality, "Denoiser Quality", denoiser_quality_enum, DENOISER_QUALITY_HIGH);
  SOCKET_FLOAT(denoiser_upscale_factor, "Denoiser Upscale Factor", 1.0f);
  SOCKET_INT(denoiser_dlss_preset, "Denoiser DLSS Preset", 6);

  return type;
}

Integrator::Integrator() : Node(get_node_type()) {}

Integrator::~Integrator() = default;

void Integrator::device_update(Device *device, DeviceScene *dscene, Scene *scene)
{
  if (!is_modified()) {
    return;
  }

  const scoped_callback_timer timer([scene](double time) {
    if (scene->update_stats) {
      scene->update_stats->integrator.times.add_entry({"device_update", time});
    }
  });

  /* Neural Rendering: v5 had a Pixel Filter setting (every sample at its own spot in the pixel,
   * DLSS told no jitter); removed 11-14 (本人「ピクセルフィルターいる？なくて良い気がする」): the passes
   * lined up but the image drifted darker over the frames of a still camera. */
  if (use_denoise && denoiser_type == DENOISER_DLSS) {
    use_pixel_jitter = true;
  }

  KernelIntegrator *kintegrator = &dscene->data.integrator;

  device_free(device, dscene);

  /* integrator parameters */

  /* Plus one so that a bounce of 0 indicates no global illumination, only direct illumination. */
  kintegrator->min_bounce = min_bounce + 1;
  kintegrator->max_bounce = max_bounce + 1;

  kintegrator->max_diffuse_bounce = max_diffuse_bounce + 1;
  kintegrator->max_glossy_bounce = max_glossy_bounce + 1;
  kintegrator->max_transmission_bounce = max_transmission_bounce + 1;
  kintegrator->max_volume_bounce = max_volume_bounce + 1;

  kintegrator->transparent_min_bounce = transparent_min_bounce + 1;

  /* Unlike other type of bounces, 0 transparent bounce means there is no transparent bounce in the
   * scene. */
  kintegrator->transparent_max_bounce = transparent_max_bounce;

  kintegrator->ao_bounces = (ao_factor != 0.0f) ? ao_bounces : 0;
  kintegrator->ao_bounces_distance = ao_distance;
  kintegrator->ao_bounces_factor = ao_factor;
  kintegrator->ao_additive_factor = ao_additive_factor;

#ifdef WITH_CYCLES_DEBUG
  kintegrator->direct_light_sampling_type = direct_light_sampling_type;
#else
  kintegrator->direct_light_sampling_type = DIRECT_LIGHT_SAMPLING_MIS;
#endif

  /* Transparent Shadows
   * We only need to enable transparent shadows, if we actually have
   * transparent shaders in the scene. Otherwise we can disable it
   * to improve performance a bit. */
  bool has_fast_caustics_shader = false;
  bool has_volume_shader = false;
  kintegrator->transparent_shadows = false;
  const bool fast_caustics_allowed = fast_caustics_allowed_on(device);
  for (Shader *shader : scene->shaders) {
    if (shader->reference_count() == 0) {
      continue;
    }
    /* keep this in sync with SD_HAS_TRANSPARENT_SHADOW in shader.cpp */
    const bool fc = fast_caustics_allowed && shader->get_use_fast_caustics() &&
                    shader->has_surface && shader->get_use_transparent_shadow();
    if (fc) {
      has_fast_caustics_shader = true;
      kintegrator->transparent_shadows = true;
    }
    if ((shader->has_surface_transparent && shader->get_use_transparent_shadow()) ||
        shader->has_volume)
    {
      kintegrator->transparent_shadows = true;
    }
    has_volume_shader |= shader->has_volume;
  }
  kintegrator->use_fast_caustics = has_fast_caustics_shader ? 1 : 0;
  kintegrator->fast_caustics_strength = max(fast_caustics_strength, 0.0f);
  kintegrator->fast_caustics_dispersion = max(fast_caustics_dispersion, 0.0f);
  kintegrator->fast_caustics_focus = max(fast_caustics_focus, 0.0f);
  kintegrator->fast_caustics_folds = clamp(fast_caustics_folds, 1, 4);
  kintegrator->fast_caustics_ripple = max(fast_caustics_ripple, 0.0f);
  kintegrator->use_sms_caustics = use_sms_caustics ? 1 : 0;
  kintegrator->sms_max_iterations = clamp(sms_max_iterations, 4, 128);
  kintegrator->sms_cone_angle = clamp(sms_cone_angle, 0.05f, 1.57f);
  kintegrator->sms_direct_ratio = clamp(sms_direct_ratio, 0.0f, 1.0f);
  kintegrator->mnee_max_iterations = clamp(mnee_max_iterations, 4, 128);
  kintegrator->mnee_solver_threshold = clamp(mnee_solver_threshold, 1e-4f, 0.05f);

  /* TODO(sergey): Treat Gaussian splats as semi-transparent objects. */
  /* It will allow accumulation of transparency in the intersect_shadows_all(). */

  kintegrator->volume_ray_marching = volume_ray_marching;
  kintegrator->volume_max_steps = volume_max_steps;

  kintegrator->caustics_reflective = caustics_reflective;
  kintegrator->caustics_refractive = caustics_refractive;
  kintegrator->filter_glossy = (filter_glossy == 0.0f) ? FLT_MAX : 1.0f / filter_glossy;
  kintegrator->differential_widen_scale = min(1.0f, filter_glossy);

  kintegrator->filter_closures = 0;
  if (!use_direct_light) {
    kintegrator->filter_closures |= FILTER_CLOSURE_DIRECT_LIGHT;
  }
  if (!use_indirect_light) {
    kintegrator->min_bounce = 1;
    kintegrator->max_bounce = 1;
  }
  if (!use_diffuse) {
    kintegrator->filter_closures |= FILTER_CLOSURE_DIFFUSE;
  }
  if (!use_glossy) {
    kintegrator->filter_closures |= FILTER_CLOSURE_GLOSSY;
  }
  if (!use_transmission) {
    kintegrator->filter_closures |= FILTER_CLOSURE_TRANSMISSION;
  }
  if (!use_emission) {
    kintegrator->filter_closures |= FILTER_CLOSURE_EMISSION;
  }
  if (scene->bake_manager->get_baking()) {
    /* Baking does not need to trace through transparency, we only want to bake
     * the object itself. */
    kintegrator->filter_closures |= FILTER_CLOSURE_TRANSPARENT;
  }

  const GuidingParams guiding_params = get_guiding_params(device);
  kintegrator->use_guiding = guiding_params.use;
  kintegrator->train_guiding = kintegrator->use_guiding;
  kintegrator->use_surface_guiding = guiding_params.use_surface_guiding;
  kintegrator->use_volume_guiding = guiding_params.use_volume_guiding;
  kintegrator->surface_guiding_probability = surface_guiding_probability;
  kintegrator->volume_guiding_probability = volume_guiding_probability;
  kintegrator->use_guiding_direct_light = use_guiding_direct_light;
  kintegrator->use_guiding_mis_weights = use_guiding_mis_weights;
  kintegrator->nr_glass_samples = get_adaptive_sampling().nr_glass_sample;
  /* Only the strategies that have kernels: the others render as plain path tracing (PathTrace
   * logs a warning through Bidirectional). */
  const BidirectionalParams bidirectional_params = get_bidirectional_params();
  uint bidirectional_strategies = active_bidirectional_strategies(device);
  /* Caustics Override with photon mapping: only hand the first hit exclusively to photons when
   * photon-only artistic overrides (line boost, sharpness, glow, dispersion) are actually active.
   * When Override is enabled with those at 0 (e.g. Strength-only or default), keep Light Tracing
   * active so directly-seen caustics stay sharp and unbiased. */
  const bool has_photon_only_override = (bidirectional_line_boost > 0.0f) ||
                                        (bidirectional_sharpness > 0.0f) ||
                                        (bidirectional_glow > 0.0f) ||
                                        (bidirectional_dispersion > 0.0f);
  const bool photons_first_hit = ((use_bidirectional_photons_first_hit &&
                                   has_photon_only_override) ||
                                  scene->bake_manager->get_baking()) &&
                                 (bidirectional_strategies & BIDIR_STRATEGY_PHOTON_MAPPING) &&
                                 (bidirectional_strategies & BIDIR_STRATEGY_LIGHT_TRACING);
  if (photons_first_hit && !has_volume_shader) {
    bidirectional_strategies &= ~BIDIR_STRATEGY_LIGHT_TRACING;
  }
  /* Bake photon GI (NR_BIDIR_BAKE_GI_FLAG): path-tracing SPPM extension while baking.
   * Works independently of use_bidirectional; light tracing (camera-side) stays off. */
  const bool device_supports_pm = device->info.type == DEVICE_CUDA ||
                                  device->info.type == DEVICE_OPTIX ||
                                  device->info.type == DEVICE_HIP ||
                                  device->info.type == DEVICE_CPU ||
                                  device->info.type == DEVICE_MULTI;
  const bool bake_photon_gi = use_bake_photon_gi && scene->bake_manager->get_baking() &&
                              device_supports_pm && bidirectional_photons > 0;
  if (bake_photon_gi) {
    bidirectional_strategies |= BIDIR_STRATEGY_PHOTON_MAPPING;
    bidirectional_strategies &= ~BIDIR_STRATEGY_LIGHT_TRACING;
  }
  kintegrator->bidirectional_strategies = int(bidirectional_strategies);
  {
    /* Photon mapping storage, filled by the photon pass of each frame. */
    const bool pm = (bidirectional_strategies & BIDIR_STRATEGY_PHOTON_MAPPING) != 0;
    const size_t capacity = pm ? size_t(bidirectional_photons) : 0;
    size_t grid = 1024;
    while (grid < capacity) {
      grid <<= 1;
    }
    /* copy_to_device(), not zero_to_device(): only the copy of a global array tells the kernels where
     * it is (a zeroed one left them a null pointer). */
    if (dscene->nr_photons.size() != max(size_t(3), 3 * capacity)) {
      dscene->nr_photons.alloc(max(size_t(3), 3 * capacity));
      memset((void *)dscene->nr_photons.data(), 0, dscene->nr_photons.memory_size());
      dscene->nr_photons.copy_to_device();
    }
    /* [0] the photons stored by the photon pass, [1] (the bits of a float) the energy the gathers of
     * the first sample add to the image, for the automatic switch. */
    if (dscene->nr_photon_counter.size() != 2) {
      dscene->nr_photon_counter.alloc(2);
    }
    dscene->nr_photon_counter.data()[0] = 0;
    dscene->nr_photon_counter.data()[1] = 0;
    dscene->nr_photon_counter.copy_to_device();
    if (dscene->nr_photon_cells.size() != grid + 1) {
      dscene->nr_photon_cells.alloc(grid + 1);
    }
    memset(dscene->nr_photon_cells.data(), 0, (grid + 1) * sizeof(uint));
    dscene->nr_photon_cells.copy_to_device();
    kintegrator->nr_photon_capacity = int(capacity);
    kintegrator->nr_photon_count = 0;
    kintegrator->nr_photon_grid_size = int(grid);
    kintegrator->nr_photon_radius = 0.0f;
    kintegrator->nr_photon_inv_paths = 0.0f;
    kintegrator->nr_photon_strength = max(bidirectional_photon_strength, 0.0f);
    kintegrator->nr_caustic_spread = max(bidirectional_caustic_spread, 1.0f);
    kintegrator->nr_caustic_line_boost = max(bidirectional_line_boost, 0.0f);
    kintegrator->nr_caustic_sharpness = clamp(bidirectional_sharpness, 0.0f, 1.0f);
    kintegrator->nr_caustic_glow = max(bidirectional_glow, 0.0f);
    kintegrator->nr_caustic_glow_radius = max(bidirectional_glow_radius, 1.0f);
    kintegrator->nr_caustic_dispersion = max(bidirectional_dispersion, 0.0f);
    kintegrator->nr_caustic_pad1 = 0.0f;
    kintegrator->nr_caustic_pad2 = 0.0f;
    kintegrator->nr_caustic_pad3 = 0.0f;
  }
  {
    /* The light tracing guide (kernel/integrator/init_from_light.h): one table per light for the
     * first NR_LIGHT_GUIDE_MAX_LIGHTS lights, empty (uniform) until PathTraceWorkGPU fills it. At
     * least one entry, so the kernels always get valid arrays. */
    /* The photon pass uses the guide too (kernel/integrator/init_from_light.h). */
    const int guided_lights = (bidirectional_strategies &
                               (BIDIR_STRATEGY_LIGHT_TRACING | BIDIR_STRATEGY_PHOTON_MAPPING)) ?
                                  min(kintegrator->num_lights, NR_LIGHT_GUIDE_MAX_LIGHTS) :
                                  0;
    /* One more entry after the tables: the energy the light paths add to the image (its index + 1
     * is bidirectional_pad2, kernel/film/light_passes.h). */
    const size_t size = size_t(guided_lights) * NR_LIGHT_GUIDE_CELLS + 1;
    if (dscene->nr_light_guide_cdf.size() != size) {
      dscene->nr_light_guide_cdf.alloc(size);
      dscene->nr_light_guide_hist.alloc(size);
    }
    memset(dscene->nr_light_guide_cdf.data(), 0, size * sizeof(float));
    memset(dscene->nr_light_guide_hist.data(), 0, size * sizeof(float));
    dscene->nr_light_guide_cdf.copy_to_device();
    dscene->nr_light_guide_hist.copy_to_device();
  }
  kintegrator->bidirectional_max_light_bounces = bidirectional_params.max_light_bounces;
  /* NR_LT_DEBUG=1 (diagnostics): light paths connect at every vertex and do not stop at a diffuse
   * bounce, so the plain direct light is counted twice when the connections work. */
  kintegrator->bidirectional_pad1 = (std::getenv("NR_LT_DEBUG") ?
                                         std::atoi(std::getenv("NR_LT_DEBUG")) & 0xff :
                                         0) |
                                    (use_bidirectional_auto ? NR_BIDIR_AUTO_FLAG : 0) |
                                    (use_bidirectional_photon_cache ? NR_BIDIR_PHOTON_CACHE_FLAG :
                                                                      0) |
                                    (photons_first_hit ? NR_BIDIR_PHOTONS_FIRST_HIT_FLAG : 0) |
                                    (use_bidirectional_dispersion_folds ?
                                         NR_BIDIR_DISPERSION_FOLDS_FLAG :
                                         0) |
                                    (bake_photon_gi ? NR_BIDIR_BAKE_GI_FLAG : 0);
  kintegrator->bidirectional_pad2 = (bidirectional_strategies & BIDIR_STRATEGY_LIGHT_TRACING) ?
                                       int(min(kintegrator->num_lights, NR_LIGHT_GUIDE_MAX_LIGHTS) *
                                           NR_LIGHT_GUIDE_CELLS) +
                                           1 :
                                       0;
  {
    /* The scene's bounding sphere, for the parallel rays of sun lights. */
    BoundBox bounds = BoundBox::empty;
    for (const Object *object : scene->objects) {
      if (object->bounds.valid()) {
        bounds.grow(object->bounds);
      }
    }
    const float3 center = bounds.valid() ? bounds.center() : zero_float3();
    const float radius = bounds.valid() ? 0.5f * len(bounds.size()) : 0.0f;
    kintegrator->bidirectional_scene_center_x = center.x;
    kintegrator->bidirectional_scene_center_y = center.y;
    kintegrator->bidirectional_scene_center_z = center.z;
    kintegrator->bidirectional_scene_radius = radius;
  }
  kintegrator->guiding_distribution_type = guiding_params.type;
  kintegrator->guiding_directional_sampling_type = guiding_params.sampling_type;
  kintegrator->guiding_roughness_threshold = guiding_params.roughness_threshold;

  kintegrator->sample_clamp_direct = (sample_clamp_direct == 0.0f) ? FLT_MAX :
                                                                     sample_clamp_direct * 3.0f;
  kintegrator->sample_clamp_indirect = (sample_clamp_indirect == 0.0f) ?
                                           FLT_MAX :
                                           sample_clamp_indirect * 3.0f;

  const int clamped_aa_samples = min(aa_samples, MAX_SAMPLES);

  kintegrator->sampling_pattern = sampling_pattern;
  kintegrator->scrambling_distance = scrambling_distance;
  kintegrator->sobol_index_mask = reverse_integer_bits(next_power_of_two(clamped_aa_samples - 1) -
                                                       1);
  kintegrator->blue_noise_sequence_length = clamped_aa_samples;
  if (kintegrator->sampling_pattern == SAMPLING_PATTERN_BLUE_NOISE_ROUND) {
    if (!is_power_of_two(clamped_aa_samples)) {
      kintegrator->blue_noise_sequence_length = next_power_of_two(clamped_aa_samples);
    }
    kintegrator->sampling_pattern = SAMPLING_PATTERN_BLUE_NOISE_PURE;
  }
  if (kintegrator->sampling_pattern == SAMPLING_PATTERN_BLUE_NOISE_FIRST) {
    kintegrator->blue_noise_sequence_length -= 1;
  }

  /* Randomize the seed every frame when applying pixel jitter. */
  if (use_pixel_jitter) {
    if (use_custom_pixel_jitter_sample) {
      kintegrator->seed = hash_uint2(seed, pixel_jitter_frame);
    }
    else {
      kintegrator->seed = hash_uint3(seed, pixel_jitter_state.a2, pixel_jitter_state.a3);
    }
  }
  /* The blue-noise sampler needs a randomized seed to scramble properly, providing e.g. 0 won't
   * work properly. Therefore, hash the seed in those cases. */
  else if (kintegrator->sampling_pattern == SAMPLING_PATTERN_BLUE_NOISE_FIRST ||
           kintegrator->sampling_pattern == SAMPLING_PATTERN_BLUE_NOISE_PURE)
  {
    kintegrator->seed = hash_uint(seed);
  }
  else {
    kintegrator->seed = seed;
  }

  /* NOTE: The kintegrator->use_light_tree is assigned to the efficient value in the light manager,
   * and the synchronization code is expected to tag the light manager for update when the
   * `use_light_tree` is changed. */
  if (light_sampling_threshold > 0.0f && !kintegrator->use_light_tree) {
    kintegrator->light_inv_rr_threshold = scene->film->get_exposure() / light_sampling_threshold;
  }
  else {
    kintegrator->light_inv_rr_threshold = 0.0f;
  }

  /* Build pre-tabulated Sobol samples if needed. */
  const int sequence_size = clamp(
      next_power_of_two(clamped_aa_samples - 1), MIN_TAB_SOBOL_SAMPLES, MAX_TAB_SOBOL_SAMPLES);
  const int table_size = sequence_size * NUM_TAB_SOBOL_PATTERNS * NUM_TAB_SOBOL_DIMENSIONS;
  if (kintegrator->sampling_pattern == SAMPLING_PATTERN_TABULATED_SOBOL &&
      dscene->sample_pattern_lut.size() != table_size)
  {
    kintegrator->tabulated_sobol_sequence_size = sequence_size;

    if (dscene->sample_pattern_lut.size() != 0) {
      dscene->sample_pattern_lut.free();
    }
    float4 *directions = (float4 *)dscene->sample_pattern_lut.alloc(table_size);
    TaskPool pool;
    for (int j = 0; j < NUM_TAB_SOBOL_PATTERNS; ++j) {
      float4 *sequence = directions + j * sequence_size;
      pool.push([sequence, sequence_size, j] {
        tabulated_sobol_generate_4D(sequence, sequence_size, j);
      });
    }
    pool.wait_work();

    dscene->sample_pattern_lut.copy_to_device();
  }

  scene_has_shadow_catcher_ = scene->has_shadow_catcher();
  kintegrator->has_shadow_catcher = scene_has_shadow_catcher_;

  if (use_pixel_jitter) {
    if (use_custom_pixel_jitter_sample) {
      kintegrator->pixel_jitter = make_float2(custom_pixel_jitter_sample[0],
                                              custom_pixel_jitter_sample[1]);
      ++pixel_jitter_frame;
    }
    else {
      kintegrator->pixel_jitter = pixel_jitter_state.next();
    }
  }
  else {
    kintegrator->pixel_jitter = make_float2(FLT_MAX);
    pixel_jitter_state.reset();
  }

  dscene->sample_pattern_lut.clear_modified();
  clear_modified();
}

/* Falcon: the DLSS viewport moves the pixel jitter every frame. Upstream does that with a full
 * device_update(), which here also frees and clears the photon map, so with DLSS every frame
 * started the photon passes over from the heavy first one and copied 48 MB to the device twice
 * (11-21: about 150 ms a frame in a small scene, 本人「処理速度が 1200ms 近くまで遅くなってる」).
 * When nothing else changed, only the jitter and the seed are moved on, as device_update() does. */
void Integrator::device_update_pixel_jitter(DeviceScene *dscene)
{
  KernelIntegrator *kintegrator = &dscene->data.integrator;
  if (use_custom_pixel_jitter_sample) {
    kintegrator->seed = hash_uint2(seed, pixel_jitter_frame);
    kintegrator->pixel_jitter = make_float2(custom_pixel_jitter_sample[0],
                                            custom_pixel_jitter_sample[1]);
    ++pixel_jitter_frame;
  }
  else {
    kintegrator->seed = hash_uint3(seed, pixel_jitter_state.a2, pixel_jitter_state.a3);
    kintegrator->pixel_jitter = pixel_jitter_state.next();
  }
}

void Integrator::device_free(Device * /*unused*/, DeviceScene *dscene, bool force_free)
{
  dscene->sample_pattern_lut.free_if_need_realloc(force_free);
  dscene->nr_light_guide_cdf.free_if_need_realloc(force_free);
  dscene->nr_light_guide_hist.free_if_need_realloc(force_free);
  dscene->nr_photons.free_if_need_realloc(force_free);
  dscene->nr_photon_counter.free_if_need_realloc(force_free);
  dscene->nr_photon_cells.free_if_need_realloc(force_free);
}

bool Integrator::is_modified() const
{
  return Node::is_modified() || shadow_catcher_needs_recalc_;
}

void Integrator::clear_modified()
{
  Node::clear_modified();
  shadow_catcher_needs_recalc_ = false;
}

void Integrator::tag_update(Scene *scene, const uint32_t flag)
{
  if (flag == UPDATE_ALL) {
    tag_modified();
  }

  if (flag & AO_PASS_MODIFIED) {
    /* tag only the ao_bounces socket as modified so we avoid updating sample_pattern_lut
     * unnecessarily */
    tag_ao_bounces_modified();
  }

  if (flag & OBJECT_MANAGER) {
    shadow_catcher_needs_recalc_ = true;
  }

  if (motion_blur_is_modified()) {
    scene->object_manager->tag_update(scene, ObjectManager::MOTION_BLUR_MODIFIED);
    scene->camera->tag_modified();
  }

  if (volume_ray_marching_is_modified()) {
    scene->volume_manager->tag_update_algorithm();
    scene->geometry_manager->tag_update(scene, GeometryManager::VOLUME_MODIFIED);
  }

  /* Falcon Cycles-expansion: the Fast Caustics shaders follow Bidirectional
   * (fast_caustics_allowed_on()), and their flags are set by the shader manager. */
  if (use_bidirectional_is_modified() || use_bidirectional_light_tracing_is_modified() ||
      use_bidirectional_photon_mapping_is_modified() || bidirectional_photons_is_modified())
  {
    scene->shader_manager->tag_update(scene, ShaderManager::UPDATE_ALL);
  }
}

uint64_t Integrator::get_kernel_features() const
{
  uint64_t kernel_features = 0;

  if (ao_additive_factor != 0.0f) {
    kernel_features |= KERNEL_FEATURE_AO_ADDITIVE;
  }

  if (get_use_light_tree()) {
    kernel_features |= KERNEL_FEATURE_LIGHT_TREE;
  }

  /* Falcon Cycles-expansion: as device_update() decides the light paths, before the device
   * leaves out what it cannot run (asking for a little more only loads the larger module). */
  if ((get_bidirectional_params().requested() & bidirectional_implemented_strategies()) ||
      get_adaptive_sampling().nr_glass_sample != 0 || use_bake_photon_gi)
  {
    kernel_features |= KERNEL_FEATURE_NR_BIDIR;
  }

  /* Falcon cycles-cluster: surface cache state (FALCON_SURFACE_CACHE). */
  if (FalconClusterLod::surface_cache_mode() > 0 || use_bake_spatial_cache) {
    kernel_features |= KERNEL_FEATURE_FALCON_SURFACE_CACHE;
  }

  return kernel_features;
}

AdaptiveSampling Integrator::get_adaptive_sampling() const
{
  AdaptiveSampling adaptive_sampling;

  /* Neural Rendering glass samples (from v4's falcon_glass_samples): the adaptive sampling stop
   * flag and the per-pixel sample count, with one filtering after nr_glass_samples that keeps only
   * the glass pixels going. Also with DLSS, which reads the per-pixel sample count. Not with an
   * upscaling denoiser (v4 needed a readback fix for that, not ported). */
  if (nr_glass_samples > 0 && !(use_denoise && denoiser_upscale_factor != 1.0f)) {
    adaptive_sampling.use = true;
    adaptive_sampling.nr_glass_sample = nr_glass_samples;
    adaptive_sampling.min_samples = nr_glass_samples;
    adaptive_sampling.adaptive_step = 1;
    adaptive_sampling.threshold = 1.0f;
    return adaptive_sampling;
  }

  adaptive_sampling.use = use_adaptive_sampling;

  /* Light tracing adds per-pixel contributions divided by each pixel's sample count, so switch to
   * uniform sampling when bidirectional light tracing is enabled instead of silently disabling it. */
  if (use_bidirectional && use_bidirectional_light_tracing) {
    adaptive_sampling.use = false;
  }

  /* Disable sample count pass with upscaling. */
  /* NR(2026-11-12・本人(レイ)「順番に進めて」の 2 = ガラスの画素に足す標本の代わりの試し): NR_DLSS_ADAPTIVE=1 の時は、
   * 拡大しない DLSS でも適応サンプリングを残す(ノイズの多いガラスの画素へ標本が寄る)。デフォルトは公式のまま切る。 */
  static const bool nr_dlss_adaptive = std::getenv("NR_DLSS_ADAPTIVE") &&
                                       std::atoi(std::getenv("NR_DLSS_ADAPTIVE")) != 0;
  if (use_denoise && (denoiser_upscale_factor != 1.0f ||
                      (denoiser_type == DENOISER_DLSS && !nr_dlss_adaptive)))
  {
    adaptive_sampling.use = false;
  }

  if (!adaptive_sampling.use) {
    return adaptive_sampling;
  }

  const int clamped_aa_samples = min(aa_samples, MAX_SAMPLES);

  if (clamped_aa_samples > 0 && adaptive_threshold == 0.0f) {
    adaptive_sampling.threshold = max(0.001f, 1.0f / (float)aa_samples);
    LOG_INFO << "Adaptive sampling: automatic threshold = " << adaptive_sampling.threshold;
  }
  else {
    adaptive_sampling.threshold = adaptive_threshold;
  }

  if (use_sample_subset && clamped_aa_samples > 0) {
    const int subset_samples = max(
        min(sample_subset_offset + sample_subset_length, clamped_aa_samples) -
            sample_subset_offset,
        0);

    adaptive_sampling.threshold *= sqrtf((float)subset_samples / (float)clamped_aa_samples);
  }

  if (adaptive_sampling.threshold > 0 && adaptive_min_samples == 0) {
    /* Threshold 0.1 -> 32, 0.01 -> 64, 0.001 -> 128.
     * This is highly scene dependent, we make a guess that seemed to work well
     * in various test scenes. */
    const int min_samples = (int)ceilf(16.0f / powf(adaptive_sampling.threshold, 0.3f));
    adaptive_sampling.min_samples = max(4, min_samples);
    LOG_INFO << "Adaptive sampling: automatic min samples = " << adaptive_sampling.min_samples;
  }
  else {
    adaptive_sampling.min_samples = max(4, adaptive_min_samples);
  }

  /* Arbitrary factor that makes the threshold more similar to what is was before,
   * and gives arguably more intuitive values. */
  adaptive_sampling.threshold *= 5.0f;

  adaptive_sampling.adaptive_step = 16;

  DCHECK(is_power_of_two(adaptive_sampling.adaptive_step))
      << "Adaptive step must be a power of two for bitwise operations to work";

  return adaptive_sampling;
}

DenoiseParams Integrator::get_denoise_params() const
{
  DenoiseParams denoise_params;

  denoise_params.use = use_denoise;

  denoise_params.type = denoiser_type;

  denoise_params.use_gpu = denoise_use_gpu;

  denoise_params.start_sample = denoise_start_sample;

  denoise_params.passes = denoiser_passes;

  denoise_params.prefilter = denoiser_prefilter;
  denoise_params.quality = denoiser_quality;
  denoise_params.upscale_factor = denoiser_upscale_factor;
  denoise_params.dlss_preset = denoiser_dlss_preset;

  if (scene_has_shadow_catcher_) {
    /* Disable upscaling with shadow catcher, since not all passes required for shadow catcher
     * compositing can be upscaled currently. */
    denoise_params.upscale_factor = 1.0f;
  }

  return denoise_params;
}

GuidingParams Integrator::get_guiding_params(const Device *device) const
{
  const bool use = use_guiding && device->info.has_guiding;

  GuidingParams guiding_params;
  guiding_params.use_surface_guiding = use && use_surface_guiding &&
                                       surface_guiding_probability > 0.0f;
  guiding_params.use_volume_guiding = use && use_volume_guiding &&
                                      volume_guiding_probability > 0.0f;
  guiding_params.use = guiding_params.use_surface_guiding || guiding_params.use_volume_guiding;
  guiding_params.type = guiding_distribution_type;
  guiding_params.training_samples = guiding_training_samples;
  guiding_params.deterministic = deterministic_guiding;
  guiding_params.sampling_type = guiding_directional_sampling_type;
  // In Blender/Cycles the user set roughness is squared to behave more linear.
  guiding_params.roughness_threshold = guiding_roughness_threshold * guiding_roughness_threshold;
  return guiding_params;
}

bool Integrator::fast_caustics_allowed_on(const Device *device) const
{
  return (active_bidirectional_strategies(device) &
          (BIDIR_STRATEGY_LIGHT_TRACING | BIDIR_STRATEGY_PHOTON_MAPPING)) == 0;
}

uint Integrator::active_bidirectional_strategies(const Device *device) const
{
  uint strategies = get_bidirectional_params().requested() & bidirectional_implemented_strategies();
  /* Light tracing and photon mapping run in both viewport and final renders on GPU, CPU, or
   * GPU+CPU multi-device. */
  const bool device_supported = device->info.type == DEVICE_CUDA ||
                                device->info.type == DEVICE_OPTIX ||
                                device->info.type == DEVICE_HIP ||
                                device->info.type == DEVICE_CPU ||
                                device->info.type == DEVICE_MULTI;
  if ((strategies & BIDIR_STRATEGY_PHOTON_MAPPING) &&
      (!device_supported || bidirectional_photons <= 0))
  {
    strategies &= ~BIDIR_STRATEGY_PHOTON_MAPPING;
  }
  if ((strategies & BIDIR_STRATEGY_LIGHT_TRACING) && !device_supported) {
    strategies &= ~BIDIR_STRATEGY_LIGHT_TRACING;
  }
  return strategies;
}

BidirectionalParams Integrator::get_bidirectional_params() const
{
  BidirectionalParams params;
  params.use = use_bidirectional;
  params.strategies = BIDIR_STRATEGY_NONE;
  if (use_bidirectional_light_tracing) {
    params.strategies |= BIDIR_STRATEGY_LIGHT_TRACING;
  }
  if (use_bidirectional_photon_mapping) {
    params.strategies |= BIDIR_STRATEGY_PHOTON_MAPPING;
  }
  if (use_bidirectional_manifold) {
    params.strategies |= BIDIR_STRATEGY_MANIFOLD;
  }
  params.max_light_bounces = max(bidirectional_max_light_bounces, 0);
  return params;
}

CCL_NAMESPACE_END
