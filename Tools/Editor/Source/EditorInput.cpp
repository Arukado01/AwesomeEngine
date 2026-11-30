#include "Editor/EditorInput.h"

#include <algorithm>
#include <cfloat>

namespace AeEditor {
  namespace {
    constexpr int MOUSE_BUTTONS = 5; // izquierdo, derecho, central y dos laterales, como SFML

    // Mismo número de botón en SFML e ImGui, o -1.
    int ButtonIndex(sf::Mouse::Button button) {
      const int index = static_cast<int>(button);
      return index >= 0 && index < MOUSE_BUTTONS ? index : -1;
    }
  } // namespace

  EditorInput::EditorInput() : last_(-FLT_MAX, -FLT_MAX) {}

  void EditorInput::Position(sf::Vector2i client, ImVec2 origin, ImGuiIO &io) {
    last_ = ImVec2(origin.x + static_cast<float>(client.x), origin.y + static_cast<float>(client.y));
    io.AddMousePosEvent(last_.x, last_.y);
  }

  void EditorInput::NoPosition(ImGuiIO &io) {
    last_ = ImVec2(-FLT_MAX, -FLT_MAX); // convenio de ImGui para sin ratón
    io.AddMousePosEvent(last_.x, last_.y);
  }

  bool EditorInput::Mouse(const sf::Event &event, std::uintptr_t window, ImVec2 origin, ImGuiIO &io) {
    if (const auto *moved = event.getIf<sf::Event::MouseMoved>()) {
      // Sin botones, el movimiento va a la ventana de debajo.
      if (buttons_ == 0 && std::ranges::find(inside_, window) == inside_.end()) {
        inside_.push_back(window);
      }
      Position(moved->position, origin, io);
      return true;
    }
    if (const auto *pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
      if (const int button = ButtonIndex(pressed->button); button >= 0) {
        Position(pressed->position, origin, io); // el botón cuenta en el punto exacto donde se pulsó
        io.AddMouseButtonEvent(button, true);
        buttons_ |= 1u << button;
      }
      return true;
    }
    if (const auto *released = event.getIf<sf::Event::MouseButtonReleased>()) {
      if (const int button = ButtonIndex(released->button); button >= 0) {
        Position(released->position, origin, io);
        io.AddMouseButtonEvent(button, false);
        buttons_ &= ~(1u << button);
        if (buttons_ == 0 && inside_.empty()) {
          NoPosition(io); // arrastre acabado fuera, ya no hay ratón
        }
      }
      return true;
    }
    if (const auto *wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
      Position(wheel->position, origin, io);
      if (wheel->wheel == sf::Mouse::Wheel::Vertical) {
        io.AddMouseWheelEvent(0.f, wheel->delta);
      } else {
        io.AddMouseWheelEvent(wheel->delta, 0.f);
      }
      return true;
    }
    if (event.is<sf::Event::MouseEntered>()) {
      if (std::ranges::find(inside_, window) == inside_.end()) {
        inside_.push_back(window);
      }
      return true; // la posición llega con el movimiento que sigue
    }
    if (event.is<sf::Event::MouseLeft>()) {
      WindowClosed(window, io);
      return true;
    }
    return false;
  }

  void EditorInput::Focus(bool focused, ImGuiIO &io) {
    if (!focusKnown_ || focused != focused_) {
      io.AddFocusEvent(focused);
      focusKnown_ = true;
      focused_ = focused;
    }
  }

  void EditorInput::WindowClosed(std::uintptr_t window, ImGuiIO &io) {
    std::erase(inside_, window);
    // Con un botón pulsado el ratón sigue capturado hasta soltar.
    if (inside_.empty() && buttons_ == 0) {
      NoPosition(io);
    }
  }
} // namespace AeEditor
