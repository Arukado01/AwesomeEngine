# Muestra del perfil tactical-stealth@1 (7A.1): la plantilla stealth-demo@1, rellenada como lo hace ae-project.
# Se compila con el build del motor y se prueba como un proyecto, con su registro, sus capacidades y su Content/.
set(ID StealthSample)
set(PROJECT ae_stealth_sample)
set(TEMPLATE "stealth-demo@1")
set(plate "${PROJECT_SOURCE_DIR}/Tools/ProjectGenerator/Templates/${TEMPLATE}")
set(root "${CMAKE_CURRENT_BINARY_DIR}/Root")

# Los mismos marcadores que sustituye el generador (@ID@, @PROJECT@ y @TEMPLATE@), en las rutas que el ID fija.
configure_file("${plate}/Config.h.in" "${root}/Games/Include/Config/${ID}Config.h" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Types.h.in" "${root}/Games/Include/Types/${ID}Types.h" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Scene.h.in" "${root}/Games/Include/${ID}.h" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Scene.cpp.in" "${root}/Games/Source/${ID}.cpp" @ONLY NEWLINE_STYLE LF)
configure_file("${plate}/Config.json.in" "${root}/Content/Config.json" @ONLY NEWLINE_STYLE LF)
# El descriptor es el que escribe «ae-project create»: tools.project_cli lo compara byte a byte con el de esta carpeta.
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${ID}.json" "${root}/Games/Projects/${ID}.json" COPYONLY)

ae_add_project(ae_stealth_sample ROOT "${root}")
ae_add_project_test(tools.project_stealth_sample PROJECT ae_stealth_sample SOURCES StealthSampleTests.cpp LABELS tools integration graphics)
set_tests_properties(tools.project_stealth_sample PROPERTIES RUN_SERIAL TRUE TIMEOUT 300)
