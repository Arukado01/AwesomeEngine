#include "Editor/Panels/SystemPanels.h"

#include "Core/EngineContext.h"
#include "Editor/EditorApp.h"
#include "Editor/GameView.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <SFML/Window/Joystick.hpp>

#include <imgui.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <limits>
#include <memory>
#include <string_view>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr unsigned DEBUG_WORKSPACE = WorkspaceBit(Workspace::Debug); // los paneles de los sistemas son de depuración
    constexpr std::size_t VALUE_CHARS = 120; // lo que se ve de un valor de Save.json en su fila; el resto, al editarlo
    constexpr double SLOTS_SCAN_SECONDS = 1.0; // la carpeta de slots se vuelve a mirar como mucho una vez por segundo

    // printf con el tamaño justo; los textos con %s reciben siempre c_str().
    std::string Format(const char *format, ...) {
      va_list arguments;
      va_start(arguments, format);
      va_list measure;
      va_copy(measure, arguments);
      const int size = std::vsnprintf(nullptr, 0, format, measure);
      va_end(measure);
      std::string text(static_cast<std::size_t>(std::max(size, 0)), '\0');
      if (size > 0) {
        std::vsnprintf(text.data(), text.size() + 1, format, arguments);
      }
      va_end(arguments);
      return text;
    }

    // "1,25": con coma decimal, como el resto del editor.
    std::string Decimal(double value, int decimals) {
      std::string text = Format("%.*f", decimals, value);
      std::ranges::replace(text, '.', ',');
      return text;
    }

    std::string Clip(std::string text, std::size_t chars) {
      if (text.size() > chars) {
        text.resize(chars);
        text += "...";
      }
      return text;
    }

    const char *YesNo(bool value) { return value ? Strings::ANSWER_YES : Strings::ANSWER_NO; }

    const char *PlaybackText(PlaybackState state) {
      return state == PlaybackState::Playing ? Strings::PLAY_STATE_PLAYING : state == PlaybackState::Paused ? Strings::PLAY_STATE_PAUSED : Strings::PLAY_STATE_STOPPED;
    }

    // El motor del juego de la raíz; si no arrancó, el panel lo dice y no dibuja nada más.
    EngineContext *Engine(EditorApp &app) {
      GameView *game = app.Game();
      if (game == nullptr) {
        Widgets::Hint(Strings::GAME_NOT_STARTED);
        return nullptr;
      }
      return &game->Context();
    }

    // Una fila de dos columnas, nombre y valor; el valor se marca para las pruebas.
    void Row(PanelContext &context, const char *label, const std::string &value, std::string_view probe = {}) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(label);
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(value.c_str());
      if (!probe.empty()) {
        context.probe.MarkLastItem(probe);
      }
    }

    // Un control de volumen sin etiqueta propia: su rectángulo es solo la barra, y un clic en el centro es la mitad.
    bool Volume(PanelContext &context, const char *label, float &value, const char *probe) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(label);
      ImGui::SameLine(ImGui::GetFontSize() * 7.f);
      ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x, 80.f * context.scale));
      const bool changed = ImGui::SliderFloat((std::string("##") + probe).c_str(), &value, 0.f, 100.f, "%.0f");
      context.probe.MarkLastItem(probe);
      return changed;
    }

    const char *KindText(const std::string &kind) {
      if (kind == "texture") {
        return Strings::RESOURCES_KIND_TEXTURE;
      }
      if (kind == "sound") {
        return Strings::RESOURCES_KIND_SOUND;
      }
      if (kind == "font") {
        return Strings::RESOURCES_KIND_FONT;
      }
      return Strings::RESOURCES_KIND_MUSIC;
    }
  } // namespace

  // --- Tiempo -------------------------------------------------------------------------------------
  const PanelInfo &TimePanel::Info() const {
    static const PanelInfo info{"time", Strings::PANEL_TIME, DockSlot::Right, DEBUG_WORKSPACE, ImVec2(240.f, 140.f), true};
    return info;
  }

  void TimePanel::Draw(PanelContext &context) {
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }
    const TimeManager &time = engine->time;
    if (ImGui::BeginTable("##time", 2, ImGuiTableFlags_SizingStretchProp)) {
      Row(context, Strings::TIME_STATE, PlaybackText(app_.Game()->Playback()));
      Row(context, Strings::TIME_CLOCK, time.IsPaused() ? Strings::TIME_CLOCK_STOPPED : Strings::TIME_CLOCK_RUNNING,
          time.IsPaused() ? "time.clock.stopped" : "time.clock.running");
      Row(context, Strings::TIME_DELTA, Decimal(time.GetDeltaTime() * 1000.0, 2) + " ms", "time.delta");
      Row(context, Strings::TIME_REAL, Decimal(time.GetRealTime().asSeconds(), 2) + " s", "time.real");
      Row(context, Strings::TIME_GAME, Decimal(time.GetGameTime().asSeconds(), 2) + " s", "time.game");
      ImGui::EndTable();
    }
    Widgets::Hint(Strings::TIME_HELP);
  }

  // --- Entrada ------------------------------------------------------------------------------------
  const PanelInfo &InputPanel::Info() const {
    static const PanelInfo info{"input", Strings::PANEL_INPUT, DockSlot::Right, DEBUG_WORKSPACE, ImVec2(300.f, 200.f), true};
    return info;
  }

  void InputPanel::Draw(PanelContext &context) {
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }
    const InputManager &input = engine->input;
    ImGui::Text("%s: %s", Strings::INPUT_NEUTRAL, YesNo(input.IsPaused()));
    context.probe.MarkLastItem(input.IsPaused() ? "input.neutral.yes" : "input.neutral.no");
    ImGui::SameLine();
    ImGui::TextDisabled("·");
    ImGui::SameLine();
    ImGui::Text("%s: %s", Strings::INPUT_GAME_FOCUS, YesNo(app_.GameFocused()));
    Widgets::Hint(Strings::INPUT_NEUTRAL_HELP);

    // Una fila por acción con todos sus controles. Los flancos duran un frame: se anota cuándo se vio cada uno.
    ImGui::SeparatorText(Strings::INPUT_ACTIONS);
    const auto bindings = input.Bindings();
    if (bindings.empty()) {
      Widgets::Hint(Strings::INPUT_NO_BINDINGS);
    } else if (ImGui::BeginTable("##actions", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn(Strings::INPUT_COLUMN_ACTION, ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn(Strings::INPUT_COLUMN_CONTROLS);
      ImGui::TableSetupColumn(Strings::INPUT_COLUMN_LEVEL, ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableSetupColumn(Strings::INPUT_COLUMN_EDGES);
      ImGui::TableHeadersRow();
      const double now = ImGui::GetTime();
      for (std::size_t index = 0; index < bindings.size();) {
        const int action = bindings[index].first;
        std::string controls;
        for (; index < bindings.size() && bindings[index].first == action; ++index) {
          controls += (controls.empty() ? "" : ", ") + DescribeBinding(bindings[index].second);
        }
        if (input.JustPressed(action)) {
          pressedAt_[action] = now;
        }
        if (input.JustReleased(action)) {
          releasedAt_[action] = now;
        }
        const std::string id = "input.action." + std::to_string(action);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text(Strings::INPUT_ACTION, action);
        context.probe.MarkLastItem(id);
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", controls.c_str());
        ImGui::TableNextColumn();
        const bool down = input.Pressed(action);
        ImGui::TextUnformatted(down ? Strings::INPUT_DOWN : Strings::INPUT_UP);
        if (down) {
          context.probe.MarkLastItem(id + ".down");
        }
        ImGui::TableNextColumn();
        std::string edges;
        if (const auto pressed = pressedAt_.find(action); pressed != pressedAt_.end()) {
          edges = Format(Strings::INPUT_PRESSED_AGO, Decimal(now - pressed->second, 1).c_str());
        }
        if (const auto released = releasedAt_.find(action); released != releasedAt_.end()) {
          edges += (edges.empty() ? "" : " · ") + Format(Strings::INPUT_RELEASED_AGO, Decimal(now - released->second, 1).c_str());
        }
        ImGui::TextDisabled("%s", edges.c_str());
      }
      ImGui::EndTable();
    }

    ImGui::SeparatorText(Strings::INPUT_PADS);
    bool anyPad = false;
    for (unsigned int pad = 0; pad < sf::Joystick::Count; ++pad) {
      if (!sf::Joystick::isConnected(pad)) {
        continue;
      }
      anyPad = true;
      const auto name = sf::Joystick::getIdentification(pad).name.toUtf8();
      ImGui::Text(Strings::INPUT_PAD, pad, std::string(reinterpret_cast<const char *>(name.data()), name.size()).c_str(), sf::Joystick::getButtonCount(pad));
      context.probe.MarkLastItem("input.pad." + std::to_string(pad));
    }
    if (!anyPad) {
      Widgets::Hint(Strings::INPUT_NO_PADS);
    }

    // Lo que pide la escena y lo que hace el editor con ello (4E.4): el ratón solo se encierra con el foco de juego.
    ImGui::SeparatorText(Strings::INPUT_MOUSE_TITLE);
    ImGui::Text("%s: %s", Strings::INPUT_CAPTURE_REQUESTED, YesNo(engine->cursor.IsCaptured()));
    context.probe.MarkLastItem(engine->cursor.IsCaptured() ? "input.capture.yes" : "input.capture.no");
    ImGui::Text("%s: %s", Strings::INPUT_CAPTURE_APPLIED, YesNo(app_.Game()->MouseConfined()));
    ImGui::Text("%s: %s", Strings::INPUT_CURSOR_VISIBLE, YesNo(engine->cursor.IsVisible()));
  }

  // --- Audio --------------------------------------------------------------------------------------
  const PanelInfo &AudioPanel::Info() const {
    static const PanelInfo info{"audio", Strings::PANEL_AUDIO, DockSlot::Right, DEBUG_WORKSPACE, ImVec2(260.f, 160.f), true};
    return info;
  }

  void AudioPanel::Draw(PanelContext &context) {
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }
    AudioManager &audio = engine->audio;
    // Se lee cada frame del motor: lo que cambie el juego también se ve aquí.
    float global = audio.GetGlobalVolume();
    if (Volume(context, Strings::AUDIO_GLOBAL, global, "audio.global")) {
      audio.SetGlobalVolume(global);
    }
    float music = audio.GetChannelVolume(AudioChannel::Music);
    if (Volume(context, Strings::AUDIO_MUSIC, music, "audio.music")) {
      audio.SetChannelVolume(AudioChannel::Music, music);
    }
    float effects = audio.GetChannelVolume(AudioChannel::Effect);
    if (Volume(context, Strings::AUDIO_EFFECTS, effects, "audio.effects")) {
      audio.SetChannelVolume(AudioChannel::Effect, effects);
    }
    const AudioStats stats = audio.Stats();
    ImGui::Text(Strings::AUDIO_SOURCES, static_cast<int>(stats.groups), static_cast<int>(stats.sources), static_cast<int>(stats.playing),
                static_cast<int>(stats.paused));
    context.probe.MarkLastItem("audio.sources." + std::to_string(stats.sources));
    Widgets::Hint(Strings::AUDIO_HELP);
  }

  // --- Animación ----------------------------------------------------------------------------------
  const PanelInfo &AnimationPanel::Info() const {
    static const PanelInfo info{"animation", Strings::PANEL_ANIMATION, DockSlot::Right, DEBUG_WORKSPACE, ImVec2(300.f, 160.f), true};
    return info;
  }

  void AnimationPanel::Draw(PanelContext &context) {
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }
    const std::vector<AnimationInfo> animators = engine->animations.Snapshot();
    ImGui::Text(Strings::ANIMATION_COUNT, static_cast<int>(animators.size()));
    context.probe.MarkLastItem("animation.count." + std::to_string(animators.size()));
    if (animators.empty()) {
      Widgets::Hint(Strings::ANIMATION_NONE);
      return;
    }
    if (ImGui::BeginTable("##animators", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY)) {
      ImGui::TableSetupScrollFreeze(0, 1);
      for (const char *column : {Strings::ANIMATION_COLUMN_ID, Strings::ANIMATION_COLUMN_GROUP, Strings::ANIMATION_COLUMN_CLIP, Strings::ANIMATION_COLUMN_FRAME,
                                 Strings::ANIMATION_COLUMN_SPEED, Strings::ANIMATION_COLUMN_STATE}) {
        ImGui::TableSetupColumn(column);
      }
      ImGui::TableHeadersRow();
      for (const AnimationInfo &animator : animators) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("%llu", static_cast<unsigned long long>(animator.handle));
        context.probe.MarkLastItem("animation.row." + std::to_string(animator.handle));
        ImGui::TableNextColumn();
        ImGui::Text("%llu", static_cast<unsigned long long>(animator.group));
        ImGui::TableNextColumn();
        if (animator.clip.frameCount > 0) {
          ImGui::TextUnformatted(Format(Strings::ANIMATION_CLIP, animator.clip.firstFrame, animator.clip.firstFrame + animator.clip.frameCount - 1,
                                        Decimal(animator.clip.framesPerSecond, 1).c_str())
                                     .c_str());
        } else {
          ImGui::TextDisabled("%s", Strings::ANIMATION_NO_CLIP);
        }
        ImGui::TableNextColumn();
        ImGui::Text("%d / %d", animator.frame + 1, std::max(animator.clip.frameCount, 1));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(("x" + Decimal(animator.speed, 2)).c_str());
        ImGui::TableNextColumn();
        const char *state = animator.groupPaused ? Strings::ANIMATION_GROUP_PAUSED
                            : animator.finished  ? Strings::ANIMATION_FINISHED
                            : animator.playing   ? Strings::ANIMATION_PLAYING
                                                 : Strings::ANIMATION_PAUSED;
        ImGui::TextUnformatted(state);
      }
      ImGui::EndTable();
    }
  }

  // --- Partículas ---------------------------------------------------------------------------------
  const PanelInfo &ParticlesPanel::Info() const {
    static const PanelInfo info{"particles", Strings::PANEL_PARTICLES, DockSlot::Right, DEBUG_WORKSPACE, ImVec2(220.f, 100.f), true};
    return info;
  }

  void ParticlesPanel::Draw(PanelContext &context) {
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }
    const std::size_t count = engine->particles.Count();
    const std::size_t capacity = engine->particles.Capacity();
    const float fraction = capacity == 0 ? 0.f : static_cast<float>(count) / static_cast<float>(capacity);
    ImGui::ProgressBar(fraction, ImVec2(-1.f, 0.f), Format(Strings::PARTICLES_COUNT, static_cast<int>(count), static_cast<int>(capacity)).c_str());
    context.probe.MarkLastItem("particles.count." + std::to_string(count) + "." + std::to_string(capacity));
    Widgets::Hint(Strings::PARTICLES_HELP);
  }

  // --- Guardado -----------------------------------------------------------------------------------
  const PanelInfo &SavePanel::Info() const {
    static const PanelInfo info{"save", Strings::PANEL_SAVE, DockSlot::Bottom, DEBUG_WORKSPACE, ImVec2(320.f, 160.f), true};
    return info;
  }

  void SavePanel::Ask(SaveChange change) {
    pending_ = std::move(change);
    openConfirm_ = true;
  }

  void SavePanel::Draw(PanelContext &context) {
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }
    SaveManager &save = engine->save;
    const bool editable = SaveEditable(save);
    ImGui::TextUnformatted(Strings::SAVE_FILE);
    switch (save.LoadResult().status) {
    case SaveStatus::Ok:
      Widgets::Hint(Strings::SAVE_STATUS_OK);
      break;
    case SaveStatus::Missing:
      Widgets::Hint(Strings::SAVE_STATUS_MISSING);
      break;
    default:
      Widgets::Error(Format(Strings::SAVE_STATUS_BLOCKED, save.LoadResult().message.c_str()));
      break;
    }
    if (save.HasPendingChanges()) {
      Widgets::Warning(Strings::SAVE_PENDING);
      context.probe.MarkLastItem("save.pending");
    }

    // Las claves en memoria, que son las que el juego ve. Cambiar una pide confirmación en la ventana de abajo.
    ImGui::SeparatorText(Strings::SAVE_KEYS);
    const nlohmann::json &values = save.Values();
    if (values.empty()) {
      Widgets::Hint(Strings::SAVE_NO_KEYS);
    } else if (ImGui::BeginTable("##keys", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn(Strings::SAVE_COLUMN_KEY);
      ImGui::TableSetupColumn(Strings::SAVE_COLUMN_VALUE, ImGuiTableColumnFlags_WidthStretch, 2.f);
      ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed);
      ImGui::TableHeadersRow();
      for (const auto &item : values.items()) {
        const std::string &key = item.key();
        ImGui::PushID(key.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(key.c_str());
        context.probe.MarkLastItem("save.key." + key);
        ImGui::TableNextColumn();
        if (editing_ == key) {
          ImGui::SetNextItemWidth(-1.f);
          Widgets::InputString("##value", value_);
          context.probe.MarkLastItem("save.value");
        } else {
          ImGui::TextUnformatted(Clip(item.value().dump(), VALUE_CHARS).c_str());
        }
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(!editable);
        if (editing_ == key) {
          if (ImGui::SmallButton(Strings::SAVE_APPLY)) {
            std::string error;
            if (std::optional<nlohmann::json> parsed = ParseSaveValue(value_, error)) {
              Ask({key, std::move(parsed)});
            } else {
              message_ = Format(Strings::SAVE_NOT_JSON, error.c_str());
              messageIsError_ = true;
            }
          }
          context.probe.MarkLastItem("save.apply");
          ImGui::SameLine();
          if (ImGui::SmallButton(Strings::CANCEL)) {
            editing_.clear();
          }
          context.probe.MarkLastItem("save.cancel_edit");
        } else {
          if (ImGui::SmallButton(Strings::SAVE_EDIT)) {
            editing_ = key;
            value_ = item.value().dump();
          }
          context.probe.MarkLastItem("save.edit." + key);
          ImGui::SameLine();
          if (ImGui::SmallButton(Strings::SAVE_DELETE)) {
            Ask({key, std::nullopt});
          }
          context.probe.MarkLastItem("save.delete." + key);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
      }
      ImGui::EndTable();
    }

    // Una clave nueva, con el mismo paso de confirmación. Los campos se reparten el ancho: caben también en una columna estrecha.
    ImGui::BeginDisabled(!editable);
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(width * 0.33f);
    Widgets::InputString("##newkey", newKey_, 0, Strings::SAVE_NEW_KEY);
    context.probe.MarkLastItem("save.new.key");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(width * 0.40f);
    Widgets::InputString("##newvalue", newValue_, 0, Strings::SAVE_VALUE_HINT);
    context.probe.MarkLastItem("save.new.value");
    ImGui::SameLine();
    ImGui::BeginDisabled(newKey_.empty());
    if (ImGui::Button(Strings::SAVE_ADD)) {
      std::string error;
      if (std::optional<nlohmann::json> parsed = ParseSaveValue(newValue_, error)) {
        Ask({newKey_, std::move(parsed)});
      } else {
        message_ = Format(Strings::SAVE_NOT_JSON, error.c_str());
        messageIsError_ = true;
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("save.add");
    ImGui::EndDisabled();
    if (!message_.empty()) {
      (messageIsError_ ? Widgets::Error : Widgets::Hint)(message_);
    }

    // La confirmación: hasta aquí no se tocó el gestor; al aceptar, la API pública y Flush.
    if (std::exchange(openConfirm_, false)) {
      ImGui::OpenPopup("###AeSaveConfirm");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal((std::string(Strings::SAVE_CONFIRM_TITLE) + "###AeSaveConfirm").c_str(), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
      if (!pending_) {
        ImGui::CloseCurrentPopup();
      } else {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.f);
        if (pending_->value) {
          ImGui::TextWrapped(Strings::SAVE_CONFIRM_SET, pending_->key.c_str(), Clip(pending_->value->dump(), VALUE_CHARS).c_str());
        } else {
          ImGui::TextWrapped(Strings::SAVE_CONFIRM_ERASE, pending_->key.c_str());
        }
        ImGui::PopTextWrapPos();
        if (ImGui::Button(Strings::SAVE_CONFIRM)) {
          const SaveResult result = ApplySaveChange(save, *pending_);
          message_ = result ? std::string(Strings::SAVE_DONE) : Format(Strings::SAVE_FAILED, result.message.c_str());
          messageIsError_ = !result;
          if (result) {
            if (pending_->key == newKey_) {
              newKey_.clear();
              newValue_.clear();
            }
            editing_.clear();
          }
          pending_.reset();
          ImGui::CloseCurrentPopup();
        }
        context.probe.MarkLastItem("save.confirm");
        ImGui::SameLine();
        if (ImGui::Button(Strings::CANCEL)) {
          pending_.reset();
          ImGui::CloseCurrentPopup();
        }
        context.probe.MarkLastItem("save.cancel");
      }
      ImGui::EndPopup();
    }

    // Los slots se leen sin escribir nada; el que se elige se abre con la versión más alta posible para verlo entero.
    ImGui::SeparatorText(Strings::SAVE_SLOTS);
    if (ImGui::GetTime() - slotsScan_ >= SLOTS_SCAN_SECONDS || slotsScan_ < 0.0) {
      slots_ = save.Slots();
      slotsScan_ = ImGui::GetTime();
    }
    if (slots_.empty()) {
      Widgets::Hint(Strings::SAVE_NO_SLOTS);
      return;
    }
    for (const std::string &slot : slots_) {
      if (ImGui::Selectable(slot.c_str(), slot == slot_)) {
        slot_ = slot;
        const SlotDocument document = save.ReadSlot(slot, std::numeric_limits<int>::max());
        slotText_ = document.result ? Format(Strings::SAVE_SLOT_VERSION, document.version) + "\n" + document.data.dump(2)
                                    : Format(Strings::SAVE_SLOT_ERROR, document.result.message.c_str());
      }
      context.probe.MarkLastItem("save.slot." + slot);
    }
    if (!slot_.empty()) {
      ImGui::TextWrapped("%s", slotText_.c_str());
    }
  }

  // --- Rendimiento --------------------------------------------------------------------------------
  const PanelInfo &PerformancePanel::Info() const {
    static const PanelInfo info{"performance", Strings::PANEL_PERFORMANCE, DockSlot::Bottom, DEBUG_WORKSPACE, ImVec2(320.f, 120.f), true};
    return info;
  }

  void PerformancePanel::Draw(PanelContext &context) {
    const auto row = [&context](const char *label, const FrameStats &stats, const char *probe) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(label);
      context.probe.MarkLastItem(probe);
      for (const float value : {stats.Last(), stats.Percentile(0.5f), stats.Percentile(0.95f), stats.Max(), stats.Mean()}) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted((Decimal(value, 2) + " ms").c_str());
      }
    };
    if (ImGui::BeginTable("##performance", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
      for (const char *column : {"", Strings::PERFORMANCE_LAST, "p50", "p95", Strings::PERFORMANCE_MAX, Strings::PERFORMANCE_MEAN}) {
        ImGui::TableSetupColumn(column);
      }
      ImGui::TableHeadersRow();
      row(Strings::PERFORMANCE_FRAME, app_.EditorFrames(), "performance.frame");
      if (app_.Game() != nullptr) {
        row(Strings::PERFORMANCE_GAME, app_.GameCost(), "performance.game");
      }
      ImGui::EndTable();
    }
    ImGui::Text(Strings::PERFORMANCE_SAMPLES, static_cast<int>(std::min<std::uint64_t>(app_.EditorFrames().Count(), std::numeric_limits<int>::max())));
    ImGui::SameLine();
    if (ImGui::SmallButton(Strings::PERFORMANCE_RESET)) {
      app_.ResetPerformance();
    }
    context.probe.MarkLastItem("performance.reset");
    Widgets::Hint(Strings::PERFORMANCE_HELP);
  }

  // --- Recursos -----------------------------------------------------------------------------------
  const PanelInfo &ResourcesPanel::Info() const {
    static const PanelInfo info{"resources", Strings::PANEL_RESOURCES, DockSlot::Bottom, DEBUG_WORKSPACE, ImVec2(300.f, 140.f), true};
    return info;
  }

  void ResourcesPanel::Draw(PanelContext &context) {
    // Las cargas fallidas solo quedan en el registro: se recogen al llegar y se conservan aunque se limpie la Consola.
    if (const std::uint64_t last = app_.Console().LastSequence(); last != seen_) {
      for (const LogEntry &entry : app_.Console().Filtered({LogLevel::Error, "Failed to load "})) {
        if (entry.sequence > seen_) {
          if (const std::optional<ResourceFailure> failure = ParseResourceFailure(entry.text)) {
            ++failures_[{failure->kind, failure->name}];
          }
        }
      }
      seen_ = last;
    }
    EngineContext *engine = Engine(app_);
    if (engine == nullptr) {
      return;
    }

    // Primero lo que falló, que es lo que se viene a buscar; debajo, lo que está cargado.
    ImGui::SeparatorText(Format(Strings::RESOURCES_FAILED, static_cast<int>(failures_.size())).c_str());
    if (failures_.empty()) {
      Widgets::Hint(Strings::RESOURCES_NO_FAILURES);
    }
    for (const auto &[failure, times] : failures_) {
      Widgets::Error(Format(Strings::RESOURCES_FAILURE, KindText(failure.first), failure.second.c_str(), times));
      context.probe.MarkLastItem("resources.failed." + failure.first + "." + failure.second);
    }

    ImGui::SeparatorText(Strings::RESOURCES_LOADED);
    const LoadedResources loaded = engine->resources.Loaded();
    const auto list = [&context](const char *title, const std::vector<std::string> &names, const std::string &probe) {
      if (ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_DefaultOpen, title, static_cast<int>(names.size()))) {
        for (const std::string &name : names) {
          ImGui::BulletText("%s", name.c_str());
          context.probe.MarkLastItem(probe + name);
        }
        ImGui::TreePop();
      }
    };
    list(Strings::RESOURCES_TEXTURES, loaded.textures, "resources.texture.");
    list(Strings::RESOURCES_SOUNDS, loaded.sounds, "resources.sound.");
    list(Strings::RESOURCES_FONTS, loaded.fonts, "resources.font.");
    Widgets::Hint(Strings::RESOURCES_MUSIC_NOTE);
  }

  void AddSystemPanels(EditorApp &app) {
    app.AddPanel(std::make_unique<TimePanel>(app));
    app.AddPanel(std::make_unique<InputPanel>(app));
    app.AddPanel(std::make_unique<AudioPanel>(app));
    app.AddPanel(std::make_unique<AnimationPanel>(app));
    app.AddPanel(std::make_unique<ParticlesPanel>(app));
    app.AddPanel(std::make_unique<SavePanel>(app));
    app.AddPanel(std::make_unique<PerformancePanel>(app));
    app.AddPanel(std::make_unique<ResourcesPanel>(app));
  }
} // namespace AeEditor
