# SPDX-FileCopyrightText: 2026 Yann Parot
# SPDX-License-Identifier: LGPL-3.0-or-later
# Developed with generative AI assistance; see NOTICE.md.

if(NOT DEFINED ROOT)
  message(FATAL_ERROR "ROOT is required")
endif()
file(READ "${ROOT}/resources/manual.html" manual)
foreach(anchor IN ITEMS start schematic components connections containers-modes
                        scenarios profiles analysis snapshots-export files
                        navigation diagnostics legal glossary)
  string(FIND "${manual}" "id=\"${anchor}\"" position)
  if(position EQUAL -1)
    message(SEND_ERROR "Missing manual anchor: ${anchor}")
  endif()
endforeach()
foreach(asset IN ITEMS manual-main.png manual-scenarios.png manual-analysis.png)
  if(NOT EXISTS "${ROOT}/resources/${asset}")
    message(SEND_ERROR "Missing manual image: ${asset}")
  endif()
  string(FIND "${manual}" "src=\"${asset}\"" position)
  if(position EQUAL -1)
    message(SEND_ERROR "Unreferenced manual image: ${asset}")
  endif()
endforeach()
foreach(document IN ITEMS NOTICE.md THIRD_PARTY_NOTICES.md
                          LICENSES/LGPL-3.0.txt LICENSES/GPL-3.0.txt)
  if(NOT EXISTS "${ROOT}/${document}")
    message(SEND_ERROR "Missing legal document: ${document}")
  endif()
endforeach()
