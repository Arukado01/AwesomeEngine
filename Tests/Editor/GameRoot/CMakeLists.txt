# Raíz de prueba de la vista de juego del editor (4C.7): un juego mínimo que se compila con el build del motor.
# Con el editor activado también da ae_game_root_editor, el editor de esta raíz, con un panel propio del proyecto (R31).
ae_add_project(ae_game_root
  EDITOR_SOURCES Editor/ProbePanel.cpp
  EDITOR_REGISTER RegisterProbePanels
)
