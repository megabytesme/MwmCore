cmake_minimum_required(VERSION 3.24)

project(MwmCore LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/utf-8)
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_compile_definitions(DEBUG)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
  add_compile_definitions(_UWP WINAPI_FAMILY=WINAPI_FAMILY_APP U_PLATFORM_HAS_WINUWP_API=1)
  add_link_options(/APPCONTAINER /SUBSYSTEM:WINDOWS)
endif()

set(COMAPS_ROOT "C:/dev/cloned/CoMaps" CACHE PATH "Path to the CoMaps checkout")
set(OMIM_ROOT "${COMAPS_ROOT}")
file(GLOB BOOST_MODULE_INCLUDE_DIRS
  LIST_DIRECTORIES true
  "${COMAPS_ROOT}/3party/boost/libs/*/include"
  "${COMAPS_ROOT}/3party/boost/libs/numeric/*/include"
)

option(MWMCORE_BUILD_TOOLS "Build command line tools" ON)
option(MWMCORE_BUILD_RENDERER "Build native CoMaps renderer host API" ON)
option(MWMCORE_BUILD_DRAPE_STACK "Build the CoMaps Drape renderer stack for MwmRender" ON)

set(ANGLE_WINDOWSSTORE_ROOT "C:/dev/personal/UWPMapBox/packages/ANGLE.WindowsStore.2.1.13" CACHE PATH
  "Path to ANGLE.WindowsStore package or compatible ANGLE UWP build")
set(ANGLE_WINDOWSSTORE_PLATFORM "x64" CACHE STRING "ANGLE UWP binary platform: Win32, x64, ARM, or ARM64")

include_directories(
  "${COMAPS_ROOT}"
  "${COMAPS_ROOT}/libs"
  "${COMAPS_ROOT}/tools"
  "${COMAPS_ROOT}/3party/boost"
  ${BOOST_MODULE_INCLUDE_DIRS}
)

function(omim_add_library target)
  add_library(${target} ${ARGN})
  target_compile_features(${target} PUBLIC cxx_std_23)
  target_compile_definitions(${target} PRIVATE _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING)
endfunction()

function(omim_add_test_subdirectory)
endfunction()

function(omim_add_tool_subdirectory)
endfunction()

function(append var)
  set(${var} ${${var}} ${ARGN} PARENT_SCOPE)
endfunction()

add_library(utf8cpp INTERFACE)
add_library(utf8cpp::utf8cpp ALIAS utf8cpp)
target_include_directories(utf8cpp INTERFACE "${COMAPS_ROOT}/3party/utfcpp/source")

add_subdirectory("${COMAPS_ROOT}/libs/base" "${CMAKE_BINARY_DIR}/comaps/base")
add_subdirectory("${COMAPS_ROOT}/libs/geometry" "${CMAKE_BINARY_DIR}/comaps/geometry")
add_subdirectory("${COMAPS_ROOT}/3party/succinct" "${CMAKE_BINARY_DIR}/comaps/3party/succinct")
add_subdirectory("${COMAPS_ROOT}/3party/bsdiff-courgette" "${CMAKE_BINARY_DIR}/comaps/3party/bsdiff")

