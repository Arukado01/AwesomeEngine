#pragma once

#include <string>
#include <vector>

// Con qué se compiló este editor.
namespace AeEditor::BuildInfo {
  const char *EngineCommit(); // commit del motor, con «+» si había cambios
  const char *Configuration(); // Debug, Release...
  std::vector<std::string> Libraries(); // bibliotecas enlazadas con la versión que declaran sus cabeceras
  std::string EngineDirectory(); // carpeta del motor que compiló el editor
  std::string CatalogDirectory(); // catálogo y plantillas del generador
  std::vector<std::string> BuildOptions(); // opciones de CMake de este build, como "AE_ENABLE_LAN=OFF"
} // namespace AeEditor::BuildInfo
