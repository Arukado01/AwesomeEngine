# CharacterLab, autoría de personajes dentro del editor.

# Núcleo de CharacterLab sin ventana.
add_library(awesome_engine_characterlab_core STATIC
    Source/Appearance.cpp
    Source/Base64.cpp
    Source/Bitmap.cpp
    Source/Candidate.cpp
    Source/CatalogCopy.cpp
    Source/ClipTemplate.cpp
    Source/DrawingDocument.cpp
    Source/DrawingFile.cpp
    Source/ImportFile.cpp
    Source/ImportSheet.cpp
    Source/Inspection.cpp
    Source/LayerStack.cpp
    Source/Library.cpp
    Source/Painter.cpp
    Source/Palette.cpp
    Source/PartCard.cpp
    Source/Publish.cpp
    Source/Raster.cpp
    Source/Review.cpp
    Source/RigDocument.cpp
    Source/RigFile.cpp
    Source/RigParts.cpp
    Source/SavedAppearance.cpp
    Source/Selection.cpp
    Source/Workbench.cpp
)
add_library(AwesomeEngine::CharacterLabCore ALIAS awesome_engine_characterlab_core)
target_include_directories(awesome_engine_characterlab_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Include)
target_compile_features(awesome_engine_characterlab_core PUBLIC cxx_std_20)
# Usa el motor y el núcleo del generador.
target_link_libraries(awesome_engine_characterlab_core PUBLIC awesome_engine ae_project_core)

# Paneles del espacio «Personajes».
add_library(awesome_engine_characterlab STATIC
    Source/AppearancePanel.cpp
    Source/CanvasPanel.cpp
    Source/CharactersPanel.cpp
    Source/ColorsPanel.cpp
    Source/ImportPanel.cpp
    Source/LayersPanel.cpp
    Source/LibraryPanel.cpp
    Source/PartPanel.cpp
    Source/PreviewPanel.cpp
    Source/RigPanel.cpp
    Source/RigPieces.cpp
    Source/RigTemplates.cpp
    Source/RigTimeline.cpp
    Source/Workspace.cpp
)
add_library(AwesomeEngine::CharacterLab ALIAS awesome_engine_characterlab)
target_include_directories(awesome_engine_characterlab
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
)
target_compile_features(awesome_engine_characterlab PUBLIC cxx_std_20)
target_link_libraries(awesome_engine_characterlab PUBLIC awesome_engine_characterlab_core awesome_engine_editor)

foreach(target awesome_engine_characterlab_core awesome_engine_characterlab)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()

# Guion de los maniquíes de prueba.
add_subdirectory(Mannequins)
