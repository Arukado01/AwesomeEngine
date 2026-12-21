// Marco de ventanas del editor de punta a punta.
#include "EditorSession.h"
#include "Editor/Strings.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/System/Clock.hpp>

#include <cstdlib>
#include <cstring>

namespace {
  using namespace EditorTest;

  // El panel cabe entero en la ventana principal.
  bool InsideMain(const Session &session, const Placement &placement) {
    const ImVec2 origin = session.Origin(), display = session.Display();
    return placement.inMainViewport && placement.min.x >= origin.x - 1.5f && placement.min.y >= origin.y - 1.5f && placement.max.x <= origin.x + display.x + 1.5f &&
           placement.max.y <= origin.y + display.y + 1.5f;
  }

  // El color de la barra solo se elige desde Windows 11.
  bool PaintableTitleBars() {
    using GetVersion = LONG(WINAPI *)(OSVERSIONINFOW *);
    const auto get = reinterpret_cast<GetVersion>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    return get != nullptr && get(&info) == 0 && info.dwBuildNumber >= 22000;
  }
} // namespace

int main(int argc, char **argv) {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  const bool viewports = !(argc > 1 && std::strcmp(argv[1], "--single-window") == 0);

  const fs::path runDirectory = AE_TEST_EDITOR_RUN_DIR;
  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  const fs::path captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  const std::map<std::string, std::string> runBefore = Inventory(runDirectory);
  EXPECT_TRUE(runBefore.count("Content/Fonts/Relidux.otf") == 1 && runBefore.count("EditorAssets/Fonts/Roboto-Medium.ttf") == 1);

  const TestSupport::TempWorkspace workspace("ae_editor_frame");
  const fs::path home = workspace.Root() / "editor-home"; // aún no existe, primer arranque
  const auto Options = [&](const fs::path &folder, bool focus = true) {
    SessionOptions options;
    options.home = folder;
    options.captures = captures;
    options.focus = focus;
    options.viewports = viewports;
    return options;
  };

  // Primer arranque con distribución predeterminada.
  Placement defaultConsole, defaultAlpha, defaultBeta; // la predeterminada, para compararla al restablecer
  Placement closedConsole; // Consola al cerrar, para comparar después
  {
    Session session(Options(home));
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(fs::is_directory(home / "layouts"));
    EXPECT_TRUE(session.App().Persistent());
    EXPECT_TRUE(session.App().ViewportsActive() == (viewports && AeEditor::Viewports::Supported()));

    const ImVec2 origin = session.Origin(), display = session.Display();
    EXPECT_TRUE(Near(display.x, 1280.f) && Near(display.y, 720.f));
    const Placement console = session.Where("console"), alpha = session.Where("alpha"), beta = session.Where("beta");
    defaultConsole = console;
    defaultAlpha = alpha;
    defaultBeta = beta;
    // Pestañas laterales en tiras y la Consola entre ellas.
    const float strip = AeEditor::DockLayout::SideTabsWidth();
    EXPECT_TRUE(console.shown && console.docked && console.inDockSpace && !console.sideTab && Near(console.min.x, origin.x + strip) && Near(console.max.x, origin.x + display.x - strip));
    EXPECT_TRUE(alpha.shown && alpha.docked && alpha.sideTab && Near(alpha.min.x, origin.x + strip) && alpha.max.y <= console.min.y + 1.5f);
    EXPECT_TRUE(beta.shown && beta.docked && beta.sideTab && Near(beta.max.x, origin.x + display.x - strip) && beta.max.y <= console.min.y + 1.5f);
    EXPECT_FALSE(session.App().IsPanelOpen("preferences")); // se abre a petición, no por defecto
    const AeEditor::DockLayout::Central central = AeEditor::DockLayout::DescribeCentral(session.App().DockSpace());
    EXPECT_TRUE(central.exists && central.empty && central.min.x >= alpha.max.x - 1.5f && central.max.x <= beta.min.x + 1.5f);
    session.Capture("01-primer-arranque");

    // La ventana usa el cursor del motor.
    const AeEditor::CursorImage *image = session.App().Cursor();
    EXPECT_TRUE(image != nullptr);
    const CursorProbe own = ProbeCursor(session.Window());
    EXPECT_TRUE(own.handle != nullptr && !own.arrow);
    if (image != nullptr) {
      EXPECT_TRUE(own.width == static_cast<int>(image->size.x) && own.height == static_cast<int>(image->size.y));
      EXPECT_TRUE(own.hotspotX == static_cast<int>(image->hotspot.x) && own.hotspotY == static_cast<int>(image->hotspot.y));
    }
    EXPECT_FALSE(ImGui::GetIO().MouseDrawCursor); // el editor no dibuja ninguno más

    // El ratón llega traducido con el cursor del motor.
    for (const ImVec2 point : {Center(console), ImVec2(origin.x, origin.y + display.y * 0.5f), ImVec2(origin.x + display.x - 1.f, origin.y + display.y - 1.f)}) {
      session.Move(point, 3);
      const ImVec2 seen = ImGui::GetIO().MousePos;
      EXPECT_TRUE(Near(seen.x, std::round(point.x), 0.5f) && Near(seen.y, std::round(point.y), 0.5f));
      EXPECT_TRUE(ProbeCursor(session.Window()).handle == own.handle);
    }
    // Sobre un divisor sale la flecha del sistema.
    const HCURSOR sideways = LoadCursorW(nullptr, MAKEINTRESOURCEW(32644)); // IDC_SIZEWE
    const HCURSOR upright = LoadCursorW(nullptr, MAKEINTRESOURCEW(32645)); // IDC_SIZENS
    const ImVec2 divider(alpha.max.x + 1.f, (alpha.min.y + alpha.max.y) * 0.5f);
    session.Move(divider, 10);
    EXPECT_TRUE(Near(ImGui::GetIO().MousePos.x, std::round(divider.x), 0.5f) && ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeEW);
    EXPECT_TRUE(ProbeCursor(session.Window()).handle == sideways);
    const ImVec2 shelf((alpha.min.x + alpha.max.x) * 0.5f, alpha.max.y + 1.f); // entre los paneles de arriba y la Consola
    session.Move(shelf, 10);
    EXPECT_TRUE(ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeNS && ProbeCursor(session.Window()).handle == upright);
    session.Move(Center(console), 3);
    EXPECT_TRUE(ProbeCursor(session.Window()).handle == own.handle); // fuera del divisor, otra vez el del motor
    // En el borde manda la flecha de Windows.
    EXPECT_TRUE(ProbeCursor(session.Window(), HTLEFT).handle != own.handle);
    EXPECT_TRUE(ProbeCursor(session.Window()).handle == own.handle);
    // Barra de título con los colores del editor.
    EXPECT_TRUE(session.App().TitleBarPainted() == PaintableTitleBars());
    EXPECT_TRUE(EngineOnTitleBar(session.Window(), image));
    EXPECT_TRUE(ProbeCursor(session.Window(), HTTOPLEFT).handle != own.handle && !ProbeCursor(session.Window(), HTTOPLEFT).arrow); // la esquina sigue siendo de Windows

    // Acopla un panel en las cinco zonas de otro.
    const auto besideBeta = [&session](ImGuiDir side) { return [&session, side] { return DropPoint(session.Where("beta"), side); }; };
    session.Drag(Handle(session.Where("alpha")), besideBeta(ImGuiDir_Left));
    {
      const Placement moved = session.Where("alpha"), target = session.Where("beta");
      EXPECT_TRUE(moved.docked && moved.inDockSpace && target.docked && moved.node != target.node);
      EXPECT_TRUE(moved.max.x <= target.min.x + 3.f && moved.min.x >= beta.min.x - 3.f && Near(moved.min.y, target.min.y) && Near(moved.max.y, target.max.y));
      session.Capture("02-acoplado-a-la-izquierda");
    }
    session.Drag(Handle(session.Where("alpha")), besideBeta(ImGuiDir_Right));
    {
      const Placement moved = session.Where("alpha"), target = session.Where("beta");
      EXPECT_TRUE(moved.docked && moved.min.x >= target.max.x - 3.f && Near(moved.max.x, origin.x + display.x - strip) && Near(moved.min.y, target.min.y));
      EXPECT_TRUE(moved.sideTab && !target.sideTab); // al tocar el borde su pestaña pasa a la tira
    }
    session.Drag(Handle(session.Where("alpha")), besideBeta(ImGuiDir_Up));
    {
      const Placement moved = session.Where("alpha"), target = session.Where("beta");
      EXPECT_TRUE(moved.docked && moved.max.y <= target.min.y + 3.f && Near(moved.min.x, target.min.x) && Near(moved.max.x, target.max.x));
    }
    session.Drag(Handle(session.Where("alpha")), besideBeta(ImGuiDir_Down));
    {
      const Placement moved = session.Where("alpha"), target = session.Where("beta");
      EXPECT_TRUE(moved.docked && moved.min.y >= target.max.y - 3.f && Near(moved.min.x, target.min.x) && moved.max.y <= console.min.y + 1.5f);
      session.Capture("03-acoplado-abajo");
    }
    session.Drag(Handle(session.Where("alpha")), besideBeta(ImGuiDir_None));
    {
      const Placement moved = session.Where("alpha"), target = session.Where("beta");
      EXPECT_TRUE(moved.docked && moved.node == target.node && moved.tabs == 2 && target.tabs == 2); // agrupados en pestañas
      EXPECT_TRUE(SameRect(moved, beta)); // el grupo ocupa el sitio del destino
      session.Capture("04-en-pestanas");
    }

    // Suelto lejos de las casillas queda flotando.
    const ImVec2 freeSpot(central.min.x + 140.f, central.min.y + 110.f);
    session.Drag(Handle(session.Where("alpha")), [freeSpot] { return freeSpot; });
    const Placement floating = session.Where("alpha");
    EXPECT_TRUE(floating.shown && !floating.docked && InsideMain(session, floating));
    EXPECT_TRUE(freeSpot.x >= floating.handleMin.x && freeSpot.x <= floating.handleMax.x && freeSpot.y >= floating.handleMin.y - 1.f && freeSpot.y <= floating.handleMax.y + 1.f);
    EXPECT_TRUE(SameRect(session.Where("beta"), beta)); // el otro panel recupera su sitio
    session.Capture("05-flotante");

    // Al reabrirlo vuelve donde estaba.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.alpha"));
    EXPECT_TRUE(!session.App().IsPanelOpen("alpha") && !session.Where("alpha").shown);
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.alpha"));
    EXPECT_TRUE(session.App().IsPanelOpen("alpha") && SameRect(session.Where("alpha"), floating) && !session.Where("alpha").docked);

    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.beta"));
    EXPECT_FALSE(session.Where("beta").shown);
    EXPECT_TRUE(Near(AeEditor::DockLayout::DescribeCentral(session.App().DockSpace()).max.x, origin.x + display.x)); // el centro ocupa el hueco
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.beta"));
    EXPECT_TRUE(session.Where("beta").docked && SameRect(session.Where("beta"), beta) && session.Where("beta").node == beta.node);

    // Guarda una distribución con nombre con tilde.
    session.Drag(Handle(session.Where("alpha")), [&session] { return DropPoint(session.Where("console"), ImGuiDir_None); });
    EXPECT_TRUE(session.Where("alpha").node == session.Where("console").node && session.Where("console").tabs == 2);
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.save"));
    EXPECT_TRUE(session.Click("layout.name"));
    session.Type(L"Depuración");
    session.Capture("06-guardar-distribucion");
    EXPECT_TRUE(session.Click("layout.save"));
    EXPECT_FALSE(session.App().Probe().Find("layout.save").has_value()); // el diálogo se cerró
    EXPECT_TRUE(fs::is_regular_file(home / "layouts" / "depuracion.json"));
    EXPECT_TRUE(session.App().Layouts().Exists("Depuraci\xC3\xB3n"));

    // Otra distribución confirmada con Intro.
    session.App().SetPanelOpen("beta", false);
    session.Frames(4);
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.save"));
    session.Type(L"Sin panel derecho");
    session.PressEnter();
    session.Frames(4);
    EXPECT_TRUE(fs::is_regular_file(home / "layouts" / "sin-panel-derecho.json"));
    session.App().SetPanelOpen("beta", true);
    session.Frames(4);
    closedConsole = session.Where("console");
  }

  // Estado al cerrar con la distribución «Depuración».
  Placement savedConsole, savedAlpha, savedBeta;
  {
    Session session(Options(home));
    EXPECT_TRUE(session.Start());
    savedConsole = session.Where("console");
    savedAlpha = session.Where("alpha");
    savedBeta = session.Where("beta");
    // Al reabrir la sesión se recupera sola.
    EXPECT_TRUE(savedAlpha.docked && savedAlpha.node == savedConsole.node && savedConsole.tabs == 2);
    EXPECT_TRUE(SameRect(savedConsole, closedConsole) && SameRect(savedBeta, defaultBeta)); // sin nada a la izquierda llega al borde
    session.Capture("07-sesion-recuperada");

    // Restablecer devuelve la predeterminada.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.reset"));
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("alpha"), defaultAlpha) && SameRect(session.Where("beta"), defaultBeta));
    EXPECT_TRUE(session.Where("alpha").node != session.Where("console").node && session.Where("console").tabs == 1);
    session.Capture("08-predeterminada");

    // Y la guardada con nombre se recupera desde el menú.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.load"));
    session.Capture("09-menu-cargar");
    EXPECT_TRUE(session.Click("menu.window.load.Depuraci\xC3\xB3n"));
    session.Frames(6);
    EXPECT_TRUE(SameRect(session.Where("console"), savedConsole) && SameRect(session.Where("alpha"), savedAlpha) && SameRect(session.Where("beta"), savedBeta));
    EXPECT_TRUE(session.Where("alpha").node == session.Where("console").node && session.Where("console").tabs == 2);

    // Depuración abre su panel propio en pestaña.
    EXPECT_FALSE(session.App().IsPanelOpen("gamma"));
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.workspace.debug"));
    EXPECT_TRUE(session.App().CurrentWorkspace() == AeEditor::Workspace::Debug && session.App().IsPanelOpen("gamma"));
    EXPECT_TRUE(session.Where("gamma").docked && session.Where("gamma").node == session.Where("alpha").node && session.Where("alpha").tabs == 2);
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("beta"), defaultBeta));
    session.Capture("09b-espacio-de-trabajo-depuracion");
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.workspace.general"));
    EXPECT_TRUE(session.App().CurrentWorkspace() == AeEditor::Workspace::General && !session.App().IsPanelOpen("gamma") && session.Where("alpha").tabs == 1);

    // La otra distribución guardada recordaba un panel cerrado.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.load") && session.Click("menu.window.load.Sin panel derecho"));
    session.Frames(6);
    EXPECT_FALSE(session.App().IsPanelOpen("beta"));
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.reset"));

    // Al mínimo ningún panel queda fuera de alcance.
    const HWND window = session.Window();
    session.Drag(Handle(session.Where("alpha")), [&session] { return ImVec2(session.Origin().x + 900.f, session.Origin().y + 300.f); }); // suelto, lejos de la esquina
    EXPECT_FALSE(session.Where("alpha").docked);
    SetClientSize(window, 240, 160);
    session.Frames(8);
    const sf::Vector2u smallest = ClientSize(window);
    EXPECT_TRUE(smallest.x >= 800 && smallest.x < 900 && smallest.y >= 500 && smallest.y < 600);
    ImVec2 display = session.Display();
    EXPECT_TRUE(Near(display.x, static_cast<float>(smallest.x)) && Near(display.y, static_cast<float>(smallest.y)));
    EXPECT_TRUE(InsideMain(session, session.Where("console")) && InsideMain(session, session.Where("beta")));
    const Placement squeezed = session.Where("alpha"); // su título sigue al alcance del ratón
    EXPECT_TRUE(squeezed.shown && Reachable(session, squeezed));
    session.Capture("10-tamano-minimo");

    // Maximizada, los paneles se reparten el espacio.
    session.Maximize();
    EXPECT_TRUE(IsZoomed(window) != 0);
    const sf::Vector2u largest = ClientSize(window);
    display = session.Display();
    const ImVec2 origin = session.Origin();
    EXPECT_TRUE(largest.x > smallest.x && largest.y > smallest.y && Near(display.x, static_cast<float>(largest.x)) && Near(display.y, static_cast<float>(largest.y)));
    const float strip = AeEditor::DockLayout::SideTabsWidth(); // Beta sigue a la derecha, con su tira
    EXPECT_TRUE(Near(session.Where("console").max.x, origin.x + display.x - strip) && Near(session.Where("beta").max.x, origin.x + display.x - strip));
    EXPECT_TRUE(Reachable(session, session.Where("alpha")));
    session.Capture("11-maximizada");

    // Minimizada sigue viva y vuelve maximizada.
    PostMessageW(window, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    EXPECT_TRUE(session.Frames(6));
    EXPECT_TRUE(IsIconic(window) != 0);
    EXPECT_TRUE(Near(session.Display().x, display.x) && Near(session.Display().y, display.y));
    EXPECT_TRUE(session.Frames(6) && IsIconic(window) != 0); // nada la restaura por su cuenta
    ShowWindow(window, SW_SHOWNOACTIVATE);
    EXPECT_TRUE(session.Frames(4) && IsIconic(window) == 0 && IsZoomed(window) != 0);
    PostMessageW(window, WM_SYSCOMMAND, SC_RESTORE, 0);
    session.Frames(12);
    EXPECT_TRUE(IsZoomed(window) == 0 && ClientSize(window) == smallest);
    SetClientSize(window, 1280, 720);
    session.Frames(8);
    EXPECT_TRUE(ClientSize(window) == sf::Vector2u(1280, 720));
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.reset"));

    // Preferencias cambia la escala del texto.
    EXPECT_TRUE(session.Click("menu.edit") && session.Click("menu.edit.preferences"));
    const Placement preferences = session.Where("preferences");
    EXPECT_TRUE(preferences.shown && preferences.docked && preferences.node == session.Where("beta").node); // nace a la derecha, en pestaña
    const std::optional<AeEditor::UiRect> slider = session.App().Probe().Find("preferences.text-scale");
    EXPECT_TRUE(slider.has_value());
    const sf::Vector2u cursorBefore = session.App().Cursor() != nullptr ? session.App().Cursor()->size : sf::Vector2u();
    if (slider) {
      session.Click(ImVec2(slider->min.x + (slider->max.x - slider->min.x) * 0.8f, slider->Center().y)); // hacia el 80 % del recorrido
      session.Frames(4);
    }
    const float scaled = session.App().Scale();
    EXPECT_TRUE(scaled > 1.5f && scaled <= AeEditor::MAX_TEXT_SCALE);
    EXPECT_NEAR(ImGui::GetIO().FontDefault->FontSize, std::round(16.f * scaled), 0.01);
    const AeEditor::CursorImage *bigger = session.App().Cursor();
    EXPECT_TRUE(bigger != nullptr && bigger->size.x > cursorBefore.x && bigger->size.y > cursorBefore.y); // el cursor crece con el texto
    const CursorProbe probe = ProbeCursor(window);
    EXPECT_TRUE(bigger != nullptr && !probe.arrow && probe.width == static_cast<int>(bigger->size.x) && probe.hotspotX == static_cast<int>(bigger->hotspot.x));
    EXPECT_TRUE(EngineOnTitleBar(window, bigger)); // el de la barra de título crece con él
    session.Capture("12-escala-del-texto");
    const nlohmann::json written = nlohmann::json::parse(ReadBytes(home / "preferences.json"), nullptr, false);
    EXPECT_TRUE(written.is_object() && Near(written.value("textScale", 0.f), scaled, 0.001f)); // se guardó al aplicarla
    EXPECT_TRUE(session.Click("preferences.defaults"));
    session.Frames(4);
    EXPECT_NEAR(session.App().Scale(), 1.f, 0.0001);
    EXPECT_TRUE(session.App().Cursor() != nullptr && session.App().Cursor()->size == cursorBefore);

    // Acerca de nombra las fuentes y su licencia.
    EXPECT_TRUE(session.Click("menu.help") && session.Click("menu.help.about"));
    session.Capture("13-acerca-de");
    EXPECT_TRUE(session.Click("about.close"));

    // Cerrada maximizada, debe abrir igual.
    session.Maximize();
    EXPECT_TRUE(session.Close());
  }

  // Archivos dañados se diagnostican sin sobrescribir.
  const std::string brokenSession = "{\"schemaVersion\": 1, \"layout\": {\"panels\": {\"console\": tr";
  const std::string brokenLayout = "esto no es una distribuci\xC3\xB3n";
  const std::string brokenPreferences = "\x7F\x01 preferencias ilegibles";
  {
    const nlohmann::json saved = nlohmann::json::parse(ReadBytes(home / "session.json"), nullptr, false);
    EXPECT_TRUE(saved.is_object() && saved["window"].value("maximized", false) && saved["window"].value("width", 0u) == 1280u); // maximizada, con su tamaño normal
  }
  WriteBytes(home / "session.json", brokenSession);
  WriteBytes(home / "layouts" / "rota.json", brokenLayout);
  WriteBytes(home / "preferences.json", brokenPreferences);
  std::vector<std::string> steps; // lo que la sesión anota de cada pulsación
  {
    SessionOptions noted = Options(home);
    noted.onStep = [&steps](const std::string &line) { steps.push_back(line); };
    Session session(noted);
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(IsZoomed(session.Window()) == 0); // sin sesión legible no se maximiza
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("alpha"), defaultAlpha) && SameRect(session.Where("beta"), defaultBeta));
    EXPECT_NEAR(session.App().Scale(), 1.f, 0.0001);
    EXPECT_TRUE(Diagnostics(session.App(), "session.json") >= 1 && Diagnostics(session.App(), "preferences.json") >= 1 && Diagnostics(session.App(), "rota.json") >= 1);
    // Arrancar no tocó ninguno de los tres.
    EXPECT_TRUE(ReadBytes(home / "session.json") == brokenSession && ReadBytes(home / "layouts" / "rota.json") == brokenLayout && ReadBytes(home / "preferences.json") == brokenPreferences);
    session.Capture("14-arranque-con-archivos-danados");

    // Una distribución dañada no se carga ni se pisa.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.load"));
    EXPECT_FALSE(session.App().Probe().Find("menu.window.load.Rota").has_value());
    EXPECT_TRUE(session.App().Probe().Find("menu.window.load.Depuraci\xC3\xB3n").has_value());
    session.Capture("15-distribucion-danada-en-el-menu");
    EXPECT_TRUE(session.Click("menu.window")); // cierra el menú
    EXPECT_TRUE(static_cast<bool>(session.App().SaveLayoutAs("Rota")));
    EXPECT_TRUE(ReadBytes(home / "layouts" / "rota.json") == brokenLayout && fs::is_regular_file(home / "layouts" / "rota-2.json"));

    // Antes de escribir se aparta el archivo ilegible.
    session.App().PreferencesState().SetTextScale(1.25f);
    session.Frames(4);
    EXPECT_NEAR(session.App().Scale(), 1.25f, 0.0001);
    EXPECT_TRUE(ReadBytes(home / "preferences.damaged-1.json") == brokenPreferences);
    EXPECT_TRUE(session.Close());
  }
  // La sesión anotó sus pulsaciones en orden.
  {
    const std::vector<std::string> pressed = {"menu.window", "menu.window.load", "menu.window"};
    EXPECT_TRUE(steps.size() == pressed.size());
    double lastSeconds = 0.0;
    long lastFrame = 0;
    for (std::size_t index = 0; index < steps.size() && index < pressed.size(); ++index) {
      double seconds = -1.0;
      long frame = -1;
      char control[64] = "";
      EXPECT_TRUE(std::sscanf(steps[index].c_str(), "[paso] %lf s, frame %ld: %63s", &seconds, &frame, control) == 3);
      EXPECT_TRUE(pressed[index] == control && seconds >= lastSeconds && frame > lastFrame);
      lastSeconds = seconds;
      lastFrame = frame;
    }
  }
  // Guarda la sesión y aparta la ilegible.
  EXPECT_TRUE(ReadBytes(home / "session.damaged-1.json") == brokenSession);
  EXPECT_TRUE(nlohmann::json::parse(ReadBytes(home / "session.json"), nullptr, false).is_object());
  EXPECT_TRUE(ReadBytes(home / "layouts" / "rota.json") == brokenLayout);

  // La escala elegida se recuerda en la sesión siguiente.
  {
    Session session(Options(home));
    EXPECT_TRUE(session.Start());
    EXPECT_NEAR(session.App().Scale(), 1.25f, 0.0001);
    EXPECT_TRUE(Diagnostics(session.App(), "session.json") == 0 && Diagnostics(session.App(), "preferences.json") == 0); // ya no hay nada dañado que avisar
    EXPECT_TRUE(session.Close());
  }

  // Con la carpeta vacía arranca como la primera vez.
  const fs::path emptyHome = workspace.Root() / "editor-home-vacia";
  fs::create_directories(emptyHome);
  {
    Session session(Options(emptyHome));
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(session.App().Persistent());
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("alpha"), defaultAlpha) && SameRect(session.Where("beta"), defaultBeta));
    EXPECT_TRUE(session.App().Console().Filtered({AeEditor::LogLevel::Warning, ""}).empty());
    EXPECT_NEAR(session.App().Scale(), 1.f, 0.0001);
    EXPECT_TRUE(session.Close());
  }
  EXPECT_TRUE(fs::is_directory(emptyHome / "layouts") && fs::is_regular_file(emptyHome / "session.json"));

  // En segundo plano dibuja a 40 ms por frame o más.
  {
    Session session(Options(emptyHome, false));
    EXPECT_TRUE(session.Start());
    sf::Clock clock;
    session.Frames(10);
    const float idle = static_cast<float>(clock.restart().asMilliseconds()) / 10.f;
    session.Move(ImVec2(session.Origin().x + 400.f, session.Origin().y + 300.f), 1); // con el ratón encima vuelve el ritmo normal
    clock.restart();
    session.Frames(10);
    const float hovered = static_cast<float>(clock.getElapsedTime().asMilliseconds()) / 10.f;
    std::printf("frame en segundo plano: %.1f ms; con el raton encima: %.1f ms\n", static_cast<double>(idle), static_cast<double>(hovered));
    EXPECT_TRUE(idle >= 38.f);
    EXPECT_TRUE(hovered < 30.f);
    EXPECT_TRUE(session.Close());
  }

  // Sin carpeta arranca igual y no guarda.
  {
    Session session(Options(fs::path()));
    EXPECT_TRUE(session.Start());
    EXPECT_FALSE(session.App().Persistent());
    EXPECT_TRUE(session.Where("console").docked && SameRect(session.Where("console"), defaultConsole));
    EXPECT_FALSE(static_cast<bool>(session.App().SaveLayoutAs("No se guarda")));
    EXPECT_TRUE(session.Close());
  }

  // Solo se escribió en la carpeta del editor.
  EXPECT_TRUE(Inventory(runDirectory) == runBefore);
  std::vector<std::string> inWorkspace;
  for (const fs::directory_entry &entry : fs::directory_iterator(workspace.Root())) {
    inWorkspace.push_back(AeProject::Text::PathToUtf8(entry.path().filename()));
  }
  std::sort(inWorkspace.begin(), inWorkspace.end());
  EXPECT_TRUE(inWorkspace == (std::vector<std::string>{"Content", "editor-home", "editor-home-vacia"}));

  return TestSupport::Result();
}
