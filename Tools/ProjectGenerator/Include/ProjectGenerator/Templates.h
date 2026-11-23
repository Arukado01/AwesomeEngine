#pragma once

#include "ProjectGenerator/Diagnostics.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace AeProject {
  struct Descriptor;

  // Rutas canónicas que el ID fija para las cuatro fuentes del autor (05 §2).
  struct SourcePaths {
    std::string config; // Games/Include/Config/<ID>Config.h
    std::string types; // Games/Include/Types/<ID>Types.h
    std::string header; // Games/Include/<ID>.h
    std::string source; // Games/Source/<ID>.cpp
  };

  SourcePaths PathsFor(std::string_view id);
  std::pair<std::string, std::string> PartPaths(std::string_view id, std::string_view part); // cabecera y fuente del par
  std::string DescriptorPath(std::string_view id); // Games/Projects/<ID>.json

  // Papel de un archivo en la publicación: decide su orden y si puede entrar en conflicto.
  enum class FileRole {
    Root, // CMakeLists.txt o Content/Config.json de una raíz nueva: si ya existe se conserva
    Header, // se publica antes que cualquier fuente
    Source, // .cpp que CMake compilará en cuanto exista el descriptor
    Content, // archivo de Content/ que trae la plantilla, como el nivel inicial: si ya existe se respeta (05 §4)
    Descriptor, // marca final de proyecto completo
  };

  struct PlannedFile {
    std::string path; // relativa a la raíz del proyecto, con '/'
    std::string bytes; // contenido exacto que se publicará
    FileRole role; // orden y política de conflicto
  };

  // Plantilla de Templates/<nombre>@<versión>/ con sus textos ya normalizados a LF.
  struct Template {
    std::string key; // "scene-basic@1"
    std::string summary; // qué dibuja la muestra
    std::string defaultControls; // ayuda que se usa si el autor no pasa --controls
    std::map<std::string, std::string> texts; // papel -> texto con marcadores @ID@, @PART@, @PROJECT@, @TEMPLATE@
    std::vector<std::pair<std::string, std::string>> content; // ruta bajo Content/ con @ID@ -> texto; opcional, como el nivel inicial
  };

  // Comprueba desde el catálogo que la plantilla de un perfil disponible existe y está completa.
  void CheckTemplate(const std::filesystem::path &toolRoot, std::string_view key, const std::string &profileFile,
                     std::vector<Problem> &problems);
  Template LoadTemplate(const std::filesystem::path &toolRoot, std::string_view key); // lanza Failure(Invalid)

  // Archivos de un proyecto nuevo en orden de publicación: raíz, cabeceras y fuentes (el descriptor va aparte).
  std::vector<PlannedFile> RenderProject(const Template &plate, const Descriptor &descriptor, std::string_view projectName);
  std::vector<PlannedFile> RenderPart(const Template &plate, std::string_view id, std::string_view part); // cabecera y fuente
} // namespace AeProject
