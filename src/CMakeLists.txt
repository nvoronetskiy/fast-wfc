# -----------------------------------------------------------------------------
# fastwfc - static library (all .hpp + .cpp in src/fastwfc/)
# -----------------------------------------------------------------------------

file(GLOB_RECURSE FASTWFC_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/fastwfc/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/fastwfc/*.hpp")

add_library(fastwfc STATIC ${FASTWFC_SOURCES})

source_group(TREE ${CMAKE_SOURCE_DIR} PREFIX "" FILES ${FASTWFC_SOURCES})

target_include_directories(fastwfc
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/fastwfc)

set_target_properties(fastwfc PROPERTIES OUTPUT_NAME fastwfc)

# Install
install(TARGETS fastwfc EXPORT FastWFCConfig
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

install(DIRECTORY fastwfc/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/fastwfc FILES_MATCHING PATTERN "*.hpp")
