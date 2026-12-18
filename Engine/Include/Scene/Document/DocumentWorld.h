#pragma once
#include "Managers/AnimationManager.h"
#include "Scene/Document/SceneDocument.h"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <SFML/System/Vector2.hpp>

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// Un nivel en ejecución: las instancias de un documento, sus comportamientos, disparadores y cambios diferidos.
// No usa ventana ni recursos: la escena documental pone texturas, sonidos y dibujo, y core.document_world lo prueba sin ellos.
class DocumentWorld {
public:
  struct Instance;

  // Lógica C++ que el proyecto da a un objeto; el documento solo guarda su nombre y sus parámetros.
  class Behavior {
  public:
    virtual ~Behavior() = default;
    virtual void Start(DocumentWorld &, Instance &) {} // al cargar el nivel o al crear la instancia, antes de su primer Update
    virtual void Update(DocumentWorld &, Instance &, float) {} // una vez por actualización, en el orden del nivel
    virtual void OnTriggerEnter(DocumentWorld &, Instance &, Instance &) {} // el objeto y el otro empezaron a solaparse
    virtual void OnTriggerExit(DocumentWorld &, Instance &, Instance &) {} // dejaron de solaparse
  };

  enum class ParameterType { Number, Integer, Bool, Text };

  // Un parámetro declarado: el inspector lo mostrará como campo y la carga detecta los que sobran o faltan.
  struct Parameter {
    std::string name;
    ParameterType type = ParameterType::Number;
    SceneDocument::Value fallback = 0.0; // valor cuando el documento no lo da, del tipo declarado
    double minimum = -SceneDocument::MAX_COORDINATE; // intervalo de Number e Integer
    double maximum = SceneDocument::MAX_COORDINATE;
  };

  using Params = std::map<std::string, SceneDocument::Value, std::less<>>;
  using Factory = std::function<std::unique_ptr<Behavior>(const Params &params)>; // recibe los parámetros completos y comprobados

  // Un objeto del nivel en ejecución: su copia del documento y lo que añade la ejecución.
  struct Instance {
    SceneDocument::Object object; // copia: un comportamiento puede moverlo o tintarlo sin tocar el documento
    sf::Transform world; // compuesta con la de sus padres; al día tras los comportamientos
    sf::Vector2f worldScale{1, 1}; // escala acumulada con la de sus padres: la que sigue su caja
    AnimationHandle animation = INVALID_ANIMATION; // animador del componente animation, si lo tiene
    std::vector<std::unique_ptr<Behavior>> behaviors; // en el orden de sus componentes
    std::size_t order = 0; // posición en el nivel: la del documento y, después, la de creación
    bool destroying = false; // se pidió Destroy: se quita al final de la actualización

    int Id() const { return object.id; }
    sf::Vector2f Position() const { return world.transformPoint({0, 0}); } // origen del objeto en el mundo
    std::optional<sf::FloatRect> Box() const; // caja del collider en el mundo: sigue posición y escala, sin giro
  };

  // Una entrada o una salida de un disparador, para las reglas del juego.
  struct TriggerEvent {
    int trigger = 0; // ID del objeto con la caja disparadora
    int other = 0; // ID del objeto con caja sólida que entró o salió
    bool entered = false;
    bool operator==(const TriggerEvent &) const = default;
  };

  // Sin animations, los componentes animation no crean animador (como en una vista detenida).
  explicit DocumentWorld(AnimationManager *animations = nullptr, AnimationGroup group = 0);
  ~DocumentWorld();
  DocumentWorld(const DocumentWorld &) = delete; // los comportamientos guardan referencias a este mundo
  DocumentWorld &operator=(const DocumentWorld &) = delete;

  // Registro explícito: el juego registra cada comportamiento con su nombre en su constructor.
  void Register(std::string name, std::vector<Parameter> parameters, Factory factory);
  const std::vector<Parameter> *Declaration(std::string_view name) const; // nullptr si no está registrado
  std::vector<std::string> Registered() const; // nombres en orden alfabético

  // Comportamientos desconocidos y parámetros que sobran, faltan o no valen; los que faltan son avisos.
  SceneDocument::Problems Check(const SceneDocument &document, const std::string &file) const;

