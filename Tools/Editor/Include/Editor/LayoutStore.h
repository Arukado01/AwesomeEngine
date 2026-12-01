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

  // Posición, tamaño, pestañas y visibilidad de los paneles.
  struct Layout {
    std::string name; // el del usuario, vacío en la de la sesión
    std::string workspace = "general"; // espacio de trabajo del que partió
    std::map<std::string, bool> panels; // identificador de panel -> abierto
    std::string imgui; // posiciones y acoplamiento en formato de Dear ImGui
    std::vector<PanelAnchor> monitors; // monitor de cada panel con ventana propia
  };

  // Tamaño sin maximizar, 0 deja decidir al editor.
  struct WindowState {
    unsigned width = 0;
    unsigned height = 0;
    bool maximized = false;
  };

  // Lo que el editor recuerda entre sesiones.
  struct Session {
    Layout layout;
    WindowState window;
    std::string scene; // escena de la vista de juego, vacía en el gestor
  };

  enum class LayoutNameProblem { None, Empty, TooLong, InvalidCharacter };

  LayoutNameProblem CheckLayoutName(std::string_view name); // UTF-8 válido sin espacios extremos ni de control
  std::string LayoutFileStem(std::string_view name); // nombre ASCII, "Depuración 2" pasa a "depuracion-2"

  struct LayoutEntry {
    std::string name; // vacío si el archivo no se pudo leer
    std::filesystem::path file;
    DocumentStatus status = DocumentStatus::Ok;
    std::string message; // diagnóstico cuando status no es Ok
  };

  // Distribuciones con nombre y la de la sesión.
  class LayoutStore {
  private:
    std::filesystem::path home_;
    Document session_;

  public:
    // Sin sessionFile usa session.json, cada raíz da el suyo.
    explicit LayoutStore(std::filesystem::path home, std::filesystem::path sessionFile = {});

    std::vector<LayoutEntry> List() const; // por nombre, las ilegibles al final con su causa
    bool Exists(std::string_view name) const;
    DocumentResult Save(const Layout &layout); // crea o sustituye la de ese nombre
    DocumentResult Load(std::string_view name, Layout &layout) const; // layout solo cambia con Ok

    DocumentResult LoadSession(Session &session); // session solo cambia con Ok
    DocumentResult SaveSession(const Session &session);

    std::filesystem::path Folder() const { return home_ / "layouts"; }
    const std::filesystem::path &SessionFile() const { return session_.File(); }
  };
} // namespace AeEditor
