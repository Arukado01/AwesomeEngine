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

// La sesión de CharacterLab sin interfaz (R34), compartida por los paneles de «Personajes»: raíz, proyecto, catálogo y dibujo.
namespace AeCharacterLab {
  // Un proyecto de la raíz que declara catálogo de personajes en su descriptor.
  struct ProjectEntry {
    std::string id; // ID del juego
    AeProject::CharacterCatalogRef catalog;
  };

  // El catálogo del proyecto elegido, abierto y validado entero por el Character System, o por qué no se pudo.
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
    std::filesystem::path root_; // vacía: no hay raíz abierta
    int viewRevision_ = -1; // la lectura de descriptores que ya se aplicó
    std::vector<ProjectEntry> projects_;
    std::string selected_; // ID del proyecto elegido; vacío si ninguno
    CatalogStatus catalog_;
    AeProject::CharacterCatalogRef loadedRef_; // la referencia con la que se abrió (o se intentó abrir) catalog_
    std::vector<std::string> drawings_;
    std::optional<DrawingDocument> document_;
    std::uint64_t serial_ = 0; // sube cada vez que se abre, se crea o se cierra un dibujo
    std::string drawingName_;
    std::uint64_t savedRevision_ = 0; // revisión del documento que está en el disco
    std::uint64_t seenRevision_ = 0; // última revisión observada por Tick
    double changedAt_ = 0.0; // cuándo vio Tick esa revisión, en el reloj de quien llama
    std::string saveProblem_; // último fallo al guardar; vacío si el último guardado salió bien
    // Un autoguardado escrito fuera del frame (H-56): qué dibujo y qué revisión llevaba, y por qué falló, si falló.
    struct Written {
      std::uint64_t serial = 0;
      std::uint64_t revision = 0;
      std::string problem;
      std::unique_ptr<LayerPngCache> pngs; // vuelve con lo que codificó
    };
    std::unique_ptr<LayerPngCache> pngs_ = std::make_unique<LayerPngCache>(); // PNG de las capas del dibujo abierto; vacío mientras escribe
    std::future<Written> writing_; // el autoguardado en marcha, si lo hay
    std::vector<Palette> palettes_; // las del proyecto elegido; sin ninguna guardada, la básica
    std::vector<std::string> imports_; // hojas de la mesa del proyecto elegido
    std::optional<ImportSheet> sheet_; // la hoja abierta en la mesa
    std::string sheetName_;
    std::uint64_t sheetSerial_ = 0; // sube cada vez que se abre, se crea o se cierra una hoja
    std::uint64_t sheetSaved_ = 0; // revisión de la hoja que está en el disco
    std::uint64_t sheetSeen_ = 0; // última revisión observada por Tick
    double sheetChangedAt_ = 0.0;
    std::string sheetProblem_; // último fallo al guardar la hoja
    CandidateCheck check_; // la última comprobación del candidato
    std::uint64_t checkSerial_ = 0; // hoja (SheetSerial) y revisión que comprobó; 0: ninguna
    std::uint64_t checkRevision_ = 0;
    // El rig en edición (5D.2): su borrador en .ae-characterlab/<ID>/rigs/, su autoguardado y su última comprobación.
    std::vector<std::string> rigDrafts_;
    std::optional<RigDocument> rig_;
    std::uint64_t rigSerial_ = 0; // sube cada vez que se abre, se crea o se cierra un rig
    std::uint64_t rigSaved_ = 0; // revisión del rig que está en el disco
    std::uint64_t rigSeen_ = 0; // última revisión observada por Tick
    double rigChangedAt_ = 0.0;
    std::string rigProblem_; // último fallo al guardar el rig
    RigCheck rigCheck_;
    std::vector<SharedPackage> packages_; // los paquetes compartidos de la raíz, leídos la última vez que se pidieron
    std::shared_ptr<const CharacterCatalog2D> packagesFor_; // el catálogo con el que se leyeron: otro, o publicar un paquete, los vuelve a leer
    bool packagesRead_ = false;
    std::uint64_t rigCheckSerial_ = 0; // rig (RigSerial) y revisión que comprobó; 0: ninguna
    std::uint64_t rigCheckRevision_ = 0;

