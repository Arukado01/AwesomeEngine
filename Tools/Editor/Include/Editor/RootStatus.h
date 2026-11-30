#pragma once

#include "ProjectGenerator/Resolver.h"

#include <filesystem>
#include <string>
#include <vector>

namespace AeProject {
  struct Catalog;
}

namespace AeEditor {
  // Estado de una raíz, calculado al mirarla.
  enum class RootState {
    Ready, // descriptores válidos y compilada contra este motor
    NotBuilt, // válida, pero sin directorio binario o sin ejecutable
    OtherEngine, // su caché de CMake apunta a otro motor
    Errors, // algún descriptor inválido, no se abre
    Missing, // la carpeta ya no existe
  };

  struct RootGame {
    std::string id; // ID del juego
    std::string title; // botón del menú, en UTF-8
    bool visible = true; // tiene botón en el menú
  };

  struct RootReport {
    RootState state = RootState::Missing;
    std::vector<RootGame> games; // en orden de ID, como los registra el motor
    std::string diagnostic; // primer problema con archivo y campo, o la causa
    int problems = 0; // cuántos problemas encontró la validación
    std::filesystem::path binaryDir; // <raíz>/Build
    std::filesystem::path executable; // ejecutable en binaryDir, vacío si no se sabe
    std::filesystem::path engineInCache; // AE_ENGINE_DIR de la caché, vacío si no está
  };

  std::filesystem::path BinaryDir(const std::filesystem::path &root); // <raíz>/Build, la carpeta de la guía de ae-project

  // Valida una raíz y lee su caché sin escribir nada.
  RootReport InspectRoot(const AeProject::Catalog &catalog, const AeProject::Options &options, const std::filesystem::path &root,
                         const std::filesystem::path &engine);

  bool CanOpen(RootState state); // lista o sin compilar, los archivos no piden compilar
} // namespace AeEditor
