/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#ifndef KERNEL_STRUCT_BEGIN
#  define KERNEL_STRUCT_BEGIN(name, parent)
#endif
#ifndef KERNEL_STRUCT_END
#  define KERNEL_STRUCT_END(name)
#endif
#ifndef KERNEL_STRUCT_MEMBER
#  define KERNEL_STRUCT_MEMBER(parent, type, name)
#endif
#ifndef KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
#  define KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
#endif

/* Background. */

KERNEL_STRUCT_BEGIN(KernelBackground, background)
/* xyz store direction, w the angle. float4 instead of float3 is used
 * to ensure consistent padding/alignment across devices. */
KERNEL_STRUCT_MEMBER(background, float4, sun)
KERNEL_STRUCT_MEMBER(background, int, use_sun_guiding)
/* Only shader index. */
KERNEL_STRUCT_MEMBER(background, int, surface_shader)
KERNEL_STRUCT_MEMBER(background, int, volume_shader)
KERNEL_STRUCT_MEMBER(background, int, transparent)
KERNEL_STRUCT_MEMBER(background, float, transparent_roughness_squared_threshold)
/* Sun sampling. */
KERNEL_STRUCT_MEMBER(background, float, sun_weight)
/* Importance map sampling. */
KERNEL_STRUCT_MEMBER(background, float, map_weight)
KERNEL_STRUCT_MEMBER(background, float, portal_weight)
KERNEL_STRUCT_MEMBER(background, int, map_res_x)
KERNEL_STRUCT_MEMBER(background, int, map_res_y)
/* Ray differential used for generating the importance map. */
KERNEL_STRUCT_MEMBER(background, float, map_dD)
/* Multiple importance sampling. */
KERNEL_STRUCT_MEMBER(background, int, use_mis)
/* Light-group. */
KERNEL_STRUCT_MEMBER(background, int, lightgroup)
/* Object Index. */
KERNEL_STRUCT_MEMBER(background, int, object_index)
/* Padding. */
KERNEL_STRUCT_MEMBER(background, int, pad1)
KERNEL_STRUCT_END(KernelBackground)

/* BVH: own BVH2 if no native device acceleration struct used. */

KERNEL_STRUCT_BEGIN(KernelBVH, bvh)
KERNEL_STRUCT_MEMBER(bvh, int, root)
KERNEL_STRUCT_MEMBER(bvh, int, have_motion)
KERNEL_STRUCT_MEMBER(bvh, int, have_curves)
KERNEL_STRUCT_MEMBER(bvh, int, have_points)
KERNEL_STRUCT_MEMBER(bvh, int, have_volumes)
KERNEL_STRUCT_MEMBER(bvh, int, bvh_layout)
KERNEL_STRUCT_MEMBER(bvh, int, use_bvh_steps)
KERNEL_STRUCT_MEMBER(bvh, int, curve_subdivisions)
KERNEL_STRUCT_END(KernelBVH)

/* Film. */

KERNEL_STRUCT_BEGIN(KernelFilm, film)
/* XYZ to rendering color space transform. float4 instead of float3 to
 * ensure consistent padding/alignment across devices. */
