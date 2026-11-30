#pragma once

#include <SFML/Window/Event.hpp>

#include <imgui.h>

#include <cstdint>
#include <vector>

namespace AeEditor {
  // Ratón y foco de varias ventanas para Dear ImGui.
  class EditorInput {
  private:
    std::vector<std::uintptr_t> inside_; // ventanas del editor que tienen el ratón encima
    unsigned buttons_ = 0; // botones pulsados, con alguno el ratón sigue capturado
    bool focusKnown_ = false; // ImGui ya sabe si la aplicación está activa
    bool focused_ = false;

  public:
    // Traduce un evento de ratón, el teclado sigue por ImGui-SFML.
    bool Mouse(const sf::Event &event, std::uintptr_t window, ImVec2 origin, ImGuiIO &io);

    // Foco si alguna ventana está delante, avisa solo si cambia.
    void Focus(bool focused, ImGuiIO &io);

    void WindowClosed(std::uintptr_t window, ImGuiIO &io); // la ventana se va y pierde el ratón

    bool MouseOverEditor() const { return !inside_.empty(); }
  };
} // namespace AeEditor
