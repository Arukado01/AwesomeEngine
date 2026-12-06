#pragma once

#include "CharacterLab/Candidate.h"
#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportSheet.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigFile.h"
#include "CharacterLab/SavedAppearance.h"

#include "Graphics/Characters/CharacterCatalog2D.h"
#include "ProjectGenerator/Descriptor.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Sesión de CharacterLab que comparten los paneles.
namespace AeCharacterLab {
  // Proyecto que declara catálogo de personajes.
  struct ProjectEntry {
    std::string id; // ID del juego
    AeProject::CharacterCatalogRef catalog;
  };

  // Catálogo del proyecto validado, o su fallo.
  struct CatalogStatus {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no se pudo abrir
    std::vector<std::string> problems; // una línea por problema, en inglés como los del motor
  };

  class Workbench {
  public:
    using Report = std::function<void(bool error, const std::string &text)>; // hacia la Consola del editor

    static constexpr double AUTOSAVE_DELAY = 2.0; // segundos sin tocar el dibujo antes de guardarlo solo

  private:
    Report report_;
    std::filesystem::path root_; // vacía sin raíz abierta
    int viewRevision_ = -1; // la lectura de descriptores que ya se aplicó
    std::vector<ProjectEntry> projects_;
    std::string selected_; // ID del proyecto elegido
    CatalogStatus catalog_;
    AeProject::CharacterCatalogRef loadedRef_; // referencia con la que se abrió el catálogo
    std::vector<std::string> drawings_;
    std::optional<DrawingDocument> document_;
    std::uint64_t serial_ = 0; // sube al abrir, crear o cerrar un dibujo
    std::string drawingName_;
    std::uint64_t savedRevision_ = 0; // revisión del documento que está en el disco
    std::uint64_t seenRevision_ = 0; // última revisión observada por Tick
    double changedAt_ = 0.0; // cuándo vio Tick esa revisión
    std::string saveProblem_; // último fallo al guardar
    // Autoguardado escrito fuera del frame y su resultado.
    struct Written {
      std::uint64_t serial = 0;
      std::uint64_t revision = 0;
      std::string problem;
      std::unique_ptr<LayerPngCache> pngs; // vuelve con lo que codificó
    };
    std::unique_ptr<LayerPngCache> pngs_ = std::make_unique<LayerPngCache>(); // PNG de las capas, vacío mientras escribe
    std::future<Written> writing_; // el autoguardado en marcha, si lo hay
    std::vector<Palette> palettes_; // paletas del proyecto, o la básica
    std::vector<std::string> imports_; // hojas de la mesa del proyecto elegido
    std::optional<ImportSheet> sheet_; // la hoja abierta en la mesa
    std::string sheetName_;
    std::uint64_t sheetSerial_ = 0; // sube al abrir, crear o cerrar una hoja
    std::uint64_t sheetSaved_ = 0; // revisión de la hoja que está en el disco
    std::uint64_t sheetSeen_ = 0; // última revisión observada por Tick
    double sheetChangedAt_ = 0.0;
    std::string sheetProblem_; // último fallo al guardar la hoja
    CandidateCheck check_; // la última comprobación del candidato
    std::uint64_t checkSerial_ = 0; // hoja y revisión comprobadas, 0 ninguna
    std::uint64_t checkRevision_ = 0;
    // Rig en edición con su borrador y comprobación.
    std::vector<std::string> rigDrafts_;
    std::optional<RigDocument> rig_;
    std::uint64_t rigSerial_ = 0; // sube al abrir, crear o cerrar un rig
    std::uint64_t rigSaved_ = 0; // revisión del rig que está en el disco
    std::uint64_t rigSeen_ = 0; // última revisión observada por Tick
    double rigChangedAt_ = 0.0;
    std::string rigProblem_; // último fallo al guardar el rig
    RigCheck rigCheck_;
    std::vector<SharedPackage> packages_; // paquetes compartidos leídos la última vez
    std::shared_ptr<const CharacterCatalog2D> packagesFor_; // catálogo con el que se leyeron
    bool packagesRead_ = false;
    std::uint64_t rigCheckSerial_ = 0; // rig y revisión comprobados, 0 ninguno
    std::uint64_t rigCheckRevision_ = 0;

