// editor.level_editor: el recorrido entero de la edición con ventana, sobre una copia de la raíz de prueba LevelRoot (Isla, level-2d).

// Antes que EditorSession.h: windows.h define la macro MAX_PATH, que choca con SceneDocument::MAX_PATH.
#include "Editor/GameView.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Panels/LevelPanels.h"
#include "Scene/Document/DocumentScene.h"

#include "EditorSession.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <tuple>

namespace {
  using namespace EditorTest;
  namespace Levels = AeEditor::Levels;

  constexpr const char *PROJECT = "Isla";
  constexpr int WAIT_FRAMES = 400; // lo más que se espera a que el juego llegue a su escena

  // Las copias de ejecución de los niveles de Isla: la prueba guarda y refresca, y al acabar las deja como estaban.
  class RunCopies {
  public:
    explicit RunCopies(std::vector<fs::path> folders) : folders_(std::move(folders)) {
      for (const fs::path &folder : folders_) {
        for (const fs::directory_entry &entry : fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied)) {
          if (entry.is_regular_file()) {
            saved_[entry.path()] = ReadBytes(entry.path());
          }
        }
      }
    }
    ~RunCopies() {
      std::error_code ec;
      for (const fs::path &folder : folders_) {
        std::vector<fs::path> added;
        for (const fs::directory_entry &entry : fs::recursive_directory_iterator(folder, ec)) {
          if (entry.is_regular_file() && !saved_.contains(entry.path())) {
            added.push_back(entry.path());
          }
        }
        for (const fs::path &file : added) {
          fs::remove(file, ec);
        }
      }
      for (const auto &[file, bytes] : saved_) {
        if (ReadBytes(file) != bytes) {
          WriteBytes(file, bytes);
        }
      }
    }
    RunCopies(const RunCopies &) = delete;
    RunCopies &operator=(const RunCopies &) = delete;

