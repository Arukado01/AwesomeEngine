#include "Scene/Document/DocumentWorld.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace {
  using Problems = SceneDocument::Problems;
  using Type = DocumentWorld::ParameterType;

  constexpr std::size_t MAX_SPAWNS = 4096; // altas encadenadas en una sola actualización: más es un bucle sin fin

  void Report(Problems &problems, std::string code, const std::string &file, std::string field, std::string detail, bool warning = false) {
    problems.push_back({std::move(code), file, std::move(field), std::move(detail), warning});
  }

  std::string ComponentField(std::size_t object, std::size_t component) {
    return "objects[" + std::to_string(object) + "].components[" + std::to_string(component) + "]";
  }

  std::string_view Expected(Type type) {
    switch (type) {
    case Type::Number:
      return "a number";
    case Type::Integer:
      return "an integer";
    case Type::Bool:
      return "true or false";
    case Type::Text:
      return "a text";
    }
    return "";
  }

  // El valor es del tipo declarado; un Integer es un número sin decimales.
  bool Matches(const SceneDocument::Value &value, Type type) {
    switch (type) {
    case Type::Number:
      return std::holds_alternative<double>(value);
    case Type::Integer:
      return std::holds_alternative<double>(value) && std::trunc(std::get<double>(value)) == std::get<double>(value);
    case Type::Bool:
      return std::holds_alternative<bool>(value);
    case Type::Text:
      return std::holds_alternative<std::string>(value);
    }
    return false;
  }

  // Como lo escribe el documento: un número entero sin decimales.
  std::string Show(const SceneDocument::Value &value) {
    if (const bool *flag = std::get_if<bool>(&value)) {
      return *flag ? "true" : "false";
    }
    if (const double *number = std::get_if<double>(&value)) {
      if (std::trunc(*number) == *number && std::fabs(*number) < 1e15) {
        return std::to_string(static_cast<long long>(*number));
      }
      return nlohmann::json(*number).dump();
    }
    return nlohmann::json(std::get<std::string>(value)).dump();
  }

  // Transformación local como la compone SFML: posición, giro y escala.
  sf::Transform Local(const SceneDocument::Transform &transform) {
    sf::Transform local;
    local.translate({static_cast<float>(transform.position[0]), static_cast<float>(transform.position[1])});
    local.rotate(sf::degrees(static_cast<float>(transform.rotation)));
    local.scale({static_cast<float>(transform.scale[0]), static_cast<float>(transform.scale[1])});
    return local;
  }
} // namespace

std::optional<sf::FloatRect> DocumentWorld::Instance::Box() const {
  const auto *collider = object.Find<SceneDocument::Collider>();
  if (!collider) {
    return std::nullopt;
  }
  const sf::Vector2f origin = Position();
  float left = origin.x + static_cast<float>(collider->box[0]) * worldScale.x;
  float top = origin.y + static_cast<float>(collider->box[1]) * worldScale.y;
  float width = static_cast<float>(collider->box[2]) * worldScale.x;
  float height = static_cast<float>(collider->box[3]) * worldScale.y;
  // Una escala negativa refleja la caja: se normaliza para que el ancho y el alto sean positivos.
  if (width < 0) {
    left += width;
    width = -width;
  }
  if (height < 0) {
    top += height;
    height = -height;
  }
  return sf::FloatRect({left, top}, {width, height});
}

DocumentWorld::DocumentWorld(AnimationManager *animations, AnimationGroup group) : animations_(animations), group_(group) {}

// Sin avisos ni animadores: al destruirse el mundo, el gestor de animaciones puede no existir ya.
DocumentWorld::~DocumentWorld() = default;

