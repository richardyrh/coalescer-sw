cmake_minimum_required (VERSION 3.14)

project (tracedriver LANGUAGES CXX)

add_executable (tracedriver driver.cc SimMemTrace.cc SimMemTraceLogger.cc)
add_executable (tracetester tester.cc SimMemTrace.cc SimMemTraceLogger.cc)
add_executable (vxcheck vxcheck.cc cmdline.cc parser.cc)
add_executable (golden golden.cc cmdline.cc parser.cc)
add_executable (memstat memstat.cc parser.cc)
add_executable (politician politician.cc parser.cc)

target_compile_definitions(tracedriver PRIVATE NO_VPI)
target_compile_definitions(tracetester PRIVATE NO_VPI)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "DEBUG")
endif()

list(APPEND MY_COMPILE_FLAGS -Wall -Wextra -Wno-unused-parameter
  -fno-omit-frame-pointer)
list(APPEND MY_LINK_FLAGS -fno-omit-frame-pointer)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  list(APPEND MY_COMPILE_FLAGS -fcolor-diagnostics)
  list(APPEND MY_LINK_FLAGS -fuse-ld=lld)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU")
  list(APPEND MY_COMPILE_FLAGS -fdiagnostics-color=always)
endif()
list(APPEND MY_COMPILE_FLAGS $<$<CONFIG:DEBUG>:-ggdb>)

# if(UNIX AND NOT APPLE)
#   list(APPEND MY_COMPILE_FLAGS
#     "$<$<CONFIG:DEBUG>:-fsanitize=address,leak,undefined>")
#   list(APPEND MY_LINK_FLAGS
#     "$<$<CONFIG:DEBUG>:-fsanitize=address,leak,undefined>")
# endif()

target_compile_features(tracedriver PUBLIC cxx_std_20)
target_compile_options(tracedriver PRIVATE ${MY_COMPILE_FLAGS})
target_link_options(tracedriver PRIVATE ${MY_LINK_FLAGS})
target_compile_features(tracetester PUBLIC cxx_std_20)
target_compile_options(tracetester PRIVATE ${MY_COMPILE_FLAGS})
target_link_options(tracetester PRIVATE ${MY_LINK_FLAGS})
target_compile_features(vxcheck PUBLIC cxx_std_20)
target_compile_options(vxcheck PRIVATE ${MY_COMPILE_FLAGS})
target_link_options(vxcheck PRIVATE ${MY_LINK_FLAGS})
target_compile_features(golden PUBLIC cxx_std_20)
target_compile_options(golden PRIVATE ${MY_COMPILE_FLAGS})
target_link_options(golden PRIVATE ${MY_LINK_FLAGS})
target_compile_features(memstat PUBLIC cxx_std_20)
target_compile_options(memstat PRIVATE ${MY_COMPILE_FLAGS})
target_link_options(memstat PRIVATE ${MY_LINK_FLAGS})
target_compile_features(politician PUBLIC cxx_std_20)
target_compile_options(politician PRIVATE ${MY_COMPILE_FLAGS})
target_link_options(politician PRIVATE ${MY_LINK_FLAGS})

# fmtlib
target_include_directories(tracetester PRIVATE .)
target_sources(tracetester PRIVATE fmt/format.cc)
target_include_directories(vxcheck PRIVATE . ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_sources(vxcheck PRIVATE fmt/format.cc)
target_include_directories(golden PRIVATE . ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_sources(golden PRIVATE fmt/format.cc)
target_include_directories(memstat PRIVATE . ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_sources(memstat PRIVATE fmt/format.cc)
target_include_directories(politician PRIVATE . ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_sources(politician PRIVATE fmt/format.cc)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(rocket_chip_csrc_dir
  "${CMAKE_CURRENT_SOURCE_DIR}/../../rocket-chip/src/main/resources/csrc")

if (NOT EXISTS ${rocket_chip_csrc_dir})
  message(SEND_ERROR "Cannot find rocket-chip directory. \
          Make sure you are in the right directory under chipyard.")
endif ()

install(FILES "SimMemTrace.cc" "SimMemTraceLogger.cc" "SimMemTrace.h"
  DESTINATION "${rocket_chip_csrc_dir}")
