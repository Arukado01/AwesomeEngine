#pragma once

#include "CharacterLab/Appearance.h"
#include "CharacterLab/Library.h"
#include "CharacterLab/Painter.h"
#include "CharacterLab/PartCard.h"
#include "CharacterLab/Review.h"
#include "CharacterLab/RigParts.h"
#include "CharacterLab/Workbench.h"

#include "Editor/EditorPanel.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"

#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace AeEditor {
  class EditorApp;
}

// Paneles de «Personajes», solo dibujan.
namespace AeCharacterLab {
  // Lo que comparten los paneles.
  class Lab {
  private:
    AeEditor::EditorApp &app_;
    std::shared_ptr<Workbench> bench_;
    Painter painter_;
    int frame_ = -1; // último frame de Dear ImGui en que se sincronizó
    std::uint64_t documentSerial_ = 0; // con otro dibujo olvida selección y flotante
    bool inWorkspace_ = false; // Personajes era el espacio de trabajo en el último frame
    int front_ = 0; // frames para traer delante los paneles

  public:
    Lab(AeEditor::EditorApp &app, std::shared_ptr<Workbench> bench) : app_(app), bench_(std::move(bench)) {}
    ~Lab(); // asienta el flotante antes de cerrar

    Lab(const Lab &) = delete;
    Lab &operator=(const Lab &) = delete;

    Workbench &Update(); // sincroniza una vez por frame
    Painter &Tools() { return painter_; }
    AeEditor::EditorApp &App() { return app_; }
    void Settle(); // asienta lo que flota antes de cambiar
  };

  // Proyecto, catálogo y dibujos.
  class CharactersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    bool creating_ = false; // el formulario «Nuevo dibujo» está abierto
    std::string newName_;
    int newWidth_ = 32;
    int newHeight_ = 32;
    std::string problem_; // por qué falló la última acción
    std::string exported_; // dónde quedó la última exportación

  public:
    explicit CharactersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Lienzo del dibujo abierto con sus herramientas.
  class CanvasPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // composición que se rehace si algo cambia
    std::optional<std::uint64_t> shownSerial_; // dibujo de la textura, vacío si ninguno
    std::uint64_t shownRevision_ = 0;
    std::uint64_t shownPainter_ = 0; // Painter::Serial de la textura
    int zoom_ = 0; // zoom 1–32, 0 ajusta al panel
    float panX_ = 0.f; // desplazamiento desde el centro del panel
    float panY_ = 0.f;
    bool grid_ = true; // cuadrícula de píxel a partir de zoom 8
    bool grid8_ = false; // rejilla cada 8 píxeles
    std::vector<std::pair<Point, Point>> outline_; // bordes de la selección, recalculados con el Serial del pintor
    std::uint64_t outlineSerial_ = ~std::uint64_t{0};
    std::optional<Point> hover_; // píxel bajo el puntero, para la barra de estado

    void Toolbar(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);
    void AxisField(AeEditor::PanelContext &context, DrawingDocument &document, bool horizontal); // eje del espejo, cada edición es un paso
    void Canvas(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);

  public:
    explicit CanvasPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Capas del dibujo abierto.
  class LayersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string name_; // texto del nombre de la capa activa mientras se edita
    bool nameActive_ = false; // el nombre tenía el foco
    bool opacityActive_ = false; // arrastre de opacidad en curso
    bool nameRejected_ = false; // el último nombre escrito no era válido
    std::string problem_; // por qué falló la última importación

  public:
    explicit LayersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Colores principal y secundario y las paletas del proyecto.
  class ColorsPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string palette_; // nombre de la paleta elegida
    int swatch_ = -1; // muestra para «Quitar», -1 ninguna
    std::string problem_;
    std::string exported_;

