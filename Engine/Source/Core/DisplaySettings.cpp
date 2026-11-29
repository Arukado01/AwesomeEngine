#include "Core/DisplaySettings.h"

#include <algorithm>
#include <utility>

nlohmann::json ToJson(DisplayMode mode) { return {{"fullscreen", mode.fullscreen}}; }

std::optional<DisplayMode> DisplayModeFromJson(const nlohmann::json &json) {
  if (!json.is_object()) {
    return std::nullopt;
  }
  const auto fullscreen = json.find("fullscreen");
  if (fullscreen == json.end() || !fullscreen->is_boolean()) {
    return std::nullopt;
  }
  return DisplayMode{fullscreen->get<bool>()};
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
