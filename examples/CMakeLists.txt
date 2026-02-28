add_executable(wfc_demo wfc_demo.cpp)
target_link_libraries(wfc_demo PRIVATE fastwfc_helpers)

add_executable(wfc_debug wfc_debug.cpp)
target_link_libraries(wfc_debug PRIVATE fastwfc_helpers)

add_executable(wfc_synthetic wfc_synthetic.cpp)
target_link_libraries(wfc_synthetic PRIVATE fastwfc_helpers)
