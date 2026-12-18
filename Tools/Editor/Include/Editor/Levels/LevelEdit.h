#pragma once

#include "Scene/Document/SceneDocument.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// El nivel en edición, sin ventana: el documento, sus órdenes con deshacer y rehacer, la selección y el portapapeles.
// Cada orden trabaja sobre una copia y solo entra si el documento sigue siendo válido: lo que hay siempre se puede guardar.
namespace AeEditor::Levels {
  // Cómo terminó una orden.
  struct Outcome {
    bool applied = false; // el documento cambió y la orden entró en el historial
    std::string reason; // por qué no se aplicó, en inglés como el registro; vacío si no cambiaba nada
    SceneDocument::Problems problems; // los errores de validación que la impidieron, o los avisos que deja

    explicit operator bool() const { return applied; }
  };

  // Una orden: cambia el documento que recibe; devuelve false con la causa si no se puede hacer.
  using Change = std::function<bool(SceneDocument &document, std::string &reason)>;

  class LevelEdit {
  public:
    static constexpr std::size_t MAX_HISTORY = 200; // órdenes que se pueden deshacer
    static constexpr std::size_t MAX_HISTORY_OBJECTS = 2000000; // objetos guardados en todo el historial: acota la memoria

    void Reset(SceneDocument document); // otro nivel: sin historial, selección ni arrastre a medias
    const SceneDocument &Document() const { return document_; }
    std::uint64_t State() const { return state_; } // identifica el contenido: deshacer hasta un estado devuelve su número

    Outcome Apply(std::string label, const Change &change);

    bool CanUndo() const { return !undo_.empty() && !previewing_; }
    bool CanRedo() const { return !redo_.empty() && !previewing_; }
    bool Undo();
    bool Redo();
    std::string UndoLabel() const; // la orden que desharía Undo; vacío si no hay
    std::string RedoLabel() const;
    std::size_t UndoCount() const { return undo_.size(); }
    std::size_t RedoCount() const { return redo_.size(); }

    // Arrastre con un manipulador: el documento cambia en vivo y al soltar queda una sola orden.
    void BeginPreview();
    bool Preview(const Change &change); // false: el cambio dejaría el documento inválido y se ignora
    Outcome CommitPreview(std::string label);
    void CancelPreview(); // vuelve al documento de antes del arrastre
    bool Previewing() const { return previewing_; }

    // Selección: no entra en el historial; tras cada cambio pierde los objetos que ya no existen.
    const std::vector<int> &Selection() const { return selection_; }
    int Primary() const { return selection_.empty() ? 0 : selection_.back(); } // el último elegido; 0 si no hay
    bool IsSelected(int id) const;
    void Select(std::vector<int> ids); // sustituye la selección; el último es el principal
    void AddToSelection(int id); // pasa a ser el principal
    void ToggleSelection(int id);
    void ClearSelection() { selection_.clear(); }
    std::vector<int> SelectedRoots() const; // los seleccionados sin un antepasado seleccionado, en orden de documento

    // Órdenes del editor: cada una es una entrada del historial.
    Outcome Create(std::string name, std::string layer, std::optional<int> parent, SceneDocument::Vector worldPosition, int *created = nullptr,
                   std::vector<SceneDocument::Component> components = {});
    Outcome Rename(int id, std::string name);
    Outcome Delete(const std::vector<int> &ids); // con todos sus descendientes
    Outcome Duplicate(const std::vector<int> &ids); // cada raíz con sus hijos, con ID nuevos y junto al original; quedan seleccionados
    Outcome SetParent(int id, std::optional<int> parent); // conserva dónde está en el mundo
    Outcome MoveAmongSiblings(int id, int steps); // cambia su posición en el documento entre los hijos de su padre
    Outcome SetTransforms(const std::vector<std::pair<int, SceneDocument::Transform>> &transforms, std::string label);
    Outcome ReplaceObject(const SceneDocument::Object &object, std::string label); // inspector: nombre, capa, orden y componentes
    Outcome AddComponent(int id, SceneDocument::Component component);
    Outcome RemoveComponent(int id, std::size_t index);
    Outcome SetComponent(int id, std::size_t index, SceneDocument::Component component, std::string label);

    // Portapapeles: objetos con sus hijos, del proyecto que lo llenó.
    bool Copy(const std::vector<int> &ids, std::string project);
    bool CanPaste(const std::string &project) const { return !clipboard_.empty() && clipboardProject_ == project; }
    Outcome Paste(const std::string &project, std::optional<int> parent); // con ID nuevos; quedan seleccionados

    // Prefabs: el objeto con sus hijos como documento aparte, y colocar una copia sin vínculo con él.
    std::optional<SceneDocument> MakePrefab(int id, const std::string &name) const; // raíz en el origen con su giro y su escala del mundo
    // Con ID nuevos y la raíz en worldPosition; una capa que el nivel no tiene pasa a layer. Queda elegida.
    Outcome PlacePrefab(const SceneDocument &prefab, SceneDocument::Vector worldPosition, const std::string &layer, int *created = nullptr);

    // Capas: cada cambio es una orden; el orden de dibujo es el de su número, de menor a mayor.
    Outcome AddLayer(std::string id); // delante de todas
    Outcome RenameLayer(const std::string &id, std::string name); // y la de sus objetos
    Outcome RemoveLayer(const std::string &id); // solo vacía y nunca la última
    Outcome MoveLayer(const std::string &id, int steps); // positivo: se dibuja después, delante de las otras
    Outcome SetLayerVisible(const std::string &id, bool visible);
    Outcome SetLayerLocked(const std::string &id, bool locked);
    std::vector<std::string> LayersInDrawOrder() const; // de la de atrás a la de delante

    Outcome MakePrimaryCamera(int id); // su cámara pasa a ser la primaria y las demás dejan de serlo

    static std::vector<int> Subtree(const SceneDocument &document, int id); // el objeto y sus descendientes, en orden de documento

  private:
    struct Entry {
      SceneDocument document;
      std::uint64_t state = 0;
      std::string label;
    };

    SceneDocument document_;
    std::uint64_t state_ = 1;
    std::uint64_t nextState_ = 2;
    std::deque<Entry> undo_;
    std::deque<Entry> redo_;
    std::size_t undoObjects_ = 0; // objetos guardados en undo_, para el tope de memoria
    std::vector<int> selection_;
    std::vector<SceneDocument::Object> clipboard_; // en orden de documento, con sus ID de origen
    std::string clipboardProject_;
    bool previewing_ = false;
    Entry before_; // el documento de antes del arrastre

    void Push(std::string label, SceneDocument previous, std::uint64_t previousState); // con el tope del historial
    void Prune(); // quita de la selección lo que ya no existe
  };
} // namespace AeEditor::Levels
