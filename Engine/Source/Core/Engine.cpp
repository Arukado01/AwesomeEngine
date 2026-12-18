#include "Core/Engine.h"
#include "Core/EngineConfig.h"
#include "Core/EngineShortcuts.h"
#include "Core/InputSettings.h"
#include "Core/NativeWindow.h"
#include "Core/Overlay.h"
#include "Utils/Log.h"
#include "Utils/Verify.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {
  // Crea la ventana del juego independiente.
  std::unique_ptr<sf::RenderWindow> CreateOwnWindow(EngineHost &host) {
    if (host.Window() != nullptr) {
      return nullptr;
    }
    return std::make_unique<sf::RenderWindow>(sf::VideoMode(sf::Vector2u(gConfig.windowSize)), gConfig.windowTitle);
  }
} // namespace

/** Constructor */
Engine::Engine(EngineHost *host)
    : host_(host != nullptr ? host : &defaultHost_),
      ownWindow_(CreateOwnWindow(*host_)),
      window_(ownWindow_ ? *ownWindow_ : *host_->Window()),
      target_(host_->Target()),
      context_(window_, ownWindow_ != nullptr),
      scenes_(SceneFactory::CreateScenes(context_)),
      currentScene_(nullptr),
      overlay_(context_.gui),
      displayPrompt_(context_.gui),
      cursorWasVisible_(true) {

  // Avisa en el log de los problemas de Config.json.
  for (const std::string &issue : gConfig.issues) {
    LOG_ERROR("{}", issue);
  }

  // Solo se ajusta la ventana propia.
  if (ownWindow_) {
    ApplyWindowSettings();
    SetWindowCapabilities();
  }
  RefreshDisplay(); // las escenas ya pueden preguntar por la ventana
  context_.cursor.SetConfine([this](bool confine) { return host_->ConfineMouse(confine); }); // el anfitrión por defecto deja hacer a la ventana

  if (gConfig.disableSfmlLogs) { // Si disableSfmlLogs es true, silencia los logs propios de SFML (redirige el stream de errores a null para usar el sistema propio de logs)
    sf::err().rdbuf(nullptr);
  }

  LOG_INFO(ownWindow_ ? "Window created" : "Engine hosted in an existing window");

  if (target_ == PresentTarget::Texture) {
    context_.screenshot.SetSource(&surface_.getTexture()); // F12 captura el juego, sin la interfaz del anfitrión
  }

  RegisterScenes();
  if (ownWindow_) {
    ApplySavedVideoSettings(); // aplica el vídeo que eligió el jugador
    ApplySavedDisplayMode(); // la pantalla completa guardada es del juego independiente
  }

  context_.audio.SetGlobalVolume(gConfig.globalVolume); // Aplica el volumen global de audio definido en la configuración
  ApplySavedGamepadPreferences();
  StartFirstScene();
}

/** Deja el mando como lo guardó el jugador; sin nada guardado, como siempre: con la zona muerta de Config.json */
void Engine::ApplySavedGamepadPreferences() {
  Input::GamepadPreferences preferences;
  preferences.deadzone = gConfig.joystickDeadzone;
  const nlohmann::json saved = context_.save.Get(GAMEPAD_SAVE_KEY, nlohmann::json());
  if (!saved.is_null()) {
    if (const auto stored = GamepadPreferencesFromJson(saved, preferences)) {
      preferences = *stored;
    } else {
      LOG_WARNING("Save.json: '{}' has an unknown format; using the default gamepad settings", GAMEPAD_SAVE_KEY);
    }
  }
  context_.input.SetGamepadPreferences(preferences);
  savedGamepadRevision_ = context_.input.GamepadPreferencesRevision(); // Lo que venía guardado no se vuelve a guardar
}

/** Guarda las preferencias del mando cuando una escena las cambia */
void Engine::SaveGamepadPreferences() {
  if (context_.input.GamepadPreferencesRevision() == savedGamepadRevision_) {
    return;
  }
  savedGamepadRevision_ = context_.input.GamepadPreferencesRevision();
  context_.save.Set(GAMEPAD_SAVE_KEY, ToJson(context_.input.GetGamepadPreferences()));
  if (const SaveResult result = context_.save.Flush(); !result) {
    LOG_ERROR("Gamepad settings changed but not saved: {}", result.message);
  }
}