  public:
    explicit ColorsPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Mesa de importación completa.
  class ImportPanel final : public AeEditor::EditorPanel {
  private:
    // Estado de una celda por revisión.
    struct CellLook {
      bool visible = false; // tiene algún píxel con alfa
      bool labeled = false;
      std::optional<CellRegion> region; // ya recortada
    };

    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // la hoja, cambia al abrir otra
    std::optional<std::uint64_t> shownSerial_; // hoja de la textura (Workbench::SheetSerial)
    std::uint64_t lookRevision_ = 0;
    std::vector<CellLook> looks_;
    std::vector<std::uint8_t> selected_; // una marca por celda
    std::optional<std::size_t> anchor_; // ancla para elegir rango con Mayús
    float zoom_ = 0.f; // 0 ajusta al panel en el próximo frame
    float panX_ = 0.f; // desplazamiento desde el centro, en píxeles de pantalla
    float panY_ = 0.f;
    std::optional<Point> dragFrom_; // píxel de la hoja donde empezó un arrastre
    int dragButton_ = -1; // 0 selecciona, 1 crea celda
    std::optional<Point> hover_;
    int cutTab_ = 0; // 0 imagen entera, 1 cuadrícula, 2 a mano, 3 por transparencia
    GridSpec grid_; // la rejilla que se está ajustando antes de cortar
    Point pivotEdit_;
    bool splitVertical_ = true;
    int splitAt_ = 1;
    int numberFrom_ = 0;
    std::string variantEdit_;
    PartSpec partEdit_; // copia que se aplica al soltar
    std::string variantsText_;
    std::string channelsText_;
    SheetLayout layoutEdit_;
    std::vector<std::string> valuesText_; // nombres de campos mientras se escriben
    std::uint64_t editSerial_ = 0; // hoja de la que salen las copias de edición
    std::uint64_t partRevision_ = ~std::uint64_t{0};
    std::string problem_; // por qué falló la última acción
    std::string note_; // lo que pasó con la última acción, si conviene decirlo
    std::optional<PublishPlan> plan_; // la publicación preparada, a la espera de confirmarla
    std::uint64_t planSerial_ = 0; // hoja y revisión del plan
    std::uint64_t planRevision_ = 0;
    std::vector<std::string> publishProblems_; // por qué no se pudo preparar
    std::string publishMessage_; // cómo terminó la última publicación
    PublishResult publishResult_;
    std::uint64_t publishSerial_ = 0; // hoja de esos mensajes
    bool scrollToPublish_ = false; // lleva a la vista lo publicado

    std::vector<std::size_t> Selection() const;
    void Refresh(Workbench &bench, ImportSheet &sheet); // pone al día copias, selección y celdas
    void Sheets(AeEditor::PanelContext &context, Workbench &bench);
    void Cut(AeEditor::PanelContext &context, ImportSheet &sheet);
    void Pivot(AeEditor::PanelContext &context, ImportSheet &sheet);
    void Part(AeEditor::PanelContext &context, Workbench &bench, ImportSheet &sheet);
    void Labels(AeEditor::PanelContext &context, Workbench &bench, ImportSheet &sheet);
    void Layout(AeEditor::PanelContext &context, ImportSheet &sheet);
    void Validate(AeEditor::PanelContext &context, Workbench &bench);
    void Publishing(AeEditor::PanelContext &context, Workbench &bench); // resumen de lo que se publicará, confirmarlo y su resultado
    void View(AeEditor::PanelContext &context, ImportSheet &sheet);

  public:
    explicit ImportPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Vista previa de la pieza con el compositor.
  class PreviewPanel final : public AeEditor::EditorPanel {
  private:
    struct Actor {
      std::unique_ptr<CharacterSprite2D> sprite;
      std::string action;
      CharacterView view = CharacterView::S;
      AnimationGroup group = 0; // un grupo de reloj por actor
      float fps = 1.f;
    };