void DocumentWorld::Register(std::string name, std::vector<Parameter> parameters, Factory factory) {
  if (!SceneDocument::IsKey(name)) {
    throw std::invalid_argument("behavior name '" + name + "' must start with an ASCII letter and use letters, digits, '_', '-' or '.'");
  }
  if (registry_.contains(name)) {
    throw std::invalid_argument("behavior '" + name + "' is registered twice");
  }
  if (!factory) {
    throw std::invalid_argument("behavior '" + name + "' has no factory");
  }
  std::set<std::string, std::less<>> seen;
  for (const Parameter &parameter : parameters) {
    if (!SceneDocument::IsKey(parameter.name) || !seen.insert(parameter.name).second) {
      throw std::invalid_argument("behavior '" + name + "' declares an invalid or repeated parameter '" + parameter.name + "'");
    }
    if (!Matches(parameter.fallback, parameter.type)) {
      throw std::invalid_argument("parameter '" + parameter.name + "' of '" + name + "' has a default value that is not " +
                                  std::string(Expected(parameter.type)));
    }
  }
  registry_.emplace(std::move(name), Entry{std::move(parameters), std::move(factory)});
}

const std::vector<DocumentWorld::Parameter> *DocumentWorld::Declaration(std::string_view name) const {
  const auto found = registry_.find(name);
  return found == registry_.end() ? nullptr : &found->second.parameters;
}

std::vector<std::string> DocumentWorld::Registered() const {
  std::vector<std::string> names;
  for (const auto &[name, entry] : registry_) {
    names.push_back(name);
  }
  return names;
}

void DocumentWorld::CheckBehavior(const SceneDocument::Behavior &behavior, const std::string &field, const std::string &file,
                                  Problems &problems) const {
  const auto entry = registry_.find(behavior.id);
  if (entry == registry_.end()) {
    std::string names;
    for (const auto &[name, unused] : registry_) {
      names += (names.empty() ? "" : ", ") + name;
    }
    Report(problems, "unknown-behavior", file, field + ".id",
           "'" + behavior.id + "' is not registered by this project" + (names.empty() ? " (it registers none)" : " (it registers " + names + ")"));
    return;
  }
  const std::vector<Parameter> &parameters = entry->second.parameters;
  for (const auto &[name, value] : behavior.params) {
    const std::string at = field + ".params." + name;
    const auto declared = std::ranges::find(parameters, name, &Parameter::name);
    if (declared == parameters.end()) {
      Report(problems, "unknown-parameter", file, at, "is not a parameter of '" + behavior.id + "'");
    } else if (!Matches(value, declared->type)) {
      Report(problems, "invalid-parameter", file, at, "must be " + std::string(Expected(declared->type)));
    } else if (const double *number = std::get_if<double>(&value); number && !(*number >= declared->minimum && *number <= declared->maximum)) {
      Report(problems, "out-of-range", file, at, "must be between " + Show(declared->minimum) + " and " + Show(declared->maximum));
    }
  }
  for (const Parameter &parameter : parameters) {
    if (!behavior.params.contains(parameter.name)) {
      Report(problems, "missing-parameter", file, field + ".params." + parameter.name,
             "is not in the document, so it takes its default value " + Show(parameter.fallback), true);
    }
  }
}

SceneDocument::Problems DocumentWorld::Check(const SceneDocument &document, const std::string &file) const {
  Problems problems;
  for (std::size_t i = 0; i < document.objects.size(); ++i) {
    const auto &components = document.objects[i].components;
    for (std::size_t k = 0; k < components.size(); ++k) {
      if (const auto *behavior = std::get_if<SceneDocument::Behavior>(&components[k])) {
        CheckBehavior(*behavior, ComponentField(i, k), file, problems);
      }
    }
  }
  return problems;
}

DocumentWorld::Params DocumentWorld::Resolve(const SceneDocument::Behavior &behavior) const {
  Params params;
  for (const Parameter &parameter : registry_.at(behavior.id).parameters) {
    const auto given = behavior.params.find(parameter.name);
    params.emplace(parameter.name, given != behavior.params.end() ? given->second : parameter.fallback);
  }
  return params;
}

