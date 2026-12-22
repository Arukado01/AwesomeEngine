# Sondas de rendimiento del motor, solo en Windows.
if(NOT WIN32)
    message(STATUS "AE_PERFORMANCE_PROBES: the probes count what Windows keeps for the process; nothing to build here")
    return()
endif()

# Sonda del compositor de personajes con OpenGL.
add_executable(ae_composition_probe CompositionProbe.cpp ../Core/ProjectRegistryStub.cpp)
target_link_libraries(ae_composition_probe PRIVATE awesome_engine opengl32 psapi)
target_compile_features(ae_composition_probe PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(ae_composition_probe PRIVATE /W4)
else()
    target_compile_options(ae_composition_probe PRIVATE -Wall -Wextra)
endif()
set_target_properties(ae_composition_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/probes")