    std::shared_ptr<Lab> lab_;
    AnimationManager animations_;
    std::vector<Actor> actors_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // candidato de los actores, aunque falle la siguiente
    std::size_t page_ = 0;
    std::shared_ptr<const CharacterCatalog2D> checked_; // validación de la que salen los actores
    std::shared_ptr<const CharacterCatalog2D> alone_; // la pieza sola, con su página
    std::size_t alonePage_ = 0;
    std::shared_ptr<const CharacterCatalog2D> assembled_; // ensamblada con las demás, o vacía
    std::size_t assembledPage_ = 0;
    bool assemble_ = true; // «Con las otras piezas», sin ella se ve sola
    std::uint64_t sheetSerial_ = 0; // hoja de la textura y de los actores
    sf::Texture sheet_;
    std::map<std::size_t, sf::Texture> pages_; // páginas de las otras piezas
    std::string slot_; // slot de la pieza de la hoja
    std::string together_; // con qué se ensambla, o por qué no
    sf::RenderTexture target_;
    std::vector<std::string> variants_;
    std::string variant_;
    std::vector<std::string> channels_; // canales tintables de la pieza
    std::map<std::string, CharacterColor> colors_; // color por canal, blanco deja el arte igual
    std::vector<std::string> actions_;
    std::vector<CharacterView> views_;
    bool playing_ = true;
    bool allViews_ = false;
    bool sockets_ = true;
    int zoom_ = 0; // 0 ajusta al panel, 1 a 4 fijo
    std::string problem_;

    void Build(Workbench &bench); // actores nuevos con el último candidato válido
    void Apply(); // variante y colores de canal elegidos, en todos los actores

  public:
    explicit PreviewPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}
    ~PreviewPanel() override; // retira los actores antes que su reloj

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Publicación pendiente de confirmar.
  struct PendingPublish {
    std::optional<PublishPlan> plan;
    std::vector<std::string> problems; // por qué no se pudo preparar
    std::string message; // cómo terminó la última publicación
    PublishResult result;
  };
  // Confirmación común de esas publicaciones.
  void ConfirmPublish(AeEditor::PanelContext &context, Lab &lab, Workbench &bench, PendingPublish &pending, const std::string &probe);

  // Ensambla un personaje con dos actores.
  class AppearancePanel final : public AeEditor::EditorPanel {
  private:
    // Actor con apariencia y un sprite por vista.
    struct Actor {
      std::optional<AppearanceDraft> draft;
      std::vector<std::unique_ptr<CharacterSprite2D>> sprites; // uno por vista, con la apariencia aplicada
      AnimationGroup group = 0;
    };

    std::shared_ptr<Lab> lab_;
    AnimationManager animations_;
    std::filesystem::path root_; // la raíz de las páginas
    std::shared_ptr<const CharacterCatalog2D> catalog_; // catálogo actual de los actores
    std::string family_;
    std::string definition_;
    std::array<Actor, 2> actors_;
    int actor_ = 0; // el que se edita
    std::map<std::size_t, std::unique_ptr<sf::Texture>> pages_; // páginas leídas por índice
    sf::RenderTexture target_;
    std::string action_;
    CharacterView view_ = CharacterView::S;
    std::vector<CharacterView> views_; // columnas de vistas
    float fps_ = 1.f; // del clip, el paso avanza un cuadro
    bool playing_ = true;
    bool allViews_ = false;
    bool sockets_ = false;
    int zoom_ = 0; // 0 ajusta al panel, 1 a 4 fijo
    int inspectFeet_[2] = {200, 150}; // pies en el inspector
    std::vector<std::string> problems_; // del último «Aplicar» fallido
    std::string note_; // qué pasó con los actores
    std::vector<CoverageRow> coverage_; // la última «Validar la cobertura», del actor coverageActor_
    std::vector<std::string> coverageProblems_;
    int coverageActor_ = -1; // -1 sin cobertura a la vista
    // Piezas marcadas y reservas por slot hasta publicar.
    std::map<std::string, std::set<std::string>> accepts_;
    std::map<std::string, std::string> fallbacks_;
    std::set<std::string> optional_; // slots obligatorios que pasarán a opcionales
    std::optional<PublishPlan> plan_;
    std::vector<std::string> publishProblems_; // por qué no se pudo preparar
    std::string publishMessage_; // cómo terminó la última publicación
    PublishResult publishResult_;
    bool scrollToPublish_ = false; // lleva a la vista lo nuevo
    // Estado de guardar y abrir apariencias.
    std::string saveName_;
    bool confirmReplace_ = false; // nombre ya guardado, pide sustituir
    std::string saveMessage_;
    std::string saveProblem_;
    std::vector<std::string> saved_; // los nombres guardados del proyecto
    bool savedStale_ = true; // se releen al cambiar algo
    std::optional<SavedAppearance> opened_;
    std::optional<CharacterAppearance> openedValid_; // la abierta, validada si es de esta versión
    std::vector<std::string> openedProblems_; // por qué no valida con el catálogo actual
    std::optional<MigrationProposal> proposal_;
    std::vector<std::string> migrationProblems_;
    std::string migrationMessage_;
    bool scrollToMigration_ = false; // lleva a la vista la migración
    // Variante de perspectiva con otro rig.
    std::string variantId_;
    std::string variantRig_;
    PendingPublish variant_;
    std::vector<std::string> variantLines_; // resumen de la definición nueva

