#include "CharacterLab/Workbench.h"
#include "CharacterLab/DrawingFile.h"

#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <exception>
#include <utility>

namespace AeCharacterLab {
  namespace {
    // Windows no distingue mayúsculas en los nombres de archivo: «Cabeza» y «cabeza» serían el mismo dibujo.
    bool SameName(std::string_view a, std::string_view b) {
      return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
      });
    }

    bool SameReference(const AeProject::CharacterCatalogRef &a, const AeProject::CharacterCatalogRef &b) {
      return a.catalogId == b.catalogId && a.catalogVersion == b.catalogVersion && a.manifest == b.manifest;
    }
  } // namespace

  Workbench::Workbench(Report report) : report_(std::move(report)) {}

  Workbench::~Workbench() {
    report_ = nullptr; // al cerrar el editor la Consola puede haberse ido antes que los paneles
    if (!Persist()) {
      std::fprintf(stderr, "CharacterLab could not save the drawing on exit: %s\n", saveProblem_.c_str());
    }
  }

  void Workbench::Say(bool error, const std::string &text) const {
    if (report_) {
      report_(error, text);
    }
  }

  bool Workbench::Persist() {
    if (document_) {
      document_->End(); // una transacción a medias (cerrar durante un arrastre) se guarda como su paso
    }
    if (!Dirty()) {
      return true;
    }
    const std::string problem = SaveDrawing(DrawingPath(), *document_);
    if (!problem.empty()) {
      if (problem != saveProblem_) {
        Say(true, "CharacterLab could not save the drawing: " + problem); // una vez por causa, no en cada intento
      }
      saveProblem_ = problem;
      return false;
    }
    saveProblem_.clear();
    savedRevision_ = document_->Revision();
    return true;
  }

  void Workbench::Drop() {
    document_.reset();
    ++serial_;
    drawingName_.clear();
    savedRevision_ = 0;
    seenRevision_ = 0;
    changedAt_ = 0.0;
    saveProblem_.clear();
  }

  void Workbench::Sync(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games, int revision) {
    if (root != root_) {
      if (document_) {
        (void)Persist(); // el borrador se queda en la raíz anterior; un fallo ya está en la Consola
        Drop();
      }
      root_ = root;
      selected_.clear();
      catalog_ = {};
      loadedRef_ = {};
      drawings_.clear();
      projects_.clear();
      viewRevision_ = -1;
    }
    if (root_.empty() || revision == viewRevision_) {
      return;
    }
    viewRevision_ = revision;
    projects_.clear();
    for (const AeProject::Descriptor &game : games) {
      if (game.characterCatalog) {
        projects_.push_back(ProjectEntry{game.id, *game.characterCatalog});
      }
    }
    std::ranges::sort(projects_, {}, &ProjectEntry::id);
    if (selected_.empty()) {
      return;
    }
    const ProjectEntry *still = Selected();
    if (still == nullptr) {
      // El proyecto dejó la raíz o su catálogo: su dibujo se guarda y se cierra.
      if (document_) {
        (void)Persist();
        Drop();
      }
      selected_.clear();
      catalog_ = {};
      loadedRef_ = {};
      drawings_.clear();
      return;
    }
    if (!SameReference(still->catalog, loadedRef_)) {
      LoadCatalog(*still); // el descriptor cambió su referencia: se abre la nueva versión
    }
  }

  void Workbench::LoadCatalog(const ProjectEntry &entry) {
    catalog_ = {};
    loadedRef_ = entry.catalog;
    CharacterProblems problems;
    CharacterCatalogReference reference;
    reference.catalogId = entry.catalog.catalogId;
    reference.catalogVersion = entry.catalog.catalogVersion;
    reference.manifest = entry.catalog.manifest;
    try {
      // El Character System lee el manifiesto y lo que cita y lo valida entero: CharacterLab no tiene otro validador.
      catalog_.catalog = CharacterCatalog2D::Load(root_ / "Content", reference, problems);
    } catch (const std::exception &cause) {
      CharacterProblem problem;
      problem.code = "read-failed";
      problem.catalog = entry.catalog.catalogId + "@" + entry.catalog.catalogVersion;
      problem.file = entry.catalog.manifest;
      problem.detail = cause.what();
      problems.push_back(std::move(problem));
    }
    for (const CharacterProblem &problem : problems) {
      catalog_.problems.push_back(DescribeCharacterProblem(problem));
    }
    const std::string identity = entry.catalog.catalogId + "@" + entry.catalog.catalogVersion;
    if (catalog_.catalog) {
      Say(false, "CharacterLab opened the catalog " + identity + " of " + entry.id);
    } else {
      Say(true, "CharacterLab could not open the catalog " + identity + " of " + entry.id +
                    (catalog_.problems.empty() ? std::string() : ": " + catalog_.problems.front()));
    }
  }

  const ProjectEntry *Workbench::Selected() const {
    if (selected_.empty()) {
      return nullptr;
    }
    const auto found = std::ranges::find(projects_, selected_, &ProjectEntry::id);
    return found == projects_.end() ? nullptr : &*found;
  }

  bool Workbench::Select(std::string_view project) {
    const auto found = std::ranges::find(projects_, project, &ProjectEntry::id);
    if (found == projects_.end()) {
      return false;
    }
    if (selected_ == project) {
      if (!catalog_.catalog) {
        LoadCatalog(*found); // elegirlo otra vez reintenta un catálogo que no se pudo abrir
      }
      RefreshDrawings();
      return true;
    }
    if (document_) {
      if (!Persist()) {
        return false; // el dibujo sigue abierto: no se pierde nada
      }
      Drop();
    }
    selected_ = found->id;
    LoadCatalog(*found);
    RefreshDrawings();
    return true;
  }

  void Workbench::RefreshDrawings() { drawings_ = selected_.empty() ? std::vector<std::string>{} : ListDrawings(Folder()); }

  std::filesystem::path Workbench::Folder() const { return selected_.empty() ? std::filesystem::path() : DrawingsFolder(root_, selected_); }

  std::filesystem::path Workbench::DrawingPath() const {
    return document_ ? Folder() / AeProject::Text::PathFromUtf8(drawingName_ + ".json") : std::filesystem::path();
  }

  bool Workbench::Create(std::string_view name, int width, int height, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    if (!ValidDrawingName(name, problem)) {
      return false;
    }
    RefreshDrawings();
    const std::filesystem::path file = Folder() / AeProject::Text::PathFromUtf8(std::string(name) + ".json");
    std::error_code error;
    if (std::ranges::any_of(drawings_, [&](const std::string &existing) { return SameName(existing, name); }) || std::filesystem::exists(file, error)) {
      problem = "a drawing named '" + std::string(name) + "' already exists in " + selected_;
      return false;
    }
    std::optional<DrawingDocument> created = DrawingDocument::Create(width, height, problem);
    if (!created) {
      return false;
    }
    if (document_) {
      if (!Persist()) {
        problem = saveProblem_;
        return false;
      }
      Drop();
    }
    const std::string failure = SaveDrawing(file, *created);
    if (!failure.empty()) {
      problem = failure;
      return false;
    }
    document_ = std::move(created);
    ++serial_;
    drawingName_ = std::string(name);
    savedRevision_ = document_->Revision();
    seenRevision_ = savedRevision_;
    RefreshDrawings();
    Say(false, "CharacterLab created the drawing " + AeProject::Text::PathToUtf8(file));
    return true;
  }

  bool Workbench::Open(std::string_view name, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    if (!ValidDrawingName(name, problem)) {
      return false;
    }
    if (document_ && drawingName_ == name) {
      return true;
    }
    const std::filesystem::path file = Folder() / AeProject::Text::PathFromUtf8(std::string(name) + ".json");
    std::optional<DrawingDocument> loaded = LoadDrawing(file, problem);
    if (!loaded) {
      Say(true, "CharacterLab could not open the drawing: " + problem);
      return false;
    }
    if (document_) {
      if (!Persist()) {
        problem = saveProblem_;
        return false;
      }
      Drop();
    }
    document_ = std::move(loaded);
    ++serial_;
    drawingName_ = std::string(name);
    savedRevision_ = document_->Revision();
    seenRevision_ = savedRevision_;
    Say(false, "CharacterLab opened the drawing " + AeProject::Text::PathToUtf8(file));
    return true;
  }

  bool Workbench::Close(std::string &problem) {
    if (!document_) {
      return true;
    }
    if (!Persist()) {
      problem = saveProblem_;
      return false;
    }
    Drop();
    return true;
  }

  bool Workbench::Save(std::string &problem) {
    if (!document_) {
      return true;
    }
    if (!Persist()) {
      problem = saveProblem_;
      return false;
    }
    return true;
  }

  void Workbench::Tick(double now) {
    if (!document_) {
      return;
    }
    const std::uint64_t revision = document_->Revision();
    if (revision != seenRevision_) {
      seenRevision_ = revision; // el reloj del autoguardado empieza con el último cambio
      changedAt_ = now;
      return;
    }
    if (Dirty() && !document_->InTransaction() && now - changedAt_ >= AUTOSAVE_DELAY) {
      if (!Persist()) {
        changedAt_ = now; // se reintenta tras otra espera, no en cada frame
      }
    }
  }
} // namespace AeCharacterLab
