#include "Core/Engine.h"
#include "Core/EngineConfig.h"
#include "Core/Overlay.h"
#include "Utils/Log.h"

#include <algorithm>
#include <string>
#include <vector>

/** Constructor */
Engine::Engine() : window_(sf::VideoMode(sf::Vector2u(gConfig.windowSize)),
                           gConfig.windowTitle),
                   context_(window_),
                   scenes_(SceneFactory::CreateScenes(context_)),
                   currentScene_(nullptr),
                   overlay_(context_.gui),
                   displayPrompt_(context_.gui),
                   cursorWasVisible_(true) {

  // Config.json con problemas: se arranca con valores por defecto y el log dice archivo, campo y causa.
  for (const std::string &issue : gConfig.issues) {
    LOG_ERROR("{}", issue);
  }

  /** Configuración inicial de la ventana */
  ApplyWindowSettings();

  if (gConfig.disableSfmlLogs) { // Si disableSfmlLogs es true, silencia los logs propios de SFML (redirige el stream de errores a null para usar el sistema propio de logs)
    sf::err().rdbuf(nullptr);
  }

  LOG_INFO("Window created");

  RegisterScenes();
  ApplySavedDisplayMode();

  context_.audio.SetGlobalVolume(gConfig.globalVolume); // Aplica el volumen global de audio definido en la configuración
  context_.scenes.ChangeScene("Menu"); // Elegir Escena inicial
}

/** Aplica los ajustes de ventana que se pierden al recrearla (pantalla completa, resolución, etc.) */
void Engine::ApplyWindowSettings() {
  window_.setIcon(sf::Image("Content/Textures/Icon.png"));
  window_.setFramerateLimit(gConfig.frameRateLimit); // Evita saturar CPU/GPU con cuadros que la pantalla no puede mostrar
  window_.setKeyRepeatEnabled(false); // Evita repetición de teclas al mantener presionadas
  window_.setMouseCursorVisible(false); // Oculta el cursor del sistema (AwesomeEngine dibuja el suyo)
  context_.cursor.ForgetCapture(); // La ventana recreada nace sin el ratón capturado

  if (fullscreen_) { // En pantalla completa el tamaño es el del monitor: sin límites
    window_.setMinimumSize(std::nullopt);
  } else {
    window_.setMinimumSize(sf::Vector2u(gConfig.windowSize) / 2u); // Mitad del tamaño de diseño como mínimo
  }
}