    // Adopta otra versión conservando lo que valide.
    void Adopt(const std::filesystem::path &root, const std::shared_ptr<const CharacterCatalog2D> &catalog);
    void Start(); // actores nuevos con sus reservas
    void Rebuild(); // rehace los sprites y reinicia el reloj
    void Equip(Actor &actor); // aplica la apariencia sin tocar el reloj
    void ResetAccepts(); // lo marcado vuelve a lo que admite la definición
    const sf::Texture *Page(std::size_t index); // la lee de Content/Textures/ la primera vez
    void Choose(const std::string &definition); // otra definición con actores nuevos
    void Open(Workbench &bench, const std::string &name); // lee y valida una guardada
    void Definitions(AeEditor::PanelContext &context, Workbench &bench);
    void Slots(AeEditor::PanelContext &context, Actor &actor);
    void Coverages(AeEditor::PanelContext &context, Actor &actor);
    void Accept(AeEditor::PanelContext &context, Workbench &bench);
    void Saved(AeEditor::PanelContext &context, Workbench &bench, Actor &actor);
    void Stage(AeEditor::PanelContext &context);

  public:
    explicit AppearancePanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}
    ~AppearancePanel() override; // retira los actores antes que su reloj

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Ficha de una pieza publicada y su edición.
  class PartPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // catálogo de la ficha
    std::string part_; // la pieza elegida
    std::optional<PartCard> card_;
    std::string rig_; // rig y variante de la cobertura
    std::string variant_;
    std::vector<CoverageRow> coverage_;
    PartChange change_; // lo pendiente de publicar
    std::string newVariant_;
    std::string newChannel_;
    std::optional<PublishPlan> plan_;
    std::vector<std::string> problems_; // por qué no se pudo preparar o añadir
    std::string message_; // cómo terminó la última publicación
    PublishResult result_;
    std::string sheetProblem_; // por qué su arte no pudo ir a la mesa
    bool scrollToPlan_ = false; // lleva a la vista lo nuevo
    // Pose y socket de unión de la pieza sobre el rig.
    std::string poseAction_;
    CharacterView poseView_ = CharacterView::S;
    std::string poseFill_; // dibujo para todos los cuadros
    std::string unionSocket_;

    void Choose(Workbench &bench, const std::string &part); // lee ficha y cobertura
    void Refresh(); // la cobertura con el rig y la variante elegidos
    // Uniones y dibujos de un fragmento sobre el rig.
    void OnRig(AeEditor::PanelContext &context, const FragmentCard &fragment, const CharacterRig2D &rig, const CharacterPart2D &art);