/** Aplica los ajustes de ventana que se pierden al recrearla (pantalla completa, resolución, etc.) */
void Engine::ApplyWindowSettings() {
  window_.setIcon(sf::Image("Content/Textures/Icon.png"));
  ApplyVideoSettings(video_); // aplica el vídeo elegido o el del proyecto
  window_.setKeyRepeatEnabled(false); // Evita repetición de teclas al mantener presionadas
  window_.setMouseCursorVisible(false); // Oculta el cursor del sistema (AwesomeEngine dibuja el suyo)
  context_.cursor.ForgetCapture(); // La ventana recreada nace sin el ratón capturado

  if (display_.fullscreen || display_.borderless) { // sin límites en pantalla completa o sin bordes
    window_.setMinimumSize(std::nullopt);
  } else {
    window_.setMinimumSize(gConfig.minimumWindowSize); // tamaño mínimo del proyecto
  }
}

/** Le cuenta al servicio de ventana qué tamaños ofrece el sistema a la ventana propia */
void Engine::SetWindowCapabilities() {
  const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
  const sf::Vector2u minimum = gConfig.minimumWindowSize; // El mismo mínimo que tiene la ventana
  std::vector<sf::Vector2u> system;
  for (const sf::VideoMode &mode : sf::VideoMode::getFullscreenModes()) {
    if (mode.bitsPerPixel == desktop.bitsPerPixel) { // solo con la misma profundidad de color
      system.push_back(mode.size);
    }
  }
  context_.window.SetCapabilities({true, NativeWindow::CanMaximize(), minimum,
                                   WindowedResolutions(desktop.size, sf::Vector2u(gConfig.windowSize), minimum),
                                   FullscreenResolutions(system, desktop.size, minimum)});
}

/** Pone al día lo que el motor sabe de su ventana y se lo cuenta al servicio de ventana */
void Engine::RefreshDisplay() {
  if (ownWindow_) {
    const bool framed = !display_.fullscreen && !display_.borderless; // solo la ventana con marco se maximiza
    display_.maximized = framed && NativeWindow::IsMaximized(window_);
    if (!display_.fullscreen) {
      windowedMaximized_ = display_.maximized; // Para volver igual desde la pantalla completa
      windowedBorderless_ = display_.borderless;
    }
    if (framed && !display_.maximized) {
      display_.windowedSize = window_.getSize(); // conserva el último tamaño en ventana
    }
  }
  context_.window.Sync(display_, window_.getSize());
}

/** Guarda el modo aplicado como confirmado; los tamaños solo si alguna escena los pidió */
void Engine::SaveDisplayMode() {
  const DisplayMode saved = persistDisplaySizes_ ? display_ : DisplayMode{display_.fullscreen, {}, {}, false, display_.borderless};
  context_.save.Set(DISPLAY_SAVE_KEY, ToJson(saved));
  if (const SaveResult result = context_.save.Flush(); !result) {
    LOG_ERROR("Display mode kept but not saved: {}", result.message);
  }
}

/** Pone a la ventana propia la sincronización vertical y el límite de FPS; no los guarda */
void Engine::ApplyVideoSettings(const VideoSettings &settings) {
  video_ = settings;
  window_.setVerticalSyncEnabled(video_.verticalSync); // Con ella, cada cuadro espera a la pantalla
  window_.setFramerateLimit(EffectiveFrameRateLimit(video_, gConfig.frameRateLimit)); // Evita saturar CPU/GPU con cuadros que la pantalla no puede mostrar
  context_.window.SyncVideo(video_);
}

/** Aplica la sincronización vertical y el límite de FPS que el jugador eligió en una sesión anterior */
void Engine::ApplySavedVideoSettings() {
  const nlohmann::json saved = context_.save.Get(VIDEO_SAVE_KEY, nlohmann::json());
  if (saved.is_null()) {
    return; // sin elegir, el límite de Config.json
  }
  if (const auto settings = VideoSettingsFromJson(saved)) {
    ApplyVideoSettings(*settings);
  } else {
    LOG_WARNING("Save.json: '{}' has an unknown format; using the project's frame rate limit", VIDEO_SAVE_KEY);
  }
}

/** Evento: una escena eligió otra sincronización vertical u otro límite de FPS; no pueden dejar sin imagen y no se preguntan */
void Engine::EventVideoRequest(const VideoSettings &settings) {
  if (!ownWindow_ || settings == video_) {
    return; // no toca la ventana del anfitrión
  }
  ApplyVideoSettings(settings);
  LOG_INFO("Video settings: vertical sync {}, frame rate limit {}", settings.verticalSync ? "on" : "off", EffectiveFrameRateLimit(settings, gConfig.frameRateLimit));
  context_.save.Set(VIDEO_SAVE_KEY, ToJson(settings));
  if (const SaveResult result = context_.save.Flush(); !result) {
    LOG_ERROR("Video settings applied but not saved: {}", result.message);
  }
}

