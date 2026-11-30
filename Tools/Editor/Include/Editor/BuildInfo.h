#pragma once

#include <string>
#include <vector>

// Con qué se compiló este editor.
namespace AeEditor::BuildInfo {
  const char *EngineCommit(); // commit del motor, con «+» si había cambios
  const char *Configuration(); // Debug, Release...
  std::vector<std::string> Libraries(); // bibliotecas enlazadas con la versión que declaran sus cabeceras
} // namespace AeEditor::BuildInfo
