#include "Editor/EditorApp.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/ProjectView.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <set>

namespace AeEditor {
  namespace {
    using Levels::LevelEdit;
    constexpr double MAX_ROTATION = 360; // el intervalo de giro del formato
    constexpr double MAX_VOLUME = 100;

    // Un cambio hecho en un control: en vivo mientras está activo y una sola orden al soltarlo; si no tiene arrastre, una orden.
    void Live(Levels::LevelEditor &editor, bool changed, const std::function<void(SceneDocument &)> &apply, const char *label) {
      LevelEdit &edit = editor.Session().Edit();
      if (ImGui::IsItemActivated() && !edit.Previewing()) {
        edit.BeginPreview();
      }
      if (changed) {
        const Levels::Change change = [&apply](SceneDocument &document, std::string &) {
          apply(document);
          return true;
        };
        if (edit.Previewing()) {
          (void)edit.Preview(change);
        } else {
          editor.Report(edit.Apply(label, change));
        }
      }
      if (ImGui::IsItemDeactivated() && edit.Previewing()) {
        editor.Report(edit.CommitPreview(label));
      }
    }

    const char *Title(const SceneDocument::Component &component) {
      constexpr const char *TITLES[] = {Strings::COMPONENT_SPRITE, Strings::COMPONENT_ANIMATION, Strings::COMPONENT_COLLIDER, Strings::COMPONENT_AUDIO,
                                        Strings::COMPONENT_CAMERA, Strings::COMPONENT_MARKER,    Strings::COMPONENT_BEHAVIOR};
      return TITLES[component.index()];
    }

    // Las texturas que puede usar una imagen: las de la raíz y las de la base del motor, relativas a Content/Textures/.
    std::vector<std::string> TextureChoices(const ProjectView &view) {
      std::set<std::string> choices;
      const auto add = [&choices](const std::string &path) {
        if (path.starts_with("Textures/") && AssetTypeOf(path) == AssetType::Texture) {
          choices.insert(path.substr(9));
        }
      };
      for (const AssetEntry &asset : view.Assets()) {
        add(asset.path);
      }
      for (const std::string &path : view.Tree().engineBase) {
        add(path);
      }
      return {choices.begin(), choices.end()};
    }

    SceneDocument::Color ToColor(const float rgba[4]) {
      SceneDocument::Color color{};
      for (std::size_t i = 0; i < color.size(); ++i) {
        color[i] = std::clamp(static_cast<int>(std::lround(rgba[i] * 255.f)), 0, 255);
      }
      return color;
    }

    std::string ShowValue(const SceneDocument::Value &value) {
      if (const bool *flag = std::get_if<bool>(&value)) {
        return *flag ? "true" : "false";
      }
      if (const double *number = std::get_if<double>(&value)) {
        char text[32];
        std::snprintf(text, sizeof(text), "%g", *number);
        return text;
      }
      return std::get<std::string>(value);
    }
  } // namespace

  const PanelInfo &InspectorPanel::Info() const {
    static const PanelInfo info{INSPECTOR_PANEL, Strings::PANEL_INSPECTOR, DockSlot::Right, WorkspaceBit(Workspace::Levels), ImVec2(280.f, 260.f), true};
    return info;
  }

  bool InspectorPanel::TextField(const char *label, const std::string &value, std::string &result, const char *probe, PanelContext &context) {
    // Lo escrito vive en su copia hasta que se suelta el campo: el documento no cambia letra a letra.
    const ImGuiID id = ImGui::GetID(label);
    std::string &buffer = buffers_[id];
    if (editing_ != id) {
      buffer = value;
    }
    ImGui::InputText(label, &buffer);
    context.probe.MarkLastItem(probe);
    if (ImGui::IsItemActivated()) {
      editing_ = id;
    }
    if (ImGui::IsItemDeactivated()) {
      editing_ = 0;
      if (buffer != value) {
        result = buffer;
        return true;
      }
    }
    return false;
  }

