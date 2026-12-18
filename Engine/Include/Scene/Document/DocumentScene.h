#pragma once
#include "Managers/AudioGroup.h"
#include "Scene/Document/DocumentWorld.h"
#include "Scene/Scene.h"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Text.hpp>
#include <SFML/Graphics/View.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Escena cuyo contenido sale de un documento de escena; el juego de un proyecto level-2d deriva de ella.
// Carga Content/Scenes/<proyecto>/<nivel>.json, lo ejecuta con DocumentWorld y lo dibuja por capas con su cámara primaria.
class DocumentScene : public Scene {
public:
  // La textura con la que se dibuja una instancia; nullptr: esa instancia no se dibuja.
  using TextureOf = std::function<const sf::Texture *(const DocumentWorld::Instance &)>;

  // El dibujo de un nivel, uno solo para la escena y el editor; sin animador, una animación enseña el primer cuadro de su clip.
  static void DrawWorld(const DocumentWorld &world, const TextureOf &texture, const AnimationManager *animations, sf::RenderTarget &target,
                        sf::RenderStates states = sf::RenderStates::Default);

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

  // Crea el prefab Content/Scenes/<proyecto>/Prefabs/<name>.json con sus hijos: en position, del mundo o de parent si se da.
  int SpawnPrefab(std::string_view name, sf::Vector2f position, std::optional<int> parent = std::nullopt); // ID de su raíz, o 0
  const SceneDocument::Problems &PrefabProblems() const { return prefabProblems_; } // los de la última SpawnPrefab
  std::string PrefabFile(std::string_view name) const; // "Content/Scenes/<proyecto>/Prefabs/<prefab>.json"

  // Jugar desde el editor de niveles: Start empieza por el nivel de esta copia y lo lee de ella, no de su archivo.
  void PlaySnapshot(SceneDocument document);
  void ClearSnapshot(); // los niveles vuelven a leerse del disco desde la próxima carga; el cargado sigue
  const std::optional<SceneDocument> &Snapshot() const { return snapshot_; }

  sf::View CameraView() const; // la de la cámara primaria; sin ella, la del área de diseño
  void DrawLevel(sf::RenderTarget &target) const; // el nivel en cualquier destino, con la vista de su cámara

protected:
  // En el constructor del juego: T se construye con (DocumentScene &, const DocumentWorld::Params &).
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
  std::optional<SceneDocument> snapshot_; // la copia del editor: sustituye al archivo de su nivel mientras exista
  AnimationGroup group_; // el único grupo de animación del nivel; antes que world_, que lo recibe al construirse
  DocumentWorld world_;
  std::unordered_map<int, Presentation> presentation_; // por ID de instancia
  std::optional<AudioGroup> audio_; // uno por nivel: al soltarlo se van sus fuentes
  SceneDocument::Problems problems_;
  std::unordered_map<std::string, SceneDocument> prefabs_; // leídos y con sus recursos comprobados, hasta que se carga otro nivel
  SceneDocument::Problems prefabProblems_;
  bool failed_ = false;
  std::vector<sf::Text> failure_; // la pantalla del diagnóstico, ya maquetada
  std::vector<std::string> failureText_; // el mismo texto, línea a línea

  bool LoadLevel(const std::string &name); // lee, valida, comprueba recursos y sustituye el nivel; false conserva el anterior
  SceneDocument::ReadResult ReadLevel(const std::string &name, const std::string &file) const; // de la copia del editor o del disco
  void CheckAssets(const SceneDocument &document, const std::string &file, SceneDocument::Problems &problems);
  const SceneDocument *ReadPrefab(const std::string &name, bool &fresh); // nullptr con la causa en prefabProblems_
  void Present(DocumentWorld::Instance &instance);
  void Release(DocumentWorld::Instance &instance);
  void Unload(); // suelta el nivel, sus animadores y sus sonidos
  void ShowFailure(const std::string &name);
  void DrawInstances(sf::RenderTarget &target, sf::RenderStates states) const;
  sf::View PlaceCamera(const sf::View &design) const; // la cámara primaria dentro de la banda de la vista de diseño
};
