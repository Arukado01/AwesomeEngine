#pragma once

#include "Editor/BuildRunner.h"
#include "Editor/ConsoleLog.h"
#include "Editor/Samples.h"
#include "Editor/CursorImage.h"
#include "Editor/EditorInput.h"
#include "Editor/EditorPanel.h"
#include "Editor/GameInput.h"
#include "Editor/GameView.h"
#include "Editor/LayoutStore.h"
#include "Editor/Preferences.h"
#include "Editor/ProjectManager.h"
#include "Editor/ProjectView.h"
#include "Editor/RootActions.h"
#include "Editor/RootEditors.h"
#include "Editor/SystemViews.h"
#include "Editor/UiProbe.h"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/Cursor.hpp>
#include <SFML/Window/Event.hpp>

#include <imgui.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AeEditor {
  class ProjectWindow;

  struct EditorOptions {
    std::filesystem::path home; // carpeta del editor, vacía no guarda nada
    std::filesystem::path runDirectory; // carpeta con Content/ y EditorAssets/, vacía la del ejecutable
    sf::Vector2u windowSize{1280, 720}; // tamaño inicial cuando no hay una sesión guardada
    std::optional<sf::Vector2i> windowPosition; // esquina de la ventana, sin valor decide el sistema
    bool verticalSync = true; // la ventana principal espera a la pantalla
    bool viewports = true; // paneles fuera de la principal si el build lo admite
    bool showProjects = false; // arranca solo con el gestor, como AwesomeEditor
    std::filesystem::path root; // raíz de <proyecto>_editor, con su propia sesión
    GameViewFactory game; // crea el motor con sus escenas y la Vista de juego
    std::string project; // proyecto CMake de la raíz, «Compilar» solo hace ese target
    unsigned long manager = 0; // proceso del gestor que lo lanzó, permite reabrir
    EngineInfo engine = EngineInfo::FromBuild(); // motor y catálogo contra los que trabaja el gestor

    // Para pruebas sin depender del foco ni del ratón.
    std::optional<bool> focus; // fija el foco, sin valor deciden las ventanas
    float fixedDelta = 0.f; // segundos por frame, 0 usa el reloj real
    bool probeWidgets = false; // guarda dónde queda cada control marcado
    bool realMouse = true; // false toma el ratón de los eventos, no del sistema
    bool activateWindows = true; // false impide que los paneles pidan el foco
    std::function<bool(std::uintptr_t window, const sf::Event &)> acceptEvent; // si existe, decide qué eventos cuentan
    std::function<bool(const std::filesystem::path &file, int line)> openFile; // si existe, sustituye al editor de código
    std::function<std::optional<std::filesystem::path>(const std::string &title)> pickFile; // si existe, sustituye al selector del sistema
    std::function<void(BuildSettings &)> adjustBuild; // retoca cada compilación con simulador o PATH
    std::filesystem::path samplesManifest; // manifiesto de muestras de las pruebas, si no vacío
    std::function<void(SampleSettings &)> adjustSamples; // si existe, retoca cada descarga de muestras (simulador, PATH)
    std::function<void(const std::optional<ScreenRect> &)> confineCursor; // si existe, sustituye a encerrar el ratón del sistema
    std::function<void(const std::string &)> copyText; // sustituye al portapapeles para no tocar el del usuario
  };

  // Ventana del editor con menús, paneles y barra de estado.
  class EditorApp {
  private:
    struct PanelState {
      std::unique_ptr<EditorPanel> panel;
      std::string window; // ventana "Título###id" con identidad estable
      bool open = false;
      bool place = false; // el próximo frame lo lleva a su sitio inicial
      bool front = false; // el próximo frame pasa al frente de su zona
    };

    EditorOptions options_;
    sf::RenderWindow window_;
    bool started_ = false;
    bool running_ = false;
    bool imgui_ = false; // ImGui-SFML está inicializado sobre la ventana

    std::shared_ptr<ConsoleLog> console_;
    std::optional<ConsoleCapture> capture_; // mientras exista, los mensajes del registro llegan a la consola
    PreferencesStore preferencesStore_;
    PreferencesModel preferences_;
    LayoutStore layouts_;
    bool persistent_ = false; // hay carpeta del editor y se pudo preparar

    std::vector<PanelState> panels_;
    Workspace workspace_ = Workspace::General;
    ImGuiID dockspace_ = 0;
    float menuBarHeight_ = 0.f; // alto de la barra de menús en este frame

    EditorInput input_;
    UiProbe probe_;

    ImGuiStyle baseStyle_; // estilo a escala 1, base de cada cambio
    ImFont *contentFont_ = nullptr; // fuente del contenido, los títulos usan la predeterminada
    float scale_ = 0.f; // escala del texto aplicada, 0 si ninguna
    std::optional<CursorImage> cursorImage_; // la imagen del motor entregada al sistema como cursor
    std::optional<sf::Cursor> cursor_;
    std::array<std::optional<sf::Cursor>, 5> sizeCursors_; // flechas de redimensionar, creadas al primer uso
    int cursorShape_ = -1; // flecha de las ventanas, -1 es el cursor del motor
    bool titleBarPainted_ = false; // el sistema aceptó los colores de la barra de título

    // Peticiones que se aplican entre dos frames.
    bool resetLayout_ = false;
    std::optional<Layout> pendingLayout_;

    bool openSaveLayout_ = false; // el menú pidió el diálogo «Guardar distribución»
    bool openAbout_ = false;
    std::string layoutName_; // lo que se está escribiendo en ese diálogo
    std::string layoutChecked_; // el último nombre que se buscó en el disco
    bool layoutExists_ = false; // ese nombre ya es el de una distribución guardada
    bool layoutSaveFailed_ = false;
    std::vector<LayoutEntry> layoutEntries_; // lista de «Cargar distribución», leída al abrir el submenú
    std::vector<std::filesystem::path> reportedLayouts_; // distribuciones ilegibles ya avisadas en esta sesión

    sf::Clock frameClock_;
    float frameMs_ = 0.f; // tiempo de frame suavizado, para la barra de estado
    FrameStats editorFrames_; // cada frame del editor, para el panel Rendimiento
    FrameStats gameCost_; // lo que tardan Update y Compose cada frame
    bool frameMeasured_ = false; // el primer frame incluye el arranque y no cuenta
    sf::Vector2u normalSize_; // tamaño sin maximizar que guarda la sesión
    sf::Clock sessionClock_; // tiempo desde el último guardado de la sesión
    bool sessionDirty_ = false; // algo de la sesión cambió y todavía no se guardó
    bool sessionWritable_ = true; // false tras un fallo, sin reintento ni aviso repetido
    std::vector<std::function<void()>> deferred_; // tareas para el próximo frame, dentro de él

    // Gestor de proyectos con su ventana y la raíz abierta.
    std::unique_ptr<ProjectManager> projects_;
    std::unique_ptr<ProjectWindow> projectWindow_;
    bool projectsOpen_ = false;
    bool mainHidden_ = false; // principal oculta mientras solo se ve el gestor
    bool presentPacing_ = false; // la principal espera al compositor, no al controlador
    std::optional<RootEntry> currentRoot_;
    ProjectView view_; // la raíz abierta vista desde sus archivos
    std::optional<RootLock> rootLock_; // avisa a otros editores para que no la eliminen
    BuildRunner build_; // compilar, probar y jugar sin terminal
    std::string buildConfiguration_ = "Debug"; // la del panel Compilación, compartida con menú y gestor
    std::vector<std::string> missingTools_; // lo que faltaba en PATH al arrancar
    std::optional<SamplesManifest> samplesManifest_; // manifiesto de muestras, vacío si no se leyó
    std::string samplesError_; // por qué no se pudo leer
    SampleInstaller samples_; // descarga de muestras, solo cuando el usuario la pide
    double lastScan_ = 0.0; // última vez que se miraron sus archivos
    bool openGame_ = false; // Archivo → Abrir juego pidió su ventana

    // Juego de la raíz con su motor, eventos y vista.
    std::unique_ptr<GameView> game_; // solo en el editor de una raíz, vacío si falló
    GameInput gameInput_; // foco de juego y destino de cada evento
    std::vector<sf::Event> gameEvents_; // eventos de este frame para el juego, ya traducidos
    std::string savedScene_; // escena de la sesión guardada, la primera del juego
    struct ViewArea {
      std::uintptr_t window = 0; // ventana que muestra la imagen, 0 si no se dibujó
      ImVec2 min, max; // la imagen, en el área cliente de la principal
      bool hovered = false; // Dear ImGui la tenía bajo el ratón, sin nada encima
    };
    ViewArea viewArea_; // imagen del frame anterior, dice si el ratón está encima
    ViewArea drawnArea_; // la que el panel anota en este frame
    bool viewMaximized_ = false; // Alt+Enter, la vista llena el área de acoplamiento
    std::uintptr_t cursorHiddenIn_ = 0; // ventana con el cursor oculto por la escena, 0 ninguna
    std::optional<ScreenRect> confinedTo_; // zona donde el juego encierra el ratón, vacío si libre
    std::string lastViewGame_; // juego anterior de ProjectView, si cambia fue la interfaz
    std::string lastScene_; // escena del frame anterior, si cambia fue el juego

    // Editores de raíz en su propio proceso.
    RootEditors rootEditors_; // editores que lanzó el gestor, para reabrirlos
    bool serving_ = false; // gestor sin ventanas, vivo por sus editores de raíz
    int exitCode_ = 0; // lo que devuelve Run, REOPEN_EXIT_CODE para reabrir
    std::vector<std::function<bool()>> closeGuards_; // preguntan antes de cerrar, como un nivel sin guardar
    std::optional<int> pendingClose_; // código del cierre que espera a una guarda

  public:
    explicit EditorApp(EditorOptions options);
    ~EditorApp();

    EditorApp(const EditorApp &) = delete; // una sola ventana y un solo contexto de Dear ImGui
    EditorApp &operator=(const EditorApp &) = delete;

    void AddPanel(std::unique_ptr<EditorPanel> panel); // registro explícito, antes de Start
    bool Start(); // crea ventana y marco y recupera la sesión
    bool Frame(); // eventos, interfaz y dibujo, false para salir
    int Run(); // Start y el bucle, devuelve el código de salida
    void RequestClose() { running_ = false; } // cierra sin guardas, para pruebas y cierres propios

    // Guarda que puede frenar un cierre del usuario para preguntar.
    void AddCloseGuard(std::function<bool()> guard);
    void ResumeClose(); // hace el cierre pendiente sin volver a preguntar
    void CancelClose() { pendingClose_.reset(); } // el usuario prefirió seguir trabajando
    bool ClosePending() const { return pendingClose_.has_value(); }
    void Defer(std::function<void()> task); // corre una vez en el próximo frame, tras NewFrame

    // Distribuciones. Los cambios se aplican al empezar el frame siguiente.
    void ResetLayout(); // la predeterminada del espacio de trabajo actual
    void SetWorkspace(Workspace workspace); // cambia de espacio de trabajo y restablece su distribución
    DocumentResult SaveLayoutAs(const std::string &name);
    DocumentResult LoadLayout(const std::string &name);
    void SetPanelOpen(std::string_view id, bool open);
    bool IsPanelOpen(std::string_view id) const;
    Workspace CurrentWorkspace() const { return workspace_; }

    // Consultas para los paneles y para las pruebas.
    sf::RenderWindow &Window() { return window_; }
    ConsoleLog &Console() { return *console_; }
    PreferencesModel &PreferencesState() { return preferences_; }
    LayoutStore &Layouts() { return layouts_; }
    const UiProbe &Probe() const { return probe_; }
    const CursorImage *Cursor() const { return cursorImage_ ? &*cursorImage_ : nullptr; } // nullptr deja el cursor del sistema
    bool TitleBarPainted() const { return titleBarPainted_; } // barra con colores del editor, si no oscura
    ImGuiID DockSpace() const { return dockspace_; }
    std::string PanelWindow(std::string_view id) const; // ventana de ImGui del panel, vacío si no existe
    const std::filesystem::path &Home() const { return options_.home; }
    const std::filesystem::path &RunDirectory() const { return options_.runDirectory; } // donde están Content/ y EditorAssets/
    bool Persistent() const { return persistent_; }
    float Scale() const { return scale_; }
    bool ViewportsActive() const; // los paneles pueden salir de la principal ahora

    // Gestor de proyectos.
    ProjectManager *Projects() { return projects_.get(); } // nullptr antes de Start
    void OpenProjects(bool newProject = false); // muestra el gestor, en Recientes o en Nuevo proyecto
    bool ProjectsOpen() const { return projectsOpen_; }
    bool MainVisible() const { return !mainHidden_; }
    bool IsRootEditor() const { return !options_.root.empty(); } // <proyecto>_editor con raíz fija, el gestor es AwesomeEditor
    void OpenRoot(const std::filesystem::path &root); // abre la raíz en el editor y lo anota
    void CloseRoot(); // deja el editor sin raíz y cierra sus paneles
    const std::optional<RootEntry> &CurrentRoot() const { return currentRoot_; }
    const EngineInfo &Engine() const { return options_.engine; }
    ProjectView &View() { return view_; }
    bool OpenInCodeEditor(const std::filesystem::path &file, int line = 1); // el editor de código de las preferencias
    std::optional<std::filesystem::path> PickFile(void *owner, const std::string &title); // selector de archivos sobre owner
    void OpenGameDialog() { openGame_ = true; } // la ventana «Abrir juego», con los juegos de la raíz
    BuildRunner &Build() { return build_; }
    const std::string &BuildConfiguration() const { return buildConfiguration_; } // «Debug» o «Release»
    void SetBuildConfiguration(const std::string &configuration) { buildConfiguration_ = configuration; }
    const std::vector<std::string> &MissingToolsAtStart() const { return missingTools_; }
    // Configura, compila, prueba o juega la raíz abierta.
    bool StartBuild(BuildAction action, const std::string &configuration);
    void ShowPanel(const std::string &id); // lo abre y lo pone al frente de su zona
    // Juego de la raíz, nullptr sin raíz o sin motor.
    bool HostsGame() const { return options_.game && IsRootEditor(); } // tiene vista de juego, aunque su motor no arrancara
    GameView *Game() { return game_.get(); }
    bool GameFocused() const { return gameInput_.Focused(); }
    bool ViewMaximized() const { return viewMaximized_; }
    void ChooseScene(const std::string &scene); // elige un juego de la raíz o «Menu»
    const FrameStats &EditorFrames() const { return editorFrames_; } // para Rendimiento, desde el arranque o ResetPerformance
    const FrameStats &GameCost() const { return gameCost_; }
    void ResetPerformance();
    std::string Diagnostic() const; // texto de «Copiar diagnóstico» con motor, escena y tiempos
    // Área de la imagen y si tiene el ratón encima.
    void ReportViewArea(const ImGuiViewport &viewport, ImVec2 min, ImVec2 size, bool hovered);
    // Editores de raíz en su propio proceso.
    void OpenRootEditor(const std::filesystem::path &root); // abre el editor de la raíz, compilándolo si hace falta
    RootEditors &Editors() { return rootEditors_; }
    bool Serving() const { return serving_; } // gestor vivo sin ventanas por sus editores
    bool CanReopen() const; // lo lanzó un gestor que sigue vivo
    void RequestReopen(); // guarda y sale para que el gestor compile y reabra
    int ExitCode() const { return exitCode_; }
    SampleInstaller &Samples() { return samples_; }
    const std::optional<SamplesManifest> &SamplesManifestRead() const { return samplesManifest_; }
    std::filesystem::path SamplesProjectsFolder() const; // donde se instalan, la de preferencias o la propuesta
    bool StartSample(const std::string &id); // descarga, comprueba e instala una muestra

  private:
    void PrepareHome();
    void LoadPreferences();
    bool LoadSession(Session &session);
    void RefreshLayouts(); // relee las distribuciones y avisa una vez de las ilegibles
    void OpenWindow(const WindowState &saved);
    bool InitInterface();
    void ApplyScale(float scale); // estilo, fuentes y cursor a esa escala
    void LoadFonts(float scale);
    void BuildCursor(float scale);
    void UpdateCursorShape(); // flecha del sistema al redimensionar, si no el del motor
    void DressTitleBars(); // barras de título con colores del editor y su cursor
    void OpenWorkspacePanels(); // abre los paneles del espacio y cierra el resto

    void PumpEvents();
    void HandleEvent(std::uintptr_t window, const sf::Event &event); // un evento de cualquier ventana del editor
    void ApplyPending(); // preferencias cambiadas y distribuciones por cargar, antes de NewFrame
    void BuildInterface();
    void DrawMenuBar();
    void DrawWindowMenu(); // menú Ventana con espacios, paneles y distribución
    float DrawPlayBar(); // barra con Jugar, Pausa, Paso y Detener, devuelve su alto
    void DrawViewMenu(); // menú de render, captura y diagnóstico en la barra
    void CopyText(const std::string &text); // al portapapeles del motor, o a la prueba
    void DrawMaximizedView(float top, float statusHeight); // la vista ocupando todo el área de acoplamiento
    void DrawDockSpace(float top, float statusHeight);
    void DrawRootEditorOffer(); // dónde está el juego y el botón de su editor
    void StartGame(); // crea el motor y su vista, un fallo va a la Consola
    BuildSettings MakeBuildSettings(const std::string &configuration) const; // motor, configuración y lo que retoquen las pruebas
    void ServeEditors(); // oculta el gestor y espera a sus editores de raíz
    void RequestUserClose(int exitCode); // cierre del usuario, pasa antes por las guardas
    bool RouteToGame(std::uintptr_t window, const sf::Event &event); // reparte con GameInput, true si es también del editor
    bool OverView(std::uintptr_t window, const sf::Event &event) const; // el evento cae sobre la imagen visible de la vista
    void SyncGameSelection(); // selector de juego y escena se siguen mutuamente
    void UpdateGameCursor(); // con foco de juego manda la escena en la vista
    void SetCursorVisible(std::uintptr_t window, bool visible); // en la principal o en la ventana de un panel
    void UpdateMouseConfinement(); // encierra el ratón en la imagen si la escena lo pide
    void ConfineCursor(const std::optional<ScreenRect> &area); // el del sistema, o el de la prueba
    void DrawPanels();
    void DrawStatusBar(float height);
    void DrawSaveLayoutDialog();
    void DrawAboutDialog();
    void DrawProjects(); // la ventana del gestor, si está abierta
    void DrawOpenGameDialog(); // «Abrir juego» elige el juego activo de la raíz
    void ShowEditor(); // muestra la principal y cierra el gestor
    void OpenRootPanels(); // los paneles de la raíz del espacio de trabajo actual
    DeleteContext BuildDeleteContext() const; // lo que las guardas de «Eliminar del disco» necesitan saber
    bool BeginMenu(const char *label, const char *probeId); // BeginMenu que además marca su título para las pruebas

    Layout CaptureLayout() const; // la distribución tal como está ahora
    void ApplyLayout(const Layout &layout); // entre dos frames
    ScreenRect MainScreenRect() const; // área cliente de la principal, vacía si minimizada
    void SaveSession();
    void SavePreferences();
    void Report(const DocumentResult &result, const char *what); // deja en el registro el diagnóstico de un archivo
    PanelState *FindPanel(std::string_view id);
    const PanelState *FindPanel(std::string_view id) const;
    std::filesystem::path RunPath(const char *relative) const;
    void Shutdown();
  };

  void AddBuiltinPanels(EditorApp &app); // paneles propios como Consola, Explorador o Detalles
} // namespace AeEditor
