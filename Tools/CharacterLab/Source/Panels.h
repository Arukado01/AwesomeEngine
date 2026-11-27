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

// Paneles del espacio de trabajo «Personajes». Solo dibujan: la lógica vive en Workbench, DrawingDocument y Painter.
namespace AeCharacterLab {
  // Lo que comparten los paneles: la sesión con la raíz, las herramientas de dibujo y el editor que los aloja.
  class Lab {
  private:
    AeEditor::EditorApp &app_;
    std::shared_ptr<Workbench> bench_;
    Painter painter_;
    int frame_ = -1; // último frame de Dear ImGui en que se sincronizó
    std::uint64_t documentSerial_ = 0; // dibujo que conoce el pintor: con otro, olvida selección y flotante
    bool inWorkspace_ = false; // Personajes era el espacio de trabajo en el último frame
    int front_ = 0; // frames en que aún se traen delante Personajes, Lienzo y Capas al entrar en el espacio

  public:
    Lab(AeEditor::EditorApp &app, std::shared_ptr<Workbench> bench) : app_(app), bench_(std::move(bench)) {}
    ~Lab(); // asienta el flotante antes de que la sesión guarde el dibujo al cerrar el editor

    Lab(const Lab &) = delete;
    Lab &operator=(const Lab &) = delete;

    Workbench &Update(); // sincroniza con la raíz abierta y corre el autoguardado, solo la primera vez en cada frame
    Painter &Tools() { return painter_; }
    AeEditor::EditorApp &App() { return app_; }
    void Settle(); // asienta lo que flote en el dibujo abierto: antes de cambiar de dibujo, de proyecto o de capa
  };

  // Elegir proyecto, ver su catálogo y crear, abrir, cerrar y exportar sus dibujos.
  class CharactersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    bool creating_ = false; // el formulario «Nuevo dibujo» está abierto
    std::string newName_;
    int newWidth_ = 32;
    int newHeight_ = 32;
    std::string problem_; // por qué falló la última acción; vacío si fue bien
    std::string exported_; // dónde quedó la última exportación

  public:
    explicit CharactersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // El dibujo abierto con sus herramientas: zoom y desplazamiento enteros, rejillas, espejo, selección y transformaciones.
  class CanvasPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // la composición con el flotante y la vista previa; se rehace solo si algo cambia
    std::optional<std::uint64_t> shownSerial_; // dibujo de la textura (Workbench::DocumentSerial); vacío si ninguno
    std::uint64_t shownRevision_ = 0;
    std::uint64_t shownPainter_ = 0; // Painter::Serial de la textura
    int zoom_ = 0; // múltiplo entero 1–32; 0: ajustar al panel en el próximo frame
    float panX_ = 0.f; // desplazamiento del lienzo desde el centro del panel, en píxeles de pantalla
    float panY_ = 0.f;
    bool grid_ = true; // cuadrícula de píxel a partir de zoom 8
    bool grid8_ = false; // rejilla cada 8 píxeles
    std::vector<std::pair<Point, Point>> outline_; // bordes de la selección, recalculados con el Serial del pintor
    std::uint64_t outlineSerial_ = ~std::uint64_t{0};
    std::optional<Point> hover_; // píxel bajo el puntero, para la barra de estado

    void Toolbar(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);
    void AxisField(AeEditor::PanelContext &context, DrawingDocument &document, bool horizontal); // eje del espejo: cada edición es un paso
    void Canvas(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);

  public:
    explicit CanvasPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Las capas del dibujo abierto: orden, visibilidad, bloqueo, opacidad, nombre e imágenes importadas.
  class LayersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string name_; // texto del nombre de la capa activa mientras se edita
    bool nameActive_ = false; // el campo del nombre tenía el foco en el último frame
    bool opacityActive_ = false; // se está arrastrando la opacidad: es una sola transacción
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
    int swatch_ = -1; // muestra elegida para «Quitar»; -1 ninguna
    std::string problem_;
    std::string exported_;