/** Registra las escenas que existen y avisa de los botones del menú que apuntan a una que no existe */
void Engine::RegisterScenes() {
  const std::vector<std::string> names = SceneNames(); // ordenados para que el log no cambie
  context_.scenes.SetRegisteredScenes(names);

  std::string list;
  for (const std::string &name : names) {
    list += (list.empty() ? "" : ", ") + name;
  }
  LOG_INFO("Scenes registered: {} ({}); menu entries: {}", names.size(), list, gConfig.games.size());

  // Comprueba los botones del menú antes de empezar.
  for (std::size_t i = 0; i < gConfig.games.size(); ++i) {
    const std::string &name = gConfig.games[i].name;
    if (scenes_.contains(name)) {
      continue;
    }
    if (i < gConfig.configuredGames) {
      LOG_ERROR("Content/Config.json: field 'games[{}].name' names an unknown scene '{}'; its button will do nothing", i, name);
    } else {
      LOG_ERROR("Generated registry: menu entry '{}' has no registered scene; its button will do nothing", name);
    }
  }
}

// Nombres de las escenas que existen, ordenados.
std::vector<std::string> Engine::SceneNames() const {
  std::vector<std::string> names;
  for (const auto &entry : scenes_) {
    names.push_back(entry.first);
  }
  std::ranges::sort(names);
  return names;
}

// Arranca la escena inicial.
void Engine::StartFirstScene() {
  const std::vector<std::string> names = SceneNames();
  if (std::ranges::find(names, gConfig.firstScene) == names.end()) {
    LOG_ERROR("Content/Config.json: field 'firstScene' names an unknown scene '{}'; the menu is used instead", gConfig.firstScene);
  }
  context_.scenes.ChangeScene(ResolveFirstScene(host_->FirstScene(), gConfig.firstScene, names));
}

// Escena a la que se vuelve al pedir el menú.
std::string Engine::HomeScene() const { return ResolveFirstScene({}, gConfig.firstScene, SceneNames()); }

/** Aplica el modo de pantalla que el jugador confirmó en una sesión anterior, sin volver a preguntar */
void Engine::ApplySavedDisplayMode() {
  const nlohmann::json saved = context_.save.Get(DISPLAY_SAVE_KEY, nlohmann::json());
  if (saved.is_null()) {
    return; // sin modo confirmado arranca en ventana
  }
  if (const auto mode = DisplayModeFromJson(saved)) {
    persistDisplaySizes_ = *mode != DisplayMode{mode->fullscreen, {}, {}, false, mode->borderless}; // Si traía tamaños, se siguen guardando
    ApplyDisplayMode(SanitizeDisplayMode(*mode, context_.window.Resolutions(true), gConfig.minimumWindowSize));
  } else {
    LOG_WARNING("Save.json: '{}' has an unknown format; starting windowed", DISPLAY_SAVE_KEY);
  }
}

/** Indica si el bucle principal debe seguir ejecutándose */
bool Engine::IsRunning() const { return window_.isOpen(); }

/** Devuelve verdadero si el juego tiene el foco de juego en este momento. */
bool Engine::HasFocus() const {
  return GameFocus();
}

// Foco de juego, decidido por el anfitrión.
bool Engine::GameFocus() const { return host_->GameHasFocus(window_.hasFocus()); }

/** Hay una ventana modal abierta (pausa o confirmación de pantalla): la escena no recibe nada */
bool Engine::IsModalOpen() const { return overlay_.IsVisible() || displayPrompt_.IsVisible(); }

bool Engine::IsPauseMenuOpen() const { return overlay_.IsVisible(); }

// El motor sigue siendo dueño de la escena.
Scene *Engine::FindScene(std::string_view name) {
  const auto found = scenes_.find(std::string(name));
  return found == scenes_.end() ? nullptr : found->second.get();
}

/** Procesa todos los eventos de la ventana pendientes en este frame */
void Engine::ProcessEvent() {
  BeginEvents();
  while (const auto event = window_.pollEvent()) { // Extrae y reparte cada evento de la cola de la ventana
    DeliverEvent(*event);
  }
  EndEvents();
}

// Procesa los eventos que entrega el anfitrión.
void Engine::ProcessEvents(std::span<const sf::Event> events) {
  BeginEvents();
  for (const sf::Event &event : events) {
    DeliverEvent(event);
  }
  EndEvents();
}

// Prepara los eventos del frame.
void Engine::BeginEvents() {
  context_.input.BeginFrame(); // Los flancos y la rueda solo valen durante un frame
  SyncSurface(); // la superficie de este frame para el ratón
  if (!ownWindow_) {
    SyncScenePause(); // el foco del anfitrión vale ya para sus eventos
  }

  if (const auto nextScene = context_.scenes.FetchNextScene()) { // Si hay un cambio de escena pendiente, lo aplica antes de procesar eventos
    EventSceneChange(*nextScene);
  }
}

