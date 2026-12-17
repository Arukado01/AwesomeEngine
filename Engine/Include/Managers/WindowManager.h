#pragma once
#include <SFML/System/Vector2.hpp>

#include <cstdint>
#include <optional>
#include <vector>

#include "Core/DisplaySettings.h"

// Lo que una escena pide de la ventana del juego.
struct WindowRequest {
  DisplayMode mode; // modo que se quiere, completo
  bool confirm = false; // pide el cambio a prueba

  bool operator==(const WindowRequest &) const = default;
};

// Lo que el motor cuenta de su ventana.
struct WindowCapabilities {
  bool changeable = false; // la ventana es del motor
  bool maximizable = false; // el sistema permite maximizar la ventana
  sf::Vector2u minimum; // tamaño de ventana más pequeño que se admite
  std::vector<sf::Vector2u> windowed; // tamaños de ventana que se ofrecen, de menor a mayor
  std::vector<sf::Vector2u> fullscreen; // resoluciones de pantalla completa del sistema, de menor a mayor
};

// La ventana del juego vista desde una escena.
class WindowManager {
private:
  DisplayMode mode_; // modo aplicado ahora, con el tamaño que tiene cada modo
  sf::Vector2u size_; // tamaño actual de la ventana en píxeles
  WindowCapabilities capabilities_;
  std::uint64_t revision_ = 0; // cuenta los cambios de modo o de tamaño
  std::optional<WindowRequest> request_; // petición que el motor todavía no aplicó
  std::optional<float> trial_; // segundos que quedan del cambio a prueba
  std::optional<bool> answer_; // respuesta de la escena aún sin leer
  VideoSettings video_; // la sincronización vertical y el límite de FPS aplicados ahora
  std::optional<VideoSettings> videoRequest_; // vídeo pedido aún sin aplicar

  DisplayMode Target() const { return request_ ? request_->mode : mode_; } // sobre qué se apoya la siguiente petición del frame
  VideoSettings VideoTarget() const { return videoRequest_.value_or(video_); } // y lo mismo para el ritmo de la ventana

public:
  const DisplayMode &Mode() const { return mode_; }
  sf::Vector2u Size() const { return size_; } // también es la resolución del modo actual
  bool IsFullscreen() const { return mode_.fullscreen; }
  bool IsMaximized() const { return mode_.maximized; }
  bool IsBorderless() const { return mode_.borderless && !mode_.fullscreen; } // ventana sin bordes del tamaño del escritorio
  bool CanChange() const { return capabilities_.changeable; }
  bool CanMaximize() const { return capabilities_.changeable && capabilities_.maximizable && !mode_.fullscreen; } // se puede maximizar
  const VideoSettings &Video() const { return video_; } // la sincronización vertical y el límite de FPS de ahora
  std::uint64_t Revision() const { return revision_; } // cambia con el modo o el tamaño
  // Tamaños que se ofrecen en ventana o pantalla completa.
  const std::vector<sf::Vector2u> &Resolutions(bool fullscreen) const { return fullscreen ? capabilities_.fullscreen : capabilities_.windowed; }

  void Request(const DisplayMode &mode, bool confirm = false); // pide un modo de pantalla
  void SetFullscreen(bool fullscreen); // cada modo conserva su tamaño
  void SetResolution(sf::Vector2u size); // tamaño o resolución según el modo
  void SetMaximized(bool maximized); // maximiza en ventana
  void SetBorderless(bool borderless); // ventana sin bordes del tamaño del escritorio
  // Fija la sincronización vertical y la guarda.
  void SetVerticalSync(bool enabled);
  void SetFrameRateLimit(std::optional<unsigned int> limit); // vacío para el del proyecto, 0 sin límite

  // Segundos que le quedan a un cambio a prueba.
  std::optional<float> Trial() const { return trial_; }
  void Keep(); // el modo nuevo se queda y se guarda
  void Revert(); // vuelve el modo anterior

  // Lado del motor.
  bool HasRequest() const { return request_.has_value(); }
  std::optional<WindowRequest> TakeRequest(); // la petición pendiente, una sola vez
  std::optional<bool> TakeAnswer(); // respuesta pendiente al cambio a prueba
  std::optional<VideoSettings> TakeVideoRequest(); // el ritmo pedido para la ventana, una sola vez
  void SyncVideo(const VideoSettings &settings); // el ritmo aplicado ahora
  void SyncTrial(std::optional<float> remaining); // tiempo que le queda al cambio a prueba
  void Sync(const DisplayMode &mode, sf::Vector2u size); // lo que hay aplicado ahora
  void SetCapabilities(WindowCapabilities capabilities);
};