  public:
    explicit ColorsPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // La mesa de importación (04 §6.1, 5B.3): hojas del proyecto, corte, pivotes, la pieza, sus etiquetas, la distribución y la validación.
  class ImportPanel final : public AeEditor::EditorPanel {
  private:
    // Estado de una celda para dibujarla, recalculado con cada revisión de la hoja.
    struct CellLook {
      bool visible = false; // tiene algún píxel con alfa
      bool labeled = false;
      std::optional<CellRegion> region; // ya recortada
    };

    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // la hoja; solo cambia al abrir otra
    std::optional<std::uint64_t> shownSerial_; // hoja de la textura (Workbench::SheetSerial)
    std::uint64_t lookRevision_ = 0;
    std::vector<CellLook> looks_;
    std::vector<std::uint8_t> selected_; // una marca por celda
    std::optional<std::size_t> anchor_; // la última celda elegida con un clic, para elegir un rango con Mayús
    float zoom_ = 0.f; // 0: ajustar al panel en el próximo frame
    float panX_ = 0.f; // desplazamiento desde el centro, en píxeles de pantalla
    float panY_ = 0.f;
    std::optional<Point> dragFrom_; // píxel de la hoja donde empezó un arrastre
    int dragButton_ = -1; // 0: rectángulo de selección; 1: celda nueva a mano
    std::optional<Point> hover_;
    int cutTab_ = 0; // 0 imagen entera, 1 cuadrícula, 2 a mano, 3 por transparencia
    GridSpec grid_; // la rejilla que se está ajustando antes de cortar
    Point pivotEdit_;
    bool splitVertical_ = true;
    int splitAt_ = 1;
    int numberFrom_ = 0;
    std::string variantEdit_;
    PartSpec partEdit_; // copia que se edita; se aplica al soltar cada campo
    std::string variantsText_;
    std::string channelsText_;
    SheetLayout layoutEdit_;
    std::vector<std::string> valuesText_; // nombres de cada campo de la distribución mientras se escriben: columnas y luego filas
    std::uint64_t editSerial_ = 0; // hoja de la que salen las copias de edición
    std::uint64_t partRevision_ = ~std::uint64_t{0};
    std::string problem_; // por qué falló la última acción
    std::string note_; // lo que pasó con la última acción, si conviene decirlo
    std::optional<PublishPlan> plan_; // la publicación preparada, a la espera de confirmarla
    std::uint64_t planSerial_ = 0; // hoja y revisión del plan: cualquier cambio lo invalida
    std::uint64_t planRevision_ = 0;
    std::vector<std::string> publishProblems_; // por qué no se pudo preparar
    std::string publishMessage_; // cómo terminó la última publicación
    PublishResult publishResult_;
    std::uint64_t publishSerial_ = 0; // hoja de esos mensajes: otra hoja los borra
    bool scrollToPublish_ = false; // lleva a la vista lo que acaba de aparecer en la sección de publicar

    std::vector<std::size_t> Selection() const;
    void Refresh(Workbench &bench, ImportSheet &sheet); // copias de edición, selección y estado de las celdas al día
    void Sheets(AeEditor::PanelContext &context, Workbench &bench);
    void Cut(AeEditor::PanelContext &context, ImportSheet &sheet);
    void Pivot(AeEditor::PanelContext &context, ImportSheet &sheet);
    void Part(AeEditor::PanelContext &context, Workbench &bench, ImportSheet &sheet);
    void Labels(AeEditor::PanelContext &context, Workbench &bench, ImportSheet &sheet);
    void Layout(AeEditor::PanelContext &context, ImportSheet &sheet);
    void Validate(AeEditor::PanelContext &context, Workbench &bench);
    void Publishing(AeEditor::PanelContext &context, Workbench &bench); // resumen de lo que se publicará, confirmarlo y su resultado (5B.4)
    void View(AeEditor::PanelContext &context, ImportSheet &sheet);

  public:
    explicit ImportPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // La pieza preparada con el compositor del motor: una acción por fila y una vista por columna, cada una con su reloj.
  class PreviewPanel final : public AeEditor::EditorPanel {
  private:
    struct Actor {
      std::unique_ptr<CharacterSprite2D> sprite;
      std::string action;
      CharacterView view = CharacterView::S;
      AnimationGroup group = 0; // un grupo por actor: el paso avanza un cuadro de su propio clip
      float fps = 1.f;
    };

