# Compile only editor runtime sources from verified releases.
enable_language(C)
set(STUDIO_TREE_SITTER_ARCHIVES "" CACHE PATH "Directory of optional verified Tree-sitter source archives")
function(studio_syntax_source id component version sha)
  set(url "https://codeload.github.com/tree-sitter/${component}/tar.gz/refs/tags/v${version}")
  if(STUDIO_TREE_SITTER_ARCHIVES)
    set(url "${STUDIO_TREE_SITTER_ARCHIVES}/${component}.tar.gz")
  endif()
  FetchContent_Declare(${id} URL "${url}" URL_HASH "SHA256=${sha}" SOURCE_SUBDIR studio-no-cmake)
  FetchContent_MakeAvailable(${id})
  set(${id}_SOURCE_DIR "${${id}_SOURCE_DIR}" PARENT_SCOPE)
endfunction()
studio_syntax_source(studio_ts_runtime tree-sitter 0.26.3
  7f4a7cf0a2cd217444063fe2a4d800bc9d21ed609badc2ac20c0841d67166550)
studio_syntax_source(studio_ts_c tree-sitter-c 0.24.2
  2eeb4db31f8fa0865e45488503d13403923bcb485a1bdb637abff8c42dd97364)
studio_syntax_source(studio_ts_cpp tree-sitter-cpp 0.23.4
  7a2c55afe3028f4105f25762ea58cc16537d1f5a1dcd9cca90410b3cd5d46051)
studio_syntax_source(studio_ts_csharp tree-sitter-c-sharp 0.24.0
  207d4fa4132dcb4503ba9efce808d3c42d60126910ef092a68eb41291fc1c9b2)
studio_syntax_source(studio_ts_java tree-sitter-java 0.23.5
  cb199e0faae4b2c08425f88cbb51c1a9319612e7b96315a174a624db9bf3d9f0)
studio_syntax_source(studio_ts_rust tree-sitter-rust 0.24.2
  061e90a539a55a6aa65dceb0ad6425c50ab1a6e3e6d4ba430e2795ed4550f10e)
studio_syntax_source(studio_ts_python tree-sitter-python 0.25.0
  4609a3665a620e117acf795ff01b9e965880f81745f287a16336f4ca86cf270c)

add_library(studio_syntax STATIC "${studio_ts_runtime_SOURCE_DIR}/lib/src/lib.c")
set_property(TARGET studio_syntax PROPERTY C_STANDARD 11)
set_property(TARGET studio_syntax PROPERTY C_STANDARD_REQUIRED YES)
target_include_directories(studio_syntax PUBLIC "${studio_ts_runtime_SOURCE_DIR}/lib/include"
  PRIVATE "${studio_ts_runtime_SOURCE_DIR}/lib/src")
if(NOT WIN32)
  target_compile_definitions(studio_syntax PRIVATE _DEFAULT_SOURCE _DARWIN_C_SOURCE)
endif()
foreach(lang IN ITEMS c cpp csharp java rust python)
  set(dir "${studio_ts_${lang}_SOURCE_DIR}")
  target_sources(studio_syntax PRIVATE "${dir}/src/parser.c")
  if(EXISTS "${dir}/src/scanner.c")
    target_sources(studio_syntax PRIVATE "${dir}/src/scanner.c")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dir}/queries/highlights.scm")
  file(READ "${dir}/queries/highlights.scm" studio_query_${lang})
endforeach()
configure_file(packaging/studio_syntax_queries.hpp.in generated/studio_syntax_queries.hpp @ONLY NEWLINE_STYLE UNIX)
