#pragma once

#include "Editor/Document.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace AeEditor {
  inline constexpr int PROJECTS_SCHEMA_VERSION = 1;

  // Una raíz registrada en el gestor de proyectos (Docs 12 §8). Su estado no se guarda: se calcula al mirarla.
  struct RootEntry {
    std::filesystem::path path; // carpeta de la raíz, absoluta
    std::string name; // nombre que se muestra; por defecto, el de la carpeta
    std::string lastOpened; // última apertura en UTC con el formato 2026-11-29T23:40:09.123Z; vacía si nunca se abrió
    bool sample = false; // la instaló el gestor como muestra (4C.5)
  };

  bool SameRoot(const std::filesystem::path &a, const std::filesystem::path &b); // la misma carpeta; en Windows sin distinguir mayúsculas
  std::string DefaultRootName(const std::filesystem::path &root); // el nombre de la carpeta
  std::string NowUtc(); // la hora actual con el formato de lastOpened

  // Operaciones sobre la lista, sin disco.
  bool AddRoot(std::vector<RootEntry> &roots, RootEntry entry); // false si ya estaba: se conserva la registrada
  bool RemoveRoot(std::vector<RootEntry> &roots, const std::filesystem::path &root); // quitar de la lista: el disco no se toca
  bool TouchRoot(std::vector<RootEntry> &roots, const std::filesystem::path &root, const std::string &when); // anota la apertura
  std::vector<RootEntry> SortedByRecent(std::vector<RootEntry> roots); // la última abierta primero; las nunca abiertas, por nombre

  // Escribe la lista sobre document y conserva las demás claves: son de otra versión del editor.
  void WriteRoots(const std::vector<RootEntry> &roots, nlohmann::json &document);
  // Lee lo que entiende. Una entrada sin ruta, con tipos que no son los suyos o repetida se descarta y se anota en problems.
  std::vector<RootEntry> ReadRoots(const nlohmann::json &document, std::vector<std::string> &problems);

  // projects.json en la carpeta del editor. Lo comparten el gestor y los editores de raíz: cada cambio vuelve a leer el
  // archivo bajo un bloqueo propio, aplica la operación y lo sustituye entero. Así ningún proceso pisa lo que añadió otro.
  class ProjectStore {
  private:
    std::filesystem::path home_;

  public:
    explicit ProjectStore(std::filesystem::path home);
    DocumentResult Load(std::vector<RootEntry> &roots, std::vector<std::string> &problems) const; // roots vacía si no hay archivo
    // change devuelve si cambió algo; si no, no se escribe. roots recibe la lista resultante, la haya cambiado o no.
    DocumentResult Update(const std::function<bool(std::vector<RootEntry> &)> &change, std::vector<RootEntry> &roots,
                          std::vector<std::string> &problems) const;
    std::filesystem::path File() const;
  };
} // namespace AeEditor
