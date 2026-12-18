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
    std::filesystem::path home; // carpeta del editor; vacía: nada se guarda
    std::filesystem::path runDirectory; // donde están Content/ y EditorAssets/; vacía: la carpeta del ejecutable
    sf::Vector2u windowSize{1280, 720}; // tamaño inicial cuando no hay una sesión guardada
    std::optional<sf::Vector2i> windowPosition; // esquina de la ventana; sin valor la coloca el sistema
    bool verticalSync = true; // la ventana principal espera a la pantalla
    bool viewports = true; // los paneles pueden salir de la ventana principal, si el build lo admite (AE_EDITOR_MULTIVIEWPORT)
    bool showProjects = false; // al arrancar se ve solo el gestor de proyectos, como en AwesomeEditor
    std::filesystem::path root; // editor de una raíz (<proyecto>_editor): la abre al arrancar y guarda su sesión aparte
    GameViewFactory game; // en el editor de una raíz: crea el motor con sus escenas y el panel «Vista de juego»
    std::string project; // en el editor de una raíz, su proyecto de CMake: «Compilar» solo compila ese target, no el editor
    unsigned long manager = 0; // el proceso del gestor que lanzó a este editor de una raíz; vivo, permite «Compilar y reabrir»
    EngineInfo engine = EngineInfo::FromBuild(); // motor y catálogo contra los que trabaja el gestor

    // Para las pruebas de integración, que no pueden depender del foco ni del ratón de quien usa el equipo:
    std::optional<bool> focus; // fija si la aplicación tiene el foco; sin valor, lo deciden sus ventanas
    float fixedDelta = 0.f; // segundos que avanza Dear ImGui por frame; 0 usa el reloj real
    bool probeWidgets = false; // guarda dónde queda cada control marcado
    bool realMouse = true; // false: la ventana bajo el ratón sale de los eventos entregados, no del ratón del sistema
    bool activateWindows = true; // false: las ventanas de los paneles nunca piden el foco
    std::function<bool(std::uintptr_t window, const sf::Event &)> acceptEvent; // si existe, decide qué eventos cuentan
    std::function<bool(const std::filesystem::path &file, int line)> openFile; // si existe, sustituye al editor de código
    std::function<std::optional<std::filesystem::path>(const std::string &title)> pickFile; // si existe, sustituye al selector del sistema
    std::function<void(BuildSettings &)> adjustBuild; // si existe, retoca cada compilación (simulador, PATH, dependencias sin red)
    std::filesystem::path samplesManifest; // si no está vacío, sustituye al manifiesto de muestras del motor (pruebas)
    std::function<void(SampleSettings &)> adjustSamples; // si existe, retoca cada descarga de muestras (simulador, PATH)
    std::function<void(const std::optional<ScreenRect> &)> confineCursor; // si existe, sustituye a encerrar el ratón del sistema
    std::function<void(const std::string &)> copyText; // si existe, sustituye al portapapeles del sistema: el del usuario no se toca
  };

  // Ventana del editor: barra de menús, área de acoplamiento con sus paneles, distribuciones y barra de estado.
  class EditorApp {
  private:
    struct PanelState {
      std::unique_ptr<EditorPanel> panel;
      std::string window; // nombre de su ventana de Dear ImGui: "Título###id", con el id como identidad estable
      bool open = false;
      bool place = false; // el próximo frame lo coloca en su sitio inicial (panel flotante tras restablecer)
      bool front = false; // el próximo frame pasa al frente de su zona (paneles de la raíz al abrirla)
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
    float menuBarHeight_ = 0.f; // alto de la barra de menús en el frame en curso

    EditorInput input_;
    UiProbe probe_;

    ImGuiStyle baseStyle_; // estilo a escala 1: cada cambio de escala parte de él
    ImFont *contentFont_ = nullptr; // fuente del contenido de los paneles; la de títulos es la predeterminada
    float scale_ = 0.f; // escala del texto aplicada; 0 mientras no hay ninguna
    std::optional<CursorImage> cursorImage_; // la imagen del motor entregada al sistema como cursor
    std::optional<sf::Cursor> cursor_;

    // Peticiones que solo pueden aplicarse entre dos frames de Dear ImGui.
    bool resetLayout_ = false;
    std::optional<Layout> pendingLayout_;

    bool openSaveLayout_ = false; // el menú pidió el diálogo «Guardar distribución»
    bool openAbout_ = false;
    std::string layoutName_; // lo que se está escribiendo en ese diálogo
    std::string layoutChecked_; // el último nombre que se buscó en el disco
    bool layoutExists_ = false; // ese nombre ya es el de una distribución guardada
    bool layoutSaveFailed_ = false;
    std::vector<LayoutEntry> layoutEntries_; // lo que muestra «Cargar distribución»; se lee al arrancar y al abrir el submenú
    std::vector<std::filesystem::path> reportedLayouts_; // distribuciones ilegibles ya avisadas en esta sesión

    sf::Clock frameClock_;
    float frameMs_ = 0.f; // tiempo de frame suavizado, para la barra de estado
    FrameStats editorFrames_; // cada frame del editor, para el panel Rendimiento
    FrameStats gameCost_; // lo que tardan Update y Compose del juego en cada frame
    bool frameMeasured_ = false; // el primer frame incluye el arranque: no cuenta
    sf::Vector2u normalSize_; // último tamaño de la ventana sin maximizar: el que se guarda en la sesión
    sf::Clock sessionClock_; // tiempo desde el último guardado de la sesión
    bool sessionDirty_ = false; // algo de la sesión cambió y todavía no se guardó
    bool sessionWritable_ = true; // false tras un fallo: no se reintenta ni se repite el aviso
    std::vector<std::function<void()>> deferred_; // tareas para el próximo frame, dentro de él

    // Gestor de proyectos: su ventana propia y la raíz abierta en el editor.
    std::unique_ptr<ProjectManager> projects_;
    std::unique_ptr<ProjectWindow> projectWindow_;
    bool projectsOpen_ = false;
    bool mainHidden_ = false; // la ventana principal está oculta mientras solo se ve el gestor
    bool presentPacing_ = false; // la principal espera a la composición del escritorio en lugar de a la sincronización del controlador
    std::optional<RootEntry> currentRoot_;
    ProjectView view_; // la raíz abierta vista desde sus archivos
    std::optional<RootLock> rootLock_; // otro editor sabe que esta raíz está abierta y no deja eliminarla
    BuildRunner build_; // compilar, probar y jugar sin terminal
    std::string buildConfiguration_ = "Debug"; // la elegida en el panel Compilación; el menú y el gestor usan la misma
    std::vector<std::string> missingTools_; // lo que faltaba en PATH al arrancar
    std::optional<SamplesManifest> samplesManifest_; // el manifiesto fijado de las muestras; vacío si no se pudo leer
    std::string samplesError_; // por qué no se pudo leer
    SampleInstaller samples_; // la descarga de una muestra: nada se lanza hasta que el usuario la pide
    double lastScan_ = 0.0; // tiempo de Dear ImGui de la última vez que se miró si cambiaron sus archivos
    bool openGame_ = false; // Archivo → Abrir juego pidió su ventana

    // El juego de la raíz: el motor alojado, a quién van los eventos y dónde se ve.
    std::unique_ptr<GameView> game_; // solo en el editor de una raíz; vacío si no se pudo crear
    GameInput gameInput_; // foco de juego y destino de cada evento
    std::vector<sf::Event> gameEvents_; // los de este frame que van al juego, ya en el área cliente de la principal
    std::string savedScene_; // la escena de la sesión guardada: la primera del juego
    struct ViewArea {
      std::uintptr_t window = 0; // ventana del sistema que muestra la imagen; 0 si no se dibujó en este frame
      ImVec2 min, max; // la imagen, en el área cliente de la principal
      bool hovered = false; // Dear ImGui la tenía bajo el ratón, sin nada encima
    };
    ViewArea viewArea_; // donde se vio la imagen en el frame anterior: decide si el ratón está sobre la vista
    ViewArea drawnArea_; // la que el panel anota en este frame
    bool viewMaximized_ = false; // Alt+Enter en el juego: la vista ocupa todo el área de acoplamiento
    std::uintptr_t cursorHiddenIn_ = 0; // ventana donde se ocultó el cursor del sistema porque la escena lo pide; 0 en ninguna
    std::optional<ScreenRect> confinedTo_; // donde el editor encerró el ratón porque el juego lo pidió; vacío si está libre
    std::string lastViewGame_; // juego activo de ProjectView en el frame anterior: si cambia, lo eligió la interfaz
    std::string lastScene_; // escena del motor en el frame anterior: si cambia, la cambió el juego

    // Editores de raíz en su propio proceso.
    RootEditors rootEditors_; // en el gestor: los que lanzó, para reabrirlos tras «Compilar y reabrir»
    bool serving_ = false; // el gestor cerró sus ventanas, pero sigue vivo mientras tenga editores de raíz que reabrir
    int exitCode_ = 0; // lo que devuelve Run: REOPEN_EXIT_CODE tras «Compilar y reabrir»
    std::vector<std::function<bool()>> closeGuards_; // las que preguntan antes de un cierre del usuario, como un nivel sin guardar
    std::optional<int> pendingClose_; // el código de salida del cierre que espera la respuesta de una guarda

  public:
    explicit EditorApp(EditorOptions options);
    ~EditorApp();

    EditorApp(const EditorApp &) = delete; // una sola ventana y un solo contexto de Dear ImGui
    EditorApp &operator=(const EditorApp &) = delete;

    void AddPanel(std::unique_ptr<EditorPanel> panel); // registro explícito, antes de Start
    bool Start(); // crea la ventana y el marco, y recupera la sesión; false si no se pudo
    bool Frame(); // un frame completo: eventos, interfaz y dibujo; false cuando hay que salir
    int Run(); // Start y el bucle hasta que se cierra la ventana; devuelve el código de salida del proceso
    void RequestClose() { running_ = false; } // sin preguntar a las guardas: para las pruebas y los cierres del propio editor

    // Cierres que pide el usuario (la ventana, Archivo > Salir, Compilar y reabrir): una guarda devuelve false para preguntar antes.
    void AddCloseGuard(std::function<bool()> guard);
    void ResumeClose(); // la guarda ya preguntó y el usuario siguió: el cierre pendiente se hace sin volver a preguntar
    void CancelClose() { pendingClose_.reset(); } // el usuario prefirió seguir trabajando
    bool ClosePending() const { return pendingClose_.has_value(); }
    void Defer(std::function<void()> task); // se ejecuta una vez en el próximo frame, después de ImGui::NewFrame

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
    const CursorImage *Cursor() const { return cursorImage_ ? &*cursorImage_ : nullptr; } // nullptr: se ve el cursor del sistema
    ImGuiID DockSpace() const { return dockspace_; }
    std::string PanelWindow(std::string_view id) const; // nombre de la ventana de Dear ImGui de ese panel; vacío si no existe
    const std::filesystem::path &Home() const { return options_.home; }
    const std::filesystem::path &RunDirectory() const { return options_.runDirectory; } // donde están Content/ y EditorAssets/
    bool Persistent() const { return persistent_; }
    float Scale() const { return scale_; }
    bool ViewportsActive() const; // los paneles pueden salir de la ventana principal en esta sesión

    // Gestor de proyectos.
    ProjectManager *Projects() { return projects_.get(); } // nullptr antes de Start
    void OpenProjects(bool newProject = false); // muestra el gestor, en Recientes o en Nuevo proyecto
    bool ProjectsOpen() const { return projectsOpen_; }
    bool MainVisible() const { return !mainHidden_; }
    bool IsRootEditor() const { return !options_.root.empty(); } // <proyecto>_editor: su raíz es fija y el gestor vive en AwesomeEditor
    void OpenRoot(const std::filesystem::path &root); // la raíz pasa a ser la del editor; se anota su apertura
    void CloseRoot(); // el editor se queda sin raíz: sus paneles se cierran y el título vuelve a ser el del editor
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
    // Configurar, compilar, probar o jugar la raíz abierta; false si no empezó (Build().Refusal() dice por qué).
    bool StartBuild(BuildAction action, const std::string &configuration);
    void ShowPanel(const std::string &id); // lo abre y lo pone al frente de su zona
    // Juego de la raíz. Game es nullptr fuera del editor de una raíz o si el motor no arrancó.
    bool HostsGame() const { return options_.game && IsRootEditor(); } // tiene vista de juego, aunque su motor no arrancara
    GameView *Game() { return game_.get(); }
    bool GameFocused() const { return gameInput_.Focused(); }
    bool ViewMaximized() const { return viewMaximized_; }
    void ChooseScene(const std::string &scene); // selector de juego: un juego de la raíz o «Menu»
    const FrameStats &EditorFrames() const { return editorFrames_; } // panel Rendimiento: desde el arranque o desde ResetPerformance
    const FrameStats &GameCost() const { return gameCost_; }
    void ResetPerformance();
    std::string Diagnostic() const; // lo que copia «Copiar diagnóstico»: motor, raíz, escena, superficie, render y tiempos
    // El panel dice dónde dibujó la imagen (coordenadas de Dear ImGui) y si tiene el ratón encima; de ahí sale la superficie.
    void ReportViewArea(const ImGuiViewport &viewport, ImVec2 min, ImVec2 size, bool hovered);
    // Editores de raíz en su propio proceso.
    void OpenRootEditor(const std::filesystem::path &root); // gestor: compila el editor de esa raíz si hace falta y lo abre
    RootEditors &Editors() { return rootEditors_; }
    bool Serving() const { return serving_; } // el gestor sigue vivo sin ventanas por sus editores de raíz
    bool CanReopen() const; // editor de una raíz lanzado por un gestor que sigue vivo
    void RequestReopen(); // sale con REOPEN_EXIT_CODE tras guardar la sesión: su gestor lo compila y lo vuelve a abrir
    int ExitCode() const { return exitCode_; }
    SampleInstaller &Samples() { return samples_; }
    const std::optional<SamplesManifest> &SamplesManifestRead() const { return samplesManifest_; }
    std::filesystem::path SamplesProjectsFolder() const; // donde se instalan: la de las preferencias o la propuesta
    bool StartSample(const std::string &id); // descarga, comprueba e instala una muestra del manifiesto; false si no empezó

  private:
    void PrepareHome();
    void LoadPreferences();
    bool LoadSession(Session &session);
    void RefreshLayouts(); // vuelve a leer las distribuciones con nombre y avisa, una vez, de las que no se pueden leer
    void OpenWindow(const WindowState &saved);
    bool InitInterface();
    void ApplyScale(float scale); // estilo, fuentes y cursor a esa escala
    void LoadFonts(float scale);
    void BuildCursor(float scale);
    void OpenWorkspacePanels(); // abre los paneles del espacio de trabajo y cierra los demás

    void PumpEvents();
    void HandleEvent(std::uintptr_t window, const sf::Event &event); // un evento de cualquier ventana del editor
    void ApplyPending(); // preferencias cambiadas y distribuciones por cargar, antes de NewFrame
    void BuildInterface();
    void DrawMenuBar();
    float DrawPlayBar(); // Jugar, Pausa, Paso, Detener y el selector de juego, bajo la barra de menús; devuelve su alto
    void DrawViewMenu(); // en la barra de reproducción: política de render, captura y diagnóstico
    void CopyText(const std::string &text); // al portapapeles por el motor, o a la prueba si lo sustituye
    void DrawMaximizedView(float top, float statusHeight); // la vista ocupando todo el área de acoplamiento
    void DrawDockSpace(float top, float statusHeight);
    void DrawRootEditorOffer(); // en la ventana del gestor con una raíz abierta: dónde está su juego y el botón que abre su editor
    void StartGame(); // crea el motor de la raíz y su vista; un fallo se dice en la Consola y el editor sigue
    BuildSettings MakeBuildSettings(const std::string &configuration) const; // motor, configuración y lo que retoquen las pruebas
    void ServeEditors(); // el gestor oculta sus ventanas y espera a sus editores de raíz para poder reabrirlos
    void RequestUserClose(int exitCode); // un cierre del usuario: pasa por las guardas antes de salir
    bool RouteToGame(std::uintptr_t window, const sf::Event &event); // reparte un evento con GameInput; true si también es del editor
    bool OverView(std::uintptr_t window, const sf::Event &event) const; // el evento cae sobre la imagen visible de la vista
    void SyncGameSelection(); // el selector de juego y la escena del motor se siguen en los dos sentidos
    void UpdateGameCursor(); // dentro de la vista con foco de juego manda la escena
    void SetCursorVisible(std::uintptr_t window, bool visible); // en la principal o en la ventana de un panel
    void UpdateMouseConfinement(); // el ratón que encierra la escena, dentro de la imagen de la vista
    void ConfineCursor(const std::optional<ScreenRect> &area); // el del sistema, o el de la prueba si lo sustituye
    void DrawPanels();
    void DrawStatusBar(float height);
    void DrawSaveLayoutDialog();
    void DrawAboutDialog();
    void DrawProjects(); // la ventana del gestor, si está abierta
    void DrawOpenGameDialog(); // «Abrir juego»: elige el juego activo de la raíz
    void ShowEditor(); // muestra la ventana principal si estaba oculta y cierra el gestor
    void OpenRootPanels(); // los paneles de la raíz del espacio de trabajo actual
    DeleteContext BuildDeleteContext() const; // lo que las guardas de «Eliminar del disco» necesitan saber
    bool BeginMenu(const char *label, const char *probeId); // BeginMenu que además marca su título para las pruebas

    Layout CaptureLayout() const; // la distribución tal como está ahora
    void ApplyLayout(const Layout &layout); // entre dos frames
    ScreenRect MainScreenRect() const; // el área cliente de la principal en la pantalla; vacía si está minimizada
    void SaveSession();
    void SavePreferences();
    void Report(const DocumentResult &result, const char *what); // deja en el registro el diagnóstico de un archivo
    PanelState *FindPanel(std::string_view id);
    const PanelState *FindPanel(std::string_view id) const;
    std::filesystem::path RunPath(const char *relative) const;
    void Shutdown();
  };

  void AddBuiltinPanels(EditorApp &app); // los paneles del editor: Consola, Preferencias, Catálogo, Explorador, Contenido y Detalles
} // namespace AeEditor
