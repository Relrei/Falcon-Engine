/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#include "kernel/types.h"

#ifndef KERNEL_DATA_ARRAY
#  define KERNEL_DATA_ARRAY(type, name)
#endif
#ifndef KERNEL_DATA_ARRAY_WRITABLE
#  define KERNEL_DATA_ARRAY_WRITABLE(type, name) KERNEL_DATA_ARRAY(type, name)
#endif

/* BVH2, not used for OptiX or Embree. */
KERNEL_DATA_ARRAY(float4, bvh_nodes)
KERNEL_DATA_ARRAY(float4, bvh_leaf_nodes)
KERNEL_DATA_ARRAY(uint, prim_type)
KERNEL_DATA_ARRAY(uint, prim_visibility)
KERNEL_DATA_ARRAY(uint, prim_index)
KERNEL_DATA_ARRAY(uint, prim_object)
KERNEL_DATA_ARRAY(uint, object_node)
KERNEL_DATA_ARRAY(float2, prim_time)

/* objects */
KERNEL_DATA_ARRAY(KernelObject, objects)
KERNEL_DATA_ARRAY(Transform, object_motion_pass)
KERNEL_DATA_ARRAY(DecomposedTransform, object_motion)
KERNEL_DATA_ARRAY(uint, object_flag)
KERNEL_DATA_ARRAY(uint, object_prim_offset)

/* cameras */
KERNEL_DATA_ARRAY(DecomposedTransform, camera_motion)

/* triangles */
KERNEL_DATA_ARRAY(uint, tri_shader)
KERNEL_DATA_ARRAY(packed_uint3, tri_vindex)
KERNEL_DATA_ARRAY(packed_float3, tri_verts)

/* curves */
KERNEL_DATA_ARRAY(KernelCurve, curves)
KERNEL_DATA_ARRAY(float4, curve_keys)
KERNEL_DATA_ARRAY(KernelCurveSegment, curve_segments)

/* pointclouds */
KERNEL_DATA_ARRAY(float4, points)
KERNEL_DATA_ARRAY(uint, points_shader)

/* attributes */
KERNEL_DATA_ARRAY(AttributeMap, attributes_map)
KERNEL_DATA_ARRAY(float, attributes_float)
KERNEL_DATA_ARRAY(float2, attributes_float2)
KERNEL_DATA_ARRAY(packed_float3, attributes_float3)
KERNEL_DATA_ARRAY(float4, attributes_float4)
KERNEL_DATA_ARRAY(uchar4, attributes_uchar4)
KERNEL_DATA_ARRAY(packed_normal, attributes_normal)
KERNEL_DATA_ARRAY(Quaternion, attributes_quaternion)
KERNEL_DATA_ARRAY(PackedSphericalHarmonicsRest, attributes_spherical_harmonics_rest)

/* lights */
KERNEL_DATA_ARRAY(KernelLightDistribution, light_distribution)
KERNEL_DATA_ARRAY(KernelLight, lights)
KERNEL_DATA_ARRAY(float2, light_background_marginal_cdf)
KERNEL_DATA_ARRAY(float2, light_background_conditional_cdf)

/* light tree */
KERNEL_DATA_ARRAY(KernelLightTreeNode, light_tree_nodes)
KERNEL_DATA_ARRAY(KernelLightTreeEmitter, light_tree_emitters)
KERNEL_DATA_ARRAY(uint, light_to_tree)
KERNEL_DATA_ARRAY(uint, object_lookup_offset)
KERNEL_DATA_ARRAY(uint, triangle_to_tree)

/* particles */
KERNEL_DATA_ARRAY(KernelParticle, particles)

/* shaders */
KERNEL_DATA_ARRAY(uint, svm_nodes)
KERNEL_DATA_ARRAY(KernelShader, shaders)

/* lookup tables */
KERNEL_DATA_ARRAY(float, lookup_table)

