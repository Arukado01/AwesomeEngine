#include "Editor/Levels/LevelEdit.h"

#include "Editor/Levels/LevelMath.h"
#include "Scene/Document/DocumentWorld.h"

#include <algorithm>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

namespace AeEditor::Levels {
  namespace {
    SceneDocument::Object *Find(SceneDocument &document, int id) { return document.Find(id); }

    std::ptrdiff_t IndexOf(const SceneDocument &document, int id) {
      const auto found = std::ranges::find(document.objects, id, &SceneDocument::Object::id);
      return found == document.objects.end() ? -1 : found - document.objects.begin();
    }

    bool Selected(const std::vector<int> &ids, int id) { return std::ranges::find(ids, id) != ids.end(); }

    // Las raíces de un conjunto: los que no tienen un antepasado en él, en orden de documento.
    std::vector<int> Roots(const SceneDocument &document, const std::vector<int> &ids) {
      std::vector<int> roots;
      for (const SceneDocument::Object &object : document.objects) {
        if (!Selected(ids, object.id)) {
          continue;
        }
        bool covered = false;
        std::unordered_set<int> seen;
        for (const SceneDocument::Object *at = object.parent ? document.Find(*object.parent) : nullptr; at && seen.insert(at->id).second;
             at = at->parent ? document.Find(*at->parent) : nullptr) {
          if (Selected(ids, at->id)) {
            covered = true;
            break;
          }
        }
        if (!covered) {
          roots.push_back(object.id);
        }
      }
      return roots;
    }
  } // namespace

  void LevelEdit::Reset(SceneDocument document) {
    document_ = std::move(document);
    state_ = nextState_++;
    undo_.clear();
    redo_.clear();
    undoObjects_ = 0;
    selection_.clear();
    previewing_ = false;
    before_ = {};
  }

  Outcome LevelEdit::Apply(std::string label, const Change &change) {
    Outcome outcome;
    if (previewing_) {
      outcome.reason = "a drag is in progress";
      return outcome;
    }
    SceneDocument next = document_;
    if (!change(next, outcome.reason)) {
      return outcome;
    }
    if (next == document_) {
      return outcome; // nada cambió: no hay orden que deshacer
    }
    outcome.problems = next.Validate();
    if (SceneDocument::HasErrors(outcome.problems)) {
      outcome.reason = "the level would not be valid";
      return outcome;
    }
    Push(std::move(label), std::move(document_), state_);
    redo_.clear();
    document_ = std::move(next);
    state_ = nextState_++;
    Prune();
    outcome.applied = true;
    return outcome;
  }

  void LevelEdit::Push(std::string label, SceneDocument previous, std::uint64_t previousState) {
    undoObjects_ += previous.objects.size();
    undo_.push_back({std::move(previous), previousState, std::move(label)});
    // Se olvidan las más antiguas; la última siempre se puede deshacer.
    while (undo_.size() > 1 && (undo_.size() > MAX_HISTORY || undoObjects_ > MAX_HISTORY_OBJECTS)) {
      undoObjects_ -= undo_.front().document.objects.size();
      undo_.pop_front();
    }
  }

  bool LevelEdit::Undo() {
    if (!CanUndo()) {
      return false;
    }
    Entry entry = std::move(undo_.back());
    undo_.pop_back();
    undoObjects_ -= entry.document.objects.size();
    redo_.push_back({std::move(document_), state_, entry.label});
    document_ = std::move(entry.document);
    state_ = entry.state;
    Prune();
    return true;
  }

  bool LevelEdit::Redo() {
    if (!CanRedo()) {
      return false;
    }
    Entry entry = std::move(redo_.back());
    redo_.pop_back();
    Push(entry.label, std::move(document_), state_);
    document_ = std::move(entry.document);
    state_ = entry.state;
    Prune();
    return true;
  }

  std::string LevelEdit::UndoLabel() const { return undo_.empty() ? std::string() : undo_.back().label; }

  std::string LevelEdit::RedoLabel() const { return redo_.empty() ? std::string() : redo_.back().label; }

  void LevelEdit::BeginPreview() {
    if (previewing_) {
      return;
    }
    before_ = {document_, state_, {}};
    previewing_ = true;
  }