std::unique_ptr<DocumentWorld::Instance> DocumentWorld::Create(SceneDocument::Object object) {
  auto instance = std::make_unique<Instance>();
  instance->object = std::move(object);
  instance->order = nextOrder_++;
  for (const SceneDocument::Component &component : instance->object.components) {
    if (const auto *behavior = std::get_if<SceneDocument::Behavior>(&component)) {
      if (std::unique_ptr<Behavior> created = registry_.at(behavior->id).factory(Resolve(*behavior))) {
        instance->behaviors.push_back(std::move(created));
      }
    }
  }
  return instance;
}

// El animador nace cuando la instancia entra en el nivel: una alta pendiente no tiene ninguno que soltar.
void DocumentWorld::Animate(Instance &instance) {
  const auto *animation = instance.object.Find<SceneDocument::Animation>();
  if (!animations_ || !animation || !instance.object.Find<SceneDocument::Sprite>()) {
    return;
  }
  instance.animation = animations_->Create(group_);
  animations_->Configure(instance.animation, {animation->first, animation->frames, static_cast<float>(animation->fps)},
                         animation->mode == SceneDocument::Playback::Once ? SpritePlaybackMode::Once : SpritePlaybackMode::Loop);
  if (!animation->autoplay) {
    animations_->SetPaused(instance.animation, true);
  }
}

bool DocumentWorld::Load(const SceneDocument &document, const std::string &file, Problems &problems) {
  Problems checks = Check(document, file);
  const bool valid = !SceneDocument::HasErrors(checks);
  problems.insert(problems.end(), std::make_move_iterator(checks.begin()), std::make_move_iterator(checks.end()));
  if (!valid) {
    return false;
  }
  Clear();
  document_ = document;
  loaded_ = true;
  nextId_ = document.nextId;
  // Primero todas las instancias: un comportamiento encuentra a las demás al arrancar.
  for (const SceneDocument::Object &object : document.objects) {
    std::unique_ptr<Instance> instance = Create(object);
    index_.emplace(instance->Id(), instance.get());
    instances_.push_back(std::move(instance));
  }
  RefreshTransforms();
  deferring_ = true; // lo que pidan los Start se aplica después, sin tocar la lista que se recorre
  for (const auto &instance : instances_) {
    Animate(*instance);
    if (created_) {
      created_(*instance);
    }
  }
  for (const auto &instance : instances_) {
    for (const auto &behavior : instance->behaviors) {
      behavior->Start(*this, *instance);
    }
  }
  ApplyDeferred();
  deferring_ = false;
  return true;
}

void DocumentWorld::Clear() {
  for (const auto &instance : instances_) {
    Remove(*instance);
  }
  instances_.clear();
  pending_.clear();
  index_.clear();
  touching_.clear();
  events_.clear();
  nextLevel_.reset();
  document_ = {};
  loaded_ = false;
  nextOrder_ = 0;
}

void DocumentWorld::Update(float deltaTime, const std::function<void()> &rules) {
  events_.clear();
  if (!loaded_) {
    return;
  }
  deferring_ = true;
  // 1. Comportamientos en el orden del nivel; las altas de este paso esperan al final.
  for (std::size_t i = 0; i < instances_.size(); ++i) {
    Instance &instance = *instances_[i];
    for (std::size_t b = 0; b < instance.behaviors.size() && !instance.destroying; ++b) {
      instance.behaviors[b]->Update(*this, instance, deltaTime);
    }
  }
  RefreshTransforms();
  // 2. Un único avance del grupo de animación.
  if (animations_) {
    animations_->AdvanceGroup(group_, deltaTime);
  }
  // 3. Entradas y salidas de disparadores, una sola vez cada una.
  Triggers();
  // 4. Reglas del juego.
  if (rules) {
    rules();
  }
  // 5. Altas y bajas diferidas; el cambio de nivel lo recoge la escena.
  ApplyDeferred();
  deferring_ = false;
}

DocumentWorld::Instance *DocumentWorld::Find(int id) {
  const auto found = index_.find(id);
  return found == index_.end() ? nullptr : found->second;
}

const DocumentWorld::Instance *DocumentWorld::Find(int id) const {
  const auto found = index_.find(id);
  return found == index_.end() ? nullptr : found->second;
}