    void Say(bool error, const std::string &text) const;
    bool Place(std::string name, DrawingDocument document, std::string &problem); // guarda un dibujo nuevo y lo abre
    std::string FreeName(const std::vector<std::string> &taken, std::string base) const; // «base», «base-2», «base-3»...
    void LoadCatalog(const ProjectEntry &entry); // lo abre con el Character System y anota el resultado
    bool Persist(); // guarda si hay cambios; false si falló, con la causa en saveProblem_
    bool Collect(Written written); // anota lo que escribió un autoguardado; false si falló
    void Drop(); // olvida el dibujo abierto, sin guardar
    bool PersistSheet(); // lo mismo con la hoja de la mesa; la causa queda en sheetProblem_
    void DropSheet(); // olvida la hoja abierta y su comprobación, sin guardar
    bool PersistRig(); // lo mismo con el rig en edición; la causa queda en rigProblem_
    void DropRig(); // olvida el rig abierto y su comprobación, sin guardar
    bool PlaceRig(RigDocument document, std::string &problem); // guarda un rig recién hecho y lo abre
    PartSpec ProposedPart(const std::string &name) const; // pieza de partida con el primer rig del catálogo y su definición
    // Abre una hoja nueva con estos bytes de PNG y su imagen, con un nombre libre a partir de base; source es solo para mostrar.
    bool AddSheet(const std::string &base, std::string source, const std::string &bytes, Bitmap image, std::string &problem);

  public:
    explicit Workbench(Report report = nullptr);
    ~Workbench(); // guarda el dibujo abierto

    Workbench(const Workbench &) = delete;
    Workbench &operator=(const Workbench &) = delete;

    // Cada frame, con la raíz del editor y sus descriptores. Otra raíz guarda y cierra el dibujo y olvida el proyecto.
    void Sync(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games, int revision);
    const std::filesystem::path &Root() const { return root_; }
    const std::vector<ProjectEntry> &Projects() const { return projects_; }
    const ProjectEntry *Selected() const;
    // Guarda y cierra el dibujo del proyecto anterior, abre el catálogo del nuevo y lista sus dibujos.
    bool Select(std::string_view project);
    const CatalogStatus &Catalog() const { return catalog_; }
    const std::vector<std::string> &Drawings() const { return drawings_; }
    void RefreshDrawings();
    std::filesystem::path Folder() const; // la de los dibujos del proyecto elegido; vacía sin proyecto

    bool Create(std::string_view name, int width, int height, std::string &problem); // lo crea, lo guarda y lo abre
    bool Open(std::string_view name, std::string &problem);
    bool Close(std::string &problem); // guarda antes; si no puede, el dibujo sigue abierto
    DrawingDocument *Document() { return document_ ? &*document_ : nullptr; }
    const DrawingDocument *Document() const { return document_ ? &*document_ : nullptr; }
    std::uint64_t DocumentSerial() const { return serial_; } // otro dibujo puede ocupar la misma dirección que el anterior
    const std::string &DrawingName() const { return drawingName_; }
    std::filesystem::path DrawingPath() const; // vacía sin dibujo abierto
    bool Dirty() const { return document_ && document_->Revision() != savedRevision_; }
    bool Save(std::string &problem); // ahora mismo, si hay cambios
    // Autoguardado: con cambios y AUTOSAVE_DELAY segundos sin tocarlos, una instantánea se escribe en otro hilo y el siguiente Tick lo anota.
    void Tick(double now);
    void Settle(); // espera al autoguardado en marcha y lo anota; guardar, cerrar y cambiar de dibujo o de raíz lo hacen antes
    bool Saving() const { return writing_.valid(); } // hay un autoguardado en marcha
    const std::string &SaveProblem() const { return saveProblem_; }

    // Paletas del proyecto elegido, en .ae-characterlab/<ID>/palettes/; los dibujos del proyecto las comparten.
    const std::vector<Palette> &Palettes() const { return palettes_; }
    void RefreshPalettes();
    bool StorePalette(const Palette &palette, std::string &problem); // crea o sustituye <nombre>.json
    std::string NewPaletteName(std::string_view base) const; // un nombre libre a partir de base
    bool ImportPalette(const std::filesystem::path &file, std::string &problem); // .gpl, .hex o una paleta de CharacterLab
    std::optional<std::filesystem::path> ExportPalette(const Palette &palette, std::string &problem); // <nombre>.gpl y .hex en exports/

    // Imágenes PNG (04 §9.1): las hojas de sprites llegan por la mesa de importación (5B.3).
    bool CreateFromImage(const std::filesystem::path &file, std::string &problem); // dibujo nuevo con el tamaño y el nombre de la imagen
    bool ImportLayer(const std::filesystem::path &file, std::string &problem); // capa nueva en el dibujo abierto, recortada al lienzo
    std::optional<std::filesystem::path> ExportImage(bool activeLayer, std::string &problem); // compuesto o capa activa, en exports/