/* tabulated Sobol sample pattern */
KERNEL_DATA_ARRAY(float, sample_pattern_lut)

/* Falcon Cycles-expansion light tracing guide (NR_LIGHT_GUIDE_*): per light, the cumulative
 * distribution over the cells (all zero = not learnt yet, sample uniformly), and the energy of the
 * caustic connections per cell, added by the kernels and read back by PathTraceWorkGPU. */
KERNEL_DATA_ARRAY(float, nr_light_guide_cdf)
KERNEL_DATA_ARRAY_WRITABLE(float, nr_light_guide_hist)

/* Falcon Cycles-expansion photon mapping (kernel/integrator/photon_map.h): the photons, 3 float4 each
 * (position, incoming direction, power), written by the photon pass and sorted by grid cell
 * by PathTraceWorkGPU; the photon counter; the start of each hash cell in the sorted photons. */
KERNEL_DATA_ARRAY_WRITABLE(float4, nr_photons)
KERNEL_DATA_ARRAY_WRITABLE(uint, nr_photon_counter)
KERNEL_DATA_ARRAY(uint, nr_photon_cells)

/* Falcon Cycles-expansion light paths from mesh emission (kernel/integrator/light_path_start.h):
 * the cumulative distribution over the emissive triangles (count + 1 entries, from 0 to 1), and
 * each triangle's prim and object. */
KERNEL_DATA_ARRAY(float, nr_mesh_light_cdf)
KERNEL_DATA_ARRAY(uint, nr_mesh_light_prims)

/* ies lights */
KERNEL_DATA_ARRAY(float, ies)

/* Volume. */
KERNEL_DATA_ARRAY(KernelOctreeNode, volume_tree_nodes)
KERNEL_DATA_ARRAY(KernelOctreeRoot, volume_tree_roots)
KERNEL_DATA_ARRAY(int, volume_tree_root_ids)
KERNEL_DATA_ARRAY(float, volume_step_size)

/* image textures */
KERNEL_DATA_ARRAY(KernelImageTexture, image_textures)
KERNEL_DATA_ARRAY_WRITABLE(KernelTileDescriptor, image_texture_tile_descriptors)
KERNEL_DATA_ARRAY_WRITABLE(uint8_t, image_texture_tile_access_state)

/* Falcon cycles-cluster: weighted ray hits per triangle, for choosing the cluster cut by where
 * rays go (FALCON_CLUSTER_LOD_HEAT_OUT). Empty when off. */
KERNEL_DATA_ARRAY_WRITABLE(float, falcon_cluster_heat)
/* Falcon cycles-cluster: FALCON_VIEW_STRIDE numbers per triangle for the FALCON_VIEW passes. */
KERNEL_DATA_ARRAY(float, falcon_view)
/* Falcon cycles-cluster: [0] the number of caustic landings, then three triangles each: where a
 * light path landed after mirrors, glass or glossy bounces, and the first and last surface it
 * bounced off on the way (FALCON_CLUSTER_LOD_HEAT_LIGHT). Empty when off. */
KERNEL_DATA_ARRAY_WRITABLE(uint, falcon_cluster_caustic)
/* Falcon cycles-cluster: surface cache (FALCON_SURFACE_CACHE, film/falcon_surface_cache.h): the
 * check key of each cell (0 empty), the radiance sum (rgb) and sample count of each cell, and one
 * bit per triangle cut at its coarsest level. Empty when off. */
KERNEL_DATA_ARRAY_WRITABLE(uint, falcon_sc_key)
KERNEL_DATA_ARRAY_WRITABLE(float4, falcon_sc_data)
KERNEL_DATA_ARRAY(uint, falcon_sc_coarse)
KERNEL_DATA_ARRAY(KernelImageUDIM, image_texture_udims)
KERNEL_DATA_ARRAY(KernelImageInfo, image_info)

#undef KERNEL_DATA_ARRAY
#undef KERNEL_DATA_ARRAY_WRITABLE