DocumentWorld::Instance *DocumentWorld::FindByName(std::string_view name) {
  const auto found = std::ranges::find_if(instances_, [&](const auto &instance) { return instance->object.name == name; });
  return found == instances_.end() ? nullptr : found->get();
}

std::vector<DocumentWorld::Instance *> DocumentWorld::FindByMarker(std::string_view kind) {
  std::vector<Instance *> found;
  for (const auto &instance : instances_) {
    if (const auto *marker = instance->object.Find<SceneDocument::Marker>(); marker && marker->kind == kind) {
      found.push_back(instance.get());
    }
  }
  return found;
}

std::vector<const DocumentWorld::Instance *> DocumentWorld::DrawOrder() const {
  std::vector<const Instance *> order;
  std::vector<int> layerOrder;
  for (const auto &instance : instances_) {
    const SceneDocument::Layer *layer = document_.FindLayer(instance->object.layer);
    if (instance->destroying || (layer && !layer->visible)) {
      continue;
    }
    order.push_back(instance.get());
  }
  // Ordenación estable: en un empate queda la posición en el nivel (la del documento y, después, la de creación).
  std::ranges::stable_sort(order, [&](const Instance *a, const Instance *b) {
    const SceneDocument::Layer *left = document_.FindLayer(a->object.layer);
    const SceneDocument::Layer *right = document_.FindLayer(b->object.layer);
    const int leftOrder = left ? left->order : 0;
    const int rightOrder = right ? right->order : 0;
    if (leftOrder != rightOrder) {
      return leftOrder < rightOrder;
    }
    return a->object.order < b->object.order;
  });
  return order;
}

const DocumentWorld::Instance *DocumentWorld::PrimaryCamera() const {
  for (const auto &instance : instances_) {
    if (const auto *camera = instance->object.Find<SceneDocument::Camera>(); camera && camera->primary && !instance->destroying) {
      return instance.get();
    }
  }
  return nullptr;
}

