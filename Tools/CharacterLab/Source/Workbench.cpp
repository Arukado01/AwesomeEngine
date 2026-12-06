#include "CharacterLab/Workbench.h"
#include "CharacterLab/ClipTemplate.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportFile.h"
#include "CharacterLab/PartCard.h"
#include "CharacterLab/Review.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"
#include "Utils/Sha256.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <exception>
#include <span>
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

    // La capa de una imagen se llama como su archivo; un nombre que no vale para una capa se reduce a ASCII.
    std::string LayerNameOf(const std::filesystem::path &file) {
      std::string name = AeProject::Text::PathToUtf8(file.stem());
      return ValidLayerName(name) ? name : FileStem(file, MAX_NAME_BYTES);
    }
  } // namespace

  Workbench::Workbench(Report report) : report_(std::move(report)) {}

  Workbench::~Workbench() {
    report_ = nullptr; // al cerrar el editor la Consola puede haberse ido antes que los paneles
    if (!Persist()) {
      std::fprintf(stderr, "CharacterLab could not save the drawing on exit: %s\n", saveProblem_.c_str());
    }
    if (!PersistSheet()) {
      std::fprintf(stderr, "CharacterLab could not save the import sheet on exit: %s\n", sheetProblem_.c_str());
    }
    if (!PersistRig()) {
      std::fprintf(stderr, "CharacterLab could not save the rig on exit: %s\n", rigProblem_.c_str());
    }
  }

  void Workbench::Say(bool error, const std::string &text) const {
    if (report_) {
      report_(error, text);
    }
  }

  bool Workbench::Persist() {
    Settle(); // un autoguardado en marcha termina antes: el archivo tiene un solo escritor
    if (document_) {
      document_->End(); // una transacción a medias (cerrar durante un arrastre) se guarda como su paso
    }
    if (!Dirty()) {
      return true;
    }
    std::string problem = SaveDrawing(DrawingPath(), Snapshot(*document_), pngs_.get());
    return Collect({serial_, document_->Revision(), std::move(problem), std::move(pngs_)});
  }

  bool Workbench::Collect(Written written) {
    pngs_ = written.pngs ? std::move(written.pngs) : std::make_unique<LayerPngCache>();
    if (written.serial != serial_ || !document_) {
      return true; // era de un dibujo que ya no está abierto
    }
    if (!written.problem.empty()) {
      if (written.problem != saveProblem_) {
        Say(true, "CharacterLab could not save the drawing: " + written.problem); // una vez por causa, no en cada intento
      }
      saveProblem_ = written.problem;
      return false;
    }
    saveProblem_.clear();
    savedRevision_ = written.revision; // si cambió mientras se escribía, sigue con cambios
    return true;
  }

  void Workbench::Settle() {
    if (writing_.valid()) {
      (void)Collect(writing_.get());
    }
  }

  void Workbench::Drop() {
    Settle();
    pngs_ = std::make_unique<LayerPngCache>(); // otro dibujo, otras capas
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
      if (sheet_) {
        (void)PersistSheet();
        DropSheet();
      }
      if (rig_) {
        (void)PersistRig();
        DropRig();
      }
      root_ = root;
      selected_.clear();
      catalog_ = {};
      loadedRef_ = {};
      drawings_.clear();
      palettes_.clear();
      imports_.clear();
      rigDrafts_.clear();
      projects_.clear();
      packages_.clear();
      packagesFor_.reset();
      packagesRead_ = false;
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
      // El proyecto dejó la raíz o su catálogo: su dibujo y su hoja se guardan y se cierran.
      if (document_) {
        (void)Persist();
        Drop();
      }
      if (sheet_) {
        (void)PersistSheet();
        DropSheet();
      }
      if (rig_) {
        (void)PersistRig();
        DropRig();
      }
      selected_.clear();
      catalog_ = {};
      loadedRef_ = {};
      drawings_.clear();
      palettes_.clear();
      imports_.clear();
      rigDrafts_.clear();
      return;
    }
    if (!SameReference(still->catalog, loadedRef_)) {
      LoadCatalog(*still); // el descriptor cambió su referencia: se abre la nueva versión
    }
  }

  void Workbench::LoadCatalog(const ProjectEntry &entry) {
    catalog_ = {};
    loadedRef_ = entry.catalog;
    // Otra versión del catálogo, por ejemplo la que se acaba de publicar: la comprobación de la hoja era contra la anterior.
    check_ = {};
    checkSerial_ = 0;
    checkRevision_ = 0;
    rigCheck_ = {};
    rigCheckSerial_ = 0;
    rigCheckRevision_ = 0;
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
      RefreshPalettes();
      RefreshImports();
      RefreshRigs();
      return true;
    }
    if (document_) {
      if (!Persist()) {
        return false; // el dibujo sigue abierto: no se pierde nada
      }
      Drop();
    }
    if (sheet_) {
      if (!PersistSheet()) {
        return false; // la hoja sigue abierta, igual que un dibujo
      }
      DropSheet();
    }
    if (rig_) {
      if (!PersistRig()) {
        return false; // el rig sigue abierto, igual que un dibujo
      }
      DropRig();
    }
    selected_ = found->id;
    LoadCatalog(*found);
    RefreshDrawings();
    RefreshPalettes();
    RefreshImports();
    RefreshRigs();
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
    std::optional<DrawingDocument> created = DrawingDocument::Create(width, height, problem);
    if (!created) {
      return false;
    }
    return Place(std::string(name), std::move(*created), problem);
  }

  bool Workbench::Place(std::string name, DrawingDocument document, std::string &problem) {
    if (!ValidDrawingName(name, problem)) {
      return false;
    }
    RefreshDrawings();
    const std::filesystem::path file = Folder() / AeProject::Text::PathFromUtf8(name + ".json");
    std::error_code error;
    if (std::ranges::any_of(drawings_, [&](const std::string &existing) { return SameName(existing, name); }) || std::filesystem::exists(file, error)) {
      problem = "a drawing named '" + name + "' already exists in " + selected_;
      return false;
    }
    if (document_) {
      if (!Persist()) {
        problem = saveProblem_;
        return false;
      }
      Drop();
    }
    const std::string failure = SaveDrawing(file, document);
    if (!failure.empty()) {
      problem = failure;
      return false;
    }
    document_ = std::move(document);
    ++serial_;
    drawingName_ = std::move(name);
    savedRevision_ = document_->Revision();
    seenRevision_ = savedRevision_;
    RefreshDrawings();
    Say(false, "CharacterLab created the drawing " + AeProject::Text::PathToUtf8(file));
    return true;
  }

  std::string Workbench::FreeName(const std::vector<std::string> &taken, std::string base) const {
    std::string candidate = base;
    for (int n = 2; std::ranges::any_of(taken, [&](const std::string &name) { return SameName(name, candidate); }); ++n) {
      const std::string suffix = "-" + std::to_string(n);
      candidate = base.substr(0, MAX_DRAWING_NAME - suffix.size()) + suffix; // el sufijo siempre cabe en el límite del nombre
    }
    return candidate;
  }

  void Workbench::RefreshPalettes() {
    palettes_.clear();
    if (selected_.empty()) {
      return;
    }
    const std::filesystem::path folder = PalettesFolder(root_, selected_);
    for (const std::string &name : ListPalettes(folder)) {
      std::string problem;
      if (std::optional<Palette> palette = LoadPalette(folder / AeProject::Text::PathFromUtf8(name + ".json"), problem)) {
        palettes_.push_back(std::move(*palette));
      } else {
        Say(true, "CharacterLab skipped a palette: " + problem); // las demás siguen disponibles
      }
    }
    if (palettes_.empty()) {
      palettes_.push_back(DefaultPalette()); // sin guardar hasta que se cambie
    }
  }

  bool Workbench::StorePalette(const Palette &palette, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    if (!ValidDrawingName(palette.name, problem)) {
      return false;
    }
    const std::filesystem::path file = PalettesFolder(root_, selected_) / AeProject::Text::PathFromUtf8(palette.name + ".json");
    const std::string failure = SavePalette(file, palette);
    if (!failure.empty()) {
      problem = failure;
      Say(true, "CharacterLab could not save the palette: " + failure);
      return false;
    }
    RefreshPalettes();
    return true;
  }

  std::string Workbench::NewPaletteName(std::string_view base) const {
    std::vector<std::string> taken;
    for (const Palette &palette : palettes_) {
      taken.push_back(palette.name);
    }
    if (!selected_.empty()) {
      for (const std::string &name : ListPalettes(PalettesFolder(root_, selected_))) {
        taken.push_back(name);
      }
    }
    return FreeName(taken, FileStem(AeProject::Text::PathFromUtf8(std::string(base)), MAX_DRAWING_NAME - 4));
  }

  bool Workbench::ImportPalette(const std::filesystem::path &file, std::string &problem) {
    std::optional<std::string> bytes;
    try {
      bytes = AeProject::Files::Read(file);
    } catch (const std::exception &cause) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + cause.what();
      return false;
    }
    if (!bytes) {
      problem = AeProject::Text::PathToUtf8(file) + ": does not exist";
      return false;
    }
    std::string extension = AeProject::Text::PathToUtf8(file.extension());
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string name = NewPaletteName(AeProject::Text::PathToUtf8(file.stem()));
    std::string reason; // la causa del lector; vacía si la extensión no es de paleta
    std::optional<Palette> palette = extension == ".gpl"    ? ImportGpl(*bytes, name, reason)
                                     : extension == ".hex"  ? ImportHex(*bytes, name, reason)
                                     : extension == ".json" ? ReadPalette(*bytes, name, reason)
                                                            : std::nullopt;
    if (!palette) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + (reason.empty() ? std::string("only .gpl, .hex and CharacterLab palettes (.json) can be imported") : reason);
      return false;
    }
    if (!StorePalette(*palette, problem)) {
      return false;
    }
    Say(false, "CharacterLab imported the palette " + name + " (" + std::to_string(palette->colors.size()) + " colors)");
    return true;
  }

  std::optional<std::filesystem::path> Workbench::ExportPalette(const Palette &palette, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return std::nullopt;
    }
    const std::filesystem::path folder = ExportsFolder(root_, selected_);
    const std::filesystem::path gpl = folder / AeProject::Text::PathFromUtf8(palette.name + ".gpl");
    const std::filesystem::path hex = folder / AeProject::Text::PathFromUtf8(palette.name + ".hex");
    for (const auto &[file, text] : {std::pair{gpl, ExportGpl(palette)}, std::pair{hex, ExportHex(palette)}}) {
      if (const std::string failure = WriteAtomically(file, text); !failure.empty()) {
        problem = failure;
        Say(true, "CharacterLab could not export the palette: " + failure);
        return std::nullopt;
      }
    }
    Say(false, "CharacterLab exported the palette " + palette.name + " to " + AeProject::Text::PathToUtf8(folder));
    return gpl;
  }

  bool Workbench::CreateFromImage(const std::filesystem::path &file, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    std::optional<Bitmap> image = ReadPng(file, problem);
    if (!image) {
      return false;
    }
    if (image->Width() > MAX_SIDE || image->Height() > MAX_SIDE) {
      problem = AeProject::Text::PathToUtf8(file) + ": a drawing is at most " + std::to_string(MAX_SIDE) + "x" + std::to_string(MAX_SIDE) +
                "; bigger sheets go through the import table";
      return false;
    }
    DrawingDocument::State state;
    state.layers = LayerStack(image->Width(), image->Height());
    Layer header;
    header.id = 1;
    header.name = LayerNameOf(file);
    state.active = state.layers.Restore(std::move(header), std::move(*image));
    state.symmetry = Symmetry{false, false, state.layers.Width(), state.layers.Height()};
    std::optional<DrawingDocument> document = DrawingDocument::FromState(std::move(state), problem);
    if (!document) {
      return false;
    }
    RefreshDrawings();
    return Place(FreeName(drawings_, FileStem(file, MAX_DRAWING_NAME - 4)), std::move(*document), problem);
  }

  bool Workbench::ImportLayer(const std::filesystem::path &file, std::string &problem) {
    if (!document_) {
      problem = "open a drawing first";
      return false;
    }
    const std::optional<Bitmap> image = ReadPng(file, problem);
    if (!image) {
      return false;
    }
    const std::string name = LayerNameOf(file);
    if (!document_->AddLayerFrom(name, *image, {0, 0})) {
      problem = document_->CanAddLayer() ? "the active layer could not take the image" : "a drawing has at most " + std::to_string(MAX_LAYERS) + " layers";
      return false;
    }
    if (image->Width() > document_->Width() || image->Height() > document_->Height()) {
      Say(true, "CharacterLab imported " + AeProject::Text::PathToUtf8(file) + " cut to the " + std::to_string(document_->Width()) + "x" +
                    std::to_string(document_->Height()) + " canvas; the image is " + std::to_string(image->Width()) + "x" + std::to_string(image->Height()));
    } else {
      Say(false, "CharacterLab imported " + AeProject::Text::PathToUtf8(file) + " as the layer " + name);
    }
    return true;
  }

  std::optional<std::filesystem::path> Workbench::ExportImage(bool activeLayer, std::string &problem) {
    if (!document_ || (activeLayer && document_->ActiveLayer() == nullptr)) {
      problem = "open a drawing first";
      return std::nullopt;
    }
    const Bitmap image = activeLayer ? *document_->ActiveLayer()->pixels : document_->Composite();
    std::string name = drawingName_;
    if (activeLayer) {
      name += "-" + FileStem(AeProject::Text::PathFromUtf8(document_->ActiveLayer()->name), MAX_DRAWING_NAME);
    }
    const std::filesystem::path file = ExportsFolder(root_, selected_) / AeProject::Text::PathFromUtf8(name + ".png");
    if (const std::string failure = WritePng(file, image); !failure.empty()) {
      problem = failure;
      Say(true, "CharacterLab could not export the image: " + failure);
      return std::nullopt;
    }
    Say(false, "CharacterLab exported " + AeProject::Text::PathToUtf8(file));
    return file;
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
    // El rig en edición también se guarda solo, en el hilo del editor: es un JSON pequeño. Nunca a mitad de un arrastre.
    if (rig_) {
      const std::uint64_t revision = rig_->Revision();
      if (revision != rigSeen_) {
        rigSeen_ = revision;
        rigChangedAt_ = now;
      } else if (RigDirty() && !rig_->InTransaction() && now - rigChangedAt_ >= AUTOSAVE_DELAY && !PersistRig()) {
        rigChangedAt_ = now;
      }
    }
    // La hoja de la mesa se guarda sola igual que un dibujo: con cambios y unos segundos sin tocarla.
    if (sheet_) {
      const std::uint64_t revision = sheet_->Revision();
      if (revision != sheetSeen_) {
        sheetSeen_ = revision;
        sheetChangedAt_ = now;
      } else if (SheetDirty() && now - sheetChangedAt_ >= AUTOSAVE_DELAY && !PersistSheet()) {
        sheetChangedAt_ = now;
      }
    }
    // El autoguardado que terminó se anota aquí, en el hilo del editor; si falló, se reintenta tras otra espera.
    if (writing_.valid() && writing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready && !Collect(writing_.get())) {
      changedAt_ = now;
    }
    if (!document_) {
      return;
    }
    const std::uint64_t revision = document_->Revision();
    if (revision != seenRevision_) {
      seenRevision_ = revision; // el reloj del autoguardado empieza con el último cambio
      changedAt_ = now;
      return;
    }
    if (Dirty() && !document_->InTransaction() && now - changedAt_ >= AUTOSAVE_DELAY && !writing_.valid()) {
      // Fuera del frame (H-56): se escribe una instantánea. Sus imágenes no se pintan en el sitio mientras las retiene: pintar copia antes.
      writing_ = std::async(std::launch::async,
                            [file = DrawingPath(), drawing = Snapshot(*document_), serial = serial_, revision, pngs = std::move(pngs_)]() mutable {
                              Written written{serial, revision, {}, std::move(pngs)};
                              try {
                                written.problem = SaveDrawing(file, drawing, written.pngs.get());
                              } catch (const std::exception &failure) {
                                written.problem = AeProject::Text::PathToUtf8(file) + ": " + failure.what();
                              }
                              return written;
                            });
    }
  }

  bool Workbench::PersistSheet() {
    if (!SheetDirty()) {
      return true;
    }
    const std::string problem = SaveImport(ImportsFolder(root_, selected_), sheetName_, *sheet_);
    if (!problem.empty()) {
      if (problem != sheetProblem_) {
        Say(true, "CharacterLab could not save the import sheet: " + problem); // una vez por causa
      }
      sheetProblem_ = problem;
      return false;
    }
    sheetProblem_.clear();
    sheetSaved_ = sheet_->Revision();
    return true;
  }

  void Workbench::DropSheet() {
    sheet_.reset();
    ++sheetSerial_;
    sheetName_.clear();
    sheetSaved_ = 0;
    sheetSeen_ = 0;
    sheetChangedAt_ = 0.0;
    sheetProblem_.clear();
    check_ = {};
    checkSerial_ = 0;
    checkRevision_ = 0;
  }

  PartSpec Workbench::ProposedPart(const std::string &name) const {
    PartSpec part;
    // El ID de la pieza sale del nombre de la hoja; el Character System dirá si no vale.
    part.id = name;
    std::ranges::transform(part.id, part.id.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!catalog_.catalog || catalog_.catalog->Rigs().empty()) {
      return part;
    }
    // El primer rig del catálogo; su familia y su slot, de la primera definición que lo usa.
    const CharacterRig2D &rig = catalog_.catalog->Rigs().front();
    part.rig = rig.id;
    const CharacterDefinition *used = nullptr;
    for (const CharacterDefinition &definition : catalog_.catalog->Model().Definitions()) {
      const auto representation = definition.representations.find("2d");
      if (representation != definition.representations.end() && representation->second == rig.id) {
        part.family = definition.family;
        part.slot = definition.slots.empty() ? std::string() : definition.slots.front().id;
        used = &definition;
        break;
      }
    }
    FragmentSpec fragment;
    fragment.layer = rig.layers.empty() ? std::string() : rig.layers.front();
    fragment.socket = rig.sockets.empty() ? std::string() : rig.sockets.front().id;
    // Una hoja que se llama como un slot de esa definición («Cabeza» y «cabeza») va a ese slot: su fragmento, a la capa del rig con el mismo
    // nombre y al socket del fragmento de la pieza de reserva del slot, que ya se une al rig (04 §9.1: sockets propuestos por el rig).
    for (const CharacterSlot &slot : used != nullptr ? std::span<const CharacterSlot>(used->slots) : std::span<const CharacterSlot>()) {
      if (!SameName(slot.id, name)) {
        continue;
      }
      part.slot = slot.id;
      for (const std::string &layer : rig.layers) {
        if (SameName(layer, slot.id)) {
          fragment.layer = layer;
        }
      }
      const CharacterPart2D *reserve = slot.fallback.empty() ? nullptr : catalog_.catalog->FindArt(slot.fallback);
      if (reserve != nullptr && !reserve->fragments.empty()) {
        fragment.socket = reserve->fragments.front().socket;
      }
    }
    fragment.id = fragment.layer.empty() ? std::string("art") : fragment.layer;
    part.fragments.push_back(std::move(fragment));
    return part;
  }

  void Workbench::RefreshImports() { imports_ = selected_.empty() ? std::vector<std::string>{} : ListImports(ImportsFolder(root_, selected_)); }

  bool Workbench::CreateImport(const std::filesystem::path &file, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    std::optional<std::string> bytes;
    try {
      bytes = AeProject::Files::Read(file);
    } catch (const std::exception &cause) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + cause.what();
      return false;
    }
    if (!bytes) {
      problem = AeProject::Text::PathToUtf8(file) + ": does not exist";
      return false;
    }
    std::string reason;
    std::optional<Bitmap> image = ReadPngBytes(*bytes, reason);
    if (!image) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + reason;
      return false;
    }
    return AddSheet(FileStem(file, MAX_DRAWING_NAME - 4), AeProject::Text::PathToUtf8(file.filename()), *bytes, std::move(*image), problem);
  }

  bool Workbench::AddSheet(const std::string &base, std::string source, const std::string &bytes, Bitmap image, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    std::optional<ImportSheet> sheet = ImportSheet::Create(std::move(image), source, Sha256Hex(bytes), problem);
    if (!sheet) {
      return false;
    }
    if (sheet_) {
      if (!PersistSheet()) {
        problem = sheetProblem_;
        return false;
      }
      DropSheet();
    }
    // Un nombre libre entre todo lo que hay en la carpeta: un .png o un .json sueltos tampoco se pisan.
    const std::filesystem::path folder = ImportsFolder(root_, selected_);
    std::vector<std::string> taken;
    std::error_code error;
    for (const std::filesystem::directory_entry &entry : std::filesystem::directory_iterator(folder, error)) {
      taken.push_back(AeProject::Text::PathToUtf8(entry.path().stem()));
    }
    const std::string name = FreeName(taken, base);
    (void)sheet->SetPart(ProposedPart(name));
    // Primero el PNG tal cual y después el borrador: una hoja sin su PNG no aparece en la lista.
    if (std::string failure = WriteAtomically(folder / AeProject::Text::PathFromUtf8(name + ".png"), bytes); !failure.empty()) {
      problem = failure;
      return false;
    }
    if (std::string failure = SaveImport(folder, name, *sheet); !failure.empty()) {
      problem = failure;
      return false;
    }
    sheet_ = std::move(sheet);
    ++sheetSerial_;
    sheetName_ = name;
    sheetSaved_ = sheet_->Revision();
    sheetSeen_ = sheetSaved_;
    RefreshImports();
    Say(false, "CharacterLab put " + source + " in the import table as " + name + " (" + std::to_string(sheet_->Image().Width()) + "x" +
                   std::to_string(sheet_->Image().Height()) + ")");
    return true;
  }

  bool Workbench::SheetFromDrawing(std::string &problem) {
    if (!document_) {
      problem = "open a drawing first";
      return false;
    }
    if (!Persist()) {
      problem = saveProblem_; // primero el dibujo en el disco: la hoja sale de lo que está guardado
      return false;
    }
    Bitmap composite = document_->Composite();
    if (composite.Empty()) {
      problem = "the drawing " + drawingName_ + " has no visible pixel";
      return false;
    }
    const std::optional<std::string> bytes = PngBytes(composite);
    if (!bytes) {
      problem = "the drawing " + drawingName_ + " could not be encoded as PNG";
      return false;
    }
    // La hoja se llama como el dibujo; su única celda es el lienzo entero, con el pivote abajo en el centro.
    return AddSheet(drawingName_.substr(0, MAX_DRAWING_NAME - 4), drawingName_ + ".png", *bytes, std::move(composite), problem);
  }

  bool Workbench::SheetFromLayers(std::string &problem) {
    if (!document_) {
      problem = "open a drawing first";
      return false;
    }
    if (!Persist()) {
      problem = saveProblem_; // primero el dibujo en el disco: la hoja sale de lo que está guardado
      return false;
    }
    // Cada capa visible con arte, de abajo arriba, sola sobre transparente con su opacidad: lo que aporta a la composición.
    const LayerStack &stack = document_->Layers();
    const int width = stack.Width();
    const int height = stack.Height();
    std::vector<const Layer *> kept;
    std::vector<Bitmap> cells;
    for (const Layer &layer : stack.Layers()) {
      if (!layer.visible || !layer.pixels || layer.opacity <= 0) {
        continue;
      }
      Bitmap cell(width, height);
      for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
          cell.Set(x, y, Over(TRANSPARENT_PIXEL, layer.pixels->At(x, y), layer.opacity));
        }
      }
      if (!cell.Empty()) {
        kept.push_back(&layer);
        cells.push_back(std::move(cell));
      }
    }
    if (kept.empty()) {
      problem = "the drawing " + drawingName_ + " has no visible pixel";
      return false;
    }
    // Las celdas en filas, en orden de lectura, sin pasar del lado de una imagen importable.
    const int count = static_cast<int>(kept.size());
    const int columns = std::max(1, std::min(count, MAX_IMPORT_SIDE / std::max(1, width)));
    const int rows = (count + columns - 1) / columns;
    Bitmap image(width * columns, height * rows);
    for (int i = 0; i < count; ++i) {
      for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
          image.Set((i % columns) * width + x, (i / columns) * height + y, cells[static_cast<std::size_t>(i)].At(x, y));
        }
      }
    }
    const std::optional<std::string> bytes = PngBytes(image);
    if (!bytes) {
      problem = "the drawing " + drawingName_ + " could not be encoded as PNG";
      return false;
    }
    if (!AddSheet(drawingName_.substr(0, MAX_DRAWING_NAME - 4), drawingName_ + ".png", *bytes, std::move(image), problem)) {
      return false;
    }
    ImportSheet &sheet = *sheet_;
    std::string cut;
    if (!sheet.CutGrid(GridSpec{0, 0, width, height, 0, 0, columns, rows}, cut) && !cut.empty()) {
      problem = cut;
      return false;
    }
    std::vector<std::size_t> extra; // las celdas vacías que sobran al final de la última fila
    for (std::size_t i = kept.size(); i < sheet.Cells().size(); ++i) {
      extra.push_back(i);
    }
    (void)sheet.RemoveCells(std::move(extra));
    // Un fragmento por capa, en el orden del dibujo: dentro de una misma capa del rig, el compositor los dibuja en ese orden.
    PartSpec part = sheet.Part();
    const FragmentSpec proposed = part.fragments.empty() ? FragmentSpec{} : part.fragments.front();
    const CharacterRig2D *rig = catalog_.catalog ? catalog_.catalog->FindRig(part.rig) : nullptr;
    part.fragments.clear();
    std::vector<std::string> ids;
    for (const Layer *layer : kept) {
      // El ID sale del nombre de la capa: ASCII en minúsculas, empezando por letra y sin repetir.
      std::string name = layer->name;
      std::ranges::replace_if(name, [](char c) { return c == '/' || c == '\\' || c == ':' || c == '.'; }, '_');
      std::string base = FileStem(AeProject::Text::PathFromUtf8(name + ".png"), MAX_LABEL_BYTES - 4);
      std::ranges::transform(base, base.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (base.empty() || !std::isalpha(static_cast<unsigned char>(base.front()))) {
        base = base.empty() ? std::string("capa") : ("capa-" + base).substr(0, MAX_LABEL_BYTES - 4); // con «-NN» detrás, aún cabe en 64
      }
      std::string id = base;
      for (int n = 2; std::ranges::find(ids, id) != ids.end(); ++n) {
        id = base + "-" + std::to_string(n);
      }
      FragmentSpec fragment = proposed;
      fragment.id = id;
      if (rig != nullptr) {
        for (const std::string &rigLayer : rig->layers) {
          if (SameName(rigLayer, id)) {
            fragment.layer = rigLayer; // la capa del rig con el mismo nombre
          }
        }
      }
      part.fragments.push_back(std::move(fragment));
      ids.push_back(std::move(id));
    }
    (void)sheet.SetPart(std::move(part));
    for (std::size_t i = 0; i < ids.size(); ++i) {
      (void)sheet.SetFragment({i}, ids[i]);
    }
    if (!PersistSheet()) {
      problem = sheetProblem_;
      return false;
    }
    Say(false, "CharacterLab split the drawing " + drawingName_ + " into " + std::to_string(ids.size()) + " fragments, one per visible layer, in the sheet " +
                   sheetName_);
    return true;
  }

  std::optional<PublishPlan> Workbench::PlanSheetPublish(std::vector<std::string> &problems) const {
    if (!sheet_ || Selected() == nullptr) {
      problems.push_back("open a sheet first");
      return std::nullopt;
    }
    // Solo se publica lo que el Character System acaba de validar con la definición de vista previa: la cobertura incluida.
    if (!CheckCurrent() || !check_.catalog) {
      problems.push_back("validate the sheet first: only a sheet whose current revision validates can be published");
      return std::nullopt;
    }
    return PlanPublish(root_, selected_, loadedRef_, *sheet_, problems);
  }

  PublishResult Workbench::PublishSheet(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    if (!sheet_ || Selected() == nullptr) {
      result.message = "open a sheet first";
      return result;
    }
    if (plan.project != selected_) {
      result.message = "the publication was prepared for " + plan.project + ", not for " + selected_;
      return result;
    }
    (void)PersistSheet();
    result = Publish(root_, generator, plan, hook);
    if (result.ok) {
      const std::string what = plan.edit ? std::string(plan.patch ? "a PATCH of the part '" : "a MINOR of the part '") : std::string("the part '");
      Say(false, "CharacterLab published " + what + plan.part + "' in " + plan.to.catalogId + "@" + plan.to.catalogVersion + " (" +
                     std::to_string(plan.regions) + " regions, a " + std::to_string(plan.width) + "x" + std::to_string(plan.height) + " atlas) and " +
                     selected_ + " now uses it");
    } else {
      Say(true, "CharacterLab could not publish the part '" + plan.part + "': " + result.message);
    }
    return result;
  }

  std::optional<PublishPlan> Workbench::PlanDefinitionPublish(std::string_view definition, const std::vector<SlotChange> &slots,
                                                              std::vector<std::string> &problems) const {
    if (Selected() == nullptr) {
      problems.push_back("choose a project first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanDefinitionPublish(root_, selected_, loadedRef_, definition, slots, problems);
  }

  PublishResult Workbench::PublishDefinition(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    if (Selected() == nullptr || plan.definition.empty()) {
      result.message = "prepare the publication of a definition first";
      return result;
    }
    if (plan.project != selected_) {
      result.message = "the publication was prepared for " + plan.project + ", not for " + selected_;
      return result;
    }
    result = Publish(root_, generator, plan, hook);
    if (result.ok) {
      Say(false, "CharacterLab published the definition '" + plan.definition + "' in " + plan.to.catalogId + "@" + plan.to.catalogVersion + " and " +
                     selected_ + " now uses it");
    } else {
      Say(true, "CharacterLab could not publish the definition '" + plan.definition + "': " + result.message);
    }
    return result;
  }

  bool Workbench::SheetFromPart(std::string_view part, std::string &problem) {
    if (Selected() == nullptr || !catalog_.catalog) {
      problem = "choose a project with a valid catalog first";
      return false;
    }
    std::optional<PartSheet> made = SheetOfPart(root_ / "Content", *catalog_.catalog, part, problem);
    if (!made || !AddSheet(std::string(part), made->source, made->png, std::move(made->image), problem)) {
      return false;
    }
    // La hoja nueva trae una sola celda con la imagen entera: se sustituye por una por cuadro, sin recortar, con su pivote y su etiqueta.
    ImportSheet &sheet = *sheet_;
    (void)sheet.SetTrim(false);
    (void)sheet.RemoveCells({0});
    (void)sheet.SetPart(made->part);
    for (std::size_t i = 0; i < made->cells.size(); ++i) {
      const ImportCell &cell = made->cells[i];
      if (!sheet.AddCell(cell.rect, problem)) {
        return false;
      }
      (void)sheet.SetPivot({i}, cell.pivot);
      (void)sheet.SetBlank({i}, cell.blank);
      (void)sheet.SetFragment({i}, cell.label.fragment);
      (void)sheet.SetVariant({i}, cell.label.variant);
      (void)sheet.SetAction({i}, cell.label.action);
      (void)sheet.SetView({i}, cell.label.view);
      (void)sheet.Number({i}, cell.label.frame);
    }
    if (!SaveSheet(problem)) {
      return false;
    }
    Say(false, "CharacterLab opened the published part '" + std::string(part) + "' in the import table as " + sheetName_ + " (" + std::to_string(made->cells.size()) +
                   " cells); publishing it replaces the part");
    return true;
  }

  std::optional<PublishPlan> Workbench::PlanPartEdit(std::string_view part, const PartChange &change, std::vector<std::string> &problems) const {
    if (Selected() == nullptr) {
      problems.push_back("choose a project first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanPartEdit(root_, selected_, loadedRef_, part, change, problems);
  }

  PublishResult Workbench::PublishPartEdit(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    if (Selected() == nullptr || !plan.edit || plan.part.empty() || !plan.page.empty()) {
      result.message = "prepare the publication of the part's metadata first";
      return result;
    }
    if (plan.project != selected_) {
      result.message = "the publication was prepared for " + plan.project + ", not for " + selected_;
      return result;
    }
    result = Publish(root_, generator, plan, hook);
    if (result.ok) {
      Say(false, "CharacterLab published a " + std::string(plan.patch ? "PATCH" : "MINOR") + " of the part '" + plan.part + "' in " + plan.to.catalogId + "@" +
                     plan.to.catalogVersion + " and " + selected_ + " now uses it");
    } else {
      Say(true, "CharacterLab could not publish the part '" + plan.part + "': " + result.message);
    }
    return result;
  }

  std::vector<std::string> Workbench::SavedAppearances() const {
    return Selected() != nullptr ? AeCharacterLab::SavedAppearances(root_, selected_) : std::vector<std::string>{};
  }

  std::string Workbench::SaveAppearance(std::string_view name, const CharacterAppearance &validated, bool replace) {
    if (Selected() == nullptr) {
      return "choose a project first";
    }
    std::string problem = AeCharacterLab::SaveAppearance(root_, selected_, name, validated, replace);
    std::string ignored;
    const std::string slot = AppearanceSlot(selected_, name, ignored);
    if (problem.empty()) {
      Say(false, "CharacterLab saved the appearance '" + std::string(name) + "' of " + selected_ + " in the slot " + slot + " (" + validated.catalogId + "@" +
                     validated.catalogVersion + ")");
    } else {
      Say(true, "CharacterLab could not save the appearance '" + std::string(name) + "': " + problem);
    }
    return problem;
  }

  SavedAppearance Workbench::OpenAppearance(std::string_view name) const {
    if (Selected() == nullptr) {
      SavedAppearance none;
      none.name = name;
      none.problems.push_back("choose a project first");
      return none;
    }
    SavedAppearance saved = AeCharacterLab::OpenAppearance(root_, selected_, name);
    if (saved.appearance) {
      Say(false, "CharacterLab opened the appearance '" + saved.name + "' of " + selected_ + " (" + saved.appearance->catalogId + "@" +
                     saved.appearance->catalogVersion + ")");
    } else if (!saved.problems.empty()) {
      Say(true, "CharacterLab could not open the appearance '" + saved.name + "': " + saved.problems.front());
    }
    return saved;
  }

  std::optional<MigrationProposal> Workbench::ProposeMigration(const CharacterAppearance &saved, CharacterProblems &problems) const {
    if (!catalog_.catalog) {
      problems.push_back({"missing-catalog", "", "", "", "", "the project has no valid catalog"});
      return std::nullopt;
    }
    return AeCharacterLab::ProposeMigration(root_ / "Content", *catalog_.catalog, saved, problems);
  }

  std::string Workbench::AcceptMigration(const SavedAppearance &source, const CharacterAppearance &migrated) {
    if (Selected() == nullptr) {
      return "choose a project first";
    }
    std::string problem = AeCharacterLab::AcceptMigration(root_, selected_, source, migrated);
    if (problem.empty()) {
      Say(false, "CharacterLab migrated the appearance '" + source.name + "' of " + selected_ + " to " + migrated.catalogId + "@" + migrated.catalogVersion +
                     " and kept the original in " + AeProject::Text::PathToUtf8(AppearanceOriginals(root_, selected_).lexically_relative(root_)));
    } else {
      Say(true, "CharacterLab could not migrate the appearance '" + source.name + "': " + problem);
    }
    return problem;
  }

  bool Workbench::OpenImport(std::string_view name, std::string &problem) {
    if (selected_.empty()) {
      problem = "choose a project first";
      return false;
    }
    if (!ValidDrawingName(name, problem)) {
      return false;
    }
    if (sheet_ && sheetName_ == name) {
      return true;
    }
    std::optional<ImportSheet> loaded = LoadImport(ImportsFolder(root_, selected_), name, problem);
    if (!loaded) {
      Say(true, "CharacterLab could not open the import sheet: " + problem);
      return false;
    }
    if (sheet_) {
      if (!PersistSheet()) {
        problem = sheetProblem_;
        return false;
      }
      DropSheet();
    }
    sheet_ = std::move(loaded);
    ++sheetSerial_;
    sheetName_ = std::string(name);
    sheetSaved_ = sheet_->Revision();
    sheetSeen_ = sheetSaved_;
    Say(false, "CharacterLab opened the import sheet " + sheetName_);
    return true;
  }

  bool Workbench::CloseImport(std::string &problem) {
    if (!sheet_) {
      return true;
    }
    if (!PersistSheet()) {
      problem = sheetProblem_;
      return false;
    }
    DropSheet();
    return true;
  }

  bool Workbench::SaveSheet(std::string &problem) {
    if (!PersistSheet()) {
      problem = sheetProblem_;
      return false;
    }
    return true;
  }

  bool Workbench::CheckSheet() {
    const ProjectEntry *entry = Selected();
    if (!sheet_ || entry == nullptr) {
      return false;
    }
    (void)PersistSheet(); // el candidato sale de la hoja en memoria; guardarla es aparte y un fallo ya está en la Consola
    const std::filesystem::path png = ImportsFolder(root_, selected_) / AeProject::Text::PathFromUtf8(sheetName_ + ".png");
    // Con las piezas del catálogo en los otros slots de la definición activa, para verla ensamblada (FAB-02).
    const std::vector<CandidateSlot> slots = catalog_.catalog ? AssemblySlots(*catalog_.catalog, sheet_->Part()) : std::vector<CandidateSlot>{};
    check_ = CheckCandidate(root_, entry->catalog, *sheet_, sheetName_, png, PreviewFolder(root_, selected_), slots);
    checkSerial_ = sheetSerial_;
    checkRevision_ = sheet_->Revision();
    if (check_.catalog) {
      Say(false, "CharacterLab validated the sheet " + sheetName_ + " as the part '" + sheet_->Part().id + "' with " + std::to_string(check_.regions) +
                     " regions in a candidate of " + entry->catalog.catalogId + "@" + entry->catalog.catalogVersion);
      if (check_.assembled) {
        std::string together;
        for (const CandidateSlot &slot : check_.slots) {
          together += slot.part == sheet_->Part().id ? std::string() : (together.empty() ? "" : ", ") + slot.slot + "=" + slot.part;
        }
        Say(false, "CharacterLab previews the part '" + sheet_->Part().id + "' assembled with " + together);
      } else if (!check_.assemblyProblem.empty()) {
        Say(false, "CharacterLab previews the part '" + sheet_->Part().id + "' alone; assembled with the other parts it does not validate: " +
                       check_.assemblyProblem);
      }
    } else {
      Say(true, "CharacterLab could not validate the sheet " + sheetName_ + (check_.problems.empty() ? std::string() : ": " + check_.problems.front()));
    }
    return check_.catalog != nullptr;
  }

  bool Workbench::PersistRig() {
    if (!rig_) {
      return true;
    }
    rig_->End(); // un arrastre a medias se guarda como su paso
    if (!RigDirty()) {
      return true;
    }
    const std::string problem = SaveRigDraft(RigsFolder(root_, selected_), rig_->Rig());
    if (!problem.empty()) {
      if (problem != rigProblem_) {
        Say(true, "CharacterLab could not save the rig: " + problem); // una vez por causa, no en cada intento
      }
      rigProblem_ = problem;
      return false;
    }
    rigProblem_.clear();
    rigSaved_ = rig_->Revision();
    return true;
  }

  void Workbench::DropRig() {
    rig_.reset();
    ++rigSerial_;
    rigSaved_ = 0;
    rigSeen_ = 0;
    rigChangedAt_ = 0.0;
    rigProblem_.clear();
    rigCheck_ = {};
    rigCheckSerial_ = 0;
    rigCheckRevision_ = 0;
  }

  void Workbench::RefreshRigs() { rigDrafts_ = selected_.empty() ? std::vector<std::string>{} : ListRigDrafts(RigsFolder(root_, selected_)); }

  bool Workbench::PlaceRig(RigDocument document, std::string &problem) {
    if (rig_ && !PersistRig()) {
      problem = rigProblem_;
      return false;
    }
    problem = SaveRigDraft(RigsFolder(root_, selected_), document.Rig());
    if (!problem.empty()) {
      return false;
    }
    DropRig();
    rig_ = std::move(document);
    rigSaved_ = rig_->Revision();
    rigSeen_ = rigSaved_;
    RefreshRigs();
    return true;
  }

  bool Workbench::CreateRig(std::string_view id, CharacterPoint canvas, CharacterPoint root, int directions, std::string_view projection, std::string &problem) {
    if (Selected() == nullptr || !catalog_.catalog) {
      problem = "choose a project with a valid catalog first";
      return false;
    }
    if (!ValidRigFileName(id, problem)) {
      return false;
    }
    // Un ID que ya usa un rig publicado o un borrador se abre con «Editar», no se pisa.
    if (catalog_.catalog->FindRig(id) != nullptr || std::ranges::find(rigDrafts_, std::string(id)) != rigDrafts_.end()) {
      problem = "the project already has a rig '" + std::string(id) + "'";
      return false;
    }
    std::optional<RigDocument> document = RigDocument::Create(std::string(id), canvas, root, directions, std::string(projection), problem);
    if (!document || !PlaceRig(std::move(*document), problem)) {
      return false;
    }
    Say(false, "CharacterLab created the rig '" + std::string(id) + "' in " + selected_);
    return true;
  }

  bool Workbench::EditRig(std::string_view id, std::string &problem) {
    if (Selected() == nullptr || !catalog_.catalog) {
      problem = "choose a project with a valid catalog first";
      return false;
    }
    if (std::ranges::find(rigDrafts_, std::string(id)) != rigDrafts_.end()) {
      return OpenRig(id, problem); // ya hay un borrador: se sigue donde se dejó
    }
    std::string file;
    const std::optional<nlohmann::ordered_json> published = PublishedRig(root_ / "Content", loadedRef_, id, file, problem);
    if (!published) {
      return false;
    }
    std::optional<RigDraft> draft = ReadRig(*published, problem);
    if (!draft) {
      problem = "the rig '" + std::string(id) + "' cannot be edited in CharacterLab: " + problem;
      return false;
    }
    std::optional<RigDocument> document = RigDocument::FromDraft(std::move(*draft), problem);
    if (!document || !PlaceRig(std::move(*document), problem)) {
      return false;
    }
    Say(false, "CharacterLab opened the published rig '" + std::string(id) + "' of " + loadedRef_.catalogId + "@" + loadedRef_.catalogVersion + " as a draft");
    return true;
  }

  bool Workbench::OpenRig(std::string_view id, std::string &problem) {
    if (Selected() == nullptr) {
      problem = "choose a project first";
      return false;
    }
    if (rig_ && rig_->Rig().id == id) {
      return true;
    }
    std::optional<RigDraft> draft = LoadRigDraft(RigsFolder(root_, selected_), id, problem);
    std::optional<RigDocument> document = draft ? RigDocument::FromDraft(std::move(*draft), problem) : std::nullopt;
    if (!document) {
      return false;
    }
    if (rig_) {
      if (!PersistRig()) {
        problem = rigProblem_;
        return false;
      }
    }
    DropRig();
    rig_ = std::move(*document);
    rigSaved_ = rig_->Revision();
    rigSeen_ = rigSaved_;
    return true;
  }

  bool Workbench::CloseRig(std::string &problem) {
    if (!rig_) {
      return true;
    }
    if (!PersistRig()) {
      problem = rigProblem_;
      return false;
    }
    DropRig();
    return true;
  }

  bool Workbench::SaveRig(std::string &problem) {
    if (!PersistRig()) {
      problem = rigProblem_;
      return false;
    }
    return true;
  }

  bool Workbench::CheckRig() {
    if (!rig_ || Selected() == nullptr) {
      return false;
    }
    rig_->End();
    rigCheck_ = AeCharacterLab::CheckRig(root_, loadedRef_, rig_->Rig(), RigPreviewFolder(root_, selected_));
    rigCheckSerial_ = rigSerial_;
    rigCheckRevision_ = rig_->Revision();
    if (rigCheck_.catalog) {
      Say(false, "CharacterLab validated the rig '" + rig_->Rig().id + "' with the Character System");
    } else {
      Say(true, "CharacterLab could not validate the rig '" + rig_->Rig().id + "'" + (rigCheck_.problems.empty() ? std::string() : ": " + rigCheck_.problems.front()));
    }
    return rigCheck_.catalog != nullptr;
  }

  std::optional<PublishPlan> Workbench::PlanRigPublish(std::vector<std::string> &problems) const {
    if (Selected() == nullptr || !rig_) {
      problems.push_back("open a rig first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanRigPublish(root_, selected_, loadedRef_, rig_->Rig(), problems);
  }

  PublishResult Workbench::PublishRig(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    if (Selected() == nullptr || plan.rig.empty()) {
      result.message = "prepare the publication of a rig first";
      return result;
    }
    if (plan.project != selected_) {
      result.message = "the publication was prepared for " + plan.project + ", not for " + selected_;
      return result;
    }
    result = Publish(root_, generator, plan, hook);
    if (result.ok) {
      Say(false, "CharacterLab published the rig '" + plan.rig + "' in " + plan.to.catalogId + "@" + plan.to.catalogVersion + " and " + selected_ + " now uses it");
      // Lo publicado es la nueva partida del borrador: sus cuadros ya son los del catálogo.
      if (rig_ && rig_->Rig().id == plan.rig) {
        rig_->Published();
        (void)PersistRig();
      }
    } else {
      Say(true, "CharacterLab could not publish the rig '" + plan.rig + "': " + result.message);
    }
    return result;
  }

  const CharacterClip2D *Workbench::Clip(std::string_view id) const {
    if (rig_) {
      if (const auto found = rig_->Rig().clips.find(std::string(id)); found != rig_->Rig().clips.end()) {
        return &found->second;
      }
    }
    return catalog_.catalog ? catalog_.catalog->FindClip(id) : nullptr;
  }

  std::optional<std::filesystem::path> Workbench::ExportContactSheet(std::string_view definition, std::string_view action, CharacterView view, int scale, std::string &problem) {
    if (Selected() == nullptr) {
      problem = "choose a project first";
      return std::nullopt;
    }
    // La de ahora, con el rig en edición ya validado; la de antes, con lo publicado. Sin candidato vigente, solo lo publicado.
    const bool candidate = RigCheckCurrent() && rigCheck_.catalog != nullptr;
    std::string ignored;
    const std::optional<Bitmap> after = candidate ? ContactSheet(rigCheck_.catalog, rigCheck_.content, definition, action, view, scale, problem) : std::nullopt;
    const std::optional<Bitmap> before =
        catalog_.catalog ? ContactSheet(catalog_.catalog, root_ / "Content", definition, action, view, scale, candidate ? ignored : problem) : std::nullopt;
    if ((candidate && !after) || (!candidate && !before)) {
      problem = problem.empty() ? "there is no valid catalog to draw" : problem;
      return std::nullopt;
    }
    const Bitmap sheet = after && before ? StackSheets(*before, *after) : (after ? *after : *before);
    const std::filesystem::path file = ExportsFolder(root_, selected_) / "review" /
                                       AeProject::Text::PathFromUtf8(std::string(definition) + "." + std::string(action) + "." + std::string(CharacterViewName(view)) + ".x" +
                                                                     std::to_string(scale) + ".png");
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (const std::string failure = WritePng(file, sheet); !failure.empty()) {
      problem = failure;
      Say(true, "CharacterLab could not export the contact sheet: " + failure);
      return std::nullopt;
    }
    Say(false, "CharacterLab exported the contact sheet " + AeProject::Text::PathToUtf8(file));
    return file;
  }

  std::optional<PublishPlan> Workbench::PlanTemplatePublish(std::string_view templateId, std::vector<std::string> &problems,
                                                            const std::vector<CharacterSource2D> &sources) const {
    if (Selected() == nullptr || !rig_) {
      problems.push_back("open a rig first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanTemplatePublish(root_, selected_, loadedRef_, rig_->Rig(), templateId, problems, sources);
  }

  bool Workbench::DeriveRig(std::string_view templateId, std::string_view id, std::string &problem) {
    if (Selected() == nullptr || !catalog_.catalog) {
      problem = "choose a project with a valid catalog first";
      return false;
    }
    if (!ValidRigFileName(id, problem)) {
      return false;
    }
    if (catalog_.catalog->FindRig(id) != nullptr || std::ranges::find(rigDrafts_, std::string(id)) != rigDrafts_.end()) {
      problem = "the project already has a rig '" + std::string(id) + "'";
      return false;
    }
    // El borrador nace con todo lo de la plantilla publicada y la cita: la validación exige que conserve su cabecera y su árbol.
    std::string file;
    const std::optional<nlohmann::ordered_json> published = PublishedTemplate(root_ / "Content", loadedRef_, templateId, file, problem);
    std::optional<RigDraft> base = published ? ReadTemplate(*published, problem) : std::nullopt;
    if (!base) {
      return false;
    }
    std::optional<RigDocument> document = RigDocument::Derive(*base, std::string(id), std::string(templateId), problem);
    if (!document || !PlaceRig(std::move(*document), problem)) {
      return false;
    }
    Say(false, "CharacterLab derived the rig '" + std::string(id) + "' from the template '" + std::string(templateId) + "' in " + selected_);
    return true;
  }

  std::optional<PublishPlan> Workbench::PlanTemplateApply(std::string_view templateId, std::string_view definition, std::string_view rigId,
                                                          std::vector<std::string> &problems) const {
    if (Selected() == nullptr) {
      problems.push_back("choose a project first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanTemplateApply(root_, selected_, loadedRef_, templateId, definition, rigId, problems);
  }

  PublishResult Workbench::PublishTemplate(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    // Qué se publica, para decirlo en la Consola.
    std::string what;
    if (!plan.rigTemplate.empty()) {
      what = "the rig template '" + plan.rigTemplate + "'";
    } else if (!plan.appliedTemplate.empty()) {
      what = "the rig template '" + plan.appliedTemplate + "'";
    } else if (!plan.clipTemplate.empty()) {
      what = plan.clipTemplates > 1 ? std::to_string(plan.clipTemplates) + " clip templates" : "the clip template '" + plan.clipTemplate + "'";
    } else if (!plan.copiedTemplate.empty()) {
      what = "the template '" + plan.copiedTemplate + "' of " + plan.package;
    } else if (!plan.imported.empty()) {
      what = "the part '" + plan.imported + "' of " + plan.package;
    } else if (!plan.movedImport.empty()) {
      what = "the import '" + plan.movedImport + "' with " + plan.package;
    } else if (!plan.newDefinition.empty()) {
      what = "the definition '" + plan.newDefinition + "'";
    }
    if (Selected() == nullptr || what.empty()) {
      result.message = "prepare the publication of a template first";
      return result;
    }
    if (plan.project != selected_) {
      result.message = "the publication was prepared for " + plan.project + ", not for " + selected_;
      return result;
    }
    result = Publish(root_, generator, plan, hook);
    const std::string where = plan.to.catalogId + "@" + plan.to.catalogVersion;
    if (!result.ok) {
      Say(true, "CharacterLab could not publish " + what + ": " + result.message);
    } else if (!plan.appliedTemplate.empty()) {
      Say(false, "CharacterLab applied the rig template '" + plan.appliedTemplate + "' to the definition '" + plan.definition + "' as the rig '" + plan.appliedRig + "' in " +
                     where + " and " + selected_ + " now uses it");
    } else if (!plan.copiedTemplate.empty()) {
      Say(false, "CharacterLab copied " + what + " to " + where + " and " + selected_ + " now uses it");
    } else if (!plan.imported.empty()) {
      Say(false, "CharacterLab imported " + what + " in " + where + " and " + selected_ + " now uses it");
    } else if (!plan.movedImport.empty()) {
      Say(false, "CharacterLab updated " + what + " in " + where + " and " + selected_ + " now uses it");
    } else {
      Say(false, "CharacterLab published " + what + " in " + where + " and " + selected_ + " now uses it");
    }
    return result;
  }

  std::vector<SlotChange> Workbench::VariantSlots(std::string_view source, std::string_view rig, std::vector<std::string> &problems) const {
    std::vector<SlotChange> slots;
    if (Selected() == nullptr || !catalog_.catalog) {
      problems.push_back("choose a project first");
      return slots;
    }
    const CharacterCatalog2D &catalog = *catalog_.catalog;
    const CharacterDefinition *from = catalog.Model().FindDefinition(source);
    const CharacterRig2D *target = catalog.FindRig(rig);
    if (from == nullptr) {
      problems.push_back("the catalog " + catalog.Identity() + " has no definition '" + std::string(source) + "'");
      return slots;
    }
    if (target == nullptr) {
      problems.push_back("the catalog " + catalog.Identity() + " has no rig '" + std::string(rig) + "'");
      return slots;
    }
    // Sin conversión entre familias de perspectiva (04 §11.2): solo cuenta el arte que dice que es de la proyección del rig.
    for (const CharacterSlot &slot : from->slots) {
      SlotChange change;
      change.slot = slot.id;
      for (const CharacterPart &part : catalog.Model().Parts()) {
        const CharacterPart2D *art = catalog.FindArt(part.id);
        if (part.slot == slot.id && std::ranges::find(part.families, from->family) != part.families.end() && art != nullptr && art->projection == target->projection) {
          change.accepts.push_back(part.id);
        }
      }
      if (slot.required && change.accepts.empty()) {
        problems.push_back("the slot '" + slot.id + "' is required in '" + std::string(source) + "' and no part of the family '" + from->family + "' is drawn for the " +
                           target->projection + " projection: draw or import it and declare its projection in its card first");
      } else if (slot.required) {
        change.required = true;
        change.fallback = change.accepts.front();
      }
      slots.push_back(std::move(change));
    }
    return slots;
  }

  std::optional<PublishPlan> Workbench::PlanVariant(std::string_view source, std::string_view definition, std::string_view rig, std::vector<std::string> &problems) const {
    const std::size_t before = problems.size();
    const std::vector<SlotChange> slots = VariantSlots(source, rig, problems);
    if (problems.size() != before) {
      return std::nullopt;
    }
    return PlanDefinitionCreate(definition, catalog_.catalog->Model().FindDefinition(source)->family, rig, slots, problems);
  }

  std::optional<PublishPlan> Workbench::PlanDefinitionCreate(std::string_view definition, std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots,
                                                             std::vector<std::string> &problems) const {
    if (Selected() == nullptr) {
      problems.push_back("choose a project first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanDefinitionCreate(root_, selected_, loadedRef_, definition, family, rig, slots, problems);
  }

  std::optional<PublishPlan> Workbench::PlanClipTemplatePublish(std::string_view action, std::string_view templateId, std::vector<std::string> &problems,
                                                                const std::vector<CharacterSource2D> &sources) const {
    // El clip vigente de la acción: el que edita el borrador o, si no lo ha tocado, el del catálogo.
    const CharacterClip2D *clip = nullptr;
    if (rig_) {
      if (const auto used = rig_->Rig().actions.find(std::string(action)); used != rig_->Rig().actions.end()) {
        clip = Clip(used->second);
      }
    }
    if (Selected() == nullptr || clip == nullptr) {
      problems.push_back("open a rig and choose one of its actions first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanClipTemplatePublish(root_, selected_, loadedRef_, rig_->Rig(), *clip, action, templateId, problems, sources);
  }

  std::optional<PublishPlan> Workbench::PlanClipTemplatesPublish(const std::vector<ClipTemplateRequest> &requests, std::vector<std::string> &problems,
                                                                 const std::vector<CharacterSource2D> &sources) const {
    if (Selected() == nullptr || !rig_) {
      problems.push_back("open a rig and choose one of its actions first");
      return std::nullopt;
    }
    // El clip vigente de cada acción: el que edita el borrador o, si no lo ha tocado, el del catálogo.
    std::vector<CharacterClip2D> clips;
    for (const ClipTemplateRequest &request : requests) {
      const auto used = rig_->Rig().actions.find(request.action);
      const CharacterClip2D *clip = used != rig_->Rig().actions.end() ? Clip(used->second) : nullptr;
      if (clip == nullptr) {
        problems.push_back("open a rig and choose one of its actions first: '" + request.action + "' is not one");
        return std::nullopt;
      }
      clips.push_back(*clip);
    }
    return AeCharacterLab::PlanClipTemplatesPublish(root_, selected_, loadedRef_, rig_->Rig(), requests, clips, problems, sources);
  }

  bool Workbench::DeriveClip(std::string_view templateId, std::string_view action, std::string_view clipId, std::string &problem) {
    if (Selected() == nullptr || !catalog_.catalog || !rig_) {
      problem = "open a rig first";
      return false;
    }
    const CharacterClipTemplate2D *source = catalog_.catalog->FindClipTemplate(templateId);
    if (source == nullptr) {
      problem = "the catalog " + catalog_.catalog->Identity() + " publishes no clip template '" + std::string(templateId) + "'";
      return false;
    }
    if (!CharacterIds::IsLocal(action) || !CharacterIds::IsLocal(clipId)) {
      problem = "choose the action and the ID of its clip: lowercase ASCII letters, digits, '.', '_' or '-', starting with a letter";
      return false;
    }
    if (Clip(clipId) != nullptr) {
      problem = "the catalog already has a clip '" + std::string(clipId) + "': give the derived clip another ID";
      return false;
    }
    if (!AeCharacterLab::DeriveClip(*rig_, *source, catalog_.catalog->Identity(), action, clipId, problem)) {
      return false;
    }
    Say(false, "CharacterLab derived the action '" + std::string(action) + "' of the rig '" + rig_->Rig().id + "' from the clip template '" + std::string(templateId) + "'");
    return true;
  }

  const std::vector<SharedPackage> &Workbench::Packages() {
    if (!packagesRead_ || packagesFor_ != catalog_.catalog) {
      packages_ = root_.empty() ? std::vector<SharedPackage>{} : SharedPackages(root_);
      packagesFor_ = catalog_.catalog;
      packagesRead_ = true;
    }
    return packages_;
  }

  const SharedPackage *Workbench::Package(std::string_view catalogId) {
    const std::vector<SharedPackage> &packages = Packages();
    const auto found = std::ranges::find_if(packages, [&](const SharedPackage &package) { return package.reference.catalogId == catalogId; });
    return found != packages.end() ? &*found : nullptr;
  }

  std::optional<PublishPlan> Workbench::PlanTemplateCopy(std::string_view package, TemplateKind kind, std::string_view templateId, std::vector<std::string> &problems) {
    const SharedPackage *found = Selected() != nullptr ? Package(package) : nullptr;
    if (found == nullptr) {
      problems.push_back("the root has no shared package '" + std::string(package) + "'");
      return std::nullopt;
    }
    return AeCharacterLab::PlanTemplateCopy(root_, selected_, loadedRef_, found->reference, kind, templateId, problems);
  }

  std::optional<PublishPlan> Workbench::PlanPartImport(std::string_view package, std::string_view alias, std::string_view part, std::vector<std::string> &problems) {
    const SharedPackage *found = Selected() != nullptr ? Package(package) : nullptr;
    if (found == nullptr) {
      problems.push_back("the root has no shared package '" + std::string(package) + "'");
      return std::nullopt;
    }
    return AeCharacterLab::PlanPartImport(root_, selected_, loadedRef_, found->reference, alias, part, problems);
  }

  std::optional<PublishPlan> Workbench::PlanImportUpdate(std::string_view package, std::vector<std::string> &problems) {
    const SharedPackage *found = Selected() != nullptr ? Package(package) : nullptr;
    if (found == nullptr) {
      problems.push_back("the root has no shared package '" + std::string(package) + "'");
      return std::nullopt;
    }
    return AeCharacterLab::PlanImportUpdate(root_, selected_, loadedRef_, found->reference, problems);
  }

  std::optional<PackagePlan> Workbench::PlanPackage(std::string_view packageId, std::string_view owner, const std::vector<std::string> &parts,
                                                    const std::vector<std::string> &rigTemplates, const std::vector<std::string> &clipTemplates,
                                                    std::vector<std::string> &problems) const {
    if (Selected() == nullptr) {
      problems.push_back("choose a project first");
      return std::nullopt;
    }
    return AeCharacterLab::PlanPackage(root_, selected_, loadedRef_, packageId, owner, parts, rigTemplates, clipTemplates, problems);
  }

  PublishResult Workbench::PublishPackage(const PackagePlan &plan) {
    PublishResult result;
    if (Selected() == nullptr || plan.project != selected_) {
      result.message = "prepare the package for the chosen project first";
      return result;
    }
    result = AeCharacterLab::PublishPackage(root_, plan);
    packagesRead_ = false; // la raíz tiene otro paquete, o una versión nueva de uno
    const std::string where = plan.to.catalogId + "@" + plan.to.catalogVersion;
    if (result.ok) {
      Say(false, "CharacterLab published the shared package " + where + " with " + std::to_string(plan.parts.size()) + " parts and " +
                     std::to_string(plan.rigTemplates.size() + plan.clipTemplates.size()) + " templates from " + selected_);
    } else {
      Say(true, "CharacterLab could not publish the shared package " + where + ": " + result.message);
    }
    return result;
  }
} // namespace AeCharacterLab
