include("${MODULE}")
if(DEFINED NEGATIVE_INPUT)
  studio_prepare_wayland_glfw("${ROOT}" "${ARCHIVE}" "${PATCH}" ignored)
  return()
endif()

string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef nonce)
set(root "${ROOT}/${nonce}")
studio_prepare_wayland_glfw("${root}/one" "${ARCHIVE}" "${PATCH}" first)
studio_prepare_wayland_glfw("${root}/two" "${ARCHIVE}" "${PATCH}" second)
file(WRITE "${first}/reuse-marker" "")
studio_prepare_wayland_glfw("${root}/one" "${ARCHIVE}" "${PATCH}" reused)
if(NOT reused STREQUAL first OR NOT EXISTS "${reused}/reuse-marker" OR first STREQUAL second)
  message(FATAL_ERROR "GLFW preparation did not reuse the original verified tree")
endif()

function(expect_mismatch archive patch directory)
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DMODULE=${MODULE}" "-DROOT=${directory}"
    "-DARCHIVE=${archive}" "-DPATCH=${patch}" -DNEGATIVE_INPUT=ON
    -P "${CMAKE_SCRIPT_MODE_FILE}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(status STREQUAL "0" OR NOT error MATCHES "SHA-256 mismatch")
    message(FATAL_ERROR "Expected a GLFW SHA-256 failure: ${output}${error}")
  endif()
endfunction()

file(WRITE "${root}/corrupt" "corrupt")
expect_mismatch("${root}/corrupt" "${PATCH}" "${root}/negative")
expect_mismatch("${ARCHIVE}" "${root}/corrupt" "${root}/negative")
file(APPEND "${second}/src/wl_window.c" "
/* corrupted cached source */
")
expect_mismatch("${ARCHIVE}" "${PATCH}" "${root}/two")
file(REMOVE_RECURSE "${root}")