    void Say(bool error, const std::string &text) const;
    bool Place(std::string name, DrawingDocument document, std::string &problem); // guarda un dibujo nuevo y lo abre
    std::string FreeName(const std::vector<std::string> &taken, std::string base) const; // «base», «base-2», «base-3»...
    void LoadCatalog(const ProjectEntry &entry); // lo abre con el Character System y anota el resultado
    bool Persist(); // guarda si hay cambios, false si falló
    bool Collect(Written written); // anota un autoguardado, false si falló
    void Drop(); // olvida el dibujo abierto, sin guardar
    bool PersistSheet(); // igual con la hoja de la mesa
    void DropSheet(); // olvida la hoja abierta y su comprobación, sin guardar
    bool PersistRig(); // igual con el rig en edición
    void DropRig(); // olvida el rig abierto y su comprobación, sin guardar
    bool PlaceRig(RigDocument document, std::string &problem); // guarda un rig recién hecho y lo abre
    PartSpec ProposedPart(const std::string &name) const; // pieza inicial con el primer rig
    // Abre una hoja nueva con esos bytes de PNG.
    bool AddSheet(const std::string &base, std::string source, const std::string &bytes, Bitmap image, std::string &problem);

  public:
    explicit Workbench(Report report = nullptr);
    ~Workbench(); // guarda el dibujo abierto

    Workbench(const Workbench &) = delete;
    Workbench &operator=(const Workbench &) = delete;

    // Sincroniza con la raíz, guardando al cambiarla.
    void Sync(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games, int revision);
    const std::filesystem::path &Root() const { return root_; }
    const std::vector<ProjectEntry> &Projects() const { return projects_; }
    const ProjectEntry *Selected() const;
    // Cambia de proyecto guardando el dibujo anterior.
    bool Select(std::string_view project);
    const CatalogStatus &Catalog() const { return catalog_; }
    const std::vector<std::string> &Drawings() const { return drawings_; }
    void RefreshDrawings();
    std::filesystem::path Folder() const; // carpeta de dibujos del proyecto

    bool Create(std::string_view name, int width, int height, std::string &problem); // lo crea, lo guarda y lo abre
    bool Open(std::string_view name, std::string &problem);
    bool Close(std::string &problem); // guarda antes, si falla sigue abierto
    DrawingDocument *Document() { return document_ ? &*document_ : nullptr; }
    const DrawingDocument *Document() const { return document_ ? &*document_ : nullptr; }
    std::uint64_t DocumentSerial() const { return serial_; } // otro dibujo puede ocupar la misma dirección que el anterior
    const std::string &DrawingName() const { return drawingName_; }
    std::filesystem::path DrawingPath() const; // vacía sin dibujo abierto
    bool Dirty() const { return document_ && document_->Revision() != savedRevision_; }
    bool Save(std::string &problem); // ahora mismo, si hay cambios
    // Autoguarda en otro hilo tras un rato sin cambios.
    void Tick(double now);
    void Settle(); // espera y anota el autoguardado en marcha
    bool Saving() const { return writing_.valid(); } // hay un autoguardado en marcha
    const std::string &SaveProblem() const { return saveProblem_; }

    // Paletas del proyecto elegido.
    const std::vector<Palette> &Palettes() const { return palettes_; }
    void RefreshPalettes();
    bool StorePalette(const Palette &palette, std::string &problem); // crea o sustituye <nombre>.json
    std::string NewPaletteName(std::string_view base) const; // un nombre libre a partir de base
    bool ImportPalette(const std::filesystem::path &file, std::string &problem); // .gpl, .hex o una paleta de CharacterLab
    std::optional<std::filesystem::path> ExportPalette(const Palette &palette, std::string &problem); // <nombre>.gpl y .hex en exports/

