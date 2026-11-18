#pragma once

#include "Editor/MonitorLayout.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Cursor.hpp>
#include <SFML/Window/Event.hpp>

#include <imgui.h>

#include <cstdint>
#include <functional>
#include <vector>

// Ventanas del sistema para los paneles que salen de la ventana principal (fase 4E, R27 y R28). Privado del editor.
// La principal sigue con ImGui-SFML; esto crea, mueve, dibuja y sondea las ventanas de los paneles. Solo Windows.
namespace AeEditor::Viewports {
  struct Options {
    bool activate = true; // false en las pruebas: ninguna ventana nueva pide el foco (H-12)
    bool preShow = true; // la ventana se muestra sin activarla antes de que SFML la adopte (H-25); false solo en una prueba negativa
    bool captureOnPress = true; // el ratón se captura al pulsar sobre un panel (H-25); false solo en una prueba negativa
    std::function<void(std::uintptr_t window)> onDestroy; // la ventana de un panel desaparece; se avisa antes de destruirla
  };

  struct Stats {
    int created = 0; // ventanas de panel creadas desde el arranque
    int destroyed = 0; // ventanas de panel destruidas
    double lastCreateMs = 0; // lo que tardó la última creación (ventana y contexto de OpenGL)
    double maxCreateMs = 0;
    double secondaryMs = 0; // último frame: dibujar y presentar todas las ventanas de panel
    int monitors = 0;
    int activationChanges = 0; // veces que crear una ventana cambió la ventana activa (debe ser cero)
    int capturesOnPress = 0; // veces que una ventana de panel capturó el ratón al pulsar
    int captureTransfers = 0; // veces que la captura pasó a la principal al destruirse el panel que la tenía
    std::uintptr_t imeWindow = 0; // última ventana a la que se dijo dónde componer texto (IME)
    int imeX = 0, imeY = 0; // ese punto, en coordenadas de su área cliente
    bool imeVisible = false; // había un campo de texto activo
  };

  // Recibe cada evento de una ventana de panel, con la ventana que lo emitió.
  using EventSink = std::function<void(std::uintptr_t window, const sf::Event &event)>;

  bool Supported(); // compilado con AE_EDITOR_MULTIVIEWPORT y en Windows

  // Declara el backend a Dear ImGui y registra la ventana principal. Va después de ImGui::SFML::Init. false si no se pudo.
  bool Init(sf::RenderWindow &main, const Options &options);
  void Shutdown(); // destruye las ventanas de los paneles; va antes de ImGui::SFML::Shutdown
  bool Active();

  std::uintptr_t WindowId(const sf::WindowBase &window); // identidad de una ventana para EditorInput: su manejador nativo
  ImVec2 ClientOrigin(std::uintptr_t window); // esquina del área cliente en coordenadas de Dear ImGui; (0, 0) si no está activo
  void PollEvents(const EventSink &sink); // vacía la cola de eventos de cada ventana de panel

  // Monitores y ventana bajo el ratón. testMouse: posición del ratón de las pruebas; nullptr usa el ratón real.
  void NewFrame(const ImVec2 *testMouse);
  void RenderSecondary(); // después de dibujar la principal: crea, mueve, dibuja y presenta las ventanas de los paneles

  void SetCursor(const sf::Cursor *cursor); // el cursor del motor en las ventanas de los paneles (R29)
  void SetCursorVisible(std::uintptr_t window, bool visible); // en la ventana de un panel: la vista de juego suelta (4E.4)
  bool AppFocused(); // alguna ventana del editor está en primer plano
  std::vector<MonitorArea> Monitors(); // los conectados, con su nombre en el sistema; vacío si no está activo (4E.4)

  // Consultas para las pruebas y el diagnóstico.
  const Stats &GetStats();
  std::uintptr_t WindowOf(const ImGuiViewport &viewport); // 0 si ese viewport no tiene ventana
  ImGuiViewport *ViewportOf(std::uintptr_t window); // nullptr si no es una ventana del editor
  ImGuiViewport *ViewportAt(ImVec2 screen, bool skipTransparent); // la ventana del editor más arriba en ese punto
  void RequestCapture(ImGuiID viewport, std::function<void(sf::Image)> sink); // imagen del próximo frame de un panel
  void SetCaptureOnPress(bool enabled); // solo para la prueba negativa de H-25: sin captura al pulsar, el arrastre se pierde
} // namespace AeEditor::Viewports
