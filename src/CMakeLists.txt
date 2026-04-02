option(SIM "Build for simulation" OFF)
add_teensy_executable("pid-boost" main.cpp)
target_link_libraries("pid-boost" ADC)

if(SIM)
    target_compile_definitions("pid-boost" PRIVATE SIM)
endif()