  bool LevelEdit::Preview(const Change &change) {
    if (!previewing_) {
      return false;
    }
    // Siempre desde el documento de partida: el manipulador da valores absolutos y un paso rechazado no deja rastro.
    SceneDocument next = before_.document;
    std::string reason;
    if (!change(next, reason) || SceneDocument::HasErrors(next.Validate())) {
      return false;
    }
    if (next != document_) {
      document_ = std::move(next);
      state_ = nextState_++; // el contenido ya no es el de antes: el nivel se ve con cambios sin guardar
    }
    return true;
  }

  Outcome LevelEdit::CommitPreview(std::string label) {
    Outcome outcome;
    if (!previewing_) {
      return outcome;
    }
    previewing_ = false;
    if (document_ == before_.document) {
      state_ = before_.state; // un clic sin arrastre no es una orden
      before_ = {};
      return outcome;
    }
    outcome.problems = document_.Validate();
    Push(std::move(label), std::move(before_.document), before_.state);
    redo_.clear();
    state_ = nextState_++;
    before_ = {};
    Prune();
    outcome.applied = true;
    return outcome;
  }

  void LevelEdit::CancelPreview() {
    if (!previewing_) {
      return;
    }
    document_ = std::move(before_.document);
    state_ = before_.state;
    before_ = {};
    previewing_ = false;
    Prune();
  }

  bool LevelEdit::IsSelected(int id) const { return Selected(selection_, id); }

  void LevelEdit::Select(std::vector<int> ids) {
    selection_.clear();
    for (const int id : ids) {
      if (document_.Find(id) && !Selected(selection_, id)) {
        selection_.push_back(id);
      }
    }
  }

  void LevelEdit::AddToSelection(int id) {
    if (!document_.Find(id)) {
      return;
    }
    std::erase(selection_, id);
    selection_.push_back(id);
  }

  void LevelEdit::ToggleSelection(int id) {
    if (IsSelected(id)) {
      std::erase(selection_, id);
    } else {
      AddToSelection(id);
    }
  }

  std::vector<int> LevelEdit::SelectedRoots() const { return Roots(document_, selection_); }

  void LevelEdit::Prune() {
    std::erase_if(selection_, [this](int id) { return document_.Find(id) == nullptr; });
  }

  std::vector<int> LevelEdit::Subtree(const SceneDocument &document, int id) {
    std::unordered_set<int> members;
    if (document.Find(id)) {
      members.insert(id);
    }
    // Por rondas hasta que no entra nadie: no depende del orden del documento.
    for (bool grew = !members.empty(); grew;) {
      grew = false;
      for (const SceneDocument::Object &object : document.objects) {
        if (object.parent && members.contains(*object.parent) && members.insert(object.id).second) {
          grew = true;
        }
      }
    }
    std::vector<int> ordered;
    for (const SceneDocument::Object &object : document.objects) {
      if (members.contains(object.id)) {
        ordered.push_back(object.id);
      }
    }
    return ordered;
  }

  Outcome LevelEdit::Create(std::string name, std::string layer, std::optional<int> parent, SceneDocument::Vector worldPosition, int *created,
                            std::vector<SceneDocument::Component> components) {
    int id = 0;
    Outcome outcome = Apply("Create object", [&](SceneDocument &document, std::string &reason) {
      if (parent && !document.Find(*parent)) {
        reason = "the parent object does not exist";
        return false;
      }
      if (!document.FindLayer(layer)) {
        reason = "the level has no layer '" + layer + "'";
        return false;
      }
      id = document.AllocateId();
      if (id == 0) {
        reason = "the level has no object IDs left";
        return false;
      }
      SceneDocument::Object object;
      object.id = id;
      object.name = name;
      object.parent = parent;
      object.layer = layer;
      // Nace donde se pidió y sin giro ni escala propios: los de su padre.
      const Pose base = ParentPose(document, parent);
      object.transform = LocalFor(document, parent, {worldPosition, base.rotation, base.scale});
      object.components = components;
      document.objects.push_back(std::move(object));
      return true;
    });
    if (outcome) {
      Select({id});
      if (created) {
        *created = id;
      }
    }
    return outcome;
  }

  Outcome LevelEdit::Rename(int id, std::string name) {
    return Apply("Rename", [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *object = Find(document, id);
      if (!object) {
        reason = "the object does not exist";
        return false;
      }
      object->name = name;
      return true;
    });
  }