    std::shared_ptr<Lab> lab_;
    AnimationManager animations_;
    std::vector<Actor> actors_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // el candidato de los actores; sigue aunque la siguiente validación falle
    std::size_t page_ = 0;
    std::shared_ptr<const CharacterCatalog2D> checked_; // el de la validación de la que salen los actores: otra validación los rehace
    std::shared_ptr<const CharacterCatalog2D> alone_; // la pieza sola, con su página
    std::size_t alonePage_ = 0;
    std::shared_ptr<const CharacterCatalog2D> assembled_; // ensamblada con las otras piezas de su definición; vacío si no hay o no vale
    std::size_t assembledPage_ = 0;
    bool assemble_ = true; // «Con las otras piezas»: quitarla deja ver la pieza sola cuando otra la tapa
    std::uint64_t sheetSerial_ = 0; // hoja de la textura y de los actores
    sf::Texture sheet_;
    std::map<std::size_t, sf::Texture> pages_; // las de las otras piezas en la vista ensamblada (FAB-02), por índice de página
    std::string slot_; // slot de la pieza de la hoja: la variante y los colores elegidos van solo a ella
    std::string together_; // con qué piezas se ve ensamblada, o por qué se ve sola
    sf::RenderTexture target_;
    std::vector<std::string> variants_;
    std::string variant_;
    std::vector<std::string> channels_; // canales tintables de la pieza
    std::map<std::string, CharacterColor> colors_; // color elegido por canal; sin elegir, blanco: el arte tal cual
    std::vector<std::string> actions_;
    std::vector<CharacterView> views_;
    bool playing_ = true;
    bool allViews_ = false;
    bool sockets_ = true;
    int zoom_ = 0; // 0: ajustar al panel; de 1 a 4, zoom fijo
    std::string problem_;

    void Build(Workbench &bench); // actores nuevos: con el candidato de la última validación si valió, o con el que ya se veía
    void Apply(); // variante y colores de canal elegidos, en todos los actores

  public:
    explicit PreviewPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}
    ~PreviewPanel() override; // retira los actores antes que su reloj

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Una publicación de plantilla, de biblioteca o de una definición nueva pendiente de confirmar (5D.4, 5E.3 y 5E.4): su plan, por qué no se
  // pudo preparar y cómo terminó.
  struct PendingPublish {
    std::optional<PublishPlan> plan;
    std::vector<std::string> problems; // por qué no se pudo preparar
    std::string message; // cómo terminó la última publicación
    PublishResult result;
  };
  // Lo común a esas publicaciones: sus archivos y el descriptor que cambia, confirmar o cancelar, y el resultado. Publica Workbench::PublishTemplate.
  void ConfirmPublish(AeEditor::PanelContext &context, Lab &lab, Workbench &bench, PendingPublish &pending, const std::string &probe);

  // Ensamblar un personaje (5C.1, 04 §6.2 pasos 4 a 9) con dos actores sobre el mismo catálogo, y aceptar piezas en su definición.
  class AppearancePanel final : public AeEditor::EditorPanel {
  private:
    // Un actor: su apariencia en edición y la aplicada, y un sprite del motor por vista mostrada, todos con el mismo reloj.
    struct Actor {
      std::optional<AppearanceDraft> draft;
      std::vector<std::unique_ptr<CharacterSprite2D>> sprites; // uno por vista de views_; llevan la apariencia aplicada
      AnimationGroup group = 0;
    };

