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
  // Sin ventana del anfitrión, la del juego independiente: tamaño de diseño y título de Config.json.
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

  // Config.json con problemas: se arranca con valores por defecto y el log dice archivo, campo y causa.
  for (const std::string &issue : gConfig.issues) {
    LOG_ERROR("{}", issue);
  }

  // La ventana de un anfitrión llega configurada a su gusto: solo se ajusta la propia.
  if (ownWindow_) {
    ApplyWindowSettings();
    SetWindowCapabilities();
  }
  RefreshDisplay(); // Las escenas ya pueden preguntar por la ventana en su Start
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
    ApplySavedVideoSettings(); // La sincronización vertical y el límite de FPS que eligió el jugador
    ApplySavedDisplayMode(); // La pantalla completa guardada es del juego independiente: una ventana ajena no se recrea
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
  ApplyVideoSettings(video_); // La sincronización vertical y el límite de FPS elegidos; sin elegir, el límite del proyecto
  window_.setKeyRepeatEnabled(false); // Evita repetición de teclas al mantener presionadas
  window_.setMouseCursorVisible(false); // Oculta el cursor del sistema (AwesomeEngine dibuja el suyo)
  context_.cursor.ForgetCapture(); // La ventana recreada nace sin el ratón capturado

  if (display_.fullscreen || display_.borderless) { // En pantalla completa o sin bordes el tamaño es el del monitor: sin límites
    window_.setMinimumSize(std::nullopt);
  } else {
    window_.setMinimumSize(gConfig.minimumWindowSize); // El que declare el proyecto; si no, la mitad del tamaño de diseño
  }
}

