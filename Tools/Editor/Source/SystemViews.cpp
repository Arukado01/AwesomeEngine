#include "Editor/SystemViews.h"

#include "Editor/Strings.h"

#include <SFML/System/String.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <variant>

namespace AeEditor {
  namespace {
    constexpr std::size_t BIN_COUNT = 25000; // MAX_MS / BIN_MS; la casilla siguiente guarda lo que se sale
    constexpr std::string_view FAILURE_PREFIX = "Failed to load "; // lo que escribe ResourceManager antes del tipo

    template <typename... Arguments>
    std::string Printf(const char *format, Arguments... arguments) {
      char text[160];
      std::snprintf(text, sizeof(text), format, arguments...);
      return text;
    }

    // Los botones del mando con el nombre lógico del motor (Utils/InputBindings.h), en el orden de su enumeración.
    const char *ButtonName(GamepadButton button) {
      static constexpr std::array<const char *, 12> NAMES = {Strings::PAD_WEST, Strings::PAD_SOUTH, Strings::PAD_EAST, Strings::PAD_NORTH,
                                                             "L1", "R1", "L2", "R2", "Select", "Start", "L3", "R3"};
      const auto index = static_cast<std::size_t>(button);
      return index < NAMES.size() ? NAMES[index] : "?";
    }

    const char *MouseName(sf::Mouse::Button button) {
      switch (button) {
      case sf::Mouse::Button::Left:
        return Strings::MOUSE_LEFT;
      case sf::Mouse::Button::Right:
        return Strings::MOUSE_RIGHT;
      case sf::Mouse::Button::Middle:
        return Strings::MOUSE_MIDDLE;
      case sf::Mouse::Button::Extra1:
        return "X1";
      case sf::Mouse::Button::Extra2:
        return "X2";
      }
      return "?";
    }

    const char *AxisName(sf::Joystick::Axis axis) {
      static constexpr std::array<const char *, 8> NAMES = {"X", "Y", "Z", "R", "U", "V", "PovX", "PovY"};
      const auto index = static_cast<std::size_t>(axis);
      return index < NAMES.size() ? NAMES[index] : "?";
    }

    // El nombre de la tecla en el idioma del sistema; si no tiene, su código.
    std::string KeyName(sf::Keyboard::Scan key) {
      const sf::String description = sf::Keyboard::getDescription(key);
      const auto utf8 = description.toUtf8();
      std::string name(reinterpret_cast<const char *>(utf8.data()), utf8.size());
      return name.empty() ? Printf(Strings::KEY_CODE, static_cast<int>(key)) : name;
    }
  } // namespace

  void FrameStats::Add(float milliseconds) {
    if (!std::isfinite(milliseconds) || milliseconds < 0.f) {
      return;
    }
    if (bins_.empty()) {
      bins_.assign(BIN_COUNT + 1, 0);
    }
    const auto bin = static_cast<std::size_t>(std::min(milliseconds, MAX_MS) / BIN_MS);
    ++bins_[std::min(bin, BIN_COUNT)];
    ++count_;
    sum_ += milliseconds;
    last_ = milliseconds;
    max_ = std::max(max_, milliseconds);
  }

  void FrameStats::Reset() { *this = FrameStats(); }

  float FrameStats::Mean() const { return count_ == 0 ? 0.f : static_cast<float>(sum_ / static_cast<double>(count_)); }

  float FrameStats::Percentile(float fraction) const {
    if (count_ == 0) {
      return 0.f;
    }
    const double wanted = std::ceil(std::clamp(static_cast<double>(fraction), 0.0, 1.0) * static_cast<double>(count_));
    const std::uint64_t rank = std::max<std::uint64_t>(1, static_cast<std::uint64_t>(wanted));
    std::uint64_t seen = 0;
    for (std::size_t bin = 0; bin < bins_.size(); ++bin) {
      seen += bins_[bin];
      if (seen >= rank) {
        // El borde superior de la casilla, sin pasar del máximo visto: con muestras iguales, p50 es esa muestra.
        return bin >= BIN_COUNT ? max_ : std::min(static_cast<float>(bin + 1) * BIN_MS, max_);
      }
    }
    return max_;
  }

  std::string DescribeBinding(const Input::Binding &binding) {
    if (const auto *key = std::get_if<Input::Keyboard>(&binding)) {
      return std::string(Strings::BINDING_KEYBOARD) + ": " + KeyName(key->key);
    }
    if (const auto *mouse = std::get_if<Input::Mouse>(&binding)) {
      return std::string(Strings::BINDING_MOUSE) + ": " + MouseName(mouse->button);
    }
    if (const auto *pad = std::get_if<Input::Gamepad>(&binding)) {
      return Printf(Strings::BINDING_GAMEPAD, pad->id) + ": " + ButtonName(pad->button);
    }
    const auto &axis = std::get<Input::Axis>(binding);
    // El signo del umbral es la dirección del eje: negativo, hacia la izquierda o hacia arriba.
    return Printf(Strings::BINDING_GAMEPAD, axis.id) + ": " +
           Printf(Strings::BINDING_AXIS, AxisName(axis.axis), axis.threshold < 0.f ? "-" : "+", std::fabs(axis.threshold));
  }

  std::optional<ResourceFailure> ParseResourceFailure(std::string_view message) {
    if (!message.starts_with(FAILURE_PREFIX)) {
      return std::nullopt;
    }
    message.remove_prefix(FAILURE_PREFIX.size());
    const std::size_t colon = message.find(": ");
    if (colon == std::string_view::npos) {
      return std::nullopt;
    }
    ResourceFailure failure{std::string(message.substr(0, colon)), std::string(message.substr(colon + 2))};
    constexpr std::array<std::string_view, 4> KINDS = {"texture", "sound", "font", "music"};
    if (std::ranges::find(KINDS, failure.kind) == KINDS.end() || failure.name.empty()) {
      return std::nullopt; // otro mensaje que empieza igual, por ejemplo el de una captura
    }
    return failure;
  }

  std::optional<nlohmann::json> ParseSaveValue(std::string_view text, std::string &error) {
    error.clear();
    try {
      return nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception &cause) {
      error = cause.what();
    }
    return std::nullopt;
  }

  bool SaveEditable(const SaveManager &save) {
    const SaveStatus status = save.LoadResult().status;
    return status == SaveStatus::Ok || status == SaveStatus::Missing;
  }

  SaveResult ApplySaveChange(SaveManager &save, const SaveChange &change) {
    if (!SaveEditable(save)) {
      // Lo mismo que respondería Flush: el archivo que no se entendió se conserva tal cual para recuperarlo.
      return {save.LoadResult().status, "Save blocked to preserve the original. " + save.LoadResult().message};
    }
    if (change.value) {
      save.Set(change.key, *change.value);
    } else {
      save.Erase(change.key);
    }
    return save.Flush();
  }
} // namespace AeEditor