  private:
    std::vector<fs::path> folders_;
    std::map<fs::path, std::string> saved_;
  };

  std::unique_ptr<Session> OpenEditor(const fs::path &root, std::shared_ptr<Levels::LevelEditor> &levels) {
    SessionOptions options;
    if (const char *captures = std::getenv("AE_TEST_CAPTURES")) {
      options.captures = captures; // solo si se pide: imágenes del recorrido para el acta
    }
    options.root = root;
    options.game = AeEditor::MakeEngineGameView;
    options.project = "ae_level_root";
    options.panels = [&levels](AeEditor::EditorApp &app) {
      AeEditor::AddBuiltinPanels(app);
      levels = AeEditor::AddLevelPanels(app);
    };
    auto session = std::make_unique<Session>(options);
    if (!session->Start()) {
      return nullptr;
    }
    SetClientSize(session->Window(), 1500, 950); // la vista del nivel, holgada: los manipuladores caben enteros
    session->Frames(10);
    session->Run([&session] { session->App().SetWorkspace(AeEditor::Workspace::Levels); }, 8);
    return session;
  }

  bool WaitFor(Session &session, const std::function<bool()> &done, int frames = WAIT_FRAMES) {
    for (int frame = 0; frame < frames; ++frame) {
      if (done()) {
        return true;
      }
      if (!session.Frames(1)) {
        return false;
      }
    }
    return done();
  }

  // El rectángulo de la vista de edición y lo que mide, como lo usó el panel en el último frame.
  struct Canvas {
    ImVec2 min;
    sf::Vector2f size;
  };

  std::optional<Canvas> CanvasOf(Session &session) {
    const std::optional<AeEditor::UiRect> rect = session.App().Probe().Find("level.view");
    if (!rect) {
      std::fprintf(stderr, "la vista del nivel no está a la vista\n");
      return std::nullopt;
    }
    return Canvas{rect->min, {std::floor(rect->max.x - rect->min.x), std::floor(rect->max.y - rect->min.y)}};
  }

  // Dónde cae en la pantalla de Dear ImGui un punto del mundo, con la cámara de la vista de edición.
  ImVec2 Screen(const Canvas &canvas, const Levels::LevelEditor &levels, sf::Vector2f world, sf::Vector2f offset = {}) {
    const sf::Vector2f at = levels.camera.ToScreen(world, canvas.size) + offset;
    return ImVec2(canvas.min.x + at.x, canvas.min.y + at.y);
  }

  sf::Vector2f WorldOf(const Levels::LevelEditor &levels, int id) {
    const Levels::Pose pose = Levels::WorldPose(levels.Session().Edit().Document(), id);
    return {static_cast<float>(pose.position[0]), static_cast<float>(pose.position[1])};
  }

  const SceneDocument::Object *Find(const Levels::LevelEditor &levels, int id) { return levels.Session().Edit().Document().Find(id); }

  // Lo que hay tras un paso, en la salida de la prueba: si algo falla, se ve en qué estado quedó el editor.
  void Trace(const char *step, const Levels::LevelEditor &levels) {
    const Levels::LevelEdit &edit = levels.Session().Edit();
    std::printf("[%s] herramienta %d, principal %d (%zu elegidos), órdenes %zu (última «%s»)", step, static_cast<int>(levels.tool), edit.Primary(),
                edit.Selection().size(), edit.UndoCount(), edit.UndoLabel().c_str());
    if (const SceneDocument::Object *primary = edit.Document().Find(edit.Primary())) {
      const SceneDocument::Transform &t = primary->transform;
      std::printf(", posición (%g, %g), giro %g, escala (%g, %g)", t.position[0], t.position[1], t.rotation, t.scale[0], t.scale[1]);
    }
    std::printf(", estado «%s», jugar: «%s»\n", levels.Status().c_str(), levels.PlayBlocker().c_str());
  }

  // Arrastra un manipulador o un objeto entre dos puntos del mundo, con desplazamientos en píxeles de pantalla.
  void DragWorld(Session &session, const Levels::LevelEditor &levels, sf::Vector2f from, sf::Vector2f to, sf::Vector2f fromOffset = {},
                 sf::Vector2f toOffset = {}) {
    const std::optional<Canvas> canvas = CanvasOf(session);
    if (!canvas) {
      return;
    }
    const ImVec2 start = Screen(*canvas, levels, from, fromOffset);
    const ImVec2 end = Screen(*canvas, levels, to, toOffset);
    session.Drag(start, [end] { return end; });
  }

  // Coloca un objeto nuevo con imagen: lo crea en la jerarquía, le añade la imagen y lo lleva a su sitio con el manipulador.
  int Place(Session &session, Levels::LevelEditor &levels, sf::Vector2f target) {
    if (!session.Click("level.hierarchy.create")) {
      return 0;
    }
    const int id = levels.Session().Edit().Primary();
    EXPECT_TRUE(session.Click("level.inspector.add") && session.Click("level.inspector.add.sprite"));
    EXPECT_TRUE(session.Click("level.tool.move"));
    DragWorld(session, levels, WorldOf(levels, id), target); // del centro del manipulador al destino, con la rejilla
    Trace("colocado", levels);
    return id;
  }

  // El primer frame del juego, en la banda del diseño, frente a la imagen de la vista de edición con la misma cámara.
  int CompareFirstFrame(Session &session, Levels::LevelEditor &levels) {
    AeEditor::GameView *game = session.App().Game();
    if (!game) {
      return -1;
    }
    const std::string before = levels.Session().Edit().Document().ToText();
    if (!session.Click("level.play") || !WaitFor(session, [&] { return game->Scene() == PROJECT && levels.Playing(); })) {
      std::fprintf(stderr, "el juego no llegó a su escena\n");
      return -1;
    }
    const sf::Image frame = game->Texture().getTexture().copyToImage(); // lo compuesto en el frame en que empezó la escena
    const sf::Vector2u size = frame.getSize();
    const unsigned side = std::min(size.x, size.y);
    const sf::Vector2u corner(static_cast<unsigned>(std::lround((size.x - side) / 2.0)), static_cast<unsigned>(std::lround((size.y - side) / 2.0)));
    sf::RenderTexture edit({side, side});
    const auto *camera = Find(levels, 1)->Find<SceneDocument::Camera>();
    AeEditor::DrawLevelImage(levels, edit, sf::View(WorldOf(levels, 1), {static_cast<float>(camera->size[0]), static_cast<float>(camera->size[1])}));
    edit.display();
    const sf::Image image = edit.getTexture().copyToImage();
    int different = 0;
    for (unsigned y = 0; y < side; ++y) {
      for (unsigned x = 0; x < side; ++x) {
        const sf::Color a = frame.getPixel({corner.x + x, corner.y + y});
        const sf::Color b = image.getPixel({x, y});
        if (std::abs(a.r - b.r) > 1 || std::abs(a.g - b.g) > 1 || std::abs(a.b - b.b) > 1) {
          ++different;
        }
      }
    }
    std::printf("primer frame %ux%u, banda %u en (%u, %u): %d píxeles distintos\n", size.x, size.y, side, corner.x, corner.y, different);
    EXPECT_TRUE(session.Click("level.stop"));
    EXPECT_TRUE(!levels.Playing() && levels.Session().Edit().Document().ToText() == before);
    return different;
  }
} // namespace