  // Sustituye el nivel si Check no da errores y arranca sus comportamientos; si no, conserva el que había.
  bool Load(const SceneDocument &document, const std::string &file, SceneDocument::Problems &problems);
  void Clear(); // quita las instancias y sus animadores; el registro sigue
  bool Loaded() const { return loaded_; }

  // Una actualización en su orden fijo; rules son las reglas del juego, entre los disparadores y lo diferido.
  void Update(float deltaTime, const std::function<void()> &rules = {});

  Instance *Find(int id); // nullptr si no existe o ya se quitó
  const Instance *Find(int id) const;
  Instance *FindByName(std::string_view name); // la primera en el orden del nivel
  std::vector<Instance *> FindByMarker(std::string_view kind); // en el orden del nivel
  const std::vector<std::unique_ptr<Instance>> &Instances() const { return instances_; } // en el orden del nivel
  std::vector<const Instance *> DrawOrder() const; // capa, orden y posición en el nivel, sin las capas ocultas
  const Instance *PrimaryCamera() const; // la del componente camera primario, si lo hay
  const std::vector<TriggerEvent> &TriggerEvents() const { return events_; } // las de la última actualización
  const SceneDocument &Document() const { return document_; } // el nivel tal como se cargó

  // Cambios diferidos: dentro de Update se aplican al final, nunca en medio; fuera, en el acto.
  int Spawn(SceneDocument::Object prototype, SceneDocument::Problems &problems); // el ID nuevo, o 0 si no se puede crear
  // Un prefab entero de una vez, con ID nuevos: su raíz en position (del mundo, o de parent si se da) y sus hijos detrás.
  int SpawnPrefab(const SceneDocument &prefab, const std::string &file, SceneDocument::Vector position, std::optional<int> parent,
                  SceneDocument::Problems &problems); // el ID de su raíz, o 0 si no se crea ninguno
  void Destroy(int id); // el objeto y sus descendientes

  // Lo que un prefab pide además de Validate: un solo objeto raíz y ninguna cámara primaria, que es del nivel.
  static SceneDocument::Problems CheckPrefab(const SceneDocument &prefab, const std::string &file);
  void ChangeLevel(std::string name); // lo recoge la escena con TakeLevelChange
  std::optional<std::string> TakeLevelChange();

  // La escena prepara la presentación de cada instancia al crearla y la suelta al quitarla.
  void SetHooks(std::function<void(Instance &)> created, std::function<void(Instance &)> destroyed);

private:
  struct Entry {
    std::vector<Parameter> parameters;
    Factory factory;
  };

  AnimationManager *animations_;
  AnimationGroup group_;
  std::map<std::string, Entry, std::less<>> registry_;
  SceneDocument document_;
  bool loaded_ = false;
  std::vector<std::unique_ptr<Instance>> instances_;
  std::unordered_map<int, Instance *> index_; // ID -> instancia viva
  std::vector<std::unique_ptr<Instance>> pending_; // altas pedidas durante la actualización
  std::set<std::pair<int, int>> touching_; // pares (disparador, otro) que se solapaban en la última actualización
  std::vector<TriggerEvent> events_;
  std::optional<std::string> nextLevel_;
  std::function<void(Instance &)> created_;
  std::function<void(Instance &)> destroyed_;
  int nextId_ = 1; // IDs de ejecución: siguen al nextId del documento sin cambiarlo
  std::size_t nextOrder_ = 0;
  bool deferring_ = false; // dentro de Update o de los Start de una carga: altas y bajas esperan al final

  void CheckBehavior(const SceneDocument::Behavior &behavior, const std::string &field, const std::string &file,
                     SceneDocument::Problems &problems) const;
  Params Resolve(const SceneDocument::Behavior &behavior) const; // parámetros completos: los del documento y los por defecto
  std::unique_ptr<Instance> Create(SceneDocument::Object object); // copia del objeto y sus comportamientos
  void Animate(Instance &instance); // su animador, si tiene animation y sprite
  void Insert(std::unique_ptr<Instance> instance); // la añade al nivel, avisa a la escena y arranca sus comportamientos
  void RefreshTransforms();
  void Triggers();
  void ApplyDeferred();
  void Settle(); // ApplyDeferred fuera de una actualización
  void Remove(Instance &instance);
};
