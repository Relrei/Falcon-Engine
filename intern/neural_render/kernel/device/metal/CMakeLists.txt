# SPDX-FileCopyrightText: 2011-2026 Blender Foundation
#
# SPDX-License-Identifier: Apache-2.0
# Modified for Falcon Engine by Relrei, 2026.

set(INC
  ../../..
)

set(INC_SYS

)

set(SRC_KERNEL_DEVICE_METAL
  kernel.metal
)

set(SRC_KERNEL_DEVICE_METAL_HEADERS
  bvh.h
  compat.h
  context_begin.h
  context_end.h
  function_constants.h
  globals.h
)


set(LIB

)

if(WITH_CYCLES_DEVICE_METAL)
  add_library(nr_kernel_metal INTERFACE)
  target_sources(nr_kernel_metal INTERFACE
    ${SRC_KERNEL_DEVICE_METAL}
    ${SRC_KERNEL_DEVICE_METAL_HEADERS}
  )
  nr_set_solution_folder(nr_kernel_metal)

  source_group("device\\metal" FILES ${SRC_KERNEL_DEVICE_METAL} ${SRC_KERNEL_DEVICE_METAL_HEADERS})

  add_dependencies(nr_kernel nr_kernel_metal)
endif()

delayed_install(${CMAKE_CURRENT_SOURCE_DIR} "${SRC_KERNEL_DEVICE_METAL}" ${CYCLES_INSTALL_PATH}/source/kernel/device/metal)
delayed_install(${CMAKE_CURRENT_SOURCE_DIR} "${SRC_KERNEL_DEVICE_METAL_HEADERS}" ${CYCLES_INSTALL_PATH}/source/kernel/device/metal)