// Pasa el ratón a coordenadas de la textura.
void Engine::DeliverEvent(const sf::Event &event) {
  if (target_ == PresentTarget::Texture) {
    DispatchEvent(ToTargetCoordinates(event, TargetOrigin()));
  } else {
    DispatchEvent(event);
  }
}

// Reparte un evento entre atajos, GUI y escena.
void Engine::DispatchEvent(const sf::Event &event) {
  event.visit(EngineVisitor{*this}); // El visitor maneja eventos globales del motor (cerrar, redimensionar, etc.)
  context_.gui.ProcessEvent(event); // La GUI procesa el evento para sus propios widgets

  if (!IsModalOpen()) { // sin ventana modal, los eventos van a la escena
    context_.input.ProcessEvent(event); // anota la entrada de la escena
    currentScene_->OnEvent(event); // La escena actual reacciona al evento
  }
}

// Cierra los eventos del frame.
void Engine::EndEvents() {
  if (const auto selection = overlay_.FetchSelection()) { // Si el usuario seleccionó una opción del overlay de pausa, la consume y la procesa (FetchSelection devuelve vacío tras leerla)
    EventOverlaySelect(*selection);
  }
  if (const auto choice = displayPrompt_.FetchChoice()) { // Botón pulsado en la confirmación de pantalla
    choice == DisplayPromptChoice::Keep ? EventDisplayConfirm() : EventDisplayCancel();
  }
  if (const auto answer = context_.window.TakeAnswer()) { // La escena respondió a su propia pregunta de pantalla
    *answer ? EventDisplayConfirm() : EventDisplayCancel();
  }
  if (const auto request = context_.window.TakeRequest()) { // Una escena pidió otro modo o tamaño de ventana
    EventDisplayRequest(*request);
  }
  if (const auto video = context_.window.TakeVideoRequest()) { // una escena pidió otro vídeo
    EventVideoRequest(*video);
  }
  SaveGamepadPreferences(); // Si una escena cambió las preferencias del mando, quedan guardadas
  if (context_.scenes.FetchQuit()) { // la escena pidió salir
    CloseWindow();
  }
  SyncScenePause();
}

/** Actualiza la lógica del juego una vez por frame */
void Engine::Update() {

  context_.time.Update(); // Actualiza el tiempo con el delta time del frame
  UpdateDisplayConfirmation(); // el plazo corre en tiempo real
  if (currentScene_ != nullptr) {
    currentScene_->OnService(); // servicio de sesión, siempre una vez por iteración
  }
  const bool step = playback_.TakeStep(); // un paso pedido vale solo para este frame
  const bool focus = GameFocus();
  if (!focus && host_->PauseWithoutFocus()) { // Mantiene el reloj al día sin avanzar la simulación.
    return;
  }
  if (focus) { // sin foco, el mando no mueve el cursor
    context_.cursor.Update(context_.time.GetDeltaTime(), context_.input.PointerDirection()); // actualiza el cursor con el delta y la palanca
  }

  if (IsModalOpen() || currentScene_ == nullptr) { // en pausa o sin escena no avanza nada
    return;
  }
  if (playback_.State() != PlaybackState::Playing) {
    if (!step) {
      return; // en pausa solo avanza con un paso pedido
    }
    context_.time.Step(Playback::StepDelta(gConfig.frameRateLimit, gConfig.maximumDeltaTime));
  }
  context_.input.Update(context_.time.GetDeltaTime()); // calcula los flancos antes de la escena
  currentScene_->Update(); // Actualiza la lógica de la escena actual
}

/** Dibuja el frame completo y lo muestra */
void Engine::Render() {
  Compose();
  Present();
}

// Muestra la ventana.
void Engine::Present() { window_.display(); }

// Dibuja el juego en su destino sin presentar.
void Engine::Compose() {
  SyncSurface();
  if (currentScene_ == nullptr) {
    return; // aún no hay escena que dibujar
  }
  if (target_ == PresentTarget::Texture) {
    ComposeTexture();
  } else {
    ComposeWindow();
  }
}

