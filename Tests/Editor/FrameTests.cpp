// Marco de ventanas del editor de punta a punta (ED-02), con la ventana real.
// La maneja publicando mensajes de ratón y de teclado en su cola: Windows los entrega, SFML los convierte y el editor los traduce.
// No pide el foco, no mueve el ratón de quien usa el equipo y descarta el ratón y el teclado reales (H-12 y H-02).
#include "Editor/DockLayout.h"
#include "Editor/EditorApp.h"
#include "Editor/Strings.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/OpenGL.hpp>
#include <SFML/System/Clock.hpp>

#include <imgui.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::DockSlot;
  using AeEditor::DockLayout::Placement;

  constexpr float FRAME_SECONDS = 1.f / 60.f; // tiempo que la prueba hace avanzar a Dear ImGui en cada frame
  constexpr int CLICK_GAP = 24; // frames entre dos clics: más que el intervalo de doble clic (0,3 s)

  std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void WriteBytes(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  // Nombre, tamaño y fecha de cada archivo de una carpeta: para comprobar que el editor no escribe donde no debe.
  std::map<std::string, std::string> Inventory(const fs::path &root) {
    std::map<std::string, std::string> files;
    for (const fs::directory_entry &entry : fs::recursive_directory_iterator(root)) {
      if (entry.is_regular_file()) {
        files[AeProject::Text::PathToUtf8(entry.path().lexically_relative(root))] =
            std::to_string(entry.file_size()) + "@" + std::to_string(entry.last_write_time().time_since_epoch().count());
      }
    }
    return files;
  }

  // Panel de la prueba: se registra igual que los del editor y sirve para mover algo que no sea la Consola.
  class SamplePanel final : public AeEditor::EditorPanel {
  private:
    AeEditor::PanelInfo info_;

  public:
    SamplePanel(const char *id, const char *title, DockSlot slot, unsigned workspaces = AeEditor::EVERY_WORKSPACE)
        : info_{id, title, slot, workspaces, ImVec2(160.f, 100.f)} {}

    const AeEditor::PanelInfo &Info() const override { return info_; }
    void Draw(AeEditor::PanelContext &) override { ImGui::TextUnformatted("Panel de prueba: año, ñandú, ¿qué?"); }
  };

  // El cursor que pone una ventana cuando el sistema le pregunta, como al mover el ratón sobre ella.
  struct CursorProbe {
    HCURSOR handle = nullptr;
    bool arrow = false; // es la flecha de Windows
    int hotspotX = 0, hotspotY = 0, width = 0, height = 0;
  };

  CursorProbe ProbeCursor(HWND window, WORD hitTest = HTCLIENT) {
    CursorProbe probe;
    SendMessageW(window, WM_SETCURSOR, reinterpret_cast<WPARAM>(window), MAKELPARAM(hitTest, WM_MOUSEMOVE));
    probe.handle = GetCursor();
    probe.arrow = probe.handle == LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    ICONINFO icon{};
    if (probe.handle != nullptr && GetIconInfo(probe.handle, &icon)) {
      probe.hotspotX = static_cast<int>(icon.xHotspot);
      probe.hotspotY = static_cast<int>(icon.yHotspot);
      BITMAP bitmap{};
      const HBITMAP source = icon.hbmColor != nullptr ? icon.hbmColor : icon.hbmMask;
      if (source != nullptr && GetObjectW(source, sizeof(bitmap), &bitmap) != 0) {
        probe.width = bitmap.bmWidth;
        probe.height = icon.hbmColor != nullptr ? bitmap.bmHeight : bitmap.bmHeight / 2;
      }
      if (icon.hbmColor != nullptr) {
        DeleteObject(icon.hbmColor);
      }
      if (icon.hbmMask != nullptr) {
        DeleteObject(icon.hbmMask);
      }
    }
    return probe;
  }

  // Una sesión del editor manejada por la prueba. Cada acción publica un mensaje y deja correr frames.
  class Session {
  private:
    enum class Expect { None, Move, Press, Release };

    std::unique_ptr<AeEditor::EditorApp> app_;
    HWND window_ = nullptr;
    Expect expect_ = Expect::None; // el evento de ratón que corresponde al último mensaje publicado
    sf::Vector2i expectAt_;
    std::u32string expectText_; // caracteres publicados que todavía no han llegado como eventos
    bool expectEnter_ = false; // se publicó la tecla Intro
    bool held_ = false; // la prueba mantiene pulsado el botón izquierdo
    HWND userWindow_ = nullptr; // la ventana que tenía el foco antes de abrir el editor
    fs::path captures_; // carpeta de capturas; vacía: no se guardan

    // Solo cuenta el evento que corresponde al mensaje que publicó la prueba: el ratón real que pase por la ventana, no.
    bool Accept(const sf::Event &event) const {
      if (const auto *moved = event.getIf<sf::Event::MouseMoved>()) {
        return expect_ != Expect::None && moved->position == expectAt_;
      }
      if (const auto *pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
        return expect_ == Expect::Press && pressed->button == sf::Mouse::Button::Left && pressed->position == expectAt_;
      }
      if (const auto *released = event.getIf<sf::Event::MouseButtonReleased>()) {
        return expect_ == Expect::Release && released->button == sf::Mouse::Button::Left && released->position == expectAt_;
      }
      // Del teclado solo cuenta, y en su orden, lo que publicó la prueba: lo que teclee quien usa el equipo se descarta.
      if (const auto *text = event.getIf<sf::Event::TextEntered>()) {
        return expectEnter_ ? text->unicode == U'\r' : !expectText_.empty() && text->unicode == expectText_.front();
      }
      if (const auto *pressed = event.getIf<sf::Event::KeyPressed>()) {
        return expectEnter_ && pressed->code == sf::Keyboard::Key::Enter;
      }
      if (const auto *released = event.getIf<sf::Event::KeyReleased>()) {
        return expectEnter_ && released->code == sf::Keyboard::Key::Enter;
      }
      return false; // entradas y salidas del ratón, rueda, foco: nada de eso lo publica la prueba
    }

    // Lo aceptado deja de esperarse: el mismo carácter tecleado después por el usuario ya no pasa.
    void Consumed(const sf::Event &event) {
      if (const auto *text = event.getIf<sf::Event::TextEntered>(); text != nullptr && !expectEnter_ && !expectText_.empty()) {
        expectText_.erase(expectText_.begin());
      }
    }

    void Post(Expect expect, UINT message, ImVec2 at) {
      expect_ = expect;
      expectAt_ = {static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y))};
      const WPARAM keys = (held_ || expect == Expect::Press) ? MK_LBUTTON : 0;
      PostMessageW(window_, message, keys, MAKELPARAM(static_cast<WORD>(static_cast<short>(expectAt_.x)), static_cast<WORD>(static_cast<short>(expectAt_.y))));
    }

  public:
    // focus fija si el editor se cree activo; las pruebas lo fijan para no depender de qué ventana tenga el foco real.
    Session(const fs::path &home, const fs::path &captures, bool focus = true) : captures_(captures) {
      AeEditor::EditorOptions options;
      options.home = home;
      options.runDirectory = AE_TEST_EDITOR_RUN_DIR;
      options.windowSize = {1280, 720};
      options.windowPosition = sf::Vector2i(60, 60);
      options.verticalSync = false; // la prueba no espera a la pantalla
      options.focus = focus;
      options.fixedDelta = FRAME_SECONDS;
      options.probeWidgets = true;
      options.acceptEvent = [this](const sf::Event &event) {
        const bool accepted = Accept(event);
        if (accepted) {
          Consumed(event);
        }
        return accepted;
      };
      app_ = std::make_unique<AeEditor::EditorApp>(std::move(options));
      AeEditor::AddBuiltinPanels(*app_);
      app_->AddPanel(std::make_unique<SamplePanel>("alpha", "Alfa", DockSlot::Left));
      app_->AddPanel(std::make_unique<SamplePanel>("beta", "Beta", DockSlot::Right));
      app_->AddPanel(std::make_unique<SamplePanel>("gamma", "Gamma", DockSlot::Left, AeEditor::WorkspaceBit(AeEditor::Workspace::Debug)));
    }

    bool Start() {
      userWindow_ = GetForegroundWindow();
      if (!app_->Start()) {
        return false;
      }
      window_ = app_->Window().getNativeHandle();
      ReturnFocus();
      return Frames(6);
    }

    // Abrir o maximizar una ventana la pone en primer plano: la prueba no lo necesita y se lo devuelve a quien lo tenía.
    void ReturnFocus() {
      if (userWindow_ != nullptr && userWindow_ != window_ && GetForegroundWindow() == window_) {
        SetForegroundWindow(userWindow_);
      }
    }

    AeEditor::EditorApp &App() { return *app_; }
    HWND Window() const { return window_; }

    // Deja correr frames; false si el editor pidió salir.
    bool Frames(int count) {
      for (int i = 0; i < count; ++i) {
        if (!app_->Frame()) {
          return false;
        }
        ReturnFocus();
      }
      return true;
    }

    // Los puntos son coordenadas de Dear ImGui, que con una sola ventana son las de su área cliente.
    void Move(ImVec2 at, int frames = 1) {
      Post(Expect::Move, WM_MOUSEMOVE, at);
      Frames(frames);
    }

    void Press(ImVec2 at) {
      Post(Expect::Press, WM_LBUTTONDOWN, at);
      held_ = true;
      Frames(2);
    }

    void Release(ImVec2 at) {
      held_ = false;
      Post(Expect::Release, WM_LBUTTONUP, at);
      Frames(2);
      Post(Expect::Move, WM_MOUSEMOVE, at); // un movimiento sin botón: SFML suelta la captura del ratón
      Frames(2);
    }

    void Click(ImVec2 at) {
      Move(at, 3);
      Press(at);
      Release(at);
      Frames(CLICK_GAP);
    }

    // Pulsa un control marcado por el editor; false si no estaba a la vista.
    bool Click(const std::string &probe) {
      const std::optional<AeEditor::UiRect> rect = app_->Probe().Find(probe);
      if (!rect) {
        std::fprintf(stderr, "control no visible: %s\n", probe.c_str());
        return false;
      }
      Click(rect->Center());
      return true;
    }

    // Arrastre: pulsa en from, lleva el ratón paso a paso hasta el punto que diga aim, espera sobre él y suelta.
    // aim se vuelve a preguntar en cada paso: la distribución cambia mientras se arrastra un panel.
    void Drag(ImVec2 from, const std::function<ImVec2()> &aim, int steps = 18) {
      Move(from, 3);
      Press(from);
      ImVec2 at = from;
      for (int step = 1; step <= steps; ++step) {
        const ImVec2 target = aim();
        const float t = 1.f / static_cast<float>(steps - step + 1); // la fracción que queda por recorrer en este paso
        at = ImVec2(at.x + (target.x - at.x) * t, at.y + (target.y - at.y) * t);
        Move(at);
      }
      for (int hold = 0; hold < 6; ++hold) {
        at = aim();
        Move(at);
      }
      Release(at);
      Frames(CLICK_GAP);
    }

    // Texto del plano básico (sin pares sustitutos): cada carácter es un mensaje WM_CHAR, como al teclear.
    void Type(const std::wstring &text) {
      for (const wchar_t character : text) {
        expectText_.push_back(static_cast<char32_t>(character));
        PostMessageW(window_, WM_CHAR, static_cast<WPARAM>(character), 1);
        Frames(2);
      }
      expectText_.clear();
    }

    void PressEnter() {
      constexpr UINT scanCode = 0x1C; // el código de la tecla Intro del teclado principal
      expectEnter_ = true;
      PostMessageW(window_, WM_KEYDOWN, VK_RETURN, static_cast<LPARAM>(1u | (scanCode << 16)));
      Frames(2);
      PostMessageW(window_, WM_KEYUP, VK_RETURN, static_cast<LPARAM>(1u | (scanCode << 16) | (1u << 30) | (1u << 31)));
      Frames(2);
      expectEnter_ = false;
    }

    void Maximize() {
      PostMessageW(window_, WM_SYSCOMMAND, SC_MAXIMIZE, 0); // lo mismo que el botón de maximizar
      Frames(4);
      ReturnFocus();
      Frames(8);
    }

    // Cierra como lo haría el usuario con el botón de la ventana; devuelve true si el editor salió de su bucle.
    bool Close() {
      PostMessageW(window_, WM_CLOSE, 0, 0);
      const bool running = Frames(3);
      app_.reset(); // al destruirse guarda la sesión
      window_ = nullptr;
      return !running;
    }

    Placement Where(const char *panel) const { return AeEditor::DockLayout::Describe(app_->PanelWindow(panel).c_str()); }

    ImVec2 Display() const { return ImGui::GetIO().DisplaySize; }

    // Guarda lo último que se presentó en la ventana. Solo si la prueba recibió una carpeta para las capturas.
    void Capture(const std::string &name) {
      if (captures_.empty()) {
        return;
      }
      Frames(3); // el frame que se captura ya refleja el estado estable
      sf::RenderWindow &window = app_->Window();
      if (!window.setActive(true)) {
        return;
      }
      glReadBuffer(GL_FRONT); // lo presentado; el búfer trasero queda indefinido tras display()
      sf::Texture texture(window.getSize());
      texture.update(window);
      glReadBuffer(GL_BACK);
      (void)texture.copyToImage().saveToFile(captures_ / (name + ".png"));
    }
  };

  bool Near(float a, float b, float tolerance = 1.5f) { return std::fabs(a - b) <= tolerance; }

  bool SameRect(const Placement &a, const Placement &b, float tolerance = 1.5f) {
    return Near(a.min.x, b.min.x, tolerance) && Near(a.min.y, b.min.y, tolerance) && Near(a.max.x, b.max.x, tolerance) && Near(a.max.y, b.max.y, tolerance);
  }

  ImVec2 Center(const Placement &placement) { return ImVec2((placement.min.x + placement.max.x) * 0.5f, (placement.min.y + placement.max.y) * 0.5f); }
  ImVec2 Handle(const Placement &placement) { return ImVec2((placement.handleMin.x + placement.handleMax.x) * 0.5f, (placement.handleMin.y + placement.handleMax.y) * 0.5f); }

  // Punto donde soltar un panel para acoplarlo a ese lado de otro, o encima de él como pestaña con ImGuiDir_None.
  // Dear ImGui dibuja las cinco casillas en cruz alrededor del centro del destino; su separación sale del tamaño de la fuente.
  ImVec2 DropPoint(const Placement &target, ImGuiDir side) {
    const float font = ImGui::GetIO().FontDefault->FontSize;
    const float smaller = std::min(target.max.x - target.min.x, target.max.y - target.min.y);
    const float half = std::trunc(std::min(font * 1.5f, std::max(font * 0.5f, smaller / 8.f)));
    const float offset = std::trunc(half * 2.4f);
    ImVec2 point(std::trunc((target.min.x + target.max.x) * 0.5f), std::trunc((target.min.y + target.max.y) * 0.5f));
    if (side == ImGuiDir_Left) {
      point.x -= offset;
    } else if (side == ImGuiDir_Right) {
      point.x += offset;
    } else if (side == ImGuiDir_Up) {
      point.y -= offset;
    } else if (side == ImGuiDir_Down) {
      point.y += offset;
    }
    return point;
  }

  // Un panel está entero dentro del área visible del editor.
  bool Inside(const Placement &placement, ImVec2 display) {
    return placement.min.x >= -1.5f && placement.min.y >= -1.5f && placement.max.x <= display.x + 1.5f && placement.max.y <= display.y + 1.5f;
  }

  // Avisos y errores que el editor dejó en su consola y que nombran ese archivo.
  int Diagnostics(AeEditor::EditorApp &app, const std::string &file) {
    int count = 0;
    for (const AeEditor::LogEntry &entry : app.Console().Filtered({AeEditor::LogLevel::Warning, ""})) {
      count += entry.text.find(file) != std::string::npos ? 1 : 0;
    }
    return count;
  }

  sf::Vector2u ClientSize(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    return {static_cast<unsigned>(client.right - client.left), static_cast<unsigned>(client.bottom - client.top)};
  }

  // Pide un tamaño de área cliente como lo haría el usuario arrastrando el borde, sin activar la ventana.
  void SetClientSize(HWND window, int width, int height) {
    RECT rect{0, 0, width, height};
    AdjustWindowRectEx(&rect, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), FALSE, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)));
    SetWindowPos(window, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const fs::path runDirectory = AE_TEST_EDITOR_RUN_DIR;
  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  const fs::path captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  const std::map<std::string, std::string> runBefore = Inventory(runDirectory);
  EXPECT_TRUE(runBefore.count("Content/Fonts/Relidux.otf") == 1 && runBefore.count("EditorAssets/Fonts/Roboto-Medium.ttf") == 1);

  const TestSupport::TempWorkspace workspace("ae_editor_frame");
  const fs::path home = workspace.Root() / "editor-home"; // todavía no existe: primer arranque con la carpeta vacía

  // 1. Primer arranque: carpeta del editor nueva, distribución predeterminada y un solo cursor, el del motor.
  Placement defaultConsole, defaultAlpha, defaultBeta; // la predeterminada, para compararla al restablecer
  {
    Session session(home, captures);
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(fs::is_directory(home / "layouts"));
    EXPECT_TRUE(session.App().Persistent());

    const ImVec2 display = session.Display();
    EXPECT_TRUE(Near(display.x, 1280.f) && Near(display.y, 720.f));
    const Placement console = session.Where("console"), alpha = session.Where("alpha"), beta = session.Where("beta");
    defaultConsole = console;
    defaultAlpha = alpha;
    defaultBeta = beta;
    EXPECT_TRUE(console.shown && console.docked && console.inDockSpace && Near(console.min.x, 0.f) && Near(console.max.x, display.x));
    EXPECT_TRUE(alpha.shown && alpha.docked && Near(alpha.min.x, 0.f) && alpha.max.y <= console.min.y + 1.5f);
    EXPECT_TRUE(beta.shown && beta.docked && Near(beta.max.x, display.x) && beta.max.y <= console.min.y + 1.5f);
    EXPECT_FALSE(session.App().IsPanelOpen("preferences")); // se abre a petición, no por defecto
    const AeEditor::DockLayout::Central central = AeEditor::DockLayout::DescribeCentral(session.App().DockSpace());
    EXPECT_TRUE(central.exists && central.empty && central.min.x >= alpha.max.x - 1.5f && central.max.x <= beta.min.x + 1.5f);
    session.Capture("01-primer-arranque");

    // El cursor que pone la ventana no es la flecha de Windows: es la imagen del motor, con su tamaño y su punta (R29).
    const AeEditor::CursorImage *image = session.App().Cursor();
    EXPECT_TRUE(image != nullptr);
    const CursorProbe own = ProbeCursor(session.Window());
    EXPECT_TRUE(own.handle != nullptr && !own.arrow);
    if (image != nullptr) {
      EXPECT_TRUE(own.width == static_cast<int>(image->size.x) && own.height == static_cast<int>(image->size.y));
      EXPECT_TRUE(own.hotspotX == static_cast<int>(image->hotspot.x) && own.hotspotY == static_cast<int>(image->hotspot.y));
    }
    EXPECT_FALSE(ImGui::GetIO().MouseDrawCursor); // el editor no dibuja ninguno más

    // El ratón por un panel, por un divisor y por el borde: llega traducido y el cursor no cambia de forma (R22).
    const ImVec2 divider(alpha.max.x + 1.f, (alpha.min.y + alpha.max.y) * 0.5f);
    for (const ImVec2 point : {Center(console), divider, ImVec2(0.f, display.y * 0.5f), ImVec2(display.x - 1.f, display.y - 1.f)}) {
      session.Move(point, 3);
      const ImVec2 seen = ImGui::GetIO().MousePos;
      EXPECT_TRUE(Near(seen.x, std::round(point.x), 0.5f) && Near(seen.y, std::round(point.y), 0.5f));
      EXPECT_TRUE(ProbeCursor(session.Window()).handle == own.handle);
    }
    session.Move(divider, 10); // Dear ImGui resalta un divisor tras unas centésimas con el ratón encima
    EXPECT_TRUE(ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeEW); // pediría la flecha de redimensionar: el editor no la pone
    EXPECT_TRUE(ProbeCursor(session.Window()).handle == own.handle);
    // Fuera del área cliente manda Windows: en el marco de la ventana pone su propia flecha de redimensionar.
    EXPECT_TRUE(ProbeCursor(session.Window(), HTLEFT).handle != own.handle);
    EXPECT_TRUE(ProbeCursor(session.Window()).handle == own.handle);

    // 2. Acoplar un panel en las cinco zonas de otro: izquierda, derecha, arriba, abajo y, en el centro, como pestaña.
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
      EXPECT_TRUE(moved.docked && moved.min.x >= target.max.x - 3.f && Near(moved.max.x, display.x) && Near(moved.min.y, target.min.y));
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
      EXPECT_TRUE(SameRect(moved, beta)); // el grupo ocupa el sitio que tenía el panel de destino
      session.Capture("04-en-pestanas");
    }

    // Dejarlo flotante: se suelta lejos de cualquier casilla y queda encima de los demás, donde se soltó.
    const ImVec2 freeSpot(central.min.x + 140.f, central.min.y + 110.f);
    session.Drag(Handle(session.Where("alpha")), [freeSpot] { return freeSpot; });
    const Placement floating = session.Where("alpha");
    EXPECT_TRUE(floating.shown && !floating.docked && Inside(floating, display));
    EXPECT_TRUE(freeSpot.x >= floating.handleMin.x && freeSpot.x <= floating.handleMax.x && freeSpot.y >= floating.handleMin.y - 1.f && freeSpot.y <= floating.handleMax.y + 1.f);
    EXPECT_TRUE(SameRect(session.Where("beta"), beta)); // el otro panel recupera su sitio
    session.Capture("05-flotante");

    // Cerrarlo y reabrirlo desde el menú Ventana: vuelve donde estaba, flotante o acoplado.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.alpha"));
    EXPECT_TRUE(!session.App().IsPanelOpen("alpha") && !session.Where("alpha").shown);
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.alpha"));
    EXPECT_TRUE(session.App().IsPanelOpen("alpha") && SameRect(session.Where("alpha"), floating) && !session.Where("alpha").docked);

    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.beta"));
    EXPECT_FALSE(session.Where("beta").shown);
    EXPECT_TRUE(Near(AeEditor::DockLayout::DescribeCentral(session.App().DockSpace()).max.x, display.x)); // el centro ocupa el hueco
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.panel.beta"));
    EXPECT_TRUE(session.Where("beta").docked && SameRect(session.Where("beta"), beta) && session.Where("beta").node == beta.node);

    // 3. Una distribución propia, guardada con nombre desde el menú y escribiendo con tilde.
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

    // Otra, confirmando con la tecla Intro en lugar del botón: el teclado llega por la tabla de teclas.
    session.App().SetPanelOpen("beta", false);
    session.Frames(4);
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.save"));
    session.Type(L"Sin panel derecho");
    session.PressEnter();
    session.Frames(4);
    EXPECT_TRUE(fs::is_regular_file(home / "layouts" / "sin-panel-derecho.json"));
    session.App().SetPanelOpen("beta", true);
    session.Frames(4);
  }

  // Lo que había al cerrar: la distribución «Depuración», con Alfa en pestaña junto a la Consola.
  Placement savedConsole, savedAlpha, savedBeta;
  {
    Session session(home, captures);
    EXPECT_TRUE(session.Start());
    savedConsole = session.Where("console");
    savedAlpha = session.Where("alpha");
    savedBeta = session.Where("beta");
    // Cerrar y reabrir: la sesión se recupera sola, sin pedirlo.
    EXPECT_TRUE(savedAlpha.docked && savedAlpha.node == savedConsole.node && savedConsole.tabs == 2);
    EXPECT_TRUE(SameRect(savedConsole, defaultConsole) && SameRect(savedBeta, defaultBeta));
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

    // Espacios de trabajo: Depuración abre además el panel que solo le pertenece a él, en pestaña con su vecino de zona.
    EXPECT_FALSE(session.App().IsPanelOpen("gamma"));
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.workspace") && session.Click("menu.window.workspace.debug"));
    EXPECT_TRUE(session.App().CurrentWorkspace() == AeEditor::Workspace::Debug && session.App().IsPanelOpen("gamma"));
    EXPECT_TRUE(session.Where("gamma").docked && session.Where("gamma").node == session.Where("alpha").node && session.Where("alpha").tabs == 2);
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("beta"), defaultBeta));
    session.Capture("09b-espacio-de-trabajo-depuracion");
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.workspace") && session.Click("menu.window.workspace.general"));
    EXPECT_TRUE(session.App().CurrentWorkspace() == AeEditor::Workspace::General && !session.App().IsPanelOpen("gamma") && session.Where("alpha").tabs == 1);

    // La otra distribución guardada recordaba un panel cerrado.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.load") && session.Click("menu.window.load.Sin panel derecho"));
    session.Frames(6);
    EXPECT_FALSE(session.App().IsPanelOpen("beta"));
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.reset"));

    // 4. Reducir la ventana al mínimo: no baja de su tamaño mínimo y ningún panel queda fuera del área visible.
    const HWND window = session.Window();
    session.Drag(Handle(session.Where("alpha")), [] { return ImVec2(900.f, 300.f); }); // un panel flotante, lejos de la esquina
    EXPECT_FALSE(session.Where("alpha").docked);
    SetClientSize(window, 240, 160);
    session.Frames(8);
    const sf::Vector2u smallest = ClientSize(window);
    EXPECT_TRUE(smallest.x >= 800 && smallest.x < 900 && smallest.y >= 500 && smallest.y < 600);
    ImVec2 display = session.Display();
    EXPECT_TRUE(Near(display.x, static_cast<float>(smallest.x)) && Near(display.y, static_cast<float>(smallest.y)));
    EXPECT_TRUE(Inside(session.Where("console"), display) && Inside(session.Where("beta"), display));
    const Placement squeezed = session.Where("alpha"); // el flotante se recoloca: su título sigue al alcance del ratón
    EXPECT_TRUE(squeezed.shown && squeezed.handleMin.x < display.x - 8.f && squeezed.handleMin.y < display.y - 8.f && squeezed.handleMax.x > 8.f && squeezed.handleMax.y > 8.f);
    session.Capture("10-tamano-minimo");

    // Maximizarla: el editor ocupa el área nueva y los paneles acoplados se reparten el espacio.
    session.Maximize();
    EXPECT_TRUE(IsZoomed(window) != 0);
    const sf::Vector2u largest = ClientSize(window);
    display = session.Display();
    EXPECT_TRUE(largest.x > smallest.x && largest.y > smallest.y && Near(display.x, static_cast<float>(largest.x)) && Near(display.y, static_cast<float>(largest.y)));
    EXPECT_TRUE(Near(session.Where("console").max.x, display.x) && Near(session.Where("beta").max.x, display.x) && Inside(session.Where("alpha"), display));
    session.Capture("11-maximizada");

    // Minimizada con el mismo mensaje que su botón: sigue viva sin dibujar y conserva su tamaño; al restaurarla, vuelve maximizada.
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

    // 5. Preferencias: el panel se abre desde Editar y la escala del texto se cambia con el ratón.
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
    session.Capture("12-escala-del-texto");
    const nlohmann::json written = nlohmann::json::parse(ReadBytes(home / "preferences.json"), nullptr, false);
    EXPECT_TRUE(written.is_object() && Near(written.value("textScale", 0.f), scaled, 0.001f)); // se guardó al aplicarla
    EXPECT_TRUE(session.Click("preferences.defaults"));
    session.Frames(4);
    EXPECT_NEAR(session.App().Scale(), 1.f, 0.0001);
    EXPECT_TRUE(session.App().Cursor() != nullptr && session.App().Cursor()->size == cursorBefore);

    // Acerca de: nombra las dos fuentes y la licencia de la de interfaz (R26).
    EXPECT_TRUE(session.Click("menu.help") && session.Click("menu.help.about"));
    session.Capture("13-acerca-de");
    EXPECT_TRUE(session.Click("about.close"));

    // Se cierra maximizada: la siguiente sesión debe abrir igual.
    session.Maximize();
    EXPECT_TRUE(session.Close());
  }

  // 6. Archivos dañados: se diagnostican, no se sobrescriben y el editor arranca con la distribución predeterminada.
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
  {
    Session session(home, captures);
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(IsZoomed(session.Window()) == 0); // la sesión no se pudo leer: tampoco su ventana maximizada
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("alpha"), defaultAlpha) && SameRect(session.Where("beta"), defaultBeta));
    EXPECT_NEAR(session.App().Scale(), 1.f, 0.0001);
    EXPECT_TRUE(Diagnostics(session.App(), "session.json") >= 1 && Diagnostics(session.App(), "preferences.json") >= 1 && Diagnostics(session.App(), "rota.json") >= 1);
    // Arrancar no tocó ninguno de los tres.
    EXPECT_TRUE(ReadBytes(home / "session.json") == brokenSession && ReadBytes(home / "layouts" / "rota.json") == brokenLayout && ReadBytes(home / "preferences.json") == brokenPreferences);
    session.Capture("14-arranque-con-archivos-danados");

    // La distribución dañada se ve en el menú, pero no se puede cargar; guardar otra con su mismo nombre no la pisa.
    EXPECT_TRUE(session.Click("menu.window") && session.Click("menu.window.load"));
    EXPECT_FALSE(session.App().Probe().Find("menu.window.load.Rota").has_value());
    EXPECT_TRUE(session.App().Probe().Find("menu.window.load.Depuraci\xC3\xB3n").has_value());
    session.Capture("15-distribucion-danada-en-el-menu");
    EXPECT_TRUE(session.Click("menu.window")); // cierra el menú
    EXPECT_TRUE(static_cast<bool>(session.App().SaveLayoutAs("Rota")));
    EXPECT_TRUE(ReadBytes(home / "layouts" / "rota.json") == brokenLayout && fs::is_regular_file(home / "layouts" / "rota-2.json"));

    // Cambiar una preferencia obliga a escribir: el archivo ilegible se aparta entero antes.
    session.App().PreferencesState().SetTextScale(1.25f);
    session.Frames(4);
    EXPECT_NEAR(session.App().Scale(), 1.25f, 0.0001);
    EXPECT_TRUE(ReadBytes(home / "preferences.damaged-1.json") == brokenPreferences);
    EXPECT_TRUE(session.Close());
  }
  // Al salir se guardó la sesión nueva, y la ilegible sigue entera con otro nombre.
  EXPECT_TRUE(ReadBytes(home / "session.damaged-1.json") == brokenSession);
  EXPECT_TRUE(nlohmann::json::parse(ReadBytes(home / "session.json"), nullptr, false).is_object());
  EXPECT_TRUE(ReadBytes(home / "layouts" / "rota.json") == brokenLayout);

  // La escala elegida se recuerda en la sesión siguiente.
  {
    Session session(home, captures);
    EXPECT_TRUE(session.Start());
    EXPECT_NEAR(session.App().Scale(), 1.25f, 0.0001);
    EXPECT_TRUE(Diagnostics(session.App(), "session.json") == 0 && Diagnostics(session.App(), "preferences.json") == 0); // ya no hay nada dañado que avisar
    EXPECT_TRUE(session.Close());
  }

  // Con la carpeta del editor ya creada pero vacía arranca como la primera vez: la predeterminada y nada que avisar.
  const fs::path emptyHome = workspace.Root() / "editor-home-vacia";
  fs::create_directories(emptyHome);
  {
    Session session(emptyHome, captures);
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(session.App().Persistent());
    EXPECT_TRUE(SameRect(session.Where("console"), defaultConsole) && SameRect(session.Where("alpha"), defaultAlpha) && SameRect(session.Where("beta"), defaultBeta));
    EXPECT_TRUE(session.App().Console().Filtered({AeEditor::LogLevel::Warning, ""}).empty());
    EXPECT_NEAR(session.App().Scale(), 1.f, 0.0001);
    EXPECT_TRUE(session.Close());
  }
  EXPECT_TRUE(fs::is_directory(emptyHome / "layouts") && fs::is_regular_file(emptyHome / "session.json"));

  // En segundo plano, sin foco y sin el ratón encima, el editor no dibuja al ritmo de la pantalla: cada frame dura 40 ms o más.
  {
    Session session(emptyHome, captures, false);
    EXPECT_TRUE(session.Start());
    sf::Clock clock;
    session.Frames(10);
    const float idle = static_cast<float>(clock.restart().asMilliseconds()) / 10.f;
    session.Move(ImVec2(400.f, 300.f), 1); // con el ratón encima vuelve el ritmo normal, aunque siga sin foco
    clock.restart();
    session.Frames(10);
    const float hovered = static_cast<float>(clock.getElapsedTime().asMilliseconds()) / 10.f;
    std::printf("frame en segundo plano: %.1f ms; con el raton encima: %.1f ms\n", static_cast<double>(idle), static_cast<double>(hovered));
    EXPECT_TRUE(idle >= 38.f);
    EXPECT_TRUE(hovered < 30.f);
    EXPECT_TRUE(session.Close());
  }

  // Sin carpeta del editor arranca igual, con la predeterminada, y no guarda nada.
  {
    Session session(fs::path(), captures);
    EXPECT_TRUE(session.Start());
    EXPECT_FALSE(session.App().Persistent());
    EXPECT_TRUE(session.Where("console").docked && SameRect(session.Where("console"), defaultConsole));
    EXPECT_FALSE(static_cast<bool>(session.App().SaveLayoutAs("No se guarda")));
    EXPECT_TRUE(session.Close());
  }

  // Todas las escrituras cayeron en la carpeta del editor: el directorio de ejecución y el de trabajo siguen igual.
  EXPECT_TRUE(Inventory(runDirectory) == runBefore);
  std::vector<std::string> inWorkspace;
  for (const fs::directory_entry &entry : fs::directory_iterator(workspace.Root())) {
    inWorkspace.push_back(AeProject::Text::PathToUtf8(entry.path().filename()));
  }
  std::sort(inWorkspace.begin(), inWorkspace.end());
  EXPECT_TRUE(inWorkspace == (std::vector<std::string>{"Content", "editor-home", "editor-home-vacia"}));

  return TestSupport::Result();
}
