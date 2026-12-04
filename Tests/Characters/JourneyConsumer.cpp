// La escena de un juego que consume lo hecho con CharacterLab (5C.5, LAB-02 y FAB-12), en un proceso que enlaza solo el motor.
#include "Characters/JourneyPose.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "Managers/ResourceManager.h"
#include "Managers/SaveManager.h"
#include "Scene/ProjectRegistry.h"
#include "Utils/Sha256.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;

  // La fila de la tabla que el juego llevaría compilada; quien lanza el proceso la saca del registro que ae-project acaba de regenerar.
  std::string rowProject;
  std::string rowCatalog;
  std::string rowVersion;
  std::string rowManifest;
  std::array<GeneratedProjects::CatalogReference, 1> rows{};
} // namespace

namespace GeneratedProjects {
  std::span<const CatalogReference> CatalogReferences() { return rows; }
} // namespace GeneratedProjects

namespace {
  // Se lanza desde la raíz del juego: como el resto del motor, lee Content/ relativo al directorio de trabajo.
  struct Options {
    std::string project;
    std::string slot; // el slot que guardó CharacterLab (R38)
    std::string save; // el slot de progreso del propio juego
    std::string definition;
    std::string action; // la que se juega, como attack
    std::string mark; // la que se cuenta, como hit: una por cada vez que pasa por su cuadro
  };

  // Lo que hace la escena al entrar (Start) y mientras se juega; la herramienta de autoría no está en ninguna parte de esta ruta.
  class ConsumerScene {
  private:
    const Options &options_;
    nlohmann::json &report_;
    ResourceManager resources_;
    AnimationManager animations_; // antes que los actores: se destruye después y ellos retiran sus animadores primero
    std::shared_ptr<const CharacterCatalog2D> catalog_;
    std::shared_ptr<const CharacterAtlas2D> atlas_;
    std::unique_ptr<CharacterSprite2D> first_;
    std::unique_ptr<CharacterSprite2D> second_;

    void Problem(const std::string &text) { report_["problems"].push_back(text); }

    void Problems(const CharacterProblems &problems) {
      for (const CharacterProblem &problem : problems) {
        Problem(DescribeCharacterProblem(problem));
      }
    }

  public:
    ConsumerScene(const Options &options, nlohmann::json &report) : options_(options), report_(report) {}

    const CharacterSprite2D &First() const { return *first_; }

    // Su fila del registro, su catálogo autorizado y sus páginas; la apariencia, del progreso del juego o, si no hay, de CharacterLab.
    bool Start(std::string &source) {
      const std::optional<GeneratedProjects::CatalogReference> row = GeneratedProjects::FindCatalog(options_.project);
      if (!row) {
        Problem("the registry has no character catalog for " + options_.project);
        return false;
      }
      const CharacterCatalogReference reference{std::string(row->catalogId), std::string(row->catalogVersion), std::string(row->manifest)};
      CharacterProblems problems;
      catalog_ = CharacterCatalog2D::Load("Content", reference, problems);
      atlas_ = catalog_ ? CharacterAtlas2D::Load(catalog_, resources_, problems) : nullptr;
      Problems(problems);
      if (!catalog_ || !atlas_) {
        return false;
      }
      const SaveManager save;
      SlotDocument document = save.ReadSlot(options_.save, 1);
      source = "game";
      if (document.result.status == SaveStatus::Missing) {
        document = save.ReadSlot(options_.slot, 1);
        source = "characterlab";
      }
      if (!document.result) {
        // Sin documento, SaveManager no da mensaje: se dice qué slot faltaba.
        Problem(document.result.status == SaveStatus::Missing ? "there is no saved appearance in the slot '" + options_.slot + "'" : document.result.message);
        return false;
      }
      std::optional<CharacterAppearance> loaded = CharacterAppearance::FromJson(document.data, source, problems);
      Problems(problems);
      // Comprueba su catálogo (04 §6.2, paso 11): de otro catálogo o de otra versión no se aplica.
      if (!loaded || loaded->catalogId != catalog_->Model().CatalogId() || loaded->catalogVersion != catalog_->Model().CatalogVersion()) {
        Problem("the saved appearance is not for " + catalog_->Identity());
        return false;
      }
      first_ = std::make_unique<CharacterSprite2D>(catalog_, options_.definition, animations_, 1, atlas_);
      second_ = std::make_unique<CharacterSprite2D>(catalog_, options_.definition, animations_, 2, atlas_);
      const bool applied = first_->ApplyAppearance(*loaded, problems) && second_->ApplyAppearance(*loaded, problems);
      Problems(problems);
      return applied;
    }

