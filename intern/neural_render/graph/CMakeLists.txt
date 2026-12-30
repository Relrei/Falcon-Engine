# SPDX-FileCopyrightText: 2011-2022 Blender Foundation
#
# SPDX-License-Identifier: Apache-2.0
# Modified for Falcon Engine by Relrei, 2026.

set(INC
  ..
)

set(INC_SYS
)

set(SRC
  node.cpp
  node_type.cpp
  node_xml.cpp
)

set(SRC_HEADERS
  node.h
  node_enum.h
  node_type.h
  node_xml.h
)

set(LIB
  PUBLIC nr_util
  PUBLIC bf::dependencies::optional::pugixml
)

include_directories(${INC})
include_directories(SYSTEM ${INC_SYS})

nr_add_library(nr_graph "${LIB}" ${SRC} ${SRC_HEADERS})
