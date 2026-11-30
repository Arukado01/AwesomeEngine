#pragma once

#include "Editor/ProjectManager.h"
#include "Editor/RootActions.h"
#include "Editor/RootEditors.h"
#include "Editor/Samples.h"
#include "Editor/UiProbe.h"

#include <imgui.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Ventana del gestor de proyectos (Docs 12 §8): Recientes, Nuevo proyecto y Muestras. Privada del editor.
// Con varias ventanas es una ventana propia del sistema, con su icono en la barra de tareas; sin ellas, una ventana
// dentro de la principal. La lógica vive en ProjectManager y CreateWizard: aquí solo se dibuja y se recogen órdenes.
namespace AeEditor {
  // Lo que el usuario pidió en este frame; lo aplica EditorApp.
  struct ProjectWindowResult {
    bool closed = false; // cerró la ventana
    std::optional<std::filesystem::path> open; // abrir el editor de esta raíz, en su propio proceso (4C.7)
    std::optional<std::filesystem::path> build; // abrirla y compilarla (4C.4)
    std::optional<std::filesystem::path> play; // abrirla y jugar en ventana aparte (4C.4)
    bool openEmpty = false; // abrir el editor sin proyecto
    std::optional<std::filesystem::path> projectsFolder; // carpeta de proyectos elegida o confirmada
    std::optional<std::string> downloadSample; // descargar esta muestra del manifiesto, por su ID (4C.5)
    bool cancelSample = false; // cancelar la descarga en curso
    bool neverOfferSamples = false; // «Ahora no» con «No volver a preguntar»
    bool cancelLaunch = false; // cancelar la compilación del editor de una raíz
    bool dismissLaunch = false; // dejar de enseñar lo último que pasó con él
  };

  // Lo que el gestor enseña del editor de raíz que prepara o que acaba de abrir (4C.7).
  struct LaunchView {
    const RootEditors *editors = nullptr;
    std::string name; // la raíz, con el nombre que tiene en Recientes
  };

  // Lo que el gestor muestra de las muestras (4C.5): el manifiesto, la descarga en curso y si debe ofrecerlas.
  struct SamplesView {
    const SamplesManifest *manifest = nullptr; // nulo si no se pudo leer
    std::string manifestError; // por qué no se pudo leer
    const SampleInstaller *installer = nullptr;
    std::filesystem::path projectsFolder; // donde se instalan: la de las preferencias o la propuesta
    bool offer = false; // la tarjeta de bienvenida: la preferencia lo permite y no hay ninguna instalada
  };

  enum class ProjectTab { Recent, New, Samples };

  class ProjectWindow {
  private:
    ProjectTab tab_ = ProjectTab::Recent;
    int selected_ = -1; // raíz elegida en Recientes
    std::string addPath_; // «Añadir una raíz existente»
    std::string message_; // resultado de la última acción
    bool messageIsError_ = false;
    bool appearing_ = true; // la ventana se acaba de abrir: se coloca en el centro del monitor

    // Asistente: lo que se escribe antes de pasarlo al modelo.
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
    bool created_ = false; // el último «Crear» terminó: se ofrece abrir o empezar otro
    std::filesystem::path createdRoot_;

    // Quitar, limpiar o eliminar la raíz elegida (4C.3): cada una se confirma en su ventana emergente.
    std::filesystem::path actionRoot_;
    std::string actionName_;
    std::vector<std::string> playerFiles_; // lo que «Limpiar» conservará
    DeleteCheck deleteCheck_; // las guardas, miradas al pulsar «Eliminar del disco»
    std::string typedName_; // el nombre que escribe el usuario para confirmar
    bool confirmDelete_ = false; // «Quitar...» de una muestra: la confirmación se abre fuera de su identificador

    // La tarjeta de bienvenida de las muestras (4C.5).
    bool offerDismissed_ = false; // «Ahora no» o «Descargar» en esta sesión
    bool neverOffer_ = false; // la casilla «No volver a preguntar»

    void DrawRecent(ProjectManager &manager, UiProbe &probe, float scale, const DeleteContext &deleteContext, ProjectWindowResult &result);
    void DrawRootActions(UiProbe &probe, const ManagedRoot &root, const DeleteContext &deleteContext);
    void DrawRootPopups(ProjectManager &manager, UiProbe &probe, const DeleteContext &deleteContext); // las confirmaciones, en cualquier pestaña
    void DrawNew(ProjectManager &manager, UiProbe &probe, float scale, const std::filesystem::path &projectsFolder, ProjectWindowResult &result);
    void DrawSamplesOffer(UiProbe &probe, const SamplesView &samples, ProjectWindowResult &result);
    void DrawSamples(ProjectManager &manager, UiProbe &probe, const SamplesView &samples, const DeleteContext &deleteContext, ProjectWindowResult &result);
    void DrawFolderChoice(UiProbe &probe, const std::filesystem::path &projectsFolder, bool chosen, ProjectWindowResult &result);
    void DrawLaunch(UiProbe &probe, float scale, const LaunchView &launch, ProjectWindowResult &result); // el editor de raíz en preparación
    void SyncWizard(ProjectManager &manager, const std::filesystem::path &projectsFolder); // los campos escritos pasan al modelo
    void StartOver(ProjectManager &manager, const std::filesystem::path &existingRoot);
    void Say(std::string text, bool error);

  public:
    // projectsFolder: la de las preferencias; vacía si el usuario todavía no la eligió (se propone la predeterminada).
    // deleteContext: lo que EditorApp sabe para decidir si una raíz se puede eliminar del disco.
    ProjectWindowResult Draw(ProjectManager &manager, UiProbe &probe, float scale, bool ownWindow, ImFont *content,
                             const std::filesystem::path &projectsFolder, const DeleteContext &deleteContext, const SamplesView &samples,
                             const LaunchView &launch);
    void Show(ProjectTab tab); // la próxima vez que se dibuje, en esa pestaña y al frente
    ProjectTab Tab() const { return tab_; }
    const std::string &Message() const { return message_; }
  };

  inline constexpr const char *PROJECT_WINDOW_NAME = "###AeProjects"; // identidad fija; el título visible va delante
} // namespace AeEditor
