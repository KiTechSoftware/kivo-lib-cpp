cmake_minimum_required(VERSION 3.20)
project(kivo_cpp VERSION 0.1.0 LANGUAGES C CXX)
add_library(kivo_cpp
  src/core.cpp src/lex.cpp src/parse.cpp src/resolve.cpp src/write.cpp
  src/format.cpp src/schema.cpp src/pattern.cpp src/validate.cpp
  src/associations.cpp src/jsonschema.cpp src/kivo.cpp vendor/yyjson/yyjson.c)
target_compile_features(kivo_cpp PUBLIC cxx_std_17)
target_include_directories(kivo_cpp PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>" "$<INSTALL_INTERFACE:include>"
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/vendor/yyjson")
if(BUILD_SHARED_LIBS)
  target_compile_definitions(kivo_cpp PUBLIC KIVO_SHARED PRIVATE KIVO_BUILDING)
endif()
include(CTest)
if(BUILD_TESTING)
  add_executable(kivo_cpp_test tests/basic.cpp)
  target_link_libraries(kivo_cpp_test PRIVATE kivo_cpp)
  add_test(NAME kivo_cpp_basic COMMAND kivo_cpp_test)
endif()

include(GNUInstallDirs)
install(TARGETS kivo_cpp EXPORT KivoTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT KivoTargets NAMESPACE kivo:: FILE KivoTargets.cmake
  DESTINATION share/kivo-cpp)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/kivo-cpp-config.cmake"
  DESTINATION share/kivo-cpp)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/kivo-cpp-config-version.cmake"
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/kivo-cpp-config-version.cmake"
  DESTINATION share/kivo-cpp)
