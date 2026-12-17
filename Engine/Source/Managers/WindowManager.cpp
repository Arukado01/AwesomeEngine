#include "Managers/WindowManager.h"

#include <algorithm>
#include <utility>

void WindowManager::Request(const DisplayMode &mode, bool confirm) {
  if (!capabilities_.changeable) {
    return; // la ventana de un anfitrión no se toca
  }
  DisplayMode wanted = SanitizeDisplayMode(mode, capabilities_.fullscreen, capabilities_.minimum);
  if (!capabilities_.maximizable) {
    wanted.maximized = false;
  }
  request_ = WindowRequest{wanted, confirm};
}

void WindowManager::SetFullscreen(bool fullscreen) {
  DisplayMode mode = Target();
  mode.fullscreen = fullscreen;
  Request(mode);
}

void WindowManager::SetResolution(sf::Vector2u size) {
  DisplayMode mode = Target();
  if (mode.fullscreen) {
    mode.fullscreenSize = size;
  } else {
    mode.windowedSize = size;
    mode.maximized = false; // una ventana maximizada no tiene tamaño propio
  }
  Request(mode);
}

void WindowManager::SetMaximized(bool maximized) {
  DisplayMode mode = Target();
  if (mode.fullscreen || (mode.borderless && !(maximized && capabilities_.maximizable))) {
    return; // en pantalla completa no hay qué maximizar; sin bordes no lo está, y solo se pasa a maximizada donde se puede
  }
  mode.maximized = maximized;
  mode.borderless = false; // maximizada lleva marco
  Request(mode);
}

void WindowManager::SetBorderless(bool borderless) {
  DisplayMode mode = Target();
  if (mode.fullscreen) {
    return;
  }
  mode.borderless = borderless;
  Request(mode);
}

void WindowManager::SetVerticalSync(bool enabled) {
  if (!capabilities_.changeable) {
    return; // la ventana de un anfitrión no se toca
  }
  VideoSettings settings = VideoTarget();
  settings.verticalSync = enabled;
  videoRequest_ = settings;
}

void WindowManager::SetFrameRateLimit(std::optional<unsigned int> limit) {
  if (!capabilities_.changeable) {
    return;
  }
  VideoSettings settings = VideoTarget();
  settings.frameRateLimit = limit ? std::optional<unsigned int>(std::min(*limit, FRAME_RATE_LIMIT_MAXIMUM)) : std::nullopt;
  videoRequest_ = settings;
}

std::optional<VideoSettings> WindowManager::TakeVideoRequest() { return std::exchange(videoRequest_, std::nullopt); }

void WindowManager::SyncVideo(const VideoSettings &settings) { video_ = settings; }

// Sin un cambio a prueba no hay nada que responder: la respuesta no se guarda para el siguiente.
void WindowManager::Keep() {
  if (trial_) {
    answer_ = true;
  }
}

void WindowManager::Revert() {
  if (trial_) {
    answer_ = false;
  }
}

std::optional<WindowRequest> WindowManager::TakeRequest() { return std::exchange(request_, std::nullopt); }

std::optional<bool> WindowManager::TakeAnswer() { return std::exchange(answer_, std::nullopt); }

void WindowManager::SyncTrial(std::optional<float> remaining) {
  trial_ = remaining;
  if (!trial_) {
    answer_.reset(); // la prueba terminó por otro lado: una respuesta tardía no vale para la siguiente
  }
}

void WindowManager::Sync(const DisplayMode &mode, sf::Vector2u size) {
  if (mode == mode_ && size == size_) {
    return;
  }
  mode_ = mode;
  size_ = size;
  ++revision_;
}

void WindowManager::SetCapabilities(WindowCapabilities capabilities) { capabilities_ = std::move(capabilities); }