/** Dibuja el frame completo en la ventana, dentro de la superficie */
void Engine::ComposeWindow() {
  window_.clear(); // Limpia el frame anterior

  context_.renderer.BeginDrawing(); // dibuja la escena en un buffer del tamaño de la superficie
  currentScene_->Render();

  // Vista 1:1 con la ventana actual.
  const sf::View windowView(sf::FloatRect({0.f, 0.f},
                                          sf::Vector2f(window_.getSize())));

  window_.setView(windowView);
  sf::Sprite frame(context_.renderer.FinishDrawing());
  frame.setPosition(sf::Vector2f(context_.renderer.Surface() ? context_.renderer.Surface()->position : sf::Vector2i{}));
  window_.draw(frame); // y lo dibuja 1:1 en la superficie

  const sf::View fitView = context_.renderer.GetPresentationView(window_.getSize());

  // Alinea la GUI con el área de diseño.
  context_.gui.UpdateView(context_.renderer.GetInterfacePresentationView(window_.getSize()));
  context_.gui.Render(); // Encima de la escena se dibuja la GUI (TGUI guarda y restaura la vista por su cuenta)

  if (host_->DrawEngineCursor()) { // solo un cursor a la vez
    window_.setView(fitView); // El cursor personalizado comparte el área de contenido de la escena
    context_.cursor.Render(window_);
  }

  window_.setView(windowView); // Restaura la vista 1:1 para el siguiente frame
}

// Compone juego, GUI y cursor en la textura.
void Engine::ComposeTexture() {
  const sf::Vector2u size = surface_.getSize();
  if (size.x == 0 || size.y == 0) {
    return; // aún no hay superficie
  }

  context_.renderer.BeginDrawing();
  currentScene_->Render();
  const sf::Texture &frame = context_.renderer.FinishDrawing();

  const sf::View surfaceView(sf::FloatRect({0.f, 0.f}, sf::Vector2f(size))); // vista 1:1 con la textura
  surface_.clear();
  surface_.setView(surfaceView);
  surface_.draw(sf::Sprite(frame));

  const sf::View fitView = context_.renderer.GetFitView(size); // Dentro de la textura el viewport es relativo a ella
  context_.gui.UpdateView(context_.renderer.GetInterfaceFitView(size));
  context_.gui.Render(); // TGUI dibuja en la textura

  if (host_->DrawEngineCursor()) {
    surface_.setView(fitView);
    context_.cursor.Render(surface_);
  }

  surface_.setView(surfaceView);
  surface_.display();
}

// Aplica la superficie del anfitrión.
void Engine::SyncSurface() {
  const sf::Vector2u windowSize = window_.getSize();
  const std::optional<PresentationSurface> surface = host_->Surface(windowSize);
  context_.renderer.SetSurface(surface);
  const sf::Vector2u size = surface ? surface->size : windowSize;
  context_.renderer.Resize(size); // ajusta el render al tamaño de la superficie

  if (target_ != PresentTarget::Texture) {
    return;
  }
  if (size.x > 0 && size.y > 0 && surface_.getSize() != size) {
    VERIFY(surface_.resize(size));
    context_.gui.SetTarget(surface_); // TGUI vuelve a leer el tamaño de su destino
  }
  context_.gui.SetEventOrigin(TargetOrigin());
}

// Origen de las coordenadas del juego en la ventana.
sf::Vector2i Engine::TargetOrigin() const {
  const std::optional<PresentationSurface> &surface = context_.renderer.Surface();
  return target_ == PresentTarget::Texture && surface ? surface->position : sf::Vector2i{};
}

/** Evento: el usuario cerró la ventana */
void Engine::EventWindowClose() {
  if (SceneHandlesClose(context_.scenes.GetPolicy(), IsModalOpen())) {
    return; // la escena decide qué hacer al cerrar
  }
  CloseWindow();
}

/** Cierra el juego: su ventana o, con anfitrión, lo que él decida */
void Engine::CloseWindow() {
  if (!ownWindow_) {
    host_->OnCloseRequest(); // el anfitrión decide cuándo cerrar
    return;
  }
  window_.close();
  LOG_INFO("Window closed");
}

/** Evento: la ventana cambió de tamaño */
void Engine::EventWindowResized(sf::Vector2u size) {
  LOG_INFO("Window resized to: {}x{}", size.x, size.y);
  RefreshDisplay(); // recoge el tamaño nuevo
}

/** Evento: la ventana perdió el foco (la escena se pausa) */
void Engine::EventWindowFocusLost() {
  if (ownWindow_) {
    ApplyPause({true, true}); // sin foco de la ventana propia, todo se para
  } else {
    SyncScenePause(); // el foco lo decide el anfitrión
  }
  LOG_INFO("Window focus lost");
}

/** Evento: la ventana recuperó el foco (la escena se reanuda, salvo que el overlay esté abierto, en cuyo caso sigue pausada) */
void Engine::EventWindowFocusGained() {
  SyncScenePause();
  LOG_INFO("Window focus gained");
}

