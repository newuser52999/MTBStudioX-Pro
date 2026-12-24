# Build-time only. No network access or global PATH changes at runtime.
cmake_minimum_required(VERSION 3.21)
set(build "ffmpeg-9.1-essentials_build")
set(sha "b9bbbb3acece000cbeec994f856649354e52c773807841e78908374b24d658fd")
if(NOT archive)
  set(archive "${cache}/${build}.zip")
  file(DOWNLOAD "https://github.com/GyanD/codexffmpeg/releases/download/9.1/${build}.zip"
       "${archive}" EXPECTED_HASH "SHA256=${sha}" TLS_VERIFY ON TIMEOUT 300)
else()
  file(SHA256 "${archive}" actual)
  if(NOT actual STREQUAL sha)
    message(FATAL_ERROR "MTB_FFMPEG_ARCHIVE is not the pinned FFmpeg 9.1 Essentials ZIP.")
  endif()
endif()
file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${cache}" PATTERNS
     "${build}/bin/ffmpeg.exe" "${build}/bin/ffprobe.exe" "${build}/LICENSE" "${build}/README.txt")
file(COPY "${cache}/${build}/bin/ffmpeg.exe" "${cache}/${build}/bin/ffprobe.exe"
          "${cache}/${build}/LICENSE" "${cache}/${build}/README.txt" DESTINATION "${destination}/media")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/Test Cinema GPU.cmd" DESTINATION "${destination}")