    std::shared_ptr<Lab> lab_;
    AnimationManager animations_;
    std::filesystem::path root_; // la raíz de las páginas
    std::shared_ptr<const CharacterCatalog2D> catalog_; // el de los actores: el del proyecto elegido, en su versión actual
    std::string family_;
    std::string definition_;
    std::array<Actor, 2> actors_;
    int actor_ = 0; // el que se edita
    std::map<std::size_t, std::unique_ptr<sf::Texture>> pages_; // las páginas ya leídas, por índice; nullptr si no se pudo
    sf::RenderTexture target_;
    std::string action_;
    CharacterView view_ = CharacterView::S;
    std::vector<CharacterView> views_; // las columnas: la vista elegida o todas las salidas del selector
    float fps_ = 1.f; // del clip de la acción: el paso avanza un cuadro
    bool playing_ = true;
    bool allViews_ = false;
    bool sockets_ = false;
    int zoom_ = 0; // 0: ajustar al panel; de 1 a 4, zoom fijo
    int inspectFeet_[2] = {200, 150}; // dónde caen los pies en el inspector, como en el ejemplo de 04 §4
    std::vector<std::string> problems_; // del último «Aplicar» que no validó, con el slot y la regla
    std::string note_; // qué pasó con los actores al cambiar de versión del catálogo
    std::vector<CoverageRow> coverage_; // la última «Validar la cobertura», del actor coverageActor_
    std::vector<std::string> coverageProblems_;
    int coverageActor_ = -1; // -1: no hay cobertura a la vista
    // Aceptar piezas en la definición: lo marcado y la reserva elegida, slot a slot, hasta publicarlo.
    std::map<std::string, std::set<std::string>> accepts_;
    std::map<std::string, std::string> fallbacks_;
    std::set<std::string> optional_; // slots obligatorios que pasarán a opcionales (5D.3)
    std::optional<PublishPlan> plan_;
    std::vector<std::string> publishProblems_; // por qué no se pudo preparar
    std::string publishMessage_; // cómo terminó la última publicación
    PublishResult publishResult_;
    bool scrollToPublish_ = false; // lleva a la vista el resumen o el resultado que acaba de aparecer
    // Guardar y abrir apariencias (5C.2): el nombre que se escribe, la lista del proyecto, la abierta y la migración propuesta.
    std::string saveName_;
    bool confirmReplace_ = false; // ese nombre ya está guardado: se pide sustituirlo
    std::string saveMessage_;
    std::string saveProblem_;
    std::vector<std::string> saved_; // los nombres guardados del proyecto
    bool savedStale_ = true; // se releen al guardar, al migrar y al cambiar de catálogo
    std::optional<SavedAppearance> opened_;
    std::optional<CharacterAppearance> openedValid_; // la abierta, validada con el catálogo actual, si es de su versión
    std::vector<std::string> openedProblems_; // por qué no valida con el catálogo actual
    std::optional<MigrationProposal> proposal_;
    std::vector<std::string> migrationProblems_;
    std::string migrationMessage_;
    bool scrollToMigration_ = false; // lleva a la vista la migración propuesta o por qué no se puede
    // Variantes de perspectiva (5E.4, 04 §11): otra definición de la familia, con el rig de otra proyección.
    std::string variantId_;
    std::string variantRig_;
    PendingPublish variant_;
    std::vector<std::string> variantLines_; // el resumen: la definición que nace y lo que admite cada slot

    // Otra versión u otro catálogo: con otra versión del mismo, cada actor conserva su apariencia si valida en ella.
    void Adopt(const std::filesystem::path &root, const std::shared_ptr<const CharacterCatalog2D> &catalog);
    void Start(); // actores nuevos con la definición elegida y sus piezas de reserva
    void Rebuild(); // los sprites de los dos actores para las vistas y la acción elegidas; el reloj vuelve a empezar
    void Equip(Actor &actor); // la apariencia aplicada del borrador en sus sprites, sin tocar el reloj
    void ResetAccepts(); // lo marcado vuelve a lo que admite la definición
    const sf::Texture *Page(std::size_t index); // la lee de Content/Textures/ la primera vez
    void Choose(const std::string &definition); // otra definición: actores nuevos con sus reservas
    void Open(Workbench &bench, const std::string &name); // lee una guardada y la valida si es de la versión actual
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

  // La ficha de una pieza publicada (5C.3, 04 §10.2): verla, editar sus metadatos o llevar su arte a la mesa, y publicarla con su impacto delante.
  class PartPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // el de la ficha: con otra versión, se vuelve a leer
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
    bool scrollToPlan_ = false; // lleva a la vista el resumen o el resultado que acaba de aparecer
    // La pieza sobre el rig (5D.3): la pose cuyos dibujos se eligen cuadro a cuadro y el socket de la unión nueva.
    std::string poseAction_;
    CharacterView poseView_ = CharacterView::S;
    std::string poseFill_; // el dibujo que «Usar en todos los cuadros» pone en la pose
    std::string unionSocket_;

