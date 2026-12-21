#pragma once

// Mide lo que una escena deja al volver al menú.
#include "Core/Engine.h"
#include "Core/EngineConfig.h"
#include "Core/Overlay.h"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/OpenGL.hpp>
#include <SFML/System/Sleep.hpp>
#include <TGUI/TGUI.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>

namespace SceneCycles {
  // Ventana hija de otra oculta, sin robar el foco.
  class HiddenWindow {
  public:
    HiddenWindow() {
      const HINSTANCE instance = GetModuleHandleW(nullptr);
      parent_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"ae-scene-cycles", WS_POPUP, 0, 0, 320, 240, nullptr, nullptr, instance, nullptr);
      if (parent_ != nullptr) {
        child_ = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 320, 240, parent_, nullptr, instance, nullptr);
      }
    }
    ~HiddenWindow() {
      if (child_ != nullptr) {
        DestroyWindow(child_);
      }
      if (parent_ != nullptr) {
        DestroyWindow(parent_);
      }
    }
    HiddenWindow(const HiddenWindow &) = delete;
    HiddenWindow &operator=(const HiddenWindow &) = delete;

    HWND Handle() const { return child_; } // la que adopta SFML, o nula
    bool Shown() const { return parent_ != nullptr && IsWindowVisible(parent_) != FALSE; } // la prueba acaba sin que haya llegado a verse

  private:
    HWND parent_ = nullptr;
    HWND child_ = nullptr;
  };

  // Anfitrión con ventana oculta y juego en una textura.
  class Host final : public EngineHost {
  public:
    explicit Host(sf::RenderWindow &window) : window_(window) {}
    bool focus = true; // foco de juego, quitarlo es cambiar de ventana
    bool confined = false; // último pedido del motor para el ratón

    sf::Vector2u Size() const { return sf::Vector2u(gConfig.windowSize); } // la superficie del juego, en píxeles
    sf::RenderWindow *Window() override { return &window_; }
    PresentTarget Target() const override { return PresentTarget::Texture; }
    std::optional<PresentationSurface> Surface(sf::Vector2u) const override { return PresentationSurface{{0, 0}, Size()}; }
    bool GameHasFocus(bool) const override { return focus; }
    bool DrawEngineCursor() const override { return false; }
    bool ConfineMouse(bool confine) override { // no encierra el ratón, solo lo anota
      confined = confine;
      return true;
    }

  private:
    sf::RenderWindow &window_;
  };

  // Copia Content sin guardado, capturas ni slots.
  inline void CopyContent(const std::filesystem::path &from, const std::filesystem::path &to) {
    for (const std::filesystem::directory_entry &entry : std::filesystem::directory_iterator(from)) {
      const std::string name = entry.path().filename().string();
      if (name.starts_with("Save.json") || name == "Screenshots" || name == "Slots") {
        continue;
      }
      std::filesystem::copy(entry.path(), to / entry.path().filename(), std::filesystem::copy_options::recursive);
    }
  }

  // Un teclado, un ratón y un mando en reposo.
  class Quiet final : public InputDevice {
  public:
    bool KeyDown(sf::Keyboard::Scan) const override { return false; }
    bool MouseDown(sf::Mouse::Button) const override { return false; }
    bool JoystickDown(unsigned int, unsigned int) const override { return false; }
    float JoystickAxis(unsigned int, sf::Joystick::Axis) const override { return 0.f; }
  };

  // Entrada en reposo para que el usuario no influya.
  inline void UseQuietInput(EngineContext &context) {
    static const Quiet quiet;
    const Input::GamepadPreferences preferences = context.input.GetGamepadPreferences();
    context.input = InputManager(quiet);
    context.input.SetGamepadPreferences(preferences); // las mismas, no cuentan como cambio
  }
  inline void UseQuietInput(Engine &engine) { UseQuietInput(engine.Context()); }

  // Un frame del motor como en su bucle.
  inline void Frame(Engine &engine, std::span<const sf::Event> events = {}) {
    engine.ProcessEvents(events);
    engine.Update();
    engine.Compose();
  }

  // Varios frames, con espera para que avance el reloj.
  inline void Frames(Engine &engine, int count, sf::Time wait = sf::Time::Zero) {
    for (int i = 0; i < count; ++i) {
      Frame(engine);
      if (wait > sf::Time::Zero) {
        sf::sleep(wait);
      }
    }
  }

  // Tecla pulsada en un frame y soltada en el siguiente.
  inline void Key(Engine &engine, sf::Keyboard::Key code, sf::Keyboard::Scan scancode) {
    sf::Event::KeyPressed pressed{};
    pressed.code = code;
    pressed.scancode = scancode;
    sf::Event::KeyReleased released{};
    released.code = code;
    released.scancode = scancode;
    const std::array<sf::Event, 1> down{sf::Event(pressed)}, up{sf::Event(released)};
    Frame(engine, down);
    Frame(engine, up);
  }

  // Da o quita el foco de juego como otra ventana.
  inline void Focus(Engine &engine, Host &host, bool focused) {
    host.focus = focused;
    const std::array<sf::Event, 1> events{focused ? sf::Event(sf::Event::FocusGained{}) : sf::Event(sf::Event::FocusLost{})};
    Frame(engine, events);
  }

  // Clic izquierdo en ese píxel del juego.
  inline void Click(Engine &engine, sf::Vector2i pixel) {
    const std::array<sf::Event, 3> events{sf::Event(sf::Event::MouseMoved{pixel}), sf::Event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left, pixel}),
                                          sf::Event(sf::Event::MouseButtonReleased{sf::Mouse::Button::Left, pixel})};
    Frame(engine, events);
  }

  // Destino sin OpenGL que solo tiene tamaño.
  class SizedTarget final : public sf::RenderTarget {
  public:
    explicit SizedTarget(sf::Vector2u size) : size_(size) {}
    sf::Vector2u getSize() const override { return size_; }

  private:
    sf::Vector2u size_;
  };

  // Centro en píxeles de un botón de la pausa.
  inline sf::Vector2i PauseButton(const Engine &engine, const Host &host, OverlaySelection button) {
    const sf::View view = engine.Context().renderer.GetInterfaceFitView(host.Size());
    const sf::Vector2f design(gConfig.windowSize), margin = (view.getSize() - design) * 0.5f;
    const float row = static_cast<float>(static_cast<int>(button)); // un botón por valor, cada uno un 12 % más abajo
    return SizedTarget(host.Size()).mapCoordsToPixel(margin + sf::Vector2f(design.x * 0.50f, design.y * (0.38f + 0.12f * row)), view);
  }

  // Medida tomada siempre de vuelta en el menú.
  struct Sample {
    std::string scene; // la escena que hay delante
    std::size_t textures = 0; // lo que guarda la caché de recursos
    std::size_t sounds = 0;
    std::size_t fonts = 0;
    std::size_t audioGroups = 0; // grupos de sonido vivos, con sus fuentes
    std::size_t audioSources = 0;
    std::size_t audioPlaying = 0; // las que suenan ahora
    std::size_t animations = 0; // animadores registrados
    std::size_t particles = 0;
    std::size_t widgets = 0; // widgets de la interfaz, también los anidados
    bool captured = false; // la escena tiene pedido encerrar el ratón
    bool confined = false; // y el motor se lo tiene pedido al anfitrión
    bool pauseOpen = false; // la pausa del motor sigue abierta
    bool timePaused = false; // el reloj de juego sigue parado
    bool inputPaused = false; // la entrada sigue en neutro
    bool cursorVisible = true; // el cursor del motor, que una escena puede ocultar
    float cursorSpeed = 0.f;
    ScenePolicy policy; // lo que la escena se reserva
    RenderPolicy render; // cómo se compone el frame
    int glTextures = 0; // texturas OpenGL vivas, también sin caché
    DWORD userObjects = 0; // objetos USER del proceso
    DWORD gdiObjects = 0;
    DWORD handles = 0; // archivos, hilos y conexiones abiertos
    std::size_t privateBytes = 0; // memoria que solo usa este proceso
  };

  // Margen de cada cifra que no es fuga.
  struct Limits {
    unsigned long long userStep = 1; // en cada mitad de la prueba
    unsigned long long userTotal = 8; // y del principio al final
    unsigned long long gdiStep = 1;
    unsigned long long gdiTotal = 8;
    unsigned long long handleStep = 12;
    unsigned long long handleTotal = 60;
    unsigned long long privateStepKb = 512;
    unsigned long long privateTotalKb = 8 * 1024; // el controlador de vídeo reserva unos 4 MB
  };

  // Toma las medidas con un widget invisible en la interfaz.
  class Probe {
  public:
    Probe(Engine &engine, sf::RenderWindow &window, const Host &host) : engine_(engine), window_(window), host_(host), marker_(tgui::Label::create()) {
      marker_->setVisible(false);
      engine_.Context().gui.Add(marker_);
    }
    ~Probe() { engine_.Context().gui.Remove(marker_); }
    Probe(const Probe &) = delete;
    Probe &operator=(const Probe &) = delete;

    const tgui::BackendGui *Gui() const { return marker_->getParentGui(); } // interfaz del motor para mirar sus widgets

    Sample Measure() const {
      const EngineContext &ctx = engine_.Context();
      Sample sample;
      sample.scene = ctx.scenes.CurrentScene();
      const LoadedResources loaded = ctx.resources.Loaded();
      sample.textures = loaded.textures.size();
      sample.sounds = loaded.sounds.size();
      sample.fonts = loaded.fonts.size();
      const AudioStats audio = ctx.audio.Stats();
      sample.audioGroups = audio.groups;
      sample.audioSources = audio.sources;
      sample.audioPlaying = audio.playing;
      sample.animations = ctx.animations.Count();
      sample.particles = ctx.particles.Count();
      const tgui::BackendGui *gui = Gui();
      sample.widgets = gui != nullptr ? Count(*gui->getContainer()) : 0;
      sample.captured = ctx.cursor.IsCaptured();
      sample.confined = host_.confined;
      sample.pauseOpen = engine_.IsPauseMenuOpen();
      sample.timePaused = ctx.time.IsPaused();
      sample.inputPaused = ctx.input.IsPaused();
      sample.cursorVisible = ctx.cursor.IsVisible();
      sample.cursorSpeed = ctx.cursor.GetSpeed();
      sample.policy = ctx.scenes.GetPolicy();
      sample.render = ctx.renderer.GetPolicy();
      if (window_.setActive(true)) { // texturas compartidas, basta el contexto de la ventana
        for (GLuint id = 1; id <= MAX_TEXTURE_NAME; ++id) {
          sample.glTextures += glIsTexture(id) == GL_TRUE ? 1 : 0;
        }
      }
      const HANDLE process = GetCurrentProcess();
      sample.userObjects = GetGuiResources(process, GR_USEROBJECTS);
      sample.gdiObjects = GetGuiResources(process, GR_GDIOBJECTS);
      GetProcessHandleCount(process, &sample.handles);
      PROCESS_MEMORY_COUNTERS_EX counters{};
      counters.cb = sizeof(counters);
      if (GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters))) {
        sample.privateBytes = counters.PrivateUsage;
      }
      return sample;
    }

  private:
    static constexpr GLuint MAX_TEXTURE_NAME = 16384; // OpenGL numera desde 1 y reutiliza

    static std::size_t Count(const tgui::Container &container) {
      std::size_t count = 0;
      for (const tgui::Widget::Ptr &widget : container.getWidgets()) {
        ++count;
        if (const auto inner = std::dynamic_pointer_cast<tgui::Container>(widget)) {
          count += Count(*inner);
        }
      }
      return count;
    }

    Engine &engine_;
    sf::RenderWindow &window_;
    const Host &host_;
    tgui::Label::Ptr marker_;
  };

  inline std::string Describe(const Sample &sample) {
    char text[640];
    std::snprintf(text, sizeof(text),
                  "%s: cached textures %zu, sounds %zu, fonts %zu; audio groups %zu, sources %zu, playing %zu; animators %zu, particles %zu, widgets %zu, GL textures %d; "
                  "USER %lu, GDI %lu, handles %lu, private %zu KB",
                  sample.scene.c_str(), sample.textures, sample.sounds, sample.fonts, sample.audioGroups, sample.audioSources, sample.audioPlaying, sample.animations,
                  sample.particles, sample.widgets, sample.glTextures, static_cast<unsigned long>(sample.userObjects), static_cast<unsigned long>(sample.gdiObjects),
                  static_cast<unsigned long>(sample.handles), sample.privateBytes / 1024);
    return text;
  }

  // Memoria privada de cada medida en una línea.
  inline std::string PrivateSeries(const std::vector<Sample> &samples) {
    std::string text;
    for (const Sample &sample : samples) {
      text += (text.empty() ? "" : " ") + std::to_string(sample.privateBytes / 1024);
    }
    return text;
  }

  // Lo que no vuelve a su valor tras los ciclos.
  inline std::vector<std::string> Problems(const std::vector<Sample> &samples, const Limits &limits = {}) {
    std::vector<std::string> problems;
    if (samples.size() < 15) {
      problems.push_back("fewer than 15 cycles were measured");
      return problems;
    }
    const Sample &first = samples.front();
    for (std::size_t cycle = 1; cycle < samples.size(); ++cycle) {
      if (samples[cycle].scene != first.scene) {
        problems.push_back("scene: cycle " + std::to_string(cycle + 1) + " ends in '" + samples[cycle].scene + "' and the first one in '" + first.scene + "'");
        break;
      }
    }
    using Value = long long (*)(const Sample &);
    static const std::pair<const char *, Value> EXACT[] = {
        {"cached textures", [](const Sample &sample) { return static_cast<long long>(sample.textures); }},
        {"cached sounds", [](const Sample &sample) { return static_cast<long long>(sample.sounds); }},
        {"cached fonts", [](const Sample &sample) { return static_cast<long long>(sample.fonts); }},
        {"audio groups", [](const Sample &sample) { return static_cast<long long>(sample.audioGroups); }},
        {"audio sources", [](const Sample &sample) { return static_cast<long long>(sample.audioSources); }},
        {"playing sources", [](const Sample &sample) { return static_cast<long long>(sample.audioPlaying); }},
        {"animators", [](const Sample &sample) { return static_cast<long long>(sample.animations); }},
        {"particles", [](const Sample &sample) { return static_cast<long long>(sample.particles); }},
        {"widgets", [](const Sample &sample) { return static_cast<long long>(sample.widgets); }},
        {"GL textures", [](const Sample &sample) { return static_cast<long long>(sample.glTextures); }},
        {"mouse capture asked by the scene", [](const Sample &sample) { return sample.captured ? 1LL : 0LL; }},
        {"mouse capture asked to the host", [](const Sample &sample) { return sample.confined ? 1LL : 0LL; }},
        {"open engine pause", [](const Sample &sample) { return sample.pauseOpen ? 1LL : 0LL; }},
        {"paused game clock", [](const Sample &sample) { return sample.timePaused ? 1LL : 0LL; }},
        {"paused input", [](const Sample &sample) { return sample.inputPaused ? 1LL : 0LL; }},
        {"visible engine cursor", [](const Sample &sample) { return sample.cursorVisible ? 1LL : 0LL; }},
        {"engine cursor speed", [](const Sample &sample) { return static_cast<long long>(sample.cursorSpeed * 100.f); }},
    };
    for (const auto &[name, value] : EXACT) {
      for (std::size_t cycle = 1; cycle < samples.size(); ++cycle) {
        if (value(samples[cycle]) != value(first)) { // basta el primer cambio con su valor final
          problems.push_back(std::string(name) + ": " + std::to_string(value(first)) + " after the first cycle, " + std::to_string(value(samples[cycle])) + " after cycle " +
                             std::to_string(cycle + 1) + " and " + std::to_string(value(samples.back())) + " after the last one");
          break;
        }
      }
    }
    if (std::ranges::any_of(samples, [&first](const Sample &sample) { return sample.policy != first.policy; })) {
      problems.push_back("scene policy: it is not the same after every cycle");
    }
    if (std::ranges::any_of(samples, [&first](const Sample &sample) { return sample.render != first.render; })) {
      problems.push_back("render policy: it is not the same after every cycle");
    }
    // Mínimo de cinco ciclos, una fuga crece en ambas mitades.
    const std::size_t middle = samples.size() / 2 - 2, end = samples.size() - 5;
    using Amount = unsigned long long;
    using Reading = Amount (*)(const Sample &);
    const auto lowest = [&samples](std::size_t from, Reading read) {
      Amount value = read(samples[from]);
      for (std::size_t i = from + 1; i < from + 5; ++i) {
        value = std::min(value, read(samples[i]));
      }
      return value;
    };
    const auto grows = [&](const char *name, Reading read, Amount step, Amount total) {
      const Amount early = lowest(0, read), mid = lowest(middle, read), late = lowest(end, read);
      if ((mid > early + step && late > mid + step) || late > early + total) {
        problems.push_back(std::string(name) + ": " + std::to_string(early) + ", " + std::to_string(mid) + " and " + std::to_string(late) +
                           " at the start, the middle and the end (lowest of five cycles)");
      }
    };
    grows("USER objects", [](const Sample &sample) { return Amount(sample.userObjects); }, limits.userStep, limits.userTotal);
    grows("GDI objects", [](const Sample &sample) { return Amount(sample.gdiObjects); }, limits.gdiStep, limits.gdiTotal);
    grows("handles", [](const Sample &sample) { return Amount(sample.handles); }, limits.handleStep, limits.handleTotal);
    grows("private memory in KB", [](const Sample &sample) { return Amount(sample.privateBytes / 1024); }, limits.privateStepKb, limits.privateTotalKb);
    return problems;
  }
} // namespace SceneCycles
