#pragma once

#include "Editor/Document.h"
#include "Editor/MonitorLayout.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace AeEditor {
  inline constexpr int LAYOUT_SCHEMA_VERSION = 1;
  inline constexpr int SESSION_SCHEMA_VERSION = 1;
  inline constexpr std::size_t MAX_LAYOUT_NAME_LENGTH = 48; // caracteres, no bytes

  // Distribución (Docs 12 §3): posición, tamaño, pestañas y visibilidad de los paneles.
  struct Layout {
    std::string name; // el que eligió el usuario; vacío en la distribución de la sesión
    std::string workspace = "general"; // espacio de trabajo del que partió
    std::map<std::string, bool> panels; // identificador de panel -> abierto
    std::string imgui; // posiciones y acoplamiento, en el formato de ajustes de Dear ImGui
    std::vector<PanelAnchor> monitors; // fase 4E: el monitor de cada panel que vivía en su propia ventana del sistema
  };

  // Tamaño de la ventana sin maximizar; 0 significa que no hay dato y decide el editor.
  struct WindowState {
    unsigned width = 0;
    unsigned height = 0;
    bool maximized = false;
  };

  // Lo que el editor recuerda de una sesión a la siguiente sin que el usuario lo pida.
  struct Session {
    Layout layout;
    WindowState window;
    std::string scene; // el editor de una raíz: la escena que se veía en su vista de juego; vacía en el gestor
  };

  enum class LayoutNameProblem { None, Empty, TooLong, InvalidCharacter };

  LayoutNameProblem CheckLayoutName(std::string_view name); // UTF-8 válido, sin espacios en los extremos ni caracteres de control
  std::string LayoutFileStem(std::string_view name); // nombre de archivo solo ASCII: "Depuración 2" -> "depuracion-2"

  struct LayoutEntry {
    std::string name; // vacío si el archivo no se pudo leer
    std::filesystem::path file;
    DocumentStatus status = DocumentStatus::Ok;
    std::string message; // diagnóstico cuando status no es Ok
  };

  // Distribuciones con nombre (layouts/, una por archivo) y la de la sesión (session.json), en la carpeta del editor.
  class LayoutStore {
  private:
    std::filesystem::path home_;
    Document session_;

  public:
    // sessionFile vacío: session.json de la carpeta del editor; el editor de una raíz da el suyo (RootSessionFile).
    explicit LayoutStore(std::filesystem::path home, std::filesystem::path sessionFile = {});

    std::vector<LayoutEntry> List() const; // ordenadas por nombre; las ilegibles al final, con su diagnóstico
    bool Exists(std::string_view name) const;
    DocumentResult Save(const Layout &layout); // crea la distribución o sustituye la que tiene ese mismo nombre
    DocumentResult Load(std::string_view name, Layout &layout) const; // layout solo cambia con Ok

    DocumentResult LoadSession(Session &session); // session solo cambia con Ok
    DocumentResult SaveSession(const Session &session);

    std::filesystem::path Folder() const { return home_ / "layouts"; }
    const std::filesystem::path &SessionFile() const { return session_.File(); }
  };
} // namespace AeEditor
