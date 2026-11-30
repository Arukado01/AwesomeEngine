#pragma once

#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Resolver.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace AeProject {
  struct Catalog;

  // Un descriptor publicado, ya validado y resuelto.
  struct LoadedProject {
    Descriptor descriptor; // contenido leído
    Resolution resolution; // capacidades resueltas para las opciones del build
    std::string sha256; // huella de todos los bytes del descriptor
  };

  // Instantánea de los descriptores publicados de una raíz, en orden ordinal de ID.
  struct ProjectSet {
    std::vector<LoadedProject> projects; // solo proyectos completos: el descriptor es la marca final
    std::string fingerprint; // huella de catálogo, descriptores y opciones: detecta cambios durante un build
  };

  std::filesystem::path ProjectsFolder(const std::filesystem::path &root); // <raíz>/Games/Projects
  // El bloqueo de autoría de 05 §6, común a todos los escritores de la raíz: create, add-part, remove, restore y el editor.
  std::filesystem::path AuthoringLockPath(const std::filesystem::path &root);
  std::vector<std::filesystem::path> DescriptorFiles(const std::filesystem::path &root); // *.json publicados, ordenados

  // Valida todo lo que validate --all promete: esquema, IDs, colisiones, fuentes, assets, catálogos y resolución.
  // Con replaced, esos descriptores ("Games/Projects/<ID>.json") se leen con sus bytes en lugar de los del disco: así se
  // valida una edición antes de escribirla.
  ProjectSet LoadProjects(const Catalog &catalog, const std::filesystem::path &root, const Options &options,
                          ResolveMode mode, std::vector<Problem> &problems, const std::map<std::string, std::string> &replaced = {});
} // namespace AeProject