  Outcome LevelEdit::Delete(const std::vector<int> &ids) {
    return Apply("Delete", [&](SceneDocument &document, std::string &reason) {
      std::unordered_set<int> doomed;
      for (const int id : ids) {
        for (const int member : Subtree(document, id)) {
          doomed.insert(member);
        }
      }
      if (doomed.empty()) {
        reason = "there is nothing to delete";
        return false;
      }
      std::erase_if(document.objects, [&](const SceneDocument::Object &object) { return doomed.contains(object.id); });
      return true;
    });
  }

  Outcome LevelEdit::Duplicate(const std::vector<int> &ids) {
    std::vector<int> created;
    const std::vector<int> roots = Roots(document_, ids);
    Outcome outcome = Apply("Duplicate", [&](SceneDocument &document, std::string &reason) {
      created.clear();
      if (roots.empty()) {
        reason = "there is nothing to duplicate";
        return false;
      }
      for (const int root : roots) {
        const std::vector<int> members = Subtree(document, root);
        std::unordered_map<int, int> renamed;
        for (const int member : members) {
          const int id = document.AllocateId();
          if (id == 0) {
            reason = "the level has no object IDs left";
            return false;
          }
          renamed[member] = id;
        }
        std::vector<SceneDocument::Object> copies;
        std::ptrdiff_t last = -1;
        for (const int member : members) {
          SceneDocument::Object copy = *document.Find(member);
          last = std::max(last, IndexOf(document, member));
          copy.id = renamed.at(member);
          if (copy.parent && renamed.contains(*copy.parent)) {
            copy.parent = renamed.at(*copy.parent); // la raíz copiada conserva el padre del original
          }
          copies.push_back(std::move(copy));
        }
        // Las copias van justo después del original y de sus hijos.
        document.objects.insert(document.objects.begin() + last + 1, std::make_move_iterator(copies.begin()), std::make_move_iterator(copies.end()));
        created.push_back(renamed.at(root));
      }
      return true;
    });
    if (outcome) {
      Select(created);
    }
    return outcome;
  }

  Outcome LevelEdit::SetParent(int id, std::optional<int> parent) {
    return Apply("Change parent", [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *object = Find(document, id);
      if (!object) {
        reason = "the object does not exist";
        return false;
      }
      if (parent) {
        if (!document.Find(*parent)) {
          reason = "the new parent does not exist";
          return false;
        }
        const std::vector<int> members = Subtree(document, id);
        if (std::ranges::find(members, *parent) != members.end()) {
          reason = "an object cannot hang from itself or from one of its children";
          return false;
        }
      }
      if (object->parent == parent) {
        return true;
      }
      // La pose se mide con el padre de antes y se expresa en el nuevo: el objeto no se mueve en el mundo.
      const Pose world = WorldPose(document, id);
      object->transform = LocalFor(document, parent, world);
      object->parent = parent;
      return true;
    });
  }

  Outcome LevelEdit::MoveAmongSiblings(int id, int steps) {
    return Apply(steps < 0 ? "Move up" : "Move down", [&](SceneDocument &document, std::string &reason) {
      const std::ptrdiff_t index = IndexOf(document, id);
      if (index < 0) {
        reason = "the object does not exist";
        return false;
      }
      const std::optional<int> parent = document.objects[static_cast<std::size_t>(index)].parent;
      std::vector<std::ptrdiff_t> siblings;
      for (std::size_t i = 0; i < document.objects.size(); ++i) {
        if (document.objects[i].parent == parent) {
          siblings.push_back(static_cast<std::ptrdiff_t>(i));
        }
      }
      const auto at = std::ranges::find(siblings, index) - siblings.begin();
      const std::ptrdiff_t target = std::clamp<std::ptrdiff_t>(at + steps, 0, static_cast<std::ptrdiff_t>(siblings.size()) - 1);
      if (target == at) {
        return true;
      }
      SceneDocument::Object moving = std::move(document.objects[static_cast<std::size_t>(index)]);
      document.objects.erase(document.objects.begin() + index);
      const std::ptrdiff_t neighbour = siblings[static_cast<std::size_t>(target)] - (siblings[static_cast<std::size_t>(target)] > index ? 1 : 0);
      document.objects.insert(document.objects.begin() + (steps < 0 ? neighbour : neighbour + 1), std::move(moving));
      return true;
    });
  }

  Outcome LevelEdit::SetTransforms(const std::vector<std::pair<int, SceneDocument::Transform>> &transforms, std::string label) {
    return Apply(std::move(label), [&](SceneDocument &document, std::string &reason) {
      for (const auto &[id, transform] : transforms) {
        SceneDocument::Object *object = Find(document, id);
        if (!object) {
          reason = "the object does not exist";
          return false;
        }
        object->transform = transform;
      }
      return true;
    });
  }

