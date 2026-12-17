# Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
# cmake -DBINARY=<file> -P check_runtime_isolation.cmake
#   or  -DSEARCH_DIR=<target binary dir> -DCONFIG=<config> -DNAME=<file name>
# Fails if a shipping binary contains the Source Quality System's marker
# strings, i.e. if development auditing code reached the app or a game.
# Prints "Binary not built" (reported by CTest as Skipped) when the build did
# not make that binary, e.g. a tests-only build.
if(NOT BINARY)
 foreach(candidate "${SEARCH_DIR}/${CONFIG}/${NAME}" "${SEARCH_DIR}/${NAME}")
  if(EXISTS "${candidate}")
   set(BINARY "${candidate}")
   break()
  endif()
 endforeach()
endif()
if(NOT BINARY OR NOT EXISTS "${BINARY}")
 message(FATAL_ERROR "Binary not built: ${NAME}${BINARY} under ${SEARCH_DIR}")
endif()
file(STRINGS "${BINARY}" hits REGEX "MTBStudioX Source Quality System|1\\.0\\.0-claude-verified|mtb::audit")
if(hits)
 message(FATAL_ERROR "${BINARY} contains source quality tool code: ${hits}")
endif()
file(SIZE "${BINARY}" size)
message(STATUS "${BINARY}: ${size} bytes, no source quality tool code")
