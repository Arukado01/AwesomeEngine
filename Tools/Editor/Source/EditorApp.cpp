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
    constexpr sf::Vector2u MINIMUM_WINDOW{800, 500}; // por debajo los menús y paneles no caben
    constexpr float TITLE_FONT_SIZE = 16.f; // píxeles a escala 1
    constexpr float CONTENT_FONT_SIZE = 16.f;
    constexpr float SESSION_SAVE_SECONDS = 2.f; // guarda la sesión como mucho una vez en este tiempo
    constexpr int BACKGROUND_FRAME_MS = 40; // pausa por frame sin foco ni ratón
    constexpr int HIDDEN_FRAME_MS = 16; // frame mínimo con la principal oculta
    constexpr int MIN_FRAME_MS = 4; // tope de unos 250 fps si el compositor no espera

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

    // HWND en Windows, nada en los demás sistemas.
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

    // Color como 0xRRGGBB sin alfa para la barra del sistema.
    std::uint32_t Rgb(const ImVec4 &color) {
      const auto channel = [](float value) { return static_cast<std::uint32_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f)); };
      return channel(color.x) << 16 | channel(color.y) << 8 | channel(color.z);
    }

    // Tema oscuro con los grises del motor y acento lila.
    ImGuiStyle BaseStyle() {
      ImGuiStyle style;
      ImGui::StyleColorsDark(&style);
      style.WindowRounding = 0.f; // paneles sin esquinas redondas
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
      // El lila de Icon.png marca lo activo.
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

    // Tiempo de frame con coma decimal, como «1,3».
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
      // Content/ y EditorAssets/ junto al ejecutable, arranca desde donde sea.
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
    state.window = std::string(info.title) + "###" + info.id; // tras ### va la identidad, el título puede cambiar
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

    // Gestor con las raíces y el catálogo de este motor.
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
    projectsOpen_ = options_.showProjects && !IsRootEditor(); // el editor de una raíz arranca sin el gestor
    // Raíz con el mismo catálogo y base del motor en lectura.
    view_.Configure(projects_->Catalog(), projects_->BuildOptions(),
                    options_.engine.engineDir.empty() ? std::filesystem::path() : options_.engine.engineDir / "Content");
    // Avisa desde el inicio si faltan cmake, ninja o compilador.
    missingTools_ = MissingTools();
    if (!missingTools_.empty()) {
      std::string tools;
      for (const std::string &tool : missingTools_) {
        tools += (tools.empty() ? "" : ", ") + tool;
      }
      LOG_WARNING("Not found in PATH: {}; building from the editor needs CMake 3.28+, Ninja and a C++20 compiler (README, Requirements)", tools);
    }
    // Lee el manifiesto ya, pero solo descarga si se pide.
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
      OpenRoot(options_.root); // antes de la sesión, para que existan sus paneles
    }
    if (projectsOpen_ && Viewports::Active()) {
      // Al arrancar solo se ve el gestor en su ventana.
      window_.setVisible(false);
      mainHidden_ = true;
    }
    if (restored) {
      ApplyLayout(session.layout);
      savedScene_ = session.scene;
    } else {
      resetLayout_ = true; // primer arranque o sesión inservible, la predeterminada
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
    const sf::Clock frameStart; // duración del frame para el ritmo con la principal oculta
    PumpEvents();
    if (!running_) {
      return false;
    }
    ApplyPending();

    ImGuiIO &io = ImGui::GetIO();
    const sf::Vector2u size = window_.getSize();
    // SFML guarda el tamaño al minimizar, se pregunta a la ventana.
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
    // Foco si alguna ventana está delante, sin eventos de foco.
    const bool focused = options_.focus ? *options_.focus : (Viewports::Active() ? Viewports::AppFocused() : window_.hasFocus());
    input_.Focus(focused, io);
    // El juego recibe eventos y superficie antes de la interfaz.
    if (game_) {
      game_->SetAppFocus(focused);
      game_->SetGameFocus(gameInput_.Focused());
      game_->SetPauseWithoutGameFocus(preferences_.Value().pauseWithoutGameFocus);
      game_->BeginFrame(gameEvents_);
      gameEvents_.clear();
      if (game_->TakeMaximizeRequest()) {
        viewMaximized_ = !viewMaximized_; // Alt+Enter maximiza la vista sin recrear la ventana
      }
    }
    // Ventana bajo el ratón, real o del último punto.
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
      const sf::Clock gameClock; // coste de CPU del juego para Rendimiento
      game_->Update();
      if (!minimized && drawnArea_.window != 0) {
        game_->Compose(); // antes de ImGui para mostrar la imagen de este frame
      }
      gameCost_.Add(gameClock.getElapsedTime().asSeconds() * 1000.f);
      if (drawnArea_.window == 0 && gameInput_.Focused()) {
        gameInput_.SetFocus(false); // vista cerrada u oculta, el foco vuelve al editor
      }
      viewArea_ = drawnArea_;
      UpdateGameCursor();
      UpdateMouseConfinement();
    }
    UpdateCursorShape(); // con la interfaz hecha, ImGui sabe qué forma pide
    probe_.EndFrame();

    if (minimized) {
      ImGui::Render(); // cierra el frame sin dibujar ni presentar
      Viewports::RenderSecondary(); // los paneles de fuera se ocultan con la principal
    } else {
      window_.clear(sf::Color(20, 20, 20));
      ImGui::SFML::Render(window_); // la principal sigue con ImGui-SFML
      Viewports::RenderSecondary(); // después, cada panel desacoplado en su propia ventana
      window_.display();
    }

    if (io.WantSaveIniSettings) { // ImGui avisa de un cambio de posición o acoplamiento
      io.WantSaveIniSettings = false;
      sessionDirty_ = true;
    }
    if (sessionDirty_ && sessionClock_.getElapsedTime().asSeconds() >= SESSION_SAVE_SECONDS) {
      SaveSession(); // sin esperar a salir, por si se cierra mal
    }
    const bool background = !focused && !input_.MouseOverEditor();
    if (background) {
      sf::sleep(sf::milliseconds(BACKGROUND_FRAME_MS)); // en segundo plano no hace falta el ritmo de pantalla
    } else if (mainHidden_) {
      // Con solo el gestor, el editor marca unos 60 fps.
      if (options_.verticalSync) {
        const sf::Time spent = frameStart.getElapsedTime();
        if (spent < sf::milliseconds(HIDDEN_FRAME_MS)) {
          sf::sleep(sf::milliseconds(HIDDEN_FRAME_MS) - spent);
        }
      }
    } else if (minimized) {
      sf::sleep(sf::milliseconds(20)); // sin presentar, la sincronía vertical no frena el bucle
    } else if (presentPacing_) {
      // Duerme hasta la composición, con tope si no la hay.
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
      state->open = open; // ImGui conserva su nodo y vuelve al mismo sitio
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
      std::filesystem::create_directories(layouts_.SessionFile().parent_path(), ec); // sessions/ guarda aparte la de cada raíz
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
      // Cada archivo ilegible se avisa una vez por sesión.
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
    // Espera al compositor, que duerme, en vez de al controlador.
    presentPacing_ = options_.verticalSync && Platform::WaitForPresent();
    window_.setVerticalSyncEnabled(options_.verticalSync && !presentPacing_);
    window_.setKeyRepeatEnabled(true); // los campos de texto repiten al mantener una tecla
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
    io.IniFilename = nullptr; // distribución en la carpeta del editor, sin imgui.ini
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange; // el editor pone el cursor del motor o la flecha
    io.ConfigWindowsMoveFromTitleBarOnly = true; // solo se mueve por su título o pestaña
    // ImGui-SFML cree tener foco, el real lo decide el editor.
    ImGui::SFML::ProcessEvent(window_, sf::Event::FocusGained{});
    baseStyle_ = BaseStyle();
    probe_.Enable(options_.probeWidgets);
    if (options_.viewports && Viewports::Supported()) {
      Viewports::Options viewports;
      viewports.activate = options_.activateWindows;
      viewports.onDestroy = [this](std::uintptr_t window) { input_.WindowClosed(window, ImGui::GetIO()); }; // ya no tiene el ratón encima
      if (Viewports::Init(window_, viewports)) {
        baseStyle_.Colors[ImGuiCol_PopupBg].w = 1.f; // sin transparencia en ventanas del sistema
        LOG_INFO("Editor panels can leave the main window");
      } else {
        LOG_WARNING("Editor panels cannot leave the main window: the window class could not be registered");
      }
    }
    DressTitleBars();
    LOG_INFO("Title bar: {}", titleBarPainted_ ? "in the editor colours" : "dark, as this Windows does not let the editor choose its colour");
    return true;
  }

  void EditorApp::DressTitleBars() {
    // La barra de título copia los colores del menú.
    const std::uint32_t background = Rgb(baseStyle_.Colors[ImGuiCol_MenuBarBg]);
    const std::uint32_t text = Rgb(baseStyle_.Colors[ImGuiCol_Text]);
    titleBarPainted_ = Platform::PaintTitleBar(Native(window_), background, text);
    if (const CursorImage *image = Cursor()) {
      (void)Platform::SetTitleBarCursor(Native(window_), image->pixels.data(), image->size.x, image->size.y, image->hotspot.x, image->hotspot.y);
    }
    sf::Image icon; // logo de la principal también en ventanas con marco
    const bool logo = icon.loadFromFile(RunPath(ENGINE_ICON));
    Viewports::SetTitleBar(background, text, Cursor(), logo ? &icon : nullptr);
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
    // Latin-1 con tildes, eñe y signos de apertura.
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
    // Relidux en menús y títulos, la de interfaz en paneles.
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
    // Antes de soltar el anterior, nunca hay cursor destruido.
    window_.setMouseCursor(*cursor);
    Viewports::SetCursor(&*cursor);
    cursor_ = std::move(cursor);
    cursorImage_ = std::move(image);
    window_.setMouseCursor(*cursor_);
    Viewports::SetCursor(&*cursor_); // también para las ventanas de panel que se creen después
    cursorShape_ = -1; // todas las ventanas tienen ya el cursor del motor
    DressTitleBars(); // barras de título con el cursor nuevo
  }

  void EditorApp::UpdateCursorShape() {
    // Solo flechas de redimensionar, si no el cursor del motor.
    constexpr std::array<std::pair<ImGuiMouseCursor, sf::Cursor::Type>, 5> SIZES{{
        {ImGuiMouseCursor_ResizeEW, sf::Cursor::Type::SizeHorizontal},
        {ImGuiMouseCursor_ResizeNS, sf::Cursor::Type::SizeVertical},
        {ImGuiMouseCursor_ResizeNWSE, sf::Cursor::Type::SizeTopLeftBottomRight},
        {ImGuiMouseCursor_ResizeNESW, sf::Cursor::Type::SizeBottomLeftTopRight},
        {ImGuiMouseCursor_ResizeAll, sf::Cursor::Type::SizeAll},
    }};
    const ImGuiMouseCursor wanted = ImGui::GetMouseCursor();
    int shape = -1;
    for (std::size_t i = 0; i < SIZES.size(); ++i) {
      shape = SIZES[i].first == wanted ? static_cast<int>(i) : shape;
    }
    if (shape == cursorShape_) {
      return;
    }
    if (shape >= 0 && !sizeCursors_[static_cast<std::size_t>(shape)]) {
      sizeCursors_[static_cast<std::size_t>(shape)] = sf::Cursor::createFromSystem(SIZES[static_cast<std::size_t>(shape)].second);
    }
    const std::optional<sf::Cursor> &chosen = shape >= 0 ? sizeCursors_[static_cast<std::size_t>(shape)] : cursor_;
    if (!chosen) {
      return; // sin esa flecha o cursor, se queda el actual
    }
    window_.setMouseCursor(*chosen);
    Viewports::SetCursor(&*chosen);
    cursorShape_ = shape;
  }

  void EditorApp::OpenWorkspacePanels() {
    for (PanelState &state : panels_) {
      const PanelInfo &info = state.panel->Info();
      state.open = (info.workspaces & WorkspaceBit(workspace_)) != 0 && (!info.needsRoot || view_.IsOpen());
    }
  }

  void EditorApp::PumpEvents() {
    const std::uintptr_t main = Viewports::WindowId(window_);
    // La principal bombea mensajes y luego se vacía cada panel.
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
      return; // en pruebas, el ratón y teclado reales no cuentan
    }
    // Pulsar en la principal captura el ratón, como los paneles.
    if (event.is<sf::Event::MouseButtonPressed>() && window == Viewports::WindowId(window_)) {
      Platform::HoldMouse(Native(window_));
    }
    if (game_ && !RouteToGame(window, event)) {
      return; // solo para el juego o para nadie
    }
    if (event.is<sf::Event::FocusGained>() || event.is<sf::Event::FocusLost>() || event.is<sf::Event::Closed>() || event.is<sf::Event::Resized>()) {
      return; // el foco se decide una vez por frame
    }
    // Coordenadas de cliente con una ventana o de pantalla con varias.
    if (input_.Mouse(event, window, Viewports::ClientOrigin(window), ImGui::GetIO())) {
      return;
    }
    if (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() || event.is<sf::Event::TextEntered>()) {
      ImGui::SFML::ProcessEvent(window_, event); // de ImGui-SFML solo se usa la tabla de teclas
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
    // Recoge la salida de la compilación y mira si terminó.
    const BuildState before = build_.State();
    build_.Update();
    if (before == BuildState::Running && build_.State() != BuildState::Running) {
      LOG_INFO("{}: build step finished with code {}", Utf8(build_.Root()), build_.ExitCode());
      if (build_.State() == BuildState::Succeeded) {
        view_.RequestRefresh(); // la configuración y la compilación crean archivos en la raíz
      }
    }
    // Editores de raíz del gestor, con compilación y reapertura.
    if (!IsRootEditor()) {
      rootEditors_.Update();
      if (rootEditors_.TakeReopenStarted() && !projectsOpen_) {
        serving_ = false;
        OpenProjects(false); // la reapertura se ve compilar en la ventana del gestor
        if (mainHidden_ && !Viewports::Active()) {
          window_.setVisible(true); // sin varias ventanas, el gestor va en la principal
          mainHidden_ = false;
        }
      }
      if (serving_ && !rootEditors_.AnyOpen() && !rootEditors_.Busy()) {
        running_ = false; // ya no queda ningún editor de raíz que reabrir
      }
    }
    // La muestra termina comprobada, validada y registrada.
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
    // Relee lo que un panel cambió en el frame anterior.
    (void)view_.RefreshIfRequested();
    // Cada dos segundos se mira si cambió la raíz.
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
      options_.adjustBuild(settings); // en pruebas, simulador de CMake u otro PATH
    }
    return settings;
  }

  bool EditorApp::StartBuild(BuildAction action, const std::string &configuration) {
    if (!view_.IsOpen()) {
      return false;
    }
    BuildSettings settings = MakeBuildSettings(configuration);
    // Con el editor de raíz abierto, solo compila el juego.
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
    // Descargar confirma la carpeta de proyectos donde quedará.
    const std::filesystem::path folder = SamplesProjectsFolder();
    if (preferences_.Value().projectsFolder.empty()) {
      preferences_.SetProjectsFolder(folder);
    }
    SampleSettings settings;
    settings.script = options_.engine.engineDir / "Tools" / "Editor" / "Scripts" / "FetchSample.cmake";
    if (options_.adjustSamples) {
      options_.adjustSamples(settings); // en pruebas, simulador de descarga u otro PATH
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
    // Abierta aquí o en otro editor que comparta carpeta.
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
        state.front = true; // al abrir la raíz se ven sus paneles
      }
    }
  }

  bool EditorApp::OpenInCodeEditor(const std::filesystem::path &file, int line) {
    if (options_.openFile) {
      return options_.openFile(file, line); // en pruebas no se lanza ningún programa
    }
    const bool opened = Platform::OpenInEditor(preferences_.Value().codeEditor, file, line);
    if (!opened) {
      LOG_WARNING("{}: it could not be opened in the code editor (Preferences: code editor)", Utf8(file));
    }
    return opened;
  }

  std::optional<std::filesystem::path> EditorApp::PickFile(void *owner, const std::string &title) {
    if (options_.pickFile) {
      return options_.pickFile(title); // en pruebas no se abre ningún diálogo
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
    // Todos los juegos de la raíz, con botón o sin él.
    for (const AeProject::Descriptor &game : view_.Games()) {
      const std::string label = game.menu.title + "  (" + game.id + ")" + (game.menu.visible ? "" : std::string("  ") + Strings::PROJECTS_HIDDEN_GAME);
      if (ImGui::Selectable(label.c_str(), view_.CurrentGame() == game.id, 0, ImVec2(420.f * scale_, 0.f))) {
        if (game_) {
          ChooseScene(game.id); // también lo abre en la vista, aunque ya fuera el activo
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
    // Ofrece muestras si se permite y no hay ninguna instalada.
    SamplesView samples;
    samples.manifest = samplesManifest_ ? &*samplesManifest_ : nullptr;
    samples.manifestError = samplesError_;
    samples.installer = &samples_;
    samples.projectsFolder = SamplesProjectsFolder();
    samples.offer = preferences_.Value().samplesPrompt && !samples_.Busy() &&
                    std::ranges::none_of(projects_->Roots(), [](const ManagedRoot &root) { return root.entry.sample; });
    // Editor de raíz en preparación o recién abierto.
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
      preferences_.SetSamplesPrompt(false); // «No volver a preguntar» deja la pestaña Muestras
    }
    if (result.downloadSample) {
      (void)StartSample(*result.downloadSample);
    }
    if (result.cancelSample) {
      samples_.Cancel();
      LOG_INFO("Sample '{}': download cancelled", samples_.SampleId());
    }
    if (result.open) {
      OpenRootEditor(*result.open); // «Abrir» lanza su editor en otro proceso
    } else if (result.build || result.play) {
      // Desde el gestor abre la raíz y su panel Compilación.
      OpenRoot(result.build ? *result.build : *result.play);
      (void)StartBuild(result.build ? BuildAction::Build : BuildAction::Play, buildConfiguration_);
    } else if (result.openEmpty) {
      CloseRoot(); // «sin proyecto» vacía el editor aunque hubiera raíz
      ShowEditor();
    } else if (result.closed) {
      projectsOpen_ = false;
      if (mainHidden_ && (rootEditors_.AnyOpen() || rootEditors_.Busy())) {
        ServeEditors(); // solo estaba el gestor, pero sus editores lo necesitan
      } else if (mainHidden_) {
        running_ = false; // solo estaba el gestor, cerrarlo es salir
      }
    }
  }

  void EditorApp::OpenRootEditor(const std::filesystem::path &root) {
    if (!rootEditors_.Open(root, MakeBuildSettings(buildConfiguration_))) {
      return; // el gestor dice por qué, esta espera si hay otra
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
    RequestUserClose(REOPEN_EXIT_CODE); // la sesión se guarda al cerrar
  }

  void EditorApp::AddCloseGuard(std::function<bool()> guard) { closeGuards_.push_back(std::move(guard)); }

  void EditorApp::RequestUserClose(int exitCode) {
    for (const std::function<bool()> &guard : closeGuards_) {
      if (!guard()) {
        pendingClose_ = exitCode; // la guarda pregunta y sigue con ResumeClose o CancelClose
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
    // Un título de menú empieza media separación tras el cursor.
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::CalcTextSize(label, nullptr, true);
    const float offset = std::trunc(ImGui::GetStyle().ItemSpacing.x * 0.5f);
    probe_.Mark(probeId, ImVec2(position.x + offset, position.y), ImVec2(position.x + offset + size.x, position.y + size.y));
    return ImGui::BeginMenu(label);
  }

  void EditorApp::DrawWindowMenu() {
    // Marca el título del submenú antes de abrirlo.
    const auto submenu = [this](const char *label, const std::string &probe, bool enabled) {
      const ImVec2 at = ImGui::GetCursorScreenPos();
      probe_.Mark(probe, at, ImVec2(at.x + ImGui::CalcTextSize(label, nullptr, true).x, at.y + ImGui::GetTextLineHeight()));
      return ImGui::BeginMenu(label, enabled);
    };

    // Cambiar de espacio cambia todos los paneles a la vez.
    const bool distinct = std::ranges::any_of(panels_, [](const PanelState &state) {
      const unsigned workspaces = state.panel->Info().workspaces;
      return workspaces != NO_WORKSPACE && workspaces != EVERY_WORKSPACE;
    });
    // Niveles solo existe en el editor de una raíz.
    const bool levels = std::ranges::any_of(panels_, [](const PanelState &state) {
      const unsigned workspaces = state.panel->Info().workspaces;
      return workspaces != EVERY_WORKSPACE && (workspaces & WorkspaceBit(Workspace::Levels)) != 0;
    });
    if (distinct) {
      ImGui::SeparatorText(Strings::WINDOW_WORKSPACE);
      ImGui::PushID("workspace"); // ámbito de IDs propio porque los nombres se repiten
      const auto workspace = [this](Workspace which, const char *label, const char *hint, const char *probe) {
        if (ImGui::MenuItem(label, nullptr, workspace_ == which)) {
          SetWorkspace(which);
        }
        ImGui::SetItemTooltip("%s\n%s", hint, Strings::WORKSPACE_RESETS);
        probe_.MarkLastItem(probe);
      };
      workspace(Workspace::General, Strings::WORKSPACE_GENERAL, Strings::WORKSPACE_GENERAL_HINT, "menu.window.workspace.general");
      workspace(Workspace::Debug, Strings::WORKSPACE_DEBUG, Strings::WORKSPACE_DEBUG_HINT, "menu.window.workspace.debug");
      workspace(Workspace::Characters, Strings::WORKSPACE_CHARACTERS, Strings::WORKSPACE_CHARACTERS_HINT, "menu.window.workspace.characters");
      if (levels) {
        workspace(Workspace::Levels, Strings::WORKSPACE_LEVELS, Strings::WORKSPACE_LEVELS_HINT, "menu.window.workspace.levels");
      }
      ImGui::PopID();
    }

    // Cada panel en el grupo de la tarea de su espacio.
    ImGui::SeparatorText(Strings::WINDOW_PANELS);
    ImGui::PushID("panels");
    const auto item = [this](PanelState &state) {
      const PanelInfo &info = state.panel->Info();
      ImGui::PushID(info.id); // dos paneles pueden llamarse igual, como las Capas
      if (ImGui::MenuItem(info.title, nullptr, state.open)) {
        SetPanelOpen(info.id, !state.open);
      }
      probe_.MarkLastItem(std::string("menu.window.panel.") + info.id);
      ImGui::PopID();
    };
    // Grupo del panel por su primer espacio, o Otros.
    constexpr int EVERYWHERE = -1;
    constexpr int ON_DEMAND = static_cast<int>(Workspace::Levels) + 1;
    const auto group = [](const PanelState &state) {
      const unsigned workspaces = state.panel->Info().workspaces;
      if (workspaces == EVERY_WORKSPACE) {
        return EVERYWHERE;
      }
      for (int which = 0; which < ON_DEMAND; ++which) {
        if ((workspaces & WorkspaceBit(static_cast<Workspace>(which))) != 0) {
          return which;
        }
      }
      return ON_DEMAND;
    };
    for (PanelState &state : panels_) {
      if (group(state) == EVERYWHERE) {
        item(state);
      }
    }
    struct Group {
      int id;
      const char *label;
      const char *probe;
    };
    const Group groups[] = {{static_cast<int>(Workspace::General), Strings::PANELS_GAME, "menu.window.group.game"},
                            {static_cast<int>(Workspace::Debug), Strings::WORKSPACE_DEBUG, "menu.window.group.debug"},
                            {static_cast<int>(Workspace::Characters), Strings::WORKSPACE_CHARACTERS, "menu.window.group.characters"},
                            {static_cast<int>(Workspace::Levels), Strings::WORKSPACE_LEVELS, "menu.window.group.levels"},
                            {ON_DEMAND, Strings::PANELS_OTHER, "menu.window.group.other"}};
    for (const Group &entry : groups) {
      if (std::ranges::none_of(panels_, [&](const PanelState &state) { return group(state) == entry.id; })) {
        continue; // un grupo vacío no se ofrece
      }
      if (submenu(entry.label, entry.probe, true)) {
        for (PanelState &state : panels_) {
          if (group(state) == entry.id) {
            item(state);
          }
        }
        ImGui::EndMenu();
      }
    }
    ImGui::PopID();

    // Guardar, cargar o restablecer la distribución.
    ImGui::SeparatorText(Strings::WINDOW_LAYOUT);
    if (ImGui::MenuItem(Strings::WINDOW_SAVE_LAYOUT, nullptr, false, persistent_)) {
      openSaveLayout_ = true;
    }
    probe_.MarkLastItem("menu.window.save");
    if (submenu(Strings::WINDOW_LOAD_LAYOUT, "menu.window.load", persistent_)) {
      if (ImGui::IsWindowAppearing()) {
        RefreshLayouts(); // lee el disco al abrir el submenú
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
          // Distribución ilegible visible, sin cargar ni sobrescribir.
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
  }

  void EditorApp::DrawMenuBar() {
    menuBarHeight_ = 0.f;
    if (!ImGui::BeginMainMenuBar()) {
      return;
    }
    menuBarHeight_ = ImGui::GetWindowSize().y; // medida aquí, el viewport tarda un frame en descontarla
    // Lo que aún no existe sale apagado en su sitio final.
    const auto soon = [](const char *label) { ImGui::MenuItem(label, Strings::SOON, false, false); };

    if (BeginMenu(Strings::MENU_FILE, "menu.file")) {
      // Un editor de raíz no cambia de raíz.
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
      DrawWindowMenu();
      ImGui::EndMenu();
    }

    if (BeginMenu(Strings::MENU_PROJECT, "menu.project")) {
      soon(Strings::PROJECT_SHOW_IN_FOLDER);
      // Content/Config.json de la raíz, con juego o sin él.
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
      // Compilan y juegan la raíz abierta.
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
          ImGui::SetTooltip("%s", Strings::BUILD_REOPEN_NEEDS_MANAGER); // sin gestor nadie lo compilaría ni reabriría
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
    // Acoplamiento entre las barras superiores y la de estado.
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
        assignments.push_back({state.window.c_str(), slot, state.open});
        state.place = slot == DockSlot::Floating;
      }
      DockLayout::BuildDefault(dockspace_, size, assignments);
      resetLayout_ = false;
    }
    DockLayout::DrawDockSpace(dockspace_); // con las pestañas laterales en una tira junto al borde
    // El centro vacío avisa del sitio de la vista de juego.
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
    // El centro vacío dice dónde jugar y ofrece su editor.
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
      return; // sin sitio, mejor nada que texto cortado
    }
    // Ventana propia sin marco ni fondo sobre el área vacía.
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
        OpenRootEditor(currentRoot_->path); // lo compila si hace falta y lo abre aparte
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
      // Sitio inicial de un panel suelto desde el viewport principal.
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
        // El texto conserva su tamaño físico en otra escala.
        const float mainScale = ImGui::GetMainViewport()->DpiScale, ownScale = ImGui::GetWindowViewport()->DpiScale;
        ImGui::SetWindowFontScale(mainScale > 0.f && ownScale > 0.f ? ownScale / mainScale : 1.f);
        ImGui::PushFont(contentFont_);
        state.panel->Draw(context);
        ImGui::PopFont();
      }
      ImGui::End();
      if (front) {
        DockLayout::SelectTab(state.window.c_str()); // con pestañas, la suya queda elegida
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

    // Raíz a la izquierda y motor y tiempos a la derecha.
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

  // --- Juego de la raíz ---

  void EditorApp::StartGame() {
    // Escena de la sesión, el único juego o el menú.
    const std::string first = !savedScene_.empty()        ? savedScene_
                              : view_.Games().size() == 1 ? view_.Games().front().id
                                                          : std::string("Menu"); // una escena que ya no existe va al menú
    // El motor abre Content/ desde la carpeta del editor.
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
    // El ratón llega al motor en coordenadas de la principal.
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
      return false; // otra ventana, o un menú o panel encima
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
    // Selector y paneles siguen al juego si cambia de escena.
    const std::string scene = game_->Scene();
    if (scene != lastScene_) {
      lastScene_ = scene;
      if (view_.Game(scene) != nullptr && view_.CurrentGame() != scene) {
        (void)view_.SelectGame(scene);
      }
      lastViewGame_ = view_.CurrentGame();
      return;
    }
    // El motor pasa al juego que elija la interfaz.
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
      lastViewGame_ = scene; // ya atendido para que SyncGameSelection no repita
    }
    // Aunque fuera el activo, el motor pudo volver al menú.
    if (scene != game_->Scene() && game_->ChangeScene(scene)) {
      LOG_INFO("Game view: changing to '{}'", scene);
    }
  }

  void EditorApp::UpdateGameCursor() {
    // Sobre la vista con foco manda la escena en su cursor.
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
      Viewports::SetCursorVisible(window, visible); // sin panel no hay cursor que mostrar
    }
  }

  void EditorApp::UpdateMouseConfinement() {
    // El ratón encerrado queda en la imagen, esté donde esté.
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
      options_.confineCursor(area); // la prueba anota el rectángulo sin encerrar el ratón
    } else {
      Platform::ConfineCursor(area);
    }
  }

  void EditorApp::ReportViewArea(const ImGuiViewport &viewport, ImVec2 min, ImVec2 size, bool hovered) {
    const std::uintptr_t main = Viewports::WindowId(window_);
    const std::uintptr_t window = Viewports::Active() && viewport.ID != ImGui::GetMainViewport()->ID ? Viewports::WindowOf(viewport) : main;
    if (window == 0) {
      return; // su ventana aún no existe, el próximo frame
    }
    // La superficie va en coordenadas de la principal.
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
    ImGui::PushFont(contentFont_); // el alto se mide con la fuente de sus botones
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

    // Jugar, Pausa, Paso y Detener, apagados si no aplican.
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

    // Selector de menú o juego que sigue a la escena.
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
    // Estado de la compilación, con detalle en su panel.
    if (build_.State() == BuildState::Running) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", Strings::PLAY_BUILD_RUNNING);
    } else if (build_.State() == BuildState::Failed) {
      ImGui::SameLine();
      ImGui::TextColored(ImVec4(1.f, 0.45f, 0.4f, 1.f), "%s", Strings::PLAY_BUILD_FAILED);
    }

    // A la derecha, quién tiene el teclado y cómo devolverlo.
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
    // Política de render de la escena, restaurada al cambiar.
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
      engine.screenshot.Take(); // como F12, el juego sin el editor en Content/Screenshots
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
    // En inglés, para pegar en un informe de fallo.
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
    ImGui::TextDisabled("%s", message); // siempre una línea para no cambiar el diálogo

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
      return {}; // minimizada Windows la aleja, oculta conserva su sitio
    }
    return Platform::ClientArea(Native(window_));
  }

  void EditorApp::ApplyLayout(const Layout &layout) {
    workspace_ = WorkspaceFromId(layout.workspace);
    OpenWorkspacePanels(); // un panel desconocido queda como en su espacio
    for (PanelState &state : panels_) {
      if (const auto saved = layout.panels.find(state.panel->Info().id); saved != layout.panels.end()) {
        state.open = saved->second && (!state.panel->Info().needsRoot || view_.IsOpen()); // sin raíz no hay nada que mostrar
      }
    }
    // Paneles sueltos vuelven a su monitor o a la principal.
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
    // Sustituye los nodos y recoloca las ventanas.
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
      sessionWritable_ = false; // un solo aviso, sin reintentar cada frame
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
        SaveSession(); // con ImGui vivo, de él sale la distribución
      }
      if (confinedTo_) {
        ConfineCursor(std::nullopt); // el ratón no se queda encerrado donde estaba la vista
      }
      game_.reset(); // el motor antes que la ventana prestada
      Viewports::Shutdown(); // primero los paneles, cuya dueña es la principal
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
