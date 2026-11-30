#pragma once

#include <string>
#include <vector>

// Con qué se compiló este editor: lo muestran la barra de estado y «Acerca de», y lo necesitará el gestor de proyectos.
namespace AeEditor::BuildInfo {
  const char *EngineCommit(); // commit del motor leído al configurar, con «+» si había cambios sin confirmar; "unknown" sin git
  const char *Configuration(); // Debug, Release...
  std::vector<std::string> Libraries(); // bibliotecas enlazadas con la versión que declaran sus cabeceras
  std::string EngineDirectory(); // checkout del motor que compiló este editor, en UTF-8: el AE_ENGINE_DIR de las raíces
  std::string CatalogDirectory(); // Tools/ProjectGenerator de ese motor: catálogo y plantillas del generador
  std::vector<std::string> BuildOptions(); // opciones de CMake de este build, como "AE_ENABLE_LAN=OFF"
} // namespace AeEditor::BuildInfo
