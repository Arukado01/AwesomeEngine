// Distribuciones con paneles fuera de la principal y sus monitores (ED-13, 4E.4), con las ventanas reales del editor.
// Con un solo monitor (H-29), la sesión se reescribe para decir que el panel estaba en un monitor que no está o que cambió de sitio.
#include "EditorSession.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cstdlib>

namespace {
  using namespace EditorTest;

  constexpr const char *PROBE = "[Window][###probe]";

  // La esquina con la que la sesión guardó la ventana propia del panel, cambiada por otra.
  std::string WithCorner(const std::string &imgui, int x, int y) {
    const std::size_t header = imgui.find(std::string(PROBE) + "\n");
    const std::size_t line = header == std::string::npos ? std::string::npos : imgui.find("ViewportPos=", header);
    if (line == std::string::npos) {
      return imgui;
    }
    const std::size_t end = imgui.find('\n', line);
    return imgui.substr(0, line) + "ViewportPos=" + std::to_string(x) + "," + std::to_string(y) + imgui.substr(end);
  }

  // La Consola del editor dijo algo que contiene ese texto.
  bool Logged(AeEditor::EditorApp &app, const std::string &part) {
    for (const AeEditor::LogEntry &entry : app.Console().Filtered({AeEditor::LogLevel::Info, ""})) {
      if (entry.text.find(part) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  // El panel entero cabe en el área cliente de la principal: se ve y se agarra sin buscarlo.
  bool InsideMain(const Session &session, const Placement &placement) {
    const ImVec2 origin = session.Origin(), display = session.Display();
    return placement.min.x >= origin.x && placement.min.y >= origin.y && placement.max.x <= origin.x + display.x &&
           placement.max.y <= origin.y + display.y;
  }

  AeEditor::Session ReadSession(const fs::path &home) {
    AeEditor::Session session;
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(session)));
    return session;
  }

  void WriteSession(const fs::path &home, const AeEditor::Session &session) {
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).SaveSession(session)));
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  if (!AeEditor::Viewports::Supported()) {
    std::printf("AE_EDITOR_MULTIVIEWPORT en OFF: ningún panel sale de la principal y no hay monitores que recordar\n");
    return TestSupport::Result();
  }
  const TestSupport::TempWorkspace workspace("ae_editor_monitors");
  SessionOptions options;
  options.home = workspace.Root() / "editor-home";
  options.panels = [](AeEditor::EditorApp &app) {
    AeEditor::AddBuiltinPanels(app);
    app.AddPanel(std::make_unique<ProbePanel>());
  };

  // 1. Un panel fuera de la principal se guarda con el nombre de su monitor y su esquina dentro del área de trabajo de este.
  Placement saved;
  std::vector<AeEditor::MonitorArea> monitors;
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    monitors = AeEditor::Viewports::Monitors();
    const Placement start = session.Where("probe");
    const std::optional<ImVec2> spot = OutsideSpot(session.Window(), ImVec2(start.max.x - start.min.x, start.max.y - start.min.y));
    EXPECT_TRUE(spot.has_value() && !monitors.empty());
    if (!spot || monitors.empty()) {
      std::fprintf(stderr, "no hay sitio fuera de la ventana principal en ningún monitor\n");
      return TestSupport::Result();
    }
    session.Drag(Handle(start), [spot] { return *spot; });
    saved = session.Where("probe");
    EXPECT_TRUE(saved.shown && !saved.inMainViewport);
    EXPECT_TRUE(session.Close());
  }
  std::printf("monitores: %zu; el primero, %s\n", monitors.size(), monitors.front().id.c_str());
  const AeEditor::Session first = ReadSession(options.home);
  const auto anchor = std::ranges::find(first.layout.monitors, std::string(PROBE), &AeEditor::PanelAnchor::panel);
  EXPECT_TRUE(anchor != first.layout.monitors.end());
  if (anchor == first.layout.monitors.end()) {
    return TestSupport::Result();
  }
  const auto monitor = std::ranges::find(monitors, anchor->monitor, &AeEditor::MonitorArea::id);
  EXPECT_TRUE(monitor != monitors.end());
  if (monitor == monitors.end()) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(Near(static_cast<float>(monitor->work.x + anchor->x), saved.min.x, 1.f) &&
              Near(static_cast<float>(monitor->work.y + anchor->y), saved.min.y, 1.f));

  // 2. Con el mismo monitor, al reabrir el panel vuelve a su ventana propia y al mismo sitio.
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    session.Frames(4);
    const Placement back = session.Where("probe");
    EXPECT_TRUE(back.shown && !back.inMainViewport && SameRect(back, saved, 2.f) && Reachable(session, back));
    EXPECT_TRUE(session.Close());
  }

  // 3. Su monitor ya no está: la sesión dice que estaba en otro, lejos de todos. Aparece dentro de la principal, entero.
  {
    AeEditor::Session lost = first;
    for (AeEditor::PanelAnchor &entry : lost.layout.monitors) {
      entry.monitor = "\\\\.\\AE-SIN-CONECTAR";
    }
    lost.layout.imgui = WithCorner(lost.layout.imgui, 30000, 30000);
    WriteSession(options.home, lost);
    Session session(options);
    EXPECT_TRUE(session.Start());
    session.Frames(4);
    const Placement inside = session.Where("probe");
    EXPECT_TRUE(inside.shown && inside.inMainViewport && InsideMain(session, inside) && Reachable(session, inside));
    EXPECT_TRUE(Logged(session.App(), "it is now inside the main window"));
    EXPECT_TRUE(AeEditor::Viewports::GetStats().created == 0); // no se le creó una ventana propia
    EXPECT_TRUE(session.Click("probe.button")); // y responde
    EXPECT_TRUE(session.Close());
    EXPECT_TRUE(ReadSession(options.home).layout.monitors.empty()); // ya no queda nada fuera de la principal
  }

  // 4. Su monitor cambió de sitio: la sesión lo guardó en otra posición. El panel vuelve a él, al mismo punto de su área de trabajo.
  // El punto se aparta un poco del guardado: sigue fuera de la principal, o Dear ImGui lo metería en ella al caber entero.
  {
    const int x = anchor->x + 24, y = anchor->y + 16;
    AeEditor::Session moved = first;
    for (AeEditor::PanelAnchor &entry : moved.layout.monitors) {
      if (entry.panel == PROBE) {
        entry.x = x;
        entry.y = y;
      }
    }
    moved.layout.imgui = WithCorner(moved.layout.imgui, -30000, -30000);
    WriteSession(options.home, moved);
    Session session(options);
    EXPECT_TRUE(session.Start());
    session.Frames(4);
    const Placement there = session.Where("probe");
    EXPECT_TRUE(there.shown && !there.inMainViewport && Reachable(session, there));
    EXPECT_TRUE(Near(there.min.x, static_cast<float>(monitor->work.x + x), 2.f) && Near(there.min.y, static_cast<float>(monitor->work.y + y), 2.f));
    EXPECT_TRUE(Logged(session.App(), "is back on its monitor"));
    EXPECT_TRUE(session.Close());
  }

  // 5. Una sesión de antes de 4E.4, sin monitores anotados y con el panel fuera de todos: también vuelve a la principal.
  {
    AeEditor::Session old = first;
    old.layout.monitors.clear();
    old.layout.imgui = WithCorner(old.layout.imgui, 30000, 30000);
    WriteSession(options.home, old);
    Session session(options);
    EXPECT_TRUE(session.Start());
    session.Frames(4);
    const Placement inside = session.Where("probe");
    EXPECT_TRUE(inside.shown && inside.inMainViewport && InsideMain(session, inside) && Reachable(session, inside));
    EXPECT_TRUE(session.Close());
  }

  // Pendiente con un solo monitor (H-29): pasar el panel a un segundo monitor real y desconectarlo.
  if (monitors.size() < 2) {
    std::printf("pendiente (H-29): un solo monitor; el segundo se simula en la sesión guardada\n");
  }
  return TestSupport::Result();
}
