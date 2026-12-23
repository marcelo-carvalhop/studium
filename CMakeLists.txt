cmake_minimum_required(VERSION 3.16)
project(studium VERSION 0.12.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

option(STUDIUM_STATIC_RUNTIME "Embute a biblioteca padrao de C++ no executavel" ON)
option(STUDIUM_TESTS "Compila os testes" ON)
option(STUDIUM_FUZZ "Compila os alvos de fuzzing (clang, libFuzzer): tools/fuzz.sh" OFF)
# Link-time optimization: a little faster code, a much slower build. The installer (tools/build.sh) uses it for the
# executable people run; here it is off unless asked, so that the tests build quickly.
option(STUDIUM_LTO "Otimizacao no link (compila mais devagar)" OFF)

# Link-time optimization for the executable only. The library keeps ordinary code too (fat objects),
# so the tests link as usual and quickly.
set(STUDIUM_USE_LTO OFF)
if(STUDIUM_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release" AND CMAKE_CXX_COMPILER_AR
   AND (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 17)))
  include(CheckIPOSupported)
  check_ipo_supported(RESULT STUDIUM_IPO_OK LANGUAGES CXX)
  if(STUDIUM_IPO_OK)
    set(STUDIUM_USE_LTO ON)
    set(CMAKE_AR ${CMAKE_CXX_COMPILER_AR})
    set(CMAKE_RANLIB ${CMAKE_CXX_COMPILER_RANLIB})
  endif()
endif()

find_package(Threads REQUIRED)

# Templates, editor integrations and shell completion live inside the executable.
file(GLOB_RECURSE STUDIUM_ASSETS CONFIGURE_DEPENDS
     ${CMAKE_SOURCE_DIR}/templates/* ${CMAKE_SOURCE_DIR}/editors/* ${CMAKE_SOURCE_DIR}/shell/*)
set(STUDIUM_GENERATED ${CMAKE_BINARY_DIR}/generated)
add_custom_command(
  OUTPUT ${STUDIUM_GENERATED}/embedded.cpp ${STUDIUM_GENERATED}/embedded.hpp
  COMMAND sh ${CMAKE_SOURCE_DIR}/tools/embed.sh ${CMAKE_SOURCE_DIR} ${STUDIUM_GENERATED}
  DEPENDS ${STUDIUM_ASSETS} ${CMAKE_SOURCE_DIR}/tools/embed.sh
  COMMENT "Embutindo modelos e integracoes" VERBATIM)

file(GLOB_RECURSE STUDIUM_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(FILTER STUDIUM_SOURCES EXCLUDE REGEX "main\\.cpp$")

add_library(studium_core STATIC ${STUDIUM_SOURCES} ${STUDIUM_GENERATED}/embedded.cpp)
target_include_directories(studium_core PUBLIC ${CMAKE_SOURCE_DIR}/src ${STUDIUM_GENERATED})
target_compile_definitions(studium_core PUBLIC STUDIUM_VERSION="${PROJECT_VERSION}")
target_compile_options(studium_core PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
if(STUDIUM_USE_LTO)
  target_compile_options(studium_core PRIVATE $<IF:$<CXX_COMPILER_ID:GNU>,-flto=auto,-flto> -ffat-lto-objects)
endif()
target_link_libraries(studium_core PUBLIC Threads::Threads)

add_executable(studium src/main.cpp)
target_link_libraries(studium PRIVATE studium_core)
target_link_options(studium PRIVATE $<$<CONFIG:Release>:-s>)
if(NOT APPLE)
  target_link_options(studium PRIVATE -Wl,--gc-sections)
  if(STUDIUM_STATIC_RUNTIME)
    target_link_options(studium PRIVATE -static-libstdc++ -static-libgcc)
  endif()
endif()

if(STUDIUM_USE_LTO)
  target_link_options(studium PRIVATE $<IF:$<CXX_COMPILER_ID:GNU>,-flto=auto,-flto>)
endif()

install(TARGETS studium RUNTIME DESTINATION bin)

if(STUDIUM_FUZZ AND EXISTS ${CMAKE_SOURCE_DIR}/tests/fuzz/CMakeLists.txt)
  add_subdirectory(tests/fuzz)
endif()

if(STUDIUM_TESTS AND EXISTS ${CMAKE_SOURCE_DIR}/tests/CMakeLists.txt)
  enable_testing()
  add_subdirectory(tests)
endif()
