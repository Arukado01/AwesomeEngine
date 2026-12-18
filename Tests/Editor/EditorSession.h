#pragma once

// Sesión del editor manejada por una prueba de integración, solo en Windows. Publica mensajes de ratón y de teclado en
// las ventanas del propio editor: Windows los entrega, SFML los convierte y el editor los traduce.
// No pide el foco, no mueve el ratón de quien usa el equipo y descarta su ratón y su teclado.
#include "Editor/DockLayout.h"
#include "Editor/EditorApp.h"
#include "ProjectGenerator/Text.h"
#include "Viewports.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/OpenGL.hpp>

#include <imgui.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace EditorTest {
  namespace fs = std::filesystem;
  using AeEditor::DockSlot;
  using AeEditor::DockLayout::Placement;

  inline constexpr float FRAME_SECONDS = 1.f / 60.f; // tiempo que la prueba hace avanzar a Dear ImGui en cada frame
  inline constexpr int CLICK_GAP = 24; // frames entre dos clics: más que el intervalo de doble clic (0,3 s)

  inline std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  inline void WriteBytes(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  // Nombre, tamaño y fecha de cada archivo de una carpeta: para comprobar que el editor no escribe donde no debe.
  inline std::map<std::string, std::string> Inventory(const fs::path &root) {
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

  // Panel suelto con un botón y un campo de texto: comprueba que un panel recibe clics y teclado, esté donde esté.
  class ProbePanel final : public AeEditor::EditorPanel {
  private:
    AeEditor::PanelInfo info_{"probe", "Sonda", DockSlot::Floating, AeEditor::EVERY_WORKSPACE, ImVec2(200.f, 120.f)};

  public:
    int presses = 0; // pulsaciones del botón
    char note[64] = ""; // lo escrito en el campo
    float fontSize = 0.f; // tamaño del texto con el que se dibujó el panel en el último frame
    ImGuiID viewport = 0; // viewport en el que se dibujó
    bool tooltip = false; // mostrar una ayuda emergente con el ratón sobre el botón

    const AeEditor::PanelInfo &Info() const override { return info_; }
    void Draw(AeEditor::PanelContext &context) override {
      fontSize = ImGui::GetFontSize();
      viewport = ImGui::GetWindowViewport()->ID;
      ImGui::TextUnformatted("Arrástrame fuera de la ventana.");
      if (ImGui::Button("Contar")) {
        ++presses;
      }
      if (tooltip && ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Ayuda que sobresale del panel: ¿se ve encima?");
      }
      context.probe.MarkLastItem("probe.button");
      ImGui::SameLine();
      ImGui::Text("%d", presses);
      ImGui::SetNextItemWidth(160.f * context.scale);
      ImGui::InputText("Nota", note, sizeof(note));
      context.probe.MarkLastItem("probe.note");
    }
  };

  // El cursor que pone una ventana cuando el sistema le pregunta, como al mover el ratón sobre ella.
  struct CursorProbe {
    HCURSOR handle = nullptr;
    bool arrow = false; // es la flecha de Windows
    int hotspotX = 0, hotspotY = 0, width = 0, height = 0;
  };

  // Marca de los mensajes de ratón que publica la prueba; los del ratón real de quien usa el equipo no la llevan.
  inline constexpr WPARAM TEST_MOUSE_MARK = 0x00010000;

  // Gancho de la cola del hilo de la prueba: anula los mensajes de ratón sin la marca antes de que SFML los vea.
  // Durante un arrastre, Windows manda a la ventana con la captura cualquier movimiento del ratón real, esté donde esté.
  // SFML suelta la captura al ver uno sin botón, y los movimientos siguientes de la prueba se perdían fuera de las ventanas.
  inline LRESULT CALLBACK DropRealMouse(int code, WPARAM removal, LPARAM data) {
    if (code == HC_ACTION) {
      MSG *message = reinterpret_cast<MSG *>(data);
      const UINT id = message->message;
      const bool mouse = (id >= WM_MOUSEFIRST && id <= WM_MOUSELAST) || (id >= WM_NCMOUSEMOVE && id <= WM_NCXBUTTONDBLCLK) ||
                         (id >= WM_NCMOUSEHOVER && id <= WM_MOUSELEAVE);
      if (mouse && (message->wParam & TEST_MOUSE_MARK) == 0) {
        message->message = WM_NULL;
      }
    }
    return CallNextHookEx(nullptr, code, removal, data);
  }

  inline CursorProbe ProbeCursor(HWND window, WORD hitTest = HTCLIENT) {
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

  struct SessionOptions {
    fs::path home; // carpeta del editor; vacía: no guarda nada
    fs::path captures; // carpeta de capturas; vacía: no se guardan
    bool focus = true; // fija si el editor se cree activo, para no depender de qué ventana tenga el foco real
    bool viewports = true; // los paneles pueden salir de la principal, si el build lo admite
    bool verticalSync = false; // la principal espera a la pantalla como en el editor real; las demás pruebas no esperan
    sf::Vector2i position{60, 60}; // esquina de la ventana principal
    bool showProjects = false; // arranca como AwesomeEditor: solo con el gestor de proyectos
    fs::path root; // arranca como el editor de esa raíz (<proyecto>_editor): abierta, sin el gestor y con su sesión aparte
    AeEditor::GameViewFactory game; // con root: el motor de la vista de juego, con las escenas que enlace la prueba
    std::string project; // con root: su proyecto de CMake, el único target que compila «Compilar»
    unsigned long manager = 0; // con root: el proceso del gestor que lo lanzó; vivo, permite «Compilar y reabrir»
    std::function<bool(const fs::path &file, int line)> openFile; // en lugar del editor de código: la prueba anota lo que se abriría
    std::function<std::optional<fs::path>(const std::string &title)> pickFile; // en lugar del selector del sistema: la prueba elige
    std::function<void(AeEditor::BuildSettings &)> adjustBuild; // retoca cada compilación: el simulador, otro PATH o dependencias
    fs::path samplesManifest; // en lugar del manifiesto de muestras del motor: un remoto local
    std::function<void(AeEditor::SampleSettings &)> adjustSamples; // retoca cada descarga de muestras
    std::function<void(AeEditor::EditorApp &)> panels; // registra los paneles de la prueba; vacío: los del editor y tres de muestra
    std::function<void(const std::string &)> copyText; // en lugar del portapapeles: el del usuario no se toca
  };

  // Una sesión del editor manejada por la prueba. Cada acción publica un mensaje y deja correr frames.
  // Los puntos son coordenadas de Dear ImGui: las del área cliente con una ventana y las de la pantalla con varias.
  class Session {
  private:
    enum class Expect { None, Move, Press, Release };

    SessionOptions options_;
    std::unique_ptr<AeEditor::EditorApp> app_;
    HWND window_ = nullptr; // la ventana principal
    Expect expect_ = Expect::None; // el evento de ratón que corresponde al último mensaje publicado
    HWND expectWindow_ = nullptr; // la ventana a la que se publicó
    sf::Vector2i expectAt_; // en el área cliente de esa ventana
    std::u32string expectText_; // caracteres publicados que todavía no han llegado como eventos
    HWND textWindow_ = nullptr; // la ventana a la que se publican los caracteres
    bool expectEnter_ = false; // se publicó la tecla Intro
    std::optional<sf::Keyboard::Scan> expectKey_; // otra tecla publicada: su pulsación y su suelta cuentan
    bool held_ = false; // la prueba mantiene pulsado el botón izquierdo
    int lost_ = 0; // mensajes que no llegaron a ninguna ventana del editor
    std::optional<AeEditor::ScreenRect> confined_; // donde el editor habría encerrado el ratón; vacío si lo soltó
    int confineCalls_ = 0; // veces que el editor encerró o soltó el ratón
    HWND userWindow_ = nullptr; // la ventana que tenía el foco antes de abrir el editor
    HHOOK realMouse_ = nullptr; // el gancho que deja fuera el ratón real mientras dura la sesión

    static std::uintptr_t Id(HWND window) { return reinterpret_cast<std::uintptr_t>(window); }

    // Solo cuenta el evento que corresponde al mensaje que publicó la prueba: el ratón real que pase por la ventana, no.
    bool Accept(std::uintptr_t window, const sf::Event &event) const {
      if (const auto *moved = event.getIf<sf::Event::MouseMoved>()) {
        return expect_ != Expect::None && window == Id(expectWindow_) && moved->position == expectAt_;
      }
      if (const auto *pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
        return expect_ == Expect::Press && window == Id(expectWindow_) && pressed->button == sf::Mouse::Button::Left && pressed->position == expectAt_;
      }
      if (const auto *released = event.getIf<sf::Event::MouseButtonReleased>()) {
        return expect_ == Expect::Release && window == Id(expectWindow_) && released->button == sf::Mouse::Button::Left && released->position == expectAt_;
      }
      // Del teclado solo cuenta, y en su orden, lo que publicó la prueba: lo que teclee quien usa el equipo se descarta.
      if (const auto *text = event.getIf<sf::Event::TextEntered>()) {
        if (window != Id(textWindow_)) {
          return false;
        }
        return expectEnter_ ? text->unicode == U'\r' : !expectText_.empty() && text->unicode == expectText_.front();
      }
      if (const auto *pressed = event.getIf<sf::Event::KeyPressed>()) {
        return window == Id(textWindow_) &&
               ((expectEnter_ && pressed->code == sf::Keyboard::Key::Enter) || (expectKey_ && pressed->scancode == *expectKey_));
      }
      if (const auto *released = event.getIf<sf::Event::KeyReleased>()) {
        return window == Id(textWindow_) &&
               ((expectEnter_ && released->code == sf::Keyboard::Key::Enter) || (expectKey_ && released->scancode == *expectKey_));
      }
      return false; // entradas y salidas del ratón, rueda, foco: nada de eso lo publica la prueba
    }

    // Lo aceptado deja de esperarse: el mismo carácter tecleado después por el usuario ya no pasa.
    void Consumed(const sf::Event &event) {
      if (const auto *text = event.getIf<sf::Event::TextEntered>(); text != nullptr && !expectEnter_ && !expectText_.empty()) {
        expectText_.erase(expectText_.begin());
      }
    }

    // La ventana a la que Windows entregaría el ratón: la que lo tiene capturado o, si ninguna, la del editor más arriba en
    // ese punto, saltando las que responden «transparente». nullptr si debajo no hay ninguna del editor: el mensaje no le llega.
    // Con una sola ventana, siempre la principal: la prueba la maneja igual que el editor de una sola ventana.
    HWND TargetFor(ImVec2 at) const {
      if (!app_->ViewportsActive()) {
        return window_;
      }
      if (const HWND capture = GetCapture(); capture != nullptr) {
        return AeEditor::Viewports::ViewportOf(Id(capture)) != nullptr ? capture : nullptr;
      }
      if (const ImGuiViewport *viewport = AeEditor::Viewports::ViewportAt(at, true)) {
        return reinterpret_cast<HWND>(AeEditor::Viewports::WindowOf(*viewport));
      }
      return nullptr;
    }

    void Post(Expect expect, UINT message, ImVec2 at) {
      const HWND target = TargetFor(at);
      if (target == nullptr) {
        expect_ = Expect::None; // el ratón está sobre otra aplicación o el escritorio
        ++lost_;
        return;
      }
      const ImVec2 origin = AeEditor::Viewports::ClientOrigin(Id(target));
      expect_ = expect;
      expectWindow_ = target;
      expectAt_ = {static_cast<int>(std::lround(at.x - origin.x)), static_cast<int>(std::lround(at.y - origin.y))};
      const WPARAM keys = ((held_ || expect == Expect::Press) ? MK_LBUTTON : 0) | TEST_MOUSE_MARK;
      PostMessageW(target, message, keys, MAKELPARAM(static_cast<WORD>(static_cast<short>(expectAt_.x)), static_cast<WORD>(static_cast<short>(expectAt_.y))));
    }

  public:
    explicit Session(SessionOptions options) : options_(std::move(options)) {
      realMouse_ = SetWindowsHookExW(WH_GETMESSAGE, DropRealMouse, nullptr, GetCurrentThreadId()); // antes de crear ninguna ventana
      AeEditor::EditorOptions editor;
      editor.home = options_.home;
      editor.runDirectory = AE_TEST_EDITOR_RUN_DIR;
      editor.windowSize = {1280, 720};
      editor.windowPosition = options_.position;
      editor.verticalSync = options_.verticalSync; // salvo que la prueba lo pida, no espera a la pantalla
      editor.viewports = options_.viewports;
      editor.showProjects = options_.showProjects;
      editor.root = options_.root;
      editor.game = options_.game;
      editor.project = options_.project;
      editor.manager = options_.manager;
      editor.openFile = options_.openFile;
      editor.pickFile = options_.pickFile;
      editor.adjustBuild = options_.adjustBuild;
      editor.samplesManifest = options_.samplesManifest;
      editor.adjustSamples = options_.adjustSamples;
      editor.copyText = options_.copyText ? options_.copyText : [](const std::string &) {}; // una prueba nunca escribe en el portapapeles real
      editor.focus = options_.focus;
      editor.fixedDelta = FRAME_SECONDS;
      editor.probeWidgets = true;
      editor.realMouse = false;
      editor.activateWindows = false;
      // Encerrar el ratón se anota y no se hace: el de quien usa el equipo nunca queda atrapado por una prueba.
      editor.confineCursor = [this](const std::optional<AeEditor::ScreenRect> &area) {
        confined_ = area;
        ++confineCalls_;
      };
      editor.acceptEvent = [this](std::uintptr_t window, const sf::Event &event) {
        const bool accepted = Accept(window, event);
        if (accepted) {
          Consumed(event);
        }
        return accepted;
      };
      app_ = std::make_unique<AeEditor::EditorApp>(std::move(editor));
      if (options_.panels) {
        options_.panels(*app_);
      } else {
        AeEditor::AddBuiltinPanels(*app_);
        app_->AddPanel(std::make_unique<SamplePanel>("alpha", "Alfa", DockSlot::Left));
        app_->AddPanel(std::make_unique<SamplePanel>("beta", "Beta", DockSlot::Right));
        app_->AddPanel(std::make_unique<SamplePanel>("gamma", "Gamma", DockSlot::Left, AeEditor::WorkspaceBit(AeEditor::Workspace::Debug)));
      }
    }

    ~Session() {
      app_.reset(); // el editor se cierra con el gancho todavía puesto: su último bombeo tampoco ve el ratón real
      if (realMouse_ != nullptr) {
        UnhookWindowsHookEx(realMouse_);
      }
    }
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    bool Start() {
      userWindow_ = GetForegroundWindow();
      if (!app_->Start()) {
        return false;
      }
      window_ = app_->Window().getNativeHandle();
      textWindow_ = window_;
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
    int Lost() const { return lost_; } // mensajes de ratón que Windows habría entregado a otra aplicación
    const std::optional<AeEditor::ScreenRect> &Confined() const { return confined_; } // el rectángulo de pantalla, sin encerrar nada
    int ConfineCalls() const { return confineCalls_; }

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

    // Ejecuta algo dentro del próximo frame, después de ImGui::NewFrame, y deja correr ese frame.
    void Run(std::function<void()> task, int frames = 1) {
      app_->Defer(std::move(task));
      Frames(frames);
    }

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
      Post(Expect::Release, WM_LBUTTONUP, at);
      held_ = false;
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

    // Doble clic sobre un control marcado: dos pulsaciones seguidas, dentro del intervalo de doble clic (0,3 s).
    bool DoubleClick(const std::string &probe) {
      const std::optional<AeEditor::UiRect> rect = app_->Probe().Find(probe);
      if (!rect) {
        std::fprintf(stderr, "control no visible: %s\n", probe.c_str());
        return false;
      }
      const ImVec2 at = rect->Center();
      Move(at, 3);
      Press(at);
      Release(at);
      Press(at);
      Release(at);
      Frames(CLICK_GAP);
      return true;
    }

    // Arrastre: pulsa en from, lleva el ratón paso a paso hasta el punto que diga aim, espera sobre él y suelta.
    // aim se vuelve a preguntar en cada paso: la distribución cambia mientras se arrastra un panel. holding mira el arrastre antes de soltar.
    void Drag(ImVec2 from, const std::function<ImVec2()> &aim, const std::function<void(ImVec2)> &holding = nullptr, int steps = 18) {
      Move(from, 3);
      Press(from);
      ImVec2 at = from;
      for (int step = 1; step <= steps; ++step) {
        const ImVec2 target = aim();
        const float t = 1.f / static_cast<float>(steps - step + 1); // la fracción que queda por recorrer en este paso
        at = ImVec2(std::round(at.x + (target.x - at.x) * t), std::round(at.y + (target.y - at.y) * t));
        Move(at);
      }
      for (int hold = 0; hold < 6; ++hold) {
        at = aim();
        Move(at);
      }
      if (holding) {
        holding(at);
      }
      Release(at);
      Frames(CLICK_GAP);
    }

    // Texto del plano básico (sin pares sustitutos): cada carácter es un mensaje WM_CHAR, como al teclear.
    void Type(const std::wstring &text, HWND target = nullptr) {
      textWindow_ = target != nullptr ? target : window_;
      for (const wchar_t character : text) {
        expectText_.push_back(static_cast<char32_t>(character));
        PostMessageW(textWindow_, WM_CHAR, static_cast<WPARAM>(character), 1);
        Frames(2);
      }
      expectText_.clear();
      textWindow_ = window_;
    }

    void PressEnter() {
      constexpr UINT scanCode = 0x1C; // el código de la tecla Intro del teclado principal
      textWindow_ = window_;
      expectEnter_ = true;
      PostMessageW(window_, WM_KEYDOWN, VK_RETURN, static_cast<LPARAM>(1u | (scanCode << 16)));
      Frames(2);
      PostMessageW(window_, WM_KEYUP, VK_RETURN, static_cast<LPARAM>(1u | (scanCode << 16) | (1u << 30) | (1u << 31)));
      Frames(2);
      expectEnter_ = false;
    }

    // Una tecla publicada en la principal; Mayús y Alt van en la tabla de teclado de este hilo, la que lee SFML, y luego se restaura.
    void Key(UINT virtualKey, sf::Keyboard::Scan key, bool shift = false, bool alt = false, int presses = 1) {
      const UINT scanCode = MapVirtualKeyW(virtualKey, MAPVK_VK_TO_VSC);
      BYTE saved[256] = {};
      GetKeyboardState(saved);
      BYTE state[256] = {};
      std::copy(std::begin(saved), std::end(saved), std::begin(state));
      state[VK_SHIFT] = state[VK_LSHIFT] = shift ? 0x80 : 0;
      state[VK_MENU] = state[VK_LMENU] = alt ? 0x80 : 0;
      SetKeyboardState(state);
      textWindow_ = window_;
      expectKey_ = key;
      for (int press = 0; press < presses; ++press) {
        const LPARAM previous = press > 0 ? static_cast<LPARAM>(1u << 30) : 0; // la tecla ya estaba abajo: una repetición
        PostMessageW(window_, WM_KEYDOWN, virtualKey, static_cast<LPARAM>(1u | (scanCode << 16)) | previous);
        Frames(2);
      }
      PostMessageW(window_, WM_KEYUP, virtualKey, static_cast<LPARAM>(1u | (scanCode << 16) | (1u << 30) | (1u << 31)));
      Frames(2);
      expectKey_.reset();
      SetKeyboardState(saved);
      // Después se sueltan Mayús y Alt, como en un teclado: Dear ImGui toma los modificadores del último evento de tecla.
      if (shift) {
        ReleaseModifier(VK_SHIFT, sf::Keyboard::Scan::LShift);
      }
      if (alt) {
        ReleaseModifier(VK_MENU, sf::Keyboard::Scan::LAlt);
      }
    }

    // La suelta de un modificador, ya fuera de la tabla de teclado: sin ella, cada clic siguiente sería un Mayús+clic.
    void ReleaseModifier(UINT virtualKey, sf::Keyboard::Scan key) {
      const UINT scanCode = MapVirtualKeyW(virtualKey, MAPVK_VK_TO_VSC);
      textWindow_ = window_;
      expectKey_ = key;
      PostMessageW(window_, WM_KEYUP, virtualKey, static_cast<LPARAM>(1u | (scanCode << 16) | (1u << 30) | (1u << 31)));
      Frames(2);
      expectKey_.reset();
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
    Placement Projects() const { return AeEditor::DockLayout::Describe("###AeProjects"); } // la ventana del gestor de proyectos
    std::string WindowName(const char *panel) const { return app_->PanelWindow(panel); }

    ImVec2 Display() const { return ImGui::GetIO().DisplaySize; }
    ImVec2 Origin() const { return ImGui::GetMainViewport()->Pos; } // esquina del área cliente principal en coordenadas de Dear ImGui

    // La ventana del sistema donde vive un panel; la principal si no tiene una propia.
    HWND WindowOf(const Placement &placement) const {
      if (const ImGuiViewport *viewport = ImGui::FindViewportByID(placement.viewport)) {
        if (const std::uintptr_t window = AeEditor::Viewports::WindowOf(*viewport); window != 0) {
          return reinterpret_cast<HWND>(window);
        }
      }
      return window_;
    }

    // Guarda lo último que se presentó en la ventana principal. Solo si la prueba recibió una carpeta para las capturas.
    void Capture(const std::string &name) {
      if (!options_.captures.empty()) {
        (void)Screen(name);
      }
    }

    // Lo último que se presentó en la ventana principal, para mirar sus píxeles; con nombre y carpeta, también se guarda.
    sf::Image Screen(const std::string &name = {}) {
      Frames(3); // el frame que se lee ya refleja el estado estable
      sf::RenderWindow &window = app_->Window();
      if (!window.setActive(true)) {
        return {};
      }
      glReadBuffer(GL_FRONT); // lo presentado; el búfer trasero queda indefinido tras display()
      sf::Texture texture(window.getSize());
      texture.update(window);
      glReadBuffer(GL_BACK);
      sf::Image image = texture.copyToImage();
      if (!name.empty() && !options_.captures.empty()) {
        (void)image.saveToFile(options_.captures / (name + ".png"));
      }
      return image;
    }

    // Imagen del próximo frame de la ventana de un panel desacoplado; vacía si no se pudo. La guarda si hay carpeta.
    sf::Image CapturePanel(const Placement &placement, const std::string &name) {
      sf::Image image;
      AeEditor::Viewports::RequestCapture(placement.viewport, [&image](sf::Image shot) { image = std::move(shot); });
      Frames(2);
      if (!options_.captures.empty() && image.getSize().x > 0) {
        (void)image.saveToFile(options_.captures / (name + ".png"));
      }
      return image;
    }
  };

  inline bool Near(float a, float b, float tolerance = 1.5f) { return std::fabs(a - b) <= tolerance; }

  inline bool SameRect(const Placement &a, const Placement &b, float tolerance = 1.5f) {
    return Near(a.min.x, b.min.x, tolerance) && Near(a.min.y, b.min.y, tolerance) && Near(a.max.x, b.max.x, tolerance) && Near(a.max.y, b.max.y, tolerance);
  }

  inline ImVec2 Center(const Placement &placement) { return ImVec2((placement.min.x + placement.max.x) * 0.5f, (placement.min.y + placement.max.y) * 0.5f); }
  inline ImVec2 Handle(const Placement &placement) {
    return ImVec2(std::round((placement.handleMin.x + placement.handleMax.x) * 0.5f), std::round((placement.handleMin.y + placement.handleMax.y) * 0.5f));
  }

  // Punto donde soltar un panel para acoplarlo a ese lado de otro, o encima de él como pestaña con ImGuiDir_None.
  // Dear ImGui dibuja las cinco casillas en cruz alrededor del centro del destino; su separación sale del tamaño de la fuente.
  inline ImVec2 DropPoint(const Placement &target, ImGuiDir side) {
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

  // Un punto libre fuera de la ventana principal y dentro del área de trabajo de un monitor, con sitio para un panel de ese tamaño.
  // Es donde queda el centro del título del panel al soltarlo.
  inline std::optional<ImVec2> OutsideSpot(HWND main, ImVec2 size, float shift = 0.f) {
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

  // Avisos y errores que el editor dejó en su consola y que nombran ese archivo.
  inline int Diagnostics(AeEditor::EditorApp &app, const std::string &file) {
    int count = 0;
    for (const AeEditor::LogEntry &entry : app.Console().Filtered({AeEditor::LogLevel::Warning, ""})) {
      count += entry.text.find(file) != std::string::npos ? 1 : 0;
    }
    return count;
  }

  inline sf::Vector2u ClientSize(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    return {static_cast<unsigned>(client.right - client.left), static_cast<unsigned>(client.bottom - client.top)};
  }

  // Pide un tamaño de área cliente como lo haría el usuario arrastrando el borde, sin activar la ventana.
  inline void SetClientSize(HWND window, int width, int height) {
    RECT rect{0, 0, width, height};
    AdjustWindowRectEx(&rect, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE)), FALSE, static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE)));
    SetWindowPos(window, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  }

  // Parte visible del asa de un panel dentro de un rectángulo: hace falta un trozo de título donde poner el ratón.
  inline bool HandleVisibleIn(const Placement &placement, ImVec2 min, ImVec2 max) {
    const float width = std::min(placement.handleMax.x, max.x) - std::max(placement.handleMin.x, min.x);
    const float height = std::min(placement.handleMax.y, max.y) - std::max(placement.handleMin.y, min.y);
    return width >= 8.f && height >= 4.f;
  }

  // Un panel se puede alcanzar con el ratón: un trozo de su título queda dentro de la ventana principal o, si tiene una
  // ventana propia visible, dentro del área de trabajo de un monitor.
  inline bool Reachable(const Session &session, const Placement &placement) {
    if (placement.inMainViewport) {
      const ImVec2 origin = session.Origin(), display = session.Display();
      return HandleVisibleIn(placement, ImVec2(origin.x + 2.f, origin.y + 2.f), ImVec2(origin.x + display.x - 2.f, origin.y + display.y - 2.f));
    }
    const HWND window = session.WindowOf(placement);
    if (window == session.Window() || IsWindowVisible(window) == 0) {
      return false;
    }
    for (const ImGuiPlatformMonitor &monitor : ImGui::GetPlatformIO().Monitors) {
      if (HandleVisibleIn(placement, monitor.WorkPos, ImVec2(monitor.WorkPos.x + monitor.WorkSize.x, monitor.WorkPos.y + monitor.WorkSize.y))) {
        return true;
      }
    }
    return false;
  }

  // Recursos del proceso que una ventana de panel podría dejar atrás.
  struct Resources {
    DWORD userObjects = 0; // objetos de USER: ventanas, cursores, menús
    DWORD gdiObjects = 0;
    DWORD handles = 0;
    std::size_t privateBytes = 0;
    int threadWindows = 0; // ventanas de primer nivel del hilo
    int panelWindows = 0; // de ellas, las de los paneles
    int textures = 0; // texturas de OpenGL vivas, compartidas por todos los contextos
  };

  inline BOOL CALLBACK CountWindow(HWND window, LPARAM data) {
    auto *resources = reinterpret_cast<Resources *>(data);
    ++resources->threadWindows;
    wchar_t name[64] = {};
    GetClassNameW(window, name, 64);
    resources->panelWindows += std::wstring(name) == L"AeEditorPanel" ? 1 : 0;
    return TRUE;
  }

  inline Resources Measure(AeEditor::EditorApp &app) {
    Resources resources;
    const HANDLE process = GetCurrentProcess();
    resources.userObjects = GetGuiResources(process, GR_USEROBJECTS);
    resources.gdiObjects = GetGuiResources(process, GR_GDIOBJECTS);
    GetProcessHandleCount(process, &resources.handles);
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters))) {
      resources.privateBytes = counters.PrivateUsage;
    }
    EnumThreadWindows(GetCurrentThreadId(), CountWindow, reinterpret_cast<LPARAM>(&resources));
    if (app.Window().setActive(true)) { // los nombres de textura se comparten: basta con mirar en el contexto de la principal
      for (GLuint id = 1; id <= 4096; ++id) {
        resources.textures += glIsTexture(id) == GL_TRUE ? 1 : 0;
      }
    }
    return resources;
  }
} // namespace EditorTest