int DocumentWorld::Spawn(SceneDocument::Object prototype, Problems &problems) {
  if (!loaded_) {
    Report(problems, "no-level", "", "", "there is no level to add the object to");
    return 0;
  }
  if (nextId_ < 1 || nextId_ > SceneDocument::MAX_ID) {
    Report(problems, "ids-exhausted", "", "", "the level has no object IDs left");
    return 0;
  }
  prototype.id = nextId_;
  // Las reglas del formato, con las capas del nivel; el padre se busca entre las instancias vivas.
  SceneDocument probe;
  probe.name = document_.name;
  probe.grid = document_.grid;
  probe.layers = document_.layers;
  probe.nextId = prototype.id + 1;
  probe.objects.push_back(prototype);
  probe.objects.back().parent.reset();
  Problems found = probe.Validate();
  if (prototype.parent) {
    const Instance *parent = Find(*prototype.parent);
    if (!parent || parent->destroying) {
      Report(found, "unknown-parent", "", "objects[0].parent", "names object " + std::to_string(*prototype.parent) + ", which is not in the level");
    }
  }
  for (std::size_t k = 0; k < prototype.components.size(); ++k) {
    if (const auto *behavior = std::get_if<SceneDocument::Behavior>(&prototype.components[k])) {
      CheckBehavior(*behavior, ComponentField(0, k), "", found);
    }
  }
  const bool valid = !SceneDocument::HasErrors(found);
  problems.insert(problems.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
  if (!valid) {
    return 0;
  }
  const int id = nextId_++;
  pending_.push_back(Create(std::move(prototype)));
  if (!deferring_) {
    Settle();
  }
  return id;
}

void DocumentWorld::Destroy(int id) {
  std::unordered_set<int> doomed;
  if (std::ranges::any_of(pending_, [id](const auto &instance) { return instance->Id() == id; })) {
    doomed.insert(id); // una alta que todavía no entró en el nivel se descarta sin más
  } else if (Find(id)) {
    // El objeto y todos sus descendientes; la subida tiene tope por si el árbol estuviera roto.
    for (const auto &instance : instances_) {
      const Instance *at = instance.get();
      for (std::size_t steps = 0; at && steps <= instances_.size(); ++steps) {
        if (at->Id() == id) {
          instance->destroying = true;
          break;
        }
        at = at->object.parent ? Find(*at->object.parent) : nullptr;
      }
      if (instance->destroying) {
        doomed.insert(instance->Id());
      }
    }
  } else {
    return;
  }
  // Las altas que esperan bajo lo que se quita se van con ello: un prefab recién creado no deja hijos sueltos.
  for (bool grew = true; grew;) {
    grew = false;
    for (const auto &waiting : pending_) {
      if (waiting->object.parent && doomed.contains(*waiting->object.parent) && doomed.insert(waiting->Id()).second) {
        grew = true;
      }
    }
  }
  std::erase_if(pending_, [&doomed](const auto &waiting) { return doomed.contains(waiting->Id()); });
  if (!deferring_) {
    Settle();
  }
}

SceneDocument::Problems DocumentWorld::CheckPrefab(const SceneDocument &prefab, const std::string &file) {
  Problems problems;
  std::size_t roots = 0;
  for (std::size_t i = 0; i < prefab.objects.size(); ++i) {
    const SceneDocument::Object &object = prefab.objects[i];
    roots += object.parent ? 0 : 1;
    for (std::size_t k = 0; k < object.components.size(); ++k) {
      if (const auto *camera = std::get_if<SceneDocument::Camera>(&object.components[k]); camera && camera->primary) {
        Report(problems, "prefab-primary-camera", file, ComponentField(i, k) + ".primary", "is the primary camera, which belongs to a level, not to a prefab");
      }
    }
  }
  if (roots != 1) {
    Report(problems, "prefab-roots", file, "objects", "a prefab holds one root object with its children, and this one has " + std::to_string(roots));
  }
  return problems;
}

int DocumentWorld::SpawnPrefab(const SceneDocument &prefab, const std::string &file, SceneDocument::Vector position, std::optional<int> parent,
                               Problems &problems) {
  if (!loaded_) {
    Report(problems, "no-level", file, "", "there is no level to add the prefab to");
    return 0;
  }
  // Lo que llega de fuera se comprueba entero: un documento válido con las reglas de prefab.
  Problems found = prefab.Validate(file);
  Problems rules = CheckPrefab(prefab, file);
  found.insert(found.end(), std::make_move_iterator(rules.begin()), std::make_move_iterator(rules.end()));
  if (SceneDocument::HasErrors(found)) {
    problems.insert(problems.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    return 0;
  }
  if (document_.layers.empty()) {
    Report(problems, "no-layers", file, "", "the level has no layers to put the prefab in");
    return 0;
  }
  if (parent) {
    const Instance *owner = Find(*parent);
    if (!owner || owner->destroying) {
      Report(found, "unknown-parent", file, "", "names object " + std::to_string(*parent) + ", which is not in the level");
    }
  }
  if (!std::isfinite(position[0]) || !std::isfinite(position[1]) || std::fabs(position[0]) > SceneDocument::MAX_COORDINATE ||
      std::fabs(position[1]) > SceneDocument::MAX_COORDINATE) {
    Report(found, "out-of-range", file, "", "the position is outside the level coordinates");
  }
  // Primero los padres: la raíz y, detrás de cada objeto, sus hijos en el orden del prefab.
  std::unordered_map<int, std::vector<std::size_t>> children;
  std::size_t root = 0;
  for (std::size_t i = 0; i < prefab.objects.size(); ++i) {
    if (prefab.objects[i].parent) {
      children[*prefab.objects[i].parent].push_back(i);
    } else {
      root = i;
    }
  }
  std::vector<std::size_t> order;
  for (std::vector<std::size_t> stack{root}; !stack.empty();) {
    const std::size_t at = stack.back();
    stack.pop_back();
    order.push_back(at);
    if (const auto kids = children.find(prefab.objects[at].id); kids != children.end()) {
      stack.insert(stack.end(), kids->second.rbegin(), kids->second.rend());
    }
  }
  if (order.size() != prefab.objects.size()) {
    Report(found, "prefab-roots", file, "objects", "some objects do not hang from the root object");
  }
  const long long last = static_cast<long long>(nextId_) + static_cast<long long>(order.size()) - 1;
  if (nextId_ < 1 || last > SceneDocument::MAX_ID) {
    Report(found, "ids-exhausted", file, "", "the level has no object IDs left");
  }
  if (SceneDocument::HasErrors(found)) {
    problems.insert(problems.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    return 0;
  }
  std::unordered_map<int, int> ids;
  for (std::size_t n = 0; n < order.size(); ++n) {
    ids[prefab.objects[order[n]].id] = nextId_ + static_cast<int>(n);
  }
  std::vector<SceneDocument::Object> objects;
  for (const std::size_t index : order) {
    SceneDocument::Object object = prefab.objects[index];
    const std::string field = "objects[" + std::to_string(index) + "]";
    object.id = ids.at(object.id);
    if (object.parent) {
      object.parent = ids.at(*object.parent);
    } else {
      object.parent = parent;
      object.transform.position = position;
    }
    // Una capa que el nivel no tiene: la primera del nivel, como al pegar en el editor.
    if (!document_.FindLayer(object.layer)) {
      Report(found, "unknown-layer", file, field + ".layer",
             "names layer '" + object.layer + "', which the level does not declare; the object goes to '" + document_.layers.front().id + "'", true);
      object.layer = document_.layers.front().id;
    }
    for (std::size_t k = 0; k < object.components.size(); ++k) {
      if (const auto *behavior = std::get_if<SceneDocument::Behavior>(&object.components[k])) {
        CheckBehavior(*behavior, ComponentField(index, k), file, found);
      }
    }
    objects.push_back(std::move(object));
  }
  const bool valid = !SceneDocument::HasErrors(found);
  problems.insert(problems.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
  if (!valid) {
    return 0; // todo o nada: un comportamiento desconocido no deja medio prefab
  }
  const int id = nextId_;
  nextId_ += static_cast<int>(objects.size());
  for (SceneDocument::Object &object : objects) {
    pending_.push_back(Create(std::move(object)));
  }
  if (!deferring_) {
    Settle();
  }
  return id;
}

void DocumentWorld::ChangeLevel(std::string name) { nextLevel_ = std::move(name); }

std::optional<std::string> DocumentWorld::TakeLevelChange() { return std::exchange(nextLevel_, std::nullopt); }

void DocumentWorld::SetHooks(std::function<void(Instance &)> created, std::function<void(Instance &)> destroyed) {
  created_ = std::move(created);
  destroyed_ = std::move(destroyed);
}

void DocumentWorld::Insert(std::unique_ptr<Instance> instance) {
  Instance &added = *instance;
  index_.emplace(added.Id(), &added);
  instances_.push_back(std::move(instance));
  RefreshTransforms();
  Animate(added);
  if (created_) {
    created_(added);
  }
  for (const auto &behavior : added.behaviors) {
    behavior->Start(*this, added);
  }
}

void DocumentWorld::RefreshTransforms() {
  // Un padre se compone antes que sus hijos; cada instancia, una vez por pasada.
  std::unordered_set<const Instance *> done;
  std::vector<Instance *> chain;
  for (const auto &instance : instances_) {
    chain.clear();
    for (Instance *at = instance.get(); at && !done.contains(at) && chain.size() <= instances_.size();) {
      chain.push_back(at);
      at = at->object.parent ? Find(*at->object.parent) : nullptr;
    }
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
      Instance &current = **it;
      const Instance *parent = current.object.parent ? Find(*current.object.parent) : nullptr;
      const sf::Transform base = parent ? parent->world : sf::Transform::Identity;
      const sf::Vector2f scale = parent ? parent->worldScale : sf::Vector2f(1, 1);
      current.world = base * Local(current.object.transform);
      current.worldScale = {scale.x * static_cast<float>(current.object.transform.scale[0]),
                            scale.y * static_cast<float>(current.object.transform.scale[1])};
      done.insert(&current);
    }
  }
}

void DocumentWorld::Triggers() {
  std::vector<std::pair<Instance *, sf::FloatRect>> triggers;
  std::vector<std::pair<Instance *, sf::FloatRect>> bodies;
  for (const auto &instance : instances_) {
    const auto *collider = instance->object.Find<SceneDocument::Collider>();
    const std::optional<sf::FloatRect> box = instance->Box();
    if (!collider || !box || instance->destroying) {
      continue;
    }
    (collider->trigger ? triggers : bodies).emplace_back(instance.get(), *box);
  }
  // Un disparador nota las cajas sólidas que se solapan con la suya; dos disparadores no se notan entre sí.
  std::set<std::pair<int, int>> now;
  for (const auto &[trigger, triggerBox] : triggers) {
    for (const auto &[body, bodyBox] : bodies) {
      if (triggerBox.findIntersection(bodyBox)) {
        now.emplace(trigger->Id(), body->Id());
      }
    }
  }
  const auto deliver = [&](const std::pair<int, int> &pair, bool entered) {
    Instance *trigger = Find(pair.first);
    Instance *body = Find(pair.second);
    if (!trigger || !body) {
      return;
    }
    events_.push_back({pair.first, pair.second, entered});
    for (const auto &[self, other] : {std::pair{trigger, body}, std::pair{body, trigger}}) {
      for (std::size_t b = 0; b < self->behaviors.size() && !self->destroying; ++b) {
        entered ? self->behaviors[b]->OnTriggerEnter(*this, *self, *other) : self->behaviors[b]->OnTriggerExit(*this, *self, *other);
      }
    }
  };
  // Primero las salidas y después las entradas, cada grupo en orden de IDs: el mismo nivel da siempre la misma secuencia.
  for (const auto &pair : touching_) {
    if (!now.contains(pair)) {
      deliver(pair, false);
    }
  }
  for (const auto &pair : now) {
    if (!touching_.contains(pair)) {
      deliver(pair, true);
    }
  }
  touching_ = std::move(now);
}

// Bajas y altas por rondas hasta que no queda nada: lo que pidan los Start de las altas también entra, con un tope.
void DocumentWorld::ApplyDeferred() {
  for (std::size_t round = 0; round < MAX_SPAWNS; ++round) {
    const bool removing = std::ranges::any_of(instances_, [](const auto &instance) { return instance->destroying; });
    if (!removing && pending_.empty()) {
      return;
    }
    // Bajas: se avisa a la escena, se suelta su animador y se olvidan sus pares de disparador, sin entregar salidas.
    if (removing) {
      for (const auto &instance : instances_) {
        if (instance->destroying) {
          Remove(*instance);
        }
      }
      std::erase_if(touching_, [this](const auto &pair) { return !Find(pair.first) || !Find(pair.second); });
      std::erase_if(instances_, [](const auto &instance) { return instance->destroying; });
    }
    // Altas, una por ronda y en el orden en que se pidieron.
    if (!pending_.empty()) {
      std::unique_ptr<Instance> instance = std::move(pending_.front());
      pending_.erase(pending_.begin());
      Insert(std::move(instance));
    }
  }
  pending_.clear();
}

// Fuera de una actualización lo pedido se aplica en el acto; lo que pidan los Start de esas altas espera a su ronda.
void DocumentWorld::Settle() {
  deferring_ = true;
  ApplyDeferred();
  deferring_ = false;
}

void DocumentWorld::Remove(Instance &instance) {
  if (destroyed_) {
    destroyed_(instance);
  }
  if (animations_ && instance.animation != INVALID_ANIMATION) {
    animations_->Remove(instance.animation);
    instance.animation = INVALID_ANIMATION;
  }
  index_.erase(instance.Id());
}
