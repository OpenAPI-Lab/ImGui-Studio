set(STUDIO_VERSION_CORE "2.0.2")
set(STUDIO_VERSION_PRERELEASE "")

# Release Manager overrides only the selected build tree. Ordinary builds
# continue to take their defaults from the two declarations above.
if(STUDIO_RELEASE_VERSION)
  if(NOT STUDIO_RELEASE_VERSION MATCHES "^([0-9]+[.][0-9]+[.][0-9]+)(-(alpha|beta|rc)([.][0-9]+)?)?$")
    message(FATAL_ERROR "Invalid STUDIO_RELEASE_VERSION")
  endif()
  set(STUDIO_VERSION_CORE "${CMAKE_MATCH_1}")
  string(REGEX REPLACE "^-" "" STUDIO_VERSION_PRERELEASE "${CMAKE_MATCH_2}")
endif()

set(STUDIO_VERSION "${STUDIO_VERSION_CORE}")
set(STUDIO_DEBIAN_VERSION "${STUDIO_VERSION_CORE}")
if(STUDIO_VERSION_PRERELEASE)
  string(APPEND STUDIO_VERSION "-${STUDIO_VERSION_PRERELEASE}")
  string(APPEND STUDIO_DEBIAN_VERSION "~${STUDIO_VERSION_PRERELEASE}")
endif()
