#include "Editor/ProjectManager.h"

#include "Editor/BuildInfo.h"
#include "Platform.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    std::string Describe(const AeProject::Failure &failure) {
      std::string text;
      for (const AeProject::Problem &problem : failure.Problems()) {
        text += (text.empty() ? "" : "; ") + AeProject::Format(problem);
      }
      return text;
    }
  } // namespace

  EngineInfo EngineInfo::FromBuild() {
    EngineInfo info;
    info.engineDir = AeProject::Text::PathFromUtf8(BuildInfo::EngineDirectory());
    info.catalogDir = AeProject::Text::PathFromUtf8(BuildInfo::CatalogDirectory());
    info.buildOptions = BuildInfo::BuildOptions();
    return info;
  }

  std::filesystem::path DefaultProjectsFolder() {
    const std::filesystem::path documents = Platform::DocumentsFolder();
    return documents.empty() ? std::filesystem::path() : documents / "AwesomeEngine" / "Projects";
  }

  std::filesystem::path NormalizeFolder(const std::filesystem::path &folder) {
    std::error_code error;
    std::filesystem::path absolute = std::filesystem::absolute(folder, error);
    absolute = (error ? folder : absolute).lexically_normal();
    if (!absolute.has_filename() && absolute.has_parent_path() && absolute != absolute.root_path()) {
      absolute = absolute.parent_path(); // sin la barra final: «C:/x/» y «C:/x» son la misma raíz
    }
    return absolute;
  }

  ProjectManager::ProjectManager(std::filesystem::path home, EngineInfo engine) : store_(std::move(home)), engine_(std::move(engine)) {
    if (engine_.catalogDir.empty()) {
      catalogError_ = "this editor was built without the engine checkout: the generator catalog is unknown";
      return;
    }
    try {
      catalog_ = AeProject::LoadCatalog(engine_.catalogDir);
      std::vector<AeProject::Problem> problems;
      options_ = AeProject::ParseOptions(engine_.buildOptions, *catalog_, problems);
      if (!problems.empty()) {
        catalogError_ = AeProject::Format(problems.front());
        catalog_.reset();
      }
    } catch (const AeProject::Failure &failure) {
      catalogError_ = Describe(failure);
    } catch (const std::exception &cause) {
      catalogError_ = AeProject::Text::PathToUtf8(engine_.catalogDir) + ": " + cause.what();
    }
  }

  DocumentResult ProjectManager::Refresh() {
    std::vector<RootEntry> entries;
    notes_.clear();
    DocumentResult result = store_.Load(entries, notes_);
    roots_.clear();
    for (RootEntry &entry : SortedByRecent(std::move(entries))) {
      ManagedRoot root{std::move(entry), {}};
      if (catalog_) {
        root.report = InspectRoot(*catalog_, options_, root.entry.path, engine_.engineDir);
      } else {
        root.report.state = RootState::Errors;
        root.report.diagnostic = catalogError_;
      }
      roots_.push_back(std::move(root));
    }
    return result;
  }

  const ManagedRoot *ProjectManager::Find(const std::filesystem::path &root) const {
    const auto found = std::ranges::find_if(roots_, [&root](const ManagedRoot &managed) { return SameRoot(managed.entry.path, root); });
    return found != roots_.end() ? &*found : nullptr;
  }

  AddResult ProjectManager::AddExisting(const std::filesystem::path &folder, bool sample) {
    AddResult result;
    if (folder.empty()) {
      return result;
    }
    result.root = NormalizeFolder(folder);
    std::error_code error;
    if (!std::filesystem::is_directory(result.root, error)) {
      result.outcome = AddOutcome::Missing;
      result.detail = AeProject::Text::PathToUtf8(result.root) + ": the folder does not exist";
      return result;
    }
    if (AeProject::DescriptorFiles(result.root).empty()) {
      result.outcome = AddOutcome::NotARoot;
      result.detail = AeProject::Text::PathToUtf8(result.root / "Games" / "Projects") + ": no game descriptors (*.json)";
      return result;
    }
    bool added = false;
    std::vector<RootEntry> roots;
    std::vector<std::string> notes;
    const DocumentResult saved = store_.Update(
        [&](std::vector<RootEntry> &list) {
          added = AddRoot(list, RootEntry{result.root, DefaultRootName(result.root), {}, sample});
          return added;
        },
        roots, notes);
    if (!saved) {
      result.outcome = AddOutcome::StoreFailed;
      result.detail = saved.message;
      return result;
    }
    if (!added) {
      result.outcome = AddOutcome::AlreadyListed;
      return result;
    }
    (void)Refresh();
    const ManagedRoot *listed = Find(result.root);
    if (listed != nullptr && listed->report.state == RootState::Errors) {
      result.outcome = AddOutcome::AddedWithErrors;
      result.detail = listed->report.diagnostic;
    } else {
      result.outcome = AddOutcome::Added;
    }
    return result;
  }

  DocumentResult ProjectManager::MarkOpened(const std::filesystem::path &root) {
    std::vector<RootEntry> roots;
    std::vector<std::string> notes;
    const std::string now = NowUtc();
    DocumentResult result = store_.Update([&](std::vector<RootEntry> &list) { return TouchRoot(list, root, now); }, roots, notes);
    (void)Refresh();
    return result;
  }

  DocumentResult ProjectManager::RemoveFromList(const std::filesystem::path &root) {
    std::vector<RootEntry> roots;
    std::vector<std::string> notes;
    // Solo projects.json, con su lectura bajo bloqueo: la carpeta de la raíz no se toca (Docs 12 §9).
    DocumentResult result = store_.Update([&](std::vector<RootEntry> &list) { return RemoveRoot(list, root); }, roots, notes);
    (void)Refresh();
    return result;
  }

  CreateWizard *ProjectManager::StartWizard(const std::filesystem::path &existingRoot) {
    if (!catalog_) {
      return nullptr;
    }
    if (!wizard_) {
      wizard_.emplace(*catalog_, options_);
    }
    WizardInput input;
    if (!existingRoot.empty()) {
      input.root = NormalizeFolder(existingRoot);
      input.existingRoot = true;
    }
    wizard_->Reset(std::move(input));
    return &*wizard_;
  }

  AddResult ProjectManager::Create() {
    AddResult result;
    if (!wizard_) {
      return result;
    }
    result.root = NormalizeFolder(wizard_->Input().root);
    if (!wizard_->Create()) {
      result.outcome = AddOutcome::StoreFailed;
      const std::vector<AeProject::Problem> &problems = wizard_->Problems();
      result.detail = problems.empty() ? std::string("the plan is not ready") : AeProject::Format(problems.front());
      return result;
    }
    // La raíz recién creada, o la que recibió un juego, queda en la lista con la apertura de ahora.
    std::vector<RootEntry> roots;
    std::vector<std::string> notes;
    const std::string now = NowUtc();
    const DocumentResult saved = store_.Update(
        [&](std::vector<RootEntry> &list) {
          const bool added = AddRoot(list, RootEntry{result.root, DefaultRootName(result.root), now, false});
          return TouchRoot(list, result.root, now) || added;
        },
        roots, notes);
    (void)Refresh();
    if (!saved) {
      result.outcome = AddOutcome::StoreFailed;
      result.detail = saved.message; // los archivos se crearon; lo que falló es la lista
      return result;
    }
    const ManagedRoot *listed = Find(result.root);
    result.outcome = (listed != nullptr && listed->report.state == RootState::Errors) ? AddOutcome::AddedWithErrors : AddOutcome::Added;
    result.detail = listed != nullptr ? listed->report.diagnostic : std::string();
    return result;
  }
} // namespace AeEditor
