#include "Core/DisplaySettings.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace {
  // Orden de las listas de tamaños: por ancho y, a igual ancho, por alto.
  bool SizeOrder(sf::Vector2u a, sf::Vector2u b) { return a.x == b.x ? a.y < b.y : a.x < b.x; }

  void AddUnique(std::vector<sf::Vector2u> &sizes, sf::Vector2u size) {
    if (std::ranges::find(sizes, size) == sizes.end()) {
      sizes.push_back(size);
    }
  }

  bool Reaches(sf::Vector2u size, sf::Vector2u minimum) { return size.x >= minimum.x && size.y >= minimum.y; }

  // [ancho, alto] con dos enteros entre 1 y el límite; cualquier otra cosa no es un tamaño.
  std::optional<sf::Vector2u> SizeFromJson(const nlohmann::json &json) {
    if (!json.is_array() || json.size() != 2) {
      return std::nullopt;
    }
    sf::Vector2u size;
    unsigned int *sides[] = {&size.x, &size.y};
    for (std::size_t index = 0; index < 2; ++index) {
      if (!json[index].is_number_unsigned()) {
        return std::nullopt;
      }
      const auto side = json[index].get<std::uint64_t>();
      if (side < 1 || side > DISPLAY_SIZE_LIMIT) {
        return std::nullopt;
      }
      *sides[index] = static_cast<unsigned int>(side);
    }
    return size;
  }
} // namespace

nlohmann::json ToJson(DisplayMode mode) {
  nlohmann::json json = {{"fullscreen", mode.fullscreen}};
  // Lo que no dice nada no se escribe: un modo que solo alterna la pantalla completa se guarda como siempre.
  if (mode.windowedSize != sf::Vector2u{}) {
    json["windowed"] = {mode.windowedSize.x, mode.windowedSize.y};
  }
  if (mode.fullscreenSize != sf::Vector2u{}) {
    json["fullscreenSize"] = {mode.fullscreenSize.x, mode.fullscreenSize.y};
  }
  if (mode.maximized) {
    json["maximized"] = true;
  }
  if (mode.borderless) {
    json["borderless"] = true;
  }
  return json;
}

std::optional<DisplayMode> DisplayModeFromJson(const nlohmann::json &json) {
  if (!json.is_object()) {
    return std::nullopt;
  }
  const auto fullscreen = json.find("fullscreen");
  if (fullscreen == json.end() || !fullscreen->is_boolean()) {
    return std::nullopt;
  }
  DisplayMode mode{fullscreen->get<bool>()};
  // Los tamaños, maximizar y sin bordes son opcionales; si están, tienen que estar bien escritos.
  const std::pair<const char *, sf::Vector2u *> sizes[] = {{"windowed", &mode.windowedSize}, {"fullscreenSize", &mode.fullscreenSize}};
  for (const auto &[key, target] : sizes) {
    if (const auto found = json.find(key); found != json.end()) {
      const auto size = SizeFromJson(*found);
      if (!size) {
        return std::nullopt;
      }
      *target = *size;
    }
  }
  const std::pair<const char *, bool *> flags[] = {{"maximized", &mode.maximized}, {"borderless", &mode.borderless}};
  for (const auto &[key, target] : flags) {
    if (const auto found = json.find(key); found != json.end()) {
      if (!found->is_boolean()) {
        return std::nullopt;
      }
      *target = found->get<bool>();
    }
  }
  return mode;
}

nlohmann::json ToJson(VideoSettings settings) {
  nlohmann::json json = {{"verticalSync", settings.verticalSync}};
  if (settings.frameRateLimit) { // sin elegir, vale el del proyecto: no se escribe
    json["frameRateLimit"] = *settings.frameRateLimit;
  }
  return json;
}

