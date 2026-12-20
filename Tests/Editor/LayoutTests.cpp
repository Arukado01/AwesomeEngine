#include "Editor/DockLayout.h"
#include "Editor/LayoutStore.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::DockSlot;
  using AeEditor::DocumentStatus;
  using AeEditor::LayoutNameProblem;
  using AeEditor::DockLayout::Placement;

  std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void WriteBytes(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  std::vector<std::string> Names(const fs::path &folder) {
    std::vector<std::string> names;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder)) {
      names.push_back(AeProject::Text::PathToUtf8(entry.path().filename()));
    }
    std::sort(names.begin(), names.end());
    return names;
  }

  AeEditor::Layout SampleLayout(const std::string &name) {
    AeEditor::Layout layout;
    layout.name = name;
    layout.workspace = "debug";
    layout.panels = {{"console", true}, {"preferences", false}};
    layout.imgui = "[Window][Consola###console]\nPos=0,500\nSize=1280,220\nDockId=0x00000002,0\n\n[Docking][Data]\nDockSpace ID=0x1 Pos=0,20\n";
    return layout;
  }

  // Editor falso sobre Dear ImGui sin ventana.
  struct Panel {
    const char *window; // nombre de ventana con identidad tras ###
    DockSlot slot;
    bool open = true;
    bool undock = false; // lo suelta en el próximo frame
    float contentTop = 0.f; // inicio del contenido la última vez
  };

  class HeadlessEditor {
  public:
    std::vector<Panel> panels = {{"Consola###console", DockSlot::Bottom}, {"Explorador###explorer", DockSlot::Left},
                                 {"Detalles###details", DockSlot::Right}, {"Vista###view", DockSlot::Center},
                                 {"Suelto###loose", DockSlot::Floating}};
    ImGuiID dockspace = 0;
    ImVec2 hostSize;
    bool reset = false;
    int defaultsBuilt = 0; // veces que hizo falta construir la distribución predeterminada
    std::function<void()> afterPanels; // una vez en el próximo frame, tras los paneles

    explicit HeadlessEditor(ImVec2 display = ImVec2(1280.f, 720.f)) {
      ImGui::CreateContext();
      ImGuiIO &io = ImGui::GetIO();
      io.IniFilename = nullptr;
      io.LogFilename = nullptr;
      io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
      io.DisplaySize = display;
      unsigned char *pixels = nullptr;
      int width = 0, height = 0;
      io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height); // atlas en memoria, sin tarjeta gráfica
    }

    ~HeadlessEditor() { ImGui::DestroyContext(); }

    Panel &Find(const char *id) {
      for (Panel &panel : panels) {
        if (std::string(panel.window).ends_with(std::string("###") + id)) {
          return panel;
        }
      }
      std::abort();
    }

    void Frames(int count) {
      for (int i = 0; i < count; ++i) {
        ImGui::GetIO().DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        const ImGuiViewport *viewport = ImGui::GetMainViewport();
        hostSize = viewport->WorkSize;
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(hostSize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::Begin("##host", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::PopStyleVar();
        dockspace = ImGui::GetID("dock");
        if (reset || !AeEditor::DockLayout::Exists(dockspace)) {
          std::vector<AeEditor::DockLayout::Assignment> assignments;
          for (const Panel &panel : panels) {
            assignments.push_back({panel.window, panel.slot, panel.open});
          }
          AeEditor::DockLayout::BuildDefault(dockspace, hostSize, assignments);
          reset = false;
          ++defaultsBuilt;
        }
        AeEditor::DockLayout::DrawDockSpace(dockspace);
        ImGui::End();
        for (Panel &panel : panels) {
          if (!panel.open) {
            continue;
          }
          ImGui::SetNextWindowPos(ImVec2(300.f, 200.f), ImGuiCond_FirstUseEver);
          ImGui::SetNextWindowSize(ImVec2(320.f, 240.f), ImGuiCond_FirstUseEver);
          if (std::exchange(panel.undock, false)) {
            ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
          }
          bool open = true; // con su X, como los paneles del editor
          if (ImGui::Begin(panel.window, &open)) {
            panel.contentTop = ImGui::GetCursorScreenPos().y;
            ImGui::TextUnformatted("contenido");
          }
          ImGui::End();
          panel.open = open;
        }
        if (afterPanels) {
          std::exchange(afterPanels, nullptr)();
        }
        ImGui::Render(); // cierra el frame sin dibujar
      }
    }

    Placement Where(const char *id) { return AeEditor::DockLayout::Describe(Find(id).window); }

    // Ratón falso con un cambio por frame.
    void Mouse(ImVec2 at, bool down) {
      ImGui::GetIO().AddMousePosEvent(at.x, at.y);
      Frames(1);
      ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, down);
      Frames(1);
    }

    void Click(ImVec2 at) {
      Mouse(at, false);
      Mouse(at, true);
      Mouse(at, false);
      Frames(2);
    }

    // Arrastra en diez pasos de from a to.
    void Drag(ImVec2 from, ImVec2 to) {
      Mouse(from, false);
      Mouse(from, true);
      for (int step = 1; step <= 10; ++step) {
        const float t = static_cast<float>(step) / 10.f;
        ImGui::GetIO().AddMousePosEvent(std::round(from.x + (to.x - from.x) * t), std::round(from.y + (to.y - from.y) * t));
        Frames(1);
      }
      Mouse(to, false);
      Frames(3);
    }

    std::string Settings() {
      std::size_t size = 0;
      const char *text = ImGui::SaveIniSettingsToMemory(&size);
      return std::string(text, size);
    }
  };

  bool Same(const Placement &a, const Placement &b) {
    const auto near = [](ImVec2 p, ImVec2 q) { return std::fabs(p.x - q.x) <= 1.f && std::fabs(p.y - q.y) <= 1.f; };
    return a.docked == b.docked && a.shown == b.shown && near(a.min, b.min) && near(a.max, b.max);
  }

  // Dos rectángulos se pisan si comparten área.
  bool Overlap(const Placement &a, const Placement &b) {
    return a.min.x < b.max.x - 1.f && b.min.x < a.max.x - 1.f && a.min.y < b.max.y - 1.f && b.min.y < a.max.y - 1.f;
  }

  ImVec2 Middle(ImVec2 min, ImVec2 max) { return ImVec2(std::round((min.x + max.x) * 0.5f), std::round((min.y + max.y) * 0.5f)); }

  bool Inside(ImVec2 point, ImVec2 min, ImVec2 max) { return point.x >= min.x - 0.5f && point.x <= max.x + 0.5f && point.y >= min.y - 0.5f && point.y <= max.y + 0.5f; }

  // La pestaña de un panel sigue en el mismo sitio.
  bool SameHandle(const Placement &a, const Placement &b) {
    const auto near = [](ImVec2 p, ImVec2 q) { return std::fabs(p.x - q.x) <= 0.5f && std::fabs(p.y - q.y) <= 0.5f; };
    return near(a.handleMin, b.handleMin) && near(a.handleMax, b.handleMax);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // Nombres libres con tildes, acotados.
  {
    EXPECT_TRUE(AeEditor::CheckLayoutName("Depuración 2") == LayoutNameProblem::None);
    EXPECT_TRUE(AeEditor::CheckLayoutName("") == LayoutNameProblem::Empty);
    EXPECT_TRUE(AeEditor::CheckLayoutName(" con espacio delante") == LayoutNameProblem::InvalidCharacter);
    EXPECT_TRUE(AeEditor::CheckLayoutName("con espacio detrás ") == LayoutNameProblem::InvalidCharacter);
    EXPECT_TRUE(AeEditor::CheckLayoutName("dos\nlíneas") == LayoutNameProblem::InvalidCharacter);
    EXPECT_TRUE(AeEditor::CheckLayoutName("cortado \xC3") == LayoutNameProblem::InvalidCharacter); // UTF-8 a medias
    std::string longest; // el límite cuenta caracteres, no bytes
    for (int i = 0; i < 48; ++i) {
      longest += "ñ";
    }
    EXPECT_TRUE(AeEditor::CheckLayoutName(longest) == LayoutNameProblem::None);
    EXPECT_TRUE(AeEditor::CheckLayoutName(longest + "ñ") == LayoutNameProblem::TooLong);
  }

  // Nombre de archivo ASCII y no reservado.
  {
    EXPECT_TRUE(AeEditor::LayoutFileStem("Depuración 2") == "depuracion-2");
    EXPECT_TRUE(AeEditor::LayoutFileStem("ÑANDÚ / pingüino") == "nandu-pinguino");
    EXPECT_TRUE(AeEditor::LayoutFileStem("¡Hola!") == "hola");
    EXPECT_TRUE(AeEditor::LayoutFileStem("***") == "layout");
    EXPECT_TRUE(AeEditor::LayoutFileStem("CON") == "layout-con");
    EXPECT_TRUE(AeEditor::LayoutFileStem("日本語") == "layout");
    const std::string longStem = AeEditor::LayoutFileStem(std::string(48, 'a'));
    EXPECT_TRUE(longStem.size() <= 40 && !longStem.empty());
  }

  // Guarda y carga distribuciones de ida y vuelta.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    AeEditor::LayoutStore store(workspace.Root() / "home");
    EXPECT_TRUE(store.List().empty());
    EXPECT_FALSE(store.Exists("Depuración"));

    const AeEditor::Layout saved = SampleLayout("Depuración");
    EXPECT_TRUE(static_cast<bool>(store.Save(saved)));
    EXPECT_TRUE(Names(store.Folder()) == std::vector<std::string>{"depuracion.json"});
    EXPECT_TRUE(store.Exists("Depuración"));
    EXPECT_FALSE(store.Exists("depuración")); // otro nombre, las mayúsculas cuentan

    const std::vector<AeEditor::LayoutEntry> entries = store.List();
    EXPECT_TRUE(entries.size() == 1 && entries.front().name == "Depuración" && entries.front().status == DocumentStatus::Ok);

    AeEditor::Layout loaded;
    EXPECT_TRUE(static_cast<bool>(store.Load("Depuración", loaded)));
    EXPECT_TRUE(loaded.name == saved.name && loaded.workspace == saved.workspace && loaded.panels == saved.panels && loaded.imgui == saved.imgui);
    EXPECT_TRUE(store.Load("No existe", loaded).status == DocumentStatus::Missing);
    EXPECT_TRUE(store.Save(SampleLayout(" mal nombre")).status == DocumentStatus::Invalid);
  }

  // Nombres que chocan en archivo conviven.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    AeEditor::LayoutStore store(workspace.Root() / "home");
    AeEditor::Layout first = SampleLayout("Depuración");
    EXPECT_TRUE(static_cast<bool>(store.Save(first)));
    first.imgui = "cambiada";
    EXPECT_TRUE(static_cast<bool>(store.Save(first)));
    EXPECT_TRUE(Names(store.Folder()) == std::vector<std::string>{"depuracion.json"});

    AeEditor::Layout second = SampleLayout("Depuracion");
    second.imgui = "sin tilde";
    EXPECT_TRUE(static_cast<bool>(store.Save(second)));
    EXPECT_TRUE(Names(store.Folder()) == (std::vector<std::string>{"depuracion-2.json", "depuracion.json"}));

    AeEditor::Layout loaded;
    EXPECT_TRUE(static_cast<bool>(store.Load("Depuración", loaded)) && loaded.imgui == "cambiada");
    EXPECT_TRUE(static_cast<bool>(store.Load("Depuracion", loaded)) && loaded.imgui == "sin tilde");
    const std::vector<AeEditor::LayoutEntry> entries = store.List();
    EXPECT_TRUE(entries.size() == 2 && entries[0].name == "Depuracion" && entries[1].name == "Depuración"); // ordenadas por nombre
  }

  // Una distribución dañada no se carga ni se reutiliza.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    AeEditor::LayoutStore store(workspace.Root() / "home");
    const std::string garbage = "{ \"schemaVersion\": 1, \"name\": \"Rota\", \"panels\": ";
    WriteBytes(store.Folder() / "rota.json", garbage);
    WriteBytes(store.Folder() / "sin-nombre.json", R"({"schemaVersion": 1, "panels": {}, "imgui": ""})");
    WriteBytes(store.Folder() / "vacia.json", "");
    fs::create_directories(store.Folder() / "carpeta.json"); // una carpeta con nombre de archivo no es una distribución

    std::vector<AeEditor::LayoutEntry> entries = store.List();
    EXPECT_TRUE(entries.size() == 2);
    for (const AeEditor::LayoutEntry &entry : entries) {
      EXPECT_TRUE(entry.status == DocumentStatus::Damaged && entry.name.empty());
      EXPECT_TRUE(entry.message.find(AeProject::Text::PathToUtf8(entry.file.filename())) != std::string::npos);
    }
    AeEditor::Layout loaded;
    EXPECT_TRUE(store.Load("Rota", loaded).status == DocumentStatus::Missing);
    EXPECT_FALSE(store.Exists("Rota"));

    EXPECT_TRUE(static_cast<bool>(store.Save(SampleLayout("Rota"))));
    EXPECT_TRUE(ReadBytes(store.Folder() / "rota.json") == garbage);
    EXPECT_TRUE(fs::exists(store.Folder() / "rota-2.json"));
    EXPECT_TRUE(static_cast<bool>(store.Load("Rota", loaded)) && loaded.name == "Rota");
    entries = store.List();
    EXPECT_TRUE(entries.size() == 3 && entries.front().status == DocumentStatus::Ok); // las que se pueden cargar, primero
  }

  // La sesión vuelve entera con el tamaño de ventana.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    const fs::path home = workspace.Root() / "home";
    AeEditor::LayoutStore store(home);
    AeEditor::Session session;
    EXPECT_TRUE(store.LoadSession(session).status == DocumentStatus::Missing);

    session.layout = SampleLayout("");
    session.window = {1600, 900, true};
    EXPECT_TRUE(static_cast<bool>(store.SaveSession(session)));
    EXPECT_TRUE(Names(home) == std::vector<std::string>{"session.json"});

    AeEditor::LayoutStore reopened(home);
    AeEditor::Session read;
    EXPECT_TRUE(static_cast<bool>(reopened.LoadSession(read)));
    EXPECT_TRUE(read.layout.imgui == session.layout.imgui && read.layout.panels == session.layout.panels && read.layout.workspace == "debug");
    EXPECT_TRUE(read.window.width == 1600 && read.window.height == 900 && read.window.maximized);
  }

  // La escena de la vista vuelve con la sesión.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    const fs::path home = workspace.Root() / "home";
    AeEditor::LayoutStore store(home);
    AeEditor::Session session;
    session.layout = SampleLayout("");
    EXPECT_TRUE(static_cast<bool>(store.SaveSession(session)));
    EXPECT_TRUE(ReadBytes(home / "session.json").find("\"scene\"") == std::string::npos); // el gestor no tiene juego
    session.scene = "Pong";
    EXPECT_TRUE(static_cast<bool>(store.SaveSession(session)));
    AeEditor::Session read;
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(read)) && read.scene == "Pong");
    WriteBytes(home / "session.json", R"({"schemaVersion": 1, "scene": 7, "layout": {"panels": {}, "imgui": ""}})");
    AeEditor::Session wrong;
    wrong.scene = "previa";
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(wrong)) && wrong.scene.empty()); // arranca en el juego activo
  }

  // Los monitores vuelven con la distribución.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    const fs::path home = workspace.Root() / "home";
    AeEditor::LayoutStore store(home);
    AeEditor::Layout layout = SampleLayout("Dos monitores");
    EXPECT_TRUE(static_cast<bool>(store.Save(layout)));
    EXPECT_TRUE(ReadBytes(store.Folder() / "dos-monitores.json").find("\"monitors\"") == std::string::npos);
    layout.monitors = {{"[Window][###console]", "\\\\.\\DISPLAY2", 560, 200}, {"DockNode 0x0000000A", "\\\\.\\DISPLAY2", -40, 0}};
    EXPECT_TRUE(static_cast<bool>(store.Save(layout)));
    AeEditor::Layout read;
    EXPECT_TRUE(static_cast<bool>(store.Load("Dos monitores", read)) && read.monitors == layout.monitors);
    AeEditor::Session session;
    session.layout = layout;
    EXPECT_TRUE(static_cast<bool>(store.SaveSession(session)));
    AeEditor::Session reread;
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(reread)) && reread.layout.monitors == layout.monitors);
    // Un campo con otra forma invalida la sesión.
    WriteBytes(home / "session.json", R"({"schemaVersion": 1, "layout": {"panels": {}, "imgui": "", "monitors": [{"panel": "x", "monitor": 2}]}})");
    AeEditor::Session wrong;
    const AeEditor::DocumentResult damaged = AeEditor::LayoutStore(home).LoadSession(wrong);
    EXPECT_TRUE(damaged.status == DocumentStatus::Damaged && damaged.message.find("monitors[0]") != std::string::npos);
  }

  // Una sesión dañada se aparta al guardar.
  {
    const std::string cases[] = {"\x01\x02 basura", R"({"schemaVersion": 1, "window": {"width": 800}})", R"({"schemaVersion": 1, "layout": {"panels": [], "imgui": ""}})"};
    for (const std::string &damaged : cases) {
      const TestSupport::TempWorkspace workspace("ae_editor_layout");
      const fs::path home = workspace.Root() / "home";
      WriteBytes(home / "session.json", damaged);
      AeEditor::LayoutStore store(home);
      AeEditor::Session session;
      session.layout.imgui = "intacta";
      const AeEditor::DocumentResult loaded = store.LoadSession(session);
      EXPECT_TRUE(loaded.status == DocumentStatus::Damaged);
      EXPECT_TRUE(loaded.message.find("session.json") != std::string::npos);
      EXPECT_TRUE(session.layout.imgui == "intacta"); // una lectura fallida no deja la sesión a medias
      EXPECT_TRUE(ReadBytes(home / "session.json") == damaged);

      const AeEditor::DocumentResult saved = store.SaveSession(session);
      EXPECT_TRUE(saved.status == DocumentStatus::Ok && saved.message.find("session.damaged-1.json") != std::string::npos);
      EXPECT_TRUE(ReadBytes(home / "session.damaged-1.json") == damaged);
      AeEditor::Session read;
      EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(read)) && read.layout.imgui == "intacta");
    }
  }

  // No sustituye la sesión de un editor más nuevo.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    const fs::path home = workspace.Root() / "home";
    const std::string future = R"({"schemaVersion": 7, "layout": {"panels": {}, "imgui": ""}})";
    WriteBytes(home / "session.json", future);
    AeEditor::LayoutStore store(home);
    AeEditor::Session session;
    EXPECT_TRUE(store.LoadSession(session).status == DocumentStatus::FutureVersion);
    EXPECT_TRUE(store.SaveSession(session).status == DocumentStatus::FutureVersion);
    EXPECT_TRUE(ReadBytes(home / "session.json") == future);
  }

  // Un tamaño imposible se descarta.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    const fs::path home = workspace.Root() / "home";
    WriteBytes(home / "session.json", R"({"schemaVersion": 1, "window": {"width": 99999999, "height": -4, "maximized": "sí"}, "layout": {"panels": {}, "imgui": ""}})");
    AeEditor::Session session;
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(session)));
    EXPECT_TRUE(session.window.width == 0 && session.window.height == 0 && !session.window.maximized);
  }

  // Distribución predeterminada con tiras laterales.
  std::string savedSettings;
  Placement savedConsole, savedExplorer, savedDetails, savedView;
  {
    HeadlessEditor editor;
    editor.Frames(4);
    const float strip = AeEditor::DockLayout::SideTabsWidth();
    EXPECT_TRUE(editor.defaultsBuilt == 1 && strip > 10.f);
    const Placement console = editor.Where("console"), explorer = editor.Where("explorer"), details = editor.Where("details");
    const Placement view = editor.Where("view"), loose = editor.Where("loose");
    for (const Placement &docked : {console, explorer, details, view}) {
      EXPECT_TRUE(docked.known && docked.shown && docked.docked && docked.inDockSpace && docked.tabs == 1 && docked.tabSelected);
      EXPECT_TRUE(docked.handleMax.x > docked.handleMin.x && docked.handleMin.y >= docked.min.y - 1.f && docked.handleMax.y <= docked.max.y); // tiene pestaña por donde agarrarlo
    }
    EXPECT_TRUE(loose.known && loose.shown && !loose.docked && !loose.inDockSpace);
    EXPECT_NEAR(console.min.x, strip, 1.f);
    EXPECT_NEAR(console.max.x, editor.hostSize.x - strip, 1.f);
    EXPECT_NEAR(console.max.y, editor.hostSize.y, 1.f);
    EXPECT_NEAR(console.max.y - console.min.y, editor.hostSize.y * 0.28f, 4.f);
    EXPECT_NEAR(explorer.min.x, strip, 1.f);
    EXPECT_NEAR(explorer.min.y, 0.f, 1.f);
    EXPECT_NEAR(explorer.max.x - explorer.min.x, (editor.hostSize.x - strip * 2.f) * 0.20f, 4.f); // la proporción se toma entre las dos tiras
    EXPECT_NEAR(details.max.x, editor.hostSize.x - strip, 1.f);
    EXPECT_TRUE(explorer.sideTab && details.sideTab && !console.sideTab && !view.sideTab);
    EXPECT_TRUE(explorer.max.x <= view.min.x + 1.f && view.max.x <= details.min.x + 1.f); // izquierda, centro, derecha
    EXPECT_TRUE(view.max.y <= console.min.y + 1.f && explorer.max.y <= console.min.y + 1.f && details.max.y <= console.min.y + 1.f);
    EXPECT_FALSE(Overlap(console, explorer) || Overlap(console, details) || Overlap(console, view) || Overlap(explorer, view) || Overlap(details, view));

    const AeEditor::DockLayout::Central central = AeEditor::DockLayout::DescribeCentral(editor.dockspace);
    EXPECT_TRUE(central.exists && !central.empty); // la vista está acoplada en el nodo central
    EXPECT_NEAR(central.min.x, view.min.x, 1.f);

    // Un panel cerrado vuelve a su nodo.
    editor.Find("details").open = false;
    editor.Frames(4);
    EXPECT_FALSE(editor.Where("details").shown);
    EXPECT_NEAR(editor.Where("view").max.x, editor.hostSize.x, 1.f); // sin paneles a la derecha tampoco queda su tira
    editor.Find("details").open = true;
    editor.Frames(4);
    EXPECT_TRUE(Same(editor.Where("details"), details) && editor.Where("details").node == details.node);
    EXPECT_TRUE(Same(editor.Where("view"), view));

    // El área central vacía muestra «Sin proyecto abierto».
    editor.Find("view").open = false;
    editor.Frames(4);
    const AeEditor::DockLayout::Central empty = AeEditor::DockLayout::DescribeCentral(editor.dockspace);
    EXPECT_TRUE(empty.exists && empty.empty);
    EXPECT_NEAR(empty.min.x, view.min.x, 1.f);
    EXPECT_NEAR(empty.min.y, view.min.y, 1.f);
    EXPECT_NEAR(empty.max.x, view.max.x, 1.f);
    EXPECT_NEAR(empty.max.y, view.max.y, 1.f);
    editor.Find("view").open = true;
    editor.Frames(4);

    savedSettings = editor.Settings();
    savedConsole = editor.Where("console");
    savedExplorer = editor.Where("explorer");
    savedDetails = editor.Where("details");
    savedView = editor.Where("view");

    // Cargar lo guardado deshace los cambios.
    editor.Find("console").undock = true;
    editor.Find("explorer").open = false;
    editor.Frames(4);
    EXPECT_FALSE(editor.Where("console").docked);
    EXPECT_FALSE(Same(editor.Where("view"), savedView));

    ImGui::LoadIniSettingsFromMemory(savedSettings.c_str(), savedSettings.size()); // entre dos frames, como hace EditorApp
    editor.Find("explorer").open = true;
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 1); // trae el área de acoplamiento, no se rehace
    EXPECT_TRUE(Same(editor.Where("console"), savedConsole) && Same(editor.Where("explorer"), savedExplorer));
    EXPECT_TRUE(Same(editor.Where("details"), savedDetails) && Same(editor.Where("view"), savedView));

    // Restablecer devuelve la predeterminada desde cualquier estado.
    editor.Find("details").undock = true;
    editor.Frames(3);
    EXPECT_FALSE(editor.Where("details").docked);
    editor.reset = true;
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 2);
    EXPECT_TRUE(Same(editor.Where("console"), console) && Same(editor.Where("explorer"), explorer) && Same(editor.Where("details"), details) && Same(editor.Where("view"), view));
    EXPECT_FALSE(editor.Where("loose").docked);
  }

  // Lo guardado se recupera en otra ejecución.
  {
    HeadlessEditor editor;
    ImGui::LoadIniSettingsFromMemory(savedSettings.c_str(), savedSettings.size());
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 0);
    EXPECT_TRUE(Same(editor.Where("console"), savedConsole) && Same(editor.Where("explorer"), savedExplorer));
    EXPECT_TRUE(Same(editor.Where("details"), savedDetails) && Same(editor.Where("view"), savedView));
  }

  // Un texto inválido deja la distribución predeterminada.
  {
    HeadlessEditor editor;
    const std::string garbage = "esto no es una distribución\n[[[\n[Docking][Data]\nDockSpace ID=zz\n";
    ImGui::LoadIniSettingsFromMemory(garbage.c_str(), garbage.size());
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 1);
    EXPECT_TRUE(editor.Where("console").docked && editor.Where("view").docked);
  }

  // Al encoger ningún panel queda fuera.
  {
    HeadlessEditor editor;
    editor.Frames(4);
    ImGui::GetIO().DisplaySize = ImVec2(800.f, 500.f);
    editor.Frames(4);
    for (const char *id : {"console", "explorer", "details", "view"}) {
      const Placement placement = editor.Where(id);
      EXPECT_TRUE(placement.docked && placement.min.x >= -1.f && placement.min.y >= -1.f && placement.max.x <= 801.f && placement.max.y <= 501.f);
      EXPECT_TRUE(placement.max.x - placement.min.x >= 30.f && placement.max.y - placement.min.y >= 30.f);
    }
    ImGui::GetIO().DisplaySize = ImVec2(200.f, 150.f); // más pequeña que el panel suelto
    editor.Frames(4);
    const Placement loose = editor.Where("loose");
    EXPECT_TRUE(loose.handleMin.x < 200.f && loose.handleMin.y < 150.f && loose.handleMax.x > 0.f && loose.handleMax.y > 0.f); // su título se puede agarrar
  }

  // Pone un panel delante aunque otro tenga el foco.
  {
    HeadlessEditor editor;
    editor.panels.push_back({"Tiempo###time", DockSlot::Bottom}); // abajo los paneles comparten pestañas
    editor.Frames(4);
    EXPECT_TRUE(editor.Where("time").node == editor.Where("console").node && editor.Where("console").node != 0);
    editor.afterPanels = [] { ImGui::SetWindowFocus("Consola###console"); }; // un clic dentro de la Consola
    editor.Frames(3);
    EXPECT_TRUE(AeEditor::DockLayout::TabSelected("Consola###console"));
    editor.afterPanels = [] { AeEditor::DockLayout::SelectTab("Tiempo###time"); };
    editor.Frames(3);
    EXPECT_TRUE(AeEditor::DockLayout::TabSelected("Tiempo###time") && !AeEditor::DockLayout::TabSelected("Consola###console"));
  }

  // En una columna alta cada panel tiene su recuadro.
  {
    HeadlessEditor editor(ImVec2(1280.f, 1500.f));
    editor.panels.push_back({"Tiempo###time", DockSlot::Right});
    editor.panels.push_back({"Entrada###input", DockSlot::Right});
    editor.panels.push_back({"Audio###audio", DockSlot::Right, false});
    editor.panels.push_back({"Guardado###save", DockSlot::Bottom});
    float minimum = 0.f;
    editor.afterPanels = [&minimum] { minimum = AeEditor::DockLayout::StackedMinHeight(); };
    editor.Frames(4);
    const Placement details = editor.Where("details"), time = editor.Where("time"), input = editor.Where("input"), view = editor.Where("view");
    EXPECT_TRUE(minimum > 0.f && (view.max.y - view.min.y) / minimum >= 3.f); // la columna da para los tres recuadros
    EXPECT_TRUE(details.docked && time.docked && input.docked && details.tabs == 1 && time.tabs == 1 && input.tabs == 1);
    EXPECT_TRUE(details.node != time.node && time.node != input.node && details.node != input.node);
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 1.f; };
    EXPECT_TRUE(near(details.min.x, time.min.x) && near(time.min.x, input.min.x) && near(details.max.x, time.max.x) && near(time.max.x, input.max.x));
    EXPECT_TRUE(details.max.y <= time.min.y + 1.f && time.max.y <= input.min.y + 1.f); // Detalles arriba, después Tiempo y Entrada
    EXPECT_TRUE(near(details.min.y, view.min.y) && near(input.max.y, view.max.y)); // entre los tres ocupan la columna entera
    const float heights[] = {details.max.y - details.min.y, time.max.y - time.min.y, input.max.y - input.min.y};
    EXPECT_TRUE(*std::max_element(std::begin(heights), std::end(heights)) - *std::min_element(std::begin(heights), std::end(heights)) <= 4.f);
    EXPECT_TRUE(editor.Where("save").node == editor.Where("console").node && editor.Where("console").tabs == 2);
    editor.Find("audio").open = true;
    editor.Frames(3);
    EXPECT_TRUE(editor.Where("audio").docked && editor.Where("audio").node == details.node && editor.Where("details").tabs == 2);
    EXPECT_TRUE(editor.Where("audio").tabSelected && !editor.Where("details").tabSelected); // el que se abre sale delante
  }

  // Sin alto suficiente los paneles comparten recuadro.
  for (const float height : {1100.f, 720.f}) {
    HeadlessEditor editor(ImVec2(1280.f, height));
    editor.panels.push_back({"Tiempo###time", DockSlot::Right});
    editor.panels.push_back({"Entrada###input", DockSlot::Right});
    float minimum = 0.f;
    editor.afterPanels = [&minimum] { minimum = AeEditor::DockLayout::StackedMinHeight(); };
    editor.Frames(4);
    const Placement details = editor.Where("details"), time = editor.Where("time"), input = editor.Where("input"), view = editor.Where("view");
    const int fit = minimum > 0.f ? static_cast<int>((view.max.y - view.min.y) / minimum) : 0;
    if (height > 1000.f) {
      EXPECT_TRUE(fit == 2); // en este alto caben dos recuadros, no tres
      EXPECT_TRUE(details.node == time.node && details.tabs == 2 && input.node != details.node && input.tabs == 1);
      EXPECT_TRUE(details.max.y <= input.min.y + 1.f); // el recuadro compartido arriba, Entrada debajo
    } else {
      EXPECT_TRUE(fit == 1);
      EXPECT_TRUE(details.node == time.node && time.node == input.node && details.tabs == 3);
    }
  }

  // Pestañas en tira junto al borde, de arriba abajo.
  {
    HeadlessEditor editor;
    editor.panels.insert(editor.panels.begin() + 3, {"Tiempo###time", DockSlot::Right}); // antes del suelto para que no reciba el foco
    editor.panels.push_back({"Guardado###save", DockSlot::Bottom});
    editor.Frames(4);
    const float strip = AeEditor::DockLayout::SideTabsWidth();
    const Placement explorer = editor.Where("explorer"), details = editor.Where("details"), time = editor.Where("time"), console = editor.Where("console");
    EXPECT_TRUE(explorer.sideTab && details.sideTab && time.sideTab && !console.sideTab);
    EXPECT_TRUE(explorer.handleMin.x >= explorer.min.x - strip - 0.5f && explorer.handleMax.x <= explorer.min.x + 0.5f); // en la tira izquierda
    EXPECT_NEAR(explorer.handleMin.y, explorer.min.y, 1.f); // la primera pestaña empieza arriba del recuadro
    EXPECT_TRUE(explorer.handleMax.y - explorer.handleMin.y > explorer.handleMax.x - explorer.handleMin.x); // más alta que ancha, nombre girado
    EXPECT_TRUE(details.node == time.node && details.tabs == 2 && details.tabSelected && !time.tabSelected);
    EXPECT_TRUE(details.handleMin.x >= details.max.x - 0.5f && details.handleMax.x <= details.max.x + strip + 0.5f); // en la tira derecha
    EXPECT_TRUE(details.handleMax.y <= time.handleMin.y && time.handleMax.y <= time.max.y); // Detalles arriba y Tiempo debajo, junto al recuadro
    EXPECT_TRUE(console.handleMax.x - console.handleMin.x > console.handleMax.y - console.handleMin.y && console.handleMin.y >= console.min.y - 1.f);
    // Sin barra arriba el contenido empieza más arriba.
    EXPECT_TRUE(editor.Find("explorer").contentTop - explorer.min.y + 5.f < editor.Find("console").contentTop - console.min.y);

    // Los clics en pestañas no las mueven.
    editor.Click(Middle(time.handleMin, time.handleMax));
    EXPECT_TRUE(editor.Where("time").tabSelected && !editor.Where("details").tabSelected);
    EXPECT_TRUE(SameHandle(editor.Where("time"), time) && SameHandle(editor.Where("details"), details));
    editor.Click(Middle(details.handleMin, details.handleMax));
    EXPECT_TRUE(editor.Where("details").tabSelected && !editor.Where("time").tabSelected);

    // Ponerlo delante por código también lo enseña.
    editor.afterPanels = [] { ImGui::SetWindowFocus("Consola###console"); };
    editor.Frames(2);
    editor.afterPanels = [] { AeEditor::DockLayout::SelectTab("Tiempo###time"); };
    editor.Frames(2);
    EXPECT_TRUE(editor.Where("time").tabSelected && !editor.Where("details").tabSelected && AeEditor::DockLayout::TabSelected("Tiempo###time"));
    editor.Click(Middle(details.handleMin, details.handleMax));
    EXPECT_TRUE(editor.Where("details").tabSelected);

    // La X de la pestaña cierra el panel.
    const Placement shown = editor.Where("details");
    EXPECT_TRUE(shown.closeMax.x > shown.closeMin.x && shown.closeMax.y > shown.closeMin.y && Inside(shown.closeMin, shown.handleMin, shown.handleMax) && Inside(shown.closeMax, shown.handleMin, shown.handleMax));
    editor.Click(Middle(shown.closeMin, shown.closeMax));
    EXPECT_FALSE(editor.Find("details").open);
    EXPECT_TRUE(editor.Where("time").tabSelected && editor.Where("time").tabs == 1);

    // Arrastrar la pestaña fuera suelta el panel.
    const ImVec2 drop(400.f, 150.f); // sobre el centro pero lejos de sus casillas de acoplamiento
    editor.Drag(Middle(editor.Where("time").handleMin, editor.Where("time").handleMax), drop);
    const Placement floating = editor.Where("time");
    EXPECT_TRUE(floating.shown && !floating.docked && !floating.sideTab && Inside(drop, floating.handleMin, floating.handleMax));
    EXPECT_NEAR(editor.Where("view").max.x, editor.hostSize.x, 1.f);
    EXPECT_NEAR(editor.Where("console").max.x, editor.hostSize.x, 1.f);
  }

  // Recuerda qué panel estaba delante.
  {
    std::string saved;
    {
      HeadlessEditor editor;
      editor.panels.insert(editor.panels.begin() + 3, {"Tiempo###time", DockSlot::Right});
      editor.Frames(4);
      EXPECT_TRUE(editor.Where("details").tabSelected);
      editor.Click(Middle(editor.Where("time").handleMin, editor.Where("time").handleMax));
      EXPECT_TRUE(editor.Where("time").tabSelected);
      saved = editor.Settings();
    }
    HeadlessEditor editor;
    editor.panels.insert(editor.panels.begin() + 3, {"Tiempo###time", DockSlot::Right});
    ImGui::LoadIniSettingsFromMemory(saved.c_str(), saved.size());
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 0 && editor.Where("time").sideTab && editor.Where("time").tabSelected && !editor.Where("details").tabSelected);
  }

  // Un recuadro central sin barra se recupera.
  {
    HeadlessEditor editor;
    editor.Frames(4);
    std::string settings = editor.Settings();
    char id[32];
    std::snprintf(id, sizeof(id), " ID=0x%08X", editor.Where("console").node);
    const std::size_t at = settings.find(id);
    EXPECT_TRUE(at != std::string::npos);
    if (at != std::string::npos) {
      const std::size_t end = settings.find('\n', at), selected = settings.find(" Selected=", at);
      settings.insert(selected < end ? selected : end, " NoTabBar=1"); // va antes de Selected por el orden de lectura
      ImGui::LoadIniSettingsFromMemory(settings.c_str(), settings.size());
      editor.Frames(4);
      const Placement console = editor.Where("console");
      EXPECT_TRUE(console.docked && !console.sideTab && console.handleMax.y - console.handleMin.y >= 10.f && console.handleMax.x - console.handleMin.x > console.handleMax.y - console.handleMin.y);
    }
  }

  // Una ventana desconocida no tiene sitio.
  {
    HeadlessEditor editor;
    editor.Frames(2);
    EXPECT_FALSE(AeEditor::DockLayout::Describe("No existe###nada").known);
    EXPECT_FALSE(AeEditor::DockLayout::Exists(12345));
    EXPECT_FALSE(AeEditor::DockLayout::DescribeCentral(12345).exists);
  }

  return TestSupport::Result();
}
