#pragma once

// Paneles que un proyecto aporta a su <proyecto>_editor: el contrato es EditorPanel y EditorApp::AddPanel.
namespace AeEditor {
  class EditorApp;

  // La genera ae_add_project en cada editor de raíz, con la función de EDITOR_REGISTER; AwesomeEditor enlaza una vacía.
  void AddProjectPanels(EditorApp &app);
} // namespace AeEditor
