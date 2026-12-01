#include "Managers/InputManager.h"

#include <SFML/Window/Joystick.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

#include <algorithm>
#include <variant>

namespace {
  // Lee el teclado, el ratón y el mando reales.
  class SfmlInputDevice final : public InputDevice {
  public:
    bool KeyDown(sf::Keyboard::Scan key) const override { return sf::Keyboard::isKeyPressed(key); }
    bool MouseDown(sf::Mouse::Button button) const override { return sf::Mouse::isButtonPressed(button); }
    bool JoystickDown(unsigned int id, unsigned int button) const override { return sf::Joystick::isButtonPressed(id, button); }
    float JoystickAxis(unsigned int id, sf::Joystick::Axis axis) const override { return sf::Joystick::getAxisPosition(id, axis); }
  };

  const SfmlInputDevice sfmlDevice{}; // sin estado, compartida por todos los gestores

  // Anota las acciones cuyo control coincide con el evento.
  template <typename T, typename Match>
  void MarkActions(const std::unordered_multimap<int, Input::Binding> &bindings,
                   std::unordered_set<int> &actions, Match matches) {
    for (const auto &[action, binding] : bindings) {
      if (const T *control = std::get_if<T>(&binding); control && matches(*control)) {
        actions.insert(action);
      }
    }
  }

  // Compara el botón físico del mismo mando.
  bool SameJoystickButton(const Input::Gamepad &binding, unsigned int id, unsigned int button) {
    return binding.id == static_cast<int>(id) &&
           Input::LogicalToHardware(binding.button, binding.id) == static_cast<int>(button);
  }
} // namespace

InputManager::InputManager() : InputManager(sfmlDevice) {}
InputManager::InputManager(const InputDevice &device) : device_(&device) {}

void InputManager::Bind(int action, const Input::Binding &binding) {
  bindings_.emplace(action, binding);
  // Un control nuevo reinicia el flanco.
  actions_[action].wasDown.reset();
}

void InputManager::Clear() {
  bindings_.clear();
  actions_.clear();
  BeginFrame();
}

bool InputManager::Pressed(int action) const { return !paused_ && IsDown(action); }

bool InputManager::JustPressed(int action) const {
  const auto state = actions_.find(action);
  return !paused_ && state != actions_.end() && state->second.pressed;
}

bool InputManager::JustReleased(int action) const {
  const auto state = actions_.find(action);
  return !paused_ && state != actions_.end() && state->second.released;
}

float InputManager::WheelDelta(sf::Mouse::Wheel wheel) const {
  if (paused_) {
    return 0.f;
  }
  return wheel == sf::Mouse::Wheel::Vertical ? wheelVertical_ : wheelHorizontal_;
}

sf::Vector2f InputManager::MouseDelta() const { return paused_ ? sf::Vector2f{} : mouseDelta_; }

void InputManager::BeginFrame() {
  pressEvents_.clear();
  releaseEvents_.clear();
  wheelVertical_ = 0.f;
  wheelHorizontal_ = 0.f;
  mouseDelta_ = {};

  for (auto &entry : actions_) {
    entry.second.pressed = false; // un flanco solo vale durante el frame en que ocurrió
    entry.second.released = false;
  }
}

