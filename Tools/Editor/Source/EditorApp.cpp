#include "Editor/EditorApp.h"

#include "Core/EngineConfig.h"
#include "Core/EngineContext.h"
#include "Editor/BuildInfo.h"
#include "Editor/DockLayout.h"
#include "Editor/Panels/GamePanel.h"
#include "Editor/Panels/ProjectSettingsPanel.h"
#include "Editor/RootEditor.h"
#include "Editor/Strings.h"
#include "Platform.h"
#include "ProjectGenerator/Text.h"
#include "ProjectWindow.h"
#include "Utils/Log.h"
#include "Viewports.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Sleep.hpp>
#include <SFML/System/String.hpp>
#include <SFML/Window/VideoMode.hpp>

#include <imgui-SFML.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <format>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr sf::Vector2u MINIMUM_WINDOW{800, 500}; // por debajo la barra de menús y los paneles dejan de caber
    constexpr float TITLE_FONT_SIZE = 16.f; // píxeles a escala 1
    constexpr float CONTENT_FONT_SIZE = 16.f;
    constexpr float SESSION_SAVE_SECONDS = 2.f; // la sesión se guarda como mucho una vez en este tiempo, y al salir
    constexpr int BACKGROUND_FRAME_MS = 40; // pausa por frame mientras el editor no tiene el foco ni el ratón encima
    constexpr int HIDDEN_FRAME_MS = 16; // duración mínima de un frame con la principal oculta y el gestor a la vista
    constexpr int MIN_FRAME_MS = 4; // tope de unos 250 frames por segundo, por si la composición del escritorio no espera

    constexpr const char *TITLE_FONT = "Content/Fonts/Relidux.otf";
    constexpr const char *CONTENT_FONT = "EditorAssets/Fonts/Roboto-Medium.ttf";
    constexpr const char *ENGINE_ICON = "Content/Textures/Icon.png";
    constexpr const char *PREFERENCES_PANEL = "preferences";
    constexpr const char *SAVE_LAYOUT_DIALOG = "###ae-save-layout";
    constexpr const char *ABOUT_DIALOG = "###ae-about";

    const char *WorkspaceId(Workspace workspace) {
      switch (workspace) {
      case Workspace::Debug:
        return "debug";
      case Workspace::Characters:
        return "characters";
      case Workspace::Levels:
        return "levels";
      case Workspace::General:
        break;
      }
      return "general";
    }
    Workspace WorkspaceFromId(std::string_view id) {
      if (id == "debug") {
        return Workspace::Debug;
      }
      if (id == "levels") {
        return Workspace::Levels;
      }
      return id == "characters" ? Workspace::Characters : Workspace::General; // uno desconocido vuelve a General
    }

    std::string Utf8(const std::filesystem::path &path) { return AeProject::Text::PathToUtf8(path); }

    // HWND de la ventana en Windows; en los demás sistemas Platform no tiene nada que hacer con ella.
    void *Native([[maybe_unused]] const sf::WindowBase &window) {
#ifdef _WIN32
      return window.getNativeHandle();
#else
      return nullptr;
#endif
    }

    std::string Trimmed(std::string_view text) {
      const std::size_t first = text.find_first_not_of(' ');
      if (first == std::string_view::npos) {
        return {};
      }
      return std::string(text.substr(first, text.find_last_not_of(' ') - first + 1));
    }

    ImVec4 Gray(int level, float alpha = 1.f) {
      const float value = static_cast<float>(level) / 255.f;
      return ImVec4(value, value, value, alpha);
    }

    // Tema oscuro de Dear ImGui con los grises del tema del motor (Content/Themes/Dark.txt) y el lila de su logo como acento.
    ImGuiStyle BaseStyle() {
      ImGuiStyle style;
      ImGui::StyleColorsDark(&style);
      style.WindowRounding = 0.f; // un panel acoplado, o en su propia ventana del sistema, no tiene esquinas redondas
      style.FrameRounding = 3.f;
      style.GrabRounding = 3.f;
      style.PopupRounding = 3.f;
      style.TabRounding = 3.f;
      style.WindowMinSize = ImVec2(140.f, 90.f); // tamaño mínimo de un panel, también al mover los divisores
      style.Colors[ImGuiCol_WindowBg] = Gray(34);
      style.Colors[ImGuiCol_PopupBg] = Gray(28, 0.98f);
      style.Colors[ImGuiCol_MenuBarBg] = Gray(22);
      style.Colors[ImGuiCol_TitleBg] = Gray(15);
      style.Colors[ImGuiCol_TitleBgActive] = Gray(26);
      style.Colors[ImGuiCol_TitleBgCollapsed] = Gray(15);
      style.Colors[ImGuiCol_Border] = Gray(75, 0.6f);
      style.Colors[ImGuiCol_FrameBg] = Gray(50);
      style.Colors[ImGuiCol_FrameBgHovered] = Gray(65);
      style.Colors[ImGuiCol_FrameBgActive] = Gray(85);
      style.Colors[ImGuiCol_Button] = Gray(58);
      style.Colors[ImGuiCol_ButtonHovered] = Gray(75);
      style.Colors[ImGuiCol_ButtonActive] = Gray(100);
      style.Colors[ImGuiCol_Header] = Gray(62);
      style.Colors[ImGuiCol_HeaderHovered] = Gray(78);
      style.Colors[ImGuiCol_HeaderActive] = Gray(95);
      style.Colors[ImGuiCol_Tab] = Gray(26);
      style.Colors[ImGuiCol_TabHovered] = Gray(78);
      style.Colors[ImGuiCol_TabSelected] = Gray(52);
      style.Colors[ImGuiCol_TabDimmed] = Gray(22);
      style.Colors[ImGuiCol_TabDimmedSelected] = Gray(40);
      style.Colors[ImGuiCol_Separator] = Gray(75);
      style.Colors[ImGuiCol_ScrollbarBg] = Gray(25);
      style.Colors[ImGuiCol_ScrollbarGrab] = Gray(60);
      style.Colors[ImGuiCol_ScrollbarGrabHovered] = Gray(75);
      style.Colors[ImGuiCol_ScrollbarGrabActive] = Gray(95);
      style.Colors[ImGuiCol_DockingEmptyBg] = Gray(20);
      // El lila del triángulo de Icon.png señala lo que está activo: pestaña elegida, zona donde caerá un panel, divisor agarrado.
      const auto accent = [](float alpha) { return ImVec4(194.f / 255.f, 178.f / 255.f, 1.f, alpha); };
      style.Colors[ImGuiCol_CheckMark] = accent(1.f);
      style.Colors[ImGuiCol_SliderGrab] = accent(0.85f);
      style.Colors[ImGuiCol_SliderGrabActive] = accent(1.f);
      style.Colors[ImGuiCol_TabSelectedOverline] = accent(1.f);
      style.Colors[ImGuiCol_DockingPreview] = accent(0.55f);
      style.Colors[ImGuiCol_SeparatorHovered] = accent(0.7f);
      style.Colors[ImGuiCol_SeparatorActive] = accent(1.f);
      style.Colors[ImGuiCol_ResizeGrip] = Gray(90, 0.4f);
      style.Colors[ImGuiCol_ResizeGripHovered] = accent(0.7f);
      style.Colors[ImGuiCol_ResizeGripActive] = accent(1.f);
      style.Colors[ImGuiCol_TextSelectedBg] = accent(0.35f);
      style.Colors[ImGuiCol_NavCursor] = accent(1.f);
      style.Colors[ImGuiCol_DragDropTarget] = accent(0.9f);
      return style;
    }

    // "1,3": el tiempo de frame con coma decimal, como se escribe en español.
    std::string Milliseconds(float value) {
      char text[32];
      std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(value));
      std::string formatted(text);
      std::ranges::replace(formatted, '.', ',');
      return formatted;
    }
  } // namespace

  EditorApp::EditorApp(EditorOptions options)
      : options_(std::move(options)), console_(std::make_shared<ConsoleLog>()), preferencesStore_(options_.home),
        layouts_(options_.home, options_.root.empty() || options_.home.empty() ? std::filesystem::path() : RootSessionFile(options_.home, options_.root)) {
    if (options_.runDirectory.empty()) {
      // Junto al ejecutable están Content/ y EditorAssets/: el editor arranca igual desde cualquier directorio de trabajo.
      options_.runDirectory = Platform::ExecutableDirectory();
    }
    if (options_.runDirectory.empty()) {
      std::error_code ec;
      options_.runDirectory = std::filesystem::current_path(ec);
    }
  }

  EditorApp::~EditorApp() { Shutdown(); }

  void EditorApp::AddPanel(std::unique_ptr<EditorPanel> panel) {
    const PanelInfo &info = panel->Info();
    if (FindPanel(info.id) != nullptr) {
      LOG_ERROR("Editor panel '{}' is registered twice; the second one is ignored", info.id);
      return;
    }
    PanelState state;
    state.window = std::string(info.title) + "###" + info.id; // lo que sigue a ### es la identidad: el título puede cambiar
    state.open = (info.workspaces & WorkspaceBit(workspace_)) != 0 && !info.needsRoot; // al registrarse no hay raíz abierta
    state.panel = std::move(panel);
    panels_.push_back(std::move(state));
  }

  bool EditorApp::Start() {
    if (started_) {
      return true;
    }
    capture_.emplace(console_);
    LOG_INFO("Awesome Engine editor: engine commit {}, {} build", BuildInfo::EngineCommit(), BuildInfo::Configuration());
    PrepareHome();
    LoadPreferences();
    Session session;
    const bool restored = LoadSession(session);
    RefreshLayouts();

    // Gestor de proyectos: lista de raíces de la carpeta del editor y catálogo del motor que compiló este editor.
    projects_ = std::make_unique<ProjectManager>(persistent_ ? options_.home : std::filesystem::path(), options_.engine);
    if (!projects_->Ready()) {
      LOG_WARNING("Project manager: {}", projects_->CatalogError());
    }
    const DocumentResult listed = projects_->Refresh();
    if (listed.status != DocumentStatus::Ok && listed.status != DocumentStatus::Missing) {
      LOG_WARNING("{}", listed.message);
    }
    for (const std::string &note : projects_->Notes()) {
      LOG_WARNING("projects.json: {}", note);
    }
    projectWindow_ = std::make_unique<ProjectWindow>();
    projectsOpen_ = options_.showProjects && !IsRootEditor(); // el editor de una raíz arranca con ella, sin el gestor
    // La raíz abierta se mira con el mismo catálogo; la base de Content/ del motor se lista en solo lectura.
    view_.Configure(projects_->Catalog(), projects_->BuildOptions(),
                    options_.engine.engineDir.empty() ? std::filesystem::path() : options_.engine.engineDir / "Content");
    // Compilar necesita cmake, ninja y un compilador en PATH (README, Requisitos): si falta algo, se dice desde el principio.
    missingTools_ = MissingTools();
    if (!missingTools_.empty()) {
      std::string tools;
      for (const std::string &tool : missingTools_) {
        tools += (tools.empty() ? "" : ", ") + tool;
      }
      LOG_WARNING("Not found in PATH: {}; building from the editor needs CMake 3.28+, Ninja and a C++20 compiler (README, Requirements)", tools);
    }
    // Muestras: el manifiesto fijado del motor se lee ya, pero nada se descarga hasta que el usuario lo pida.
    const std::filesystem::path manifest = !options_.samplesManifest.empty() ? options_.samplesManifest
                                           : options_.engine.engineDir.empty()
                                               ? std::filesystem::path()
                                               : options_.engine.engineDir / "Tools" / "Editor" / "Samples" / "samples.json";
    std::vector<std::string> sampleProblems;
    if (manifest.empty()) {
      samplesError_ = "this editor was built without the engine checkout";
    } else {
      samplesManifest_ = LoadSamplesManifest(manifest, sampleProblems, samplesError_);
    }
    for (const std::string &problem : sampleProblems) {
      LOG_WARNING("{}: {}", Utf8(manifest), problem);
    }
    if (!samplesManifest_) {
      LOG_WARNING("Samples manifest: {}", samplesError_);
    }

    OpenWindow(session.window);
    if (!window_.isOpen() || !InitInterface()) {
      LOG_ERROR("The editor window could not be created");
      Shutdown();
      return false;
    }
    ApplyScale(preferences_.Value().textScale);
    if (IsRootEditor()) {
      OpenRoot(options_.root); // antes de recuperar la sesión: sus paneles de raíz ya existen al aplicarla
    }
    if (projectsOpen_ && Viewports::Active()) {
      // Al arrancar solo se ve el gestor, en su propia ventana, como el navegador de proyectos de otros motores.
      window_.setVisible(false);
      mainHidden_ = true;
    }
    if (restored) {
      ApplyLayout(session.layout);
      savedScene_ = session.scene;
    } else {
      resetLayout_ = true; // primer arranque, o sesión inservible: la distribución predeterminada
    }
    if (HostsGame()) {
      StartGame();
    }
    sessionDirty_ = false;
    started_ = running_ = true;
    frameClock_.restart();
    sessionClock_.restart(); // el primer guardado automático no llega antes de SESSION_SAVE_SECONDS
    return true;
  }

  int EditorApp::Run() {
    if (!Start()) {
      return 1;
    }
    while (Frame()) {
    }
    Shutdown();
    return exitCode_;
  }

  bool EditorApp::Frame() {
    if (!started_ || !running_) {
      return false;
    }
    const sf::Clock frameStart; // lo que tarda este frame, para el ritmo cuando la principal está oculta
    PumpEvents();
    if (!running_) {
      return false;
    }
    ApplyPending();

    ImGuiIO &io = ImGui::GetIO();
    const sf::Vector2u size = window_.getSize();
    // SFML conserva el último tamaño al minimizar: el estado se pregunta a la ventana.
    const bool minimized = mainHidden_ || Platform::IsMinimized(Native(window_)) || size.x == 0 || size.y == 0; // oculta tampoco presenta
    if (!minimized) {
      io.DisplaySize = ImVec2(static_cast<float>(size.x), static_cast<float>(size.y)); // minimizada conserva el último tamaño
    }
    const float elapsed = frameClock_.restart().asSeconds();
    io.DeltaTime = options_.fixedDelta > 0.f ? options_.fixedDelta : std::max(elapsed, 0.0001f);
    frameMs_ += (elapsed * 1000.f - frameMs_) * 0.1f;
    if (std::exchange(frameMeasured_, true)) {
      editorFrames_.Add(elapsed * 1000.f);
    }
    // Foco de la aplicación: que cualquiera de sus ventanas esté en primer plano. No se usan sus eventos de foco.
    const bool focused = options_.focus ? *options_.focus : (Viewports::Active() ? Viewports::AppFocused() : window_.hasFocus());
    input_.Focus(focused, io);
    // El juego recibe sus eventos y aplica la superficie medida en el frame anterior antes de construir la interfaz.
    if (game_) {
      game_->SetAppFocus(focused);
      game_->SetGameFocus(gameInput_.Focused());
      game_->SetPauseWithoutGameFocus(preferences_.Value().pauseWithoutGameFocus);
      game_->BeginFrame(gameEvents_);
      gameEvents_.clear();
      if (game_->TakeMaximizeRequest()) {
        viewMaximized_ = !viewMaximized_; // Alt+Enter en el juego: la vista ocupa el área de acoplamiento, sin recrear la ventana
      }
    }
    // La ventana bajo el ratón (varias ventanas): la del sistema o, en las pruebas, la del último punto entregado.
    const ImVec2 lastMouse = input_.LastPosition();
    Viewports::NewFrame(options_.realMouse ? nullptr : &lastMouse);

    ImGui::NewFrame();
    drawnArea_ = {};
    for (std::function<void()> &task : std::exchange(deferred_, {})) {
      task();
    }
    BuildInterface();
    if (game_) {
      SyncGameSelection();
      const sf::Clock gameClock; // lo que cuesta el juego en la CPU de este frame, para el panel Rendimiento
      game_->Update();
      if (!minimized && drawnArea_.window != 0) {
        game_->Compose(); // antes de dibujar Dear ImGui: la imagen de la vista es la de este frame
      }
      gameCost_.Add(gameClock.getElapsedTime().asSeconds() * 1000.f);
      if (drawnArea_.window == 0 && gameInput_.Focused()) {
        gameInput_.SetFocus(false); // la vista se cerró o no se ve: el foco vuelve al editor
      }
      viewArea_ = drawnArea_;
      UpdateGameCursor();
      UpdateMouseConfinement();
    }
    probe_.EndFrame();

    if (minimized) {
      ImGui::Render(); // cierra el frame sin dibujar: no hay nada que ver y presentar haría esperar al controlador de vídeo
      Viewports::RenderSecondary(); // los paneles de fuera se ocultan con la principal; Dear ImGui no los dibuja
    } else {
      window_.clear(sf::Color(20, 20, 20));
      ImGui::SFML::Render(window_); // la principal sigue con ImGui-SFML
      Viewports::RenderSecondary(); // después, cada panel desacoplado en su propia ventana
      window_.display();
    }

    if (io.WantSaveIniSettings) { // Dear ImGui avisa de que cambió la posición, el tamaño o el acoplamiento de algo
      io.WantSaveIniSettings = false;
      sessionDirty_ = true;
    }
    if (sessionDirty_ && sessionClock_.getElapsedTime().asSeconds() >= SESSION_SAVE_SECONDS) {
      SaveSession(); // sin esperar a salir: si el editor se cierra mal, la distribución no se pierde
    }
    const bool background = !focused && !input_.MouseOverEditor();
    if (background) {
      sf::sleep(sf::milliseconds(BACKGROUND_FRAME_MS)); // en segundo plano y sin el ratón encima no hace falta el ritmo de la pantalla
    } else if (mainHidden_) {
      // Solo se ve el gestor: su ventana no espera a la pantalla, así que el ritmo lo pone el editor, unos 60 frames por segundo.
      // Las pruebas no esperan a la pantalla (verticalSync en false) y tampoco esperan aquí.
      if (options_.verticalSync) {
        const sf::Time spent = frameStart.getElapsedTime();
        if (spent < sf::milliseconds(HIDDEN_FRAME_MS)) {
          sf::sleep(sf::milliseconds(HIDDEN_FRAME_MS) - spent);
        }
      }
    } else if (minimized) {
      sf::sleep(sf::milliseconds(20)); // sin nada que presentar, la sincronización vertical no frena el bucle
    } else if (presentPacing_) {
      // Espera a la composición del escritorio, durmiendo. Si no la hay (un escritorio remoto) o vuelve enseguida, pone un tope.
      const sf::Time floor = sf::milliseconds(Platform::WaitForPresent() ? MIN_FRAME_MS : HIDDEN_FRAME_MS);
      const sf::Time spent = frameStart.getElapsedTime();
      if (spent < floor) {
        sf::sleep(floor - spent);
      }
    }
    return running_;
  }

  void EditorApp::ResetLayout() {
    resetLayout_ = true;
    sessionDirty_ = true;
  }

  void EditorApp::SetWorkspace(Workspace workspace) {
    workspace_ = workspace;
    ResetLayout();
  }

  DocumentResult EditorApp::SaveLayoutAs(const std::string &name) {
    if (!persistent_) {
      return {DocumentStatus::IoError, "there is no editor folder to save layouts in"};
    }
    Layout layout = CaptureLayout();
    layout.name = name;
    DocumentResult result = layouts_.Save(layout);
    Report(result, "layout");
    if (result) {
      LOG_INFO("Layout '{}' saved", name);
    }
    return result;
  }

  DocumentResult EditorApp::LoadLayout(const std::string &name) {
    Layout layout;
    DocumentResult result = layouts_.Load(name, layout);
    Report(result, "layout");
    if (result) {
      pendingLayout_ = std::move(layout); // Dear ImGui solo admite cambiar de distribución entre dos frames
      LOG_INFO("Layout '{}' loaded", name);
    } else if (result.status == DocumentStatus::Missing) {
      LOG_WARNING("{}", result.message);
    }
    return result;
  }

  void EditorApp::SetPanelOpen(std::string_view id, bool open) {
    if (PanelState *state = FindPanel(id); state != nullptr && state->open != open) {
      state->open = open; // al cerrarlo Dear ImGui conserva su nodo: vuelve al mismo sitio cuando se reabre
      sessionDirty_ = true;
    }
  }

  bool EditorApp::IsPanelOpen(std::string_view id) const {
    const PanelState *state = FindPanel(id);
    return state != nullptr && state->open;
  }

  std::string EditorApp::PanelWindow(std::string_view id) const {
    const PanelState *state = FindPanel(id);
    return state != nullptr ? state->window : std::string();
  }

  void EditorApp::PrepareHome() {
    if (options_.home.empty()) {
      LOG_WARNING("No editor folder: set AE_EDITOR_HOME; preferences and layouts are not saved in this session");
      return;
    }
    std::error_code ec;
    std::filesystem::create_directories(layouts_.Folder(), ec);
    if (!ec && IsRootEditor()) {
      std::filesystem::create_directories(layouts_.SessionFile().parent_path(), ec); // sessions/: la de cada raíz va aparte
    }
    if (ec) {
      LOG_ERROR("{}: cannot create the editor folder ({}); preferences and layouts are not saved in this session", Utf8(options_.home), ec.message());
      return;
    }
    persistent_ = true;
    LOG_INFO("Editor folder: {}", Utf8(options_.home));
  }

  void EditorApp::LoadPreferences() {
    Preferences value;
    if (persistent_) {
      std::vector<std::string> problems;
      Report(preferencesStore_.Load(value, problems), "preferences");
      for (const std::string &problem : problems) {
        LOG_WARNING("{}: {}", Utf8(preferencesStore_.File()), problem);
      }
    }
    preferences_.Reset(value);
  }

  bool EditorApp::LoadSession(Session &session) {
    if (!persistent_) {
      return false;
    }
    const DocumentResult result = layouts_.LoadSession(session);
    Report(result, "session");
    if (!result && result.status != DocumentStatus::Missing) {
      LOG_WARNING("The saved window layout cannot be used: the editor starts with the default one");
    }
    return static_cast<bool>(result);
  }

  void EditorApp::RefreshLayouts() {
    layoutEntries_ = persistent_ ? layouts_.List() : std::vector<LayoutEntry>();
    for (const LayoutEntry &entry : layoutEntries_) {
      // Cada archivo ilegible se avisa una vez por sesión, no cada vez que se abre el menú.
      if (entry.status != DocumentStatus::Ok && std::ranges::find(reportedLayouts_, entry.file) == reportedLayouts_.end()) {
        reportedLayouts_.push_back(entry.file);
        Report({entry.status, entry.message}, "layout");
      }
    }
  }

  void EditorApp::OpenWindow(const WindowState &saved) {
    sf::Vector2u size = options_.windowSize;
    if (saved.width >= MINIMUM_WINDOW.x && saved.height >= MINIMUM_WINDOW.y) {
      size = {saved.width, saved.height};
    }
    const std::string_view title = Strings::WINDOW_TITLE;
    window_.create(sf::VideoMode(size), sf::String::fromUtf8(title.begin(), title.end()), sf::Style::Default);
    if (!window_.isOpen()) {
      return;
    }
    window_.setMinimumSize(MINIMUM_WINDOW);
    // Con la sincronización vertical del controlador, el de NVIDIA espera a la pantalla dando vueltas: un núcleo entero.
    // Donde hay compositor, el editor la desactiva y espera él a la composición del escritorio, que duerme; si no, la del controlador.
    presentPacing_ = options_.verticalSync && Platform::WaitForPresent();
    window_.setVerticalSyncEnabled(options_.verticalSync && !presentPacing_);
    window_.setKeyRepeatEnabled(true); // los campos de texto del editor repiten al mantener una tecla
    if (options_.windowPosition) {
      window_.setPosition(*options_.windowPosition);
    }
    if (sf::Image icon; icon.loadFromFile(RunPath(ENGINE_ICON))) {
      window_.setIcon(icon.getSize(), icon.getPixelsPtr());
    }
    normalSize_ = window_.getSize();
    if (saved.maximized) {
      Platform::Maximize(Native(window_));
    }
  }

  bool EditorApp::InitInterface() {
    if (!ImGui::SFML::Init(window_, false)) {
      return false;
    }
    imgui_ = true;
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; // la distribución vive en la carpeta del editor, no en un imgui.ini junto al ejecutable
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange; // el cursor del editor es siempre el del motor y no cambia de forma
    io.ConfigWindowsMoveFromTitleBarOnly = true; // arrastrar dentro de un panel no lo mueve: solo su título o su pestaña
    // La tabla de teclas de ImGui-SFML solo traduce si cree que su ventana tiene el foco; el foco real lo decide el editor.
    ImGui::SFML::ProcessEvent(window_, sf::Event::FocusGained{});
    baseStyle_ = BaseStyle();
    probe_.Enable(options_.probeWidgets);
    if (options_.viewports && Viewports::Supported()) {
      Viewports::Options viewports;
      viewports.activate = options_.activateWindows;
      viewports.onDestroy = [this](std::uintptr_t window) { input_.WindowClosed(window, ImGui::GetIO()); }; // ya no tiene el ratón encima
      if (Viewports::Init(window_, viewports)) {
        baseStyle_.Colors[ImGuiCol_PopupBg].w = 1.f; // una ventana del sistema no se mezcla con lo de detrás: sin transparencia
        LOG_INFO("Editor panels can leave the main window");
      } else {
        LOG_WARNING("Editor panels cannot leave the main window: the window class could not be registered");
      }
    }
    return true;
  }

  void EditorApp::ApplyScale(float scale) {
    if (scale == scale_) {
      return;
    }
    scale_ = scale;
    ImGuiStyle &style = ImGui::GetStyle();
    style = baseStyle_;
    style.ScaleAllSizes(scale);
    LoadFonts(scale);
    BuildCursor(scale);
  }

  void EditorApp::LoadFonts(float scale) {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->Clear();
    io.FontDefault = nullptr;
    // Latin-1: las vocales con tilde, la eñe y los signos de apertura. Los textos del editor no usan nada más.
    const ImWchar *ranges = io.Fonts->GetGlyphRangesDefault();
    const auto add = [&](const char *relative, float size) -> ImFont * {
      const std::filesystem::path file = RunPath(relative);
      std::error_code ec;
      if (!std::filesystem::is_regular_file(file, ec)) {
        LOG_ERROR("{}: editor font not found", Utf8(file));
        return nullptr;
      }
      return io.Fonts->AddFontFromFileTTF(Utf8(file).c_str(), std::round(size * scale), nullptr, ranges);
    };
    ImFont *title = add(TITLE_FONT, TITLE_FONT_SIZE);
    ImFont *content = add(CONTENT_FONT, CONTENT_FONT_SIZE);
    if (title == nullptr && content == nullptr) {
      title = io.Fonts->AddFontDefault(); // sin ninguna de las dos el editor sigue siendo utilizable
    }
    // Relidux, la fuente del motor, en menús, pestañas y títulos; la de interfaz, en el contenido de los paneles.
    io.FontDefault = title != nullptr ? title : content;
    contentFont_ = content != nullptr ? content : title;
    if (!ImGui::SFML::UpdateFontTexture()) {
      LOG_ERROR("The editor font texture could not be created");
    }
  }

  void EditorApp::BuildCursor(float scale) {
    const std::filesystem::path file = RunPath(ENGINE_ICON);
    sf::Image icon;
    std::optional<CursorImage> image;
    if (icon.loadFromFile(file)) {
      image = BuildCursorImage(icon, std::round(ENGINE_CURSOR_SIZE * scale));
    }
    std::optional<sf::Cursor> cursor;
    if (image) {
      cursor = sf::Cursor::createFromPixels(image->pixels.data(), image->size, image->hotspot);
    }
    if (!cursor) {
      LOG_ERROR("{}: the engine cursor could not be built; the system cursor is used", Utf8(file));
      return; // se conserva el cursor que hubiera
    }
    // Antes de soltar el anterior: ninguna ventana del editor apunta nunca a un cursor destruido.
    window_.setMouseCursor(*cursor);
    Viewports::SetCursor(&*cursor);
    cursor_ = std::move(cursor);
    cursorImage_ = std::move(image);
    window_.setMouseCursor(*cursor_);
    Viewports::SetCursor(&*cursor_); // también para las ventanas de panel que se creen después
  }

  void EditorApp::OpenWorkspacePanels() {
    for (PanelState &state : panels_) {
      const PanelInfo &info = state.panel->Info();
      state.open = (info.workspaces & WorkspaceBit(workspace_)) != 0 && (!info.needsRoot || view_.IsOpen());
    }
  }

  void EditorApp::PumpEvents() {
    const std::uintptr_t main = Viewports::WindowId(window_);
    // La principal bombea los mensajes de todas las ventanas del hilo; después se vacía la cola de cada panel.
    while (const std::optional<sf::Event> event = window_.pollEvent()) {
      if (event->is<sf::Event::Closed>()) {
        if (!IsRootEditor() && (rootEditors_.AnyOpen() || rootEditors_.Busy())) {
          ServeEditors(); // sin el gestor, sus editores de raíz no podrían reabrirse
        } else {
          RequestUserClose(exitCode_);
        }
        continue;
      }
      if (const auto *resized = event->getIf<sf::Event::Resized>()) {
        if (!Platform::IsMaximized(Native(window_))) {
          normalSize_ = resized->size;
        }
        sessionDirty_ = true;
        continue;
      }
      HandleEvent(main, *event);
    }
    Viewports::PollEvents([this](std::uintptr_t window, const sf::Event &event) { HandleEvent(window, event); });
  }

  void EditorApp::HandleEvent(std::uintptr_t window, const sf::Event &event) {
    if (options_.acceptEvent && !options_.acceptEvent(window, event)) {
      return; // pruebas: el ratón y el teclado de quien usa el equipo no cuentan
    }
    if (game_ && !RouteToGame(window, event)) {
      return; // solo para el juego (el teclado con foco de juego) o para nadie (una repetición)
    }
    if (event.is<sf::Event::FocusGained>() || event.is<sf::Event::FocusLost>() || event.is<sf::Event::Closed>() || event.is<sf::Event::Resized>()) {
      return; // el foco se decide una vez por frame; cerrar y redimensionar un panel lo gestiona su ventana
    }
    // Coordenadas de Dear ImGui: las del área cliente con una ventana, las de la pantalla con varias.
    if (input_.Mouse(event, window, Viewports::ClientOrigin(window), ImGui::GetIO())) {
      return;
    }
    if (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() || event.is<sf::Event::TextEntered>()) {
      ImGui::SFML::ProcessEvent(window_, event); // de ImGui-SFML solo se usa la tabla de teclas, venga de la ventana que venga
    }
  }

  void EditorApp::Defer(std::function<void()> task) { deferred_.push_back(std::move(task)); }

  bool EditorApp::ViewportsActive() const { return Viewports::Active(); }

  void EditorApp::ApplyPending() {
    if (preferences_.TakeChanged()) {
      ApplyScale(preferences_.Value().textScale);
      SavePreferences();
    }
    if (pendingLayout_) {
      ApplyLayout(*pendingLayout_);
      pendingLayout_.reset();
    }
  }

  void EditorApp::BuildInterface() {
    // La compilación corre en procesos hijos: aquí solo se recoge su salida y se mira si terminó.
    const BuildState before = build_.State();
    build_.Update();
    if (before == BuildState::Running && build_.State() != BuildState::Running) {
      LOG_INFO("{}: build step finished with code {}", Utf8(build_.Root()), build_.ExitCode());
      if (build_.State() == BuildState::Succeeded) {
        view_.RequestRefresh(); // la configuración y la compilación crean archivos en la raíz
      }
    }
    // Los editores de raíz del gestor: su compilación, su lanzamiento y los que pidieron «Compilar y reabrir».
    if (!IsRootEditor()) {
      rootEditors_.Update();
      if (rootEditors_.TakeReopenStarted() && !projectsOpen_) {
        serving_ = false;
        OpenProjects(false); // la reapertura se ve compilar en la ventana del gestor
        if (mainHidden_ && !Viewports::Active()) {
          window_.setVisible(true); // sin varias ventanas, el gestor se dibuja dentro de la principal
          mainHidden_ = false;
        }
      }
      if (serving_ && !rootEditors_.AnyOpen() && !rootEditors_.Busy()) {
        running_ = false; // ya no queda ningún editor de raíz que reabrir
      }
    }
    // La descarga de una muestra, igual: al terminar ya se comprobó, se validó y, si salió bien, está registrada.
    if (samples_.Busy()) {
      samples_.Update();
      if (!samples_.Busy()) {
        if (samples_.State() == SampleState::Installed) {
          LOG_INFO("Sample '{}' installed in {}", samples_.SampleId(), Utf8(samples_.Destination()));
        } else {
          LOG_WARNING("Sample '{}' not installed ({}): {}", samples_.SampleId(), static_cast<int>(samples_.Failure()), samples_.Detail());
        }
      }
    }
    // Lo que un panel cambió en el frame anterior (asignar, importar, guardar el menú) se vuelve a leer antes de dibujar.
    (void)view_.RefreshIfRequested();
    // Cada dos segundos de reloj de Dear ImGui se mira si cambió algún archivo de la raíz, también desde fuera del editor.
    if (view_.IsOpen() && ImGui::GetTime() - lastScan_ >= 2.0) {
      lastScan_ = ImGui::GetTime();
      if (view_.RefreshIfChanged()) {
        LOG_INFO("{}: files changed; the project views were refreshed", Utf8(view_.Root()));
      }
    }
    DrawMenuBar();
    const float statusHeight = ImGui::GetFrameHeight();
    const float top = menuBarHeight_ + (game_ ? DrawPlayBar() : 0.f);
    DrawDockSpace(top, statusHeight);
    DrawPanels();
    if (game_ && viewMaximized_) {
      DrawMaximizedView(top, statusHeight);
    }
    DrawStatusBar(statusHeight);
    DrawSaveLayoutDialog();
    DrawAboutDialog();
    DrawOpenGameDialog();
    DrawProjects();
  }

  void EditorApp::OpenProjects(bool newProject) {
    if (projectWindow_) {
      projectWindow_->Show(newProject ? ProjectTab::New : ProjectTab::Recent);
      if (newProject && projects_ && projects_->Ready()) {
        (void)projects_->StartWizard(); // «Nuevo proyecto» empieza siempre desde el primer paso
      }
    }
    projectsOpen_ = true;
  }

  void EditorApp::OpenRoot(const std::filesystem::path &root) {
    if (!projects_) {
      return;
    }
    const DocumentResult marked = projects_->MarkOpened(root);
    if (!marked) {
      LOG_WARNING("{}", marked.message);
    }
    if (!currentRoot_ || !SameRoot(currentRoot_->path, root)) {
      build_.Reset(); // la compilación y el juego eran de la raíz anterior
    }
    const ManagedRoot *managed = projects_->Find(root);
    currentRoot_ = managed != nullptr ? managed->entry : RootEntry{NormalizeFolder(root), DefaultRootName(root), {}, false};
    char title[512];
    std::snprintf(title, sizeof(title), Strings::WINDOW_TITLE_PROJECT, currentRoot_->name.c_str());
    window_.setTitle(sf::String::fromUtf8(title, title + std::char_traits<char>::length(title)));
    LOG_INFO("Project root opened: {}", Utf8(currentRoot_->path));
    rootLock_.reset();
    rootLock_.emplace(options_.home, currentRoot_->path);
    if (!view_.Open(currentRoot_->path, currentRoot_->name)) {
      LOG_WARNING("{}: {}", Utf8(currentRoot_->path), view_.Problem());
    }
    lastScan_ = ImGui::GetTime();
    OpenRootPanels();
    ShowEditor();
  }

  void EditorApp::CloseRoot() {
    if (!currentRoot_) {
      return;
    }
    LOG_INFO("Project root closed: {}", Utf8(currentRoot_->path));
    build_.Reset(); // sin raíz no hay compilación ni juego que atender
    currentRoot_.reset();
    rootLock_.reset();
    view_.Close();
    for (PanelState &state : panels_) {
      if (state.panel->Info().needsRoot) {
        state.open = false; // sin raíz no hay nada que mostrar
      }
    }
    const std::string_view title = Strings::WINDOW_TITLE;
    window_.setTitle(sf::String::fromUtf8(title.begin(), title.end()));
  }

  BuildSettings EditorApp::MakeBuildSettings(const std::string &configuration) const {
    BuildSettings settings;
    settings.engine = options_.engine.engineDir;
    settings.configuration = configuration;
    if (options_.adjustBuild) {
      options_.adjustBuild(settings); // pruebas: el simulador de CMake, otro PATH o dependencias sin red
    }
    return settings;
  }

  bool EditorApp::StartBuild(BuildAction action, const std::string &configuration) {
    if (!view_.IsOpen()) {
      return false;
    }
    BuildSettings settings = MakeBuildSettings(configuration);
    // Un ejecutable abierto no se puede reenlazar: con el editor de la raíz abierto, solo el target del juego.
    if (action == BuildAction::Build && IsRootEditor() && !options_.project.empty()) {
      settings.targets = {options_.project};
    } else if (action == BuildAction::Build && rootEditors_.IsOpen(view_.Root())) {
      if (const std::filesystem::path game = GameExecutable(view_.Root()); !game.empty()) {
        settings.targets = {Utf8(game.stem())};
      }
    }
    const bool playing = build_.GameRunning();
    const bool started = build_.Start(view_.Root(), action, settings);
    if (started) {
      LOG_INFO("{}: build step started ({})", Utf8(view_.Root()), static_cast<int>(action));
      if (playing && !build_.GameRunning()) {
        LOG_INFO("{}: the game was closed so that its executable can be rebuilt", Utf8(view_.Root()));
      }
    } else {
      LOG_WARNING("{}: build step not started ({}): {}", Utf8(view_.Root()), static_cast<int>(build_.Refusal()), build_.Detail());
    }
    ShowPanel("build");
    return started;
  }

  std::filesystem::path EditorApp::SamplesProjectsFolder() const {
    const std::filesystem::path &chosen = preferences_.Value().projectsFolder;
    return chosen.empty() ? DefaultProjectsFolder() : chosen;
  }

  bool EditorApp::StartSample(const std::string &id) {
    const SampleInfo *sample = samplesManifest_ ? samplesManifest_->Find(id) : nullptr;
    if (sample == nullptr || !projects_) {
      LOG_WARNING("Sample '{}' is not in the manifest", id);
      return false;
    }
    // Descargar con la carpeta de proyectos aún sin confirmar la confirma: es donde quedará la muestra.
    const std::filesystem::path folder = SamplesProjectsFolder();
    if (preferences_.Value().projectsFolder.empty()) {
      preferences_.SetProjectsFolder(folder);
    }
    SampleSettings settings;
    settings.script = options_.engine.engineDir / "Tools" / "Editor" / "Scripts" / "FetchSample.cmake";
    if (options_.adjustSamples) {
      options_.adjustSamples(settings); // pruebas: un simulador de la descarga u otro PATH
    }
    const bool started = samples_.Start(*sample, folder, settings, HooksFor(*projects_));
    if (started) {
      LOG_INFO("Sample '{}': {} into {}", id, samples_.Busy() ? "downloading" : "registered", Utf8(samples_.Destination()));
    } else {
      LOG_WARNING("Sample '{}' not started ({}): {}", id, static_cast<int>(samples_.Failure()), samples_.Detail());
    }
    return started;
  }

  void EditorApp::ShowPanel(const std::string &id) {
    for (PanelState &state : panels_) {
      if (state.panel->Info().id == id) {
        state.open = true;
        state.front = true;
      }
    }
  }

  DeleteContext EditorApp::BuildDeleteContext() const {
    DeleteContext context;
    if (projects_) {
      for (const ManagedRoot &root : projects_->Roots()) {
        context.registered.push_back(root.entry.path);
      }
    }
    context.engine = options_.engine.engineDir;
    context.editorHome = options_.home;
    context.projectsFolder = preferences_.Value().projectsFolder.empty() ? DefaultProjectsFolder() : preferences_.Value().projectsFolder;
    context.userFolder = Platform::UserFolder();
    // Abierta aquí o en otro editor que comparta esta carpeta del editor (sus bloqueos en locks/).
    context.isOpen = [this](const std::filesystem::path &root) {
      return (currentRoot_ && SameRoot(currentRoot_->path, root)) || OpenInSomeEditor(options_.home, root);
    };
    context.hasRecycleBin = Platform::HasRecycleBin;
    context.git = ReadGitState;
    return context;
  }

  void EditorApp::OpenRootPanels() {
    for (PanelState &state : panels_) {
      const PanelInfo &info = state.panel->Info();
      if (info.needsRoot && (info.workspaces & WorkspaceBit(workspace_)) != 0) {
        state.open = true;
        state.front = true; // al abrir la raíz se ven sus paneles, no la pestaña que compartan en su zona
      }
    }
  }

  bool EditorApp::OpenInCodeEditor(const std::filesystem::path &file, int line) {
    if (options_.openFile) {
      return options_.openFile(file, line); // pruebas: no se lanza ningún programa
    }
    const bool opened = Platform::OpenInEditor(preferences_.Value().codeEditor, file, line);
    if (!opened) {
      LOG_WARNING("{}: it could not be opened in the code editor (Preferences: code editor)", Utf8(file));
    }
    return opened;
  }

  std::optional<std::filesystem::path> EditorApp::PickFile(void *owner, const std::string &title) {
    if (options_.pickFile) {
      return options_.pickFile(title); // pruebas: no se abre ningún diálogo del sistema
    }
    return Platform::PickFile(owner, title);
  }

  void EditorApp::DrawOpenGameDialog() {
    const std::string title = std::string(Strings::OPEN_GAME_TITLE) + "###AeOpenGame";
    if (openGame_) {
      openGame_ = false;
      ImGui::OpenPopup(title.c_str());
    }
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.4f), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
      return;
    }
    ImGui::PushFont(contentFont_);
    // Todos los juegos de la raíz, también los que no tienen botón en el menú, con su título.
    for (const AeProject::Descriptor &game : view_.Games()) {
      const std::string label = game.menu.title + "  (" + game.id + ")" + (game.menu.visible ? "" : std::string("  ") + Strings::PROJECTS_HIDDEN_GAME);
      if (ImGui::Selectable(label.c_str(), view_.CurrentGame() == game.id, 0, ImVec2(420.f * scale_, 0.f))) {
        if (game_) {
          ChooseScene(game.id); // con vista de juego también lo abre en ella, aunque ya fuera el juego activo
        } else {
          (void)view_.SelectGame(game.id);
        }
        ImGui::CloseCurrentPopup();
      }
      probe_.MarkLastItem("opengame." + game.id);
    }
    ImGui::Separator();
    if (ImGui::Button(Strings::CANCEL)) {
      ImGui::CloseCurrentPopup();
    }
    probe_.MarkLastItem("opengame.cancel");
    ImGui::PopFont();
    ImGui::EndPopup();
  }

  void EditorApp::ShowEditor() {
    projectsOpen_ = false;
    if (mainHidden_) {
      window_.setVisible(true);
      mainHidden_ = false;
      if (options_.activateWindows) {
        window_.requestFocus();
      }
    }
  }

  void EditorApp::DrawProjects() {
    if (!projectsOpen_ || !projects_ || !projectWindow_) {
      return;
    }
    // Las muestras: la tarjeta de bienvenida se ofrece mientras la preferencia lo permita y no haya ninguna instalada.
    SamplesView samples;
    samples.manifest = samplesManifest_ ? &*samplesManifest_ : nullptr;
    samples.manifestError = samplesError_;
    samples.installer = &samples_;
    samples.projectsFolder = SamplesProjectsFolder();
    samples.offer = preferences_.Value().samplesPrompt && !samples_.Busy() &&
                    std::ranges::none_of(projects_->Roots(), [](const ManagedRoot &root) { return root.entry.sample; });
    // El editor de raíz que se prepara o se acaba de abrir, con el nombre que tiene en Recientes.
    LaunchView launch;
    launch.editors = &rootEditors_;
    if (const ManagedRoot *managed = projects_->Find(rootEditors_.Root()); managed != nullptr) {
      launch.name = managed->entry.name;
    } else if (!rootEditors_.Root().empty()) {
      launch.name = DefaultRootName(rootEditors_.Root());
    }
    const ProjectWindowResult result = projectWindow_->Draw(*projects_, probe_, scale_, Viewports::Active(), contentFont_,
                                                            preferences_.Value().projectsFolder, BuildDeleteContext(), samples, launch);
    if (result.cancelLaunch) {
      rootEditors_.Cancel();
    }
    if (result.dismissLaunch) {
      rootEditors_.Dismiss();
    }
    if (result.projectsFolder) {
      preferences_.SetProjectsFolder(*result.projectsFolder); // se guarda al empezar el frame siguiente, con las demás
    }
    if (result.neverOfferSamples) {
      preferences_.SetSamplesPrompt(false); // «No volver a preguntar»: la pestaña Muestras sigue ahí
    }
    if (result.downloadSample) {
      (void)StartSample(*result.downloadSample);
    }
    if (result.cancelSample) {
      samples_.Cancel();
      LOG_INFO("Sample '{}': download cancelled", samples_.SampleId());
    }
    if (result.open) {
      OpenRootEditor(*result.open); // «Abrir» lanza el editor de esa raíz en su propio proceso
    } else if (result.build || result.play) {
      // Desde el gestor: la raíz se abre y su panel Compilación enseña lo que pasa.
      OpenRoot(result.build ? *result.build : *result.play);
      (void)StartBuild(result.build ? BuildAction::Build : BuildAction::Play, buildConfiguration_);
    } else if (result.openEmpty) {
      CloseRoot(); // «sin proyecto» deja el editor vacío también si había una raíz abierta
      ShowEditor();
    } else if (result.closed) {
      projectsOpen_ = false;
      if (mainHidden_ && (rootEditors_.AnyOpen() || rootEditors_.Busy())) {
        ServeEditors(); // solo se veía el gestor, pero sus editores de raíz lo necesitan para reabrirse
      } else if (mainHidden_) {
        running_ = false; // solo se veía el gestor: cerrarlo es salir, como cerrar la ventana del editor
      }
    }
  }

  void EditorApp::OpenRootEditor(const std::filesystem::path &root) {
    if (!rootEditors_.Open(root, MakeBuildSettings(buildConfiguration_))) {
      return; // la ventana del gestor dice por qué; si se prepara otra raíz, esta espera
    }
    if (projects_) {
      // Recientes la pone primera ya, aunque su editor aún compile.
      if (const DocumentResult marked = projects_->MarkOpened(root); !marked) {
        LOG_WARNING("{}", marked.message);
      }
    }
  }

  void EditorApp::ServeEditors() {
    window_.setVisible(false);
    mainHidden_ = true;
    projectsOpen_ = false;
    serving_ = true;
    LOG_INFO("The project manager keeps running without windows while its root editors are open");
  }

  bool EditorApp::CanReopen() const { return IsRootEditor() && options_.manager != 0 && Platform::ProcessRunning(options_.manager); }

  void EditorApp::RequestReopen() {
    if (!CanReopen()) {
      return;
    }
    LOG_INFO("Build and reopen: this editor closes and its project manager builds and reopens it");
    RequestUserClose(REOPEN_EXIT_CODE); // la sesión, con la distribución y la escena, se guarda al cerrar
  }

  void EditorApp::AddCloseGuard(std::function<bool()> guard) { closeGuards_.push_back(std::move(guard)); }

  void EditorApp::RequestUserClose(int exitCode) {
    for (const std::function<bool()> &guard : closeGuards_) {
      if (!guard()) {
        pendingClose_ = exitCode; // la guarda pregunta y, según la respuesta, llama a ResumeClose o a CancelClose
        return;
      }
    }
    exitCode_ = exitCode;
    running_ = false;
  }

  void EditorApp::ResumeClose() {
    if (pendingClose_) {
      exitCode_ = *pendingClose_;
      pendingClose_.reset();
      running_ = false;
    }
  }

  bool EditorApp::BeginMenu(const char *label, const char *probeId) {
    // El título de un menú de la barra empieza media separación después del cursor (así lo coloca Dear ImGui).
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::CalcTextSize(label, nullptr, true);
    const float offset = std::trunc(ImGui::GetStyle().ItemSpacing.x * 0.5f);
    probe_.Mark(probeId, ImVec2(position.x + offset, position.y), ImVec2(position.x + offset + size.x, position.y + size.y));
    return ImGui::BeginMenu(label);
  }

  void EditorApp::DrawMenuBar() {
    menuBarHeight_ = 0.f;
    if (!ImGui::BeginMainMenuBar()) {
      return;
    }
    menuBarHeight_ = ImGui::GetWindowSize().y; // medida aquí: el área de trabajo del viewport no la descuenta hasta el frame siguiente
    // Lo que todavía no existe se ve desactivado: la barra tiene desde el principio su forma definitiva.
    const auto soon = [](const char *label) { ImGui::MenuItem(label, Strings::SOON, false, false); };

    if (BeginMenu(Strings::MENU_FILE, "menu.file")) {
      // El editor de una raíz lleva sus escenas compiladas dentro: no cambia de raíz; el gestor sigue en AwesomeEditor.
      if (!IsRootEditor()) {
        if (ImGui::MenuItem(Strings::FILE_PROJECTS)) {
          OpenProjects(false);
        }
        probe_.MarkLastItem("menu.file.projects");
        if (ImGui::MenuItem(Strings::FILE_NEW_PROJECT, nullptr, false, projects_ && projects_->Ready())) {
          OpenProjects(true);
        }
        probe_.MarkLastItem("menu.file.new_project");
      }
      if (ImGui::MenuItem(Strings::FILE_OPEN_GAME, nullptr, false, view_.IsOpen() && !view_.Games().empty())) {
        openGame_ = true;
      }
      probe_.MarkLastItem("menu.file.open_game");
      ImGui::Separator();
      if (ImGui::MenuItem(Strings::FILE_EXIT)) {
        RequestUserClose(exitCode_);
      }
      probe_.MarkLastItem("menu.file.exit");
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_EDIT, "menu.edit")) {
      const PanelState *preferences = FindPanel(PREFERENCES_PANEL);
      if (ImGui::MenuItem(Strings::EDIT_PREFERENCES, nullptr, preferences != nullptr && preferences->open, preferences != nullptr)) {
        SetPanelOpen(PREFERENCES_PANEL, !preferences->open);
      }
      probe_.MarkLastItem("menu.edit.preferences");
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_WINDOW, "menu.window")) {
      for (PanelState &state : panels_) {
        const PanelInfo &info = state.panel->Info();
        if (ImGui::MenuItem(info.title, nullptr, state.open)) {
          SetPanelOpen(info.id, !state.open);
        }
        probe_.MarkLastItem(std::string("menu.window.panel.") + info.id);
      }
      ImGui::Separator();
      if (ImGui::MenuItem(Strings::WINDOW_SAVE_LAYOUT, nullptr, false, persistent_)) {
        openSaveLayout_ = true;
      }
      probe_.MarkLastItem("menu.window.save");
      const ImVec2 loadPosition = ImGui::GetCursorScreenPos();
      probe_.Mark("menu.window.load", loadPosition, ImVec2(loadPosition.x + ImGui::CalcTextSize(Strings::WINDOW_LOAD_LAYOUT).x, loadPosition.y + ImGui::GetTextLineHeight()));
      if (ImGui::BeginMenu(Strings::WINDOW_LOAD_LAYOUT, persistent_)) {
        if (ImGui::IsWindowAppearing()) {
          RefreshLayouts(); // se lee el disco al abrir el submenú, no en cada frame
        }
        if (layoutEntries_.empty()) {
          ImGui::MenuItem(Strings::WINDOW_NO_LAYOUTS, nullptr, false, false);
        }
        for (const LayoutEntry &entry : layoutEntries_) {
          if (entry.status == DocumentStatus::Ok) {
            if (ImGui::MenuItem(entry.name.c_str())) {
              LoadLayout(entry.name);
            }
            probe_.MarkLastItem("menu.window.load." + entry.name);
          } else {
            // Una distribución ilegible se ve, pero no se puede cargar ni se sobrescribe: su diagnóstico está en la consola.
            char label[160];
            std::snprintf(label, sizeof(label), Strings::LAYOUT_DAMAGED, Utf8(entry.file.filename()).c_str());
            ImGui::MenuItem(label, nullptr, false, false);
          }
        }
        ImGui::EndMenu();
      }
      if (ImGui::MenuItem(Strings::WINDOW_RESET_LAYOUT)) {
        ResetLayout();
      }
      probe_.MarkLastItem("menu.window.reset");
      // Los espacios de trabajo se ofrecen cuando algún panel los distingue: si todos abren lo mismo, elegir no cambiaría nada.
      const bool distinct = std::ranges::any_of(panels_, [](const PanelState &state) {
        const unsigned workspaces = state.panel->Info().workspaces;
        return workspaces != NO_WORKSPACE && workspaces != EVERY_WORKSPACE;
      });
      if (distinct) {
        ImGui::Separator();
        const ImVec2 workspacePosition = ImGui::GetCursorScreenPos();
        probe_.Mark("menu.window.workspace", workspacePosition,
                    ImVec2(workspacePosition.x + ImGui::CalcTextSize(Strings::WINDOW_WORKSPACE).x, workspacePosition.y + ImGui::GetTextLineHeight()));
        if (ImGui::BeginMenu(Strings::WINDOW_WORKSPACE)) {
          if (ImGui::MenuItem(Strings::WORKSPACE_GENERAL, nullptr, workspace_ == Workspace::General)) {
            SetWorkspace(Workspace::General);
          }
          probe_.MarkLastItem("menu.window.workspace.general");
          if (ImGui::MenuItem(Strings::WORKSPACE_DEBUG, nullptr, workspace_ == Workspace::Debug)) {
            SetWorkspace(Workspace::Debug);
          }
          probe_.MarkLastItem("menu.window.workspace.debug");
          if (ImGui::MenuItem(Strings::WORKSPACE_CHARACTERS, nullptr, workspace_ == Workspace::Characters)) {
            SetWorkspace(Workspace::Characters);
          }
          probe_.MarkLastItem("menu.window.workspace.characters");
          // Niveles solo existe en el editor de una raíz, que es donde se registran sus paneles.
          const bool levels = std::ranges::any_of(panels_, [](const PanelState &state) {
            const unsigned workspaces = state.panel->Info().workspaces;
            return workspaces != EVERY_WORKSPACE && (workspaces & WorkspaceBit(Workspace::Levels)) != 0;
          });
          if (levels) {
            if (ImGui::MenuItem(Strings::WORKSPACE_LEVELS, nullptr, workspace_ == Workspace::Levels)) {
              SetWorkspace(Workspace::Levels);
            }
            probe_.MarkLastItem("menu.window.workspace.levels");
          }
          ImGui::EndMenu();
        }
      }
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_PROJECT, "menu.project")) {
      soon(Strings::PROJECT_SHOW_IN_FOLDER);
      // Content/Config.json de la raíz abierta: el panel trabaja sobre el archivo, con juego o sin él.
      if (ImGui::MenuItem(Strings::PROJECT_SETTINGS, nullptr, IsPanelOpen(PROJECT_SETTINGS_PANEL), view_.IsOpen() && FindPanel(PROJECT_SETTINGS_PANEL) != nullptr)) {
        if (IsPanelOpen(PROJECT_SETTINGS_PANEL)) {
          SetPanelOpen(PROJECT_SETTINGS_PANEL, false);
        } else {
          ShowPanel(PROJECT_SETTINGS_PANEL);
        }
      }
      probe_.MarkLastItem("menu.project.settings");
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_BUILD, "menu.build")) {
      // Compilan y juegan la raíz abierta; «Compilar y reabrir» es del editor de cada raíz.
      if (ImGui::MenuItem(Strings::BUILD_BUILD, nullptr, false, view_.IsOpen() && !build_.Busy())) {
        (void)StartBuild(BuildAction::Build, buildConfiguration_);
      }
      probe_.MarkLastItem("menu.build.build");
      if (IsRootEditor()) {
        const bool canReopen = CanReopen();
        if (ImGui::MenuItem(Strings::BUILD_REOPEN, nullptr, false, canReopen)) {
          RequestReopen();
        }
        probe_.MarkLastItem("menu.build.reopen");
        if (!canReopen && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
          ImGui::SetTooltip("%s", Strings::BUILD_REOPEN_NEEDS_MANAGER); // sin su gestor nadie lo compilaría ni lo volvería a abrir
        }
      }
      if (ImGui::MenuItem(Strings::BUILD_PLAY_SEPARATE, nullptr, false, view_.IsOpen() && build_.CanPlay())) {
        (void)StartBuild(BuildAction::Play, buildConfiguration_);
      }
      probe_.MarkLastItem("menu.build.play");
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_TOOLS, "menu.tools")) {
      if (ImGui::MenuItem(Strings::TOOLS_CATALOG, nullptr, IsPanelOpen("catalog"), FindPanel("catalog") != nullptr)) {
        SetPanelOpen("catalog", !IsPanelOpen("catalog"));
      }
      probe_.MarkLastItem("menu.tools.catalog");
      if (ImGui::MenuItem(Strings::TOOLS_OPEN_HOME, nullptr, false, persistent_) && !Platform::OpenFolder(options_.home)) {
        LOG_WARNING("{}: the folder could not be opened in the file explorer", Utf8(options_.home));
      }
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_HELP, "menu.help")) {
      if (ImGui::MenuItem(Strings::HELP_ABOUT)) {
        openAbout_ = true;
      }
      probe_.MarkLastItem("menu.help.about");
      ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
  }

  void EditorApp::DrawDockSpace(float top, float statusHeight) {
    // Anfitrión del área de acoplamiento: el viewport principal menos las barras de arriba (menús y reproducción) y la de estado.
    // Se mide desde la posición del viewport y con alturas propias: la predeterminada sale igual en el primer frame que después.
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    const ImVec2 size(viewport->Size.x, std::max(1.f, viewport->Size.y - top - statusHeight));
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + top));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::Begin("##AeDockHost", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(3);

    dockspace_ = ImGui::GetID("AeDockSpace");
    if (resetLayout_ || !DockLayout::Exists(dockspace_)) {
      if (resetLayout_) {
        OpenWorkspacePanels(); // restablecer también devuelve cada panel a abierto o cerrado
      }
      std::vector<DockLayout::Assignment> assignments;
      for (PanelState &state : panels_) {
        const DockSlot slot = state.panel->Info().slot;
        assignments.push_back({state.window.c_str(), slot});
        state.place = slot == DockSlot::Floating;
      }
      DockLayout::BuildDefault(dockspace_, size, assignments);
      resetLayout_ = false;
    }
    ImGui::DockSpace(dockspace_, ImVec2(0.f, 0.f), ImGuiDockNodeFlags_None);
    // El centro es el de la vista de juego en el editor de una raíz: mientras no haya nada acoplado ahí, el área lo dice.
    ImGui::PushFont(contentFont_);
    if (currentRoot_ && !game_) {
      DrawRootEditorOffer();
    } else if (currentRoot_) {
      char hint[512];
      std::snprintf(hint, sizeof(hint), Strings::STATUS_PROJECT, currentRoot_->name.c_str());
      DockLayout::DrawCentralHint(dockspace_, hint);
    } else {
      DockLayout::DrawCentralHint(dockspace_, Strings::STATUS_NO_PROJECT);
    }
    ImGui::PopFont();
    ImGui::End();
  }

  void EditorApp::DrawRootEditorOffer() {
    // Con «Compilar» o «Jugar» del gestor, la raíz se abre en esta ventana, que no tiene su juego (recorrido).
    // El centro vacío dice dónde se juega y ofrece abrir su editor, como «Abrir» en el gestor.
    // Mientras se arrastra un panel, la casilla central de acoplamiento queda libre.
    // Sin varias ventanas, el gestor se dibuja dentro de esta: el aviso se pintaría encima de él.
    const DockLayout::Central central = DockLayout::DescribeCentral(dockspace_);
    if (!central.exists || !central.empty || DockLayout::Dragging() || (projectsOpen_ && !Viewports::Active())) {
      return;
    }
    char text[512];
    std::snprintf(text, sizeof(text), Strings::CENTER_ROOT_GAME, currentRoot_->name.c_str());
    char label[256];
    std::snprintf(label, sizeof(label), Strings::CENTER_OPEN_ROOT_EDITOR, currentRoot_->name.c_str());
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const float buttonWidth = ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.f;
    const ImVec2 size(std::max(textSize.x, buttonWidth) + style.WindowPadding.x * 2.f,
                      textSize.y + style.ItemSpacing.y + ImGui::GetFrameHeight() + style.WindowPadding.y * 2.f);
    const float width = central.max.x - central.min.x;
    const float height = central.max.y - central.min.y;
    if (width < size.x || height < size.y * 2.f) {
      return; // sin sitio: mejor nada que un texto cortado
    }
    // Una ventana propia, sin marco ni fondo, encima del área vacía: el fondo del área de acoplamiento no recibe el ratón.
    // Sin NoBringToFrontOnFocus: con ella, Dear ImGui la crea detrás de todas, debajo de ese fondo, y no se vería.
    ImGui::SetNextWindowPos(ImVec2(std::floor(central.min.x + (width - size.x) * 0.5f), std::floor(central.min.y + (height - size.y) * 0.5f)));
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("##AeRootEditorOffer", nullptr, flags)) {
      ImGui::SetCursorPosX(std::floor((size.x - textSize.x) * 0.5f));
      ImGui::TextDisabled("%s", text);
      ImGui::SetCursorPosX(std::floor((size.x - buttonWidth) * 0.5f));
      ImGui::BeginDisabled(rootEditors_.Busy());
      if (ImGui::Button(label)) {
        OpenRootEditor(currentRoot_->path); // lo compila si hace falta y lo abre en su propia ventana
        OpenProjects(false); // el gestor enseña la preparación del editor y cómo cancelarla
      }
      ImGui::EndDisabled();
      probe_.MarkLastItem("center.open_root_editor");
    }
    ImGui::End();
  }

  void EditorApp::DrawPanels() {
    PanelContext context{probe_, scale_};
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    int floating = 0;
    for (PanelState &state : panels_) {
      const PanelInfo &info = state.panel->Info();
      const bool floats = info.slot == DockSlot::Floating;
      const int cascade = floats ? floating++ : 0;
      if (!state.open) {
        continue;
      }
      const ImVec2 minimum(info.minimumSize.x * scale_, info.minimumSize.y * scale_);
      ImGui::SetNextWindowSizeConstraints(minimum, ImVec2(FLT_MAX, FLT_MAX));
      // Sitio inicial de un panel suelto: se mide desde el viewport principal, nunca desde el punto (0, 0).
      const ImGuiCond when = state.place ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
      const ImVec2 firstSize(std::max(minimum.x, 420.f * scale_), std::max(minimum.y, 300.f * scale_));
      const float step = ImGui::GetFrameHeight() * static_cast<float>(cascade);
      ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + (viewport->WorkSize.x - firstSize.x) * 0.5f + step,
                                     viewport->WorkPos.y + (viewport->WorkSize.y - firstSize.y) * 0.4f + step),
                              when);
      ImGui::SetNextWindowSize(firstSize, when);
      state.place = false;
      const bool front = std::exchange(state.front, false);

      bool open = true;
      if (info.fill) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f)); // la vista de juego llega hasta el borde del panel
      }
      const ImGuiWindowFlags flags = info.fill ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse : 0;
      const bool visible = ImGui::Begin(state.window.c_str(), &open, flags);
      if (info.fill) {
        ImGui::PopStyleVar();
      }
      if (visible) {
        // En un monitor con otra escala el texto conserva su tamaño físico: la fuente está hecha para el de la principal.
        const float mainScale = ImGui::GetMainViewport()->DpiScale, ownScale = ImGui::GetWindowViewport()->DpiScale;
        ImGui::SetWindowFontScale(mainScale > 0.f && ownScale > 0.f ? ownScale / mainScale : 1.f);
        ImGui::PushFont(contentFont_);
        state.panel->Draw(context);
        ImGui::PopFont();
      }
      ImGui::End();
      if (front) {
        DockLayout::SelectTab(state.window.c_str()); // en una zona con pestañas, la suya pasa a ser la elegida
      }
      if (!open) {
        SetPanelOpen(info.id, false);
      }
    }
  }

  void EditorApp::DrawStatusBar(float height) {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + viewport->Size.y - height));
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, height));
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.f, 1.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().FramePadding.x * 2.f, ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    ImGui::Begin("##AeStatusBar", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
    ImGui::PushFont(contentFont_);

    // A la izquierda, la raíz abierta; a la derecha, el motor, la configuración y el tiempo de frame.
    if (currentRoot_) {
      ImGui::Text(Strings::STATUS_PROJECT, currentRoot_->name.c_str());
      if (!view_.CurrentGame().empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled(Strings::STATUS_GAME, view_.CurrentGame().c_str());
      }
    } else {
      ImGui::TextUnformatted(Strings::STATUS_NO_PROJECT);
    }
    char engine[64], frame[32];
    std::snprintf(engine, sizeof(engine), Strings::STATUS_ENGINE, BuildInfo::EngineCommit());
    std::snprintf(frame, sizeof(frame), Strings::STATUS_FRAME, Milliseconds(frameMs_).c_str());
    const std::string right = std::string(engine) + "   " + BuildInfo::Configuration() + "   " + frame;
    ImGui::SameLine(std::max(0.f, ImGui::GetWindowSize().x - ImGui::CalcTextSize(right.c_str()).x - ImGui::GetStyle().FramePadding.x * 2.f));
    ImGui::TextDisabled("%s", right.c_str());

    ImGui::PopFont();
    ImGui::End();
  }

  // --- Juego de la raíz ----------------------------------------------------------------------------

  void EditorApp::StartGame() {
    // La escena de la sesión; sin ella, el único juego de la raíz o, con varios, el menú, como el juego independiente.
    const std::string first = !savedScene_.empty()        ? savedScene_
                              : view_.Games().size() == 1 ? view_.Games().front().id
                                                          : std::string("Menu"); // una escena que ya no existe acaba también en el menú
    // El motor abre Content/ desde el directorio de trabajo, como el juego independiente: tiene que ser la carpeta del editor.
    std::error_code ec;
    if (!std::filesystem::equivalent(std::filesystem::current_path(ec), options_.runDirectory, ec)) {
      LOG_WARNING("The working directory is not {}: the game reads Content/ from the working directory; start this editor from its folder",
                  Utf8(options_.runDirectory));
    }
    try {
      game_ = options_.game(*this, first);
    } catch (const std::exception &cause) {
      game_.reset();
      LOG_ERROR("{}: the game could not start: {}", Utf8(view_.Root()), cause.what()); // el editor sigue, sin vista de juego
      return;
    }
    if (game_) {
      lastViewGame_ = view_.CurrentGame();
      LOG_INFO("{}: game view started in '{}'", Utf8(view_.Root()), first);
    }
  }

  bool EditorApp::RouteToGame(std::uintptr_t window, const sf::Event &event) {
    const std::uintptr_t main = Viewports::WindowId(window_);
    // El motor espera el ratón en el área cliente de la principal, también si sale de otra ventana del editor.
    const ImVec2 origin = Viewports::ClientOrigin(window);
    const ImVec2 mainOrigin = Viewports::ClientOrigin(main);
    const sf::Event translated = ToTargetCoordinates(
        event, {static_cast<int>(std::lround(mainOrigin.x - origin.x)), static_cast<int>(std::lround(mainOrigin.y - origin.y))});
    const bool focusBefore = gameInput_.Focused();
    const GameRoute route = gameInput_.Route(event, OverView(window, translated), window == main);
    if (focusBefore != gameInput_.Focused()) {
      LOG_INFO(gameInput_.Focused() ? "Game focus: the game receives the keyboard and the mouse" : "Game focus: back to the editor");
    }
    if (route == GameRoute::Game || route == GameRoute::Both) {
      gameEvents_.push_back(translated);
    }
    return route == GameRoute::Editor || route == GameRoute::Both;
  }

  bool EditorApp::OverView(std::uintptr_t window, const sf::Event &event) const {
    if (!viewArea_.hovered || window != viewArea_.window) {
      return false; // otra ventana, o algo de Dear ImGui encima de la imagen (un menú, un panel flotante)
    }
    std::optional<sf::Vector2i> at;
    if (const auto *moved = event.getIf<sf::Event::MouseMoved>()) {
      at = moved->position;
    } else if (const auto *pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
      at = pressed->position;
    } else if (const auto *released = event.getIf<sf::Event::MouseButtonReleased>()) {
      at = released->position;
    } else if (const auto *wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
      at = wheel->position;
    } else if (const auto *touch = event.getIf<sf::Event::TouchBegan>()) {
      at = touch->position;
    }
    return at && static_cast<float>(at->x) >= viewArea_.min.x && static_cast<float>(at->y) >= viewArea_.min.y &&
           static_cast<float>(at->x) < viewArea_.max.x && static_cast<float>(at->y) < viewArea_.max.y;
  }

  void EditorApp::SyncGameSelection() {
    // El juego cambió de escena por su cuenta (un botón de su menú, la tecla M): el selector y los paneles de la raíz lo siguen.
    const std::string scene = game_->Scene();
    if (scene != lastScene_) {
      lastScene_ = scene;
      if (view_.Game(scene) != nullptr && view_.CurrentGame() != scene) {
        (void)view_.SelectGame(scene);
      }
      lastViewGame_ = view_.CurrentGame();
      return;
    }
    // La interfaz eligió otro juego (selector, Explorador, «Abrir juego»): el motor pasa a esa escena.
    if (view_.CurrentGame() != lastViewGame_) {
      lastViewGame_ = view_.CurrentGame();
      if (!lastViewGame_.empty() && lastViewGame_ != scene && game_->ChangeScene(lastViewGame_)) {
        LOG_INFO("Game view: changing to '{}'", lastViewGame_);
      }
    }
  }

  void EditorApp::ChooseScene(const std::string &scene) {
    if (!game_) {
      return;
    }
    if (view_.Game(scene) != nullptr) {
      (void)view_.SelectGame(scene); // Explorador, Contenido y Detalles siguen al juego elegido
      lastViewGame_ = scene; // ya atendido: SyncGameSelection no lo vuelve a pedir
    }
    // Aunque ya fuera el juego activo de la raíz: el motor puede estar en el menú tras Detener o la tecla M.
    if (scene != game_->Scene() && game_->ChangeScene(scene)) {
      LOG_INFO("Game view: changing to '{}'", scene);
    }
  }

  void EditorApp::UpdateGameCursor() {
    // Sobre la vista y con foco de juego manda la escena; si oculta su cursor o captura el ratón, no se ve ninguno.
    // La vista puede estar en un panel fuera de la principal: el cursor se oculta en la ventana que la muestra.
    // Con el ratón encerrado en la imagen también en sus bordes, donde Dear ImGui ve el borde del panel y no la imagen.
    const bool over = viewArea_.hovered || confinedTo_.has_value();
    const std::uintptr_t hideIn = gameInput_.Focused() && over && game_->CursorHidden() ? viewArea_.window : 0;
    if (hideIn != cursorHiddenIn_) {
      SetCursorVisible(cursorHiddenIn_, true);
      SetCursorVisible(hideIn, false);
      cursorHiddenIn_ = hideIn;
    }
  }

  void EditorApp::SetCursorVisible(std::uintptr_t window, bool visible) {
    if (window == 0) {
      return;
    }
    if (window == Viewports::WindowId(window_)) {
      window_.setMouseCursorVisible(visible);
    } else {
      Viewports::SetCursorVisible(window, visible); // si el panel ya no existe, no queda cursor que mostrar
    }
  }

  void EditorApp::UpdateMouseConfinement() {
    // El ratón que encierra la escena queda dentro de la imagen de la vista, esté en la principal o en un panel suelto.
    std::optional<ScreenRect> area;
    if (game_->MouseConfined() && gameInput_.Focused() && viewArea_.window != 0) {
      const ScreenRect main = Platform::ClientArea(Native(window_));
      area = ScreenRect{main.x + static_cast<int>(std::lround(viewArea_.min.x)), main.y + static_cast<int>(std::lround(viewArea_.min.y)),
                        static_cast<int>(std::lround(viewArea_.max.x - viewArea_.min.x)),
                        static_cast<int>(std::lround(viewArea_.max.y - viewArea_.min.y))};
    }
    if (area != confinedTo_) {
      ConfineCursor(area);
    }
  }

  void EditorApp::ConfineCursor(const std::optional<ScreenRect> &area) {
    confinedTo_ = area;
    if (options_.confineCursor) {
      options_.confineCursor(area); // la prueba anota el rectángulo: el ratón de quien usa el equipo no se encierra
    } else {
      Platform::ConfineCursor(area);
    }
  }

  void EditorApp::ReportViewArea(const ImGuiViewport &viewport, ImVec2 min, ImVec2 size, bool hovered) {
    const std::uintptr_t main = Viewports::WindowId(window_);
    const std::uintptr_t window = Viewports::Active() && viewport.ID != ImGui::GetMainViewport()->ID ? Viewports::WindowOf(viewport) : main;
    if (window == 0) {
      return; // su ventana todavía no existe: el próximo frame
    }
    // La superficie se expresa en el área cliente de la principal, aunque la imagen esté en otra ventana.
    const ImVec2 mainOrigin = Viewports::ClientOrigin(main);
    drawnArea_.window = window;
    drawnArea_.min = ImVec2(min.x - mainOrigin.x, min.y - mainOrigin.y);
    drawnArea_.max = ImVec2(drawnArea_.min.x + size.x, drawnArea_.min.y + size.y);
    drawnArea_.hovered = hovered;
    if (game_) {
      game_->SetSurface({{static_cast<int>(std::lround(drawnArea_.min.x)), static_cast<int>(std::lround(drawnArea_.min.y))},
                         {static_cast<unsigned>(std::max(1L, std::lround(size.x))), static_cast<unsigned>(std::max(1L, std::lround(size.y)))}});
    }
  }

  float EditorApp::DrawPlayBar() {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    const ImGuiStyle &style = ImGui::GetStyle();
    ImGui::PushFont(contentFont_); // sus botones llevan la fuente de contenido: el alto se mide con ella
    const float height = ImGui::GetFrameHeight() + style.FramePadding.y * 2.f;
    ImGui::PopFont();
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + menuBarHeight_));
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, height));
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.f, 1.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.FramePadding.x * 2.f, style.FramePadding.y));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    ImGui::Begin("##AePlayBar", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
    ImGui::PushFont(contentFont_);

    // Jugar, Pausa, Paso y Detener: lo que no tiene sentido en el estado actual se ve apagado.
    const PlaybackState state = game_->Playback();
    const auto button = [this](const char *label, const char *id, bool enabled) {
      ImGui::BeginDisabled(!enabled);
      const bool pressed = ImGui::Button(label);
      ImGui::EndDisabled();
      probe_.MarkLastItem(id);
      ImGui::SameLine();
      return pressed;
    };
    if (button(Strings::PLAY_PLAY, "play.play", state != PlaybackState::Playing)) {
      game_->Play();
    }
    if (button(Strings::PLAY_PAUSE, "play.pause", state == PlaybackState::Playing)) {
      game_->Pause();
    }
    if (button(Strings::PLAY_STEP, "play.step", true)) {
      game_->Step();
    }
    if (button(Strings::PLAY_STOP, "play.stop", state != PlaybackState::Stopped)) {
      game_->Stop();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(state == PlaybackState::Playing  ? Strings::PLAY_STATE_PLAYING
                           : state == PlaybackState::Paused ? Strings::PLAY_STATE_PAUSED
                                                            : Strings::PLAY_STATE_STOPPED);
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    // Selector de juego: el menú del motor y los juegos de la raíz; sigue a la escena aunque la cambie el juego.
    const std::string scene = game_->Scene();
    const auto title = [](const AeProject::Descriptor &game) { return game.menu.title.empty() ? game.id : game.menu.title; }; // los ocultos pueden no tenerlo
    const AeProject::Descriptor *current = view_.Game(scene);
    ImGui::TextUnformatted(Strings::PLAY_GAME);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(220.f * scale_);
    const bool open = ImGui::BeginCombo("##game", current != nullptr ? title(*current).c_str() : Strings::PLAY_MENU, ImGuiComboFlags_HeightLarge);
    probe_.MarkLastItem("play.game");
    if (open) {
      if (ImGui::Selectable(Strings::PLAY_MENU, scene == "Menu")) {
        ChooseScene("Menu");
      }
      probe_.MarkLastItem("play.game.Menu");
      for (const AeProject::Descriptor &game : view_.Games()) {
        if (ImGui::Selectable((title(game) + "  (" + game.id + ")").c_str(), game.id == scene)) {
          ChooseScene(game.id);
        }
        probe_.MarkLastItem("play.game." + game.id);
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(viewMaximized_ ? Strings::PLAY_RESTORE : Strings::PLAY_MAXIMIZE)) {
      viewMaximized_ = !viewMaximized_;
    }
    probe_.MarkLastItem("play.maximize");
    ImGui::SameLine();
    DrawViewMenu();
    // Estado de la compilación: el detalle está en el panel Compilación.
    if (build_.State() == BuildState::Running) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", Strings::PLAY_BUILD_RUNNING);
    } else if (build_.State() == BuildState::Failed) {
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.f, 0.45f, 0.4f, 1.f), "%s", Strings::PLAY_BUILD_FAILED);
    }

    // A la derecha si cabe, quién tiene el teclado y cómo devolverlo.
    const char *focus = gameInput_.Focused() ? Strings::PLAY_FOCUS_GAME : Strings::PLAY_FOCUS_EDITOR;
    ImGui::SameLine();
    const float right = ImGui::GetWindowSize().x - style.FramePadding.x * 2.f - ImGui::CalcTextSize(focus).x;
    if (right > ImGui::GetCursorPosX()) {
      ImGui::SetCursorPosX(right);
    }
    ImGui::TextDisabled("%s", focus);

    ImGui::PopFont();
    ImGui::End();
    return height;
  }

  void EditorApp::DrawViewMenu() {
    if (ImGui::Button(Strings::PLAY_VIEW)) {
      ImGui::OpenPopup("##AeViewMenu");
    }
    probe_.MarkLastItem("play.view");
    if (!ImGui::BeginPopup("##AeViewMenu")) {
      return;
    }
    EngineContext &engine = game_->Context();
    // La política de render que pidió la escena, por la API pública: vuelve a su valor al cambiar de escena.
    RenderPolicy policy = engine.renderer.GetPolicy();
    bool changed = ImGui::Checkbox(Strings::VIEW_EFFECTS, &policy.effects);
    probe_.MarkLastItem("play.view.effects");
    changed = ImGui::Checkbox(Strings::VIEW_SMOOTH, &policy.smooth) || changed;
    probe_.MarkLastItem("play.view.smooth");
    changed = ImGui::Checkbox(Strings::VIEW_INTEGER, &policy.integerScale) || changed;
    probe_.MarkLastItem("play.view.integer");
    if (changed) {
      engine.renderer.SetPolicy(policy);
    }
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.f);
    ImGui::TextDisabled("%s", Strings::VIEW_POLICY_HELP);
    ImGui::PopTextWrapPos();
    ImGui::Separator();
    if (ImGui::MenuItem(Strings::VIEW_SCREENSHOT)) {
      engine.screenshot.Take(); // como F12: la textura del juego, sin la interfaz del editor, en Content/Screenshots
    }
    probe_.MarkLastItem("play.view.screenshot");
    if (ImGui::MenuItem(Strings::VIEW_DIAGNOSTIC)) {
      CopyText(Diagnostic());
    }
    probe_.MarkLastItem("play.view.diagnostic");
    ImGui::EndPopup();
  }

  void EditorApp::CopyText(const std::string &text) {
    if (options_.copyText) {
      options_.copyText(text);
    } else if (game_) {
      game_->Context().clipboard.SetString(sf::String::fromUtf8(text.begin(), text.end())); // ClipboardManager
    } else {
      ImGui::SetClipboardText(text.c_str());
    }
  }

  std::string EditorApp::Diagnostic() const {
    // En inglés, como el registro: es lo que se pega en un informe de fallo.
    const auto milliseconds = [](float value) { return std::format("{:.2f} ms", value); };
    std::string text = std::format("AwesomeEngine editor diagnostic\nEngine: {} ({})\n", BuildInfo::EngineCommit(), BuildInfo::Configuration());
    if (currentRoot_) {
      text += std::format("Root: {}\n", Utf8(currentRoot_->path));
    }
    if (game_) {
      const PlaybackState state = game_->Playback();
      text += std::format("Scene: {} ({})\n", game_->Scene(),
                          state == PlaybackState::Playing  ? "playing"
                          : state == PlaybackState::Paused ? "paused"
                                                           : "stopped");
      if (const std::optional<PresentationSurface> surface = game_->Surface()) {
        text += std::format("Surface: {}x{} at ({}, {})\n", surface->size.x, surface->size.y, surface->position.x, surface->position.y);
      }
      const RenderPolicy policy = game_->Context().renderer.GetPolicy();
      text += std::format("Render policy: effects {}, smooth {}, integer scale {}\n", policy.effects, policy.smooth, policy.integerScale);
      text += std::format("Game focus: {}; mouse confined: {}\n", gameInput_.Focused(), game_->MouseConfined());
      text += std::format("Game cost (Update + Compose): p50 {}, p95 {}\n", milliseconds(gameCost_.Percentile(0.5f)), milliseconds(gameCost_.Percentile(0.95f)));
    }
    text += std::format("Editor frame: p50 {}, p95 {} over {} frames\n", milliseconds(editorFrames_.Percentile(0.5f)), milliseconds(editorFrames_.Percentile(0.95f)),
                        editorFrames_.Count());
    text += std::format("Content/Config.json at start: {} issue(s)\n", gConfig.issues.size());
    for (const std::string &issue : gConfig.issues) {
      text += "  " + issue + "\n";
    }
    return text;
  }

  void EditorApp::ResetPerformance() {
    editorFrames_.Reset();
    gameCost_.Reset();
  }

  void EditorApp::DrawMaximizedView(float top, float statusHeight) {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y + top));
    ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, std::max(1.f, viewport->Size.y - top - statusHeight)));
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::Begin("##AeGameMaximized", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(3);
    ImGui::PushFont(contentFont_);
    DrawGameView(*this, probe_);
    ImGui::PopFont();
    ImGui::End();
  }

  void EditorApp::DrawSaveLayoutDialog() {
    const std::string title = std::string(Strings::LAYOUT_SAVE_TITLE) + SAVE_LAYOUT_DIALOG;
    if (openSaveLayout_) {
      openSaveLayout_ = false;
      layoutName_.clear();
      layoutSaveFailed_ = false;
      layoutChecked_.clear();
      layoutExists_ = false;
      ImGui::OpenPopup(title.c_str());
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      return;
    }
    ImGui::PushFont(contentFont_);
    ImGui::TextUnformatted(Strings::LAYOUT_NAME);
    if (ImGui::IsWindowAppearing()) {
      ImGui::SetKeyboardFocusHere(); // se puede escribir el nombre sin tocar el ratón
    }
    ImGui::SetNextItemWidth(360.f * scale_);
    const bool entered = ImGui::InputText("##layout-name", &layoutName_, ImGuiInputTextFlags_EnterReturnsTrue);
    probe_.MarkLastItem("layout.name");

    const std::string name = Trimmed(layoutName_);
    const LayoutNameProblem problem = CheckLayoutName(name);
    if (name != layoutChecked_) { // el disco solo se consulta cuando cambia lo escrito
      layoutChecked_ = name;
      layoutExists_ = problem == LayoutNameProblem::None && layouts_.Exists(name);
      layoutSaveFailed_ = false;
    }
    const char *message = "";
    if (layoutSaveFailed_) {
      message = Strings::LAYOUT_NOT_SAVED;
    } else if (problem == LayoutNameProblem::TooLong) {
      message = Strings::LAYOUT_NAME_TOO_LONG;
    } else if (problem == LayoutNameProblem::InvalidCharacter) {
      message = Strings::LAYOUT_NAME_INVALID;
    } else if (problem == LayoutNameProblem::Empty) {
      message = Strings::LAYOUT_NAME_EMPTY;
    } else if (layoutExists_) {
      message = Strings::LAYOUT_EXISTS;
    }
    ImGui::TextDisabled("%s", message); // siempre ocupa una línea: el diálogo no cambia de tamaño al escribir

    ImGui::BeginDisabled(problem != LayoutNameProblem::None);
    const bool pressed = ImGui::Button(layoutExists_ ? Strings::LAYOUT_REPLACE : Strings::LAYOUT_SAVE);
    probe_.MarkLastItem("layout.save");
    ImGui::EndDisabled();
    if ((pressed || entered) && problem == LayoutNameProblem::None) {
      if (SaveLayoutAs(name)) {
        ImGui::CloseCurrentPopup();
      } else {
        layoutSaveFailed_ = true;
      }
    }
    ImGui::SameLine();
    if (ImGui::Button(Strings::CANCEL)) {
      ImGui::CloseCurrentPopup();
    }
    probe_.MarkLastItem("layout.cancel");
    ImGui::PopFont();
    ImGui::EndPopup();
  }

  void EditorApp::DrawAboutDialog() {
    const std::string title = std::string(Strings::ABOUT_TITLE) + ABOUT_DIALOG;
    if (openAbout_) {
      openAbout_ = false;
      ImGui::OpenPopup(title.c_str());
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      return;
    }
    ImGui::TextUnformatted(Strings::ABOUT_PRODUCT); // con la fuente de títulos
    ImGui::PushFont(contentFont_);
    ImGui::Text(Strings::ABOUT_COMMIT, BuildInfo::EngineCommit());
    ImGui::Text(Strings::ABOUT_CONFIGURATION, BuildInfo::Configuration());
    ImGui::SeparatorText(Strings::ABOUT_LIBRARIES);
    for (const std::string &library : BuildInfo::Libraries()) {
      ImGui::BulletText("%s", library.c_str());
    }
    ImGui::SeparatorText(Strings::ABOUT_FONTS);
    ImGui::BulletText("%s", Strings::ABOUT_FONT_TITLES);
    ImGui::BulletText("%s", Strings::ABOUT_FONT_CONTENT);
    ImGui::Spacing();
    if (ImGui::Button(Strings::CLOSE)) {
      ImGui::CloseCurrentPopup();
    }
    probe_.MarkLastItem("about.close");
    ImGui::PopFont();
    ImGui::EndPopup();
  }

  Layout EditorApp::CaptureLayout() const {
    Layout layout;
    layout.workspace = WorkspaceId(workspace_);
    for (const PanelState &state : panels_) {
      layout.panels[state.panel->Info().id] = state.open;
    }
    std::size_t size = 0;
    const char *settings = ImGui::SaveIniSettingsToMemory(&size);
    layout.imgui.assign(settings, size);
    if (Viewports::Active()) {
      layout.monitors = AnchorPanels(layout.imgui, Viewports::Monitors()); // en qué monitor vive cada panel que salió
    }
    return layout;
  }

  ScreenRect EditorApp::MainScreenRect() const {
    if (Platform::IsMinimized(Native(window_))) {
      return {}; // minimizada, Windows la pone muy lejos de la pantalla; oculta (con el gestor delante) conserva su sitio
    }
    return Platform::ClientArea(Native(window_));
  }

  void EditorApp::ApplyLayout(const Layout &layout) {
    workspace_ = WorkspaceFromId(layout.workspace);
    OpenWorkspacePanels(); // un panel que la distribución no conoce queda como en su espacio de trabajo
    for (PanelState &state : panels_) {
      if (const auto saved = layout.panels.find(state.panel->Info().id); saved != layout.panels.end()) {
        state.open = saved->second && (!state.panel->Info().needsRoot || view_.IsOpen()); // sin raíz no hay nada que mostrar
      }
    }
    // Los paneles que vivían fuera vuelven a su monitor; si ya no está y quedaban fuera de todos, a la ventana principal.
    std::string imgui = layout.imgui;
    if (Viewports::Active()) {
      PanelPlacement placement = PlacePanels(layout.imgui, layout.monitors, Viewports::Monitors(), MainScreenRect());
      for (const std::string &panel : placement.moved) {
        LOG_INFO("Layout: {} is back on its monitor, which changed place or size", panel);
      }
      for (const std::string &panel : placement.returned) {
        LOG_INFO("Layout: {} was on a monitor that is not connected; it is now inside the main window", panel);
      }
      imgui = std::move(placement.imgui);
    }
    // Sustituye los nodos de acoplamiento y recoloca las ventanas.
    // Si el texto no trae el área de acoplamiento, DrawDockSpace construye la predeterminada: el editor nunca queda vacío.
    ImGui::LoadIniSettingsFromMemory(imgui.c_str(), imgui.size());
    resetLayout_ = false;
    sessionDirty_ = true;
  }

  void EditorApp::SaveSession() {
    sessionDirty_ = false;
    sessionClock_.restart();
    if (!persistent_ || !sessionWritable_ || !imgui_) {
      return;
    }
    Session session;
    session.layout = CaptureLayout();
    session.window = {normalSize_.x, normalSize_.y, Platform::IsMaximized(Native(window_))};
    session.scene = game_ ? game_->Scene() : savedScene_; // «Compilar y reabrir» vuelve a la misma escena
    const DocumentResult result = layouts_.SaveSession(session);
    Report(result, "session");
    if (!result) {
      sessionWritable_ = false; // un solo aviso: no se reintenta en cada frame
      LOG_WARNING("The window layout of this session will not be saved");
    }
  }

  void EditorApp::SavePreferences() {
    if (persistent_) {
      Report(preferencesStore_.Save(preferences_.Value()), "preferences");
    }
  }

  void EditorApp::Report(const DocumentResult &result, const char *what) {
    switch (result.status) {
    case DocumentStatus::Ok:
      if (!result.message.empty()) {
        LOG_WARNING("{}", result.message); // por ejemplo, dónde quedó el archivo que no se entendía
      }
      break;
    case DocumentStatus::Missing:
      break; // lo normal en el primer arranque
    case DocumentStatus::Damaged:
      LOG_WARNING("Damaged {} file, kept as it is: {}", what, result.message);
      break;
    case DocumentStatus::FutureVersion:
      LOG_WARNING("Newer {} file, kept as it is: {}", what, result.message);
      break;
    case DocumentStatus::IoError:
    case DocumentStatus::Invalid:
      LOG_ERROR("The {} could not be read or saved: {}", what, result.message);
      break;
    }
  }

  EditorApp::PanelState *EditorApp::FindPanel(std::string_view id) {
    const auto found = std::ranges::find_if(panels_, [id](const PanelState &state) { return id == state.panel->Info().id; });
    return found != panels_.end() ? &*found : nullptr;
  }

  const EditorApp::PanelState *EditorApp::FindPanel(std::string_view id) const {
    const auto found = std::ranges::find_if(panels_, [id](const PanelState &state) { return id == state.panel->Info().id; });
    return found != panels_.end() ? &*found : nullptr;
  }

  std::filesystem::path EditorApp::RunPath(const char *relative) const { return options_.runDirectory / relative; }

  void EditorApp::Shutdown() {
    if (imgui_) {
      if (started_) {
        SaveSession(); // con Dear ImGui todavía vivo: la distribución sale de él
      }
      if (confinedTo_) {
        ConfineCursor(std::nullopt); // el ratón no se queda encerrado donde estaba la vista
      }
      game_.reset(); // el motor antes que la ventana que le prestó el editor
      Viewports::Shutdown(); // primero las ventanas de los paneles, que tienen por dueña a la principal
      ImGui::SFML::Shutdown();
      imgui_ = false;
    }
    if (window_.isOpen()) {
      window_.close();
    }
    cursor_.reset(); // después de cerrar la ventana que lo usaba
    capture_.reset();
    started_ = running_ = false;
  }
} // namespace AeEditor
