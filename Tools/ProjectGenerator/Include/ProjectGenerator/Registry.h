#pragma once

#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Publisher.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace AeProject {
  struct Catalog;

  struct RegistryFile {
    std::string name; // nombre dentro de Generated/, por ejemplo "ProjectRegistry.cpp"
    std::string bytes; // contenido exacto: mismas entradas, mismos bytes
  };

  // Texto del registro para un conjunto de proyectos ya validado; no toca el disco.
  std::vector<RegistryFile> RenderRegistry(const Catalog &catalog, const std::vector<LoadedProject> &projects);

  struct RegistryRequest {
    std::filesystem::path root; // raíz cuyos Games/Projects/*.json se leen
    std::filesystem::path out; // carpeta Generated/ del directorio binario
    Options options; // configuración efectiva del build
  };

  struct RegistryReport {
    std::size_t projects = 0; // proyectos registrados
    std::vector<std::string> written; // derivados cuyo contenido cambió
    std::vector<std::string> unchanged; // derivados que ya tenían esos bytes y no se tocaron
    std::vector<std::string> removed; // cabeceras de capacidades de proyectos retirados
  };

  // Valida, prepara todo, comprueba que las entradas no cambiaron y solo entonces sustituye y marca el éxito.
  RegistryReport WriteRegistry(const Catalog &catalog, const RegistryRequest &request, const StepHook &hook = {},
                               std::chrono::milliseconds wait = std::chrono::milliseconds(60000));
} // namespace AeProject
