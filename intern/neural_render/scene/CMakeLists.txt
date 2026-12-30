# SPDX-FileCopyrightText: 2011-2021 Blender Foundation
#
# SPDX-License-Identifier: Apache-2.0
# Modified for Falcon Engine by Relrei, 2026.

set(INC
  ..
  ../../sky/include
  ../../mikktspace
)

set(INC_SYS
)

set(SRC
  attribute.cpp
  background.cpp
  bake.cpp
  camera.cpp
  constant_fold.cpp
  devicescene.cpp
  falcon_cluster_lod.cpp
  film.cpp
  geometry.cpp
  geometry_attributes.cpp
  geometry_bvh.cpp
  geometry_mesh.cpp
  hair.cpp
  image.cpp
  image_cache.cpp
  image_loader.cpp
  image_oiio.cpp
  image_sky.cpp
  image_vdb.cpp
  integrator.cpp
  scene_attributes.cpp
  light.cpp
  light_tree.cpp
  light_tree_debug.cpp
  mesh.cpp
  mesh_displace.cpp
  mesh_subdivision.cpp
  procedural.cpp
  pointcloud.cpp
  object.cpp
  osl.cpp
  particles.cpp
  pass.cpp
  curves.cpp
  scene.cpp
  shader.cpp
  shader.tables
  shader_graph.cpp
  shader_nodes.cpp
  stats.cpp
  svm.cpp
  tables.cpp
  tabulated_sobol.cpp
  volume.cpp
)

set(SRC_HEADERS
  attribute.h
  bake.h
  background.h
  camera.h
  constant_fold.h
  devicescene.h
  film.h
  falcon_cluster_lod.h
  geometry.h
  hair.h
  image.h
  image_cache.h
  image_loader.h
  image_oiio.h
  image_sky.h
  image_vdb.h
  integrator.h
  light.h
  light_tree.h
  light_tree_debug.h
  mesh.h
  object.h
  osl.h
  particles.h
  pass.h
  procedural.h
  pointcloud.h
  curves.h
  scene.h
  scene_attributes.h
  shader.h
  shader_graph.h
  shader_nodes.h
  stats.h
  svm.h
  tables.h
  tabulated_sobol.h
  volume.h
)

set(LIB
  PUBLIC nr_bvh
  PUBLIC nr_device
  PUBLIC nr_integrator
  PUBLIC nr_subd
  PUBLIC nr_util
  PRIVATE bf::dependencies::optional::openvdb
  PRIVATE bf::dependencies::optional::nanovdb
)

if(CYCLES_STANDALONE_REPOSITORY)
  list(APPEND LIB PRIVATE extern_sky)
else()
  list(APPEND LIB PRIVATE bf_intern_sky)
endif()

if(WITH_CYCLES_OSL)
  list(APPEND LIB
    PRIVATE nr_kernel_osl
  )
endif()

# Falcon cycles-cluster: software clusters (FALCON_CLUSTER_LOD) build their cluster tree with
# vg/vg_build.cpp (the tree builder of the virtual-geometry project; meshoptimizer 1.1 from the
# Blender library bundle, MIT).
if(WITH_MESHOPTIMIZER AND TARGET meshoptimizer::meshoptimizer)
  list(APPEND SRC vg/vg_build.cpp vg/vg_format.h)
  list(APPEND INC_SYS ${CMAKE_CURRENT_SOURCE_DIR}/vg)
  list(APPEND LIB PRIVATE meshoptimizer::meshoptimizer)
  add_definitions(-DWITH_FALCON_CLUSTER_LOD)
else()
  message(STATUS "Falcon cycles-cluster: software clusters off (meshoptimizer is missing)")
endif()

include_directories(${INC})
include_directories(SYSTEM ${INC_SYS})

nr_add_library(nr_scene "${LIB}" ${SRC} ${SRC_HEADERS})