int main() {
  const fs::path run = AE_TEST_EDITOR_RUN_DIR;
  TestSupport::TempWorkspace workspace("ae_level_editor");
  const fs::path root = workspace.Root() / "LevelRoot";
  fs::copy(AE_TEST_LEVEL_ROOT, root, fs::copy_options::recursive);
  fs::current_path(run); // el motor lee Content/ del directorio de trabajo: la carpeta del editor de la raíz
  const fs::path runScenes = run / "Content" / "Scenes" / PROJECT;
  const fs::path gameScenes = run.parent_path() / "Content" / "Scenes" / PROJECT;
  const RunCopies copies({runScenes, gameScenes});
  const fs::path level = Levels::LevelPath(root, PROJECT, "Nivel1");
  std::string saved;

  {
    std::shared_ptr<Levels::LevelEditor> levels;
    std::unique_ptr<Session> session = OpenEditor(root, levels);
    EXPECT_TRUE(session && levels);
    if (!session || !levels) {
      return TestSupport::Result();
    }
    EXPECT_TRUE(levels->Projects().size() == 1 && levels->Project() == PROJECT);
    EXPECT_TRUE(levels->Levels() == std::vector<std::string>{"Main"});

    // Crear un nivel: el diálogo propone «Nivel1» y lo abre al aceptarlo.
    EXPECT_TRUE(session->Click("level.new") && session->Click("level.dialog.accept"));
    EXPECT_TRUE(levels->Session().IsOpen() && levels->Session().Level() == "Nivel1");
    const std::string initial = levels->Session().Edit().Document().ToText();
    EXPECT_TRUE(ReadBytes(level) == initial && !levels->Session().Dirty());

    // Tres objetos con imagen, cada uno llevado a su sitio de la rejilla de 16 con el manipulador de mover.
    session->Run([&] { session->App().ShowPanel(AeEditor::HIERARCHY_PANEL); }, 4);
    const int a = Place(*session, *levels, {192, 192});
    const int b = Place(*session, *levels, {608, 192});
    const int c = Place(*session, *levels, {400, 608});
    EXPECT_TRUE(a == 2 && b == 3 && c == 4);
    for (const auto &[id, x, y] : {std::tuple{a, 192.0, 192.0}, std::tuple{b, 608.0, 192.0}, std::tuple{c, 400.0, 608.0}}) {
      const SceneDocument::Object *object = Find(*levels, id);
      EXPECT_TRUE(object && object->Find<SceneDocument::Sprite>() && object->transform.position == (SceneDocument::Vector{x, y}));
    }

    // Escalar cada uno con las asas de sus ejes: llevar la punta al 40 % de su largo da 0,4, ajustado a pasos de 0,1.
    const float length = 70.f * session->App().Scale(); // el largo de los manipuladores en pantalla
    EXPECT_TRUE(session->Click("level.tool.scale"));
    for (const int id : {a, b, c}) {
      EXPECT_TRUE(session->Click("level.hierarchy." + std::to_string(id)));
      const sf::Vector2f at = WorldOf(*levels, id);
      Trace("elegido para escalar", *levels);
      DragWorld(*session, *levels, at, at, {length, 0.f}, {length * 0.4f, 0.f});
      Trace("escala x", *levels);
      DragWorld(*session, *levels, at, at, {0.f, length}, {0.f, length * 0.4f});
      Trace("escala y", *levels);
      EXPECT_TRUE(Find(*levels, id)->transform.scale == (SceneDocument::Vector{0.4, 0.4}));
    }

    // Girar B un cuarto de vuelta con el anillo, en pasos de 15 grados.
    EXPECT_TRUE(session->Click("level.tool.rotate") && session->Click("level.hierarchy." + std::to_string(b)));
    DragWorld(*session, *levels, WorldOf(*levels, b), WorldOf(*levels, b), {length, 0.f}, {0.f, length});
    Trace("giro", *levels);
    EXPECT_TRUE(Find(*levels, b)->transform.rotation == 90);

    // Elegir A y B con un recuadro arrastrado sobre el vacío.
    EXPECT_TRUE(session->Click("level.tool.select"));
    DragWorld(*session, *levels, {40, 40}, {760, 330});
    Trace("recuadro", *levels);
    EXPECT_TRUE(levels->Session().Edit().Selection().size() == 2 && levels->Session().Edit().IsSelected(a) &&
                levels->Session().Edit().IsSelected(b));

    // Cambiar el padre de C arrastrándolo sobre A en la jerarquía: no se mueve en el mundo.
    {
      const std::optional<AeEditor::UiRect> from = session->App().Probe().Find("level.hierarchy." + std::to_string(c));
      const std::optional<AeEditor::UiRect> to = session->App().Probe().Find("level.hierarchy." + std::to_string(a));
      EXPECT_TRUE(from && to);
      if (from && to) {
        session->Drag(from->Center(), [&session, a] {
          const std::optional<AeEditor::UiRect> target = session->App().Probe().Find("level.hierarchy." + std::to_string(a));
          return target ? target->Center() : ImVec2();
        });
        session->Frames(4);
      }
      EXPECT_TRUE(Find(*levels, c)->parent == a);
      const sf::Vector2f world = WorldOf(*levels, c);
      EXPECT_TRUE(std::fabs(world.x - 400.f) < 1e-3f && std::fabs(world.y - 608.f) < 1e-3f);
    }

    // Renombrar B en la jerarquía con un doble clic.
    EXPECT_TRUE(session->DoubleClick("level.hierarchy." + std::to_string(b)));
    session->Type(L"Bloque");
    session->PressEnter();
    session->Frames(4);
    EXPECT_TRUE(Find(*levels, b)->name == "Bloque");

    // Duplicar A con su hija y eliminar B.
    EXPECT_TRUE(session->Click("level.hierarchy." + std::to_string(a)) && session->Click("level.hierarchy.duplicate"));
    EXPECT_TRUE(Find(*levels, 5) && Find(*levels, 6) && Find(*levels, 6)->parent == 5);
    EXPECT_TRUE(session->Click("level.tool.rotate"));
    session->Capture("niveles-edicion"); // con B elegido y su anillo, antes de eliminarlo
    EXPECT_TRUE(session->Click("level.hierarchy." + std::to_string(b)) && session->Click("level.hierarchy.delete"));
    EXPECT_TRUE(!Find(*levels, b));

    // Deshacer todas las órdenes devuelve los bytes de partida y rehacerlas, los finales.
    const std::string final = levels->Session().Edit().Document().ToText();
    const std::size_t orders = levels->Session().Edit().UndoCount();
    std::printf("órdenes en el historial: %zu\n", orders);
    EXPECT_TRUE(orders == 20); // tres altas, tres imágenes, tres movimientos, seis escalas, giro, padre, nombre, duplicar y eliminar
    for (std::size_t i = 0; i < orders; ++i) {
      EXPECT_TRUE(session->Click("level.undo"));
    }
    EXPECT_TRUE(levels->Session().Edit().Document().ToText() == initial && !levels->Session().Dirty());
    for (std::size_t i = 0; i < orders; ++i) {
      EXPECT_TRUE(session->Click("level.redo"));
    }
    EXPECT_TRUE(levels->Session().Edit().Document().ToText() == final);

    // Guardar: los bytes del documento en la raíz y en las dos copias de ejecución.
    session->Run([&] { session->App().ShowPanel(AeEditor::LEVELS_PANEL); }, 4);
    EXPECT_TRUE(session->Click("level.save"));
    saved = ReadBytes(level);
    EXPECT_TRUE(saved == final && !levels->Session().Dirty());
    EXPECT_TRUE(ReadBytes(runScenes / "Nivel1.json") == final && ReadBytes(gameScenes / "Nivel1.json") == final);

    // Jugar y detener: el juego carga la copia del editor y el nivel en edición conserva sus bytes.
    AeEditor::GameView *game = session->App().Game();
    EXPECT_TRUE(game != nullptr);
    if (game) {
      Trace("antes de jugar", *levels);
      EXPECT_TRUE(session->Click("level.play"));
      Trace("tras pulsar Jugar", *levels);
      EXPECT_TRUE(WaitFor(*session, [&] { return game->Scene() == PROJECT && levels->Playing(); }));
      DocumentScene *scene = levels->GameScene();
      EXPECT_TRUE(scene && scene->Snapshot() && scene->Level() == "Nivel1" && scene->World().Document() == levels->Session().Edit().Document());
      session->Frames(30);
      session->Capture("niveles-jugando");
      EXPECT_TRUE(session->Click("level.stop"));
      EXPECT_TRUE(!levels->Playing() && game->Playback() == PlaybackState::Stopped && scene && !scene->Snapshot());
      EXPECT_TRUE(levels->Session().Edit().Document().ToText() == final && ReadBytes(level) == saved && !levels->Session().Dirty());
    }
    EXPECT_TRUE(session->Close());
  }

  {
    // Reabrir: lo guardado vuelve idéntico.
    std::shared_ptr<Levels::LevelEditor> levels;
    std::unique_ptr<Session> session = OpenEditor(root, levels);
    EXPECT_TRUE(session && levels);
    if (!session || !levels) {
      return TestSupport::Result();
    }
    EXPECT_TRUE(levels->Levels() == (std::vector<std::string>{"Main", "Nivel1"}));
    EXPECT_TRUE(session->Click("level.list.Nivel1") && session->Click("level.open"));
    EXPECT_TRUE(levels->Session().IsOpen() && levels->Session().Edit().Document().ToText() == saved);

    // Elegir con la vista de otro tamaño: el objeto visible más alto bajo el ratón, en dos tamaños de ventana.
    session->Run([&] { session->App().ShowPanel(AeEditor::LEVEL_VIEW_PANEL); }, 4);
    for (const sf::Vector2i window : {sf::Vector2i(1100, 760), sf::Vector2i(1500, 860)}) {
      SetClientSize(session->Window(), window.x, window.y);
      session->Frames(20);
      EXPECT_TRUE(session->Click("level.tool.select"));
      const std::optional<Canvas> canvas = CanvasOf(*session);
      EXPECT_TRUE(canvas.has_value());
      if (!canvas) {
        continue;
      }
      // La copia de A (5) y la de C (6) van detrás de sus originales en el documento: son las de encima.
      session->Click(Screen(*canvas, *levels, {192, 192}));
      const int overA = levels->Session().Edit().Primary();
      session->Click(Screen(*canvas, *levels, {400, 608}));
      const int overC = levels->Session().Edit().Primary();
      std::printf("vista %gx%g: sobre A %d, sobre C %d\n", canvas->size.x, canvas->size.y, overA, overC);
      EXPECT_TRUE(overA == 5 && overC == 6);
    }

    // El cambio hecho fuera se detecta y no se pisa.
    const std::string outside = saved + "\n";
    WriteBytes(level, outside);
    session->Run([&] { session->App().ShowPanel(AeEditor::HIERARCHY_PANEL); }, 4);
    EXPECT_TRUE(session->DoubleClick("level.hierarchy.2"));
    session->Type(L"Ancla");
    session->PressEnter();
    session->Frames(4);
    EXPECT_TRUE(levels->Session().Dirty());
    session->Run([&] { session->App().ShowPanel(AeEditor::LEVELS_PANEL); }, 4);
    EXPECT_TRUE(session->Click("level.save"));
    EXPECT_TRUE(ReadBytes(level) == outside && levels->ChangedOutside() && levels->StatusIsError() && levels->Session().Dirty());

    // La vista de edición y el primer frame del juego coinciden: un nivel con fondo opaco, imagen girada, recorte, tinte y animación.
    session->Run([&] { levels->Session().Edit().CancelPreview(); }, 1);
    session->Run([&] { (void)levels->Session().Reload(); }, 2); // descarta el nombre nuevo: el nivel queda como en el disco
    session->Run([&] { (void)levels->CreateLevel("Comparar"); }, 6);
    EXPECT_TRUE(levels->Session().Level() == "Comparar");
    session->Run(
        [&] {
          Levels::LevelEdit &edit = levels->Session().Edit();
          const sf::Texture *background = levels->Texture("Background.png");
          const sf::Texture *icon = levels->Texture("Icon.png");
          if (!background || !icon) {
            return;
          }
          int id = 0;
          (void)edit.Create("Fondo", "fondo", std::nullopt, {400, 400}, &id);
          SceneDocument::Sprite cover;
          cover.texture = "Background.png";
          cover.origin = {background->getSize().x / 2.0, background->getSize().y / 2.0};
          (void)edit.AddComponent(id, cover);
          SceneDocument::Transform wide = edit.Document().Find(id)->transform;
          wide.scale = {820.0 / background->getSize().x, 820.0 / background->getSize().y}; // un poco más que lo que ve la cámara
          (void)edit.SetTransforms({{id, wide}}, "Scale");
          SceneDocument::Sprite sprite;
          sprite.texture = "Icon.png";
          sprite.origin = {icon->getSize().x / 2.0, icon->getSize().y / 2.0};
          (void)edit.Create("Girada", "mundo", std::nullopt, {300, 350}, &id);
          (void)edit.AddComponent(id, sprite);
          SceneDocument::Transform turned = edit.Document().Find(id)->transform;
          turned.rotation = 30;
          turned.scale = {0.5, 0.35};
          (void)edit.SetTransforms({{id, turned}}, "Turn");
          SceneDocument::Sprite cropped = sprite;
          cropped.rect = SceneDocument::PixelRect{0, 0, static_cast<int>(icon->getSize().x / 2), static_cast<int>(icon->getSize().y / 2)};
          cropped.color = {255, 120, 90, 200};
          (void)edit.Create("Recorte", "mundo", std::nullopt, {560, 520}, &id);
          (void)edit.AddComponent(id, cropped);
          (void)edit.Create("Animada", "mundo", std::nullopt, {180, 600}, &id);
          (void)edit.AddComponent(id, sprite);
          SceneDocument::Animation clip;
          clip.first = 3;
          clip.frames = 2;
          clip.fps = 1;
          clip.columns = 2;
          clip.frameSize = {static_cast<int>(icon->getSize().x / 2), static_cast<int>(icon->getSize().y / 2)};
          (void)edit.AddComponent(id, clip);
          (void)levels->Save();
        },
        4);
    EXPECT_TRUE(levels->Session().Edit().Document().objects.size() == 5 && !levels->Session().Dirty());
    session->Run([&] { session->App().ShowPanel(AeEditor::LEVEL_VIEW_PANEL); }, 4);
    EXPECT_TRUE(CompareFirstFrame(*session, *levels) == 0);

    // Cerrar con cambios sin guardar pregunta antes; Descartar cierra.
    session->Run([&] { (void)levels->Session().Edit().Rename(2, "Otro"); }, 2);
    PostMessageW(session->Window(), WM_CLOSE, 0, 0);
    EXPECT_TRUE(session->Frames(6)); // sigue abierto: la guarda pregunta
    EXPECT_TRUE(levels->Asking() == Levels::Pending::CloseEditor && session->App().ClosePending());
    EXPECT_TRUE(session->Click("level.ask.discard"));
    EXPECT_TRUE(!session->Frames(3)); // ya salió del bucle
  }

  return TestSupport::Result();
}
