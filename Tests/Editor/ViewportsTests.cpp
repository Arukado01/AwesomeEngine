// Paneles fuera de la ventana principal (ED-12), con las ventanas reales y mensajes publicados en ellas (EditorSession.h).
// Con AE_EDITOR_MULTIVIEWPORT en OFF comprueba que los paneles no salen, como en la fase 4C.
// Lo que exige un segundo monitor se informa como pendiente si no lo hay (H-29): no se da por probado.
#include "EditorSession.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cstdlib>

namespace {
  using namespace EditorTest;
  using AeEditor::Viewports::GetStats;

  std::uintptr_t Id(HWND window) { return reinterpret_cast<std::uintptr_t>(window); }

  // Un punto libre fuera de la ventana principal y dentro del área de trabajo de un monitor, con sitio para un panel de ese tamaño.
  // Es donde queda el centro del título del panel al soltarlo.
  std::optional<ImVec2> OutsideSpot(HWND main, ImVec2 size, float shift = 0.f) {
    RECT frame{};
    GetWindowRect(main, &frame);
    const float margin = 40.f + shift;
    const std::vector<ImVec2> candidates = {
        ImVec2(static_cast<float>(frame.right) + margin + size.x * 0.5f, static_cast<float>(frame.top) + 80.f + shift), // a la derecha
        ImVec2(static_cast<float>(frame.left) - margin - size.x * 0.5f, static_cast<float>(frame.top) + 80.f + shift),  // a la izquierda
        ImVec2(static_cast<float>(frame.left) + 200.f + shift, static_cast<float>(frame.bottom) + margin + 20.f),        // debajo
    };
    for (const ImVec2 point : candidates) {
      for (const ImGuiPlatformMonitor &monitor : ImGui::GetPlatformIO().Monitors) {
        const float left = monitor.WorkPos.x + 8.f, top = monitor.WorkPos.y + 8.f;
        const float right = monitor.WorkPos.x + monitor.WorkSize.x - 8.f, bottom = monitor.WorkPos.y + monitor.WorkSize.y - 8.f;
        if (point.x - size.x * 0.5f >= left && point.x + size.x * 0.5f <= right && point.y - 20.f >= top && point.y + size.y <= bottom) {
          return point;
        }
      }
    }
    return std::nullopt;
  }

  bool Contains(const Placement &placement, ImVec2 point) {
    return point.x >= placement.handleMin.x - 1.f && point.x <= placement.handleMax.x + 1.f && point.y >= placement.handleMin.y - 1.f && point.y <= placement.handleMax.y + 1.f;
  }

  // El área cliente de una ventana del sistema coincide con el rectángulo del panel que la ocupa entera.
  bool Matches(HWND window, const Placement &placement) {
    RECT client{};
    GetClientRect(window, &client);
    POINT origin{0, 0};
    ClientToScreen(window, &origin);
    return Near(static_cast<float>(origin.x), placement.min.x) && Near(static_cast<float>(origin.y), placement.min.y) &&
           Near(static_cast<float>(client.right), placement.max.x - placement.min.x) && Near(static_cast<float>(client.bottom), placement.max.y - placement.min.y);
  }

  // Píxeles claros en una imagen: el texto del panel, dibujado con la textura de fuente compartida entre contextos.
  int LightPixels(const sf::Image &image) {
    int light = 0;
    for (unsigned y = 0; y < image.getSize().y; ++y) {
      for (unsigned x = 0; x < image.getSize().x; ++x) {
        const sf::Color color = image.getPixel({x, y});
        light += (color.r > 180 && color.g > 180 && color.b > 180) ? 1 : 0;
      }
    }
    return light;
  }