// Aplica la pausa del frame.
void Engine::ApplyPause(PauseState pause) {
  context_.time.SetPaused(pause.scene);
  context_.input.SetPaused(pause.input); // sin foco o en pausa, la entrada queda en neutro
  context_.cursor.ApplyCapture(!pause.input); // sin foco o con ventana modal se suelta el ratón
  if (currentScene_ && scenePaused_ != pause.scene) {
    scenePaused_ = pause.scene;
    // Cada escena pausa o reanuda sus propios sonidos.
    currentScene_->OnPause(pause.scene);
  }
}

// Pausa que toca ahora.
PauseState Engine::CurrentPause() const {
  return ResolvePause(IsModalOpen(), GameFocus(), playback_.State(), host_->PauseWithoutFocus());
}

/* Mantiene la escena pausada si hay una ventana modal abierta, la reproducción está parada o el juego no tiene el foco. */
void Engine::SyncScenePause() { ApplyPause(CurrentPause()); }

void Engine::Play() {
  playback_.Play();
  SyncScenePause(); // reloj y sonidos responden en el acto
}

void Engine::Pause() {
  playback_.Pause();
  SyncScenePause();
}

void Engine::Stop() {
  playback_.Stop();
  EventSceneMenuReturn(); // vuelve al menú como con la tecla M
  SyncScenePause();
}

void Engine::Step() {
  playback_.Step();
  SyncScenePause();
}

/** Evento: se conectó un gamepad */
void Engine::EventGamepadConnected(int id) {
  LOG_INFO("Gamepad {} connected", id);
}

/** Evento: se desconectó un gamepad */
void Engine::EventGamepadDisconnected(int id) {
  LOG_INFO("Gamepad {} disconnected", id);
}

/** Evento: el usuario pidió una captura de pantalla */
void Engine::EventWindowScreenshot() const { context_.screenshot.Take(); }

/** Evento: cambio de escena por nombre */
void Engine::EventSceneChange(const std::string &name) {

  assert(scenes_.contains(name)); // En debug, aborta si el nombre no existe en el registro de escenas

  Scene *nextScene = scenes_.at(name).get(); // Obtiene el puntero crudo de la nueva escena (el mapa conserva el ownership)

  // Limpia la escena actual antes de salir (si existe)
  if (currentScene_) {
    currentScene_->OnCleanup();
  }

  context_.particles.Clear(); // La escena nueva no hereda las partículas de la anterior.
  context_.animations.Clear(); // Invalida las animaciones de la escena anterior.
  context_.input.Clear(); // Reinicia el estado de entrada para que la nueva escena empiece limpia
  context_.renderer.ResetPolicy(); // Efectos, filtro y escala vuelven a los valores por defecto
  context_.scenes.ResetPolicy(); // devuelve la pausa y el cierre al motor
  context_.cursor.SetCaptured(false); // suelta el ratón al cambiar de escena

  currentScene_ = nextScene; // Cambia a la nueva escena e inicializa su estado
  context_.time.SetPaused(CurrentPause().scene);
  currentScene_->Start();
  scenePaused_ = false;
  SyncScenePause();
}

/** Evento: reiniciar la escena actual */
void Engine::EventSceneRestart() {
  overlay_.SetVisible(false);
  context_.scenes.RestartCurrentScene();
}

/** Evento: volver al menú principal (o a la escena inicial del proyecto, si declara una) */
void Engine::EventSceneMenuReturn() {
  // Cierra el overlay de pausa antes de cambiar de escena
  overlay_.SetVisible(false);
  context_.scenes.ChangeScene(HomeScene());

  // Restaura el cursor del juego para navegar el menú
  context_.cursor.SetVisible(true);
  context_.cursor.SetSpeed(gConfig.cursorSpeed); // Restablece su velocidad por defecto
}

/** Evento: alterna el estado de pausa (muestra/oculta el overlay de pausa) y pausa/reanuda la escena en consecuencia */
void Engine::EventOverlayPauseToggle() {

  // Esc revierte el cambio de pantalla pendiente.
  if (displayConfirmation_.IsPending()) {
    EventDisplayCancel();
    return;
  }

  // Desde el menú principal no se abre ningún menú de pausa: no hay nada que pausar.
  if (context_.scenes.CurrentScene() == "Menu") {
    return;
  }

  const bool overlayVisible = !overlay_.IsVisible(); // Calcula el nuevo estado: si estaba oculto, ahora se muestra (y viceversa)
  overlay_.SetVisible(overlayVisible);

  const bool cursorVisible = context_.cursor.IsVisible(); // Cursor: guarda su visibilidad actual antes de modificarla
  context_.cursor.SetVisible(overlayVisible || cursorWasVisible_); // Con el overlay abierto el cursor siempre se muestra (para navegar la GUI); al cerrarlo se recupera la visibilidad previa a la pausa
  cursorWasVisible_ = cursorVisible; // Recuerda el estado para restaurarlo luego

  SyncScenePause(); // Mantiene la pausa mientras la ventana no tenga el foco.
  LOG_INFO(overlayVisible ? "Game paused" : "Game resumed");
}