KERNEL_STRUCT_MEMBER(film, float4, xyz_to_r)
KERNEL_STRUCT_MEMBER(film, float4, xyz_to_g)
KERNEL_STRUCT_MEMBER(film, float4, xyz_to_b)
KERNEL_STRUCT_MEMBER(film, float4, rgb_to_y)
KERNEL_STRUCT_MEMBER(film, float4, white_xyz)
/* Rec709 to rendering color space. */
KERNEL_STRUCT_MEMBER(film, float4, rec709_to_r)
KERNEL_STRUCT_MEMBER(film, float4, rec709_to_g)
KERNEL_STRUCT_MEMBER(film, float4, rec709_to_b)
KERNEL_STRUCT_MEMBER(film, int, is_rec709)
/* Exposure. */
KERNEL_STRUCT_MEMBER(film, float, exposure)
/* Passed used. */
KERNEL_STRUCT_MEMBER(film, int, pass_flag)
KERNEL_STRUCT_MEMBER(film, int, denoising_pass_flag)
KERNEL_STRUCT_MEMBER(film, int, light_pass_flag)
/* Pass offsets. */
KERNEL_STRUCT_MEMBER(film, int, pass_stride)
KERNEL_STRUCT_MEMBER(film, int, pass_combined)
KERNEL_STRUCT_MEMBER(film, int, pass_depth)
KERNEL_STRUCT_MEMBER(film, int, pass_position)
KERNEL_STRUCT_MEMBER(film, int, pass_normal)
KERNEL_STRUCT_MEMBER(film, int, pass_roughness)
KERNEL_STRUCT_MEMBER(film, int, pass_motion)
KERNEL_STRUCT_MEMBER(film, int, pass_motion_weight)
KERNEL_STRUCT_MEMBER(film, int, pass_uv)
KERNEL_STRUCT_MEMBER(film, int, pass_object_id)
KERNEL_STRUCT_MEMBER(film, int, pass_material_id)
KERNEL_STRUCT_MEMBER(film, int, pass_diffuse_color)
KERNEL_STRUCT_MEMBER(film, int, pass_glossy_color)
KERNEL_STRUCT_MEMBER(film, int, pass_transmission_color)
KERNEL_STRUCT_MEMBER(film, int, pass_diffuse_indirect)
KERNEL_STRUCT_MEMBER(film, int, pass_glossy_indirect)
KERNEL_STRUCT_MEMBER(film, int, pass_transmission_indirect)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_indirect)
KERNEL_STRUCT_MEMBER(film, int, pass_diffuse_direct)
KERNEL_STRUCT_MEMBER(film, int, pass_glossy_direct)
KERNEL_STRUCT_MEMBER(film, int, pass_transmission_direct)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_direct)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_scatter)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_scatter_denoised)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_transmit)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_transmit_denoised)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_majorant)
KERNEL_STRUCT_MEMBER(film, int, pass_volume_majorant_sample_count)
KERNEL_STRUCT_MEMBER(film, int, pass_emission)
KERNEL_STRUCT_MEMBER(film, int, pass_background)
KERNEL_STRUCT_MEMBER(film, int, pass_ao)
KERNEL_STRUCT_MEMBER(film, float, pass_alpha_threshold)
KERNEL_STRUCT_MEMBER(film, int, pass_shadow_catcher)
KERNEL_STRUCT_MEMBER(film, int, pass_shadow_catcher_sample_count)
KERNEL_STRUCT_MEMBER(film, int, pass_shadow_catcher_matte)
KERNEL_STRUCT_MEMBER(film, int, pass_render_time)
/* Cryptomatte. */
KERNEL_STRUCT_MEMBER(film, int, cryptomatte_passes)
KERNEL_STRUCT_MEMBER(film, int, cryptomatte_depth)
KERNEL_STRUCT_MEMBER(film, int, pass_cryptomatte)
/* Adaptive sampling. */
KERNEL_STRUCT_MEMBER(film, int, pass_adaptive_aux_buffer)
KERNEL_STRUCT_MEMBER(film, int, pass_sample_count)
/* Mist. */
KERNEL_STRUCT_MEMBER(film, int, pass_mist)
KERNEL_STRUCT_MEMBER(film, float, mist_start)
KERNEL_STRUCT_MEMBER(film, float, mist_inv_depth)
KERNEL_STRUCT_MEMBER(film, float, mist_falloff)
/* Denoising. */
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_albedo)
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_specular_albedo)
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_normal)
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_roughness)
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_depth)
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_backward_motion)
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_specular_motion)
KERNEL_STRUCT_MEMBER(film, int, denoising_pass_options_flag)
/* AOVs. */
KERNEL_STRUCT_MEMBER(film, int, pass_aov_color)
KERNEL_STRUCT_MEMBER(film, int, pass_aov_value)
/* Light groups. */
KERNEL_STRUCT_MEMBER(film, int, pass_lightgroup)
/* Baking. */
KERNEL_STRUCT_MEMBER(film, int, pass_bake_primitive)
KERNEL_STRUCT_MEMBER(film, int, pass_bake_seed)
KERNEL_STRUCT_MEMBER(film, int, pass_bake_differential)
/* Shadow catcher. */
KERNEL_STRUCT_MEMBER(film, int, use_approximate_shadow_catcher)
/* Path Guiding */
KERNEL_STRUCT_MEMBER(film, int, pass_guiding_color)
KERNEL_STRUCT_MEMBER(film, int, pass_guiding_probability)
KERNEL_STRUCT_MEMBER(film, int, pass_guiding_avg_roughness)
/* Padding. */
/* Neural Rendering: PASS_DENOISING_GLASS_WEIGHT (took the place of pad1). */
KERNEL_STRUCT_MEMBER(film, int, pass_denoising_glass_weight)
KERNEL_STRUCT_END(KernelFilm)

