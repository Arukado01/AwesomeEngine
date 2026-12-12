#include "Viewports.h"

#include <type_traits>

// Sin AE_EDITOR_MULTIVIEWPORT, o fuera de Windows: los paneles no salen de la ventana principal, como en el editor de una sola ventana.
namespace AeEditor::Viewports {
  namespace {
    // Plantilla: así la rama que no corresponde al tipo del sistema no se compila.
    template <typename Handle> std::uintptr_t ToId(Handle handle) {
      if constexpr (std::is_pointer_v<Handle>) {
        return reinterpret_cast<std::uintptr_t>(handle); // Windows y macOS
      } else {
        return static_cast<std::uintptr_t>(handle); // X11: un entero
      }
    }
  } // namespace

  bool Supported() { return false; }
  bool Init(sf::RenderWindow &, const Options &) { return false; }
  void Shutdown() {}
  bool Active() { return false; }

  std::uintptr_t WindowId(const sf::WindowBase &window) { return ToId(window.getNativeHandle()); }

  ImVec2 ClientOrigin(std::uintptr_t) { return ImVec2(0.f, 0.f); }
  void PollEvents(const EventSink &) {}
  void NewFrame(const ImVec2 *) {}
  void RenderSecondary() {}
  void SetCursor(const sf::Cursor *) {}
  void SetCursorVisible(std::uintptr_t, bool) {}
  bool AppFocused() { return false; }
  std::vector<MonitorArea> Monitors() { return {}; }

  const Stats &GetStats() {
    static const Stats none;
    return none;
  }

  std::uintptr_t WindowOf(const ImGuiViewport &) { return 0; }
  ImGuiViewport *ViewportOf(std::uintptr_t) { return nullptr; }
  ImGuiViewport *ViewportAt(ImVec2, bool) { return nullptr; }
  void RequestCapture(ImGuiID, std::function<void(sf::Image)>) {}
  void SetCaptureOnPress(bool) {}
} // namespace AeEditor::Viewports
