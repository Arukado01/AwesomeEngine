#include "Editor/Panels/RootPanels.h"

#include "Editor/EditorApp.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"
#include "Utils/Log.h"

#include <SFML/Graphics/Text.hpp>

#include <imgui-SFML.h>

#include <algorithm>
#include <cstdio>

namespace AeEditor {
  namespace {
    namespace fs = std::filesystem;

    std::string Utf8(const fs::path &path) { return AeProject::Text::PathToUtf8(path); }
    fs::path FromUtf8(const std::string &path) { return AeProject::Text::PathFromUtf8(path); }

    std::string Printf(const char *format, const std::string &value) {
      char buffer[1024];
      std::snprintf(buffer, sizeof(buffer), format, value.c_str());
      return buffer;
    }

    std::string Size(std::uintmax_t bytes) {
      char buffer[64];
      if (bytes >= 1024u * 1024u) {
        std::snprintf(buffer, sizeof(buffer), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
      } else if (bytes >= 1024u) {
        std::snprintf(buffer, sizeof(buffer), "%.1f KB", static_cast<double>(bytes) / 1024.0);
      } else {
        std::snprintf(buffer, sizeof(buffer), "%u B", static_cast<unsigned>(bytes));
      }
      return buffer;
    }

    const char *TypeText(AssetType type) {
      switch (type) {
      case AssetType::Texture:
        return Strings::ASSET_TEXTURE;
      case AssetType::Sound:
        return Strings::ASSET_SOUND;
      case AssetType::Music:
        return Strings::ASSET_MUSIC;
      case AssetType::Font:
        return Strings::ASSET_FONT;
      case AssetType::Data:
        return Strings::ASSET_DATA;
      case AssetType::Other:
        break;
      }
      return Strings::ASSET_OTHER;
    }

    const char *OriginText(AssetOrigin origin) {
      switch (origin) {
      case AssetOrigin::Declared:
        return Strings::ORIGIN_DECLARED;
      case AssetOrigin::Folder:
        return Strings::ORIGIN_FOLDER;
      case AssetOrigin::Detected:
        break;
      }
      return Strings::ORIGIN_DETECTED;
    }

    const char *KindText(FileKind kind) {
      switch (kind) {
      case FileKind::Descriptor:
        return Strings::FILE_DESCRIPTOR;
      case FileKind::Config:
      case FileKind::Types:
      case FileKind::Header:
      case FileKind::Source:
        return Strings::FILE_SOURCE;
      case FileKind::Part:
        return Strings::FILE_PART;
      case FileKind::GameFile:
        return Strings::FILE_GAME;
      case FileKind::Asset:
        return Strings::FILE_ASSET;
      case FileKind::RootFile:
        break;
      }
      return Strings::FILE_COMMON;
    }

    std::string Uses(const AssetEntry &asset) {
      std::string text;
      for (const AssetUse &use : asset.uses) {
        text += (text.empty() ? "" : ", ") + use.game + " (" + OriginText(use.origin) + ")";
      }
      return text.empty() ? std::string(Strings::ASSET_UNASSIGNED) : text;
    }
  } // namespace

  // --- Explorador ---------------------------------------------------------------------------------
  const PanelInfo &ExplorerPanel::Info() const {
    static const PanelInfo info{"explorer", Strings::PANEL_EXPLORER, DockSlot::Left, GAME_WORKSPACES, ImVec2(220.f, 160.f), true};
    return info;
  }