/* Integrator. */

KERNEL_STRUCT_BEGIN(KernelIntegrator, integrator)
/* Emission. */
KERNEL_STRUCT_MEMBER(integrator, int, use_direct_light)
KERNEL_STRUCT_MEMBER(integrator, int, use_light_mis)
KERNEL_STRUCT_MEMBER(integrator, int, use_light_tree)
KERNEL_STRUCT_MEMBER(integrator, int, num_lights)
KERNEL_STRUCT_MEMBER(integrator, int, num_distant_lights)
KERNEL_STRUCT_MEMBER(integrator, int, num_background_lights)
/* Portal sampling. */
KERNEL_STRUCT_MEMBER(integrator, int, num_portals)
KERNEL_STRUCT_MEMBER(integrator, int, portal_offset)
/* Flat light distribution. */
KERNEL_STRUCT_MEMBER(integrator, int, num_distribution)
KERNEL_STRUCT_MEMBER(integrator, float, distribution_pdf_triangles)
KERNEL_STRUCT_MEMBER(integrator, float, distribution_pdf_lights)
KERNEL_STRUCT_MEMBER(integrator, float, light_inv_rr_threshold)
/* Bounces. */
KERNEL_STRUCT_MEMBER(integrator, int, min_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, max_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, max_diffuse_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, max_glossy_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, max_transmission_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, max_volume_bounce)
/* AO bounces. */
KERNEL_STRUCT_MEMBER(integrator, int, ao_bounces)
KERNEL_STRUCT_MEMBER(integrator, float, ao_bounces_distance)
KERNEL_STRUCT_MEMBER(integrator, float, ao_bounces_factor)
KERNEL_STRUCT_MEMBER(integrator, float, ao_additive_factor)
/* Transparency. */
KERNEL_STRUCT_MEMBER(integrator, int, transparent_min_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, transparent_max_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, transparent_shadows)
/* Caustics. */
KERNEL_STRUCT_MEMBER(integrator, int, caustics_reflective)
KERNEL_STRUCT_MEMBER(integrator, int, caustics_refractive)
KERNEL_STRUCT_MEMBER(integrator, float, filter_glossy)
KERNEL_STRUCT_MEMBER(integrator, float, differential_widen_scale)
/* Seed. */
KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
KERNEL_STRUCT_MEMBER(integrator, int, seed)
/* Clamp. */
KERNEL_STRUCT_MEMBER(integrator, float, sample_clamp_direct)
KERNEL_STRUCT_MEMBER(integrator, float, sample_clamp_indirect)
/* Caustics. */
KERNEL_STRUCT_MEMBER(integrator, int, use_caustics)
/* Sampling pattern. */
KERNEL_STRUCT_MEMBER(integrator, int, sampling_pattern)
KERNEL_STRUCT_MEMBER(integrator, float, scrambling_distance)
/* Sobol pattern. */
KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
KERNEL_STRUCT_MEMBER(integrator, int, tabulated_sobol_sequence_size)
KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
KERNEL_STRUCT_MEMBER(integrator, int, sobol_index_mask)
KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
KERNEL_STRUCT_MEMBER(integrator, int, blue_noise_sequence_length)
/* Volume render. */
KERNEL_STRUCT_MEMBER(integrator, int, use_volumes)
KERNEL_STRUCT_MEMBER(integrator, int, volume_ray_marching)
KERNEL_STRUCT_MEMBER(integrator, int, volume_max_steps)
/* Shadow catcher. */
KERNEL_STRUCT_MEMBER(integrator, int, has_shadow_catcher)
/* Closure filter. */
KERNEL_STRUCT_MEMBER(integrator, int, filter_closures)
/* MIS debugging. */
KERNEL_STRUCT_MEMBER(integrator, int, direct_light_sampling_type)
/* Path Guiding */
KERNEL_STRUCT_MEMBER(integrator, float, surface_guiding_probability)
KERNEL_STRUCT_MEMBER(integrator, float, volume_guiding_probability)
KERNEL_STRUCT_MEMBER(integrator, int, guiding_distribution_type)
KERNEL_STRUCT_MEMBER(integrator, int, guiding_directional_sampling_type)
KERNEL_STRUCT_MEMBER(integrator, float, guiding_roughness_threshold)
KERNEL_STRUCT_MEMBER(integrator, int, use_guiding)
KERNEL_STRUCT_MEMBER(integrator, int, train_guiding)
KERNEL_STRUCT_MEMBER(integrator, int, use_surface_guiding)
KERNEL_STRUCT_MEMBER(integrator, int, use_volume_guiding)
KERNEL_STRUCT_MEMBER(integrator, int, use_guiding_direct_light)
KERNEL_STRUCT_MEMBER(integrator, int, use_guiding_mis_weights)
/* Neural Rendering glass samples (scene/integrator.cpp nr_glass_samples): 0 = off, otherwise the
 * samples every pixel gets; the pixels whose camera ray first hit glass go on. Took the pad. */
