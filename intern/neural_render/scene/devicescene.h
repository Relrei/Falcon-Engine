/* SPDX-FileCopyrightText: 2011-2022 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Falcon Engine by Relrei, 2026. */

#pragma once

#include "kernel/types.h"

#include "util/types_image.h"

#include "device/device.h"
#include "device/memory.h"

CCL_NAMESPACE_BEGIN

class DeviceScene {
 public:
  /* BVH */
  device_vector<int4> bvh_nodes;
  device_vector<int4> bvh_leaf_nodes;
  device_vector<int> object_node;
  device_vector<int> prim_type;
  device_vector<uint> prim_visibility;
  device_vector<int> prim_index;
  device_vector<int> prim_object;
  device_vector<float2> prim_time;

  /* mesh */
  device_vector<uint> tri_shader;
  device_vector<packed_uint3> tri_vindex;
  device_vector<packed_float3> tri_verts;

  device_vector<KernelCurve> curves;
  device_vector<float4> curve_keys;
  device_vector<KernelCurveSegment> curve_segments;

  /* point-cloud */
  device_vector<float4> points;
  device_vector<uint> points_shader;

  /* objects */
  device_vector<KernelObject> objects;
  device_vector<Transform> object_motion_pass;
  device_vector<DecomposedTransform> object_motion;
  device_vector<uint> object_flag;
  device_vector<uint> object_prim_offset;

  /* cameras */
  device_vector<DecomposedTransform> camera_motion;

  /* attributes */
  device_vector<AttributeMap> attributes_map;
  device_vector<float> attributes_float;
  device_vector<float2> attributes_float2;
  device_vector<packed_float3> attributes_float3;
  device_vector<float4> attributes_float4;
  device_vector<uchar4> attributes_uchar4;
  device_vector<packed_normal> attributes_normal;
  device_vector<Quaternion> attributes_quaternion;
  device_vector<PackedSphericalHarmonicsRest> attributes_spherical_harmonics_rest;

  /* lights */
  device_vector<KernelLightDistribution> light_distribution;
  device_vector<KernelLight> lights;
  device_vector<float2> light_background_marginal_cdf;
  device_vector<float2> light_background_conditional_cdf;

  /* light tree */
  device_vector<KernelLightTreeNode> light_tree_nodes;
  device_vector<KernelLightTreeEmitter> light_tree_emitters;
  device_vector<uint> light_to_tree;
  device_vector<uint> object_lookup_offset;
  device_vector<uint> triangle_to_tree;

  /* particles */
  device_vector<KernelParticle> particles;

  /* shaders */
  device_vector<int> svm_nodes;
  device_vector<KernelShader> shaders;

  /* lookup tables */
  device_vector<float> lookup_table;

  /* integrator */
  device_vector<float> sample_pattern_lut;

  /* Falcon Cycles-expansion light tracing guide (kernel/data_arrays.h). */
  device_vector<float> nr_light_guide_cdf;
  device_vector<float> nr_light_guide_hist;

  /* Falcon Cycles-expansion photon mapping (kernel/data_arrays.h). */
  device_vector<float4> nr_photons;
  device_vector<uint> nr_photon_counter;
  device_vector<uint> nr_photon_cells;
  /* Scene version for optional photon map caching across camera-only moves, and base radius for
   * progressive radius shrinking. */
  uint64_t nr_photon_scene_version = 1;
  uint64_t nr_photon_built_version = 0;
  float nr_photon_base_radius = 0.0f;

  /* Falcon Cycles-expansion light paths from mesh emission (kernel/data_arrays.h). */
  device_vector<float> nr_mesh_light_cdf;
  device_vector<uint> nr_mesh_light_prims;

  /* IES lights */
  device_vector<float> ies_lights;

  /* Volume. */
  device_vector<KernelOctreeNode> volume_tree_nodes;
  device_vector<KernelOctreeRoot> volume_tree_roots;
  device_vector<int> volume_tree_root_ids;
  device_vector<float> volume_step_size;

  /* Image textures */
  device_vector<KernelImageTexture> image_textures;
  device_vector<KernelTileDescriptor> image_texture_tile_descriptors;
  device_vector<uint8_t> image_texture_tile_access_state;
  device_vector<KernelImageUDIM> image_texture_udims;

  /* Falcon cycles-cluster: weighted ray hits per triangle (FALCON_CLUSTER_LOD_HEAT_OUT). */
  device_vector<float> falcon_cluster_heat;
  /* Falcon cycles-cluster: what the FALCON_VIEW passes show, per triangle. */
  device_vector<float> falcon_view;
  /* Falcon cycles-cluster: caustic landings and their casters (FALCON_CLUSTER_LOD_HEAT_LIGHT). */
  device_vector<uint> falcon_cluster_caustic;
  /* Falcon cycles-cluster: surface cache cells and coarsest-cut triangles (FALCON_SURFACE_CACHE). */
  device_vector<uint> falcon_sc_key;
  device_vector<float4> falcon_sc_data;
  device_vector<uint> falcon_sc_coarse;

  KernelData data;

  DeviceScene(Device *device);
};

CCL_NAMESPACE_END