    // Lo que dibuja el juego, para mirarlo a mano (5C.6): una fila por actor y una columna por vista de las que el rig tenga entre S, E, N y W.
    bool Picture(const fs::path &file) {
      const CharacterRig2D *rig = catalog_->RigOf(options_.definition);
      if (rig == nullptr) {
        return false;
      }
      constexpr float SCALE = 4.f;
      const std::vector<CharacterView> outputs = rig->Outputs();
      std::vector<CharacterView> views;
      for (const CharacterView view : {CharacterView::S, CharacterView::E, CharacterView::N, CharacterView::W}) {
        if (std::ranges::find(outputs, view) != outputs.end()) {
          views.push_back(view);
        }
      }
      const sf::Vector2u cell(static_cast<unsigned>(static_cast<float>(rig->canvas.x) * SCALE), static_cast<unsigned>(static_cast<float>(rig->canvas.y) * SCALE));
      sf::RenderTexture target;
      if (views.empty() || !target.resize(sf::Vector2u(cell.x * static_cast<unsigned>(views.size()), cell.y * 2))) {
        return false;
      }
      target.clear(sf::Color(56, 56, 60));
      const std::string action = rig->actions.contains("idle") ? "idle" : options_.action; // en su primer cuadro
      const std::array<CharacterSprite2D *, 2> actors{first_.get(), second_.get()};
      for (std::size_t row = 0; row < actors.size(); ++row) {
        if (!actors[row]->SetAction(action) || !actors[row]->Restart()) {
          return false;
        }
        for (std::size_t column = 0; column < views.size(); ++column) {
          actors[row]->SetScale(SCALE);
          actors[row]->SetView(views[column]);
          actors[row]->SetFeet(sf::Vector2f(static_cast<float>(column * cell.x) + static_cast<float>(rig->root.x) * SCALE,
                                            static_cast<float>(row * cell.y) + static_cast<float>(rig->root.y) * SCALE));
          target.draw(*actors[row]);
        }
        actors[row]->SetScale(1.f);
      }
      target.display();
      return target.getTexture().copyToImage().saveToFile(file);
    }

    // La pose de referencia, como la escribe la vista previa de CharacterLab: la acción en E, en su tercer cuadro, con los pies en el origen.
    nlohmann::json Pose() { return ReferencePose(*first_, animations_, 1, options_.action, CharacterView::E, 2); }

    // La acción entera dos veces, a 60 cuadros por segundo, contando la marca pedida.
    int Hits() {
      const CharacterRig2D *rig = catalog_->RigOf(options_.definition);
      const CharacterClip2D *clip = rig != nullptr ? catalog_->ClipOf(*rig, options_.action) : nullptr;
      if (clip == nullptr || !first_->SetAction(options_.action)) {
        Problem("the definition has no action '" + options_.action + "'");
        return -1;
      }
      int hits = 0;
      const int steps = static_cast<int>(60.f * static_cast<float>(clip->frames + 1) / clip->fps);
      for (int swing = 0; swing < 2; ++swing) {
        (void)first_->Restart(); // cada vuelta desde el primer cuadro: descarta lo pendiente, como las marcas que dejó la pose
        for (int step = 0; step < steps; ++step) {
          animations_.AdvanceGroup(1, 1.f / 60.f);
          for (const CharacterMarkEvent &mark : first_->TakeMarks()) {
            hits += mark.mark == options_.mark ? 1 : 0;
          }
        }
      }
      return hits;
    }

    // Dos dibujos seguidos sin avanzar el reloj dan lo mismo: dibujar no cambia el estado.
    bool Stable() const {
      const std::vector<CharacterDrawFragment> once = first_->Fragments();
      const int frame = first_->Frame();
      return first_->Fragments() == once && first_->Frame() == frame;
    }

    // Dos actores con el mismo catálogo y su propia apariencia: teñir el segundo no cambia el primero.
    bool Independent() {
      const CharacterAppearance before = first_->Appearance();
      CharacterAppearance other = second_->Appearance();
      for (auto &[slot, selection] : other.slots) {
        for (auto &[channel, color] : selection.colors) {
          color = CharacterColor{30, 160, 60, 255};
        }
      }
      CharacterProblems problems;
      const bool applied = second_->ApplyAppearance(other, problems);
      Problems(problems);
      return applied && first_->Appearance() == before && second_->Appearance() != before;
    }

