#pragma once
#include "Managers/AudioGroup.h"
#include "Scene/Document/DocumentWorld.h"
#include "Scene/Scene.h"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/Graphics/View.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Escena cuyo contenido sale de un documento de escena (Docs 13 §5); el juego de un proyecto level-2d deriva de ella.
// Carga Content/Scenes/<proyecto>/<nivel>.json, lo ejecuta con DocumentWorld y lo dibuja por capas con su cámara primaria.
class DocumentScene : public Scene {
public:
  DocumentScene(EngineContext &context, std::string projectId, std::string firstLevel = "Main");

  void Start() override; // carga el primer nivel; si no puede, deja una pantalla con el diagnóstico y el retorno al menú
  void Update() override;
  void Render() const override;
  void OnPause(bool paused) override;
  void OnCleanup() override;

  EngineContext &Context() { return ctx; } // para los comportamientos del proyecto
  DocumentWorld &World() { return world_; }
  const DocumentWorld &World() const { return world_; }
  const std::string &ProjectId() const { return projectId_; }
  const std::string &Level() const { return level_; } // nombre del nivel cargado; vacío si ninguno
  bool Failed() const { return failed_; } // el primer nivel no se pudo cargar: la escena enseña el diagnóstico
  const SceneDocument::Problems &Problems() const { return problems_; } // errores y avisos de la última carga
  const std::vector<std::string> &FailureText() const { return failureText_; } // líneas de la pantalla del diagnóstico
  std::string LevelFile(std::string_view name) const; // "Content/Scenes/<proyecto>/<nivel>.json"

  void ChangeLevel(std::string name); // al final de la actualización; un nivel inválido no sustituye al cargado
  bool PlaySound(int id); // el sonido del objeto, desde el principio; false si no tiene

  sf::View CameraView() const; // la de la cámara primaria; sin ella, la del área de diseño
  void DrawLevel(sf::RenderTarget &target) const; // el nivel en cualquier destino, con la vista de su cámara

protected:
  // En el constructor del juego (L-07): T se construye con (DocumentScene &, const DocumentWorld::Params &).
  template <class T> void RegisterBehavior(std::string name, std::vector<DocumentWorld::Parameter> parameters = {}) {
    world_.Register(std::move(name), std::move(parameters),
                    [this](const DocumentWorld::Params &params) { return std::make_unique<T>(*this, params); });
  }

  virtual void OnLevelStart() {} // tras cargar un nivel y arrancar sus comportamientos
  virtual void OnLevelUpdate() {} // reglas del juego en cada actualización, tras los disparadores

private:
  class Drawing; // el nivel como sf::Drawable para RenderManager

  // Lo que la escena añade a una instancia para dibujarla y hacerla sonar.
  struct Presentation {
    const sf::Texture *texture = nullptr;
    std::shared_ptr<sf::SoundSource> sound;
  };

  std::string projectId_;
  std::string firstLevel_;
  std::string level_;
  AnimationGroup group_; // el único grupo de animación del nivel; antes que world_, que lo recibe al construirse
  DocumentWorld world_;
  std::unordered_map<int, Presentation> presentation_; // por ID de instancia
  std::optional<AudioGroup> audio_; // uno por nivel: al soltarlo se van sus fuentes
  SceneDocument::Problems problems_;
  bool failed_ = false;
  std::vector<sf::Text> failure_; // la pantalla del diagnóstico, ya maquetada
  std::vector<std::string> failureText_; // el mismo texto, línea a línea

  bool LoadLevel(const std::string &name); // lee, valida, comprueba recursos y sustituye el nivel; false conserva el anterior
  void CheckAssets(const SceneDocument &document, const std::string &file, SceneDocument::Problems &problems);
  void Present(DocumentWorld::Instance &instance);
  void Release(DocumentWorld::Instance &instance);
  void Unload(); // suelta el nivel, sus animadores y sus sonidos
  void ShowFailure(const std::string &name);
  void DrawInstances(sf::RenderTarget &target, sf::RenderStates states) const;
};