set(EXPAT_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(EXPAT_BUILD_PKGCONFIG OFF CACHE BOOL "" FORCE)
set(EXPAT_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(EXPAT_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(EXPAT_GE OFF CACHE BOOL "" FORCE)
set(EXPAT_DTD OFF CACHE BOOL "" FORCE)
set(EXPAT_NS ON CACHE BOOL "" FORCE)
add_subdirectory("${COMAPS_ROOT}/3party/expat/expat" "${CMAKE_BINARY_DIR}/comaps/3party/expat")

set(MWMCORE_ZLIB_ROOT "${COMAPS_ROOT}/3party/boost/libs/beast/test/extern/zlib-1.2.12")
add_library(mwmcore_zlib STATIC
  "${MWMCORE_ZLIB_ROOT}/adler32.c"
  "${MWMCORE_ZLIB_ROOT}/compress.c"
  "${MWMCORE_ZLIB_ROOT}/crc32.c"
  "${MWMCORE_ZLIB_ROOT}/deflate.c"
  "${MWMCORE_ZLIB_ROOT}/infback.c"
  "${MWMCORE_ZLIB_ROOT}/inffast.c"
  "${MWMCORE_ZLIB_ROOT}/inflate.c"
  "${MWMCORE_ZLIB_ROOT}/inftrees.c"
  "${MWMCORE_ZLIB_ROOT}/trees.c"
  "${MWMCORE_ZLIB_ROOT}/uncompr.c"
  "${MWMCORE_ZLIB_ROOT}/zutil.c"
)
target_include_directories(mwmcore_zlib PUBLIC "${MWMCORE_ZLIB_ROOT}")
add_library(ZLIB::ZLIB ALIAS mwmcore_zlib)

add_library(mwmcore_coding STATIC
  "${COMAPS_ROOT}/libs/coding/base64.cpp"
  "${COMAPS_ROOT}/libs/coding/buffered_file_writer.cpp"
  "${COMAPS_ROOT}/libs/coding/bwt.cpp"
  "${COMAPS_ROOT}/libs/coding/compressed_bit_vector.cpp"
  "${COMAPS_ROOT}/libs/coding/csv_reader.cpp"
  "${COMAPS_ROOT}/libs/coding/file_reader.cpp"
  "${COMAPS_ROOT}/libs/coding/file_writer.cpp"
  "${COMAPS_ROOT}/libs/coding/files_container.cpp"
  "${COMAPS_ROOT}/libs/coding/geometry_coding.cpp"
  "${COMAPS_ROOT}/libs/coding/hex.cpp"
  "${COMAPS_ROOT}/libs/coding/huffman.cpp"
  "${COMAPS_ROOT}/libs/coding/internal/file_data.cpp"
  "${COMAPS_ROOT}/libs/coding/mmap_reader.cpp"
  "${COMAPS_ROOT}/libs/coding/move_to_front.cpp"
  "${COMAPS_ROOT}/libs/coding/point_coding.cpp"
  "${COMAPS_ROOT}/libs/coding/reader.cpp"
  "${COMAPS_ROOT}/libs/coding/reader_streambuf.cpp"
  "${COMAPS_ROOT}/libs/coding/reader_writer_ops.cpp"
  "${COMAPS_ROOT}/libs/coding/sha1.cpp"
  "${COMAPS_ROOT}/libs/coding/simple_dense_coding.cpp"
  "${COMAPS_ROOT}/libs/coding/url.cpp"
  "${COMAPS_ROOT}/libs/coding/zlib.cpp"
)
target_compile_features(mwmcore_coding PUBLIC cxx_std_23)
target_include_directories(mwmcore_coding PUBLIC "${COMAPS_ROOT}/libs")
target_link_libraries(mwmcore_coding PUBLIC base geometry succinct expat::expat ZLIB::ZLIB)

add_library(coding ALIAS mwmcore_coding)
add_library(MwmCore::coding ALIAS mwmcore_coding)

add_library(mwmcore_platform STATIC
  "${COMAPS_ROOT}/libs/platform/battery_tracker.cpp"
  "${COMAPS_ROOT}/libs/platform/chunks_download_strategy.cpp"
  "${COMAPS_ROOT}/libs/platform/country_defines.cpp"
  "${COMAPS_ROOT}/libs/platform/country_file.cpp"
  "${COMAPS_ROOT}/libs/platform/crypto/ed25519_monocypher.cpp"
  "${COMAPS_ROOT}/libs/platform/distance.cpp"
  "${COMAPS_ROOT}/libs/platform/downloader_utils.cpp"
  "${COMAPS_ROOT}/libs/platform/duration.cpp"
  "${COMAPS_ROOT}/libs/platform/http_client.cpp"
  "${COMAPS_ROOT}/libs/platform/http_request.cpp"
  "${COMAPS_ROOT}/libs/platform/locale_std.cpp"
  "${COMAPS_ROOT}/libs/platform/local_country_file.cpp"
  "${COMAPS_ROOT}/libs/platform/local_country_file_utils.cpp"
  "${COMAPS_ROOT}/libs/platform/measurement_utils.cpp"
  "${COMAPS_ROOT}/libs/platform/mwm_traits.cpp"
  "${COMAPS_ROOT}/libs/platform/mwm_version.cpp"
  "${COMAPS_ROOT}/libs/platform/platform.cpp"
  "${COMAPS_ROOT}/libs/platform/remote_file.cpp"
  "${COMAPS_ROOT}/libs/platform/servers_list.cpp"
  "${COMAPS_ROOT}/libs/platform/settings.cpp"
  "${COMAPS_ROOT}/libs/platform/string_storage_base.cpp"
  "${COMAPS_ROOT}/libs/platform/utm_mgrs_utils.cpp"
  src/mwmcore_http_client_uwp.cpp
  src/mwmcore_http_thread_uwp.cpp
  src/mwmcore_localization.cpp
  src/mwmcore_preferred_languages.cpp
  src/mwmcore_platform.cpp
)
target_compile_features(mwmcore_platform PUBLIC cxx_std_23)
target_include_directories(mwmcore_platform PUBLIC
  "${COMAPS_ROOT}/libs"
  "${COMAPS_ROOT}/3party/jansson/jansson/src"
  "${CMAKE_BINARY_DIR}/comaps/3party/jansson/include"
)
target_link_libraries(mwmcore_platform PUBLIC base geometry mwmcore_coding)
if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
  target_link_libraries(mwmcore_platform PUBLIC windowsapp)
endif()

add_library(platform ALIAS mwmcore_platform)
add_library(MwmCore::platform ALIAS mwmcore_platform)

set(JANSSON_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(JANSSON_BUILD_MAN OFF CACHE BOOL "" FORCE)
set(JANSSON_EXAMPLES OFF CACHE BOOL "" FORCE)
set(JANSSON_INSTALL OFF CACHE BOOL "" FORCE)
set(JANSSON_WITHOUT_TESTS ON CACHE BOOL "" FORCE)
add_subdirectory("${COMAPS_ROOT}/3party/jansson/jansson" "${CMAKE_BINARY_DIR}/comaps/3party/jansson")

add_subdirectory("${COMAPS_ROOT}/libs/cppjansson" "${CMAKE_BINARY_DIR}/comaps/cppjansson")
target_link_libraries(mwmcore_platform PUBLIC cppjansson)
add_subdirectory("${COMAPS_ROOT}/3party/icu" "${CMAKE_BINARY_DIR}/comaps/3party/icu")
target_include_directories(icuuc PUBLIC "${COMAPS_ROOT}/3party/icu/icu/icu4c/source/common")
target_include_directories(icui18n PUBLIC "${COMAPS_ROOT}/3party/icu/icu/icu4c/source/common")
add_subdirectory("${COMAPS_ROOT}/3party/protobuf" "${CMAKE_BINARY_DIR}/comaps/3party/protobuf")
add_subdirectory("${COMAPS_ROOT}/3party/opening_hours" "${CMAKE_BINARY_DIR}/comaps/3party/opening_hours")
add_subdirectory("${COMAPS_ROOT}/3party/pugixml" "${CMAKE_BINARY_DIR}/comaps/3party/pugixml")
add_subdirectory("${COMAPS_ROOT}/3party/monocypher" "${CMAKE_BINARY_DIR}/comaps/3party/monocypher")
add_subdirectory("${COMAPS_ROOT}/3party/open-location-code" "${CMAKE_BINARY_DIR}/comaps/3party/open-location-code")

if(MWMCORE_BUILD_DRAPE_STACK)
  if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    if(NOT EXISTS "${ANGLE_WINDOWSSTORE_ROOT}/Include/EGL/egl.h")
      message(FATAL_ERROR "ANGLE headers were not found at ${ANGLE_WINDOWSSTORE_ROOT}/Include")
    endif()
    if(NOT EXISTS "${ANGLE_WINDOWSSTORE_ROOT}/bin/UAP/${ANGLE_WINDOWSSTORE_PLATFORM}/libEGL.lib")
      message(FATAL_ERROR "ANGLE UWP libraries were not found for ${ANGLE_WINDOWSSTORE_PLATFORM}")
    endif()
  endif()

  find_package(Python3 COMPONENTS Interpreter REQUIRED)

  add_subdirectory("${COMAPS_ROOT}/3party/freetype" "${CMAKE_BINARY_DIR}/comaps/3party/freetype")
  add_subdirectory("${COMAPS_ROOT}/3party/harfbuzz" "${CMAKE_BINARY_DIR}/comaps/3party/harfbuzz")
  add_subdirectory("${COMAPS_ROOT}/3party/stb_image" "${CMAKE_BINARY_DIR}/comaps/3party/stb_image")
  add_subdirectory("${COMAPS_ROOT}/3party/vulkan_wrapper" "${CMAKE_BINARY_DIR}/comaps/3party/vulkan_wrapper")

  add_subdirectory("${COMAPS_ROOT}/libs/drape" "${CMAKE_BINARY_DIR}/comaps/drape")
  if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    target_include_directories(drape PUBLIC "${ANGLE_WINDOWSSTORE_ROOT}/Include")
    target_link_directories(drape PUBLIC "${ANGLE_WINDOWSSTORE_ROOT}/bin/UAP/${ANGLE_WINDOWSSTORE_PLATFORM}")
    target_link_libraries(drape PUBLIC libEGL.lib libGLESv2.lib)
  endif()
else()
  add_library(drape INTERFACE)
endif()
add_library(editor INTERFACE)
target_link_libraries(editor INTERFACE pugixml)

add_subdirectory("${COMAPS_ROOT}/libs/i18n" "${CMAKE_BINARY_DIR}/comaps/i18n")
target_include_directories(i18n PUBLIC
  "${COMAPS_ROOT}/3party/icu/icu/icu4c/source/common"
  "${COMAPS_ROOT}/3party/icu/icu/icu4c/source/i18n"
)
add_subdirectory("${COMAPS_ROOT}/libs/indexer" "${CMAKE_BINARY_DIR}/comaps/indexer")
add_subdirectory("${COMAPS_ROOT}/libs/kml" "${CMAKE_BINARY_DIR}/comaps/kml")
add_subdirectory("${COMAPS_ROOT}/libs/routing_common" "${CMAKE_BINARY_DIR}/comaps/routing_common")
add_subdirectory("${COMAPS_ROOT}/libs/mwm_diff" "${CMAKE_BINARY_DIR}/comaps/mwm_diff")
add_subdirectory("${COMAPS_ROOT}/libs/storage" "${CMAKE_BINARY_DIR}/comaps/storage")
add_subdirectory("${COMAPS_ROOT}/libs/traffic" "${CMAKE_BINARY_DIR}/comaps/traffic")
add_subdirectory("${COMAPS_ROOT}/libs/transit" "${CMAKE_BINARY_DIR}/comaps/transit")
add_subdirectory("${COMAPS_ROOT}/libs/routing" "${CMAKE_BINARY_DIR}/comaps/routing")
add_subdirectory("${COMAPS_ROOT}/libs/ge0" "${CMAKE_BINARY_DIR}/comaps/ge0")
add_subdirectory("${COMAPS_ROOT}/libs/descriptions" "${CMAKE_BINARY_DIR}/comaps/descriptions")
add_subdirectory("${COMAPS_ROOT}/libs/search" "${CMAKE_BINARY_DIR}/comaps/search")
add_subdirectory("${COMAPS_ROOT}/libs/tracking" "${CMAKE_BINARY_DIR}/comaps/tracking")

if(MWMCORE_BUILD_DRAPE_STACK)
  add_subdirectory("${COMAPS_ROOT}/libs/shaders" "${CMAKE_BINARY_DIR}/comaps/shaders")
  add_subdirectory("${COMAPS_ROOT}/libs/drape_frontend" "${CMAKE_BINARY_DIR}/comaps/drape_frontend")
endif()

add_library(mwmcore SHARED
  "${COMAPS_ROOT}/libs/map/everywhere_search_callback.cpp"
  "${COMAPS_ROOT}/libs/map/search_api.cpp"
  "${COMAPS_ROOT}/libs/map/viewport_search_callback.cpp"
  src/mwmcore_api.cpp
  src/mwmcore_context.cpp
  src/mwmcore_download.cpp
  src/mwmcore_editor_stubs.cpp
)
target_compile_features(mwmcore PUBLIC cxx_std_23)
target_compile_definitions(mwmcore PRIVATE MWMCORE_EXPORTS)
target_include_directories(mwmcore PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${COMAPS_ROOT}/libs"
)
target_link_libraries(mwmcore PRIVATE descriptions search tracking routing storage mwmcore_platform)
add_library(MwmCore::mwmcore ALIAS mwmcore)

if(MWMCORE_BUILD_RENDERER)
  add_library(mwmrender SHARED
    include/mwmrender/mwmrender.h
    src/mwmrender_api.cpp
    src/mwmcore_editor_stubs.cpp
    src/mwmrender_uwp_egl_context.cpp
    src/mwmrender_uwp_egl_context.hpp
  )
  target_compile_features(mwmrender PUBLIC cxx_std_23)
  target_compile_definitions(mwmrender PRIVATE MWMRENDER_EXPORTS)
  target_include_directories(mwmrender PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${COMAPS_ROOT}/libs"
  )
  if(MWMCORE_BUILD_DRAPE_STACK)
    target_link_libraries(mwmrender PRIVATE drape_frontend editor mwmcore_platform)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    target_link_libraries(mwmrender PRIVATE windowsapp d3d11 dxgi libEGL.lib libGLESv2.lib)
    target_link_options(mwmrender PRIVATE /FORCE:MULTIPLE)
  endif()
  add_library(MwmCore::mwmrender ALIAS mwmrender)
endif()

if(MWMCORE_BUILD_TOOLS)
  add_executable(mwmcore_inspect src/mwmcore_inspect.cpp)
  target_link_libraries(mwmcore_inspect PRIVATE mwmcore_coding)

  add_executable(mwmcore_features src/mwmcore_features.cpp)
  target_link_libraries(mwmcore_features PRIVATE indexer mwmcore_platform)

  add_executable(mwmcore_routing_probe src/mwmcore_routing_probe.cpp)
  target_link_libraries(mwmcore_routing_probe PRIVATE routing mwmcore_platform)

  add_executable(mwmcore_api_probe src/mwmcore_api_probe.cpp)
  target_link_libraries(mwmcore_api_probe PRIVATE mwmcore)
endif()