    // De dónde sale cada salida del selector con lo equipado: propia, espejo o sustituta.
    nlohmann::json Views() {
      nlohmann::json views = nlohmann::json::array();
      const CharacterRig2D *rig = catalog_->RigOf(options_.definition);
      for (const CharacterView view : rig != nullptr ? rig->Outputs() : std::vector<CharacterView>{}) {
        first_->SetView(view);
        const std::optional<CharacterViewSource> source = first_->ResolvedView();
        bool unilateralFlipped = false;
        for (const CharacterDrawFragment &fragment : first_->Fragments()) {
          const CharacterPart2D *art = catalog_->FindArt(fragment.part);
          unilateralFlipped = unilateralFlipped || (art != nullptr && !art->mirror && fragment.flipped);
        }
        views.push_back({{"view", std::string(CharacterViewName(view))},
                         {"from", source ? std::string(CharacterViewName(source->from)) : std::string()},
                         {"mirror", source && source->mirror},
                         {"unilateralFlipped", unilateralFlipped}});
      }
      return views;
    }

    // El juego cambia el color de la ropa y guarda su progreso en su propio slot.
    nlohmann::json SaveProgress() {
      CharacterAppearance progress = first_->Appearance();
      for (auto &[slot, selection] : progress.slots) {
        for (auto &[channel, color] : selection.colors) {
          color = CharacterColor{200, 40, 40, 255};
        }
      }
      CharacterProblems problems;
      if (!first_->ApplyAppearance(progress, problems)) {
        Problems(problems);
      }
      SaveManager save;
      if (const SaveResult written = save.WriteSlot(options_.save, 1, first_->Appearance().ToJson()); !written) {
        Problem(written.message);
      }
      return first_->Appearance().ToJson();
    }

    // Las páginas que cargó, relativas a Content/Textures/: solo las de su catálogo y sus importaciones.
    nlohmann::json Textures() const { return resources_.Loaded().textures; }

    // La huella de los píxeles de la primera región de una pieza, leída de su página: compara piezas homónimas de dos proyectos.
    nlohmann::json PartPixels(const std::string &part) const {
      const CharacterPart2D *art = catalog_->FindArt(part);
      if (art == nullptr || art->regions.empty() || art->regions.front().page >= catalog_->Pages().size()) {
        return nullptr;
      }
      const CharacterRegion2D &region = art->regions.front();
      const std::string &texture = catalog_->Pages()[region.page].texture;
      sf::Image image;
      if (!image.loadFromFile(fs::path("Content") / "Textures" / fs::path(texture))) {
        return nullptr;
      }
      std::string bytes;
      for (int y = region.rect.top; y < region.rect.top + region.rect.height; ++y) {
        for (int x = region.rect.left; x < region.rect.left + region.rect.width; ++x) {
          const sf::Color color = image.getPixel(sf::Vector2u(static_cast<unsigned>(x), static_cast<unsigned>(y)));
          bytes += {static_cast<char>(color.r), static_cast<char>(color.g), static_cast<char>(color.b), static_cast<char>(color.a)};
        }
      }
      return {{"page", texture}, {"sha256", Sha256Hex(bytes)}};
    }
  };
} // namespace

int main(int argc, char **argv) {
  std::map<std::string, std::string> args;
  for (int i = 1; i + 1 < argc; i += 2) {
    args[argv[i]] = argv[i + 1];
  }
  Options options{args["--project"], args["--slot"], args["--save"], args["--definition"], args["--action"], args["--mark"]};
  rowProject = options.project;
  rowCatalog = args["--catalog"];
  rowVersion = args["--version"];
  rowManifest = args["--manifest"];
  rows[0] = {rowProject, rowCatalog, rowVersion, rowManifest};

  nlohmann::json report = {{"problems", nlohmann::json::array()}};
  {
    // Primera visita: entra, juega la acción dos veces, mira sus vistas, tiñe el segundo actor y guarda su progreso.
    ConsumerScene scene(options, report);
    std::string source;
    if (scene.Start(source)) {
      report["source"] = source;
      report["appearance"] = scene.First().Appearance().ToJson();
      if (!args["--png"].empty()) {
        report["picture"] = scene.Picture(args["--png"]); // para el recorrido del mantenedor
      }
      report["pose"] = scene.Pose();
      report["hits"] = scene.Hits();
      report["stable"] = scene.Stable();
      report["independent"] = scene.Independent();
      report["views"] = scene.Views();
      report["textures"] = scene.Textures();
      report["linen01"] = scene.PartPixels("linen01");
      report["saved"] = scene.SaveProgress();
    }
  }
  {
    // Vuelve al menú y entra otra vez: el progreso guardado vuelve con el mismo equipo y el mismo color.
    ConsumerScene again(options, report);
    std::string source;
    if (again.Start(source)) {
      report["againSource"] = source;
      report["afterMenu"] = again.First().Appearance().ToJson() == report.value("saved", nlohmann::json());
    }
  }
  std::printf("%s\n", report.dump().c_str());
  return report["problems"].empty() ? 0 : 1;
}
