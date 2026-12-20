// Muestras sin ventana con remotos locales.
#include "Editor/ProjectManager.h"
#include "Editor/RootStatus.h"
#include "Editor/Samples.h"
#include "ProjectGenerator/Text.h"
#include "SampleFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <thread>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::SampleFailure;
  using AeEditor::SampleState;

  // Abre un archivo un rato, como un antivirus.
  std::thread HoldFor(const fs::path &file, std::chrono::milliseconds time) {
    auto stream = std::make_shared<std::ifstream>(file, std::ios::binary);
    return std::thread([stream, time] {
      std::this_thread::sleep_for(time);
      stream->close();
    });
  }

  const fs::path CHILD = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);
  const fs::path SCRIPT = AeProject::Text::PathFromUtf8(AE_TEST_FETCH_SCRIPT);
  const fs::path MANIFEST = AeProject::Text::PathFromUtf8(AE_TEST_SAMPLES_MANIFEST);

  AeEditor::SamplesManifest Parse(const std::string &text, std::vector<std::string> &problems) {
    return AeEditor::ReadSamplesManifest(nlohmann::json::parse(text), problems);
  }

  // Avanza como el editor hasta que termine la descarga.
  void Finish(AeEditor::SampleInstaller &installer, int seconds = 120) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (installer.Busy() && std::chrono::steady_clock::now() < limit) {
      installer.Update();
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  }

  // Muestra del manifiesto de prueba.
  AeEditor::SampleInfo Sample(const std::string &id, const std::string &source) {
    std::vector<std::string> problems;
    const AeEditor::SamplesManifest manifest = Parse(SampleFixture::Manifest(id, source), problems);
    EXPECT_TRUE(problems.empty() && manifest.samples.size() == 1);
    return manifest.samples.empty() ? AeEditor::SampleInfo() : manifest.samples.front();
  }

  // Tras un fallo no queda nada.
  bool LeftNothing(const fs::path &projects, const std::string &id, const AeEditor::ProjectManager &manager) {
    const fs::path destination = projects / "Samples" / id;
    return !fs::exists(destination) && !fs::exists(projects / "Samples" / ".ae-staging") && manager.Find(destination) == nullptr;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_samples");
  const fs::path base = workspace.Root();
  const fs::path projects = base / "Proyectos";
  AeEditor::ProjectManager manager(base / "editor-home", AeEditor::EngineInfo::FromBuild());
  EXPECT_TRUE(manager.Ready());

  // El manifiesto fija las demos por etiqueta y commit.
  {
    std::vector<std::string> problems;
    std::string error;
    const auto manifest = AeEditor::LoadSamplesManifest(MANIFEST, problems, error);
    EXPECT_TRUE(manifest.has_value() && problems.empty() && error.empty());
    const AeEditor::SampleInfo *demos = manifest ? manifest->Find("demos") : nullptr;
    EXPECT_TRUE(demos != nullptr && demos->source.type == AeEditor::SampleSource::Type::Git);
    if (demos != nullptr) {
      EXPECT_TRUE(demos->source.url == "https://github.com/Arukado01/AwesomeDemos.git" && demos->source.ref == "v1.0.0");
      EXPECT_TRUE(demos->source.commit == "674690195a6dc1ec69720016727dc02ecc0edbb4" && demos->project == "demos");
      EXPECT_TRUE(demos->bytes > 6'000'000 && demos->bytes < 7'000'000);
    }
    // La muestra de niveles va tras las demos.
    const AeEditor::SampleInfo *levels = manifest ? manifest->Find("luciernagas") : nullptr;
    EXPECT_TRUE(levels != nullptr && levels->source.type == AeEditor::SampleSource::Type::Git && manifest->samples.front().id == "demos");
    if (levels != nullptr) {
      EXPECT_TRUE(levels->source.url == "https://github.com/Arukado01/AwesomeLevels.git" && levels->source.ref == "v1.0.0");
      EXPECT_TRUE(levels->source.commit == "85c0f5c8034db5dc95577eeb887b9a626a366585" && levels->project == "luciernagas");
      EXPECT_TRUE(levels->bytes > 200'000 && levels->bytes < 1'000'000);
    }
  }

  // Las muestras malas se descartan con su campo.
  {
    std::vector<std::string> problems;
    const std::string good = SampleFixture::GitSource("https://example.invalid/a.git", std::string(40, 'a'));
    const auto manifest = Parse(R"({"schemaVersion": 1, "samples": [
        {"id": "rama", "source": {"type": "git", "url": "https://example.invalid/a.git", "ref": "main"}},
        {"id": "corto", "source": {"type": "git", "url": "https://example.invalid/a.git", "ref": "v1", "commit": "abc123"}},
        {"id": "sinhuella", "source": {"type": "archive", "url": "https://example.invalid/a.zip"}},
        {"id": "../fuera", "source": )" + good + R"(},
        {"id": "rara", "source": {"type": "ftp", "url": "ftp://example.invalid"}},
        {"id": "buena", "source": )" + good + R"(},
        {"id": "buena", "source": )" + good + R"(}]})",
                                problems);
    EXPECT_TRUE(manifest.samples.size() == 1 && manifest.Find("buena") != nullptr && problems.size() == 6);
    std::vector<std::string> other;
    EXPECT_TRUE(Parse(R"({"schemaVersion": 2, "samples": []})", other).samples.empty() && other.size() == 1);
  }

  const SampleFixture::Remote remote = SampleFixture::Publish(base);
  EXPECT_TRUE(!remote.url.empty() && remote.commit.size() == 40 && !remote.sha256.empty());
  AeEditor::SampleSettings settings;
  settings.script = SCRIPT;

  // Antes de Start no se lanza nada.
  AeEditor::SampleInstaller installer;
  EXPECT_TRUE(installer.Launches() == 0 && installer.State() == SampleState::Idle);

  // Por git valida el commit y la lista como muestra.
  {
    EXPECT_TRUE(installer.Start(Sample("demos", SampleFixture::GitSource(remote.url, remote.commit)), projects, settings, AeEditor::HooksFor(manager)));
    EXPECT_TRUE(installer.Busy());
    Finish(installer);
    const fs::path destination = projects / "Samples" / "demos";
    EXPECT_TRUE(installer.State() == SampleState::Installed && installer.Destination() == destination);
    EXPECT_TRUE(RootFixture::Read(destination / ".git" / "HEAD").starts_with(remote.commit));
    EXPECT_TRUE(fs::exists(destination / "Games" / "Projects" / "Isla.json") && !fs::exists(projects / "Samples" / ".ae-staging"));
    const AeEditor::ManagedRoot *listed = manager.Find(destination);
    EXPECT_TRUE(listed != nullptr && listed->entry.sample && AeEditor::CanOpen(listed->report.state));
    // Con el destino existente no se toca nada.
    const unsigned long launches = installer.Launches();
    EXPECT_FALSE(installer.Start(Sample("demos", SampleFixture::GitSource(remote.url, remote.commit)), projects, settings, AeEditor::HooksFor(manager)));
    EXPECT_TRUE(installer.Failure() == SampleFailure::Occupied && installer.Launches() == launches);
  }

  // Con otro commit falla sin dejar nada.
  {
    EXPECT_TRUE(installer.Start(Sample("huella", SampleFixture::GitSource(remote.url, std::string(40, '1'))), projects, settings, AeEditor::HooksFor(manager)));
    Finish(installer);
    EXPECT_TRUE(installer.State() == SampleState::Failed && installer.Failure() == SampleFailure::Verification);
    EXPECT_TRUE(installer.Detail().find(std::string(40, '1')) != std::string::npos && LeftNothing(projects, "huella", manager));
  }

  // Por zip comprueba la huella y espera al antivirus.
  {
    const std::string source = R"({"type": "archive", "url": ")" + remote.archiveUrl + R"(", "sha256": ")" + remote.sha256 + R"("})";
    AeEditor::SampleHooks hooks = AeEditor::HooksFor(manager);
    const auto validate = hooks.validate;
    std::thread scanner;
    hooks.validate = [&](const fs::path &root) {
      std::string problem = validate ? validate(root) : std::string();
      scanner = HoldFor(root / "Games" / "Projects" / "Isla.json", std::chrono::milliseconds(150));
      return problem;
    };
    EXPECT_TRUE(installer.Start(Sample("archivo", source), projects, settings, hooks));
    Finish(installer);
    if (scanner.joinable()) {
      scanner.join();
    }
    EXPECT_TRUE(installer.State() == SampleState::Installed && fs::exists(projects / "Samples" / "archivo" / "Games" / "Projects" / "Isla.json"));
    EXPECT_TRUE(!fs::exists(projects / "Samples" / "archivo" / "origen") && manager.Find(projects / "Samples" / "archivo") != nullptr);
    const std::string altered = R"({"type": "archive", "url": ")" + remote.archiveUrl + R"(", "sha256": ")" + std::string(64, '0') + R"("})";
    EXPECT_TRUE(installer.Start(Sample("archivo-malo", altered), projects, settings, AeEditor::HooksFor(manager)));
    Finish(installer);
    EXPECT_TRUE(installer.Failure() == SampleFailure::Verification && LeftNothing(projects, "archivo-malo", manager));
  }

  // Un remoto inexistente falla sin dejar nada.
  {
    EXPECT_TRUE(installer.Start(Sample("lejos", SampleFixture::GitSource(remote.url + "-no-existe", remote.commit)), projects, settings, AeEditor::HooksFor(manager)));
    Finish(installer);
    EXPECT_TRUE(installer.Failure() == SampleFailure::Download && installer.Detail().find("fatal:") != std::string::npos);
    EXPECT_TRUE(LeftNothing(projects, "lejos", manager));
  }

  // Un corte de red borra lo descargado.
  AeEditor::SampleSettings simulated = settings;
  simulated.cmake = L"\"" + CHILD.wstring() + L"\" sample";
  {
    EXPECT_TRUE(installer.Start(Sample("corte", SampleFixture::GitSource("file:///corte.git", remote.commit)), projects, simulated, AeEditor::HooksFor(manager)));
    Finish(installer);
    EXPECT_TRUE(installer.Failure() == SampleFailure::Download && installer.Detail().find("hung up") != std::string::npos);
    EXPECT_TRUE(LeftNothing(projects, "corte", manager));
  }

  // Cancelar termina el proceso y borra lo preparado.
  {
    EXPECT_TRUE(installer.Start(Sample("lento", SampleFixture::GitSource("file:///lento.git", remote.commit)), projects, simulated, AeEditor::HooksFor(manager)));
    const fs::path partial = projects / "Samples" / ".ae-staging" / "lento" / "Games" / "Projects" / "Isla.json";
    for (int wait = 0; wait < 500 && !fs::exists(partial); ++wait) {
      installer.Update();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_TRUE(fs::exists(partial) && installer.Busy());
    installer.Cancel();
    EXPECT_TRUE(installer.State() == SampleState::Cancelled && installer.ActiveProcesses() == 0 && LeftNothing(projects, "lento", manager));
  }

  // Sin git no se lanza nada y se avisa.
  {
    RootFixture::Write(base / "solo-cmake" / "cmake.cmd", "@echo off\n");
    AeEditor::SampleSettings withoutGit = settings;
    withoutGit.path = (base / "solo-cmake").wstring();
    const unsigned long launches = installer.Launches();
    EXPECT_FALSE(installer.Start(Sample("singit", SampleFixture::GitSource(remote.url, remote.commit)), projects, withoutGit, AeEditor::HooksFor(manager)));
    EXPECT_TRUE(installer.Failure() == SampleFailure::MissingTools && installer.Detail() == "git" && installer.Launches() == launches);
  }

  // Una carpeta local se registra sin copiarla.
  {
    const std::string source = R"({"type": "path", "path": ")" + AeProject::Text::PathToUtf8(remote.origin.generic_string()) + R"("})";
    EXPECT_TRUE(installer.Start(Sample("local", source), projects, settings, AeEditor::HooksFor(manager)));
    EXPECT_TRUE(installer.State() == SampleState::Installed && !fs::exists(projects / "Samples" / "local"));
    const AeEditor::ManagedRoot *listed = manager.Find(remote.origin);
    EXPECT_TRUE(listed != nullptr && listed->entry.sample);
  }

  // Con AE_TEST_NETWORK=1 baja las demos reales.
  const char *network = std::getenv("AE_TEST_NETWORK");
  if (network != nullptr && std::string(network) == "1") {
    std::vector<std::string> problems;
    std::string error;
    const auto manifest = AeEditor::LoadSamplesManifest(MANIFEST, problems, error);
    const fs::path online = base / "En-red";
    AeEditor::ProjectManager fresh(base / "editor-home-red", AeEditor::EngineInfo::FromBuild());
    const auto started = std::chrono::steady_clock::now();
    EXPECT_TRUE(manifest && installer.Start(*manifest->Find("demos"), online, settings, AeEditor::HooksFor(fresh)));
    Finish(installer, 900);
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count();
    const fs::path demos = online / "Samples" / "demos";
    EXPECT_TRUE(installer.State() == SampleState::Installed);
    EXPECT_TRUE(RootFixture::Read(demos / ".git" / "HEAD").starts_with("674690195a6dc1ec69720016727dc02ecc0edbb4"));
    const AeEditor::ManagedRoot *listed = fresh.Find(demos);
    int visible = 0;
    if (listed != nullptr) {
      for (const AeEditor::RootGame &game : listed->report.games) {
        visible += game.visible ? 1 : 0;
      }
    }
    EXPECT_TRUE(listed != nullptr && listed->entry.sample && listed->report.games.size() == 9 && visible == 8);
    std::printf("demos desde GitHub: %lld s; %zu juegos, %d en el menú; %s\n", static_cast<long long>(seconds), listed ? listed->report.games.size() : 0,
                visible, installer.State() == SampleState::Installed ? "instaladas" : installer.Detail().c_str());

    // Luciérnagas, misma etiqueta y un solo juego.
    EXPECT_TRUE(manifest && installer.Start(*manifest->Find("luciernagas"), online, settings, AeEditor::HooksFor(fresh)));
    Finish(installer, 900);
    const fs::path levels = online / "Samples" / "luciernagas";
    EXPECT_TRUE(installer.State() == SampleState::Installed);
    EXPECT_TRUE(RootFixture::Read(levels / ".git" / "HEAD").starts_with("85c0f5c8034db5dc95577eeb887b9a626a366585"));
    const AeEditor::ManagedRoot *game = fresh.Find(levels);
    EXPECT_TRUE(game != nullptr && game->entry.sample && game->report.games.size() == 1 && game->report.games.front().id == "Luciernagas");
    std::printf("Luciérnagas desde GitHub: %s\n", installer.State() == SampleState::Installed ? "instalada" : installer.Detail().c_str());
  } else {
    std::printf("sin AE_TEST_NETWORK=1: solo remotos locales\n");
  }

  SampleFixture::Clean(base);
  return TestSupport::Result();
}