  void ExplorerPanel::Draw(PanelContext &context) {
    ProjectView &view = app_.View();
    if (!view.IsOpen()) {
      Widgets::Hint(Strings::ROOT_NONE);
      return;
    }
    if (!view.Problem().empty()) {
      Widgets::Error(view.Problem());
    }
    // Selector del juego activo, el que siguen Contenido y Detalles. Con vista de juego está en la barra de reproducción.
    if (app_.Game() == nullptr) {
      const AeProject::Descriptor *current = view.Game(view.CurrentGame());
      ImGui::SetNextItemWidth(std::max(120.f * context.scale, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(Strings::FILE_OPEN_GAME).x -
                                                                  ImGui::GetStyle().FramePadding.x * 2.f - ImGui::GetStyle().ItemSpacing.x));
      const bool open = ImGui::BeginCombo("##selector", current != nullptr ? current->menu.title.c_str() : "", ImGuiComboFlags_HeightLarge);
      context.probe.MarkLastItem("explorer.selector");
      if (open) {
        for (const AeProject::Descriptor &game : view.Games()) {
          if (ImGui::Selectable((game.menu.title + "  (" + game.id + ")").c_str(), game.id == view.CurrentGame())) {
            (void)view.SelectGame(game.id);
          }
          context.probe.MarkLastItem("explorer.selector." + game.id);
        }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      if (ImGui::Button(Strings::FILE_OPEN_GAME)) {
        app_.OpenGameDialog();
      }
      context.probe.MarkLastItem("explorer.open_game");
      ImGui::Separator();
    }

    const RootTree &tree = view.Tree();
    const auto drawFile = [&](const TreeFile &file, bool readOnly) {
      const std::string label = std::string(KindText(file.kind)) + "  " + file.path + "###" + file.path;
      if (ImGui::Selectable(label.c_str(), view.SelectedFile() == file.path, ImGuiSelectableFlags_AllowDoubleClick)) {
        view.SelectFile(file.path);
        if (!readOnly && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
          (void)app_.OpenInCodeEditor(view.Root() / FromUtf8(file.path)); // doble clic: el editor de código configurado
        }
      }
      context.probe.MarkLastItem("explorer.file." + file.path);
    };
    ImGui::BeginChild("##tree");
    for (const GameNode &game : tree.games) {
      const std::string label = game.title + "  (" + game.id + ")" + (game.visible ? "" : std::string("  ") + Strings::PROJECTS_HIDDEN_GAME);
      const bool expanded = ImGui::TreeNodeEx(("game." + game.id).c_str(), game.id == view.CurrentGame() ? ImGuiTreeNodeFlags_Selected : 0, "%s", label.c_str());
      context.probe.MarkLastItem("explorer.game." + game.id);
      if (ImGui::IsItemClicked()) {
        (void)view.SelectGame(game.id);
      }
      if (expanded) {
        for (const TreeFile &file : game.files) {
          drawFile(file, false);
        }
        ImGui::TreePop();
      }
    }
    if (ImGui::TreeNode("##common", "%s (%d)", Strings::EXPLORER_COMMON, static_cast<int>(tree.common.size()))) {
      for (const TreeFile &file : tree.common) {
        drawFile(file, false);
      }
      ImGui::TreePop();
    }
    context.probe.MarkLastItem("explorer.common");
    if (!tree.links.empty() && ImGui::TreeNode("##links", "%s (%d)", Strings::EXPLORER_LINKS, static_cast<int>(tree.links.size()))) {
      for (const std::string &link : tree.links) {
        ImGui::BulletText("%s", link.c_str());
      }
      ImGui::TreePop();
    }
    // Juegos retirados: siguen en Games/Projects/.ae-trash y vuelven con «Restaurar». Una retirada cortada se termina
    // o se deshace aquí mismo, como con ae-project remove y restore.
    const std::vector<AeProject::TrashEntry> &trash = view.Trash();
    if (!trash.empty() && ImGui::TreeNodeEx("##trash", ImGuiTreeNodeFlags_DefaultOpen, "%s (%d)", Strings::EXPLORER_TRASH, static_cast<int>(trash.size()))) {
      for (const AeProject::TrashEntry &entry : trash) {
        ImGui::PushID(entry.name.c_str());
        // «Faro · 2026-11-30 08:29 UTC» a partir de Faro-20261130T082913Z; otro nombre se enseña tal cual.
        const std::string stamp = entry.name.substr(std::min(entry.name.size(), entry.id.size() + 1));
        const std::string when = stamp.size() >= 15 && stamp[8] == 'T'
                                     ? stamp.substr(0, 4) + "-" + stamp.substr(4, 2) + "-" + stamp.substr(6, 2) + " " + stamp.substr(9, 2) + ":" + stamp.substr(11, 2) + " UTC"
                                     : stamp;
        ImGui::TextUnformatted((entry.id + " · " + when).c_str());
        if (entry.interrupted) {
          ImGui::TextDisabled("%s", Strings::EXPLORER_TRASH_INTERRUPTED);
        }
        ImGui::Indent(); // las acciones debajo del nombre: el Explorador suele ser estrecho
        const auto act = [&](bool finish) {
          try {
            const AeProject::PublishReport report =
                finish ? AeProject::Remove(view.Root(), entry.id) : AeProject::Restore(view.Root(), entry.id, entry.interrupted ? std::string() : entry.name);
            message_ = finish ? Printf(Strings::REMOVE_GAME_DONE, entry.id) : Printf(Strings::TRASH_RESTORED, entry.id);
            messageIsError_ = false;
            LOG_INFO("{}: '{}' {} ({} files)", Utf8(view.Root()), entry.id, finish ? "removed" : "restored", report.published.size() + report.kept.size());
          } catch (const AeProject::Failure &failure) {
            message_ = failure.Problems().empty() ? std::string(failure.what()) : AeProject::Format(failure.Problems().front());
            messageIsError_ = true;
            LOG_WARNING("{}: '{}' could not be {}: {}", Utf8(view.Root()), entry.id, finish ? "removed" : "restored", message_);
          }
          view.RequestRefresh(); // entry apunta a lo leído hasta el siguiente frame
        };
        if (ImGui::SmallButton(Strings::TRASH_RESTORE)) {
          act(false);
        }
        context.probe.MarkLastItem("explorer.trash." + entry.name + ".restore");
        if (entry.interrupted) {
          ImGui::SameLine();
          if (ImGui::SmallButton(Strings::TRASH_FINISH)) {
            act(true);
          }
          context.probe.MarkLastItem("explorer.trash." + entry.name + ".finish");
        }
        ImGui::Unindent();
        ImGui::PopID();
      }
      ImGui::TreePop();
    }
    if (!message_.empty()) {
      (messageIsError_ ? Widgets::Error : Widgets::Hint)(message_);
    }
    if (ImGui::TreeNode("##engine", "%s (%d)", Strings::EXPLORER_ENGINE, static_cast<int>(tree.engineBase.size()))) {
      for (const std::string &file : tree.engineBase) {
        ImGui::TextDisabled("%s", file.c_str());
      }
      ImGui::TreePop();
    }
    ImGui::EndChild();
  }

  // --- Contenido ----------------------------------------------------------------------------------
  const PanelInfo &ContentPanel::Info() const {
    // También en Niveles: de aquí se arrastran las texturas a la vista del nivel.
    static const PanelInfo info{"content", Strings::PANEL_CONTENT, DockSlot::Bottom, GAME_WORKSPACES | WorkspaceBit(Workspace::Levels), ImVec2(320.f, 160.f), true};
    return info;
  }

  const sf::Texture *ContentPanel::Thumbnail(const std::string &path) {
    if (revision_ != app_.View().Revision()) {
      thumbnails_.clear(); // un archivo pudo cambiar en el disco: se vuelven a cargar
      revision_ = app_.View().Revision();
    }
    auto found = thumbnails_.find(path);
    if (found == thumbnails_.end()) {
      auto texture = std::make_unique<sf::Texture>();
      if (!texture->loadFromFile(app_.View().Root() / "Content" / FromUtf8(path))) {
        texture.reset();
      }
      found = thumbnails_.emplace(path, std::move(texture)).first;
    }
    return found->second.get();
  }

  void ContentPanel::Draw(PanelContext &context) {
    ProjectView &view = app_.View();
    if (!view.IsOpen()) {
      Widgets::Hint(Strings::ROOT_NONE);
      return;
    }
    const float combo = 170.f * context.scale;
    // Filtro por juego: todos, compartidos, sin asignar o uno de la raíz.
    const auto gameLabel = [&view](const std::string &key) -> std::string {
      if (key.empty()) {
        return Strings::CONTENT_ALL_GAMES;
      }
      if (key == SHARED_ASSETS) {
        return Strings::CONTENT_SHARED;
      }
      if (key == UNASSIGNED_ASSETS) {
        return Strings::ASSET_UNASSIGNED;
      }
      const AeProject::Descriptor *game = view.Game(key);
      return game != nullptr ? game->menu.title : key;
    };
    ImGui::SetNextItemWidth(combo);
    // Lista alta: con las nueve demos y los tres filtros fijos, la normal (ocho filas) esconde los últimos juegos.
    const bool gamesOpen = ImGui::BeginCombo("##game", gameLabel(filter_.game).c_str(), ImGuiComboFlags_HeightLarge);
    context.probe.MarkLastItem("content.game");
    if (gamesOpen) {
      std::vector<std::string> keys = {"", SHARED_ASSETS, UNASSIGNED_ASSETS};
      for (const AeProject::Descriptor &game : view.Games()) {
        keys.push_back(game.id);
      }
      for (const std::string &key : keys) {
        if (ImGui::Selectable(gameLabel(key).c_str(), filter_.game == key)) {
          filter_.game = key;
        }
        context.probe.MarkLastItem("content.game." + (key.empty() ? std::string("all") : key));
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(combo * 0.8f);
    const bool typesOpen = ImGui::BeginCombo("##type", filter_.type ? TypeText(*filter_.type) : Strings::CONTENT_ALL_TYPES);
    context.probe.MarkLastItem("content.type");
    if (typesOpen) {
      if (ImGui::Selectable(Strings::CONTENT_ALL_TYPES, !filter_.type)) {
        filter_.type.reset();
      }
      context.probe.MarkLastItem("content.type.all");
      for (AssetType type : {AssetType::Texture, AssetType::Sound, AssetType::Music, AssetType::Font, AssetType::Data, AssetType::Other}) {
        if (ImGui::Selectable(TypeText(type), filter_.type == type)) {
          filter_.type = type;
        }
        context.probe.MarkLastItem("content.type." + AssetFolder(type));
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(combo);
    Widgets::InputString("##search", filter_.search, 0, Strings::CONTENT_SEARCH);
    context.probe.MarkLastItem("content.search");
    ImGui::SameLine();
    if (ImGui::Button(Strings::CONTENT_IMPORT)) {
      // El archivo elegido se copia al Content/ de la raíz; si el filtro es un juego, a su carpeta y queda declarado en él.
      if (const auto file = app_.PickFile(ImGui::GetWindowViewport()->PlatformHandle, Strings::CONTENT_IMPORT)) {
        const std::string game = view.Game(filter_.game) != nullptr ? filter_.game : std::string();
        EditResult imported = ImportAsset(view.Root(), *file, game, filter_.type);
        if (imported.ok && !game.empty() && view.Catalog() != nullptr) {
          const EditResult assigned = AssignAssets(*view.Catalog(), view.Root(), game, {imported.asset});
          if (!assigned.ok) {
            imported.ok = false;
            imported.message = assigned.message;
          }
        }
        message_ = imported.ok ? Printf(Strings::CONTENT_IMPORTED, imported.asset) : imported.message;
        messageIsError_ = !imported.ok;
        if (imported.ok) {
          LOG_INFO("{}: imported '{}'", Utf8(view.Root()), imported.asset);
        } else {
          LOG_WARNING("{}: import failed: {}", Utf8(view.Root()), imported.message);
        }
        selected_ = imported.ok ? imported.asset : selected_;
        view.RequestRefresh();
      }
    }
    context.probe.MarkLastItem("content.import");
    if (ImGui::BeginItemTooltip()) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.f); // texto largo: en varias líneas, no en una ventana muy ancha
      ImGui::TextUnformatted(Strings::CONTENT_IMPORT_HINT);
      ImGui::PopTextWrapPos();
      ImGui::EndTooltip();
    }
    if (!message_.empty()) {
      (messageIsError_ ? Widgets::Error : Widgets::Hint)(message_);
    }

    const std::vector<const AssetEntry *> shown = FilterAssets(view.Assets(), filter_);
    const AssetEntry *chosen = nullptr;
    const float previewWidth = std::min(300.f * context.scale, ImGui::GetContentRegionAvail().x * 0.45f);
    ImGui::BeginChild("##assets", ImVec2(ImGui::GetContentRegionAvail().x - previewWidth - ImGui::GetStyle().ItemSpacing.x, 0.f));
    const float thumb = 32.f * context.scale;
    if (ImGui::BeginTable("##list", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) {
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn(Strings::CONTENT_COLUMN_ASSET, ImGuiTableColumnFlags_WidthStretch, 2.f);
      ImGui::TableSetupColumn(Strings::CONTENT_COLUMN_TYPE, ImGuiTableColumnFlags_WidthFixed, 80.f * context.scale);
      ImGui::TableSetupColumn(Strings::CONTENT_COLUMN_SIZE, ImGuiTableColumnFlags_WidthFixed, 70.f * context.scale);
      ImGui::TableSetupColumn(Strings::CONTENT_COLUMN_USES, ImGuiTableColumnFlags_WidthStretch, 2.f);
      ImGui::TableHeadersRow();
      for (const AssetEntry *asset : shown) {
        ImGui::TableNextRow(0, thumb);
        ImGui::TableNextColumn();
        if (asset->type == AssetType::Texture) {
          if (const sf::Texture *texture = Thumbnail(asset->path)) {
            const sf::Vector2u size = texture->getSize();
            const float fit = std::min(thumb / static_cast<float>(std::max(1u, size.x)), thumb / static_cast<float>(std::max(1u, size.y)));
            ImGui::Image(*texture, sf::Vector2f(static_cast<float>(size.x) * fit, static_cast<float>(size.y) * fit));
            ImGui::SameLine();
          }
        }
        if (ImGui::Selectable((asset->path + "###" + asset->path).c_str(), selected_ == asset->path, ImGuiSelectableFlags_SpanAllColumns)) {
          selected_ = asset->path;
          view.SelectFile("Content/" + asset->path);
        }
        context.probe.MarkLastItem("content.asset." + asset->path);
        if (asset->type == AssetType::Texture && ImGui::BeginDragDropSource()) {
          // Una textura se puede soltar en la vista del nivel: crea un objeto con su imagen.
          ImGui::SetDragDropPayload(TEXTURE_PAYLOAD, asset->path.data(), asset->path.size());
          ImGui::TextUnformatted(asset->path.c_str());
          ImGui::EndDragDropSource();
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(TypeText(asset->type));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(Size(asset->size).c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(Uses(*asset).c_str());
        if (asset->path == selected_) {
          chosen = asset;
        }
      }
      ImGui::EndTable();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##preview", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders);
    if (chosen == nullptr) {
      const auto found = std::ranges::find_if(view.Assets(), [this](const AssetEntry &asset) { return asset.path == selected_; });
      chosen = found != view.Assets().end() ? &*found : nullptr;
    }
    if (chosen != nullptr) {
      DrawPreview(context, *chosen);
    } else {
      Widgets::Hint(Strings::CONTENT_PICK);
    }
    ImGui::EndChild();
  }

  void ContentPanel::DrawPreview(PanelContext &context, const AssetEntry &asset) {
    ProjectView &view = app_.View();
    const fs::path file = view.Root() / "Content" / FromUtf8(asset.path);
    if (previewPath_ != asset.path) {
      previewPath_ = asset.path;
      preview_ = InspectAsset(file, asset.type);
      if (music_) {
        music_->stop();
      }
    }
    ImGui::TextWrapped("%s", asset.path.c_str());
    ImGui::TextDisabled("%s · %s", TypeText(asset.type), Size(asset.size).c_str());
    ImGui::TextWrapped("%s", Uses(asset).c_str());
    // Asignar al juego activo lo que todavía no declara: se escribe «assets» en su descriptor. Arriba: siempre se ve.
    const std::string game = view.CurrentGame();
    const AssetUse *use = UseBy(asset, game);
    if (!game.empty() && (use == nullptr || use->origin != AssetOrigin::Declared) && view.Catalog() != nullptr) {
      if (ImGui::Button(Printf(Strings::CONTENT_ASSIGN, game).c_str())) {
        const EditResult assigned = AssignAssets(*view.Catalog(), view.Root(), game, {asset.path});
        message_ = assigned.ok ? Printf(Strings::CONTENT_ASSIGNED, game) : assigned.message;
        messageIsError_ = !assigned.ok;
        if (assigned.ok) {
          LOG_INFO("{}: asset '{}' declared in Games/Projects/{}.json", Utf8(view.Root()), asset.path, game);
        } else {
          LOG_WARNING("{}: asset '{}' not declared in {}: {}", Utf8(view.Root()), asset.path, game, assigned.message);
        }
        view.RequestRefresh(); // asset sigue apuntando a lo leído hasta el siguiente frame
      }
      context.probe.MarkLastItem("content.assign");
    }
    if (!preview_.ok) {
      Widgets::Error(preview_.error);
      return;
    }
    const float width = ImGui::GetContentRegionAvail().x;
    switch (asset.type) {
    case AssetType::Texture:
      if (const sf::Texture *texture = Thumbnail(asset.path)) {
        const sf::Vector2u size = texture->getSize();
        const float fit = std::min(1.f, width / static_cast<float>(std::max(1u, size.x)));
        ImGui::Image(*texture, sf::Vector2f(static_cast<float>(size.x) * fit, static_cast<float>(size.y) * fit));
      }
      ImGui::Text("%u × %u px", preview_.size.x, preview_.size.y);
      break;
    case AssetType::Font: {
      // Texto de muestra dibujado con la propia fuente, en una textura: la de la interfaz no cambia.
      if (fontPath_ != asset.path) {
        fontPath_ = asset.path;
        previewFont_.emplace();
        fontSample_.reset();
        if (previewFont_->openFromFile(file)) {
          fontSample_.emplace(sf::Vector2u(420, 64));
          const char *text = Strings::CONTENT_FONT_SAMPLE;
          sf::Text sample(*previewFont_, sf::String::fromUtf8(text, text + std::char_traits<char>::length(text)), 28);
          sample.setPosition({8.f, 12.f});
          fontSample_->clear(sf::Color(30, 30, 34));
          fontSample_->draw(sample);
          fontSample_->display();
        }
      }
      if (fontSample_) {
        ImGui::Image(*fontSample_, sf::Vector2f(std::min(width, 420.f), std::min(width, 420.f) * 64.f / 420.f));
      }
      ImGui::TextUnformatted(preview_.family.c_str());
      break;
    }
    case AssetType::Sound:
    case AssetType::Music: {
      ImGui::Text("%.2f s · %u ch · %u Hz", static_cast<double>(preview_.seconds), preview_.channels, preview_.sampleRate);
      if (ImGui::Button(Strings::CONTENT_PLAY)) {
        if (musicPath_ != asset.path) {
          music_.emplace();
          musicPath_ = music_->openFromFile(file) ? asset.path : std::string();
        }
        if (music_ && musicPath_ == asset.path) {
          music_->play();
        }
      }
      context.probe.MarkLastItem("content.play");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CONTENT_STOP) && music_) {
        music_->stop();
      }
      context.probe.MarkLastItem("content.stop");
      break;
    }
    case AssetType::Data:
    case AssetType::Other:
      ImGui::TextWrapped("%s", preview_.text.c_str());
      break;
    }
  }

  // --- Detalles -----------------------------------------------------------------------------------
  const PanelInfo &DetailsPanel::Info() const {
    static const PanelInfo info{"details", Strings::PANEL_DETAILS, DockSlot::Right, GAME_WORKSPACES, ImVec2(260.f, 160.f), true};
    return info;
  }

  void DetailsPanel::Draw(PanelContext &context) {
    ProjectView &view = app_.View();
    if (!view.IsOpen()) {
      Widgets::Hint(Strings::ROOT_NONE);
      return;
    }
    // El archivo elegido en el Explorador o en Contenido.
    if (const std::string &file = view.SelectedFile(); !file.empty()) {
      ImGui::SeparatorText(Strings::DETAILS_FILE);
      ImGui::TextWrapped("%s", file.c_str());
      std::error_code error;
      const fs::path path = view.Root() / FromUtf8(file);
      const std::uintmax_t size = fs::file_size(path, error);
      const AssetType type = AssetTypeOf(file);
      ImGui::TextDisabled("%s · %s", file.rfind("Content/", 0) == 0 ? TypeText(type) : Strings::FILE_SOURCE, error ? "?" : Size(size).c_str());
      if (type == AssetType::Texture) {
        const AssetPreview image = InspectAsset(path, type);
        if (image.ok) {
          ImGui::Text("%u × %u px", image.size.x, image.size.y);
        }
      }
      if (ImGui::Button(Strings::DETAILS_OPEN_FILE)) {
        (void)app_.OpenInCodeEditor(path);
      }
      context.probe.MarkLastItem("details.open_file");
    }

    // El juego activo: su menú se edita y se guarda en su descriptor; lo demás se lee.
    const AeProject::Descriptor *game = view.Game(view.CurrentGame());
    if (game == nullptr) {
      return;
    }
    const MenuDraft onDisk{game->menu.title, game->menu.controls, game->menu.order.value_or(0), game->menu.visible};
    if (editing_ != game->id) {
      editing_ = game->id;
      revision_ = view.Revision();
      draft_ = base_ = onDisk;
      changedOnDisk_ = false;
    } else if (revision_ != view.Revision()) {
      // Otro escritor tocó la raíz (add-part, el Explorador, un editor de texto): lo escrito en los campos no se pierde.
      revision_ = view.Revision();
      const auto merge = [this, &onDisk](auto field) {
        if (draft_.*field == base_.*field) {
          draft_.*field = onDisk.*field; // el usuario no lo tocó: vale lo nuevo del disco
        } else if (onDisk.*field != base_.*field) {
          changedOnDisk_ = true; // los dos cambiaron el mismo campo: al guardar gana lo escrito aquí
        }
      };
      merge(&MenuDraft::title);
      merge(&MenuDraft::controls);
      merge(&MenuDraft::order);
      merge(&MenuDraft::visible);
      base_ = onDisk;
    }
    ImGui::SeparatorText((game->menu.title + "  (" + game->id + ")").c_str());
    ImGui::TextDisabled("%s", game->profile.c_str());
    Widgets::InputString(Strings::WIZARD_MENU_TITLE, draft_.title);
    context.probe.MarkLastItem("details.title");
    ImGui::TextUnformatted(Strings::WIZARD_MENU_CONTROLS);
    Widgets::InputStringMultiline("##controls", draft_.controls);
    context.probe.MarkLastItem("details.controls");
    ImGui::SetNextItemWidth(120.f * context.scale);
    if (ImGui::InputInt(Strings::WIZARD_MENU_ORDER, &draft_.order, 1, 100, ImGuiInputTextFlags_AutoSelectAll)) {
      draft_.order = std::clamp(draft_.order, 0, AeProject::MAX_MENU_ORDER);
    }
    context.probe.MarkLastItem("details.order");
    ImGui::Checkbox(Strings::WIZARD_MENU_VISIBLE, &draft_.visible);
    context.probe.MarkLastItem("details.visible");
    if (changedOnDisk_) {
      Widgets::Warning(Strings::DETAILS_KEPT);
      context.probe.MarkLastItem("details.kept");
    }
    ImGui::BeginDisabled(draft_ == onDisk || view.Catalog() == nullptr);
    if (ImGui::Button(Strings::DETAILS_SAVE)) {
      AeProject::MenuEntry menu;
      menu.title = draft_.title;
      menu.controls = draft_.controls;
      menu.order = draft_.order > 0 ? std::optional<int>(draft_.order) : std::nullopt;
      menu.visible = draft_.visible;
      // El protocolo aplica el menú sobre el descriptor que hay ahora en el disco: lo que otro escribió se conserva.
      const EditResult saved = SaveMenu(*view.Catalog(), view.Root(), game->id, menu);
      if (saved.ok) {
        message_ = Strings::DETAILS_SAVED;
        base_ = draft_; // lo escrito es la nueva base: la relectura del siguiente frame ya no lo ve como cambio pendiente
        changedOnDisk_ = false;
      } else {
        message_ = saved.retry ? std::string(Strings::DETAILS_RETRY) + "\n" + saved.message : saved.message;
      }
      messageIsError_ = !saved.ok;
      retry_ = saved.retry;
      view.RequestRefresh(); // game sigue apuntando a lo leído hasta el siguiente frame
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("details.save");
    if (!message_.empty()) {
      (messageIsError_ ? Widgets::Error : Widgets::Hint)(message_);
      if (retry_) {
        context.probe.MarkLastItem("details.retry");
      }
    }
    const auto list = [](const char *label, const std::vector<std::string> &values) {
      std::string text;
      for (const std::string &value : values) {
        text += (text.empty() ? "" : ", ") + value;
      }
      ImGui::TextWrapped("%s: %s", label, text.empty() ? Strings::CATALOG_NONE : text.c_str());
    };
    list(Strings::DETAILS_ENABLE, game->enable);
    list(Strings::DETAILS_DISABLE, game->disable);
    list(Strings::DETAILS_PARTS, game->parts);
    list(Strings::DETAILS_ASSETS, game->assets);

    // Retirar el juego de la raíz: antes se ve la lista de archivos que irán a.ae-trash; nada se borra.
    ImGui::Separator();
    if (ImGui::Button(Strings::DETAILS_REMOVE)) {
      try {
        const AeProject::RemovePlan plan = AeProject::PlanRemove(view.Root(), game->id);
        removeId_ = game->id;
        removeFiles_ = plan.files;
        ImGui::OpenPopup("###AeRemoveGame");
      } catch (const AeProject::Failure &failure) {
        message_ = failure.Problems().empty() ? std::string(failure.what()) : AeProject::Format(failure.Problems().front());
        messageIsError_ = true;
      }
    }
    context.probe.MarkLastItem("details.remove");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal((std::string(Strings::REMOVE_GAME_TITLE) + "###AeRemoveGame").c_str(), nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
      ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.f);
      ImGui::TextUnformatted(Printf(Strings::REMOVE_GAME_TEXT, removeId_).c_str());
      for (const std::string &file : removeFiles_) {
        ImGui::BulletText("%s", file.c_str());
      }
      ImGui::TextDisabled("%s", Strings::REMOVE_GAME_KEEP);
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Strings::REMOVE_GAME_CONFIRM)) {
        try {
          const AeProject::PublishReport removed = AeProject::Remove(view.Root(), removeId_);
          message_ = Printf(Strings::REMOVE_GAME_DONE, removeId_);
          messageIsError_ = false;
          LOG_INFO("{}: '{}' removed to Games/Projects/.ae-trash/{} ({} files)", Utf8(view.Root()), removeId_, removed.trash, removed.published.size());
        } catch (const AeProject::Failure &failure) {
          message_ = failure.Problems().empty() ? std::string(failure.what()) : AeProject::Format(failure.Problems().front());
          messageIsError_ = true;
          LOG_WARNING("{}: '{}' was not removed: {}", Utf8(view.Root()), removeId_, message_);
        }
        view.RequestRefresh(); // game sigue apuntando a lo leído hasta el siguiente frame
        ImGui::CloseCurrentPopup();
      }
      context.probe.MarkLastItem("remove_game.confirm");
      ImGui::SameLine();
      if (ImGui::Button(Strings::CANCEL)) {
        ImGui::CloseCurrentPopup();
      }
      context.probe.MarkLastItem("remove_game.cancel");
      ImGui::EndPopup();
    }
  }
} // namespace AeEditor