  Outcome LevelEdit::ReplaceObject(const SceneDocument::Object &object, std::string label) {
    return Apply(std::move(label), [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *found = Find(document, object.id);
      if (!found) {
        reason = "the object does not exist";
        return false;
      }
      *found = object;
      return true;
    });
  }

  Outcome LevelEdit::AddComponent(int id, SceneDocument::Component component) {
    return Apply("Add component", [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *object = Find(document, id);
      if (!object) {
        reason = "the object does not exist";
        return false;
      }
      object->components.push_back(component);
      return true;
    });
  }

  Outcome LevelEdit::RemoveComponent(int id, std::size_t index) {
    return Apply("Remove component", [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *object = Find(document, id);
      if (!object || index >= object->components.size()) {
        reason = "the component does not exist";
        return false;
      }
      object->components.erase(object->components.begin() + static_cast<std::ptrdiff_t>(index));
      return true;
    });
  }

  Outcome LevelEdit::SetComponent(int id, std::size_t index, SceneDocument::Component component, std::string label) {
    return Apply(std::move(label), [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *object = Find(document, id);
      if (!object || index >= object->components.size()) {
        reason = "the component does not exist";
        return false;
      }
      object->components[index] = component;
      return true;
    });
  }

  bool LevelEdit::Copy(const std::vector<int> &ids, std::string project) {
    std::vector<SceneDocument::Object> copied;
    std::unordered_set<int> taken;
    for (const int root : Roots(document_, ids)) {
      for (const int member : Subtree(document_, root)) {
        if (taken.insert(member).second) {
          copied.push_back(*document_.Find(member));
        }
      }
    }
    if (copied.empty()) {
      return false;
    }
    clipboard_ = std::move(copied);
    clipboardProject_ = std::move(project);
    return true;
  }

  Outcome LevelEdit::Paste(const std::string &project, std::optional<int> parent) {
    std::vector<int> created;
    if (!CanPaste(project)) {
      Outcome refused;
      refused.reason = clipboard_.empty() ? "the clipboard is empty" : "the clipboard holds objects of another project";
      return refused;
    }
    Outcome outcome = Apply("Paste", [&](SceneDocument &document, std::string &reason) {
      created.clear();
      if (parent && !document.Find(*parent)) {
        reason = "the parent object does not exist";
        return false;
      }
      if (document.layers.empty()) {
        reason = "the level has no layers";
        return false;
      }
      std::unordered_map<int, int> renamed;
      for (const SceneDocument::Object &object : clipboard_) {
        const int id = document.AllocateId();
        if (id == 0) {
          reason = "the level has no object IDs left";
          return false;
        }
        renamed[object.id] = id;
      }
      for (SceneDocument::Object object : clipboard_) {
        const bool root = !object.parent || !renamed.contains(*object.parent);
        object.id = renamed.at(object.id);
        object.parent = root ? parent : std::optional<int>(renamed.at(*object.parent));
        // Otro nivel puede no tener su capa: va a la primera del nivel.
        if (!document.FindLayer(object.layer)) {
          object.layer = document.layers.front().id;
        }
        if (root) {
          created.push_back(object.id);
        }
        document.objects.push_back(std::move(object));
      }
      return true;
    });
    if (outcome) {
      Select(created);
    }
    return outcome;
  }