/** Evento: el usuario eligió una opción del overlay de pausa. Redirige la elección al evento del motor correspondiente */
void Engine::EventOverlaySelect(OverlaySelection selection) {
  switch (selection) {
  case OverlaySelection::Resume: // Continuar el juego (cierra el overlay)
    EventOverlayPauseToggle();
    break;
  case OverlaySelection::Restart: // Reiniciar la escena actual
    EventSceneRestart();
    break;
  case OverlaySelection::Menu: // Volver al menú principal
    EventSceneMenuReturn();
    break;
  case OverlaySelection::Quit: // Cerrar la ventana y salir
    CloseWindow();
    break;
  default:
    break;
  }
}

/** Evento: alternar pantalla completa (Alt + Enter); el modo nuevo queda a prueba hasta confirmarlo */
void Engine::EventFullscreenToggle() {
  if (!ownWindow_) {
    host_->OnDisplayModeRequest(); // el anfitrión decide qué hacer con su ventana
    return;
  }

  if (displayConfirmation_.IsPending()) { // Alt+Enter otra vez lo deshace
    EventDisplayCancel();
    return;
  }

  const DisplayMode previous = display_;
  DisplayMode requested{!display_.fullscreen}; // al volver recupera su tamaño
  requested.fullscreenSize = display_.fullscreenSize; // La pantalla completa conserva la resolución que pidiera una escena
  requested.maximized = !requested.fullscreen && windowedMaximized_; // Y vuelve maximizada si lo estaba
  requested.borderless = !requested.fullscreen && windowedBorderless_; // O sin bordes
  ApplyDisplayMode(requested);
  displayConfirmation_.Request(previous, display_, context_.time.GetRealTime());
  SyncDisplayPrompt();
}

/** Evento: una escena pidió otro modo o tamaño por el servicio de ventana */
void Engine::EventDisplayRequest(const WindowRequest &request) {
  if (!ownWindow_) {
    return; // La ventana de un anfitrión no se toca
  }
  const DisplayMode previous = display_;
  ApplyDisplayMode(request.mode);
  persistDisplaySizes_ = true; // Desde ahora los tamaños se guardan con el modo
  if (request.confirm) { // a prueba, como Alt+Enter
    displayConfirmation_.Request(previous, display_, context_.time.GetRealTime());
    SyncDisplayPrompt();
  } else {
    SaveDisplayMode(); // La escena ya lo dio por bueno
  }
}

/** Evento: el jugador mantiene el modo nuevo (Enter o botón Mantener); solo ahora se guarda */
void Engine::EventDisplayConfirm() {
  const auto mode = displayConfirmation_.Confirm();
  if (!mode) {
    return; // Enter sin cambio pendiente es para la escena
  }

  SaveDisplayMode();
  LOG_INFO("Display mode confirmed: {}", mode->fullscreen ? "fullscreen" : mode->borderless ? "borderless" : "windowed");
  SyncDisplayPrompt();
}

/** Evento: el jugador revierte el cambio (Esc o botón Revertir) */
void Engine::EventDisplayCancel() {
  if (const auto previous = displayConfirmation_.Cancel()) {
    LOG_INFO("Display change reverted");
    ApplyDisplayMode(*previous);
    SyncDisplayPrompt();
  }
}

/** Revierte el cambio de pantalla si venció el plazo y, si no, actualiza la cuenta atrás */
void Engine::UpdateDisplayConfirmation() {
  const sf::Time now = context_.time.GetRealTime();
  if (const auto previous = displayConfirmation_.Expire(now)) {
    LOG_INFO("Display change not confirmed in time: reverting");
    ApplyDisplayMode(*previous);
  } else if (displayConfirmation_.IsPending()) {
    displayPrompt_.SetRemaining(displayConfirmation_.Remaining(now).asSeconds());
  }
  SyncDisplayPrompt(); // muestra o quita la pregunta del motor
}

// Decide quién pregunta por el cambio de pantalla.
void Engine::SyncDisplayPrompt() {
  const bool pending = displayConfirmation_.IsPending();
  SetDisplayPromptVisible(EngineAsksDisplay(context_.scenes.GetPolicy(), pending));
  context_.window.SyncTrial(pending ? std::optional<float>(displayConfirmation_.Remaining(context_.time.GetRealTime()).asSeconds()) : std::nullopt);
}