std::optional<VideoSettings> VideoSettingsFromJson(const nlohmann::json &json) {
  if (!json.is_object()) {
    return std::nullopt;
  }
  const auto sync = json.find("verticalSync");
  if (sync == json.end() || !sync->is_boolean()) {
    return std::nullopt;
  }
  VideoSettings settings{sync->get<bool>()};
  if (const auto limit = json.find("frameRateLimit"); limit != json.end()) {
    if (!limit->is_number_unsigned() || limit->get<std::uint64_t>() > FRAME_RATE_LIMIT_MAXIMUM) {
      return std::nullopt;
    }
    settings.frameRateLimit = static_cast<unsigned int>(limit->get<std::uint64_t>());
  }
  return settings;
}

unsigned int EffectiveFrameRateLimit(const VideoSettings &settings, unsigned int project) {
  return settings.verticalSync ? 0u : settings.frameRateLimit.value_or(project);
}

std::vector<sf::Vector2u> WindowedResolutions(sf::Vector2u desktop, sf::Vector2u design, sf::Vector2u minimum) {
  constexpr std::array<sf::Vector2u, 7> common = {{{1280, 720}, {1366, 768}, {1440, 900}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}}};
  std::vector<sf::Vector2u> sizes;
  const auto fits = [&](sf::Vector2u size) { return Reaches(size, minimum) && size.x <= desktop.x && size.y <= desktop.y; };
  for (const sf::Vector2u size : common) {
    if (fits(size)) {
      AddUnique(sizes, size);
    }
  }
  if (fits(design)) {
    AddUnique(sizes, design);
  }
  if (desktop != sf::Vector2u{}) {
    AddUnique(sizes, desktop);
  }
  std::ranges::sort(sizes, SizeOrder);
  return sizes;
}

std::vector<sf::Vector2u> FullscreenResolutions(std::span<const sf::Vector2u> system, sf::Vector2u desktop, sf::Vector2u minimum) {
  std::vector<sf::Vector2u> sizes;
  for (const sf::Vector2u size : system) {
    if (Reaches(size, minimum)) {
      AddUnique(sizes, size);
    }
  }
  if (desktop != sf::Vector2u{}) {
    AddUnique(sizes, desktop);
  }
  std::ranges::sort(sizes, SizeOrder);
  return sizes;
}

DisplayMode SanitizeDisplayMode(DisplayMode mode, std::span<const sf::Vector2u> fullscreen, sf::Vector2u minimum) {
  if (mode.windowedSize != sf::Vector2u{}) {
    mode.windowedSize = {std::clamp(mode.windowedSize.x, std::min(minimum.x, DISPLAY_SIZE_LIMIT), DISPLAY_SIZE_LIMIT),
                         std::clamp(mode.windowedSize.y, std::min(minimum.y, DISPLAY_SIZE_LIMIT), DISPLAY_SIZE_LIMIT)};
  }
  if (std::ranges::find(fullscreen, mode.fullscreenSize) == fullscreen.end()) {
    mode.fullscreenSize = {}; // una resolución que el sistema no ofrece: la del escritorio
  }
  if (mode.fullscreen) {
    mode.maximized = false;
    mode.borderless = false; // sin bordes es una forma de ventana
  }
  if (mode.borderless) {
    mode.maximized = false; // ya ocupa todo el escritorio
  }
  return mode;
}

void DisplayConfirmation::Request(DisplayMode previous, DisplayMode requested, sf::Time now, sf::Time timeout) {
  const DisplayMode confirmed = pending_ ? pending_->previous : previous;
  pending_ = Pending{confirmed, requested, now + timeout};
}

sf::Time DisplayConfirmation::Remaining(sf::Time now) const {
  return pending_ ? std::max(pending_->deadline - now, sf::Time::Zero) : sf::Time::Zero;
}

std::optional<DisplayMode> DisplayConfirmation::Confirm() {
  if (!pending_) {
    return std::nullopt;
  }
  return std::exchange(pending_, std::nullopt)->requested;
}

std::optional<DisplayMode> DisplayConfirmation::Cancel() {
  if (!pending_) {
    return std::nullopt;
  }
  return std::exchange(pending_, std::nullopt)->previous;
}

std::optional<DisplayMode> DisplayConfirmation::Expire(sf::Time now) {
  if (!pending_ || now < pending_->deadline) {
    return std::nullopt;
  }
  return Cancel();
}