  public:
    explicit PartPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Panel Rig para editar, validar y publicar rigs.
  class RigPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // catálogo con clips y rigs publicados
    std::uint64_t shownSerial_ = ~std::uint64_t{0}; // rig de las elecciones
    // El formulario «Nuevo rig».
    bool creating_ = false;
    std::string newId_;
    int newCanvas_[2] = {64, 64};
    int newFeet_[2] = {32, 63};
    int newDirections_ = 4;
    int newProjection_ = 2; // índice de proyección
    // Lo elegido en el rig abierto.
    std::string socket_; // el socket elegido en el árbol o en el escenario
    std::string action_;
    CharacterView view_ = CharacterView::E;
    int frame_ = 0;
    bool children_ = true; // arrastra también a los hijos
    bool onion_ = true; // el cuadro anterior, en tenue
    bool playing_ = false;
    int zoom_ = 0; // 0 ajusta al panel
    std::optional<std::string> dragging_; // socket arrastrado en un solo paso
    std::string stageProblem_; // por qué el último arrastre se paró
    std::string newSocket_;
    std::string rename_;
    std::string newLayer_;
    std::string newAction_;
    std::string newClip_;
    std::string jointChild_;
    std::string problem_; // por qué falló la última acción de los controles
    std::optional<PublishPlan> plan_;
    std::vector<std::string> publishProblems_;
    std::string publishMessage_;
    PublishResult publishResult_;
    bool scrollToPlan_ = false;
    // Uniones abiertas y vista de piezas sobre el rig.
    std::vector<OpenUnion> unions_;
    std::uint64_t unionsRevision_ = ~std::uint64_t{0}; // revisión del rig y catálogo de unions_
    std::shared_ptr<const CharacterCatalog2D> unionsCatalog_;
    bool pieces_ = false; // «Ver piezas»
    std::string piecesDefinition_; // definición que se ve
    std::vector<std::string> piecesUsers_; // definiciones que lo usan
    AnimationManager animations_;
    std::unique_ptr<CharacterSprite2D> actor_; // con una pieza en cada slot que tiene alguna
    std::shared_ptr<const CharacterCatalog2D> actorCatalog_; // candidato del actor
    std::string actorDefinition_;
    std::string actorAction_; // lo que enseña el actor ahora
    CharacterView actorView_ = CharacterView::S;
    int actorFrame_ = -1;
    std::map<std::size_t, std::unique_ptr<sf::Texture>> pages_; // páginas del candidato leídas
    sf::RenderTexture target_;
    // Estado de las plantillas de rig.
    using Pending = PendingPublish;
    std::string templateId_; // el ID de «Guardar como plantilla»
    Pending template_;
    std::uint64_t templateRevision_ = 0; // revisión del rig con la que se preparó template_.plan
    std::string libraryTemplate_; // la plantilla elegida en la biblioteca de esqueletos
    std::string libraryRig_; // el ID del rig que derivará de ella
    std::string libraryDefinition_; // la definición a la que se aplica
    std::string libraryProblem_; // por qué no se pudo derivar
    Pending apply_;
    // Estado de la línea de tiempo.
    struct CopiedPose {
      std::string action;
      CharacterView view = CharacterView::S;
      int frame = 0;
    };
    ClipPlayer player_; // el mismo animador que usa un actor del juego
    int playerFrame_ = -1; // cuadro del reproductor para resincronizar
    std::vector<std::string> emitted_; // las últimas marcas que emitió la reproducción
    std::optional<CopiedPose> copied_;
    bool freshClip_ = false; // acción nueva con clip propio
    int freshFrames_ = 4;
    float freshFps_ = 8.f;
    std::string newMark_;
    int supportRange_[2] = {1, 1}; // del cuadro al cuadro, contando desde 1
    float boneMargin_ = 1.f;
    std::string reviewDefinition_; // definición de la hoja de contacto
    int reviewScale_ = 4;
    std::string reviewFile_; // la última hoja exportada
    // Estado de las plantillas de clip.
    std::string clipTemplateId_;
    Pending clipTemplate_;
    std::uint64_t clipTemplateRevision_ = 0; // revisión y acción del plan
    std::string clipTemplateAction_;
    std::string deriveTemplate_; // la plantilla de clip elegida para derivar