  std::optional<SceneDocument> LevelEdit::MakePrefab(int id, const std::string &name) const {
    if (!document_.Find(id)) {
      return std::nullopt;
    }
    // La raíz y, detrás de cada objeto, sus hijos en el orden del nivel: el archivo se lee de arriba abajo como un árbol.
    std::unordered_map<int, std::vector<int>> children;
    for (const SceneDocument::Object &object : document_.objects) {
      if (object.parent) {
        children[*object.parent].push_back(object.id);
      }
    }
    std::vector<int> order;
    for (std::vector<int> stack{id}; !stack.empty();) {
      const int at = stack.back();
      stack.pop_back();
      order.push_back(at);
      if (const auto kids = children.find(at); kids != children.end()) {
        stack.insert(stack.end(), kids->second.rbegin(), kids->second.rend());
      }
    }
    SceneDocument prefab;
    prefab.name = name;
    prefab.grid = document_.grid;
    std::unordered_map<int, int> ids;
    for (const int member : order) {
      ids[member] = static_cast<int>(ids.size()) + 1;
    }
    for (const int member : order) {
      SceneDocument::Object copy = *document_.Find(member);
      copy.id = ids.at(member);
      if (member == id) {
        // Se colocará donde se pida: la raíz queda en el origen, con el giro y la escala que tiene en el mundo.
        const Pose world = WorldPose(document_, id);
        copy.parent.reset();
        copy.transform = LocalFor(document_, std::nullopt, {{0, 0}, world.rotation, world.scale});
      } else {
        copy.parent = ids.at(*copy.parent);
      }
      prefab.objects.push_back(std::move(copy));
    }
    // Las capas que usan sus objetos, como están en el nivel.
    for (const SceneDocument::Layer &layer : document_.layers) {
      if (std::ranges::any_of(prefab.objects, [&layer](const SceneDocument::Object &object) { return object.layer == layer.id; })) {
        prefab.layers.push_back(layer);
      }
    }
    prefab.nextId = static_cast<int>(order.size()) + 1;
    return prefab;
  }

  Outcome LevelEdit::PlacePrefab(const SceneDocument &prefab, SceneDocument::Vector worldPosition, const std::string &layer, int *created) {
    int root = 0;
    Outcome outcome = Apply("Place prefab", [&](SceneDocument &document, std::string &reason) {
      if (SceneDocument::HasErrors(prefab.Validate()) || SceneDocument::HasErrors(DocumentWorld::CheckPrefab(prefab, {}))) {
        reason = "the prefab is not valid";
        return false;
      }
      if (document.layers.empty()) {
        reason = "the level has no layers";
        return false;
      }
      const std::string fallback = document.FindLayer(layer) ? layer : document.layers.front().id;
      std::unordered_map<int, int> ids;
      for (const SceneDocument::Object &object : prefab.objects) {
        const int id = document.AllocateId();
        if (id == 0) {
          reason = "the level has no object IDs left";
          return false;
        }
        ids[object.id] = id;
      }
      for (SceneDocument::Object object : prefab.objects) {
        object.id = ids.at(object.id);
        if (object.parent) {
          object.parent = ids.at(*object.parent);
        } else {
          object.transform.position = worldPosition;
          root = object.id;
        }
        if (!document.FindLayer(object.layer)) {
          object.layer = fallback;
        }
        document.objects.push_back(std::move(object));
      }
      return true;
    });
    if (outcome) {
      Select({root});
      if (created) {
        *created = root;
      }
    }
    return outcome;
  }

  std::vector<std::string> LevelEdit::LayersInDrawOrder() const {
    std::vector<std::size_t> indices(document_.layers.size());
    std::iota(indices.begin(), indices.end(), std::size_t{0});
    std::ranges::stable_sort(indices, [this](std::size_t a, std::size_t b) { return document_.layers[a].order < document_.layers[b].order; });
    std::vector<std::string> ids;
    for (const std::size_t index : indices) {
      ids.push_back(document_.layers[index].id);
    }
    return ids;
  }

  Outcome LevelEdit::AddLayer(std::string id) {
    return Apply("Add layer", [&](SceneDocument &document, std::string &reason) {
      if (!SceneDocument::IsKey(id)) {
        reason = "'" + id + "' is not a layer name: an ASCII letter and then letters, digits, '_', '-' or '.'";
        return false;
      }
      if (document.FindLayer(id)) {
        reason = "the level already has a layer called '" + id + "'";
        return false;
      }
      SceneDocument::Layer layer;
      layer.id = id;
      for (const SceneDocument::Layer &other : document.layers) {
        layer.order = std::max(layer.order, std::min(other.order + 10, SceneDocument::MAX_ORDER));
      }
      document.layers.push_back(std::move(layer));
      return true;
    });
  }

  Outcome LevelEdit::RenameLayer(const std::string &id, std::string name) {
    return Apply("Rename layer", [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Layer *layer = nullptr;
      for (SceneDocument::Layer &candidate : document.layers) {
        layer = candidate.id == id ? &candidate : layer;
      }
      if (!layer) {
        reason = "the level has no layer '" + id + "'";
        return false;
      }
      if (name == id) {
        return true;
      }
      if (!SceneDocument::IsKey(name)) {
        reason = "'" + name + "' is not a layer name: an ASCII letter and then letters, digits, '_', '-' or '.'";
        return false;
      }
      if (document.FindLayer(name)) {
        reason = "the level already has a layer called '" + name + "'";
        return false;
      }
      layer->id = name;
      for (SceneDocument::Object &object : document.objects) {
        if (object.layer == id) {
          object.layer = name;
        }
      }
      return true;
    });
  }

