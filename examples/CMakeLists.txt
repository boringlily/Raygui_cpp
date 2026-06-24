# examples/CMakeLists.txt — each example is a standalone executable that links
# only FlexGui::FlexGui (raylib stays hidden behind the library).
function(rgf_add_example name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE FlexGui::FlexGui)
endfunction()

rgf_add_example(01_basic          01_basic/main.cpp)
rgf_add_example(02_hardware_panel 02_hardware_panel/main.cpp)
