#pragma once

#include <string>
#include <vector>

// Con qué se compiló este editor: lo muestran la barra de estado y «Acerca de», y lo necesitará el gestor de proyectos.
namespace AeEditor::BuildInfo {
  const char *EngineCommit(); // commit del motor leído al configurar, con «+» si había cambios sin confirmar; "unknown" sin git
  const char *Configuration(); // Debug, Release...
  std::vector<std::string> Libraries(); // bibliotecas enlazadas con la versión que declaran sus cabeceras
} // namespace AeEditor::BuildInfo