void InputManager::ProcessEvent(const sf::Event &event) {
  if (paused_) {
    return; // no guarda lo que llega en pausa
  }

  if (const auto *keyDown = event.getIf<sf::Event::KeyPressed>()) {
    MarkActions<Input::Keyboard>(bindings_, pressEvents_,
                                 [&](const Input::Keyboard &binding) { return binding.key == keyDown->scancode; });
  } else if (const auto *keyUp = event.getIf<sf::Event::KeyReleased>()) {
    MarkActions<Input::Keyboard>(bindings_, releaseEvents_,
                                 [&](const Input::Keyboard &binding) { return binding.key == keyUp->scancode; });
  } else if (const auto *mouseDown = event.getIf<sf::Event::MouseButtonPressed>()) {
    MarkActions<Input::Mouse>(bindings_, pressEvents_,
                              [&](const Input::Mouse &binding) { return binding.button == mouseDown->button; });
  } else if (const auto *mouseUp = event.getIf<sf::Event::MouseButtonReleased>()) {
    MarkActions<Input::Mouse>(bindings_, releaseEvents_,
                              [&](const Input::Mouse &binding) { return binding.button == mouseUp->button; });
  } else if (const auto *padDown = event.getIf<sf::Event::JoystickButtonPressed>()) {
    MarkActions<Input::Gamepad>(bindings_, pressEvents_, [&](const Input::Gamepad &binding) {
      return SameJoystickButton(binding, padDown->joystickId, padDown->button);
    });
  } else if (const auto *padUp = event.getIf<sf::Event::JoystickButtonReleased>()) {
    MarkActions<Input::Gamepad>(bindings_, releaseEvents_, [&](const Input::Gamepad &binding) {
      return SameJoystickButton(binding, padUp->joystickId, padUp->button);
    });
  } else if (const auto *wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
    (wheel->wheel == sf::Mouse::Wheel::Vertical ? wheelVertical_ : wheelHorizontal_) += wheel->delta;
  } else if (const auto *moved = event.getIf<sf::Event::MouseMovedRaw>()) {
    mouseDelta_ += sf::Vector2f(moved->delta); // movimiento físico, sin aceleración ni tope del borde
  }
}

void InputManager::Update() {
  if (paused_) {
    return;
  }

  for (auto &[action, state] : actions_) {
    const bool down = IsDown(action);
    const bool known = state.wasDown.has_value(); // sin referencia no hay flanco
    const bool before = state.wasDown.value_or(false);

    // Se activó en este frame.
    state.pressed = !before && ((known && down) || pressEvents_.contains(action));
    // Se soltó en este frame.
    state.released = !down && ((known && before) || releaseEvents_.contains(action));
    state.wasDown = down;
  }
}

void InputManager::SetPaused(bool paused) {
  if (paused == paused_) {
    return; // solo actúan los cambios
  }

  paused_ = paused;
  if (paused) {
    BeginFrame(); // descarta lo anotado antes de pausar
    for (auto &entry : actions_) {
      entry.second.wasDown.reset(); // lo que siga pulsado no cuenta como nuevo
    }
  }
}

// Copia ordenada por acción.
std::vector<std::pair<int, Input::Binding>> InputManager::Bindings() const {
  std::vector<std::pair<int, Input::Binding>> list(bindings_.begin(), bindings_.end());
  std::ranges::stable_sort(list, {}, &std::pair<int, Input::Binding>::first);
  return list;
}

// Pulsada si lo está cualquiera de sus bindings.
bool InputManager::IsDown(int action) const {
  const auto [first, last] = bindings_.equal_range(action);

  return std::any_of(first, last, [this](const auto &entry) {
    return std::visit([this](const auto &binding) { return this->Pressed(binding); }, entry.second);
  });
}

bool InputManager::Pressed(const Input::Keyboard &binding) const {
  return device_->KeyDown(binding.key);
}

bool InputManager::Pressed(const Input::Mouse &binding) const {
  return device_->MouseDown(binding.button);
}

bool InputManager::Pressed(const Input::Gamepad &binding) const {
  const auto button = Input::LogicalToHardware(binding.button, binding.id);
  return button && device_->JoystickDown(static_cast<unsigned int>(binding.id), static_cast<unsigned int>(*button));
}

// Pasa el eje a -1..1 y lo compara con el umbral.
bool InputManager::Pressed(const Input::Axis &binding) const {
  const float axis = device_->JoystickAxis(static_cast<unsigned int>(binding.id), binding.axis) / 100;
  return (binding.threshold >= 0) ? axis > binding.threshold : axis < binding.threshold;
}
