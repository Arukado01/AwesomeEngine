#pragma once

#include "ProjectGenerator/Publisher.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// Retira y devuelve juegos bajo bloqueo y con diario.
namespace AeProject {
  // Juego retirado en la papelera de la raíz.
  struct TrashEntry {
    std::string id; // juego retirado
    std::string name; // su carpeta <ID>-<marca UTC> en .ae-trash
    std::vector<std::string> files; // rutas relativas del descriptor y sus fuentes
    bool interrupted = false; // una retirada o una restauración de esta carpeta se cortó
  };

  // Lo que movería remove, sin escribir nada.
  struct RemovePlan {
    std::string id;
    std::vector<std::string> files; // en orden de movimiento, el descriptor primero
    std::string trash; // carpeta de .ae-trash que recibiría los archivos
    bool recovering = false; // retirada interrumpida, se completan los que falten
  };

  std::filesystem::path TrashFolder(const std::filesystem::path &root); // <raíz>/Games/Projects/.ae-trash

  // Lo que se retiraría, sin los assets compartidos.
  RemovePlan PlanRemove(const std::filesystem::path &root, std::string_view id);
  PublishReport Remove(const std::filesystem::path &root, std::string_view id, const StepHook &hook = {},
                       std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);

  std::vector<TrashEntry> ListTrash(const std::filesystem::path &root); // de la retirada más reciente a la más antigua

  // Restaura un juego retirado sin sustituir ningún archivo.
  PublishReport Restore(const std::filesystem::path &root, std::string_view id, std::string_view name = {}, const StepHook &hook = {},
                        std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);
} // namespace AeProject
