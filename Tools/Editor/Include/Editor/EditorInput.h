#pragma once

#include <SFML/Window/Event.hpp>

#include <imgui.h>

#include <cstdint>
#include <vector>

namespace AeEditor {
  // Traduce el ratón y el foco de las ventanas del editor a Dear ImGui (R27), sin ProcessEvent ni Update de ImGui-SFML.
  // Esas dos funciones dan por hecho una sola ventana, con su foco y con coordenadas de su área cliente.
  class EditorInput {
  private:
    std::vector<std::uintptr_t> inside_; // ventanas del editor que tienen el ratón encima
    unsigned buttons_ = 0; // máscara de botones pulsados: mientras haya alguno, el ratón sigue capturado
    bool focusKnown_ = false; // ya se le dijo a Dear ImGui si la aplicación está activa
    bool focused_ = false;
    ImVec2 last_; // última posición entregada a Dear ImGui; -FLT_MAX si no hay ratón

    void Position(sf::Vector2i client, ImVec2 origin, ImGuiIO &io);
    void NoPosition(ImGuiIO &io);

  public:
    EditorInput();

    // Evento de una ventana del editor; window la identifica. Devuelve true si era de ratón: el teclado sigue por ImGui-SFML.
    // origin es la esquina de su área cliente en coordenadas de Dear ImGui: (0, 0) con una ventana, la pantalla con varias.
    bool Mouse(const sf::Event &event, std::uintptr_t window, ImVec2 origin, ImGuiIO &io);

    // Foco de la aplicación: que cualquiera de sus ventanas esté en primer plano. Una vez por frame; solo avisa si cambia.
    void Focus(bool focused, ImGuiIO &io);

    void WindowClosed(std::uintptr_t window, ImGuiIO &io); // la ventana desaparece: ya no tiene el ratón encima

    bool MouseOverEditor() const { return !inside_.empty(); }
    ImVec2 LastPosition() const { return last_; } // -FLT_MAX en x e y si el ratón no está sobre el editor
  };
} // namespace AeEditor
