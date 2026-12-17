#pragma once
#include <SFML/System/Vector2.hpp>

#include <cstdint>
#include <optional>
#include <vector>

#include "Core/DisplaySettings.h"

// Lo que una escena pide de la ventana del juego.
struct WindowRequest {
  DisplayMode mode; // modo que se quiere, completo
  bool confirm = false; // true: a prueba, con la pregunta y la cuenta atrás del motor, como Alt + Enter

  bool operator==(const WindowRequest &) const = default;
};

// Lo que el motor le cuenta al gestor de su ventana.
struct WindowCapabilities {
  bool changeable = false; // la ventana es del motor y admite peticiones; false: es de un anfitrión
  bool maximizable = false; // el sistema permite maximizar la ventana
  sf::Vector2u minimum; // tamaño de ventana más pequeño que se admite
  std::vector<sf::Vector2u> windowed; // tamaños de ventana que se ofrecen, de menor a mayor
  std::vector<sf::Vector2u> fullscreen; // resoluciones de pantalla completa del sistema, de menor a mayor
};

// La ventana del juego vista desde una escena: en qué modo está, qué tamaños admite y cómo pedir otro. El motor aplica
// la petición al acabar los eventos del frame y la guarda en Save.json. Con la ventana de un anfitrión no se aplica nada.
class WindowManager {
private:
  DisplayMode mode_; // modo aplicado ahora, con el tamaño que tiene cada modo
  sf::Vector2u size_; // tamaño actual de la ventana en píxeles
  WindowCapabilities capabilities_;
  std::uint64_t revision_ = 0; // cuenta los cambios de modo o de tamaño
  std::optional<WindowRequest> request_; // petición que el motor todavía no aplicó
  std::optional<float> trial_; // segundos que le quedan a un cambio a prueba; vacío: no hay ninguno
  std::optional<bool> answer_; // lo que respondió la escena a ese cambio y el motor todavía no leyó; true: se queda
  VideoSettings video_; // la sincronización vertical y el límite de FPS aplicados ahora
  std::optional<VideoSettings> videoRequest_; // lo que una escena pidió de ellos y el motor todavía no aplicó

  DisplayMode Target() const { return request_ ? request_->mode : mode_; } // sobre qué se apoya la siguiente petición del frame
  VideoSettings VideoTarget() const { return videoRequest_.value_or(video_); } // y lo mismo para el ritmo de la ventana

public:
  const DisplayMode &Mode() const { return mode_; }
  sf::Vector2u Size() const { return size_; } // también es la resolución del modo actual
  bool IsFullscreen() const { return mode_.fullscreen; }
  bool IsMaximized() const { return mode_.maximized; }
  bool IsBorderless() const { return mode_.borderless && !mode_.fullscreen; } // ventana sin bordes del tamaño del escritorio
  bool CanChange() const { return capabilities_.changeable; }
  bool CanMaximize() const { return capabilities_.changeable && capabilities_.maximizable && !mode_.fullscreen; } // también sin bordes: maximizada vuelve a tener marco
  const VideoSettings &Video() const { return video_; } // la sincronización vertical y el límite de FPS de ahora
  std::uint64_t Revision() const { return revision_; } // cambia cada vez que cambia el modo o el tamaño: quien dibuja con él sabe cuándo rehacer
  // Tamaños que se ofrecen en ventana o en pantalla completa; vacía con la ventana de un anfitrión.
  const std::vector<sf::Vector2u> &Resolutions(bool fullscreen) const { return fullscreen ? capabilities_.fullscreen : capabilities_.windowed; }

  void Request(const DisplayMode &mode, bool confirm = false); // el modo entero; se ajusta a lo que la ventana admite
  void SetFullscreen(bool fullscreen); // cada modo conserva su tamaño
  void SetResolution(sf::Vector2u size); // tamaño de la ventana o resolución de la pantalla completa, según el modo
  void SetMaximized(bool maximized); // solo en ventana y donde el sistema lo permite; maximizada lleva marco
  void SetBorderless(bool borderless); // ventana sin bordes del tamaño del escritorio; solo en ventana
  // El ritmo de la ventana: se aplica al acabar los eventos del frame, sin pregunta, y se guarda. Con la ventana de un anfitrión no se aplica nada.
  void SetVerticalSync(bool enabled);
  void SetFrameRateLimit(std::optional<unsigned int> limit); // vacío: el del proyecto; 0: sin límite

  // Un cambio a prueba, por Alt + Enter o por una petición con confirm: los segundos que le quedan antes de volver al modo anterior.
  // Una escena con ScenePolicy::handlesDisplayPrompt lo pregunta ella y responde; sin respuesta, el motor lo revierte al vencer.
  std::optional<float> Trial() const { return trial_; }
  void Keep(); // el modo nuevo se queda y se guarda
  void Revert(); // vuelve el modo anterior

  // Lado del motor; las pruebas lo reproducen paso a paso.
  bool HasRequest() const { return request_.has_value(); }
  std::optional<WindowRequest> TakeRequest(); // la petición pendiente, una sola vez
  std::optional<bool> TakeAnswer(); // la respuesta pendiente a un cambio a prueba, una sola vez
  std::optional<VideoSettings> TakeVideoRequest(); // el ritmo pedido para la ventana, una sola vez
  void SyncVideo(const VideoSettings &settings); // el ritmo aplicado ahora
  void SyncTrial(std::optional<float> remaining); // lo que le queda al cambio a prueba; vacío cuando ya no lo hay
  void Sync(const DisplayMode &mode, sf::Vector2u size); // lo que hay aplicado ahora
  void SetCapabilities(WindowCapabilities capabilities);
};
