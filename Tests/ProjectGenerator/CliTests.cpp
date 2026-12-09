#include "GeneratorSupport.h"
#include "ProjectGenerator/Cli.h"
#include "TempWorkspace.h"

#include <cstdlib>
#include <thread>

#ifndef AE_PROJECT_EXE
#error "AE_PROJECT_EXE debe apuntar al ejecutable ae-project"
#endif

using namespace AeProject;
using namespace GeneratorSupport;

namespace {
  // Lanza el proceso sin tocar el entorno: así dos hilos pueden lanzar a la vez.
  int Spawn(const fs::path &log, const std::string &arguments) {
#ifdef _WIN32
    // cmd.exe quita las comillas exteriores: el comando entero va entre un par extra.
    const std::string command = "\"\"" + std::string(AE_PROJECT_EXE) + "\" " + arguments + " > \"" +
                                Text::PathToUtf8(log) + "\" 2>&1\"";
    return std::system(command.c_str());
#else
    const std::string command = "\"" + std::string(AE_PROJECT_EXE) + "\" " + arguments + " > \"" + log.string() + "\" 2>&1";
    const int status = std::system(command.c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  }

  // Ejecuta ae-project como proceso aparte; failAfter activa el corte en seco del gancho de pruebas.
  int Run(const fs::path &log, const std::string &arguments, const std::string &failAfter = "") {
#ifdef _WIN32
    _putenv_s("AE_PROJECT_FAIL_AFTER_STEP", failAfter.c_str()); // vacío la borra
#else
    if (failAfter.empty()) {
      unsetenv("AE_PROJECT_FAIL_AFTER_STEP");
    } else {
      setenv("AE_PROJECT_FAIL_AFTER_STEP", failAfter.c_str(), 1);
    }
#endif
    return Spawn(log, arguments);
  }

  std::string Quote(const fs::path &path) { return "\"" + Text::PathToUtf8(path) + "\""; }

  bool Contains(const fs::path &log, std::string_view text) {
    const bool found = ReadText(log).find(text) != std::string::npos;
    if (!found) {
      std::fprintf(stderr, "  %s no contiene '%.*s':\n%s\n", Text::PathToUtf8(log).c_str(), static_cast<int>(text.size()),
                   text.data(), ReadText(log).c_str());
    }
    return found;
  }

  bool LockIsFree(const fs::path &root) {
    try {
      Files::ExclusiveLock lock(root / "Games/Projects/.ae-authoring.lock", "authoring", std::chrono::milliseconds(0));
      return true;
    } catch (const Failure &) {
      return false;
    }
  }
} // namespace

int main() {
  TestSupport::TempWorkspace workspace("ae_project_cli");
  const fs::path root = workspace.Root() / "isla";
  const fs::path log = workspace.Root() / "salida.log";
  const std::string create = "create --root " + Quote(root) +
                             " --id IslaDemo --profile minimal@1 --enable save-json --part Rules --title \"Isla de prueba\"";

  EXPECT_TRUE(Run(log, "list --all") == EXIT_OK);
  // character-2d se publicó en F5A y la LAN en 7B: ya no queda nada planificado.
  EXPECT_TRUE(Contains(log, "minimal@1") && Contains(log, "lan               v1  available") && !Contains(log, "planned (phase"));
  EXPECT_TRUE(Run(log, "describe --profile minimal@1") == EXIT_OK && Contains(log, "scene-basic@1"));
  EXPECT_TRUE(Run(log, "plan --root " + Quote(root) + " --id IslaDemo --profile minimal@1") == EXIT_OK);
  EXPECT_TRUE(Contains(log, "Games/Source/IslaDemo.cpp") && !fs::exists(root / "Games")); // plan no escribe
  EXPECT_TRUE(Run(log, "plan --root " + Quote(root) + " --id IslaDemo --profile minimal@1 --order 2 --project demos") == EXIT_OK);
  EXPECT_TRUE(Contains(log, "order     2") && Contains(log, "project demos") && Contains(log, "\"order\": 2"));
  EXPECT_TRUE(Run(log, "plan --root " + Quote(root) + " --id IslaDemo --profile minimal@1 --order dos") == EXIT_INVALID);

  // Corte en seco del proceso tras publicar la cabecera Types (paso 4): sin descriptor, con diario y sin bloqueo retenido.
  EXPECT_TRUE(Run(log, create, "4") == 99);
  EXPECT_TRUE(Contains(log, "simulated interruption after step 4"));
  EXPECT_TRUE(fs::exists(root / "Games/Include/Types/IslaDemoTypes.h") && !fs::exists(root / "Games/Projects/IslaDemo.json"));
  EXPECT_TRUE(fs::exists(root / "Games/Projects/.ae-journal/IslaDemo.create.json"));
  EXPECT_TRUE(LockIsFree(root)); // el sistema soltó el bloqueo al morir el proceso

  EXPECT_TRUE(Run(log, create) == EXIT_OK && Contains(log, "recovered an interrupted run"));
  EXPECT_TRUE(fs::exists(root / "Games/Projects/IslaDemo.json") && !fs::exists(root / "Games/Projects/.ae-journal"));

  // El resultado coincide byte a byte con una creación sin cortes hecha desde la API.
  const Catalog catalog = LoadCatalog(CATALOG);
  const fs::path reference = workspace.Root() / "referencia";
  CreateRequest request = IslaRequest(reference, catalog);
  request.descriptor.menu.controls = LoadTemplate(CATALOG, "scene-basic@1").defaultControls; // la CLI usa la ayuda de la plantilla
  Create(catalog, request);
  EXPECT_TRUE(Snapshot(root) == Snapshot(reference));

  EXPECT_TRUE(Run(log, create) == EXIT_OK && Contains(log, "already published, nothing changed"));
  EXPECT_TRUE(Run(log, "add-part --root " + Quote(root) + " --id IslaDemo --part Extra") == EXIT_OK);
  EXPECT_TRUE(Run(log, "validate --all --root " + Quote(root)) == EXIT_OK && Contains(log, "1 project(s) valid"));
  const std::string registry = "registry --root " + Quote(root) + " --out " + Quote(workspace.Root() / "build/Generated") +
                               " --option AE_ENABLE_LAN=OFF";
  EXPECT_TRUE(Run(log, registry) == EXIT_OK && Contains(log, "1 project(s)"));
  EXPECT_TRUE(Run(log, registry) == EXIT_OK && Contains(log, "written: (none)")); // bytes estables

  // Códigos de salida: conflicto con archivos intactos, entrada inválida y perfil planificado.
  const auto before = Snapshot(root);
  EXPECT_TRUE(Run(log, "create --root " + Quote(root) + " --id IslaDemo --profile minimal@1 --title Otra") == EXIT_CONFLICT);
  EXPECT_TRUE(Contains(log, "conflict:") && Snapshot(root) == before);
  EXPECT_TRUE(Run(log, "create --root " + Quote(root) + " --id Menu --profile minimal@1") == EXIT_INVALID);
  EXPECT_TRUE(Contains(log, "'Menu' collides with the engine name"));
  // 7B: la LAN solo con AE_ENABLE_LAN=ON; con OFF, create la rechaza sin escribir nada y registry falla, y con ON sus capacidades incluyen el transporte.
  const fs::path red = workspace.Root() / "red";
  const std::string createRed = "create --root " + Quote(red) + " --id EnRed --profile tactical-stealth@1 --enable lan --option AE_ENABLE_LAN=";
  EXPECT_TRUE(Run(log, createRed + "OFF") == EXIT_INVALID);
  EXPECT_TRUE(Contains(log, "requires AE_ENABLE_LAN=ON") && !fs::exists(red));
  EXPECT_TRUE(Run(log, createRed + "ON") == EXIT_OK && fs::exists(red / "Games/Projects/EnRed.json"));
  const auto registryRed = [&](const std::string &value) {
    return Run(log, "registry --root " + Quote(red) + " --out " + Quote(workspace.Root() / ("build/Red" + value)) + " --option AE_ENABLE_LAN=" + value);
  };
  const auto capabilitiesRed = [&](const std::string &value) {
    return AeProject::Files::Read(workspace.Root() / ("build/Red" + value) / "EnRedCapabilities.h").value_or("");
  };
  EXPECT_TRUE(registryRed("ON") == EXIT_OK);
  EXPECT_TRUE(capabilitiesRed("ON").find("#include \"Network/LanTransport.h\"") != std::string::npos && capabilitiesRed("ON").find("HAS_LAN = true") != std::string::npos);
  EXPECT_TRUE(registryRed("OFF") == EXIT_INVALID && Contains(log, "requires AE_ENABLE_LAN=ON"));
  // Con enableWhen (como noTrace) el mismo juego vale en los dos builds: con la LAN en ON y sin ella en OFF.
  {
    const fs::path descriptor = red / "Games/Projects/EnRed.json";
    nlohmann::ordered_json json = nlohmann::ordered_json::parse(ReadText(descriptor));
    json["enable"] = nlohmann::ordered_json::array();
    json["enableWhen"] = nlohmann::ordered_json::object({{"lan", "AE_ENABLE_LAN"}});
    WriteText(descriptor, json.dump(2) + "\n");
    EXPECT_TRUE(Run(log, "validate --all --root " + Quote(red)) == EXIT_OK);
    EXPECT_TRUE(registryRed("ON") == EXIT_OK && capabilitiesRed("ON").find("HAS_LAN = true") != std::string::npos);
    EXPECT_TRUE(registryRed("OFF") == EXIT_OK);
    EXPECT_TRUE(capabilitiesRed("OFF").find("HAS_LAN = false") != std::string::npos && capabilitiesRed("OFF").find("LanTransport") == std::string::npos);
  }
  // 7A.1: tactical-stealth@1 ya se puede elegir; crea su muestra stealth-demo@1 y valida con la vista con altura.
  const fs::path stealth = workspace.Root() / "sigilo";
  EXPECT_TRUE(Run(log, "describe --profile tactical-stealth@1") == EXIT_OK && Contains(log, "stealth-demo@1"));
  EXPECT_TRUE(Run(log, "create --root " + Quote(stealth) + " --id IslaSigilo --profile tactical-stealth@1 --enable character-2d") == EXIT_OK);
  EXPECT_TRUE(fs::exists(stealth / "Games/Source/IslaSigilo.cpp") && fs::exists(stealth / "Games/Projects/IslaSigilo.json"));
  EXPECT_TRUE(Run(log, "validate --all --root " + Quote(stealth)) == EXIT_OK && Contains(log, "1 project(s) valid"));
  EXPECT_TRUE(Run(log, "registry --root " + Quote(stealth) + " --out " + Quote(workspace.Root() / "build/Stealth") + " --option AE_ENABLE_LAN=OFF") == EXIT_OK);
  {
    const std::string capabilities = AeProject::Files::Read(workspace.Root() / "build/Stealth/IslaSigiloCapabilities.h").value_or("");
    EXPECT_TRUE(capabilities.find("HAS_AXONO_VIEW = true") != std::string::npos && capabilities.find("HAS_CHARACTER_2D = true") != std::string::npos);
    EXPECT_TRUE(capabilities.find("HAS_LAN = false") != std::string::npos && capabilities.find("HAS_HEX_GRID = false") != std::string::npos);
  }
  // La raíz de tools.project_stealth_sample usa el descriptor que escribe create para StealthSample: si el formato cambia, se ve aquí.
  {
    const fs::path sample = workspace.Root() / "muestra-sigilo";
    const fs::path fixture = CATALOG.parent_path().parent_path() / "Tests" / "ProjectGenerator" / "StealthSample" / "StealthSample.json";
    EXPECT_TRUE(Run(log, "create --root " + Quote(sample) + " --id StealthSample --profile tactical-stealth@1") == EXIT_OK);
    const std::string created = AeProject::Text::NormalizeNewlines(AeProject::Files::Read(sample / "Games/Projects/StealthSample.json").value_or(""));
    EXPECT_TRUE(!created.empty() && created == AeProject::Text::NormalizeNewlines(AeProject::Files::Read(fixture).value_or("")));
  }
  // 6A: tactical-hex@1 ya se puede elegir; crea su muestra hex-demo@1 y valida con sus tres capacidades de tablero.
  const fs::path hex = workspace.Root() / "hex";
  EXPECT_TRUE(Run(log, "describe --profile tactical-hex@1") == EXIT_OK && Contains(log, "hex-demo@1"));
  EXPECT_TRUE(Run(log, "create --root " + Quote(hex) + " --id IslaHex --profile tactical-hex@1 --enable character-2d") == EXIT_OK);
  EXPECT_TRUE(fs::exists(hex / "Games/Source/IslaHex.cpp") && fs::exists(hex / "Games/Projects/IslaHex.json"));
  EXPECT_TRUE(Run(log, "validate --all --root " + Quote(hex)) == EXIT_OK && Contains(log, "1 project(s) valid"));
  EXPECT_TRUE(Run(log, "registry --root " + Quote(hex) + " --out " + Quote(workspace.Root() / "build/Hex") + " --option AE_ENABLE_LAN=OFF") == EXIT_OK);
  {
    const std::string capabilities = AeProject::Files::Read(workspace.Root() / "build/Hex/IslaHexCapabilities.h").value_or("");
    EXPECT_TRUE(capabilities.find("HAS_HEX_GRID = true") != std::string::npos && capabilities.find("HAS_WEIGHTED_SEARCH = true") != std::string::npos);
    EXPECT_TRUE(capabilities.find("HAS_AXONO_VIEW = true") != std::string::npos && capabilities.find("HAS_CHARACTER_2D = true") != std::string::npos);
  }
  // La raíz de tools.project_hex_sample usa el descriptor que escribe create para HexSample: si el formato cambia, se ve aquí.
  {
    const fs::path sample = workspace.Root() / "muestra";
    const fs::path fixture = CATALOG.parent_path().parent_path() / "Tests" / "ProjectGenerator" / "HexSample" / "HexSample.json";
    EXPECT_TRUE(Run(log, "create --root " + Quote(sample) + " --id HexSample --profile tactical-hex@1") == EXIT_OK);
    const std::string created = AeProject::Text::NormalizeNewlines(AeProject::Files::Read(sample / "Games/Projects/HexSample.json").value_or(""));
    EXPECT_TRUE(!created.empty() && created == AeProject::Text::NormalizeNewlines(AeProject::Files::Read(fixture).value_or("")));
  }
  EXPECT_TRUE(Run(log, "create --root " + Quote(root) + " --id IslaDemo --profile minimal@1 --option AE_ENABLE_WARP=ON") == EXIT_INVALID);
  EXPECT_TRUE(Run(log, "teleport") == EXIT_INVALID && Contains(log, "unknown command"));

  // Dos procesos crean el mismo ID a la vez: los dos terminan bien y queda un único proyecto completo.
  const fs::path race = workspace.Root() / "carrera";
  const std::string raceCreate = "create --root " + Quote(race) + " --id IslaDemo --profile minimal@1 --title Carrera";
  int codes[2] = {-1, -1};
  EXPECT_TRUE(Run(log, "list") == EXIT_OK); // deja el entorno sin el gancho de corte antes de lanzar los hilos
  std::thread first([&] { codes[0] = Spawn(workspace.Root() / "carrera-1.log", raceCreate); });
  std::thread second([&] { codes[1] = Spawn(workspace.Root() / "carrera-2.log", raceCreate); });
  first.join();
  second.join();
  EXPECT_TRUE(codes[0] == EXIT_OK && codes[1] == EXIT_OK);
  const std::string logs = ReadText(workspace.Root() / "carrera-1.log") + ReadText(workspace.Root() / "carrera-2.log");
  EXPECT_TRUE(logs.find("IslaDemo done") != std::string::npos && logs.find("already published") != std::string::npos);
  EXPECT_TRUE(fs::exists(race / "Games/Projects/IslaDemo.json") && LockIsFree(race));

  // remove y restore (ED-04): el proceso muere tras mover el descriptor (paso 1); repetir remove termina la retirada.
  const std::string remove = "remove --root " + Quote(root) + " --id IslaDemo";
  const auto published = Snapshot(root);
  EXPECT_TRUE(Run(log, remove, "1") == 99 && LockIsFree(root));
  EXPECT_TRUE(!fs::exists(root / "Games/Projects/IslaDemo.json") && fs::exists(root / "Games/Source/IslaDemo.cpp"));
  EXPECT_TRUE(Run(log, "validate --all --root " + Quote(root)) == EXIT_OK && Contains(log, "0 project(s) valid")); // el build ya no lo ve
  EXPECT_TRUE(Run(log, remove) == EXIT_OK && Contains(log, "IslaDemo finished an interrupted remove") && Contains(log, "moved      Games/Source/IslaDemo.cpp"));
  EXPECT_TRUE(!fs::exists(root / "Games/Source/IslaDemo.cpp") && !fs::exists(root / "Games/Projects/.ae-journal"));
  EXPECT_TRUE(Run(log, remove) == EXIT_INVALID && Contains(log, "does not exist"));
  EXPECT_TRUE(Run(log, "restore --root " + Quote(root) + " --id IslaDemo") == EXIT_OK && Contains(log, "IslaDemo done"));
  EXPECT_TRUE(Snapshot(root) == published);
  // Un corte a mitad, deshecho con restore: la raíz queda como antes de empezar.
  EXPECT_TRUE(Run(log, remove, "3") == 99);
  EXPECT_TRUE(Run(log, "restore --root " + Quote(root) + " --id IslaDemo") == EXIT_OK && Contains(log, "undid or finished an interrupted run"));
  EXPECT_TRUE(Snapshot(root) == published);
  EXPECT_TRUE(Run(log, "restore --root " + Quote(root) + " --id IslaDemo --from IslaDemo-19990101T000000Z") == EXIT_INVALID);
  EXPECT_TRUE(Run(log, "remove --root " + Quote(root)) == EXIT_INVALID && Contains(log, "remove needs --id"));

  return TestSupport::Result();
}