KERNEL_STRUCT_MEMBER(integrator, int, nr_glass_samples)
/* Falcon Cycles-expansion: bidirectional light transport (integrator/bidirectional.h).
 * Strategies (BidirectionalStrategy flags) that are asked for and have kernels, 0 = plain path
 * tracing. */
KERNEL_STRUCT_MEMBER(integrator, int, bidirectional_strategies)
KERNEL_STRUCT_MEMBER(integrator, int, bidirectional_max_light_bounces)
KERNEL_STRUCT_MEMBER(integrator, int, bidirectional_pad1)
KERNEL_STRUCT_MEMBER(integrator, int, bidirectional_pad2)
/* The bounding sphere of the scene, for the parallel rays of sun lights in light tracing. */
KERNEL_STRUCT_MEMBER(integrator, float, bidirectional_scene_center_x)
KERNEL_STRUCT_MEMBER(integrator, float, bidirectional_scene_center_y)
KERNEL_STRUCT_MEMBER(integrator, float, bidirectional_scene_center_z)
KERNEL_STRUCT_MEMBER(integrator, float, bidirectional_scene_radius)
/* Photon mapping (kernel/integrator/photon_map.h): photons stored and gathered, the radius and the
 * cell of the hash grid, the hash table size, 1 / light paths of the photon pass, the strength. */
KERNEL_STRUCT_MEMBER(integrator, int, nr_photon_count)
KERNEL_STRUCT_MEMBER(integrator, int, nr_photon_capacity)
KERNEL_STRUCT_MEMBER(integrator, int, nr_photon_grid_size)
KERNEL_STRUCT_MEMBER(integrator, float, nr_photon_radius)
KERNEL_STRUCT_MEMBER(integrator, float, nr_photon_inv_paths)
KERNEL_STRUCT_MEMBER(integrator, float, nr_photon_strength)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_spread)
/* Caustics Override, photon mapping only (11-21 本人「折り返しの見た目がはっきりするなどの見た目重視」
 * 「オーバーライトはフォトンマップ限定」・photon_map.h): the fold lines brightened, narrowed, a soft glow
 * around them, the photons split into red, green and blue. 0 = off. */
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_line_boost)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_sharpness)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_glow)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_glow_radius)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_dispersion)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_pad1)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_pad2)
KERNEL_STRUCT_MEMBER(integrator, float, nr_caustic_pad3)
/* Light paths from mesh emission (kernel/integrator/light_path_start.h): the emissive triangles
 * in nr_mesh_light_cdf and nr_mesh_light_prims (scene/light.cpp). */