    // Las hojas de sprites entran por la mesa.
    bool CreateFromImage(const std::filesystem::path &file, std::string &problem); // dibujo nuevo con el tamaño de la imagen
    bool ImportLayer(const std::filesystem::path &file, std::string &problem); // capa nueva en el dibujo abierto, recortada al lienzo
    std::optional<std::filesystem::path> ExportImage(bool activeLayer, std::string &problem); // compuesto o capa activa, en exports/

    // Hojas de importación del proyecto con su PNG.
    const std::vector<std::string> &Imports() const { return imports_; }
    void RefreshImports();
    bool CreateImport(const std::filesystem::path &file, std::string &problem); // copia el PNG, propone la pieza y abre la hoja
    bool OpenImport(std::string_view name, std::string &problem);
    bool CloseImport(std::string &problem); // guarda antes, si falla sigue abierta
    ImportSheet *Sheet() { return sheet_ ? &*sheet_ : nullptr; }
    const ImportSheet *Sheet() const { return sheet_ ? &*sheet_ : nullptr; }
    const std::string &SheetName() const { return sheetName_; }
    std::uint64_t SheetSerial() const { return sheetSerial_; }
    bool SheetDirty() const { return sheet_ && sheet_->Revision() != sheetSaved_; }
    bool SaveSheet(std::string &problem);
    const std::string &SheetProblem() const { return sheetProblem_; }
    // Valida la hoja como pieza candidata.
    bool CheckSheet();
    const CandidateCheck &Check() const { return check_; }
    bool Checked() const { return sheet_ && checkSerial_ == sheetSerial_; } // hay una comprobación de la hoja abierta
    bool CheckCurrent() const { return Checked() && checkRevision_ == sheet_->Revision(); } // y es de su revisión actual