    void Choose(Workbench &bench, const std::string &part); // lee su ficha y su cobertura; lo pendiente se descarta
    void Refresh(); // la cobertura con el rig y la variante elegidos
    // Uniones y dibujo de cada cuadro de un fragmento sobre el rig elegido (04 §18).
    void OnRig(AeEditor::PanelContext &context, const FragmentCard &fragment, const CharacterRig2D &rig, const CharacterPart2D &art);

  public:
    explicit PartPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // El panel Rig (5D.2, 04 §12): el esqueleto, las capas, las acciones con sus vistas y poses y los rangos de cada articulación (R46) de un rig,
  // con deshacer, su borrador en la raíz, la validación del Character System y la publicación como rigs2d.
  class RigPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // el del proyecto: sus clips y sus rigs publicados
    std::uint64_t shownSerial_ = ~std::uint64_t{0}; // rig (Workbench::RigSerial) de las elecciones de abajo; otro las vuelve a empezar
    // El formulario «Nuevo rig».
    bool creating_ = false;
    std::string newId_;
    int newCanvas_[2] = {64, 64};
    int newFeet_[2] = {32, 63};
    int newDirections_ = 4;
    int newProjection_ = 2; // índice en las proyecciones: topdown, isometric y side-scroller
    // Lo elegido en el rig abierto.
    std::string socket_; // el socket elegido en el árbol o en el escenario
    std::string action_;
    CharacterView view_ = CharacterView::E;
    int frame_ = 0;
    bool children_ = true; // arrastrar un socket lleva con él a los que cuelgan de él
    bool onion_ = true; // el cuadro anterior, en tenue
    bool playing_ = false;
    int zoom_ = 0; // 0: ajustar al panel
    std::optional<std::string> dragging_; // el socket que se arrastra; el arrastre entero es un paso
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
    // Piezas sobre el rig (5D.3): las uniones que abre el borrador y la vista con el compositor del motor, desde la última validación.
    std::vector<OpenUnion> unions_;
    std::uint64_t unionsRevision_ = ~std::uint64_t{0}; // revisión del rig y catálogo de unions_
    std::shared_ptr<const CharacterCatalog2D> unionsCatalog_;
    bool pieces_ = false; // «Ver piezas»
    std::string piecesDefinition_; // la definición que se ve, entre las que usan el rig
    std::vector<std::string> piecesUsers_; // las que lo usan en el candidato de la última validación
    AnimationManager animations_;
    std::unique_ptr<CharacterSprite2D> actor_; // con una pieza en cada slot que tiene alguna
    std::shared_ptr<const CharacterCatalog2D> actorCatalog_; // el candidato del actor: otra validación lo rehace
    std::string actorDefinition_;
    std::string actorAction_; // lo que el actor enseña ahora: otra acción, vista o cuadro del escenario lo vuelve a colocar
    CharacterView actorView_ = CharacterView::S;
    int actorFrame_ = -1;
    std::map<std::size_t, std::unique_ptr<sf::Texture>> pages_; // las páginas del candidato ya leídas; nullptr si no se pudo
    sf::RenderTexture target_;
    // Plantillas (5D.4): una publicación pendiente, guardar el rig como plantilla o aplicar una a una definición, y cómo terminó.
    using Pending = PendingPublish;
    std::string templateId_; // el ID de «Guardar como plantilla»
    Pending template_;
    std::uint64_t templateRevision_ = 0; // revisión del rig con la que se preparó template_.plan
    std::string libraryTemplate_; // la plantilla elegida en la biblioteca de esqueletos
    std::string libraryRig_; // el ID del rig que derivará de ella
    std::string libraryDefinition_; // la definición a la que se aplica
    std::string libraryProblem_; // por qué no se pudo derivar
    Pending apply_;
    // Línea de tiempo (5E.2, 04 §13.1 y §18): la reproducción con el reloj del runtime, la pose copiada y los campos de sus formularios.
    struct CopiedPose {
      std::string action;
      CharacterView view = CharacterView::S;
      int frame = 0;
    };
    ClipPlayer player_; // el mismo animador que usa un actor del juego
    int playerFrame_ = -1; // el cuadro que dejó el reproductor: si el escenario enseña otro, vuelve a empezar desde él
    std::vector<std::string> emitted_; // las últimas marcas que emitió la reproducción
    std::optional<CopiedPose> copied_;
    bool freshClip_ = false; // la acción nueva nace con un clip nuevo, que se llama como ella
    int freshFrames_ = 4;
    float freshFps_ = 8.f;
    std::string newMark_;
    int supportRange_[2] = {1, 1}; // del cuadro al cuadro, contando desde 1
    float boneMargin_ = 1.f;
    std::string reviewDefinition_; // la definición de la hoja de contacto, entre las que usan el rig
    int reviewScale_ = 4;
    std::string reviewFile_; // la última hoja exportada
    // Plantillas de clip (5E.3, 04 §13.2): guardar la acción elegida como plantilla y derivar una del catálogo en una acción nueva.
    std::string clipTemplateId_;
    Pending clipTemplate_;
    std::uint64_t clipTemplateRevision_ = 0; // revisión del rig y acción con las que se preparó clipTemplate_.plan
    std::string clipTemplateAction_;
    std::string deriveTemplate_; // la plantilla de clip elegida para derivar