KERNEL_STRUCT_MEMBER(integrator, int, nr_mesh_light_count)
/* Multi-device light tracing slice bounds [start, end) in full image Y (0, 0 = full frame). */
KERNEL_STRUCT_MEMBER(integrator, int, nr_lt_slice_y_start)
KERNEL_STRUCT_MEMBER(integrator, int, nr_lt_slice_y_end)
KERNEL_STRUCT_MEMBER(integrator, int, nr_lt_slice_pad1)
KERNEL_STRUCT_MEMBER(integrator, int, nr_lt_slice_pad2)
/* Fast analytic fake dispersion caustics through refractive/glass shadows. */
KERNEL_STRUCT_MEMBER(integrator, int, use_fast_caustics)
KERNEL_STRUCT_MEMBER(integrator, float, fast_caustics_strength)
KERNEL_STRUCT_MEMBER(integrator, float, fast_caustics_dispersion)
KERNEL_STRUCT_MEMBER(integrator, float, fast_caustics_focus)
KERNEL_STRUCT_MEMBER(integrator, int, fast_caustics_folds)
KERNEL_STRUCT_MEMBER(integrator, float, fast_caustics_ripple)
KERNEL_STRUCT_MEMBER(integrator, int, use_sms_caustics)
KERNEL_STRUCT_MEMBER(integrator, int, sms_max_iterations)
KERNEL_STRUCT_MEMBER(integrator, float, sms_cone_angle)
KERNEL_STRUCT_MEMBER(integrator, float, sms_direct_ratio)
KERNEL_STRUCT_MEMBER(integrator, int, mnee_max_iterations)
KERNEL_STRUCT_MEMBER(integrator, float, mnee_solver_threshold)
/* Falcon cycles-cluster: count ray hits per triangle (FALCON_CLUSTER_LOD_HEAT_OUT). In Cycles-expansion pad1 is taken
 * already, so falcon_cluster_pad1 below keeps pixel_jitter aligned.
 * 1: count; 2: count, and odd samples start from the lights (FALCON_CLUSTER_LOD_HEAT_LIGHT). */
KERNEL_STRUCT_MEMBER(integrator, int, falcon_cluster_heat)
/* Falcon cycles-cluster: bounding sphere of the scene, where sun and sky rays start. */
KERNEL_STRUCT_MEMBER(integrator, float, falcon_heat_cx)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_heat_cy)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_heat_cz)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_heat_r)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_cluster_pad1)
/* Falcon cycles-cluster: FALCON_VIEW passes, offsets among the color AOVs (-1 when absent). */
KERNEL_STRUCT_MEMBER(integrator, int, falcon_view)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_view_cluster)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_view_level)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_view_heat)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_view_bvh)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_view_bvh_scale)
/* Falcon cycles-cluster: room for (landing, first caster, last caster) triangles of caustic
 * light paths in falcon_cluster_caustic (0: not recorded). Was falcon_view_pad1. */
KERNEL_STRUCT_MEMBER(integrator, int, falcon_caustic_cap)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_view_pad2)
/* Falcon cycles-cluster: surface cache (film/falcon_surface_cache.h). 0 off, 1 lookups on
 * triangles cut at their coarsest level, 2 lookups on all mostly diffuse surfaces. Twelve 4-byte
 * members, keeping the struct size a multiple of 16. */
KERNEL_STRUCT_MEMBER(integrator, int, falcon_sc)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_sc_mask)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_sc_bounce)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_sc_coarse_words)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_sc_min)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_sc_cell)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_sc_clamp)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_sc_cam_x)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_sc_cam_y)
KERNEL_STRUCT_MEMBER(integrator, float, falcon_sc_cam_z)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_sc_pad0)
KERNEL_STRUCT_MEMBER(integrator, int, falcon_sc_pad1)

KERNEL_STRUCT_MEMBER(integrator, float2, pixel_jitter)
KERNEL_STRUCT_END(KernelIntegrator)

/* Image. */

KERNEL_STRUCT_BEGIN(KernelImage, image)
KERNEL_STRUCT_MEMBER(image, float, mip_bias)

/* Padding. */
KERNEL_STRUCT_MEMBER(image, int, pad1)
KERNEL_STRUCT_MEMBER(image, int, pad2)
KERNEL_STRUCT_MEMBER(image, int, pad3)
KERNEL_STRUCT_END(KernelImage)

/* SVM. For shader specialization. */

KERNEL_STRUCT_BEGIN(KernelSVMUsage, svm_usage)
#define SHADER_NODE_TYPE(type) KERNEL_STRUCT_MEMBER(svm_usage, int, type)
#define SHADER_NODE_TYPE_DERIVATIVE(type) \
  SHADER_NODE_TYPE(type) \
  SHADER_NODE_TYPE(type##_DERIVATIVE)
#include "kernel/svm/node_types_template.h"
KERNEL_STRUCT_END(KernelSVMUsage)

#undef KERNEL_STRUCT_BEGIN
#undef KERNEL_STRUCT_MEMBER
#undef KERNEL_STRUCT_MEMBER_DONT_SPECIALIZE
#undef KERNEL_STRUCT_END
