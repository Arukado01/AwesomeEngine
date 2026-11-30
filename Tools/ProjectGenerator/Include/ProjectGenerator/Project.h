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

  // Descriptores publicados de una raíz por orden de ID.
  struct ProjectSet {
    std::vector<LoadedProject> projects; // solo completos, el descriptor es la marca final
    std::string fingerprint; // huella que detecta cambios durante un build
  };

  std::filesystem::path ProjectsFolder(const std::filesystem::path &root); // <raíz>/Games/Projects
  // Bloqueo de autoría común a todos los escritores.
  std::filesystem::path AuthoringLockPath(const std::filesystem::path &root);
  std::vector<std::filesystem::path> DescriptorFiles(const std::filesystem::path &root); // *.json publicados, ordenados

  // Valida lo de validate --all, con descriptores sustituibles.
  ProjectSet LoadProjects(const Catalog &catalog, const std::filesystem::path &root, const Options &options,
                          ResolveMode mode, std::vector<Problem> &problems, const std::map<std::string, std::string> &replaced = {});
} // namespace AeProject