    void Reset(const RigDocument *document); // otro rig reinicia las elecciones
    void Library(AeEditor::PanelContext &context, Workbench &bench); // plantillas del catálogo
    void TemplateSave(AeEditor::PanelContext &context, Workbench &bench, const RigDocument &document); // el rig abierto, como plantilla
    void Confirm(AeEditor::PanelContext &context, Workbench &bench, Pending &pending, const std::string &probe); // confirmar o cancelar, y el resultado
    const std::vector<OpenUnion> &Unions(Workbench &bench, const RigDocument &document); // las del borrador con el catálogo del proyecto
    bool Pieces(Workbench &bench, const RigDraft &rig); // compone el actor, false si no hay nada
    void DropActor();
    void Header(AeEditor::PanelContext &context, Workbench &bench);
    void Skeleton(AeEditor::PanelContext &context, RigDocument &document);
    void Layers(AeEditor::PanelContext &context, RigDocument &document);
    void Actions(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document);
    void Timeline(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document); // clip, movimiento y revisión de la acción
    void Joints(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document);
    void Publishing(AeEditor::PanelContext &context, Workbench &bench);
    void Stage(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document);

  public:
    explicit RigPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}
    ~RigPanel() override; // retira el actor antes que su reloj

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Panel Biblioteca de recursos del proyecto y la raíz.
  class LibraryPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // catálogo del proyecto
    std::string project_; // el proyecto de lo elegido y lo marcado
    std::vector<LibraryItem> items_;
    bool stale_ = true; // la lista hay que volver a hacerla
    int kind_ = -1; // tipo del filtro, -1 todos
    std::string search_;
    std::optional<LibraryItem> chosen_;
    std::optional<Palette> palette_; // la paleta elegida, leída al elegirla
    std::unique_ptr<sf::Texture> page_; // la página del dibujo de la pieza elegida
    std::string pageKey_; // su clave en Content/Textures/
    std::string alias_; // el alias con el que se importa la pieza elegida
    PendingPublish insert_; // copiar una plantilla, importar una pieza o actualizar una importación
    std::string insertLine_; // qué va a pasar, para el resumen
    std::string problem_; // por qué no se copió la paleta
    std::string note_; // lo que pasó con la última paleta copiada
    // Estado de publicar un paquete.
    std::set<std::string> packParts_;
    std::set<std::string> packRigs_;
    std::set<std::string> packClips_;
    std::string packageId_;
    std::string packageOwner_;
    std::optional<PackagePlan> package_;
    std::vector<std::string> packageProblems_;
    std::string packageMessage_;
    bool packageOk_ = false;

    void Refresh(Workbench &bench); // rehace la lista
    void Choose(Workbench &bench, const LibraryItem &item);
    void Detail(AeEditor::PanelContext &context, Workbench &bench, const LibraryItem &item); // qué es, su vista previa y cómo se inserta
    void PreviewPart(AeEditor::PanelContext &context, Workbench &bench, const CharacterCatalog2D &source, const CharacterPart2D &art);
    void PackageMark(AeEditor::PanelContext &context, std::set<std::string> &marked, const std::string &id); // la casilla «Al paquete»
    void Package(AeEditor::PanelContext &context, Workbench &bench); // publicar un paquete con lo marcado

  public:
    explicit LibraryPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Atajos de teclado del Lienzo y Capas.
  void HistoryShortcuts(DrawingDocument &document, Painter &painter);
  void EditShortcuts(DrawingDocument &document, Painter &painter);
} // namespace AeCharacterLab
