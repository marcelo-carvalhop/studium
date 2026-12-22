cmake_minimum_required(VERSION 3.16)
project(studium VERSION 0.6.0 LANGUAGES CXX)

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

install(TARGETS studium RUNTIME DESTINATION bin)

if(STUDIUM_TESTS AND EXISTS ${CMAKE_SOURCE_DIR}/tests/CMakeLists.txt)
  enable_testing()
  add_subdirectory(tests)
endif()
