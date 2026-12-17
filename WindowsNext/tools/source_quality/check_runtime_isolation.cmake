# Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
# cmake -DBINARY=<file> -P check_runtime_isolation.cmake
# Fails if a shipping binary contains the Source Quality System's marker
# strings, i.e. if development auditing code reached the app or a game.
if(NOT EXISTS "${BINARY}")
 message(FATAL_ERROR "Binary not found: ${BINARY} (build it before running this test)")
endif()
file(STRINGS "${BINARY}" hits REGEX "MTBStudioX Source Quality System|1\\.0\\.0-claude-verified|mtb::audit")
if(hits)
 message(FATAL_ERROR "${BINARY} contains source quality tool code: ${hits}")
endif()
file(SIZE "${BINARY}" size)
message(STATUS "${BINARY}: ${size} bytes, no source quality tool code")
