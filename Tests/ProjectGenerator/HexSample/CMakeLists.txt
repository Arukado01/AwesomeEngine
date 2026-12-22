# Muestra de tactical-hex@1 compilada como un proyecto.
set(ID HexSample)
set(PROJECT ae_hex_sample)
set(TEMPLATE "hex-demo@1")
set(plate "${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator/Templates/${TEMPLATE}")
set(root "${CMAKE_CURRENT_BINARY_DIR}/Root")

# Sustituye los marcadores como el generador.
configure_file("${plate}/Config.h.in" "${root}/Games/Include/Config/${ID}Config.h" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Types.h.in" "${root}/Games/Include/Types/${ID}Types.h" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Scene.h.in" "${root}/Games/Include/${ID}.h" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Scene.cpp.in" "${root}/Games/Source/${ID}.cpp" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Config.json.in" "${root}/Content/Config.json" @ONLY NEWLINE_STYLE LF)
# Descriptor igual al que escribe ae-project create.
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${ID}.json" "${root}/Games/Projects/${ID}.json" COPYONLY)
# Content del autor con una apariencia y archivos del jugador.
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Slots/character-hexsample-guardia.json" "${root}/Content/Slots/character-hexsample-guardia.json" COPYONLY)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Slots/hexsample.json" "${root}/Content/Slots/hexsample.json" COPYONLY)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Save.fixture.json" "${root}/Content/Save.json" COPYONLY) # con otro nombre: el repositorio ignora los Save.json

ae_add_project(ae_hex_sample ROOT "${root}")
ae_add_project_test(tools.project_hex_sample PROJECT ae_hex_sample SOURCES HexSampleTests.cpp LABELS "tools;integration;graphics")
# Las etiquetas entre comillas deben ser tres.
get_test_property(tools.project_hex_sample LABELS labels)
list(LENGTH labels count)
if(NOT count EQUAL 3)
  message(FATAL_ERROR "ae_add_project_test: LABELS \"tools;integration;graphics\" gave ${count} label(s): ${labels}")
endif()
target_compile_definitions(tools_project_hex_sample PRIVATE AE_TEST_HEX_ROOT="${root}")
set_tests_properties(tools.project_hex_sample PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
