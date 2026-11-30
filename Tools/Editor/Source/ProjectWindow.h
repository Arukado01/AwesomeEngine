#pragma once

#include "Editor/ProjectManager.h"
#include "Editor/UiProbe.h"

#include <imgui.h>

#include <filesystem>
#include <optional>
#include <string>

// Gestor de proyectos con Recientes, Nuevo proyecto y Muestras.
namespace AeEditor {
  // Lo pedido en este frame, que aplica EditorApp.
  struct ProjectWindowResult {
    bool closed = false; // cerró la ventana
    std::optional<std::filesystem::path> open; // abrir esta raíz en el editor
    bool openEmpty = false; // abrir el editor sin proyecto
    std::optional<std::filesystem::path> projectsFolder; // carpeta de proyectos elegida o confirmada
  };

  enum class ProjectTab { Recent, New, Samples };

  class ProjectWindow {
  private:
    ProjectTab tab_ = ProjectTab::Recent;
    int selected_ = -1; // raíz elegida en Recientes
    std::string addPath_; // «Añadir una raíz existente»
    std::string message_; // resultado de la última acción
    bool messageIsError_ = false;
    bool appearing_ = true; // recién abierta, se centra en el monitor

    // Lo escrito en el asistente antes del modelo.
    bool newRoot_ = true;
    std::string rootName_;
    std::string projectName_;
    std::string folderText_; // carpeta de proyectos mientras se escribe
    int existingRoot_ = -1;
    std::string id_;
    std::string title_;
    std::string controls_;
    int order_ = 0;
    bool visible_ = true;
    std::string partName_;
    bool created_ = false; // terminó «Crear», se ofrece abrir u otro
    std::filesystem::path createdRoot_;

    void DrawRecent(ProjectManager &manager, UiProbe &probe, float scale, ProjectWindowResult &result);
    void DrawNew(ProjectManager &manager, UiProbe &probe, float scale, const std::filesystem::path &projectsFolder, ProjectWindowResult &result);
    void DrawSamples();
    void DrawFolderChoice(UiProbe &probe, const std::filesystem::path &projectsFolder, bool chosen, ProjectWindowResult &result);
    void SyncWizard(ProjectManager &manager, const std::filesystem::path &projectsFolder); // los campos escritos pasan al modelo
    void StartOver(ProjectManager &manager, const std::filesystem::path &existingRoot);
    void Say(std::string text, bool error);

  public:
    // La carpeta de proyectos va vacía si aún no se eligió.
    ProjectWindowResult Draw(ProjectManager &manager, UiProbe &probe, float scale, bool ownWindow, ImFont *content,
                             const std::filesystem::path &projectsFolder);
    void Show(ProjectTab tab); // al próximo dibujo, en esa pestaña y delante
    ProjectTab Tab() const { return tab_; }
    const std::string &Message() const { return message_; }
  };

  inline constexpr const char *PROJECT_WINDOW_NAME = "###AeProjects"; // identidad fija tras el título visible
} // namespace AeEditor
