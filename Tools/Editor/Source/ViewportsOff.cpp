#include "Viewports.h"

#include <type_traits>

// Sin varias ventanas, los paneles no salen de la principal.
namespace AeEditor::Viewports {
  namespace {
    // Plantilla para no compilar la rama del otro sistema.
    template <typename Handle> std::uintptr_t ToId(Handle handle) {
      if constexpr (std::is_pointer_v<Handle>) {
        return reinterpret_cast<std::uintptr_t>(handle); // Windows y macOS
      } else {
        return static_cast<std::uintptr_t>(handle); // en X11 es un entero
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
  void SetTitleBar(std::uint32_t, std::uint32_t, const CursorImage *, const sf::Image *) {}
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
