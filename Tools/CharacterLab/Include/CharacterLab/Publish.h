#pragma once

#include "CharacterLab/ImportSheet.h"

#include "ProjectGenerator/Descriptor.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  struct Catalog;
}

// Publicar la pieza de la mesa (Docs 04 §6.3, 5B.4): una versión nueva e inmutable del catálogo del proyecto, validada entera por el
// Character System, y el descriptor del juego apuntando a ella con el protocolo de escritores de 05 §6.
namespace AeCharacterLab {
  inline constexpr int MAX_ATLAS_SIDE = 8192; // como una página del Character System
  inline constexpr int MAX_SKIPPED_VERSIONS = 64; // versiones ocupadas que se saltan antes de rendirse

  // Lo que se va a publicar, ya preparado: se muestra antes de confirmar y Publish lo escribe tal cual.
  struct PublishPlan {
    std::string project; // ID del juego cuyo descriptor cambia
    std::string descriptorSha256; // huella de todos sus bytes al preparar: si cambian antes de terminar, es un conflicto
    AeProject::CharacterCatalogRef from; // la versión de partida, a la que apunta el descriptor
    AeProject::CharacterCatalogRef to; // la nueva: la misma MAJOR, una MINOR mayor y PATCH 0
    std::string owner; // carpeta del catálogo en Characters/ y en Textures/
    std::string part; // partId
    std::string page; // pageId del atlas de la pieza
    std::string texture; // clave de la página, relativa a Content/Textures/
    int width = 0; // tamaño del atlas
    int height = 0;
    std::string pageSha256;
    std::size_t regions = 0; // regiones de la pieza
    std::size_t blocks = 0; // dibujos distintos en el atlas: dos regiones iguales comparten el suyo
    std::vector<std::string> skipped; // versiones que ya están en Content/ con otro contenido: no se tocan
    bool resumed = false; // la versión ya está en Content/ con estos mismos bytes, de un intento anterior: se aprovecha
    std::string pageBytes; // PNG del atlas
    std::string partBytes; // registro de la pieza con los rectángulos del atlas
    std::string manifestBytes; // manifiesto de la versión nueva
    std::string migrationBytes; // paso identidad desde la versión de partida: las apariencias guardadas se pueden migrar
    std::vector<std::string> copied; // archivos de la versión de partida que pasan a la nueva, relativos a Content/, ya en la nueva
    std::vector<std::string> created; // los nuevos, relativos a Content/
  };

  std::string NextVersion(std::string_view version, int step = 1); // "1.0.0" da "1.1.0"; vacía si no es una versión exacta
  std::filesystem::path PublishFolder(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/publish

  // Prepara la publicación sin escribir nada: toma la huella del descriptor, que tiene que apuntar a from, y elige la primera versión
  // libre o ya instalada con los mismos bytes. Vacío y un problema por causa si no se puede.
  std::optional<PublishPlan> PlanPublish(const std::filesystem::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                         const ImportSheet &sheet, std::vector<std::string> &problems);

  struct PublishResult {
    bool ok = false;
    bool installed = false; // la versión nueva está en Content/, aunque el descriptor no haya cambiado
    bool retry = false; // conflicto: otro escritor cambió algo; se vuelve a preparar contra lo actual y se repite
    std::string message; // por qué no se publicó; vacío si salió bien
  };

  // Pasos de Publish, para que las pruebas simulen una interrupción o un escritor concurrente.
  enum class PublishStep { Staged, Installed, Prepared };
  using PublishHook = std::function<void(PublishStep)>;

  // Escribe y valida la versión fuera de Content/; la instala bajo el bloqueo de autoría sin pisar nada distinto; la relee con el
  // Character System y cambia solo characterCatalog en el descriptor, si nadie lo tocó desde el plan (04 §6.3 y 05 §6).
  PublishResult Publish(const std::filesystem::path &root, const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});
} // namespace AeCharacterLab
