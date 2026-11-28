#include "Managers/WindowManager.h"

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
  if (mode.fullscreen) {
    return;
  }
  mode.maximized = maximized;
  Request(mode);
}

std::optional<WindowRequest> WindowManager::TakeRequest() { return std::exchange(request_, std::nullopt); }

void WindowManager::Sync(const DisplayMode &mode, sf::Vector2u size) {
  if (mode == mode_ && size == size_) {
    return;
  }
  mode_ = mode;
  size_ = size;
  ++revision_;
}

void WindowManager::SetCapabilities(WindowCapabilities capabilities) { capabilities_ = std::move(capabilities); }
