// Asistente «Nuevo proyecto» sin ventana (ED-03, 4C.2). Lo que crea es idéntico byte a byte a lo que crea ae-project create
// con las mismas opciones; su plan es el de ae-project plan; y cada conflicto se ve con archivo y campo antes de escribir.
#include "Editor/CreateWizard.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Cli.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {
  const fs::path CATALOG = AeProject::Text::PathFromUtf8(AE_TEST_CATALOG_DIR);
  const std::string TITLE = "Isla del tesoro";
  const std::string CONTROLS = "Flechas: mover\nEsc: pausa y ayuda"; // con un salto de línea, como lo escribiría el autor

  std::string ReadBytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  std::map<std::string, std::string> Tree(const fs::path &root) {
    std::map<std::string, std::string> files;
    if (!fs::exists(root)) {
      return files;
    }
    for (const fs::directory_entry &entry : fs::recursive_directory_iterator(root)) {
      if (entry.is_regular_file()) {
        files[AeProject::Text::PathToUtf8(entry.path().lexically_relative(root))] = ReadBytes(entry.path());
      }
    }
    return files;
  }

  struct CliRun {
    int code = 0;
    std::string out;
  };

  CliRun Cli(std::vector<std::string> arguments) {
    std::ostringstream out, err;
    arguments.insert(arguments.begin() + 1, {"--catalog", AeProject::Text::PathToUtf8(CATALOG)});
    const int code = AeProject::RunCli(arguments, AeProject::CliDefaults{CATALOG, {"AE_ENABLE_LAN=OFF"}}, out, err);
    return {code, out.str() + err.str()};
  }

  std::vector<std::string> IslaArguments(const char *command, const fs::path &root) {
    return {command, "--root", AeProject::Text::PathToUtf8(root), "--id", "Isla", "--profile", "minimal@1", "--enable", "save-json",
            "--part", "Rules", "--title", TITLE, "--controls", CONTROLS, "--order", "3"};
  }

  // Una línea de la salida de plan que nombra el archivo con su estado.
  bool PlanLists(const std::string &output, const std::string &label, const std::string &path) {
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
      if (line.rfind("  " + label, 0) == 0 && line.find(path) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  bool Mentions(const std::vector<AeProject::Problem> &problems, const std::string &file, const std::string &field) {
    for (const AeProject::Problem &problem : problems) {
      if (problem.file.find(file) != std::string::npos && problem.field.find(field) != std::string::npos) {
        return true;
      }
    }
    return false;
  }

  void Print(const char *what, const std::vector<AeProject::Problem> &problems) {
    for (const AeProject::Problem &problem : problems) {
      std::printf("%s: %s\n", what, AeProject::Format(problem).c_str());
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_create_wizard");
  const AeProject::Catalog catalog = AeProject::LoadCatalog(CATALOG);
  const AeProject::Options options = {{"AE_ENABLE_LAN", false}};
  const fs::path wizardRoot = workspace.Root() / "asistente" / "Archipielago";
  const fs::path cliRoot = workspace.Root() / "cli" / "Archipielago";

  // 1. Cada paso dice lo que le falta y no deja avanzar hasta que está bien.
  AeEditor::CreateWizard wizard(catalog, options);
  EXPECT_TRUE(wizard.Step() == AeEditor::WizardStep::Location && wizard.Input().request.profile == "minimal@1");
  EXPECT_FALSE(wizard.Next());
  EXPECT_TRUE(wizard.StepProblems(AeEditor::WizardStep::Location).size() == 2); // falta la carpeta y falta el ID
  wizard.Edit().root = wizardRoot;
  wizard.Edit().request.id = "isla"; // empieza por minúscula: no sirve como namespace
  EXPECT_FALSE(wizard.Next());
  EXPECT_TRUE(Mentions(wizard.StepProblems(AeEditor::WizardStep::Location), "", "id"));
  wizard.Edit().projectName = "mal nombre"; // con espacio: no sirve de target de CMake
  wizard.Edit().request.id = "Isla";
  EXPECT_FALSE(wizard.Next());
  wizard.Edit().projectName.clear();
  EXPECT_TRUE(wizard.Next() && wizard.Step() == AeEditor::WizardStep::Profile);
  EXPECT_TRUE(wizard.Next() && wizard.Step() == AeEditor::WizardStep::Capabilities);
  const std::vector<AeEditor::CapabilityChoice> choices = AeEditor::CapabilityChoices(catalog, "minimal@1");
  EXPECT_TRUE(std::ranges::any_of(choices, [](const AeEditor::CapabilityChoice &c) { return c.id == "save-json" && c.available && !c.defaultOn; }));
  // character-2d está publicada desde F5A: se ofrece apagada y disponible.
  EXPECT_TRUE(std::ranges::any_of(choices, [](const AeEditor::CapabilityChoice &c) { return c.id == "character-2d" && c.available && !c.defaultOn; }));
  // La LAN del perfil táctico de sigilo está publicada desde 7B: se ofrece apagada y disponible, ya sin fase pendiente.
  const std::vector<AeEditor::CapabilityChoice> stealth = AeEditor::CapabilityChoices(catalog, "tactical-stealth@1");
  EXPECT_TRUE(std::ranges::any_of(stealth, [](const AeEditor::CapabilityChoice &c) { return c.id == "lan" && c.available && c.phase.empty() && !c.defaultOn; }));
  wizard.Edit().request.enable = {"save-json"};
  EXPECT_TRUE(wizard.Next() && wizard.Step() == AeEditor::WizardStep::Menu);
  wizard.Edit().request.title = TITLE;
  wizard.Edit().request.controls = CONTROLS;
  wizard.Edit().request.order = 1000; // fuera de rango
  EXPECT_FALSE(wizard.Next());
  EXPECT_TRUE(Mentions(wizard.StepProblems(AeEditor::WizardStep::Menu), "", "menu.order"));
  wizard.Edit().request.order = 3;
  EXPECT_TRUE(wizard.Next() && wizard.Step() == AeEditor::WizardStep::Parts);
  wizard.Edit().request.parts = {"rules"}; // un par también debe ser un identificador válido
  EXPECT_FALSE(wizard.Next());
  wizard.Edit().request.parts = {"Rules"};
  EXPECT_TRUE(wizard.Next() && wizard.Step() == AeEditor::WizardStep::Plan);
  EXPECT_FALSE(wizard.Next()); // el último paso no tiene siguiente
  wizard.Back();
  EXPECT_TRUE(wizard.Step() == AeEditor::WizardStep::Parts);
  EXPECT_TRUE(wizard.Next());

  // 2. El plan mostrado es el de ae-project plan: los mismos archivos con el mismo estado y el mismo descriptor.
  const std::optional<AeProject::CreatePlan> &plan = wizard.Plan();
  EXPECT_TRUE(plan.has_value() && wizard.Problems().empty() && wizard.CanCreate());
  const CliRun cliPlan = Cli(IslaArguments("plan", wizardRoot));
  EXPECT_TRUE(cliPlan.code == AeProject::EXIT_OK);
  if (plan) {
    EXPECT_TRUE(plan->files.size() >= 8); // raíz (2), cuatro fuentes, el par (2) y el descriptor
    for (const AeProject::FilePlan &file : plan->files) {
      EXPECT_TRUE(PlanLists(cliPlan.out, AeProject::FileStatusLabel(file.status), file.file.path));
      EXPECT_TRUE(file.status == AeProject::FileStatus::New);
    }
    EXPECT_TRUE(cliPlan.out.find(plan->descriptorBytes) != std::string::npos);
  }
  EXPECT_FALSE(fs::exists(wizardRoot)); // planificar no escribe

  // 3. Crear desde el asistente y con la línea de órdenes en otra carpeta: los mismos archivos, byte a byte.
  EXPECT_TRUE(wizard.Create());
  EXPECT_TRUE(wizard.Report().has_value() && wizard.Report()->outcome == AeProject::Outcome::Created);
  EXPECT_TRUE(Cli(IslaArguments("create", cliRoot)).code == AeProject::EXIT_OK);
  const std::map<std::string, std::string> fromWizard = Tree(wizardRoot), fromCli = Tree(cliRoot);
  EXPECT_TRUE(fromWizard.size() >= 8 && fromWizard == fromCli);
  for (const char *file : {"CMakeLists.txt", "Content/Config.json", "Games/Projects/Isla.json", "Games/Include/Config/IslaConfig.h", "Games/Include/Types/IslaTypes.h",
                           "Games/Include/Isla.h", "Games/Source/Isla.cpp", "Games/Include/Isla/Rules.h", "Games/Source/Isla/Rules.cpp"}) {
    EXPECT_TRUE(fromWizard.count(file) == 1);
  }
  const std::string descriptor = ReadBytes(wizardRoot / "Games" / "Projects" / "Isla.json");
  EXPECT_TRUE(descriptor.find("Isla del tesoro") != std::string::npos && descriptor.find("save-json") != std::string::npos);
  // Después de crear, el mismo plan dice que ya está completo y no se puede volver a crear.
  EXPECT_TRUE(wizard.Plan().has_value() && wizard.Plan()->complete && !wizard.CanCreate());

  // 4. Un segundo juego, oculto, en la misma raíz: los archivos de raíz se respetan y el resultado vuelve a coincidir.
  AeEditor::WizardInput hidden;
  hidden.root = wizardRoot;
  hidden.existingRoot = true;
  hidden.request.id = "Faro";
  hidden.request.hidden = true;
  wizard.Reset(hidden);
  EXPECT_TRUE(wizard.CanCreate());
  if (wizard.Plan()) {
    for (const AeProject::FilePlan &file : wizard.Plan()->files) {
      if (file.file.role == AeProject::FileRole::Root) {
        EXPECT_TRUE(file.status == AeProject::FileStatus::Kept);
      }
    }
  }
  EXPECT_TRUE(wizard.Create());
  EXPECT_TRUE(Cli({"create", "--root", AeProject::Text::PathToUtf8(cliRoot), "--id", "Faro", "--profile", "minimal@1", "--hidden"}).code == AeProject::EXIT_OK);
  EXPECT_TRUE(Tree(wizardRoot) == Tree(cliRoot));
  EXPECT_TRUE(ReadBytes(wizardRoot / "Games" / "Projects" / "Faro.json").find("\"visible\": false") != std::string::npos);

  // 5. Tres conflictos (ED-03). Cada uno aparece con archivo y campo antes de escribir, y no deja archivos.
  // ID repetido: otro juego «Isla» en la misma raíz, con otro título.
  {
    AeEditor::WizardInput repeated;
    repeated.root = wizardRoot;
    repeated.existingRoot = true;
    repeated.request.id = "Isla";
    repeated.request.title = std::string("Otra isla");
    wizard.Reset(repeated);
    const std::map<std::string, std::string> before = Tree(wizardRoot);
    EXPECT_FALSE(wizard.CanCreate());
    Print("ID repetido", wizard.Problems());
    EXPECT_TRUE(!wizard.Problems().empty() && Mentions(wizard.Problems(), "Games/Projects/Isla.json", ""));
    EXPECT_FALSE(wizard.Create());
    EXPECT_TRUE(Tree(wizardRoot) == before);
    const CliRun cli = Cli({"plan", "--root", AeProject::Text::PathToUtf8(wizardRoot), "--id", "Isla", "--profile", "minimal@1", "--title", "Otra isla"});
    EXPECT_TRUE(cli.code == AeProject::EXIT_CONFLICT); // la línea de órdenes ve el mismo conflicto
  }
  // Perfil planificado: no se puede elegir y el plan lo dice con su campo.
  {
    // Los perfiles del catálogo ya están todos publicados: se prueba con una copia en la que el de sigilo vuelve a esperar su fase.
    const fs::path later = workspace.Root() / "catalogo-futuro";
    fs::create_directories(later);
    fs::copy(CATALOG / "Catalog", later / "Catalog", fs::copy_options::recursive);
    fs::copy(CATALOG / "Templates", later / "Templates", fs::copy_options::recursive);
    const fs::path profile = later / "Catalog" / "Profiles" / "tactical-stealth@1.json";
    std::string json = ReadBytes(profile);
    const auto swap = [&json](const std::string &from, const std::string &to) {
      const std::size_t at = json.find(from);
      EXPECT_TRUE(at != std::string::npos);
      if (at != std::string::npos) {
        json.replace(at, from.size(), to);
      }
    };
    swap("\"status\": \"available\"", "\"status\": \"planned\"");
    swap("\"phase\": \"\"", "\"phase\": \"9\"");
    std::ofstream(profile, std::ios::binary) << json;
    const AeProject::Catalog future = AeProject::LoadCatalog(later);
    AeEditor::CreateWizard waiting(future, options);
    const fs::path root = workspace.Root() / "planificado" / "Nueva";
    AeEditor::WizardInput planned;
    planned.root = root;
    planned.request.id = "Tactico";
    planned.request.profile = "tactical-stealth@1";
    waiting.Reset(planned);
    EXPECT_TRUE(Mentions(waiting.StepProblems(AeEditor::WizardStep::Profile), "", "profile"));
    EXPECT_FALSE(waiting.CanCreate());
    Print("perfil planificado", waiting.Problems());
    EXPECT_TRUE(Mentions(waiting.Problems(), "", "profile"));
    EXPECT_FALSE(waiting.Create());
    EXPECT_FALSE(fs::exists(root));
    // Con el catálogo publicado, el mismo perfil ya se puede elegir.
    wizard.Reset(planned);
    EXPECT_FALSE(Mentions(wizard.StepProblems(AeEditor::WizardStep::Profile), "", "profile"));
  }
  // Ruta ocupada: en la carpeta ya hay una fuente ajena con el nombre que tendría la del juego.
  {
    const fs::path root = workspace.Root() / "ocupada" / "Raiz";
    fs::create_directories(root / "Games" / "Source");
    std::ofstream(root / "Games" / "Source" / "Isla.cpp", std::ios::binary) << "// archivo ajeno\n";
    const std::map<std::string, std::string> before = Tree(root);
    AeEditor::WizardInput occupied;
    occupied.root = root;
    occupied.request.id = "Isla";
    wizard.Reset(occupied);
    EXPECT_FALSE(wizard.CanCreate());
    Print("ruta ocupada", wizard.Problems());
    EXPECT_TRUE(Mentions(wizard.Problems(), "Games/Source/Isla.cpp", ""));
    bool marked = false;
    if (wizard.Plan()) {
      for (const AeProject::FilePlan &file : wizard.Plan()->files) {
        marked |= file.status == AeProject::FileStatus::Conflict && file.file.path == "Games/Source/Isla.cpp";
      }
    }
    EXPECT_TRUE(marked);
    EXPECT_FALSE(wizard.Create());
    EXPECT_TRUE(Tree(root) == before);
  }

  // 6. Una lista con un valor repetido es un problema del asistente, no una excepción que se escape.
  {
    AeEditor::WizardInput twice;
    twice.root = workspace.Root() / "repetida" / "Raiz";
    twice.request.id = "Doble";
    twice.request.enable = {"save-json", "save-json"};
    wizard.Reset(twice);
    EXPECT_FALSE(wizard.CanCreate());
    EXPECT_TRUE(Mentions(wizard.Problems(), "", "enable"));
  }
  return TestSupport::Result();
}