/** Le cuenta al servicio de ventana qué tamaños ofrece el sistema a la ventana propia */
void Engine::SetWindowCapabilities() {
  const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
  const sf::Vector2u minimum = gConfig.minimumWindowSize; // El mismo mínimo que tiene la ventana
  std::vector<sf::Vector2u> system;
  for (const sf::VideoMode &mode : sf::VideoMode::getFullscreenModes()) {
    if (mode.bitsPerPixel == desktop.bitsPerPixel) { // Con otra profundidad de color la ventana no sería la misma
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
    const bool framed = !display_.fullscreen && !display_.borderless; // Solo la ventana con marco se maximiza y cambia de tamaño
    display_.maximized = framed && NativeWindow::IsMaximized(window_);
    if (!display_.fullscreen) {
      windowedMaximized_ = display_.maximized; // Para volver igual desde la pantalla completa
      windowedBorderless_ = display_.borderless;
    }
    if (framed && !display_.maximized) {
      display_.windowedSize = window_.getSize(); // Maximizada, sin bordes o en pantalla completa se conserva el último tamaño propio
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
    return; // Nunca se eligieron: sin sincronización vertical y con el límite de Config.json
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
    return; // La ventana de un anfitrión no se toca; y sin cambio no hay nada que guardar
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
  const std::vector<std::string> names = SceneNames(); // El mapa no tiene orden: ordenadas, el log es igual en cada arranque
  context_.scenes.SetRegisteredScenes(names);

  std::string list;
  for (const std::string &name : names) {
    list += (list.empty() ? "" : ", ") + name;
  }
  LOG_INFO("Scenes registered: {} ({}); menu entries: {}", names.size(), list, gConfig.games.size());

  // Se comprueba antes de la primera transición: el log nombra el botón y de dónde salió.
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

// La escena inicial es la que pida el anfitrión o, si no pide ninguna, la del proyecto; si no está registrada, el menú de siempre.
void Engine::StartFirstScene() {
  const std::vector<std::string> names = SceneNames();
  if (std::ranges::find(names, gConfig.firstScene) == names.end()) {
    LOG_ERROR("Content/Config.json: field 'firstScene' names an unknown scene '{}'; the menu is used instead", gConfig.firstScene);
  }
  context_.scenes.ChangeScene(ResolveFirstScene(host_->FirstScene(), gConfig.firstScene, names));
}

// A dónde se vuelve al pedir el menú: la escena inicial del proyecto o, si no declara ninguna, el menú del motor.
std::string Engine::HomeScene() const { return ResolveFirstScene({}, gConfig.firstScene, SceneNames()); }

/** Aplica el modo de pantalla que el jugador confirmó en una sesión anterior, sin volver a preguntar */
void Engine::ApplySavedDisplayMode() {
  const nlohmann::json saved = context_.save.Get(DISPLAY_SAVE_KEY, nlohmann::json());
  if (saved.is_null()) {
    return; // Nunca se confirmó un modo: se arranca en ventana, como siempre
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

// El foco de juego lo declara el anfitrión; por defecto es el foco de la ventana.
bool Engine::GameFocus() const { return host_->GameHasFocus(window_.hasFocus()); }

/** Hay una ventana modal abierta (pausa o confirmación de pantalla): la escena no recibe nada */
bool Engine::IsModalOpen() const { return overlay_.IsVisible() || displayPrompt_.IsVisible(); }

bool Engine::IsPauseMenuOpen() const { return overlay_.IsVisible(); }

// El anfitrión la consulta sin quedársela: el motor sigue siendo su dueño.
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

// El anfitrión lee su propia cola y decide qué va al juego; el motor lo trata igual que lo que lee de su ventana.
void Engine::ProcessEvents(std::span<const sf::Event> events) {
  BeginEvents();
  for (const sf::Event &event : events) {
    DeliverEvent(event);
  }
  EndEvents();
}

// Antes de los eventos: flancos nuevos, la superficie de este frame y el cambio de escena pendiente.
void Engine::BeginEvents() {
  context_.input.BeginFrame(); // Los flancos y la rueda solo valen durante un frame
  SyncSurface(); // El ratón de este frame se convierte con la superficie de este frame
  if (!ownWindow_) {
    SyncScenePause(); // El foco que el anfitrión declara para este frame vale ya para sus eventos; la ventana propia lo avisa con sus eventos de foco
  }

  if (const auto nextScene = context_.scenes.FetchNextScene()) { // Si hay un cambio de escena pendiente, lo aplica antes de procesar eventos
    EventSceneChange(*nextScene);
  }
}

// Con destino textura las posiciones del ratón pasan a ser relativas a ella, que es donde dibuja TGUI.
void Engine::DeliverEvent(const sf::Event &event) {
  if (target_ == PresentTarget::Texture) {
    DispatchEvent(ToTargetCoordinates(event, TargetOrigin()));
  } else {
    DispatchEvent(event);
  }
}

// Reparte un evento del juego: atajos del motor, GUI y, sin ventana modal, entrada y escena.
void Engine::DispatchEvent(const sf::Event &event) {
  event.visit(EngineVisitor{*this}); // El visitor maneja eventos globales del motor (cerrar, redimensionar, etc.)
  context_.gui.ProcessEvent(event); // La GUI procesa el evento para sus propios widgets

  if (!IsModalOpen()) { // Reenviamos los eventos a la escena solo sin ventana modal (con la pausa o la confirmación abiertas la GUI consume la interacción)
    context_.input.ProcessEvent(event); // La entrada solo anota lo que la escena va a recibir
    currentScene_->OnEvent(event); // La escena actual reacciona al evento
  }
}

// Después de los eventos: lo elegido en las ventanas modales y la pausa que corresponde a este frame.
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
  if (const auto video = context_.window.TakeVideoRequest()) { // Una escena eligió otra sincronización vertical u otro límite de FPS
    EventVideoRequest(*video);
  }
  SaveGamepadPreferences(); // Si una escena cambió las preferencias del mando, quedan guardadas
  if (context_.scenes.FetchQuit()) { // La escena pidió salir, por su botón o tras confirmar el cierre de la ventana
    CloseWindow();
  }
  SyncScenePause();
}

/** Actualiza la lógica del juego una vez por frame */
void Engine::Update() {

  context_.time.Update(); // Actualiza el tiempo con el delta time del frame
  UpdateDisplayConfirmation(); // El plazo de la confirmación corre en tiempo real, también sin foco
  if (currentScene_ != nullptr) {
    currentScene_->OnService(); // Una vez por iteración y antes de cualquier retorno: la sesión LAN sigue sin foco, en pausa o con la pausa abierta
  }
  const bool step = playback_.TakeStep(); // Un paso pedido vale para este frame: si no puede darse, se pierde
  const bool focus = GameFocus();
  if (!focus && host_->PauseWithoutFocus()) { // Mantiene el reloj al día sin avanzar la simulación.
    return;
  }
  if (focus) { // Sin foco de juego el mando no mueve el cursor del juego
    context_.cursor.Update(context_.time.GetDeltaTime(), context_.input.PointerDirection()); // Actualiza el cursor con el delta time del frame y la palanca del mando
  }

  if (IsModalOpen() || currentScene_ == nullptr) { // Con la pausa abierta el juego se congela; sin escena aún no hay nada que avanzar
    return;
  }
  if (playback_.State() != PlaybackState::Playing) {
    if (!step) {
      return; // En pausa o detenida, la escena solo avanza con un paso pedido
    }
    context_.time.Step(Playback::StepDelta(gConfig.frameRateLimit, gConfig.maximumDeltaTime));
  }
  context_.input.Update(context_.time.GetDeltaTime()); // Calcula los flancos justo antes de que la escena los consulte
  currentScene_->Update(); // Actualiza la lógica de la escena actual
}

/** Dibuja el frame completo y lo muestra */
void Engine::Render() {
  Compose();
  Present();
}

// Muestra la ventana; con ventana del anfitrión lo hace él, después de dibujar lo suyo.
void Engine::Present() { window_.display(); }

// Dibuja el juego en su destino, la ventana o la textura de la superficie, sin presentar.
void Engine::Compose() {
  SyncSurface();
  if (currentScene_ == nullptr) {
    return; // El anfitrión aún no entregó el primer frame de eventos: no hay escena que dibujar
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

  context_.renderer.BeginDrawing(); // Renderiza la escena a un buffer del tamaño de la superficie ->
  currentScene_->Render();

  // Vista 1:1 con la ventana actual: la vista por defecto conserva el tamaño de creación y deformaría el frame tras un cambio de tamaño.
  const sf::View windowView(sf::FloatRect({0.f, 0.f},
                                          sf::Vector2f(window_.getSize())));

  window_.setView(windowView);
  sf::Sprite frame(context_.renderer.FinishDrawing());
  frame.setPosition(sf::Vector2f(context_.renderer.Surface() ? context_.renderer.Surface()->position : sf::Vector2i{}));
  window_.draw(frame); // -> y lo dibuja 1:1 en la superficie (el fondo cubre todo, el contenido conserva el aspecto)

  const sf::View fitView = context_.renderer.GetPresentationView(window_.getSize());

  // La GUI se alinea al área de diseño (mismo viewport y coordenadas que la escena, salvo que esta extienda su diseño y no su interfaz)
  context_.gui.UpdateView(context_.renderer.GetInterfacePresentationView(window_.getSize()));
  context_.gui.Render(); // Encima de la escena se dibuja la GUI (TGUI guarda y restaura la vista por su cuenta)

  if (host_->DrawEngineCursor()) { // Con un anfitrión que pone su propio cursor no se dibuja este: nunca dos
    window_.setView(fitView); // El cursor personalizado comparte el área de contenido de la escena
    context_.cursor.Render(window_);
  }

  window_.setView(windowView); // Restaura la vista 1:1 para el siguiente frame
}

// Compone juego, GUI y cursor en la textura de la superficie; la ventana queda para el anfitrión.
void Engine::ComposeTexture() {
  const sf::Vector2u size = surface_.getSize();
  if (size.x == 0 || size.y == 0) {
    return; // Todavía sin superficie (panel cerrado o sin área): no hay dónde componer
  }

  context_.renderer.BeginDrawing();
  currentScene_->Render();
  const sf::Texture &frame = context_.renderer.FinishDrawing();

  const sf::View surfaceView(sf::FloatRect({0.f, 0.f}, sf::Vector2f(size))); // 1:1 con la textura, como la de la ventana
  surface_.clear();
  surface_.setView(surfaceView);
  surface_.draw(sf::Sprite(frame));

  const sf::View fitView = context_.renderer.GetFitView(size); // Dentro de la textura el viewport es relativo a ella
  context_.gui.UpdateView(context_.renderer.GetInterfaceFitView(size));
  context_.gui.Render(); // TGUI dibuja en la textura desde que SyncSurface se la dio

  if (host_->DrawEngineCursor()) {
    surface_.setView(fitView);
    context_.cursor.Render(surface_);
  }

  surface_.setView(surfaceView);
  surface_.display();
}

// La superficie del anfitrión fija el tamaño del frame y, con destino textura, el de la textura y el origen de los eventos de TGUI.
void Engine::SyncSurface() {
  const sf::Vector2u windowSize = window_.getSize();
  const std::optional<PresentationSurface> surface = host_->Surface(windowSize);
  context_.renderer.SetSurface(surface);
  const sf::Vector2u size = surface ? surface->size : windowSize;
  context_.renderer.Resize(size); // Sincroniza el render con el tamaño de la superficie (igual o cero: no hace nada)

  if (target_ != PresentTarget::Texture) {
    return;
  }
  if (size.x > 0 && size.y > 0 && surface_.getSize() != size) {
    VERIFY(surface_.resize(size));
    context_.gui.SetTarget(surface_); // TGUI vuelve a leer el tamaño de su destino
  }
  context_.gui.SetEventOrigin(TargetOrigin());
}

// Dónde empiezan en la ventana las coordenadas del juego: la esquina de la textura cuando compone en ella.
sf::Vector2i Engine::TargetOrigin() const {
  const std::optional<PresentationSurface> &surface = context_.renderer.Surface();
  return target_ == PresentTarget::Texture && surface ? surface->position : sf::Vector2i{};
}

/** Evento: el usuario cerró la ventana */
void Engine::EventWindowClose() {
  if (SceneHandlesClose(context_.scenes.GetPolicy(), IsModalOpen())) {
    return; // La escena lo recibe como evento Closed y decide; si quiere salir, llama a RequestQuit
  }
  CloseWindow();
}

/** Cierra el juego: su ventana o, con anfitrión, lo que él decida */
void Engine::CloseWindow() {
  if (!ownWindow_) {
    host_->OnCloseRequest(); // La ventana es del anfitrión: antes cierra sus paneles y decide cuándo
    return;
  }
  window_.close();
  LOG_INFO("Window closed");
}

/** Evento: la ventana cambió de tamaño */
void Engine::EventWindowResized(sf::Vector2u size) {
  LOG_INFO("Window resized to: {}x{}", size.x, size.y);
  RefreshDisplay(); // El tamaño nuevo, también si lo cambió el jugador arrastrando o maximizando
}

/** Evento: la ventana perdió el foco (la escena se pausa) */
void Engine::EventWindowFocusLost() {
  if (ownWindow_) {
    ApplyPause({true, true}); // La ventana propia es la del juego: sin su foco todo se para en el acto
  } else {
    SyncScenePause(); // Con ventana del anfitrión el foco de juego lo declara él: una ventana suelta no pausa
  }
  LOG_INFO("Window focus lost");
}

/** Evento: la ventana recuperó el foco (la escena se reanuda, salvo que el overlay esté abierto, en cuyo caso sigue pausada) */
void Engine::EventWindowFocusGained() {
  SyncScenePause();
  LOG_INFO("Window focus gained");
}

// Aplica la pausa del frame; OnPause solo se llama cuando la escena cambia de estado.
void Engine::ApplyPause(PauseState pause) {
  context_.time.SetPaused(pause.scene);
  context_.input.SetPaused(pause.input); // Sin foco de juego o con la pausa abierta, la entrada responde en neutro
  context_.cursor.ApplyCapture(!pause.input); // Sin foco de juego o con una ventana modal se suelta el ratón
  if (currentScene_ && scenePaused_ != pause.scene) {
    scenePaused_ = pause.scene;
    // Cada escena pausa o reanuda sus propios sonidos.
    currentScene_->OnPause(pause.scene);
  }
}

// La pausa que corresponde ahora según la ventana modal, el foco de juego y la reproducción.
PauseState Engine::CurrentPause() const {
  return ResolvePause(IsModalOpen(), GameFocus(), playback_.State(), host_->PauseWithoutFocus());
}

/* Mantiene la escena pausada si hay una ventana modal abierta, la reproducción está parada o el juego no tiene el foco. */
void Engine::SyncScenePause() { ApplyPause(CurrentPause()); }

void Engine::Play() {
  playback_.Play();
  SyncScenePause(); // El reloj y los sonidos responden en el acto, no en el siguiente frame
}

void Engine::Pause() {
  playback_.Pause();
  SyncScenePause();
}

void Engine::Stop() {
  playback_.Stop();
  EventSceneMenuReturn(); // El cambio ordinario al menú, como la tecla M: la escena recibe OnCleanup y el motor limpia lo suyo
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
  context_.scenes.ResetPolicy(); // La pausa y el cierre vuelven al motor: si la escena nueva los quiere, lo pide en Start
  context_.cursor.SetCaptured(false); // El ratón vuelve libre: si la escena nueva lo quiere, lo pide en Start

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

  // Con la confirmación de pantalla abierta, Esc (o Start) revierte el cambio en lugar de pausar.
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
    host_->OnDisplayModeRequest(); // Una ventana ajena no se recrea: el anfitrión decide qué significa
    return;
  }

  if (displayConfirmation_.IsPending()) { // Alt + Enter otra vez antes de confirmar: se deshace
    EventDisplayCancel();
    return;
  }

  const DisplayMode previous = display_;
  DisplayMode requested{!display_.fullscreen}; // Sin tamaño de ventana: al volver recupera el que tenía, como siempre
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
  if (request.confirm) { // A prueba, con la pregunta y la cuenta atrás de Alt + Enter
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
    return; // Enter sin cambio pendiente: es una tecla más para la escena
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
  SyncDisplayPrompt(); // Cada frame: la escena lee lo que queda y, si cambia quién pregunta, la pregunta del motor aparece o se quita
}

// Un cambio de pantalla a prueba lo pregunta el motor o, si lo pide, la escena, que lo ve en el servicio de ventana.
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
  const sf::Vector2u none; // Un tamaño a cero no dice nada: vale el que ya había
  const sf::Vector2u before = window_.getSize();
  const bool wasFramed = !display_.fullscreen && !display_.borderless; // Venía de la ventana con marco
  mode.borderless = mode.borderless && !mode.fullscreen; // Sin bordes es una forma de ventana
  bool recreated = false;

  if (wasFramed && (mode.fullscreen || mode.borderless) && !NativeWindow::IsMaximized(window_)) {
    display_.windowedSize = before; // Recuerda el tamaño para restaurarlo al volver; maximizada, vale el que tenía antes
  }
  if (mode.fullscreen) {
    // La resolución pedida, si el sistema la ofrece; si no, o si no se pidió ninguna, la del escritorio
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
    // Sin bordes: una ventana sin marco del tamaño del escritorio, en su esquina; tapa la pantalla sin tomarla en exclusiva
    const sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
    if (!display_.borderless || before != desktop) {
      window_.create(sf::VideoMode(desktop), gConfig.windowTitle, sf::Style::None);
      recreated = true;
      LOG_INFO("Borderless window enabled: {}x{}", desktop.x, desktop.y);
    }
    window_.setPosition({0, 0});
  } else if (!wasFramed) {
    // Vuelve a la ventana con marco: el tamaño pedido, el previo al salto a pantalla completa o sin bordes, o el de diseño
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
    display_.windowedSize = mode.windowedSize; // El tamaño de ventana pedido se recuerda también en pantalla completa o sin bordes
  }

  if (recreated) {
    ApplyWindowSettings(); // La ventana recreada pierde icono, sincronización vertical, límite de FPS y demás ajustes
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