  void Report(const char *when, const Resources &r) {
    std::printf("%s: objetos USER %lu, GDI %lu, handles %lu, memoria privada %zu KB, ventanas del hilo %d, de panel %d, texturas %d\n", when,
                static_cast<unsigned long>(r.userObjects), static_cast<unsigned long>(r.gdiObjects), static_cast<unsigned long>(r.handles), r.privateBytes / 1024,
                r.threadWindows, r.panelWindows, r.textures);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  const TestSupport::TempWorkspace workspace("ae_editor_viewports");
  ProbePanel *probe = nullptr;
  SessionOptions options;
  options.home = workspace.Root() / "editor-home";
  options.captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  options.panels = [&probe](AeEditor::EditorApp &app) {
    AeEditor::AddBuiltinPanels(app);
    app.AddPanel(std::make_unique<SamplePanel>("alpha", "Alfa", DockSlot::Left));
    app.AddPanel(std::make_unique<SamplePanel>("beta", "Beta", DockSlot::Right));
    auto panel = std::make_unique<ProbePanel>();
    probe = panel.get();
    app.AddPanel(std::move(panel));
  };

  // Sin el backend (OFF, o fuera de Windows) los paneles no salen de la principal: arrastrado hacia fuera, sigue dentro y al alcance.
  if (!AeEditor::Viewports::Supported()) {
    Session session(options);
    EXPECT_TRUE(session.Start());
    EXPECT_FALSE(session.App().ViewportsActive());
    const std::optional<ImVec2> spot = OutsideSpot(session.Window(), ImVec2(420.f, 300.f));
    const ImVec2 outside = spot ? *spot : ImVec2(session.Origin().x + session.Display().x + 300.f, session.Origin().y + 200.f);
    session.Drag(Handle(session.Where("probe")), [outside] { return outside; });
    const Placement kept = session.Where("probe");
    EXPECT_TRUE(kept.shown && kept.inMainViewport && Reachable(session, kept));
    EXPECT_TRUE(Measure(session.App()).panelWindows == 0 && GetStats().created == 0);
    session.Capture("off-01-el-panel-no-sale");
    EXPECT_TRUE(session.Close());
    std::printf("AE_EDITOR_MULTIVIEWPORT en OFF: los paneles se quedan en la ventana principal\n");
    return TestSupport::Result();
  }

  Session session(options);
  EXPECT_TRUE(session.Start());
  EXPECT_TRUE(session.App().ViewportsActive());
  const HWND main = session.Window();
  const HWND user = GetForegroundWindow(); // la ventana que tenía el foco: ningún panel debe quitárselo
  const AeEditor::Viewports::Stats &stats = GetStats();
  EXPECT_TRUE(stats.monitors >= 1 && stats.created == 0); // todo empieza dentro de la principal
  const Placement start = session.Where("probe");
  EXPECT_TRUE(start.shown && !start.docked && start.inMainViewport && probe != nullptr);
  const float mainFont = probe->fontSize;
  const ImVec2 panelSize(start.max.x - start.min.x, start.max.y - start.min.y);
  const std::optional<ImVec2> spot = OutsideSpot(main, panelSize);
  EXPECT_TRUE(spot.has_value());
  if (!spot) {
    std::fprintf(stderr, "no hay sitio fuera de la ventana principal en ningún monitor\n");
    return TestSupport::Result();
  }
  const ImVec2 outside = *spot;

  // 0. El ratón real de quien usa el equipo no se cuela en la prueba (H-33).
  // Con un arrastre a medias, un movimiento sin la marca de la prueba ni botón, como los suyos, no quita la captura a la principal.
  {
    const ImVec2 grip = Handle(start);
    session.Press(grip);
    session.Move(grip, 2);
    const bool captured = GetCapture() == main;
    PostMessageW(main, WM_MOUSEMOVE, 0, MAKELPARAM(5, 5));
    session.Frames(2);
    EXPECT_TRUE(captured && GetCapture() == main);
    session.Release(grip);
    EXPECT_TRUE(GetCapture() == nullptr && SameRect(session.Where("probe"), start)); // fue un clic en su título: el panel no se movió
    session.Frames(CLICK_GAP); // el arrastre siguiente empieza en el mismo título: sin esta pausa sería un doble clic y lo plegaría
  }

  // 1. Arrastrar un panel fuera de la principal: pasa a ser una ventana del sistema, sin icono en la barra de tareas.
  session.Drag(Handle(start), [outside] { return outside; });
  const Placement out = session.Where("probe");
  const HWND panel = session.WindowOf(out);
  EXPECT_TRUE(out.shown && !out.docked && !out.inMainViewport && Contains(out, outside));
  EXPECT_TRUE(panel != main && IsWindowVisible(panel) != 0 && Matches(panel, out));
  const LONG_PTR exStyle = GetWindowLongPtrW(panel, GWL_EXSTYLE);
  EXPECT_TRUE((exStyle & WS_EX_TOOLWINDOW) != 0 && (exStyle & WS_EX_APPWINDOW) == 0); // ventana de herramienta: sin icono en la barra
  EXPECT_TRUE(GetWindow(panel, GW_OWNER) == main); // su dueña es la principal: queda encima y se oculta con ella
  EXPECT_TRUE(stats.created == 1 && stats.activationChanges == 0 && stats.capturesOnPress == 0);
  std::printf("crear la ventana del panel: %.1f ms\n", stats.lastCreateMs);
  session.Capture("01-principal-sin-el-panel");
  const sf::Image shot = session.CapturePanel(out, "02-panel-en-su-ventana");
  EXPECT_TRUE(shot.getSize().x == static_cast<unsigned>(out.max.x - out.min.x) && LightPixels(shot) > 150); // se dibuja en su ventana, con texto

  // 2. Sigue respondiendo: el ratón actúa sobre la ventana que tiene debajo y el teclado escribe en el panel, con tildes.
  EXPECT_TRUE(session.Click("probe.button"));
  EXPECT_TRUE(probe->presses == 1 && stats.capturesOnPress == 1 && session.Lost() == 0);
  EXPECT_TRUE(session.Click("probe.note"));
  session.Type(L"Cañón, ñandú y ¿sí?", panel);
  EXPECT_TRUE(std::string(probe->note) == "Ca\xC3\xB1\xC3\xB3n, \xC3\xB1\x61nd\xC3\xBA y \xC2\xBFs\xC3\xAD?");
  // La composición de texto (IME) se abre en la ventana del panel, junto al campo activo.
  const std::optional<AeEditor::UiRect> note = session.App().Probe().Find("probe.note");
  const ImVec2 panelOrigin = AeEditor::Viewports::ClientOrigin(Id(panel));
  EXPECT_TRUE(note.has_value() && stats.imeWindow == Id(panel) && stats.imeVisible);
  if (note) {
    const float x = static_cast<float>(stats.imeX) + panelOrigin.x, y = static_cast<float>(stats.imeY) + panelOrigin.y;
    EXPECT_TRUE(x >= note->min.x - 1.f && x <= note->max.x + 1.f && y >= note->min.y - 1.f && y <= note->max.y + 1.f);
  }
  session.Capture("03-texto-en-el-panel");

  // Un solo cursor, el del motor, también en la ventana del panel (R29); el editor no dibuja otro.
  const CursorProbe mainCursor = ProbeCursor(main), panelCursor = ProbeCursor(panel);
  EXPECT_TRUE(panelCursor.handle != nullptr && !panelCursor.arrow && panelCursor.handle == mainCursor.handle);
  EXPECT_FALSE(ImGui::GetIO().MouseDrawCursor);

  // El texto mantiene su tamaño: un panel en el monitor de la principal se dibuja con la misma fuente que en ella.
  EXPECT_NEAR(probe->fontSize, mainFont, 0.01);
  EXPECT_TRUE(probe->viewport == out.viewport);

  // 3. Redimensionarlo y moverlo. Desde el sistema, como al arrastrar el borde de su ventana: el panel sigue a la ventana.
  RECT frame{};
  GetWindowRect(panel, &frame);
  SetWindowPos(panel, nullptr, frame.left + 30, frame.top + 20, 520, 380, SWP_NOZORDER | SWP_NOACTIVATE);
  session.Frames(4);
  {
    const Placement moved = session.Where("probe");
    EXPECT_TRUE(Near(moved.max.x - moved.min.x, 520.f) && Near(moved.max.y - moved.min.y, 380.f));
    EXPECT_TRUE(Near(moved.min.x, static_cast<float>(frame.left + 30)) && Near(moved.min.y, static_cast<float>(frame.top + 20)));
  }
  // Y desde el panel, con su esquina de redimensionar: la ventana del sistema sigue al panel.
  {
    const Placement before = session.Where("probe");
    const ImVec2 corner(before.max.x - 3.f, before.max.y - 3.f);
    session.Drag(corner, [corner] { return ImVec2(corner.x + 70.f, corner.y + 50.f); });
    const Placement after = session.Where("probe");
    EXPECT_TRUE(Near(after.max.x - after.min.x, before.max.x - before.min.x + 70.f, 2.5f) && Near(after.max.y - after.min.y, before.max.y - before.min.y + 50.f, 2.5f));
    EXPECT_TRUE(Near(after.min.x, before.min.x) && Near(after.min.y, before.min.y) && Matches(session.WindowOf(after), after));
  }

  // Una ayuda emergente que cabe en el panel se dibuja en su ventana. Si sobresale es otra ventana: no pide el foco y
  // desaparece al apartar el ratón. Para que sobresalga, la ventana del panel se encoge a su mínimo.
  GetWindowRect(panel, &frame);
  SetWindowPos(panel, nullptr, 0, 0, 220, 140, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
  session.Frames(4);
  probe->tooltip = true;
  const int beforeTooltip = stats.created;
  if (const std::optional<AeEditor::UiRect> button = session.App().Probe().Find("probe.button")) {
    session.Move(button->Center(), 6);
    EXPECT_TRUE(stats.created == beforeTooltip + 1 && Measure(session.App()).panelWindows == 2 && stats.activationChanges == 0);
    std::printf("crear la ventana de una ayuda emergente: %.1f ms\n", stats.lastCreateMs);
    session.Move(ImVec2(button->min.x - 4.f, button->min.y - 6.f), 6);
    EXPECT_TRUE(Measure(session.App()).panelWindows == 1);
  }
  probe->tooltip = false;
  SetWindowPos(panel, nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
  session.Frames(4);

  // 4. Acoplar otro panel dentro del desacoplado, en pestaña: los dos comparten su ventana.
  session.Drag(Handle(session.Where("alpha")), [&session] { return DropPoint(session.Where("probe"), ImGuiDir_None); });
  {
    const Placement alpha = session.Where("alpha"), host = session.Where("probe");
    EXPECT_TRUE(alpha.docked && host.docked && alpha.node == host.node && host.tabs == 2);
    EXPECT_TRUE(!alpha.inMainViewport && alpha.viewport == host.viewport && IsWindowVisible(session.WindowOf(host)) != 0);
    session.CapturePanel(host, "04-dos-paneles-en-la-ventana-de-fuera");
  }

  // Y devolverlo a la principal, en pestaña junto a Beta; Alfa vuelve también.
  session.Drag(Handle(session.Where("probe")), [&session] { return DropPoint(session.Where("beta"), ImGuiDir_None); });
  {
    const Placement back = session.Where("probe");
    EXPECT_TRUE(back.inMainViewport && back.docked && back.node == session.Where("beta").node);
  }
  session.Drag(Handle(session.Where("alpha")), [&session] { return DropPoint(session.Where("console"), ImGuiDir_None); });
  EXPECT_TRUE(session.Where("alpha").inMainViewport && session.Where("alpha").node == session.Where("console").node);
  EXPECT_TRUE(Measure(session.App()).panelWindows == 0 && stats.created == stats.destroyed); // no queda ninguna ventana de panel
  session.Capture("05-todo-de-vuelta-en-la-principal");

  // 5. Minimizar la principal con un panel fuera: se oculta con ella y, al restaurarla, vuelve a su sitio.
  session.Drag(Handle(session.Where("probe")), [outside] { return outside; });
  const HWND again = session.WindowOf(session.Where("probe"));
  EXPECT_TRUE(again != main && IsWindowVisible(again) != 0);
  RECT where{};
  GetWindowRect(again, &where);
  PostMessageW(main, WM_SYSCOMMAND, SC_MINIMIZE, 0);
  session.Frames(8);
  EXPECT_TRUE(IsIconic(main) != 0 && IsWindowVisible(again) == 0);
  ShowWindow(main, SW_SHOWNOACTIVATE);
  session.Frames(8);
  RECT restored{};
  GetWindowRect(again, &restored);
  EXPECT_TRUE(IsIconic(main) == 0 && IsWindowVisible(again) != 0 && EqualRect(&where, &restored) != 0);
  EXPECT_TRUE(session.WindowOf(session.Where("probe")) == again);

  // Escala de cada monitor: sin un segundo monitor queda pendiente (H-29).
  const ImGuiPlatformIO &platform = ImGui::GetPlatformIO();
  if (platform.Monitors.Size >= 2) {
    const ImGuiPlatformMonitor &other = platform.Monitors[1];
    SetWindowPos(again, nullptr, static_cast<int>(other.WorkPos.x) + 80, static_cast<int>(other.WorkPos.y) + 80, 0, 0, SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
    session.Frames(6);
    const float factor = other.DpiScale / platform.Monitors[0].DpiScale;
    std::printf("segundo monitor a escala %.2f: texto del panel %.1f px (principal %.1f)\n", static_cast<double>(other.DpiScale), static_cast<double>(probe->fontSize), static_cast<double>(mainFont));
    EXPECT_NEAR(probe->fontSize, mainFont * factor, 0.6);
    SetWindowPos(again, nullptr, where.left, where.top, 0, 0, SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
    session.Frames(6);
  } else {
    std::printf("pendiente (H-29): un solo monitor, a escala %.2f; no se prueba pasar un panel a otra escala\n", static_cast<double>(platform.Monitors[0].DpiScale));
  }

  // 6. Cincuenta veces desacoplar y acoplar: no crecen las ventanas, los objetos del sistema, las texturas ni la memoria.
  session.Drag(Handle(session.Where("probe")), [&session] { return DropPoint(session.Where("beta"), ImGuiDir_None); });
  std::vector<Resources> samples; // una medida al terminar cada ciclo
  int cycleFailures = 0;
  const char *cyclesVariable = std::getenv("AE_TEST_VIEWPORT_CYCLES"); // diagnóstico: más ciclos para ver la tendencia
  const int CYCLES = cyclesVariable != nullptr ? std::max(50, std::atoi(cyclesVariable)) : 50;
  for (int cycle = 1; cycle <= CYCLES; ++cycle) {
    session.Drag(Handle(session.Where("probe")), [outside] { return outside; });
    const bool wentOut = !session.Where("probe").inMainViewport && Measure(session.App()).panelWindows == 1;
    session.Drag(Handle(session.Where("probe")), [&session] { return DropPoint(session.Where("beta"), ImGuiDir_None); });
    const Placement back = session.Where("probe");
    samples.push_back(Measure(session.App()));
    const bool cameBack = back.inMainViewport && back.docked && samples.back().panelWindows == 0;
    cycleFailures += (wentOut && cameBack) ? 0 : 1;
    if (cyclesVariable != nullptr && cycle % 10 == 0) {
      std::printf("ciclo %d: handles %lu, objetos USER %lu, GDI %lu, memoria privada %zu KB\n", cycle, static_cast<unsigned long>(samples.back().handles),
                  static_cast<unsigned long>(samples.back().userObjects), static_cast<unsigned long>(samples.back().gdiObjects), samples.back().privateBytes / 1024);
    }
  }
  // Tras cinco ciclos, lo que Dear ImGui y el controlador de vídeo reservan una sola vez ya está reservado.
  const Resources &warm = samples[4], &last = samples.back();
  // Los handles del proceso cambian con hilos ajenos al editor (hasta +9 en cualquier momento, también tras 190 ciclos planos):
  // se compara el mínimo de cinco ciclos al principio y al final, con margen solo para atrapar una fuga grosera.
  const auto lowest = [&samples](std::size_t from, std::size_t to) {
    DWORD value = samples[from].handles;
    for (std::size_t i = from; i < to; ++i) {
      value = std::min(value, samples[i].handles);
    }
    return value;
  };
  const DWORD earlyHandles = lowest(4, 9), lateHandles = lowest(CYCLES - 5, CYCLES);
  Report("tras 5 ciclos", warm);
  Report(("tras " + std::to_string(CYCLES) + " ciclos").c_str(), last);
  std::printf("handles, mínimo de los ciclos 5 a 9: %lu; de los cinco últimos: %lu\n", static_cast<unsigned long>(earlyHandles),
              static_cast<unsigned long>(lateHandles));
  std::printf("ventanas creadas %d y destruidas %d; creación más lenta %.1f ms\n", stats.created, stats.destroyed, stats.maxCreateMs);
  EXPECT_TRUE(cycleFailures == 0);
  EXPECT_TRUE(last.panelWindows == 0 && last.threadWindows == warm.threadWindows && last.textures == warm.textures);
  EXPECT_TRUE(last.userObjects <= warm.userObjects + 2 && last.gdiObjects <= warm.gdiObjects + 2 && lateHandles <= earlyHandles + 24);
  EXPECT_TRUE(last.privateBytes <= warm.privateBytes + 3u * 1024u * 1024u);
  EXPECT_TRUE(stats.created == stats.destroyed && stats.activationChanges == 0);
  // Ninguna ventana del editor se quedó con el primer plano: el usuario lo conserva.
  EXPECT_TRUE(user == main || AeEditor::Viewports::ViewportOf(Id(GetForegroundWindow())) == nullptr);
  session.Capture("06-tras-cincuenta-ciclos");

  // 7. Prueba negativa de la captura al pulsar (H-25): sin ella, el panel fuera no se puede mover por su título.
  session.Drag(Handle(session.Where("probe")), [outside] { return outside; });
  const Placement free = session.Where("probe");
  EXPECT_FALSE(free.inMainViewport);
  const std::optional<ImVec2> further = OutsideSpot(main, panelSize, 120.f);
  if (further) {
    AeEditor::Viewports::SetCaptureOnPress(false);
    const int lostBefore = session.Lost();
    const ImVec2 target = *further;
    session.Drag(Handle(free), [target] { return target; });
    const Placement stuck = session.Where("probe");
    EXPECT_TRUE(Near(stuck.min.x, free.min.x, 10.f) && Near(stuck.min.y, free.min.y, 10.f)); // no llegó: el arrastre se perdió
    EXPECT_TRUE(session.Lost() > lostBefore); // los movimientos fueron a otra ventana
    AeEditor::Viewports::SetCaptureOnPress(true);
  }
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