/** Registra las escenas que existen y avisa de los botones del menú que apuntan a una que no existe */
void Engine::RegisterScenes() {
  std::vector<std::string> names;
  for (const auto &entry : scenes_) {
    names.push_back(entry.first);
  }
  std::ranges::sort(names); // El mapa no tiene orden: ordenadas, el log es igual en cada arranque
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

/** Aplica el modo de pantalla que el jugador confirmó en una sesión anterior, sin volver a preguntar */
void Engine::ApplySavedDisplayMode() {
  const nlohmann::json saved = context_.save.Get(DISPLAY_SAVE_KEY, nlohmann::json());
  if (saved.is_null()) {
    return; // Nunca se confirmó un modo: se arranca en ventana, como siempre
  }
  if (const auto mode = DisplayModeFromJson(saved)) {
    ApplyDisplayMode(*mode);
  } else {
    LOG_WARNING("Save.json: '{}' has an unknown format; starting windowed", DISPLAY_SAVE_KEY);
  }
}

/** Indica si el bucle principal debe seguir ejecutándose */
bool Engine::IsRunning() const { return window_.isOpen(); }

/** Devuelve verdadero si la ventana tiene el focus actualmente. */
bool Engine::HasFocus() const {
  return window_.hasFocus();
}

/** Hay una ventana modal abierta (pausa o confirmación de pantalla): la escena no recibe nada */
bool Engine::IsModalOpen() const { return overlay_.IsVisible() || displayPrompt_.IsVisible(); }

/** Procesa todos los eventos de la ventana pendientes en este frame */
void Engine::ProcessEvent() {
  context_.input.BeginFrame(); // Los flancos y la rueda solo valen durante un frame

  if (const auto nextScene = context_.scenes.FetchNextScene()) { // Si hay un cambio de escena pendiente, lo aplica antes de procesar eventos
    EventSceneChange(*nextScene);
  }

  while (const auto event = window_.pollEvent()) { // Extrae y reparte cada evento de la cola de la ventana

    event->visit(EngineVisitor{*this}); // El visitor maneja eventos globales del motor (cerrar, redimensionar, etc.)
    context_.gui.ProcessEvent(*event); // La GUI procesa el evento para sus propios widgets

    if (!IsModalOpen()) { // Reenviamos los eventos a la escena solo sin ventana modal (con la pausa o la confirmación abiertas la GUI consume la interacción)
      context_.input.ProcessEvent(*event); // La entrada solo anota lo que la escena va a recibir
      currentScene_->OnEvent(*event); // La escena actual reacciona al evento
    }
  }

  if (const auto selection = overlay_.FetchSelection()) { // Si el usuario seleccionó una opción del overlay de pausa, la consume y la procesa (FetchSelection devuelve vacío tras leerla)
    EventOverlaySelect(*selection);
  }
  if (const auto choice = displayPrompt_.FetchChoice()) { // Botón pulsado en la confirmación de pantalla
    choice == DisplayPromptChoice::Keep ? EventDisplayConfirm() : EventDisplayCancel();
  }
  SyncScenePause();
}

/** Actualiza la lógica del juego una vez por frame */
void Engine::Update() {

  context_.time.Update(); // Actualiza el tiempo con el delta time del frame
  UpdateDisplayConfirmation(); // El plazo de la confirmación corre en tiempo real, también sin foco
  if (!window_.hasFocus()) { // Mantiene el reloj al día sin avanzar la simulación.
    return;
  }
  context_.cursor.Update(context_.time.GetDeltaTime()); // Actualiza el cursor con el delta time del frame

  if (!IsModalOpen()) { // Actualizamos la escena solo sin ventana modal (con la pausa abierta el juego se congela)
    context_.input.Update(); // Calcula los flancos justo antes de que la escena los consulte
    currentScene_->Update(); // Actualiza la lógica de la escena actual
  }
}

/** Dibuja el frame completo en la ventana */
void Engine::Render() {
  window_.clear(); // Limpia el frame anterior

  context_.renderer.Resize(window_.getSize()); // Sincroniza el render con el tamaño de la ventana

  context_.renderer.BeginDrawing(); // Renderiza la escena a un buffer del tamaño de la ventana ->
  currentScene_->Render();

  // Vista 1:1 con la ventana actual: la vista por defecto conserva el tamaño de
  // creación y deformaría el frame si la ventana cambió de tamaño.
  const sf::View windowView(sf::FloatRect({0.f, 0.f},
                                          sf::Vector2f(window_.getSize())));

  window_.setView(windowView);
  window_.draw(sf::Sprite(context_.renderer.FinishDrawing())); // -> y lo dibuja 1:1 (el fondo cubre todo, el contenido conserva el aspecto)

  const sf::View fitView = context_.renderer.GetFitView(window_.getSize());

  context_.gui.UpdateView(fitView); // La GUI se alinea al área de contenido (mismo viewport y coordenadas de diseño)
  context_.gui.Render(); // Encima de la escena se dibuja la GUI (TGUI guarda y restaura la vista por su cuenta)

  window_.setView(fitView); // El cursor personalizado comparte el área de contenido de la escena
  context_.cursor.Render();

  window_.setView(windowView); // Restaura la vista 1:1 para el siguiente frame
  window_.display(); // Muestra el frame terminado
}

/** Evento: el usuario cerró la ventana */
void Engine::EventWindowClose() {
  window_.close();
  LOG_INFO("Window closed");
}

/** Evento: la ventana cambió de tamaño */
void Engine::EventWindowResized(sf::Vector2u size) {
  LOG_INFO("Window resized to: {}x{}", size.x, size.y);
}

/** Evento: la ventana perdió el foco (la escena se pausa) */
void Engine::EventWindowFocusLost() {
  SetScenePaused(true);
  LOG_INFO("Window focus lost");
}

/** Evento: la ventana recuperó el foco (la escena se reanuda, salvo que el overlay esté abierto, en cuyo caso sigue pausada) */
void Engine::EventWindowFocusGained() {
  SyncScenePause();
  LOG_INFO("Window focus gained");
}

/* Pausa o reanuda la escena activa solo cuando su estado cambia. */
void Engine::SetScenePaused(bool paused) {
  context_.time.SetPaused(paused);
  context_.input.SetPaused(paused); // Sin foco o con la pausa abierta, la entrada responde en neutro
  context_.cursor.ApplyCapture(!paused); // Sin foco o con una ventana modal se suelta el ratón
  if (currentScene_ && scenePaused_ != paused) {
    scenePaused_ = paused;
    // Cada escena pausa o reanuda sus propios sonidos.
    currentScene_->OnPause(paused);
  }
}

/* Mantiene la escena pausada si hay una ventana modal abierta o la ventana no tiene el foco. */
void Engine::SyncScenePause() {
  SetScenePaused(IsModalOpen() || !window_.hasFocus());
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
  context_.cursor.SetCaptured(false); // El ratón vuelve libre: si la escena nueva lo quiere, lo pide en Start

  currentScene_ = nextScene; // Cambia a la nueva escena e inicializa su estado
  context_.time.SetPaused(IsModalOpen() || !window_.hasFocus());
  currentScene_->Start();
  scenePaused_ = false;
  SyncScenePause();
}

/** Evento: reiniciar la escena actual */
void Engine::EventSceneRestart() {
  overlay_.SetVisible(false);
  context_.scenes.RestartCurrentScene();
}

/** Evento: volver al menú principal */
void Engine::EventSceneMenuReturn() {
  // Cierra el overlay de pausa antes de cambiar de escena
  overlay_.SetVisible(false);
  context_.scenes.ChangeScene("Menu");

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
    EventWindowClose();
    break;
  default:
    break;
  }
}