    // Mesa de importación (04 §6.1, 5B.3): hojas del proyecto en .ae-characterlab/<ID>/imports/, cada una con su PNG intacto al lado.
    const std::vector<std::string> &Imports() const { return imports_; }
    void RefreshImports();
    bool CreateImport(const std::filesystem::path &file, std::string &problem); // copia el PNG, propone la pieza y abre la hoja entera
    bool OpenImport(std::string_view name, std::string &problem);
    bool CloseImport(std::string &problem); // guarda antes; si no puede, la hoja sigue abierta
    ImportSheet *Sheet() { return sheet_ ? &*sheet_ : nullptr; }
    const ImportSheet *Sheet() const { return sheet_ ? &*sheet_ : nullptr; }
    const std::string &SheetName() const { return sheetName_; }
    std::uint64_t SheetSerial() const { return sheetSerial_; }
    bool SheetDirty() const { return sheet_ && sheet_->Revision() != sheetSaved_; }
    bool SaveSheet(std::string &problem);
    const std::string &SheetProblem() const { return sheetProblem_; }
    // Valida la hoja como pieza de un catálogo candidato, fuera de Content/, con el Character System; false si no valida.
    bool CheckSheet();
    const CandidateCheck &Check() const { return check_; }
    bool Checked() const { return sheet_ && checkSerial_ == sheetSerial_; } // hay una comprobación de la hoja abierta
    bool CheckCurrent() const { return Checked() && checkRevision_ == sheet_->Revision(); } // y es de su revisión actual

