#pragma once

#include "ProjectGenerator/Resolver.h"

#include <filesystem>
#include <string>
#include <vector>

namespace AeProject {
  struct Catalog;
}

namespace AeEditor {
  // Estado de una raíz en el gestor (Docs 12 §8). Se calcula al mirarla; no se guarda.
  enum class RootState {
    Ready, // descriptores válidos y compilada contra este motor
    NotBuilt, // válida, pero sin directorio binario o sin ejecutable
    OtherEngine, // su caché de CMake apunta a otro motor
    Errors, // algún descriptor no es válido: no se abre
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
    std::string diagnostic; // primer problema con archivo y campo, o la causa del estado
    int problems = 0; // cuántos problemas encontró la validación
    std::filesystem::path binaryDir; // <raíz>/Build
    std::filesystem::path executable; // ejecutable del juego dentro de binaryDir; vacío si no se sabe
    std::filesystem::path engineInCache; // AE_ENGINE_DIR de la caché de CMake; vacío si no está
  };

  std::filesystem::path BinaryDir(const std::filesystem::path &root); // <raíz>/Build, la carpeta de la guía de ae-project

  // Mira una raíz sin escribir nada: valida sus descriptores como validate --all y lee su caché de CMake, si existe.
  RootReport InspectRoot(const AeProject::Catalog &catalog, const AeProject::Options &options, const std::filesystem::path &root,
                         const std::filesystem::path &engine);

  bool CanOpen(RootState state); // lista para abrir o sin compilar: la vista de archivos no necesita el juego compilado
} // namespace AeEditor
