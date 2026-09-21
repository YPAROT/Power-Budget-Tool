# SPDX-FileCopyrightText: 2026 Yann Parot
# SPDX-License-Identifier: LGPL-3.0-or-later
# Developed with generative AI assistance; see NOTICE.md.

if(NOT DEFINED ROOT)
  message(FATAL_ERROR "ROOT is required")
endif()

file(GLOB_RECURSE source_files
  "${ROOT}/src/*.cpp" "${ROOT}/src/*.h"
  "${ROOT}/tests/*.cpp" "${ROOT}/tests/*.h"
  "${ROOT}/tools/*.cpp" "${ROOT}/tools/*.h"
  "${ROOT}/cmake/*.cmake" "${ROOT}/resources/*.svg")
list(APPEND source_files "${ROOT}/CMakeLists.txt")
foreach(file IN LISTS source_files)
  file(READ "${file}" contents LIMIT 1024)
  if(NOT contents MATCHES "SPDX-FileCopyrightText: 2026 Yann Parot" OR
     NOT contents MATCHES "SPDX-License-Identifier: LGPL-3.0-or-later" OR
     NOT contents MATCHES "NOTICE.md")
    message(SEND_ERROR "Missing or incomplete licence header: ${file}")
  endif()
endforeach()