  Outcome LevelEdit::RemoveLayer(const std::string &id) {
    return Apply("Delete layer", [&](SceneDocument &document, std::string &reason) {
      if (!document.FindLayer(id)) {
        reason = "the level has no layer '" + id + "'";
        return false;
      }
      if (document.layers.size() == 1) {
        reason = "a level keeps at least one layer";
        return false;
      }
      if (std::ranges::any_of(document.objects, [&id](const SceneDocument::Object &object) { return object.layer == id; })) {
        reason = "the layer still has objects: move them to another layer or delete them first";
        return false;
      }
      std::erase_if(document.layers, [&id](const SceneDocument::Layer &layer) { return layer.id == id; });
      return true;
    });
  }

  Outcome LevelEdit::MoveLayer(const std::string &id, int steps) {
    return Apply("Move layer", [&](SceneDocument &document, std::string &reason) {
      std::vector<std::size_t> sorted(document.layers.size());
      std::iota(sorted.begin(), sorted.end(), std::size_t{0});
      std::ranges::stable_sort(sorted, [&document](std::size_t a, std::size_t b) { return document.layers[a].order < document.layers[b].order; });
      const auto at = std::ranges::find_if(sorted, [&](std::size_t index) { return document.layers[index].id == id; });
      if (at == sorted.end()) {
        reason = "the level has no layer '" + id + "'";
        return false;
      }
      const std::ptrdiff_t from = at - sorted.begin();
      const std::ptrdiff_t to = std::clamp<std::ptrdiff_t>(from + steps, 0, static_cast<std::ptrdiff_t>(sorted.size()) - 1);
      if (from == to) {
        return true;
      }
      // Los números de siempre en el orden nuevo; si alguno se repetía, todos de diez en diez para que el orden no dependa de empates.
      std::vector<int> values;
      for (const std::size_t index : sorted) {
        values.push_back(document.layers[index].order);
      }
      const std::size_t moving = sorted[static_cast<std::size_t>(from)];
      sorted.erase(sorted.begin() + from);
      sorted.insert(sorted.begin() + to, moving);
      const bool distinct = std::adjacent_find(values.begin(), values.end(), [](int a, int b) { return a >= b; }) == values.end();
      for (std::size_t n = 0; n < sorted.size(); ++n) {
        document.layers[sorted[n]].order = distinct ? values[n] : std::min(static_cast<int>(n) * 10, SceneDocument::MAX_ORDER);
      }
      return true;
    });
  }

  Outcome LevelEdit::SetLayerVisible(const std::string &id, bool visible) {
    return Apply(visible ? "Show layer" : "Hide layer", [&](SceneDocument &document, std::string &reason) {
      for (SceneDocument::Layer &layer : document.layers) {
        if (layer.id == id) {
          layer.visible = visible;
          return true;
        }
      }
      reason = "the level has no layer '" + id + "'";
      return false;
    });
  }

  Outcome LevelEdit::SetLayerLocked(const std::string &id, bool locked) {
    return Apply(locked ? "Lock layer" : "Unlock layer", [&](SceneDocument &document, std::string &reason) {
      for (SceneDocument::Layer &layer : document.layers) {
        if (layer.id == id) {
          layer.locked = locked;
          return true;
        }
      }
      reason = "the level has no layer '" + id + "'";
      return false;
    });
  }

  Outcome LevelEdit::MakePrimaryCamera(int id) {
    return Apply("Make primary camera", [&](SceneDocument &document, std::string &reason) {
      SceneDocument::Object *object = Find(document, id);
      if (!object || !object->Find<SceneDocument::Camera>()) {
        reason = "the object has no camera";
        return false;
      }
      for (SceneDocument::Object &other : document.objects) {
        for (SceneDocument::Component &component : other.components) {
          if (auto *camera = std::get_if<SceneDocument::Camera>(&component)) {
            camera->primary = false;
          }
        }
      }
      object->Find<SceneDocument::Camera>()->primary = true;
      return true;
    });
  }
} // namespace AeEditor::Levels
