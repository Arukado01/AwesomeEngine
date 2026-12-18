// editor.level_commands: el nivel en edición sin ventana, con sus órdenes, deshacer y rehacer, portapapeles, historial y archivos.
#include "Editor/Levels/LevelEdit.h"
#include "Editor/Levels/LevelFiles.h"
#include "Editor/Levels/LevelMath.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeEditor::Levels;

  std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void WriteBytes(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  SceneDocument::Sprite Sprite(const std::string &texture) {
    SceneDocument::Sprite sprite;
    sprite.texture = texture;
    sprite.origin = {16, 16};
    return sprite;
  }

  const SceneDocument::Object &Object(const LevelEdit &edit, int id) { return *edit.Document().Find(id); }

  // El recorrido entero sobre el modelo: deshacer todas las órdenes da los bytes de partida y rehacerlas, los finales.
  void UndoEverything() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    const std::string initial = edit.Document().ToText();
    const std::uint64_t start = edit.State();

    int a = 0, b = 0, c = 0;
    EXPECT_TRUE(edit.Create("A", "mundo", std::nullopt, {100, 100}, &a));
    EXPECT_TRUE(edit.Create("B", "mundo", std::nullopt, {300, 100}, &b));
    EXPECT_TRUE(edit.Create("C", "fondo", std::nullopt, {500, 400}, &c));
    EXPECT_TRUE(a == 2 && b == 3 && c == 4 && edit.Document().nextId == 5);
    EXPECT_TRUE(edit.Primary() == c && edit.Selection().size() == 1); // lo creado queda elegido
    for (const int id : {a, b, c}) {
      EXPECT_TRUE(edit.AddComponent(id, Sprite("Icon.png")));
    }

    SceneDocument::Transform moved = Object(edit, a).transform;
    moved.position = {128, 96};
    EXPECT_TRUE(edit.SetTransforms({{a, moved}}, "Move"));
    SceneDocument::Transform turned = Object(edit, b).transform;
    turned.rotation = 45;
    EXPECT_TRUE(edit.SetTransforms({{b, turned}}, "Rotate"));
    SceneDocument::Transform grown = Object(edit, c).transform;
    grown.scale = {2, 0.5};
    EXPECT_TRUE(edit.SetTransforms({{c, grown}}, "Scale"));

    edit.Select({a, b});
    EXPECT_TRUE(edit.Selection().size() == 2 && edit.Primary() == b);
    edit.ToggleSelection(c);
    EXPECT_TRUE(edit.Selection().size() == 3 && edit.Primary() == c);
    edit.ToggleSelection(a);
    EXPECT_TRUE(edit.Selection().size() == 2 && !edit.IsSelected(a));

    EXPECT_TRUE(edit.SetParent(c, a)); // C pasa a colgar de A sin moverse en el mundo
    EXPECT_TRUE(Object(edit, c).parent == a);
    const Pose world = WorldPose(edit.Document(), c);
    EXPECT_NEAR(world.position[0], 500, 1e-6);
    EXPECT_NEAR(world.position[1], 400, 1e-6);
    EXPECT_TRUE(Object(edit, c).transform.position == (SceneDocument::Vector{372, 304}));

    EXPECT_TRUE(edit.Rename(b, "Bloque"));
    EXPECT_TRUE(Object(edit, b).name == "Bloque");

    EXPECT_TRUE(edit.Duplicate({a})); // A y su hija C, con ID nuevos, justo detrás de C
    EXPECT_TRUE(edit.Selection() == std::vector<int>{5});
    EXPECT_TRUE(edit.Document().Find(5) && edit.Document().Find(6) && edit.Document().Find(6)->parent == 5);
    EXPECT_TRUE(edit.Document().Find(5)->name == "A" && edit.Document().Find(6)->name == "C");
    EXPECT_TRUE(edit.Document().nextId == 7);

    EXPECT_TRUE(edit.Delete({a})); // con su hija
    EXPECT_TRUE(!edit.Document().Find(a) && !edit.Document().Find(c) && edit.Document().Find(b));
    EXPECT_TRUE(edit.Document().nextId == 7); // los ID no se reutilizan

    const std::string final = edit.Document().ToText();
    const std::size_t orders = edit.UndoCount();
    EXPECT_TRUE(orders == 13); // tres altas, tres imágenes, mover, girar, escalar, padre, nombre, duplicar y eliminar
    std::size_t undone = 0;
    while (edit.Undo()) {
      ++undone;
    }
    EXPECT_TRUE(undone == orders);
    EXPECT_TRUE(edit.Document().ToText() == initial);
    EXPECT_TRUE(edit.State() == start); // de vuelta en el estado de partida: no hay cambios sin guardar
    std::size_t redone = 0;
    while (edit.Redo()) {
      ++redone;
    }
    EXPECT_TRUE(redone == orders);
    EXPECT_TRUE(edit.Document().ToText() == final);
    EXPECT_TRUE(edit.UndoLabel() == "Delete");
  }

  // Una orden que dejaría el nivel inválido no entra: el documento no cambia y se dice por qué.
  void InvalidOrdersRefused() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    int a = 0;
    EXPECT_TRUE(edit.Create("A", "mundo", std::nullopt, {0, 0}, &a));
    const std::string before = edit.Document().ToText();
    const std::size_t history = edit.UndoCount();

    SceneDocument::Transform flat = Object(edit, a).transform;
    flat.scale = {0, 1};
    const Outcome zero = edit.SetTransforms({{a, flat}}, "Scale");
    EXPECT_TRUE(!zero && zero.reason == "the level would not be valid" && SceneDocument::HasErrors(zero.problems));
    EXPECT_TRUE(!edit.Create("B", "nada", std::nullopt, {0, 0})); // capa que no existe
    EXPECT_TRUE(!edit.Rename(a, "")); // un objeto necesita nombre
    EXPECT_TRUE(!edit.Rename(99, "X")); // objeto que no existe
    EXPECT_TRUE(!edit.AddComponent(a, SceneDocument::Animation{})); // animación sin imagen
    EXPECT_TRUE(edit.AddComponent(a, Sprite("Icon.png")));
    EXPECT_TRUE(!edit.AddComponent(a, Sprite("Otro.png"))); // dos imágenes en un objeto
    SceneDocument::Sprite outside = Sprite("../Config.json");
    EXPECT_TRUE(!edit.SetComponent(a, 0, outside, "Sprite")); // ruta que sale de Content/Textures
    EXPECT_TRUE(!edit.SetParent(a, a));
    const Outcome same = edit.Rename(a, "A");
    EXPECT_TRUE(!same && same.reason.empty()); // sin cambios no hay orden
    EXPECT_TRUE(edit.UndoCount() == history + 1);
    EXPECT_TRUE(edit.Undo());
    EXPECT_TRUE(edit.Document().ToText() == before);
  }

  // Cambiar de padre conserva la pose en el mundo; un ciclo no se admite.
  void ParentsKeepWorldPose() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    int parent = 0, child = 0;
    EXPECT_TRUE(edit.Create("Padre", "mundo", std::nullopt, {200, 200}, &parent));
    EXPECT_TRUE(edit.Create("Hijo", "mundo", std::nullopt, {260, 200}, &child));
    SceneDocument::Transform turned = Object(edit, parent).transform;
    turned.rotation = 90;
    turned.scale = {2, 2};
    EXPECT_TRUE(edit.SetTransforms({{parent, turned}}, "Turn"));
    EXPECT_TRUE(edit.SetParent(child, parent));
    // En el padre girado 90 grados y con escala 2, el punto (260, 200) queda a 30 unidades sobre su eje y negativo.
    const SceneDocument::Transform &local = Object(edit, child).transform;
    EXPECT_NEAR(local.position[0], 0, 1e-9);
    EXPECT_NEAR(local.position[1], -30, 1e-9);
    EXPECT_NEAR(local.rotation, -90, 1e-9);
    EXPECT_NEAR(local.scale[0], 0.5, 1e-9);
    const Pose world = WorldPose(edit.Document(), child);
    EXPECT_NEAR(world.position[0], 260, 1e-6);
    EXPECT_NEAR(world.position[1], 200, 1e-6);
    EXPECT_NEAR(world.rotation, 0, 1e-9);
    EXPECT_NEAR(world.scale[0], 1, 1e-9);

    const Outcome cycle = edit.SetParent(parent, child);
    EXPECT_TRUE(!cycle && cycle.reason.find("cannot hang") != std::string::npos);
    EXPECT_TRUE(edit.SetParent(child, std::nullopt)); // de vuelta a la raíz, en el mismo sitio
    EXPECT_TRUE(Object(edit, child).transform.position == (SceneDocument::Vector{260, 200}));
    EXPECT_TRUE(Object(edit, child).transform.rotation == 0 && Object(edit, child).transform.scale == (SceneDocument::Vector{1, 1}));
  }

  // Subir y bajar entre hermanos cambia la posición en el documento, no la de los demás.
  void SiblingsReorder() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    int a = 0, b = 0, c = 0;
    edit.Create("A", "mundo", std::nullopt, {0, 0}, &a);
    edit.Create("B", "mundo", std::nullopt, {0, 0}, &b);
    edit.Create("C", "mundo", a, {0, 0}, &c);
    const auto ids = [&] {
      std::vector<int> order;
      for (const SceneDocument::Object &object : edit.Document().objects) {
        order.push_back(object.id);
      }
      return order;
    };
    EXPECT_TRUE(ids() == (std::vector<int>{1, a, b, c}));
    EXPECT_TRUE(edit.MoveAmongSiblings(b, -1));
    EXPECT_TRUE(ids() == (std::vector<int>{1, b, a, c}));
    EXPECT_TRUE(edit.MoveAmongSiblings(1, 1)); // la cámara baja por debajo de B
    EXPECT_TRUE(ids() == (std::vector<int>{b, 1, a, c}));
    EXPECT_TRUE(!edit.MoveAmongSiblings(c, 1)); // C es la única hija de A: no hay a dónde ir
    EXPECT_TRUE(edit.Undo() && edit.Undo() && ids() == (std::vector<int>{1, a, b, c}));
  }

  // Un arrastre deja una sola orden; cancelarlo o soltar sin mover no deja ninguna.
  void DragsAreOneOrder() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    int a = 0;
    edit.Create("A", "mundo", std::nullopt, {0, 0}, &a);
    const std::size_t history = edit.UndoCount();
    const std::uint64_t state = edit.State();
    const SceneDocument start = edit.Document();

    edit.BeginPreview();
    for (int step = 1; step <= 20; ++step) {
      EXPECT_TRUE(edit.Preview([&](SceneDocument &document, std::string &) {
        document.Find(a)->transform.position = {step * 4.0, 0};
        return true;
      }));
    }
    EXPECT_TRUE(edit.State() != state); // en vivo ya se ve como cambio
    EXPECT_TRUE(!edit.Preview([&](SceneDocument &document, std::string &) {
      document.Find(a)->transform.scale = {0, 0}; // inválido: se ignora y queda lo último bueno
      return true;
    }));
    EXPECT_TRUE(Object(edit, a).transform.position == (SceneDocument::Vector{80, 0}));
    EXPECT_TRUE(edit.CommitPreview("Move"));
    EXPECT_TRUE(edit.UndoCount() == history + 1 && edit.UndoLabel() == "Move");
    EXPECT_TRUE(edit.Undo() && edit.Document() == start && edit.State() == state);

    edit.BeginPreview();
    (void)edit.Preview([&](SceneDocument &document, std::string &) {
      document.Find(a)->transform.position = {50, 50};
      return true;
    });
    edit.CancelPreview();
    EXPECT_TRUE(edit.Document() == start && edit.State() == state);

    edit.BeginPreview();
    EXPECT_TRUE(!edit.CommitPreview("Move")); // un clic sin arrastre
    EXPECT_TRUE(edit.State() == state && edit.UndoCount() == history && edit.CanRedo());
  }

  // Copiar y pegar: con los hijos, ID nuevos, la capa que falte cambiada por la primera y solo dentro del mismo proyecto.
  void CopyAndPaste() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    int parent = 0, child = 0;
    edit.Create("Padre", "fondo", std::nullopt, {10, 10}, &parent);
    edit.Create("Hijo", "fondo", parent, {20, 20}, &child);
    EXPECT_TRUE(edit.Copy({child, parent}, "Isla")); // el hijo va con su padre una sola vez
    EXPECT_TRUE(!edit.CanPaste("Otra") && edit.CanPaste("Isla"));
    EXPECT_TRUE(!edit.Paste("Otra", std::nullopt));

    SceneDocument other = NewLevel("Nivel2", {800, 800});
    other.layers = {{"suelo", 0, true, false}};
    other.objects.front().layer = "suelo";
    edit.Reset(other); // otro nivel del mismo proyecto: el portapapeles sigue
    EXPECT_TRUE(edit.Paste("Isla", std::nullopt));
    const SceneDocument &pasted = edit.Document();
    EXPECT_TRUE(pasted.objects.size() == 3 && pasted.nextId == 4);
    EXPECT_TRUE(pasted.objects[1].id == 2 && pasted.objects[1].name == "Padre" && !pasted.objects[1].parent);
    EXPECT_TRUE(pasted.objects[2].id == 3 && pasted.objects[2].parent == 2);
    EXPECT_TRUE(pasted.objects[1].layer == "suelo" && pasted.objects[2].layer == "suelo");
    EXPECT_TRUE(edit.Selection() == std::vector<int>{2});
    EXPECT_TRUE(edit.Paste("Isla", 1)); // bajo la cámara, otra vez con ID nuevos
    EXPECT_TRUE(edit.Document().Find(4)->parent == 1 && edit.Document().Find(5)->parent == 4);
  }

  // El historial guarda las últimas órdenes; las más antiguas se olvidan.
  void HistoryIsBounded() {
    LevelEdit edit;
    edit.Reset(NewLevel("Nivel1", {800, 800}));
    for (int i = 0; i < 250; ++i) {
      EXPECT_TRUE(edit.Rename(1, "Camara" + std::to_string(i)));
    }
    EXPECT_TRUE(edit.UndoCount() == LevelEdit::MAX_HISTORY);
    while (edit.Undo()) {
    }
    EXPECT_TRUE(edit.Document().Find(1)->name == "Camara49");
  }

  // Los archivos: crear, listar, abrir, guardar y reabrir con los mismos bytes, el cambio de fuera, duplicar, renombrar y la papelera.
  void LevelFilesProtocol() {
    TestSupport::TempWorkspace workspace("ae_level_files");
    const fs::path root = workspace.Root() / "Raiz";
    const fs::path run = workspace.Root() / "run";
    const fs::path editorRun = run / "Editor";
    fs::create_directories(run / "Content");
    fs::create_directories(editorRun / "Content");
    fs::create_directories(workspace.Root() / "sin-configurar");

    EXPECT_TRUE(CreateLevel(root, "Isla", "Main", {800, 600}));
    const std::string created = ReadBytes(LevelPath(root, "Isla", "Main"));
    EXPECT_TRUE(created == NewLevel("Main", {800, 600}).ToText());
    EXPECT_TRUE(CreateLevel(root, "Isla", "Main", {800, 600}).status == FileStatus::Exists);
    EXPECT_TRUE(ReadBytes(LevelPath(root, "Isla", "Main")) == created);
    EXPECT_TRUE(CreateLevel(root, "Isla", "2Mal", {800, 600}).status == FileStatus::InvalidName);
    EXPECT_TRUE(CreateLevel(root, "Isla", "CON", {800, 600}).status == FileStatus::InvalidName);
    EXPECT_TRUE(CreateLevel(root, "Isla", "bosque", {800, 600}));
    WriteBytes(LevelsFolder(root, "Isla") / "notas.txt", "no es un nivel");
    EXPECT_TRUE(ListLevels(root, "Isla") == (std::vector<std::string>{"bosque", "Main"}));

    LevelSession session;
    session.SetRunFolders({run, editorRun, workspace.Root() / "sin-configurar"});
    EXPECT_TRUE(session.Open(root, "Isla", "Main"));
    EXPECT_TRUE(session.IsOpen() && !session.Dirty() && session.Bytes() == created);
    int a = 0;
    EXPECT_TRUE(session.Edit().Create("Roca", "mundo", std::nullopt, {64, 64}, &a));
    EXPECT_TRUE(session.Dirty());
    const FileResult saved = session.Save();
    EXPECT_TRUE(saved.status == FileStatus::Ok && saved.warnings.empty());
    EXPECT_TRUE(!session.Dirty());
    const std::string written = session.Edit().Document().ToText();
    EXPECT_TRUE(ReadBytes(LevelPath(root, "Isla", "Main")) == written);
    // La copia de ejecución de cada carpeta configurada queda al día; la que no tiene Content/ no se crea.
    EXPECT_TRUE(ReadBytes(LevelPath(run, "Isla", "Main")) == written);
    EXPECT_TRUE(ReadBytes(LevelPath(editorRun, "Isla", "Main")) == written);
    EXPECT_TRUE(!fs::exists(workspace.Root() / "sin-configurar" / "Content"));
    EXPECT_TRUE(session.Save().status == FileStatus::Unchanged);

    // Cerrar y reabrir: los mismos bytes y el mismo documento.
    session.Close();
    EXPECT_TRUE(!session.IsOpen());
    EXPECT_TRUE(session.Open(root, "Isla", "Main"));
    EXPECT_TRUE(session.Edit().Document().ToText() == written && session.Bytes() == written);

    // Deshacer hasta lo guardado vuelve a dejarlo sin cambios.
    EXPECT_TRUE(session.Edit().Rename(a, "Piedra"));
    EXPECT_TRUE(session.Dirty());
    EXPECT_TRUE(session.Edit().Undo() && !session.Dirty());

    // Un cambio hecho fuera se detecta y no se pisa; sobrescribir solo si se pide.
    EXPECT_TRUE(session.Edit().Rename(a, "Piedra"));
    const std::string outside = written + "\n";
    WriteBytes(LevelPath(root, "Isla", "Main"), outside);
    EXPECT_TRUE(session.ChangedOutside());
    const FileResult conflict = session.Save();
    EXPECT_TRUE(conflict.status == FileStatus::ChangedOutside && conflict.message.find("changed outside") != std::string::npos);
    EXPECT_TRUE(ReadBytes(LevelPath(root, "Isla", "Main")) == outside && session.Dirty());
    EXPECT_TRUE(session.Save(true).status == FileStatus::Ok);
    EXPECT_TRUE(ReadBytes(LevelPath(root, "Isla", "Main")) == session.Edit().Document().ToText() && !session.ChangedOutside());

    // Quitado fuera: tampoco se escribe; recargar descarta la edición.
    EXPECT_TRUE(session.Edit().Rename(a, "Canto"));
    fs::remove(LevelPath(root, "Isla", "Main"));
    EXPECT_TRUE(session.ChangedOutside() && session.Save().status == FileStatus::ChangedOutside);
    EXPECT_TRUE(!fs::exists(LevelPath(root, "Isla", "Main")));
    EXPECT_TRUE(session.Reload().status == FileStatus::Missing && session.IsOpen() && session.Dirty()); // lo abierto sigue
    EXPECT_TRUE(session.Save(true));
    EXPECT_TRUE(session.Edit().Rename(a, "Guijarro") && session.Reload() && !session.Dirty());
    EXPECT_TRUE(session.Edit().Document().Find(a)->name == "Canto");

    // Duplicar, renombrar y eliminar: nada se pisa y lo apartado queda en .ae-trash con sus bytes.
    const std::string main = ReadBytes(LevelPath(root, "Isla", "Main"));
    EXPECT_TRUE(DuplicateLevel(root, "Isla", "Main", "Copia"));
    SceneDocument copy = *SceneDocument::Parse(ReadBytes(LevelPath(root, "Isla", "Copia")), "copia").document;
    EXPECT_TRUE(copy.name == "Copia" && copy.objects == SceneDocument::Parse(main, "main").document->objects);
    EXPECT_TRUE(DuplicateLevel(root, "Isla", "Main", "bosque").status == FileStatus::Exists);
    EXPECT_TRUE(RenameLevel(root, "Isla", "Copia", "Cueva"));
    EXPECT_TRUE(!fs::exists(LevelPath(root, "Isla", "Copia")) && fs::exists(LevelPath(root, "Isla", "Cueva")));
    EXPECT_TRUE(SceneDocument::Load(LevelPath(root, "Isla", "Cueva"), "cueva").document->name == "Cueva");
    EXPECT_TRUE(RenameLevel(root, "Isla", "Cueva", "bosque").status == FileStatus::Exists);
    const std::string cave = ReadBytes(LevelPath(root, "Isla", "Cueva"));
    const FileResult removed = DeleteLevel(root, "Isla", "Cueva");
    EXPECT_TRUE(removed && removed.message.find(".ae-trash/Cueva-") != std::string::npos);
    EXPECT_TRUE(ListLevels(root, "Isla") == (std::vector<std::string>{"bosque", "Main"}));
    std::vector<fs::path> trashed;
    for (const fs::directory_entry &entry : fs::directory_iterator(LevelsFolder(root, "Isla") / LEVEL_TRASH)) {
      trashed.push_back(entry.path());
    }
    EXPECT_TRUE(trashed.size() == 2); // Copia, al renombrarla, y Cueva
    bool kept = false;
    for (const fs::path &file : trashed) {
      kept = kept || ReadBytes(file) == cave;
    }
    EXPECT_TRUE(kept);
    EXPECT_TRUE(DeleteLevel(root, "Isla", "Cueva").status == FileStatus::Missing);
  }

  // Un nivel que no se puede abrir no sustituye al abierto y su archivo no cambia.
  void UnreadableLevelsStayIntact() {
    TestSupport::TempWorkspace workspace("ae_level_unreadable");
    const fs::path root = workspace.Root();
    EXPECT_TRUE(CreateLevel(root, "Isla", "Main", {800, 800}));
    const std::string future = "{\"schemaVersion\": 99, \"name\": \"Futuro\"}\n";
    WriteBytes(LevelPath(root, "Isla", "Futuro"), future);
    WriteBytes(LevelPath(root, "Isla", "Roto"), "{ no es json");
    std::string misnamed = NewLevel("Otro", {800, 800}).ToText();
    WriteBytes(LevelPath(root, "Isla", "Nombre"), misnamed);

    LevelSession session;
    EXPECT_TRUE(session.Open(root, "Isla", "Main"));
    const FileResult newer = session.Open(root, "Isla", "Futuro");
    EXPECT_TRUE(newer.status == FileStatus::Unreadable && !newer.problems.empty() && newer.problems.front().code == "future-version");
    EXPECT_TRUE(Sha256Hex(ReadBytes(LevelPath(root, "Isla", "Futuro"))) == Sha256Hex(future));
    EXPECT_TRUE(session.Open(root, "Isla", "Roto").status == FileStatus::Unreadable);
    const FileResult mismatch = session.Open(root, "Isla", "Nombre");
    EXPECT_TRUE(mismatch.status == FileStatus::Unreadable && mismatch.message.find("'Otro'") != std::string::npos);
    EXPECT_TRUE(session.Open(root, "Isla", "Falta").status == FileStatus::Missing);
    EXPECT_TRUE(session.Level() == "Main" && session.IsOpen()); // lo abierto sigue abierto
  }
} // namespace

int main() {
  UndoEverything();
  InvalidOrdersRefused();
  ParentsKeepWorldPose();
  SiblingsReorder();
  DragsAreOneOrder();
  CopyAndPaste();
  HistoryIsBounded();
  LevelFilesProtocol();
  UnreadableLevelsStayIntact();
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  return TestSupport::Result();
}
