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

  // Rutas de las cuatro fuentes según el ID.
  struct SourcePaths {
    std::string config; // Games/Include/Config/<ID>Config.h
    std::string types; // Games/Include/Types/<ID>Types.h
    std::string header; // Games/Include/<ID>.h
    std::string source; // Games/Source/<ID>.cpp
  };

  SourcePaths PathsFor(std::string_view id);
  std::pair<std::string, std::string> PartPaths(std::string_view id, std::string_view part); // cabecera y fuente del par
  std::string DescriptorPath(std::string_view id); // Games/Projects/<ID>.json

  // Papel de un archivo, que fija orden y conflictos.
  enum class FileRole {
    Root, // archivo de raíz nueva, se conserva si existe
    Header, // se publica antes que cualquier fuente
    Source, // .cpp que CMake compilará en cuanto exista el descriptor
    Content, // archivo de Content/ de la plantilla, se respeta si existe
    Descriptor, // marca final de proyecto completo
  };

  struct PlannedFile {
    std::string path; // relativa a la raíz del proyecto, con '/'
    std::string bytes; // contenido exacto que se publicará
    FileRole role; // orden y política de conflicto
  };

  // Plantilla con sus textos normalizados a LF.
  struct Template {
    std::string key; // "scene-basic@1"
    std::string summary; // qué dibuja la muestra
    std::string defaultControls; // ayuda que se usa si el autor no pasa --controls
    std::map<std::string, std::string> texts; // papel -> texto con marcadores @ID@, @PART@, @PROJECT@, @TEMPLATE@
    std::vector<std::pair<std::string, std::string>> content; // ruta bajo Content/ y texto con @ID@, opcional
  };

  // Comprueba que la plantilla de cada perfil está completa.
  void CheckTemplate(const std::filesystem::path &toolRoot, std::string_view key, const std::string &profileFile,
                     std::vector<Problem> &problems);
  Template LoadTemplate(const std::filesystem::path &toolRoot, std::string_view key); // lanza Failure(Invalid)

  // Archivos de un proyecto nuevo en orden de publicación.
  std::vector<PlannedFile> RenderProject(const Template &plate, const Descriptor &descriptor, std::string_view projectName);
  std::vector<PlannedFile> RenderPart(const Template &plate, std::string_view id, std::string_view part); // cabecera y fuente
} // namespace AeProject