    // Pieza desde el lienzo (04 §9.1, 5B.4): el dibujo abierto, con sus capas visibles compuestas, como una hoja nueva de la mesa.
    bool SheetFromDrawing(std::string &problem);
    // Pieza por capas (04 §9.1 y FAB-03, 5B.5): cada capa visible con arte es una celda y un fragmento, en el orden del dibujo y con
    // su opacidad aplicada. Una capa que se llama como una capa del rig va a esa capa; las demás, a la que propone la pieza.
    bool SheetFromLayers(std::string &problem);
    // Publicar (04 §6.3, 5B.4): pide una validación vigente de la hoja; el plan dice qué versión nace y qué archivos lleva.
    std::optional<PublishPlan> PlanSheetPublish(std::vector<std::string> &problems) const;
    // generator es el catálogo de ae-project, con el que se valida el descriptor editado. Escribe en Content/ y en el descriptor.
    PublishResult PublishSheet(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});
    // Aceptar piezas en una definición (5C.1): prepara y publica su versión nueva con el mismo protocolo que una hoja.
    std::optional<PublishPlan> PlanDefinitionPublish(std::string_view definition, const std::vector<SlotChange> &slots, std::vector<std::string> &problems) const;
    PublishResult PublishDefinition(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Ficha de pieza (5C.3): su arte publicado, como hoja nueva de la mesa que al publicarse la sustituye, y sus metadatos como versión nueva.
    bool SheetFromPart(std::string_view part, std::string &problem);
    std::optional<PublishPlan> PlanPartEdit(std::string_view part, const PartChange &change, std::vector<std::string> &problems) const;
    PublishResult PublishPartEdit(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Rigs en edición del proyecto elegido (5D.2): un borrador por rigId en .ae-characterlab/<ID>/rigs/, fuera de Content/.
    const std::vector<std::string> &RigDrafts() const { return rigDrafts_; }
    void RefreshRigs();
    bool CreateRig(std::string_view id, CharacterPoint canvas, CharacterPoint root, int directions, std::string_view projection, std::string &problem);
    bool EditRig(std::string_view id, std::string &problem); // abre su borrador o, si no hay, uno con el rig publicado tal cual
    bool OpenRig(std::string_view id, std::string &problem);
    bool CloseRig(std::string &problem); // guarda antes; si no puede, el rig sigue abierto
    RigDocument *Rig() { return rig_ ? &*rig_ : nullptr; }
    const RigDocument *Rig() const { return rig_ ? &*rig_ : nullptr; }
    std::uint64_t RigSerial() const { return rigSerial_; }
    bool RigDirty() const { return rig_ && rig_->Revision() != rigSaved_; }
    bool SaveRig(std::string &problem);
    const std::string &RigProblem() const { return rigProblem_; }
    // Valida el rig abierto en un catálogo candidato con el Character System; false si no valida.
    bool CheckRig();
    const RigCheck &RigChecked() const { return rigCheck_; }
    bool RigCheckCurrent() const { return rig_ && rigCheckSerial_ == rigSerial_ && rigCheckRevision_ == rig_->Revision(); }
    std::optional<PublishPlan> PlanRigPublish(std::vector<std::string> &problems) const;
    PublishResult PublishRig(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Plantillas de rig (5D.4, 04 §12.2): guardar el rig abierto como plantilla, derivar de una un rig nuevo y aplicarla a una definición.
    std::optional<PublishPlan> PlanTemplatePublish(std::string_view templateId, std::vector<std::string> &problems,
                                                   const std::vector<CharacterSource2D> &sources = {}) const; // sources: los archivos de los que salió (R37)
    bool DeriveRig(std::string_view templateId, std::string_view id, std::string &problem); // un borrador nuevo con todo lo de la plantilla publicada
    std::optional<PublishPlan> PlanTemplateApply(std::string_view templateId, std::string_view definition, std::string_view rigId,
                                                 std::vector<std::string> &problems) const;
    // Publica un plan de plantilla: guardar una de rig, aplicarla, guardar una de clip, lo que llega de un paquete compartido (5E.3) o una
    // definición nueva (5E.4).
    PublishResult PublishTemplate(const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook = {});

    // Plantillas de clip (5E.3, 04 §13.2): la acción del rig abierto, guardada como plantilla del catálogo, y una plantilla del catálogo
    // derivada en el rig abierto como una acción nueva con su clip, que la cita.
    std::optional<PublishPlan> PlanClipTemplatePublish(std::string_view action, std::string_view templateId, std::vector<std::string> &problems,
                                                       const std::vector<CharacterSource2D> &sources = {}) const;
    bool DeriveClip(std::string_view templateId, std::string_view action, std::string_view clipId, std::string &problem);
    // Varias acciones del rig abierto, cada una como plantilla de clip, en una sola versión (5E.5): la biblioteca de clips de un personaje.
    std::optional<PublishPlan> PlanClipTemplatesPublish(const std::vector<ClipTemplateRequest> &requests, std::vector<std::string> &problems,
                                                        const std::vector<CharacterSource2D> &sources = {}) const;

    // Biblioteca de recursos (5E.3, 04 §14.2): los paquetes compartidos de la raíz, lo que se trae de ellos y publicar uno con lo del proyecto.
    const std::vector<SharedPackage> &Packages();
    const SharedPackage *Package(std::string_view catalogId); // nullptr si la raíz no lo tiene
    std::optional<PublishPlan> PlanTemplateCopy(std::string_view package, TemplateKind kind, std::string_view templateId, std::vector<std::string> &problems);
    std::optional<PublishPlan> PlanPartImport(std::string_view package, std::string_view alias, std::string_view part, std::vector<std::string> &problems);
    std::optional<PublishPlan> PlanImportUpdate(std::string_view package, std::vector<std::string> &problems); // a la versión más alta del paquete
    std::optional<PackagePlan> PlanPackage(std::string_view packageId, std::string_view owner, const std::vector<std::string> &parts,
                                           const std::vector<std::string> &rigTemplates, const std::vector<std::string> &clipTemplates,
                                           std::vector<std::string> &problems) const;
    PublishResult PublishPackage(const PackagePlan &plan);

    // Perfiles de perspectiva (5E.4, 04 §11): otra variante de una familia es otra definición, con el rig de su proyección. VariantSlots dice
    // qué admitiría cada slot de source con ese rig: las piezas de su familia dibujadas para esa proyección, con la primera de reserva en
    // los obligatorios. PlanVariant la publica con esos slots; PlanDefinitionCreate, con los que se le den. Se publica con PublishTemplate.
    std::vector<SlotChange> VariantSlots(std::string_view source, std::string_view rig, std::vector<std::string> &problems) const;
    std::optional<PublishPlan> PlanVariant(std::string_view source, std::string_view definition, std::string_view rig, std::vector<std::string> &problems) const;
    std::optional<PublishPlan> PlanDefinitionCreate(std::string_view definition, std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots,
                                                    std::vector<std::string> &problems) const;

    // Línea de tiempo y revisión visual (5E.2, 04 §13.1 y §18).
    const CharacterClip2D *Clip(std::string_view id) const; // el clip vigente: el que edita el rig abierto o, si no lo ha tocado, el del catálogo
    // La hoja de contacto de una acción en una vista, en exports/review/. Sale del candidato de la última validación si es del rig tal como
    // está y, si no, del catálogo publicado. Cuando los dos tienen la acción, la publicada va arriba y la nueva debajo, para compararlas.
    std::optional<std::filesystem::path> ExportContactSheet(std::string_view definition, std::string_view action, CharacterView view, int scale, std::string &problem);

    // Apariencias guardadas del proyecto elegido (5C.2, R38), en slots de SaveManager de Content/Slots/; lo hecho se dice en la Consola.
    std::vector<std::string> SavedAppearances() const;
    std::string SaveAppearance(std::string_view name, const CharacterAppearance &validated, bool replace); // vacío si se guardó
    SavedAppearance OpenAppearance(std::string_view name) const;
    std::optional<MigrationProposal> ProposeMigration(const CharacterAppearance &saved, CharacterProblems &problems) const; // al catálogo abierto
    std::string AcceptMigration(const SavedAppearance &source, const CharacterAppearance &migrated); // vacío si se guardó la copia
  };
} // namespace AeCharacterLab
