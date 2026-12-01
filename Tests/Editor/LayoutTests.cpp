#include "Editor/DockLayout.h"
#include "Editor/LayoutStore.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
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

  // Editor de mentira sobre un Dear ImGui sin ventana ni OpenGL: el mismo anfitrión y los mismos paneles que monta EditorApp.
  struct Panel {
    const char *window; // nombre de ventana de Dear ImGui, con su identidad tras ###
    DockSlot slot;
    bool open = true;
    bool undock = false; // el próximo frame lo suelta de su nodo, como si el usuario lo arrastrara fuera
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
    std::function<void()> afterPanels; // se ejecuta una vez en el próximo frame, tras los paneles, como lo que EditorApp hace al dibujarlos

    explicit HeadlessEditor(ImVec2 display = ImVec2(1280.f, 720.f)) {
      ImGui::CreateContext();
      ImGuiIO &io = ImGui::GetIO();
      io.IniFilename = nullptr;
      io.LogFilename = nullptr;
      io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
      io.DisplaySize = display;
      unsigned char *pixels = nullptr;
      int width = 0, height = 0;
      io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height); // construye el atlas en memoria: no hay tarjeta gráfica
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
            assignments.push_back({panel.window, panel.slot});
          }
          AeEditor::DockLayout::BuildDefault(dockspace, hostSize, assignments);
          reset = false;
          ++defaultsBuilt;
        }
        ImGui::DockSpace(dockspace);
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
          ImGui::Begin(panel.window);
          ImGui::TextUnformatted("contenido");
          ImGui::End();
        }
        if (afterPanels) {
          std::exchange(afterPanels, nullptr)();
        }
        ImGui::Render(); // cierra el frame; nadie dibuja el resultado
      }
    }

    Placement Where(const char *id) { return AeEditor::DockLayout::Describe(Find(id).window); }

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

  // Dos rectángulos se pisan si comparten área (tocarse por un borde no cuenta).
  bool Overlap(const Placement &a, const Placement &b) {
    return a.min.x < b.max.x - 1.f && b.min.x < a.max.x - 1.f && a.min.y < b.max.y - 1.f && b.min.y < a.max.y - 1.f;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // Nombres de distribución: texto libre con tildes, pero acotado y sin caracteres de control.
  {
    EXPECT_TRUE(AeEditor::CheckLayoutName("Depuración 2") == LayoutNameProblem::None);
    EXPECT_TRUE(AeEditor::CheckLayoutName("") == LayoutNameProblem::Empty);
    EXPECT_TRUE(AeEditor::CheckLayoutName(" con espacio delante") == LayoutNameProblem::InvalidCharacter);
    EXPECT_TRUE(AeEditor::CheckLayoutName("con espacio detrás ") == LayoutNameProblem::InvalidCharacter);
    EXPECT_TRUE(AeEditor::CheckLayoutName("dos\nlíneas") == LayoutNameProblem::InvalidCharacter);
    EXPECT_TRUE(AeEditor::CheckLayoutName("cortado \xC3") == LayoutNameProblem::InvalidCharacter); // UTF-8 a medias
    std::string longest; // 48 caracteres de dos bytes: el límite cuenta caracteres, no bytes
    for (int i = 0; i < 48; ++i) {
      longest += "ñ";
    }
    EXPECT_TRUE(AeEditor::CheckLayoutName(longest) == LayoutNameProblem::None);
    EXPECT_TRUE(AeEditor::CheckLayoutName(longest + "ñ") == LayoutNameProblem::TooLong);
  }

  // Nombre de archivo: solo ASCII, derivado del nombre, y nunca un nombre reservado de Windows.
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

  // Guardar, listar y cargar una distribución con nombre: ida y vuelta exacta, en un archivo de nombre ASCII.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    AeEditor::LayoutStore store(workspace.Root() / "home");
    EXPECT_TRUE(store.List().empty());
    EXPECT_FALSE(store.Exists("Depuración"));

    const AeEditor::Layout saved = SampleLayout("Depuración");
    EXPECT_TRUE(static_cast<bool>(store.Save(saved)));
    EXPECT_TRUE(Names(store.Folder()) == std::vector<std::string>{"depuracion.json"});
    EXPECT_TRUE(store.Exists("Depuración"));
    EXPECT_FALSE(store.Exists("depuración")); // otro nombre: mayúsculas y minúsculas cuentan

    const std::vector<AeEditor::LayoutEntry> entries = store.List();
    EXPECT_TRUE(entries.size() == 1 && entries.front().name == "Depuración" && entries.front().status == DocumentStatus::Ok);

    AeEditor::Layout loaded;
    EXPECT_TRUE(static_cast<bool>(store.Load("Depuración", loaded)));
    EXPECT_TRUE(loaded.name == saved.name && loaded.workspace == saved.workspace && loaded.panels == saved.panels && loaded.imgui == saved.imgui);
    EXPECT_TRUE(store.Load("No existe", loaded).status == DocumentStatus::Missing);
    EXPECT_TRUE(store.Save(SampleLayout(" mal nombre")).status == DocumentStatus::Invalid);
  }

  // El mismo nombre sustituye su archivo; dos nombres distintos que darían el mismo archivo conviven.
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

  // Distribución dañada: aparece con su diagnóstico, no se puede cargar y ningún guardado reutiliza su archivo.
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

  // Sesión: sin archivo no hay nada que recuperar; guardada, vuelve entera con el tamaño de la ventana.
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

  // Escena de la vista de juego (4C.7): vuelve con la sesión del editor de una raíz; vacía no se escribe y otro tipo se ignora.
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

  // Monitores de los paneles fuera de la principal (4E.4): vuelven con la distribución; sin ellos no se escribe el campo.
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
    // Un campo con otra forma deja la sesión sin usar, con la causa, como cualquier otro campo dañado.
    WriteBytes(home / "session.json", R"({"schemaVersion": 1, "layout": {"panels": {}, "imgui": "", "monitors": [{"panel": "x", "monitor": 2}]}})");
    AeEditor::Session wrong;
    const AeEditor::DocumentResult damaged = AeEditor::LayoutStore(home).LoadSession(wrong);
    EXPECT_TRUE(damaged.status == DocumentStatus::Damaged && damaged.message.find("monitors[0]") != std::string::npos);
  }

  // Sesión dañada, o con otra forma: se diagnostica, leerla no la toca y el siguiente guardado la aparta entera.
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

  // Una sesión escrita por un editor más nuevo no se sustituye.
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

  // Un tamaño de ventana imposible se descarta sin invalidar la sesión.
  {
    const TestSupport::TempWorkspace workspace("ae_editor_layout");
    const fs::path home = workspace.Root() / "home";
    WriteBytes(home / "session.json", R"({"schemaVersion": 1, "window": {"width": 99999999, "height": -4, "maximized": "sí"}, "layout": {"panels": {}, "imgui": ""}})");
    AeEditor::Session session;
    EXPECT_TRUE(static_cast<bool>(AeEditor::LayoutStore(home).LoadSession(session)));
    EXPECT_TRUE(session.window.width == 0 && session.window.height == 0 && !session.window.maximized);
  }

  // Distribución predeterminada (Docs 12 §6): abajo a todo lo ancho; izquierda, centro y derecha encima; el suelto, flotando.
  std::string savedSettings;
  Placement savedConsole, savedExplorer, savedDetails, savedView;
  {
    HeadlessEditor editor;
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 1);
    const Placement console = editor.Where("console"), explorer = editor.Where("explorer"), details = editor.Where("details");
    const Placement view = editor.Where("view"), loose = editor.Where("loose");
    for (const Placement &docked : {console, explorer, details, view}) {
      EXPECT_TRUE(docked.known && docked.shown && docked.docked && docked.inDockSpace && docked.tabs == 1 && docked.tabSelected);
      EXPECT_TRUE(docked.handleMax.x > docked.handleMin.x && docked.handleMin.y >= docked.min.y - 1.f && docked.handleMax.y <= docked.max.y); // tiene pestaña por donde agarrarlo
    }
    EXPECT_TRUE(loose.known && loose.shown && !loose.docked && !loose.inDockSpace);
    EXPECT_NEAR(console.min.x, 0.f, 1.f);
    EXPECT_NEAR(console.max.x, editor.hostSize.x, 1.f);
    EXPECT_NEAR(console.max.y, editor.hostSize.y, 1.f);
    EXPECT_NEAR(console.max.y - console.min.y, editor.hostSize.y * 0.28f, 4.f);
    EXPECT_NEAR(explorer.min.x, 0.f, 1.f);
    EXPECT_NEAR(explorer.min.y, 0.f, 1.f);
    EXPECT_NEAR(explorer.max.x - explorer.min.x, editor.hostSize.x * 0.20f, 4.f);
    EXPECT_NEAR(details.max.x, editor.hostSize.x, 1.f);
    EXPECT_TRUE(explorer.max.x <= view.min.x + 1.f && view.max.x <= details.min.x + 1.f); // izquierda, centro, derecha
    EXPECT_TRUE(view.max.y <= console.min.y + 1.f && explorer.max.y <= console.min.y + 1.f && details.max.y <= console.min.y + 1.f);
    EXPECT_FALSE(Overlap(console, explorer) || Overlap(console, details) || Overlap(console, view) || Overlap(explorer, view) || Overlap(details, view));

    const AeEditor::DockLayout::Central central = AeEditor::DockLayout::DescribeCentral(editor.dockspace);
    EXPECT_TRUE(central.exists && !central.empty); // la vista está acoplada en el nodo central
    EXPECT_NEAR(central.min.x, view.min.x, 1.f);

    // Cerrar un panel conserva su sitio: los vecinos ocupan el hueco y, al reabrirlo, vuelve al mismo nodo.
    editor.Find("details").open = false;
    editor.Frames(4);
    EXPECT_FALSE(editor.Where("details").shown);
    EXPECT_NEAR(editor.Where("view").max.x, editor.hostSize.x, 1.f);
    editor.Find("details").open = true;
    editor.Frames(4);
    EXPECT_TRUE(Same(editor.Where("details"), details) && editor.Where("details").node == details.node);
    EXPECT_TRUE(Same(editor.Where("view"), view));

    // Con el nodo central sin panel, el área central existe y está vacía: ahí va el aviso «Sin proyecto abierto».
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

    // Cambiar de distribución en caliente: se suelta un panel, se cierra otro y cargar lo guardado deja todo como estaba.
    editor.Find("console").undock = true;
    editor.Find("explorer").open = false;
    editor.Frames(4);
    EXPECT_FALSE(editor.Where("console").docked);
    EXPECT_FALSE(Same(editor.Where("view"), savedView));

    ImGui::LoadIniSettingsFromMemory(savedSettings.c_str(), savedSettings.size()); // entre dos frames, como hace EditorApp
    editor.Find("explorer").open = true;
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 1); // la distribución cargada trae el área de acoplamiento: no se reconstruye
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

  // Lo guardado se recupera en otra ejecución: un Dear ImGui nuevo lo carga antes de su primer frame.
  {
    HeadlessEditor editor;
    ImGui::LoadIniSettingsFromMemory(savedSettings.c_str(), savedSettings.size());
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 0);
    EXPECT_TRUE(Same(editor.Where("console"), savedConsole) && Same(editor.Where("explorer"), savedExplorer));
    EXPECT_TRUE(Same(editor.Where("details"), savedDetails) && Same(editor.Where("view"), savedView));
  }

  // Un texto que no es una distribución no deja el editor vacío: falta el área de acoplamiento y se construye la predeterminada.
  {
    HeadlessEditor editor;
    const std::string garbage = "esto no es una distribución\n[[[\n[Docking][Data]\nDockSpace ID=zz\n";
    ImGui::LoadIniSettingsFromMemory(garbage.c_str(), garbage.size());
    editor.Frames(4);
    EXPECT_TRUE(editor.defaultsBuilt == 1);
    EXPECT_TRUE(editor.Where("console").docked && editor.Where("view").docked);
  }

  // Al encoger la ventana los paneles acoplados se reparten el espacio y el suelto sigue al alcance: ninguno queda fuera.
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

  // Poner un panel al frente de su zona funciona aunque el foco lo tenga otro de la misma zona (4C.8).
  // Dear ImGui vuelve a elegir la pestaña de la ventana con el foco, así que el foco pasa al panel pedido.
  {
    HeadlessEditor editor;
    editor.panels.push_back({"Tiempo###time", DockSlot::Right});
    editor.Frames(4);
    EXPECT_TRUE(editor.Where("time").node == editor.Where("details").node && editor.Where("details").node != 0);
    editor.afterPanels = [] { ImGui::SetWindowFocus("Detalles###details"); }; // un clic dentro de Detalles
    editor.Frames(3);
    EXPECT_TRUE(AeEditor::DockLayout::TabSelected("Detalles###details"));
    editor.afterPanels = [] { AeEditor::DockLayout::SelectTab("Tiempo###time"); };
    editor.Frames(3);
    EXPECT_TRUE(AeEditor::DockLayout::TabSelected("Tiempo###time") && !AeEditor::DockLayout::TabSelected("Detalles###details"));
  }

  // Una ventana que Dear ImGui no conoce no tiene sitio que describir.
  {
    HeadlessEditor editor;
    editor.Frames(2);
    EXPECT_FALSE(AeEditor::DockLayout::Describe("No existe###nada").known);
    EXPECT_FALSE(AeEditor::DockLayout::Exists(12345));
    EXPECT_FALSE(AeEditor::DockLayout::DescribeCentral(12345).exists);
  }

  return TestSupport::Result();
}
