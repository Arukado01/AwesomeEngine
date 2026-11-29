#pragma once

#include "ProjectGenerator/Publisher.h"

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace AeProject {
  // Códigos de salida: un script distingue entrada inválida, conflicto (archivos intactos) y fallo del disco.
  constexpr int EXIT_OK = 0;
  constexpr int EXIT_INVALID = 1;
  constexpr int EXIT_CONFLICT = 2;
  constexpr int EXIT_IO = 3;

  // Valores fijados al compilar la herramienta.
  struct CliDefaults {
    std::filesystem::path catalog; // Tools/ProjectGenerator del motor que compiló ae-project
    std::vector<std::string> options; // opciones de CMake del build de la herramienta, como "AE_ENABLE_LAN=OFF"
  };

  // Ejecuta un comando completo; separado de main para probarlo sin lanzar procesos.
  int RunCli(const std::vector<std::string> &arguments, const CliDefaults &defaults, std::ostream &out,
             std::ostream &err, const StepHook &hook = {});
} // namespace AeProject