    // Convierte el dibujo abierto en una hoja nueva.
    bool SheetFromDrawing(std::string &problem);
    // Cada capa visible pasa a ser un fragmento.
    bool SheetFromLayers(std::string &problem);
    // Publicar pide una validación vigente.
    std::optional<PublishPlan> PlanSheetPublish(std::vector<std::string> &problems) const;
    // Publica la hoja validando el descriptor editado.
    PublishResult PublishSheet(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});
    // Prepara y publica las piezas que acepta una definición.
    std::optional<PublishPlan> PlanDefinitionPublish(std::string_view definition, const std::vector<SlotChange> &slots, std::vector<std::string> &problems) const;
    PublishResult PublishDefinition(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Edita una pieza publicada como hoja nueva.
    bool SheetFromPart(std::string_view part, std::string &problem);
    std::optional<PublishPlan> PlanPartEdit(std::string_view part, const PartChange &change, std::vector<std::string> &problems) const;
    PublishResult PublishPartEdit(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Borradores de rig del proyecto elegido.
    const std::vector<std::string> &RigDrafts() const { return rigDrafts_; }
    void RefreshRigs();
    bool CreateRig(std::string_view id, CharacterPoint canvas, CharacterPoint root, int directions, std::string_view projection, std::string &problem);
    bool EditRig(std::string_view id, std::string &problem); // abre su borrador o el rig publicado
    bool OpenRig(std::string_view id, std::string &problem);
    bool CloseRig(std::string &problem); // guarda antes, si falla sigue abierto
    RigDocument *Rig() { return rig_ ? &*rig_ : nullptr; }
    const RigDocument *Rig() const { return rig_ ? &*rig_ : nullptr; }
    std::uint64_t RigSerial() const { return rigSerial_; }
    bool RigDirty() const { return rig_ && rig_->Revision() != rigSaved_; }
    bool SaveRig(std::string &problem);
    const std::string &RigProblem() const { return rigProblem_; }
    // Valida el rig abierto en un catálogo candidato.
    bool CheckRig();
    const RigCheck &RigChecked() const { return rigCheck_; }
    bool RigCheckCurrent() const { return rig_ && rigCheckSerial_ == rigSerial_ && rigCheckRevision_ == rig_->Revision(); }
    std::optional<PublishPlan> PlanRigPublish(std::vector<std::string> &problems) const;
    PublishResult PublishRig(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Guarda, deriva y aplica plantillas de rig.
    std::optional<PublishPlan> PlanTemplatePublish(std::string_view templateId, std::vector<std::string> &problems,
                                                   const std::vector<CharacterSource2D> &sources = {}) const; // archivos de origen
    bool DeriveRig(std::string_view templateId, std::string_view id, std::string &problem); // un borrador nuevo con todo lo de la plantilla publicada
    std::optional<PublishPlan> PlanTemplateApply(std::string_view templateId, std::string_view definition, std::string_view rigId,
                                                 std::vector<std::string> &problems) const;
    // Publica un plan de plantilla o definición.
    PublishResult PublishTemplate(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Guarda y deriva plantillas de clip.
    std::optional<PublishPlan> PlanClipTemplatePublish(std::string_view action, std::string_view templateId, std::vector<std::string> &problems,
                                                       const std::vector<CharacterSource2D> &sources = {}) const;
    bool DeriveClip(std::string_view templateId, std::string_view action, std::string_view clipId, std::string &problem);
    // Varias plantillas de clip en una sola versión.
    std::optional<PublishPlan> PlanClipTemplatesPublish(const std::vector<ClipTemplateRequest> &requests, std::vector<std::string> &problems,
                                                        const std::vector<CharacterSource2D> &sources = {}) const;

    // Paquetes compartidos de la raíz y su publicación.
    const std::vector<SharedPackage> &Packages();
    const SharedPackage *Package(std::string_view catalogId); // nullptr si la raíz no lo tiene
    std::optional<PublishPlan> PlanTemplateCopy(std::string_view package, TemplateKind kind, std::string_view templateId, std::vector<std::string> &problems);
    std::optional<PublishPlan> PlanPartImport(std::string_view package, std::string_view alias, std::string_view part, std::vector<std::string> &problems);
    std::optional<PublishPlan> PlanImportUpdate(std::string_view package, std::vector<std::string> &problems); // a la versión más alta del paquete
    std::optional<PackagePlan> PlanPackage(std::string_view packageId, std::string_view owner, const std::vector<std::string> &parts,
                                           const std::vector<std::string> &rigTemplates, const std::vector<std::string> &clipTemplates,
                                           std::vector<std::string> &problems) const;
    PublishResult PublishPackage(const PackagePlan &plan);

    // Variantes de perspectiva como definiciones nuevas.
    std::vector<SlotChange> VariantSlots(std::string_view source, std::string_view rig, std::vector<std::string> &problems) const;
    std::optional<PublishPlan> PlanVariant(std::string_view source, std::string_view definition, std::string_view rig, std::vector<std::string> &problems) const;
    std::optional<PublishPlan> PlanDefinitionCreate(std::string_view definition, std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots,
                                                    std::vector<std::string> &problems) const;

    // Línea de tiempo y revisión visual.
    const CharacterClip2D *Clip(std::string_view id) const; // clip vigente del rig o del catálogo
    // Exporta la hoja de contacto comparando con lo publicado.
    std::optional<std::filesystem::path> ExportContactSheet(std::string_view definition, std::string_view action, CharacterView view, int scale, std::string &problem);

    // Apariencias guardadas del proyecto elegido.
    std::vector<std::string> SavedAppearances() const;
    std::string SaveAppearance(std::string_view name, const CharacterAppearance &validated, bool replace); // vacío si se guardó
    SavedAppearance OpenAppearance(std::string_view name) const;
    std::optional<MigrationProposal> ProposeMigration(const CharacterAppearance &saved, CharacterProblems &problems) const; // al catálogo abierto
    std::string AcceptMigration(const SavedAppearance &source, const CharacterAppearance &migrated); // vacío si se guardó la copia
  };
} // namespace AeCharacterLab
