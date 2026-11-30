#pragma once

#include "Editor/Document.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace AeEditor {
  inline constexpr int PROJECTS_SCHEMA_VERSION = 1;

  // Raíz registrada, su estado se calcula al mirarla.
  struct RootEntry {
    std::filesystem::path path; // carpeta de la raíz, absoluta
    std::string name; // nombre visible, por defecto el de la carpeta
    std::string lastOpened; // apertura en UTC como 2026-11-29T23:40:09.123Z, vacía si nunca
    bool sample = false; // la instaló el gestor como muestra
  };

  bool SameRoot(const std::filesystem::path &a, const std::filesystem::path &b); // misma carpeta, sin mayúsculas en Windows
  std::string DefaultRootName(const std::filesystem::path &root); // el nombre de la carpeta
  std::string NowUtc(); // la hora actual con el formato de lastOpened

  // Operaciones sobre la lista, sin disco.
  bool AddRoot(std::vector<RootEntry> &roots, RootEntry entry); // false si ya estaba, se conserva la registrada
  bool RemoveRoot(std::vector<RootEntry> &roots, const std::filesystem::path &root); // quita de la lista sin tocar el disco
  bool TouchRoot(std::vector<RootEntry> &roots, const std::filesystem::path &root, const std::string &when); // anota la apertura
  std::vector<RootEntry> SortedByRecent(std::vector<RootEntry> roots); // la última abierta primero, las demás por nombre

  // Escribe la lista y conserva las demás claves.
  void WriteRoots(const std::vector<RootEntry> &roots, nlohmann::json &document);
  // Lee lo que entiende y descarta entradas inválidas o repetidas.
  std::vector<RootEntry> ReadRoots(const nlohmann::json &document, std::vector<std::string> &problems);

  // Lista de projects.json compartida y escrita bajo bloqueo.
  class ProjectStore {
  private:
    std::filesystem::path home_;

  public:
    explicit ProjectStore(std::filesystem::path home);
    DocumentResult Load(std::vector<RootEntry> &roots, std::vector<std::string> &problems) const; // roots vacía si no hay archivo
    // Aplica change y solo escribe si cambió algo.
    DocumentResult Update(const std::function<bool(std::vector<RootEntry> &)> &change, std::vector<RootEntry> &roots,
                          std::vector<std::string> &problems) const;
    std::filesystem::path File() const;
  };
} // namespace AeEditor