  void InspectorPanel::Draw(PanelContext &context) {
    Levels::LevelEditor &editor = *editor_;
    editor.Update();
    if (!editor.Session().IsOpen()) {
      Widgets::Hint(Strings::LEVELS_NO_LEVEL);
      return;
    }
    LevelEdit &edit = editor.Session().Edit();
    const int id = edit.Primary();
    const SceneDocument::Object *found = edit.Document().Find(id);
    if (!found) {
      Widgets::Hint(Strings::INSPECTOR_NONE);
      return;
    }
    const SceneDocument::Object object = *found; // copia: una orden de este mismo dibujo puede cambiar el documento
    ImGui::BeginDisabled(editor.Playing());
    if (edit.Selection().size() > 1) {
      char many[96];
      std::snprintf(many, sizeof(many), Strings::INSPECTOR_MANY, static_cast<int>(edit.Selection().size()));
      Widgets::Hint(many);
    }
    const SceneDocument::Object *parent = object.parent ? edit.Document().Find(*object.parent) : nullptr;
    ImGui::TextDisabled(Strings::INSPECTOR_ID, id);
    ImGui::SameLine();
    ImGui::TextDisabled(Strings::INSPECTOR_PARENT, parent ? parent->name.c_str() : Strings::INSPECTOR_NO_PARENT);

    std::string name;
    if (TextField((std::string(Strings::INSPECTOR_NAME) + "##name").c_str(), object.name, name, "level.inspector.name", context)) {
      editor.Report(edit.Rename(id, name));
    }
    if (ImGui::BeginCombo(Strings::INSPECTOR_LAYER, object.layer.c_str())) {
      for (const SceneDocument::Layer &layer : edit.Document().layers) {
        if (ImGui::Selectable(layer.id.c_str(), layer.id == object.layer) && layer.id != object.layer) {
          const std::string chosen = layer.id;
          editor.Report(edit.Apply("Layer", [id, chosen](SceneDocument &document, std::string &) {
            document.Find(id)->layer = chosen;
            return true;
          }));
        }
        context.probe.MarkLastItem("level.inspector.layer." + layer.id);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("level.inspector.layer");
    int order = object.order;
    const bool orderChanged = ImGui::InputInt(Strings::INSPECTOR_ORDER, &order);
    context.probe.MarkLastItem("level.inspector.order");
    Live(editor, orderChanged, [id, order](SceneDocument &document) { document.Find(id)->order = order; }, "Order");

    SceneDocument::Transform transform = object.transform;
    const auto setTransform = [id, &transform](SceneDocument &document) { document.Find(id)->transform = transform; };
    Live(editor, ImGui::DragScalarN(Strings::INSPECTOR_POSITION, ImGuiDataType_Double, transform.position.data(), 2, 1.f, nullptr, nullptr, "%.3f"),
         setTransform, "Move");
    context.probe.MarkLastItem("level.inspector.position");
    const double lowest = -MAX_ROTATION;
    const double highest = MAX_ROTATION;
    Live(editor, ImGui::DragScalar(Strings::INSPECTOR_ROTATION, ImGuiDataType_Double, &transform.rotation, 1.f, &lowest, &highest, "%.3f"), setTransform,
         "Rotate");
    context.probe.MarkLastItem("level.inspector.rotation");
    Live(editor, ImGui::DragScalarN(Strings::INSPECTOR_SCALE, ImGuiDataType_Double, transform.scale.data(), 2, 0.01f, nullptr, nullptr, "%.3f"),
         setTransform, "Scale");
    context.probe.MarkLastItem("level.inspector.scale");

    ImGui::Separator();
    for (std::size_t index = 0; index < object.components.size(); ++index) {
      DrawComponent(context, id, index);
    }

    if (ImGui::Button(Strings::INSPECTOR_ADD)) {
      ImGui::OpenPopup("##add-component");
    }
    context.probe.MarkLastItem("level.inspector.add");
    if (ImGui::BeginPopup("##add-component")) {
      const auto has = [&object](std::size_t type) {
        return std::ranges::any_of(object.components, [type](const SceneDocument::Component &component) { return component.index() == type; });
      };
      const sf::Vector2f design = editor.DesignSize();
      const SceneDocument::Sprite *sprite = object.Find<SceneDocument::Sprite>();
      const sf::Texture *image = sprite ? editor.Texture(sprite->texture) : nullptr;
      const SceneDocument::Vector extent = image ? SceneDocument::Vector{static_cast<double>(image->getSize().x), static_cast<double>(image->getSize().y)}
                                                 : SceneDocument::Vector{32, 32};
      const SceneDocument::Vector origin = sprite ? sprite->origin : SceneDocument::Vector{extent[0] / 2, extent[1] / 2};
      std::vector<std::pair<const char *, SceneDocument::Component>> offers;
      {
        const std::vector<std::string> textures = TextureChoices(editor.App().View());
        SceneDocument::Sprite fresh;
        fresh.texture = textures.empty() ? "Icon.png" : (std::ranges::find(textures, "Icon.png") != textures.end() ? "Icon.png" : textures.front());
        if (const sf::Texture *chosen = editor.Texture(fresh.texture)) {
          fresh.origin = {chosen->getSize().x / 2.0, chosen->getSize().y / 2.0}; // centrada en la posición del objeto
        }
        offers.emplace_back("sprite", fresh);
      }
      SceneDocument::Animation animation;
      animation.frameSize = {static_cast<int>(extent[0]), static_cast<int>(extent[1])};
      offers.emplace_back("animation", animation);
      offers.emplace_back("collider", SceneDocument::Collider{{-origin[0], -origin[1], extent[0], extent[1]}, false});
      SceneDocument::Audio audio;
      audio.sound = "screenshot.mp3"; // el sonido de la base del motor: existe en toda carpeta de ejecución
      offers.emplace_back("audio", audio);
      const bool primaryTaken = std::ranges::any_of(edit.Document().objects, [](const SceneDocument::Object &other) {
        const auto *camera = other.Find<SceneDocument::Camera>();
        return camera && camera->primary;
      });
      offers.emplace_back("camera", SceneDocument::Camera{{design.x, design.y}, !primaryTaken});
      offers.emplace_back("marker", SceneDocument::Marker{"spawn", std::nullopt});
      const std::vector<std::string> behaviors = editor.Behaviors();
      offers.emplace_back("behavior", SceneDocument::Behavior{behaviors.empty() ? "Behavior" : behaviors.front(), {}});
      for (auto &[key, component] : offers) {
        const bool single = !std::holds_alternative<SceneDocument::Behavior>(component);
        const bool needsSprite = std::holds_alternative<SceneDocument::Animation>(component) && !sprite;
        if (ImGui::MenuItem(Title(component), nullptr, false, !(single && has(component.index())) && !needsSprite)) {
          editor.Report(edit.AddComponent(id, component));
        }
        context.probe.MarkLastItem(std::string("level.inspector.add.") + key);
      }
      ImGui::EndPopup();
    }
    ImGui::EndDisabled();
  }

  void InspectorPanel::DrawComponent(PanelContext &context, int id, std::size_t index) {
    Levels::LevelEditor &editor = *editor_;
    LevelEdit &edit = editor.Session().Edit();
    const SceneDocument::Object *object = edit.Document().Find(id);
    if (!object || index >= object->components.size()) {
      return; // una orden de este frame ya lo quitó
    }
    SceneDocument::Component component = object->components[index];
    ImGui::PushID(static_cast<int>(index));
    const bool open = ImGui::CollapsingHeader((std::string(Title(component)) + "###component").c_str(),
                                              ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(Strings::INSPECTOR_REMOVE).x - ImGui::GetStyle().FramePadding.x * 2.f);
    if (ImGui::SmallButton(Strings::INSPECTOR_REMOVE)) {
      editor.App().Defer([&editor, id, index] { editor.Report(editor.Session().Edit().RemoveComponent(id, index)); });
    }
    context.probe.MarkLastItem("level.inspector.remove." + std::to_string(index));
    if (open) {
      // Cada control cambia su copia del componente; Live la escribe entera en su sitio.
      const auto put = [id, index, &component](SceneDocument &document) { document.Find(id)->components[index] = component; };
      const std::string probe = "level.inspector." + std::to_string(index) + ".";
      if (auto *sprite = std::get_if<SceneDocument::Sprite>(&component)) {
        if (ImGui::BeginCombo(Strings::FIELD_TEXTURE, sprite->texture.c_str(), ImGuiComboFlags_HeightLarge)) {
          for (const std::string &texture : TextureChoices(editor.App().View())) {
            if (ImGui::Selectable(texture.c_str(), texture == sprite->texture) && texture != sprite->texture) {
              sprite->texture = texture;
              editor.Report(edit.SetComponent(id, index, component, "Texture"));
            }
            context.probe.MarkLastItem(probe + "texture." + texture);
          }
          ImGui::EndCombo();
        }
        context.probe.MarkLastItem((probe + "texture").c_str());
        std::string typed;
        if (TextField("##texture-path", sprite->texture, typed, (probe + "texture_path").c_str(), context)) {
          sprite->texture = typed;
          editor.Report(edit.SetComponent(id, index, component, "Texture"));
        }
        bool cropped = sprite->rect.has_value();
        if (ImGui::Checkbox(Strings::FIELD_RECT, &cropped)) {
          const sf::Texture *image = editor.Texture(sprite->texture);
          sprite->rect = cropped ? std::optional<SceneDocument::PixelRect>(SceneDocument::PixelRect{
                                       0, 0, image ? static_cast<int>(image->getSize().x) : 32, image ? static_cast<int>(image->getSize().y) : 32})
                                 : std::nullopt;
          editor.Report(edit.SetComponent(id, index, component, "Crop"));
        }
        if (sprite->rect) {
          Live(editor, ImGui::InputInt4("##rect", sprite->rect->data()), put, "Crop");
        }
        Live(editor, ImGui::DragScalarN(Strings::FIELD_ORIGIN, ImGuiDataType_Double, sprite->origin.data(), 2, 0.5f, nullptr, nullptr, "%.2f"), put, "Origin");
        if (ImGui::SmallButton(Strings::FIELD_CENTER_ORIGIN)) { // en su propia línea: junto al campo y su texto, un panel estrecho lo cortaría
          const sf::Texture *image = editor.Texture(sprite->texture);
          if (sprite->rect) {
            sprite->origin = {(*sprite->rect)[2] / 2.0, (*sprite->rect)[3] / 2.0};
          } else if (image) {
            sprite->origin = {image->getSize().x / 2.0, image->getSize().y / 2.0};
          }
          editor.Report(edit.SetComponent(id, index, component, "Origin"));
        }
        float rgba[4] = {sprite->color[0] / 255.f, sprite->color[1] / 255.f, sprite->color[2] / 255.f, sprite->color[3] / 255.f};
        const bool tinted = ImGui::ColorEdit4(Strings::FIELD_COLOR, rgba);
        sprite->color = ToColor(rgba);
        Live(editor, tinted, put, "Color");
        Live(editor, ImGui::Checkbox(Strings::FIELD_VISIBLE, &sprite->visible), put, "Visible");
      } else if (auto *animation = std::get_if<SceneDocument::Animation>(&component)) {
        Live(editor, ImGui::InputInt(Strings::FIELD_FIRST, &animation->first), put, "Animation");
        Live(editor, ImGui::InputInt(Strings::FIELD_FRAMES, &animation->frames), put, "Animation");
        Live(editor, ImGui::DragScalar(Strings::FIELD_FPS, ImGuiDataType_Double, &animation->fps, 0.1f, nullptr, nullptr, "%.2f"), put, "Animation");
        Live(editor, ImGui::InputInt(Strings::FIELD_COLUMNS, &animation->columns), put, "Animation");
        Live(editor, ImGui::InputInt2(Strings::FIELD_FRAME_SIZE, animation->frameSize.data()), put, "Animation");
        bool loop = animation->mode == SceneDocument::Playback::Loop;
        if (ImGui::Checkbox(Strings::FIELD_LOOP, &loop)) {
          animation->mode = loop ? SceneDocument::Playback::Loop : SceneDocument::Playback::Once;
          editor.Report(edit.SetComponent(id, index, component, "Animation"));
        }
        Live(editor, ImGui::Checkbox(Strings::FIELD_AUTOPLAY, &animation->autoplay), put, "Animation");
      } else if (auto *collider = std::get_if<SceneDocument::Collider>(&component)) {
        Live(editor, ImGui::DragScalarN(Strings::FIELD_BOX, ImGuiDataType_Double, collider->box.data(), 4, 0.5f, nullptr, nullptr, "%.2f"), put, "Collider");
        Live(editor, ImGui::Checkbox(Strings::FIELD_TRIGGER, &collider->trigger), put, "Collider");
      } else if (auto *audio = std::get_if<SceneDocument::Audio>(&component)) {
        std::string typed;
        if (TextField(Strings::FIELD_SOUND, audio->sound, typed, (probe + "sound").c_str(), context)) {
          audio->sound = typed;
          editor.Report(edit.SetComponent(id, index, component, "Sound"));
        }
        bool music = audio->channel == SceneDocument::Channel::Music;
        if (ImGui::Checkbox(Strings::FIELD_MUSIC, &music)) {
          audio->channel = music ? SceneDocument::Channel::Music : SceneDocument::Channel::Effect;
          editor.Report(edit.SetComponent(id, index, component, "Sound"));
        }
        const double silent = 0;
        Live(editor, ImGui::DragScalar(Strings::FIELD_VOLUME, ImGuiDataType_Double, &audio->volume, 0.5f, &silent, &MAX_VOLUME, "%.1f"), put, "Sound");
        Live(editor, ImGui::Checkbox(Strings::FIELD_LOOP, &audio->loop), put, "Sound");
        Live(editor, ImGui::Checkbox(Strings::FIELD_AUTOPLAY, &audio->autoplay), put, "Sound");
      } else if (auto *camera = std::get_if<SceneDocument::Camera>(&component)) {
        Live(editor, ImGui::DragScalarN(Strings::FIELD_SIZE, ImGuiDataType_Double, camera->size.data(), 2, 1.f, nullptr, nullptr, "%.1f"), put, "Camera");
        bool primary = camera->primary;
        if (ImGui::Checkbox(Strings::FIELD_PRIMARY, &primary)) {
          if (primary) {
            editor.Report(edit.MakePrimaryCamera(id)); // un nivel tiene una sola: la que lo era deja de serlo
          } else {
            camera->primary = false;
            editor.Report(edit.SetComponent(id, index, component, "Camera"));
          }
        }
        context.probe.MarkLastItem(probe + "primary");
      } else if (auto *marker = std::get_if<SceneDocument::Marker>(&component)) {
        std::string typed;
        if (TextField(Strings::FIELD_KIND, marker->kind, typed, (probe + "kind").c_str(), context)) {
          marker->kind = typed;
          editor.Report(edit.SetComponent(id, index, component, "Marker"));
        }
        bool boxed = marker->box.has_value();
        if (ImGui::Checkbox(Strings::FIELD_HAS_BOX, &boxed)) {
          marker->box = boxed ? std::optional<SceneDocument::Rect>(SceneDocument::Rect{-16, -16, 32, 32}) : std::nullopt;
          editor.Report(edit.SetComponent(id, index, component, "Marker"));
        }
        if (marker->box) {
          Live(editor, ImGui::DragScalarN(Strings::FIELD_BOX, ImGuiDataType_Double, marker->box->data(), 4, 0.5f, nullptr, nullptr, "%.2f"), put, "Marker");
        }
      } else if (auto *behavior = std::get_if<SceneDocument::Behavior>(&component)) {
        const std::vector<std::string> registered = editor.Behaviors();
        if (ImGui::BeginCombo(Strings::FIELD_KIND, behavior->id.c_str())) {
          for (const std::string &name : registered) {
            if (ImGui::Selectable(name.c_str(), name == behavior->id) && name != behavior->id) {
              behavior->id = name;
              editor.Report(edit.SetComponent(id, index, component, "Behavior"));
            }
            context.probe.MarkLastItem(probe + "behavior." + name);
          }
          ImGui::EndCombo();
        }
        context.probe.MarkLastItem((probe + "behavior").c_str());
        const std::vector<DocumentWorld::Parameter> *declaration = editor.Declaration(behavior->id);
        if (!editor.GameScene()) {
          Widgets::Hint(Strings::FIELD_NO_GAME_BEHAVIORS);
        } else if (!declaration) {
          char unknown[160];
          std::snprintf(unknown, sizeof(unknown), Strings::FIELD_UNKNOWN_BEHAVIOR, behavior->id.c_str());
          Widgets::Warning(unknown);
        }
        // Cada parámetro declarado con su tipo; el que falta en el documento se ve con su valor por defecto.
        for (const DocumentWorld::Parameter &parameter : declaration ? *declaration : std::vector<DocumentWorld::Parameter>()) {
          const auto given = behavior->params.find(parameter.name);
          SceneDocument::Value value = given != behavior->params.end() ? given->second : parameter.fallback;
          bool changed = false;
          ImGui::PushID(parameter.name.c_str());
          switch (parameter.type) {
          case DocumentWorld::ParameterType::Number: {
            double number = std::holds_alternative<double>(value) ? std::get<double>(value) : 0.0;
            changed = ImGui::DragScalar(parameter.name.c_str(), ImGuiDataType_Double, &number, 0.5f, &parameter.minimum, &parameter.maximum, "%.3f");
            value = number;
            break;
          }
          case DocumentWorld::ParameterType::Integer: {
            double number = std::holds_alternative<double>(value) ? std::get<double>(value) : 0.0;
            int whole = static_cast<int>(std::clamp(number, -2.0e9, 2.0e9));
            changed = ImGui::InputInt(parameter.name.c_str(), &whole);
            value = std::clamp(static_cast<double>(whole), parameter.minimum, parameter.maximum);
            break;
          }
          case DocumentWorld::ParameterType::Bool: {
            bool flag = std::holds_alternative<bool>(value) && std::get<bool>(value);
            changed = ImGui::Checkbox(parameter.name.c_str(), &flag);
            value = flag;
            break;
          }
          case DocumentWorld::ParameterType::Text: {
            std::string text = std::holds_alternative<std::string>(value) ? std::get<std::string>(value) : std::string();
            std::string typed;
            if (TextField(parameter.name.c_str(), text, typed, (probe + "param." + parameter.name).c_str(), context)) {
              behavior->params[parameter.name] = typed;
              editor.Report(edit.SetComponent(id, index, component, "Parameter"));
            }
            break;
          }
          }
          if (parameter.type != DocumentWorld::ParameterType::Text) {
            context.probe.MarkLastItem(probe + "param." + parameter.name);
            if (changed) {
              behavior->params[parameter.name] = value;
            }
            Live(editor, changed, put, "Parameter");
          }
          ImGui::PopID();
        }
        // Lo que el documento trae y el juego no declara: se avisa y se puede quitar.
        for (const auto &[name, value] : behavior->params) {
          if (declaration && std::ranges::find(*declaration, name, &DocumentWorld::Parameter::name) != declaration->end()) {
            continue;
          }
          char undeclared[160];
          std::snprintf(undeclared, sizeof(undeclared), Strings::FIELD_UNDECLARED, name.c_str());
          Widgets::Warning(std::string(undeclared) + " = " + ShowValue(value));
          ImGui::SameLine();
          ImGui::PushID(name.c_str());
          if (ImGui::SmallButton(Strings::INSPECTOR_REMOVE)) {
            SceneDocument::Component trimmed = component;
            std::get<SceneDocument::Behavior>(trimmed).params.erase(name);
            editor.App().Defer([&editor, id, index, trimmed] { editor.Report(editor.Session().Edit().SetComponent(id, index, trimmed, "Parameter")); });
          }
          ImGui::PopID();
        }
      }
    }
    ImGui::PopID();
  }
} // namespace AeEditor
