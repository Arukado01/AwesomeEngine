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

// Escena que carga y ejecuta un documento de nivel.
class DocumentScene : public Scene {
public:
  // Textura de una instancia, o nullptr si no se dibuja.
  using TextureOf = std::function<const sf::Texture *(const DocumentWorld::Instance &)>;

  // Dibuja un nivel, igual en la escena y en el editor.
  static void DrawWorld(const DocumentWorld &world, const TextureOf &texture, const AnimationManager *animations, sf::RenderTarget &target,
                        sf::RenderStates states = sf::RenderStates::Default);

  DocumentScene(EngineContext &context, std::string projectId, std::string firstLevel = "Main");

  void Start() override; // carga el primer nivel o enseña el error
  void Update() override;
  void Render() const override;
  void OnPause(bool paused) override;
  void OnCleanup() override;

  EngineContext &Context() { return ctx; } // para los comportamientos del proyecto
  DocumentWorld &World() { return world_; }
  const DocumentWorld &World() const { return world_; }
  const std::string &ProjectId() const { return projectId_; }
  const std::string &Level() const { return level_; } // nivel cargado, vacío si no hay
  bool Failed() const { return failed_; } // no se pudo cargar el primer nivel
  const SceneDocument::Problems &Problems() const { return problems_; } // errores y avisos de la última carga
  const std::vector<std::string> &FailureText() const { return failureText_; } // líneas de la pantalla del diagnóstico
  std::string LevelFile(std::string_view name) const; // "Content/Scenes/<proyecto>/<nivel>.json"

  void ChangeLevel(std::string name); // cambia de nivel al final del Update
  bool PlaySound(int id); // reproduce el sonido del objeto

  // Crea un prefab con sus hijos.
  int SpawnPrefab(std::string_view name, sf::Vector2f position, std::optional<int> parent = std::nullopt); // ID de su raíz, o 0
  const SceneDocument::Problems &PrefabProblems() const { return prefabProblems_; } // los de la última SpawnPrefab
  std::string PrefabFile(std::string_view name) const; // "Content/Scenes/<proyecto>/Prefabs/<prefab>.json"

  // Juega la copia del editor en lugar del archivo.
  void PlaySnapshot(SceneDocument document);
  void ClearSnapshot(); // vuelve a leer los niveles del disco
  const std::optional<SceneDocument> &Snapshot() const { return snapshot_; }

  sf::View CameraView() const; // vista de la cámara primaria
  void DrawLevel(sf::RenderTarget &target) const; // dibuja el nivel con su cámara

protected:
  // Registra un comportamiento en el constructor del juego.
  template <class T> void RegisterBehavior(std::string name, std::vector<DocumentWorld::Parameter> parameters = {}) {
    world_.Register(std::move(name), std::move(parameters),
                    [this](const DocumentWorld::Params &params) { return std::make_unique<T>(*this, params); });
  }

  virtual void OnLevelStart() {} // tras cargar un nivel y arrancar sus comportamientos
  virtual void OnLevelUpdate() {} // reglas del juego en cada actualización, tras los disparadores

private:
  class Drawing; // el nivel como sf::Drawable para RenderManager

  // Lo que la escena añade a una instancia para dibujarla y sonar.
  struct Presentation {
    const sf::Texture *texture = nullptr;
    std::shared_ptr<sf::SoundSource> sound;
  };

  std::string projectId_;
  std::string firstLevel_;
  std::string level_;
  std::optional<SceneDocument> snapshot_; // copia del editor
  AnimationGroup group_; // grupo de animación del nivel
  DocumentWorld world_;
  std::unordered_map<int, Presentation> presentation_; // por ID de instancia
  std::optional<AudioGroup> audio_; // uno por nivel, libera sus fuentes al soltarlo
  SceneDocument::Problems problems_;
  std::unordered_map<std::string, SceneDocument> prefabs_; // prefabs cargados
  SceneDocument::Problems prefabProblems_;
  bool failed_ = false;
  std::vector<sf::Text> failure_; // la pantalla del diagnóstico, ya maquetada
  std::vector<std::string> failureText_; // el mismo texto, línea a línea

  bool LoadLevel(const std::string &name); // carga un nivel, false si no es válido
  SceneDocument::ReadResult ReadLevel(const std::string &name, const std::string &file) const; // de la copia del editor o del disco
  void CheckAssets(const SceneDocument &document, const std::string &file, SceneDocument::Problems &problems);
  const SceneDocument *ReadPrefab(const std::string &name, bool &fresh); // nullptr con la causa en prefabProblems_
  void Present(DocumentWorld::Instance &instance);
  void Release(DocumentWorld::Instance &instance);
  void Unload(); // suelta el nivel, sus animadores y sus sonidos
  void ShowFailure(const std::string &name);
  void DrawInstances(sf::RenderTarget &target, sf::RenderStates states) const;
  sf::View PlaceCamera(const sf::View &design) const; // coloca la cámara dentro de la vista de diseño
};