/** Muestra u oculta la pregunta de pantalla; mientras está abierta la escena queda en pausa */
void Engine::SetDisplayPromptVisible(bool visible) {
  if (visible == displayPrompt_.IsVisible()) {
    return;
  }
  if (visible) {
    promptCursorWasVisible_ = context_.cursor.IsVisible(); // Se recuerda para devolverlo al cerrar
    displayPrompt_.SetRemaining(displayConfirmation_.Remaining(context_.time.GetRealTime()).asSeconds());
  }
  displayPrompt_.SetVisible(visible);
  context_.cursor.SetVisible(visible || promptCursorWasVisible_); // Abierta, el cursor se ve para pulsar los botones
  SyncScenePause();
}

/** Aplica un modo de pantalla a la ventana propia, recreándola solo si hace falta; no pregunta ni guarda */
void Engine::ApplyDisplayMode(DisplayMode mode) {
  const sf::Vector2u none; // un tamaño a cero conserva el que había
  const sf::Vector2u before = window_.getSize();
  const bool wasFramed = !display_.fullscreen && !display_.borderless; // Venía de la ventana con marco
  mode.borderless = mode.borderless && !mode.fullscreen; // Sin bordes es una forma de ventana
  bool recreated = false;

  if (wasFramed && (mode.fullscreen || mode.borderless) && !NativeWindow::IsMaximized(window_)) {
    display_.windowedSize = before; // recuerda el tamaño para restaurarlo
  }
  if (mode.fullscreen) {
    // Resolución pedida, o la del escritorio.
    const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
    sf::VideoMode video = desktop;
    if (mode.fullscreenSize != none) {
      const sf::VideoMode wanted(mode.fullscreenSize, desktop.bitsPerPixel);
      if (wanted.isValid()) {
        video = wanted;
      } else {
        LOG_WARNING("Fullscreen {}x{} is not available; using the desktop mode", mode.fullscreenSize.x, mode.fullscreenSize.y);
        mode.fullscreenSize = none;
      }
    }
    if (!display_.fullscreen || before != video.size) {
      window_.create(video, gConfig.windowTitle, sf::State::Fullscreen);
      recreated = true;
      LOG_INFO("Fullscreen enabled: {}x{}", window_.getSize().x, window_.getSize().y);
    }
  } else if (mode.borderless) {
    // Ventana sin marco del tamaño del escritorio.
    const sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
    if (!display_.borderless || before != desktop) {
      window_.create(sf::VideoMode(desktop), gConfig.windowTitle, sf::Style::None);
      recreated = true;
      LOG_INFO("Borderless window enabled: {}x{}", desktop.x, desktop.y);
    }
    window_.setPosition({0, 0});
  } else if (!wasFramed) {
    // Vuelve a la ventana con marco.
    const sf::Vector2u remembered = display_.windowedSize != none ? display_.windowedSize : sf::Vector2u(gConfig.windowSize);
    const sf::Vector2u size = mode.windowedSize != none ? mode.windowedSize : remembered;
    window_.create(sf::VideoMode(size), gConfig.windowTitle, sf::Style::Default);
    recreated = true;
    LOG_INFO("{} disabled: {}x{}", display_.fullscreen ? "Fullscreen" : "Borderless window", size.x, size.y);
  } else if (!mode.maximized && mode.windowedSize != none && mode.windowedSize != before) {
    NativeWindow::SetMaximized(window_, false); // Maximizada no admite otro tamaño
    window_.setSize(mode.windowedSize);
    LOG_INFO("Window size set to: {}x{}", mode.windowedSize.x, mode.windowedSize.y);
  }

  display_.fullscreen = mode.fullscreen;
  display_.borderless = mode.borderless;
  display_.fullscreenSize = mode.fullscreenSize;
  if (mode.windowedSize != none) {
    display_.windowedSize = mode.windowedSize; // recuerda el tamaño de ventana pedido
  }

  if (recreated) {
    ApplyWindowSettings(); // la ventana recreada pierde sus ajustes
    window_.requestFocus(); // Recrear la ventana no roba el foco: se reclama explícitamente
  }
  if (!mode.fullscreen && !mode.borderless) {
    NativeWindow::SetMaximized(window_, mode.maximized); // Solo actúa si no está ya como se pide
  }
  if (recreated || window_.getSize() != before) {
    // Recrear la ventana no genera evento Resized: se avisa a la GUI del tamaño nuevo
    context_.gui.ProcessEvent(sf::Event{sf::Event::Resized{window_.getSize()}});
  }
  RefreshDisplay();
}
