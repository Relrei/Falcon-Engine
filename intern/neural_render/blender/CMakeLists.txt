# SPDX-FileCopyrightText: 2011-2022 Blender Foundation
#
# SPDX-License-Identifier: Apache-2.0
# Modified for Falcon Engine by Relrei, 2026.

set(INC
  ..
  ../../../source/blender/makesrna
  # RNA_prototypes.hh
  ${CMAKE_BINARY_DIR}/source/blender/makesrna
)

set(INC_SYS
)

set(SRC
  camera.cpp
  device.cpp
  display_driver.cpp
  image.cpp
  implicit_sharing.cpp
  geometry.cpp
  light.cpp
  light_linking.cpp
  mesh.cpp
  object.cpp
  object_cull.cpp
  output_driver.cpp
  particles.cpp
  pointcloud.cpp
  curves.cpp
  logging.cpp
  python.cpp
  session.cpp
  shader.cpp
  sync.cpp
  texture_cache.cpp
  viewport.cpp
  volume.cpp

  attribute_convert.h
  NR_api.h
  device.h
  display_driver.h
  id_map.h
  image.h
  light_linking.h
  object_cull.h
  output_driver.h
  sync.h
  session.h
  util.h
  viewport.h
)

set(LIB
  PRIVATE bf::blenkernel
  PRIVATE bf::depsgraph
  PRIVATE bf::blenlib
  PRIVATE bf::dna
  PRIVATE bf::imbuf
  PRIVATE bf::geometry
  PRIVATE bf::gpu
  PRIVATE bf::intern::guardedalloc
  PRIVATE bf::intern::clog
  PRIVATE bf::nodes
  PRIVATE bf::nodes::shader
  PRIVATE bf::render
  PRIVATE nr_bvh
  PRIVATE nr_device
  PRIVATE nr_graph
  PRIVATE nr_kernel
  PRIVATE nr_scene
  PRIVATE nr_session
  PRIVATE nr_subd
  PRIVATE nr_util

  PRIVATE bf::dependencies::epoxy
  PRIVATE bf::dependencies::optional::python
  PRIVATE bf::dependencies::optional::openimagedenoise
  PRIVATE bf::dependencies::optional::openvdb
  PRIVATE bf::dependencies::optional::osl
)

set(ADDON_FILES
  addon/__init__.py
  addon/camera.py
  addon/engine.py
  addon/fake_fast_caustics_node.py
  addon/maketx.py
  addon/light_mixer.py
  addon/operators.py
  addon/osl.py
  addon/presets.py
  addon/properties.py
  addon/ui.py
  addon/version_update.py
)

if(WITH_CYCLES_DEVICE_HIP)
  add_definitions(-DWITH_HIP)
endif()

if(WITH_CYCLES_DEVICE_METAL)
  add_definitions(-DWITH_METAL)
endif()

if(WITH_MOD_FLUID)
  add_definitions(-DWITH_FLUID)
endif()

blender_add_lib(bf_intern_neural_render "${SRC}" "${INC}" "${INC_SYS}" "${LIB}")

add_dependencies(bf_intern_neural_render bf_rna)

delayed_install(${CMAKE_CURRENT_SOURCE_DIR} "${ADDON_FILES}" ${CYCLES_INSTALL_PATH})