    void Reset(const RigDocument *document); // otro rig: las elecciones empiezan en su primera acción y su primera vista dibujada
    void Library(AeEditor::PanelContext &context, Workbench &bench); // las plantillas del catálogo: derivar un rig o aplicarla a una definición
    void TemplateSave(AeEditor::PanelContext &context, Workbench &bench, const RigDocument &document); // el rig abierto, como plantilla
    void Confirm(AeEditor::PanelContext &context, Workbench &bench, Pending &pending, const std::string &probe); // confirmar o cancelar, y el resultado
    const std::vector<OpenUnion> &Unions(Workbench &bench, const RigDocument &document); // las del borrador con el catálogo del proyecto
    bool Pieces(Workbench &bench, const RigDraft &rig); // compone el actor en target_ con el cuadro del escenario; false si no hay qué ver
    void DropActor();
    void Header(AeEditor::PanelContext &context, Workbench &bench);
    void Skeleton(AeEditor::PanelContext &context, RigDocument &document);
    void Layers(AeEditor::PanelContext &context, RigDocument &document);
    void Actions(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document);
    void Timeline(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document); // el clip de la acción elegida, su movimiento y su revisión
    void Joints(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document);
    void Publishing(AeEditor::PanelContext &context, Workbench &bench);
    void Stage(AeEditor::PanelContext &context, Workbench &bench, RigDocument &document);

  public:
    explicit RigPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}
    ~RigPanel() override; // retira el actor antes que su reloj

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // El panel Biblioteca (5E.3, 04 §14.2): los recursos del catálogo del proyecto y de los paquetes compartidos de la raíz, por tipo y con
  // búsqueda; insertar los de un paquete, por copia o por importación declarada; y publicar un paquete con piezas y plantillas del proyecto.
  class LibraryPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::shared_ptr<const CharacterCatalog2D> catalog_; // el del proyecto: con otra versión, la lista se vuelve a hacer
    std::string project_; // el proyecto de lo elegido y lo marcado
    std::vector<LibraryItem> items_;
    bool stale_ = true; // la lista hay que volver a hacerla
    int kind_ = -1; // el tipo del filtro; -1: todos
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
    // Publicar un paquete compartido: lo marcado con «Al paquete», su ID, su carpeta y lo preparado.
    std::set<std::string> packParts_;
    std::set<std::string> packRigs_;
    std::set<std::string> packClips_;
    std::string packageId_;
    std::string packageOwner_;
    std::optional<PackagePlan> package_;
    std::vector<std::string> packageProblems_;
    std::string packageMessage_;
    bool packageOk_ = false;

    void Refresh(Workbench &bench); // la lista, con el catálogo, los paquetes y las paletas de la raíz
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

  // Atajos de teclado con el foco en el Lienzo o en Capas: deshacer, rehacer, herramientas y selección.
  void HistoryShortcuts(DrawingDocument &document, Painter &painter);
  void EditShortcuts(DrawingDocument &document, Painter &painter);
} // namespace AeCharacterLab
