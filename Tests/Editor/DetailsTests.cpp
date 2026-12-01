// Detalles conserva lo escrito ante otro escritor.
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/RootPanels.h"
#include "EditorSession.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Publisher.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <utility>

namespace {
  using namespace EditorTest;

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  // Pulsa un campo numérico cerca de su borde izquierdo.
  bool ClickField(Session &session, const std::string &probe) {
    const std::optional<AeEditor::UiRect> rect = session.App().Probe().Find(probe);
    if (!rect) {
      std::fprintf(stderr, "control no visible: %s\n", probe.c_str());
      return false;
    }
    session.Click(ImVec2(rect->min.x + 12.f, rect->Center().y));
    return true;
  }

  // Ejecuta add-part real sin cortar la prueba.
  bool AddPart(const AeProject::Catalog &catalog, const fs::path &root, const char *part, const AeProject::StepHook &hook = {}) {
    try {
      (void)AeProject::AddPart(catalog, root, "Isla", part, hook);
      return true;
    } catch (const AeProject::Failure &failure) {
      std::fprintf(stderr, "add-part %s: %s\n", part, failure.Problems().empty() ? failure.what() : AeProject::Format(failure.Problems().front()).c_str());
    }
    return false;
  }

  // Otro escritor cambia el título del menú.
  void RetitleOutside(const AeProject::Catalog &catalog, const fs::path &root, const std::string &title) {
    const AeProject::PreparedEdit edit = AeProject::PrepareDescriptorEdit(catalog, root, "Isla", [&title](std::string_view bytes) {
      std::vector<AeProject::Problem> problems;
      AeProject::MenuEntry menu = AeProject::ParseDescriptor(bytes, AeProject::DescriptorPath("Isla"), problems)->menu;
      menu.title = title;
      return AeProject::SetMenuInDescriptor(bytes, menu);
    });
    (void)AeProject::CommitDescriptorEdit(edit);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_details");
  const RootFixture::Layout layout = RootFixture::Build(workspace.Root());
  const fs::path descriptor = layout.root / "Games" / "Projects" / "Isla.json";

  SessionOptions options;
  options.home = workspace.Root() / "editor-home";
  options.panels = [](AeEditor::EditorApp &app) {
    app.AddPanel(std::make_unique<AeEditor::ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<AeEditor::DetailsPanel>(app));
  };
  Session session(options);
  EXPECT_TRUE(session.Start());
  AeEditor::EditorApp &app = session.App();
  app.OpenRoot(layout.root);
  session.Frames(6);
  AeEditor::ProjectView &view = app.View();
  EXPECT_TRUE(view.IsOpen() && view.SelectGame("Isla") && view.Catalog() != nullptr);
  session.Frames(4);
  if (!view.IsOpen() || view.Catalog() == nullptr) {
    return TestSupport::Result();
  }
  const AeProject::Catalog &catalog = *view.Catalog();

  // La relectura no borra lo escrito sin guardar.
  EXPECT_TRUE(session.Click("details.title"));
  session.Type(L" II");
  EXPECT_TRUE(ClickField(session, "details.order")); // el número elegido se sustituye al escribir
  session.Type(L"3");
  EXPECT_TRUE(AddPart(catalog, layout.root, "Board"));
  session.Frames(150);
  EXPECT_FALSE(app.Probe().Find("details.kept").has_value()); // add-part no tocó el menú
  EXPECT_TRUE(session.Click("details.save"));
  std::string text = RootFixture::Read(descriptor);
  EXPECT_TRUE(Contains(text, "\"title\": \"Isla del tesoro II\"") && Contains(text, "\"order\": 3") && Contains(text, "\"Board\""));

  // Un choque con add-part no pisa nada y se repite.
  EXPECT_TRUE(session.Click("details.title"));
  session.Type(L"I");
  std::atomic<bool> locked = false;
  std::atomic<bool> published = false;
  std::thread author([&] {
    bool first = true;
    published = AddPart(catalog, layout.root, "Score", [&](int, std::string_view) {
      if (std::exchange(first, false)) {
        locked = true; // con el bloqueo tomado y el descriptor intacto
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
      }
    });
    locked = true; // si add-part falla antes, no se espera
  });
  while (!locked) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_TRUE(session.Click("details.save")); // el panel espera el bloqueo y ve el cambio
  author.join();
  session.Frames(4);
  text = RootFixture::Read(descriptor);
  EXPECT_TRUE(published && app.Probe().Find("details.retry").has_value());
  EXPECT_TRUE(Contains(text, "\"Score\"") && Contains(text, "\"title\": \"Isla del tesoro II\"")); // ya está lo de add-part, falta lo del panel
  EXPECT_TRUE(session.Click("details.save"));
  text = RootFixture::Read(descriptor);
  EXPECT_TRUE(Contains(text, "\"title\": \"Isla del tesoro III\"") && Contains(text, "\"Score\"") && Contains(text, "\"Board\"") && Contains(text, "\"order\": 3"));
  EXPECT_FALSE(app.Probe().Find("details.retry").has_value());

  // Campos distintos se conservan sin aviso.
  EXPECT_TRUE(ClickField(session, "details.order"));
  session.Type(L"4");
  RetitleOutside(catalog, layout.root, "Isla de fuera");
  session.Frames(150);
  EXPECT_FALSE(app.Probe().Find("details.kept").has_value());
  EXPECT_TRUE(session.Click("details.save"));
  text = RootFixture::Read(descriptor);
  EXPECT_TRUE(Contains(text, "\"title\": \"Isla de fuera\"") && Contains(text, "\"order\": 4") && Contains(text, "\"Score\""));

  // Si chocan en un campo, avisa y gana lo local.
  EXPECT_TRUE(session.Click("details.title"));
  session.Type(L"?");
  RetitleOutside(catalog, layout.root, "Isla de otro");
  session.Frames(150);
  EXPECT_TRUE(app.Probe().Find("details.kept").has_value());
  EXPECT_TRUE(session.Click("details.save"));
  text = RootFixture::Read(descriptor);
  EXPECT_TRUE(Contains(text, "\"title\": \"Isla de fuera?\"") && Contains(text, "\"order\": 4"));
  EXPECT_FALSE(app.Probe().Find("details.kept").has_value());

  // Sin cambios locales se muestra lo del disco.
  RetitleOutside(catalog, layout.root, "Isla nueva");
  session.Frames(150);
  EXPECT_TRUE(session.Click("details.title"));
  session.Type(L"!");
  EXPECT_TRUE(session.Click("details.save"));
  EXPECT_TRUE(Contains(RootFixture::Read(descriptor), "\"title\": \"Isla nueva!\""));

  {
    std::vector<AeProject::Problem> problems; // validate acepta el descriptor tras todas las ediciones
    (void)AeProject::LoadProjects(catalog, layout.root, {{"AE_ENABLE_LAN", false}}, AeProject::ResolveMode::Strict, problems);
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "validate: %s\n", AeProject::Format(problem).c_str());
    }
    EXPECT_TRUE(problems.empty());
  }
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
