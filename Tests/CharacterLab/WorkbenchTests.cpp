// Sesión de CharacterLab sin ventana (5B.1, R34): catálogo de la raíz, dibujos, autoguardado y cambios de raíz o proyecto.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Workbench.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/
  constexpr Rgba RED{255, 0, 0, 255};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  // Descriptor mínimo: Workbench solo mira el ID y la referencia del catálogo.
  AeProject::Descriptor Game(const std::string &id, std::optional<AeProject::CharacterCatalogRef> catalog = std::nullopt) {
    AeProject::Descriptor descriptor;
    descriptor.id = id;
    descriptor.characterCatalog = std::move(catalog);
    return descriptor;
  }

  const AeProject::CharacterCatalogRef FIXTURE_A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const AeProject::CharacterCatalogRef FIXTURE_A101{"fixture-a", "1.0.1", "Characters/FixtureA/1.0.1/catalog.json"};
  const AeProject::CharacterCatalogRef MISSING{"perdido", "1.0.0", "Characters/Perdido/1.0.0/catalog.json"};

  // Lo que la sesión manda a la Consola.
  struct Messages {
    std::vector<std::string> info;
    std::vector<std::string> errors;

    Workbench::Report Sink() {
      return [this](bool error, const std::string &text) { (error ? errors : info).push_back(text); };
    }
    bool Said(const std::string &part) const {
      for (const std::vector<std::string> *list : {&info, &errors}) {
        for (const std::string &text : *list) {
          if (Contains(text, part)) {
            return true;
          }
        }
      }
      return false;
    }
  };
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_workbench");
  const fs::path root = workspace.Root() / "Raiz";
  fs::create_directories(root / "Content");
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, root / "Content", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const std::vector<AeProject::Descriptor> games = {Game("Rota", MISSING), Game("Isla", FIXTURE_A), Game("Faro")};
  const fs::path folder = DrawingsFolder(root, "Isla");

  Messages messages;
  {
    Workbench bench(messages.Sink());
    // Sin raíz no hay proyectos; con ella, solo los que declaran catálogo, ordenados por ID.
    bench.Sync({}, games, 1);
    EXPECT_TRUE(bench.Projects().empty() && bench.Selected() == nullptr);
    bench.Sync(root, games, 1);
    EXPECT_TRUE(bench.Projects().size() == 2 && bench.Projects()[0].id == "Isla" && bench.Projects()[1].id == "Rota");
    EXPECT_FALSE(bench.Select("Faro")); // sin catálogo no se puede elegir
    std::string problem;
    EXPECT_FALSE(bench.Create("Cabeza", 16, 16, problem));
    EXPECT_TRUE(Contains(problem, "choose a project first"));

    // 1. El catálogo lo abre y lo valida el Character System del motor.
    EXPECT_TRUE(bench.Select("Isla") && bench.Selected() != nullptr && bench.Catalog().catalog != nullptr && bench.Catalog().problems.empty());
    EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0" && !bench.Catalog().catalog->Model().Parts().empty());
    EXPECT_TRUE(messages.Said("CharacterLab opened the catalog fixture-a@1.0.0 of Isla"));
    EXPECT_TRUE(bench.Drawings().empty() && bench.Folder() == folder);

    // 2. Crear: se guarda en seguida, dentro de la raíz y fuera de Content/; los nombres no se repiten ni con otras mayúsculas.
    EXPECT_TRUE(bench.Create("Cabeza", 16, 16, problem) && bench.Document() != nullptr && bench.DrawingName() == "Cabeza");
    EXPECT_TRUE(fs::exists(folder / "Cabeza.json") && !bench.Dirty() && bench.Drawings() == (std::vector<std::string>{"Cabeza"}));
    EXPECT_FALSE(bench.Create("cabeza", 8, 8, problem));
    EXPECT_TRUE(Contains(problem, "already exists"));
    EXPECT_FALSE(bench.Create("mal nombre", 8, 8, problem) || bench.Create("Grande", MAX_SIDE + 1, 8, problem));
    EXPECT_TRUE(bench.DrawingName() == "Cabeza"); // los intentos fallidos no cambian el dibujo abierto

    // 3. Autoguardado: tras dos segundos sin tocarlo, nunca a mitad de una transacción.
    DrawingDocument *document = bench.Document();
    EXPECT_TRUE(document->AddLayer("Ojos") && document->Paint(3, 4, RED) && bench.Dirty());
    bench.Tick(10.0); // ve el cambio: el reloj empieza aquí
    bench.Tick(11.5);
    EXPECT_TRUE(bench.Dirty() && !bench.Saving());
    // Se escribe fuera del frame (H-56): Tick lo deja en marcha y vuelve, y se puede seguir pintando; en el disco queda lo que había al empezar.
    const std::optional<std::string> started = WriteDrawing(*document, problem);
    bench.Tick(12.0);
    EXPECT_TRUE(bench.Saving());
    EXPECT_TRUE(document->Paint(6, 6, RED));
    // Termina en su hilo: un Tick posterior lo anota sin que nadie lo espere (como mucho, cinco segundos).
    for (int i = 1; i <= 500 && bench.Saving(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      bench.Tick(12.0 + 0.001 * i);
    }
    EXPECT_TRUE(!bench.Saving() && bench.Dirty() && started && Read(folder / "Cabeza.json") == *started);
    bench.Tick(13.0);
    bench.Tick(15.0);
    bench.Settle();
    EXPECT_TRUE(!bench.Dirty() && Read(folder / "Cabeza.json") == *WriteDrawing(*document, problem));
    document->Begin("arrastre");
    document->Paint(5, 5, RED);
    bench.Tick(20.0);
    bench.Tick(30.0);
    EXPECT_TRUE(bench.Dirty() && !bench.Saving()); // la transacción sigue abierta: no se escribe
    document->End();
    bench.Tick(31.0);
    bench.Settle();
    EXPECT_TRUE(!bench.Dirty());

    // 4. Cerrar guarda; abrir lo devuelve tal cual, con otra identidad para los paneles.
    EXPECT_TRUE(document->Paint(0, 0, RED));
    const std::uint64_t serial = bench.DocumentSerial();
    EXPECT_TRUE(bench.Close(problem) && bench.Document() == nullptr && bench.DocumentSerial() != serial);
    EXPECT_TRUE(bench.Open("Cabeza", problem) && bench.Document() != nullptr);
    EXPECT_TRUE(bench.Document()->Layers().Count() == 2 && bench.Document()->Composite().At(0, 0) == RED && !bench.Document()->CanUndo());
    EXPECT_FALSE(bench.Open("Falta", problem));
    EXPECT_TRUE(Contains(problem, "Falta.json: does not exist") && bench.DrawingName() == "Cabeza"); // sigue abierto el que había

    // 5. Un guardado que falla se dice una vez y no pierde nada: el dibujo sigue abierto hasta que se pueda guardar.
    bench.Document()->Paint(1, 0, RED);
    fs::create_directories(folder / "Cabeza.json.tmp");
    EXPECT_FALSE(bench.Close(problem));
    EXPECT_TRUE(!problem.empty() && bench.Document() != nullptr && bench.Dirty() && !bench.SaveProblem().empty());
    const std::size_t errors = messages.errors.size();
    EXPECT_FALSE(bench.Save(problem));
    EXPECT_TRUE(messages.errors.size() == errors); // la misma causa no se repite en la Consola
    EXPECT_FALSE(bench.Select("Rota")); // tampoco se cambia de proyecto con el dibujo sin guardar
    EXPECT_TRUE(bench.Selected() != nullptr && bench.Selected()->id == "Isla");
    fs::remove(folder / "Cabeza.json.tmp");
    EXPECT_TRUE(bench.Save(problem) && !bench.Dirty() && bench.SaveProblem().empty());

    // 6. Otro proyecto: guarda y cierra el dibujo. Un catálogo ausente se diagnostica sin romper nada.
    bench.Document()->Paint(2, 0, RED);
    EXPECT_TRUE(bench.Select("Rota") && bench.Document() == nullptr && bench.Catalog().catalog == nullptr && !bench.Catalog().problems.empty());
    EXPECT_TRUE(messages.Said("could not open the catalog perdido@1.0.0 of Rota") && bench.Drawings().empty());
    std::optional<DrawingDocument> saved = LoadDrawing(folder / "Cabeza.json", problem);
    EXPECT_TRUE(saved && saved->Composite().At(2, 0) == RED);

    // 7. El descriptor cambia la versión del catálogo: se abre la nueva sin elegir otra vez.
    EXPECT_TRUE(bench.Select("Isla"));
    bench.Sync(root, {Game("Isla", FIXTURE_A101), Game("Rota", MISSING)}, 2);
    EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.1");

    // 8. El proyecto deja de declarar catálogo: su dibujo se guarda y se cierra y no queda ninguno elegido.
    EXPECT_TRUE(bench.Open("Cabeza", problem));
    bench.Document()->Paint(3, 0, RED);
    bench.Sync(root, {Game("Isla"), Game("Rota", MISSING)}, 3);
    EXPECT_TRUE(bench.Selected() == nullptr && bench.Document() == nullptr && bench.Projects().size() == 1);
    saved = LoadDrawing(folder / "Cabeza.json", problem);
    EXPECT_TRUE(saved && saved->Composite().At(3, 0) == RED);

    // 9. Otra raíz: guarda y cierra el dibujo, y la lista de proyectos es la de la nueva.
    bench.Sync(root, games, 4);
    EXPECT_TRUE(bench.Select("Isla") && bench.Open("Cabeza", problem));
    bench.Document()->Paint(4, 0, RED);
    bench.Sync(workspace.Root() / "Otra", {}, 1);
    EXPECT_TRUE(bench.Document() == nullptr && bench.Projects().empty() && bench.Root() == workspace.Root() / "Otra");
    saved = LoadDrawing(folder / "Cabeza.json", problem);
    EXPECT_TRUE(saved && saved->Composite().At(4, 0) == RED);

    // 10. Al destruirse (cerrar el editor) guarda el dibujo abierto.
    bench.Sync(root, games, 5);
    EXPECT_TRUE(bench.Select("Isla") && bench.Open("Cabeza", problem));
    bench.Document()->Paint(5, 0, RED);
  }
  std::string problem;
  const std::optional<DrawingDocument> last = LoadDrawing(folder / "Cabeza.json", problem);
  EXPECT_TRUE(last && last->Composite().At(5, 0) == RED);
  // Nada salió de su carpeta: Content/ sigue siendo solo el catálogo de prueba.
  EXPECT_FALSE(fs::exists(root / "Content" / "Cabeza.json") || fs::exists(root / "Games" / "Projects" / "Cabeza.json"));
  return TestSupport::Result();
}
