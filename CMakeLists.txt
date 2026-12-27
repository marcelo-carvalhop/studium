cmake_minimum_required(VERSION 3.16)
project(studium VERSION 1.4.0 LANGUAGES CXX)
set(STUDIUM_VERSION_SUFFIX "")
set(STUDIUM_RELEASE "${PROJECT_VERSION}${STUDIUM_VERSION_SUFFIX}")
include(GNUInstallDirs)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Keep the measured Release optimisation, without replacing custom toolchain flags.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND CMAKE_CXX_FLAGS_RELEASE STREQUAL "-O3 -DNDEBUG")
  set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG" CACHE STRING "Flags for Release builds" FORCE)
endif()
option(STUDIUM_STRIP_RELEASE "Remove non-runtime symbols from the standalone Release executable" ON)
option(STUDIUM_SANITIZE "Instrument code and tests with ASan/UBSan (GCC or Clang)" OFF)
if(NOT CMAKE_CXX_COMPILER_LAUNCHER)
  find_program(STUDIUM_CCACHE ccache)
  if(STUDIUM_CCACHE)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${STUDIUM_CCACHE}")
  endif()
endif()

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
target_compile_definitions(studium_core PUBLIC STUDIUM_VERSION="${STUDIUM_RELEASE}")
target_compile_options(studium_core PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
if(STUDIUM_USE_LTO)
  target_compile_options(studium_core PRIVATE $<IF:$<CXX_COMPILER_ID:GNU>,-flto=auto,-flto> -ffat-lto-objects)
endif()
target_link_libraries(studium_core PUBLIC Threads::Threads)
if(STUDIUM_SANITIZE)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" OR STUDIUM_STATIC_RUNTIME)
    message(FATAL_ERROR "STUDIUM_SANITIZE requires GCC/Clang and STUDIUM_STATIC_RUNTIME=OFF")
  endif()
  target_compile_options(studium_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  target_link_options(studium_core INTERFACE -fsanitize=address,undefined)
endif()

add_executable(studium src/main.cpp)
target_link_libraries(studium PRIVATE studium_core)
if(STUDIUM_STRIP_RELEASE AND NOT STUDIUM_SANITIZE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_link_options(studium PRIVATE $<$<CONFIG:Release>:-s>)
endif()

if(NOT APPLE)
  target_link_options(studium PRIVATE -Wl,--gc-sections)
  if(STUDIUM_STATIC_RUNTIME)
    target_link_options(studium PRIVATE -static-libstdc++ -static-libgcc)
  endif()
endif()

if(STUDIUM_USE_LTO)
  target_link_options(studium PRIVATE $<IF:$<CXX_COMPILER_ID:GNU>,-flto=auto,-flto>)
endif()

install(TARGETS studium RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES man/studium.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES man/pt_BR/studium.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/pt_BR/man1)
install(FILES shell/studium.bash DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions RENAME studium)
install(FILES shell/studium.zsh DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/vendor-completions RENAME _studium)
install(FILES shell/studium.fish DESTINATION ${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d)
install(FILES data/io.github.marcelo_carvalhop.Studium.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/io.github.marcelo_carvalhop.Studium.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/studium.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
  RENAME io.github.marcelo_carvalhop.Studium.metainfo.xml)
install(FILES debian/copyright README.md CHANGELOG.md CONTRIBUTING.md CODE_OF_CONDUCT.md SECURITY.md ROADMAP.md CITATION.cff
  DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/studium COMPONENT Runtime)
# The reports of past reviews (docs/historico) stay in the repository: what is installed is what describes the program.
install(DIRECTORY docs/ DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/studium/docs
  FILES_MATCHING PATTERN "*.md" PATTERN "*.svg" PATTERN "historico" EXCLUDE)
# `cmake --build build --target uninstall` removes what `cmake --install` wrote (install.sh --remover does the same for
# the script install, and the package manager for the .deb).
if(NOT TARGET uninstall)
  add_custom_target(uninstall
    COMMAND ${CMAKE_COMMAND} -DMANIFEST=${CMAKE_BINARY_DIR}/install_manifest.txt -P ${CMAKE_SOURCE_DIR}/cmake/desinstala.cmake
    COMMENT "Removendo o que cmake --install gravou")
endif()
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME studium)
string(REPLACE "-rc." "~rc" STUDIUM_DEBIAN_VERSION "${STUDIUM_RELEASE}")
set(CPACK_PACKAGE_VERSION "${STUDIUM_DEBIAN_VERSION}")
set(CPACK_PACKAGE_CONTACT "Marcelo Carvalho <marcelocarvalho.p@gmail.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/marcelo-carvalhop/studium")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Local academic research workspace for the terminal")
set(CPACK_DEBIAN_PACKAGE_SECTION education)
set(CPACK_DEBIAN_PACKAGE_RELEASE 1)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "git")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "bubblewrap, pandoc, openssh-client, poppler-utils, curl, xdg-utils")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "age, emacs, vim, neovim, latexmk, texlive-latex-extra, librsvg2-bin, python3, jupyter-nbconvert")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
include(CPack)

if(STUDIUM_FUZZ AND EXISTS ${CMAKE_SOURCE_DIR}/tests/fuzz/CMakeLists.txt)
  add_subdirectory(tests/fuzz)
endif()

if(STUDIUM_TESTS AND EXISTS ${CMAKE_SOURCE_DIR}/tests/CMakeLists.txt)
  enable_testing()
  add_subdirectory(tests)
endif()
