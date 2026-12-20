#pragma once

#include "Editor/CursorImage.h"
#include "Editor/MonitorLayout.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Cursor.hpp>
#include <SFML/Window/Event.hpp>

#include <imgui.h>

#include <cstdint>
#include <functional>
#include <vector>

// Ventanas del sistema para paneles fuera de la principal.
namespace AeEditor::Viewports {
  struct Options {
    bool activate = true; // false en pruebas, ninguna ventana pide el foco
    bool preShow = true; // muestra sin activar antes de SFML, false solo en prueba
    bool captureOnPress = true; // captura al pulsar, false solo en prueba negativa
    std::function<void(std::uintptr_t window)> onDestroy; // aviso antes de destruir un panel
  };

  struct Stats {
    int created = 0; // ventanas de panel creadas desde el arranque
    int destroyed = 0; // ventanas de panel destruidas
    double lastCreateMs = 0; // duración de la última creación
    double maxCreateMs = 0;
    double secondaryMs = 0; // último frame de dibujar y presentar paneles
    int monitors = 0;
    int activationChanges = 0; // veces que crear cambió la activa, debe ser cero
    int capturesOnPress = 0; // capturas de un panel al pulsar
    int captureTransfers = 0; // capturas pasadas a la principal al destruir un panel
    std::uintptr_t imeWindow = 0; // última ventana avisada para el IME
    int imeX = 0, imeY = 0; // ese punto, en coordenadas de su área cliente
    bool imeVisible = false; // había un campo de texto activo
  };

  // Recibe cada evento de panel con su ventana.
  using EventSink = std::function<void(std::uintptr_t window, const sf::Event &event)>;

  bool Supported(); // compilado con AE_EDITOR_MULTIVIEWPORT y en Windows

  // Declara el backend y registra la principal tras Init.
  bool Init(sf::RenderWindow &main, const Options &options);
  void Shutdown(); // destruye los paneles antes del Shutdown de ImGui-SFML
  bool Active();

  std::uintptr_t WindowId(const sf::WindowBase &window); // su manejador nativo identifica la ventana
  ImVec2 ClientOrigin(std::uintptr_t window); // esquina del área cliente, (0, 0) si inactivo
  void PollEvents(const EventSink &sink); // vacía la cola de eventos de cada ventana de panel

  // Monitores y ventana bajo el ratón, real o de prueba.
  void NewFrame(const ImVec2 *testMouse);
  void RenderSecondary(); // tras la principal, crea, mueve y presenta los paneles

  void SetCursor(const sf::Cursor *cursor); // el cursor del motor en las ventanas de los paneles
  // Barra de título de los paneles con colores, cursor y logo.
  void SetTitleBar(std::uint32_t background, std::uint32_t text, const CursorImage *cursor, const sf::Image *icon);
  void SetCursorVisible(std::uintptr_t window, bool visible); // en un panel, como la vista de juego suelta
  bool AppFocused(); // alguna ventana del editor está en primer plano
  std::vector<MonitorArea> Monitors(); // conectados con su nombre, vacío si inactivo

  // Consultas para las pruebas y el diagnóstico.
  const Stats &GetStats();
  std::uintptr_t WindowOf(const ImGuiViewport &viewport); // 0 si ese viewport no tiene ventana
  ImGuiViewport *ViewportOf(std::uintptr_t window); // nullptr si no es una ventana del editor
  ImGuiViewport *ViewportAt(ImVec2 screen, bool skipTransparent); // la ventana del editor más arriba en ese punto
  void RequestCapture(ImGuiID viewport, std::function<void(sf::Image)> sink); // imagen del próximo frame de un panel
  void SetCaptureOnPress(bool enabled); // solo para la prueba negativa
} // namespace AeEditor::Viewports
