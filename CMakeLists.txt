cmake_minimum_required(VERSION 3.16)

project(elasticpp VERSION 0.1.0 LANGUAGES CXX)

option(ELASTICPP_BUILD_EXAMPLES "Build example programs" ON)
option(BUILD_SHARED_LIBS "Build elasticpp as a shared library" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(CURL REQUIRED)

# nlohmann_json is commonly installed as a CMake package. If not, fall back to
# using the system header (e.g. /usr/include/nlohmann/json.hpp).
find_package(nlohmann_json 3.2.0 QUIET)

add_library(elasticpp
  src/client.cpp
  src/curl_transport.cpp
)

add_library(elasticpp::elasticpp ALIAS elasticpp)

target_include_directories(elasticpp
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(elasticpp
  PUBLIC
    CURL::libcurl
)

if(TARGET nlohmann_json::nlohmann_json)
  target_link_libraries(elasticpp PUBLIC nlohmann_json::nlohmann_json)
else()
  # Fallback for systems where the header is installed but no CMake package exists.
  target_include_directories(elasticpp PUBLIC /usr/include)
endif()

if(MSVC)
  target_compile_options(elasticpp PRIVATE /W4)
else()
  target_compile_options(elasticpp PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ELASTICPP_BUILD_EXAMPLES)
  add_executable(elasticpp_smoke examples/smoke.cpp)
  target_link_libraries(elasticpp_smoke PRIVATE elasticpp::elasticpp)
endif()

include(GNUInstallDirs)

install(TARGETS elasticpp
  EXPORT elasticppTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(EXPORT elasticppTargets
  FILE elasticppTargets.cmake
  NAMESPACE elasticpp::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/elasticpp
)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/elasticppConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/elasticppConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/elasticppConfig.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/elasticpp
)

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/elasticppConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/elasticppConfigVersion.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/elasticpp
)
