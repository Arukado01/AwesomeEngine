#pragma once

#include "ProjectGenerator/Publisher.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// Retirar un juego de una raíz y devolverlo (Docs 12 §9 y 05 §5). Bajo el bloqueo de autoría y con diario, como create:
// los archivos del juego se mueven, sin borrarse, a Games/Projects/.ae-trash/<ID>-<marca>/ con sus rutas relativas.
// Un corte se arregla volviendo a ejecutar: remove completa la retirada y restore la deshace.
namespace AeProject {
  // Un juego retirado que sigue en la papelera de la raíz.
  struct TrashEntry {
    std::string id; // juego retirado
    std::string name; // su carpeta dentro de .ae-trash: <ID>-<marca UTC>
    std::vector<std::string> files; // rutas relativas a la raíz, con '/', del descriptor y de sus fuentes
    bool interrupted = false; // una retirada o una restauración de esta carpeta se cortó
  };

  // Lo que movería remove, sin escribir nada: es la lista que el editor enseña antes de confirmar.
  struct RemovePlan {
    std::string id;
    std::vector<std::string> files; // en el orden en que se mueven: primero el descriptor, para que el build deje de compilarlo
    std::string trash; // carpeta de .ae-trash que recibiría los archivos
    bool recovering = false; // hay una retirada interrumpida: se completan los que falten
  };

  std::filesystem::path TrashFolder(const std::filesystem::path &root); // <raíz>/Games/Projects/.ae-trash

  // El descriptor, las cuatro fuentes y todo lo que hay en Games/Include/<ID>/ y Games/Source/<ID>/ (sus pares incluidos).
  // Los assets se quedan: otro juego puede usarlos. Lanza Failure(Invalid) si el juego no existe o tiene un enlace.
  RemovePlan PlanRemove(const std::filesystem::path &root, std::string_view id);
  PublishReport Remove(const std::filesystem::path &root, std::string_view id, const StepHook &hook = {},
                       std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);

  std::vector<TrashEntry> ListTrash(const std::filesystem::path &root); // de la retirada más reciente a la más antigua

  // Devuelve un juego: si su retirada se cortó, la deshace; si no, restaura la carpeta name (vacío: la más reciente de ese
  // ID). Las fuentes vuelven primero y el descriptor al final. Nunca sustituye un archivo que ya esté en la raíz.
  PublishReport Restore(const std::filesystem::path &root, std::string_view id, std::string_view name = {}, const StepHook &hook = {},
                        std::chrono::milliseconds wait = DEFAULT_LOCK_WAIT);
} // namespace AeProject
