# Guion y herramienta de los maniquíes de prueba.
add_library(awesome_engine_mannequins STATIC
    Source/Mannequins.cpp
)
add_library(AwesomeEngine::Mannequins ALIAS awesome_engine_mannequins)
target_include_directories(awesome_engine_mannequins PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Include)
target_compile_features(awesome_engine_mannequins PUBLIC cxx_std_20)
target_link_libraries(awesome_engine_mannequins PUBLIC awesome_engine_characterlab_core)

add_executable(ae-mannequins Source/Main.cpp)
target_link_libraries(ae-mannequins PRIVATE awesome_engine_mannequins)
if(WIN32)
  target_link_libraries(ae-mannequins PRIVATE shell32) # CommandLineToArgvW: argumentos en UTF-8
endif()
# Catálogo de ae-project para crear la raíz.
target_compile_definitions(ae-mannequins PRIVATE AE_MANNEQUINS_CATALOG_DIR="${AE_ENGINE_SOURCE_DIR}/Tools/ProjectGenerator")

foreach(target awesome_engine_mannequins ae-mannequins)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()