/** Evento: alternar pantalla completa (Alt + Enter); el modo nuevo queda a prueba hasta confirmarlo */
void Engine::EventFullscreenToggle() {
  if (displayConfirmation_.IsPending()) { // Alt + Enter otra vez antes de confirmar: se deshace
    EventDisplayCancel();
    return;
  }

  const DisplayMode previous{fullscreen_};
  const DisplayMode requested{!fullscreen_};
  ApplyDisplayMode(requested);
  displayConfirmation_.Request(previous, requested, context_.time.GetRealTime());
  SetDisplayPromptVisible(true);
}

/** Evento: el jugador mantiene el modo nuevo (Enter o botón Mantener); solo ahora se guarda */
void Engine::EventDisplayConfirm() {
  const auto mode = displayConfirmation_.Confirm();
  if (!mode) {
    return; // Enter sin cambio pendiente: es una tecla más para la escena
  }

  context_.save.Set(DISPLAY_SAVE_KEY, ToJson(*mode));
  if (const SaveResult saved = context_.save.Flush(); !saved) {
    LOG_ERROR("Display mode kept but not saved: {}", saved.message);
  }
  LOG_INFO("Display mode confirmed: {}", mode->fullscreen ? "fullscreen" : "windowed");
  SetDisplayPromptVisible(false);
}

/** Evento: el jugador revierte el cambio (Esc o botón Revertir) */
void Engine::EventDisplayCancel() {
  if (const auto previous = displayConfirmation_.Cancel()) {
    LOG_INFO("Display change reverted");
    ApplyDisplayMode(*previous);
    SetDisplayPromptVisible(false);
  }
}

/** Revierte el cambio de pantalla si venció el plazo y, si no, actualiza la cuenta atrás */
void Engine::UpdateDisplayConfirmation() {
  const sf::Time now = context_.time.GetRealTime();
  if (const auto previous = displayConfirmation_.Expire(now)) {
    LOG_INFO("Display change not confirmed in time: reverting");
    ApplyDisplayMode(*previous);
    SetDisplayPromptVisible(false);
  } else if (displayConfirmation_.IsPending()) {
    displayPrompt_.SetRemaining(displayConfirmation_.Remaining(now).asSeconds());
  }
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

/** Aplica un modo de pantalla recreando la ventana; no pregunta ni guarda */
void Engine::ApplyDisplayMode(DisplayMode mode) {
  if (mode.fullscreen == fullscreen_) {
    return;
  }
  fullscreen_ = mode.fullscreen;

  if (fullscreen_) {
    lastWindowedSize_ = window_.getSize(); // Recuerda el tamaño para restaurarlo al volver
    // Pantalla completa con el modo actual del escritorio
    window_.create(sf::VideoMode::getDesktopMode(), gConfig.windowTitle, sf::State::Fullscreen);
    LOG_INFO("Fullscreen enabled: {}x{}", window_.getSize().x, window_.getSize().y);
  } else {
    // Vuelve a la ventana: tamaño previo al salto a pantalla completa, o el de diseño
    const sf::Vector2u size =
        lastWindowedSize_.value_or(sf::Vector2u(gConfig.windowSize));
    window_.create(sf::VideoMode(size), gConfig.windowTitle, sf::Style::Default);
    LOG_INFO("Fullscreen disabled: {}x{}", size.x, size.y);
  }

  ApplyWindowSettings(); // La ventana recreada pierde icono, límite de FPS y demás ajustes
  window_.requestFocus(); // Recrear la ventana no roba el foco: se reclama explícitamente

  // Recrear la ventana no genera evento Resized: se avisa a la GUI del tamaño nuevo
  context_.gui.ProcessEvent(sf::Event{sf::Event::Resized{window_.getSize()}});
}
