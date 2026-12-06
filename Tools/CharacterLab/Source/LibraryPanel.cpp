#include "CharacterLab/Library.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Strings.h"
#include "CharacterLab/Workspace.h"
#include "Panels.h"

#include "Editor/EditorApp.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"

#include <SFML/Graphics/Sprite.hpp>

#include <imgui.h>
#include <imgui-SFML.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

// El panel Biblioteca (5E.3, 04 §14.2): los recursos del catálogo del proyecto y de los paquetes compartidos de la raíz, por tipo y con
// búsqueda; insertar los de un paquete, por copia o por importación declarada, y publicar un paquete con lo del proyecto. Es una vista: lo
// que cambia el catálogo pasa por las publicaciones de siempre, con su resumen y su confirmación.
namespace AeCharacterLab {
  namespace {
    constexpr std::size_t SHOWN_PROBLEMS = 10; // los primeros problemas; el resto está en la Consola
    constexpr float PREVIEW_SIDE = 128.f; // lado de la vista previa, antes de la escala del editor
    constexpr int SWATCHES_PER_ROW = 16;
    constexpr std::array<const char *, LIBRARY_KINDS> KIND_LABELS = {Strings::LIBRARY_KIND_ANATOMY, Strings::LIBRARY_KIND_CLOTHING, Strings::LIBRARY_KIND_WEAPON,
                                                                     Strings::LIBRARY_KIND_ACCESSORY, Strings::LIBRARY_KIND_RIG, Strings::LIBRARY_KIND_CLIP,
                                                                     Strings::LIBRARY_KIND_PALETTE, Strings::LIBRARY_KIND_FAMILY, Strings::LIBRARY_KIND_PERSPECTIVE};
    // Cómo se llama cada tipo en las sondas de las pruebas.
    constexpr std::array<const char *, LIBRARY_KINDS> KIND_PROBES = {"anatomy", "clothing", "weapon", "accessory", "rig", "clip", "palette", "family", "perspective"};

    void WrappedBullet(const std::string &text) {
      ImGui::Bullet();
      ImGui::SameLine();
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(text.c_str());
      ImGui::PopTextWrapPos();
    }

    bool IsPart(LibraryKind kind) {
      return kind == LibraryKind::Anatomy || kind == LibraryKind::Clothing || kind == LibraryKind::Weapon || kind == LibraryKind::Accessory;
    }

    // El nombre de un recurso en las sondas: su tipo, de dónde sale y su ID.
    std::string ItemProbe(const LibraryItem &item) {
      const std::string from = !item.package.empty() ? item.package : (item.origin.empty() ? std::string("own") : item.origin);
      return std::string(KIND_PROBES[static_cast<std::size_t>(item.kind)]) + "." + from + "." + item.id;
    }

    // Un esqueleto en una pose, dentro de su lienzo: cada socket es un punto, unido a su padre si se sabe cuál es.
    void DrawPose(const AeEditor::PanelContext &context, CharacterPoint canvas, const std::vector<CharacterPoint> &pose, const std::vector<int> &parents) {
      const float side = PREVIEW_SIDE * context.scale;
      const float zoom = std::max(1.f, std::floor(std::min(side / static_cast<float>(std::max(1, canvas.x)), side / static_cast<float>(std::max(1, canvas.y)))));
      const ImVec2 origin = ImGui::GetCursorScreenPos();
      const ImVec2 size(static_cast<float>(canvas.x) * zoom, static_cast<float>(canvas.y) * zoom);
      ImGui::Dummy(size);
      ImDrawList *draw = ImGui::GetWindowDrawList();
      draw->AddRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), ImGui::GetColorU32(ImGuiCol_Border));
      const auto at = [&](CharacterPoint point) { return ImVec2(origin.x + (static_cast<float>(point.x) + 0.5f) * zoom, origin.y + (static_cast<float>(point.y) + 0.5f) * zoom); };
      for (std::size_t s = 0; s < pose.size(); ++s) {
        if (s < parents.size() && parents[s] >= 0 && static_cast<std::size_t>(parents[s]) < pose.size()) {
          draw->AddLine(at(pose[static_cast<std::size_t>(parents[s])]), at(pose[s]), ImGui::GetColorU32(ImGuiCol_TextDisabled), 1.5f);
        }
      }
      for (const CharacterPoint point : pose) {
        draw->AddCircleFilled(at(point), std::max(2.f, zoom * 0.75f), ImGui::GetColorU32(ImGuiCol_Text));
      }
    }
  } // namespace

  void ConfirmPublish(AeEditor::PanelContext &context, Lab &lab, Workbench &bench, PendingPublish &pending, const std::string &probe) {
    char line[512];
    if (pending.plan) {
      // Lo común a cualquier publicación: los archivos, las versiones que se saltan y el descriptor que cambia.
      ImGui::TextWrapped(Strings::PUBLISH_FILES, static_cast<int>(pending.plan->created.size()), static_cast<int>(pending.plan->copied.size()));
      for (const std::string &version : pending.plan->skipped) {
        std::snprintf(line, sizeof(line), Strings::PUBLISH_SKIPPED, version.c_str());
        AeEditor::Widgets::Hint(line);
      }
      if (pending.plan->resumed) {
        ImGui::TextWrapped(Strings::PUBLISH_RESUMED, pending.plan->to.catalogVersion.c_str());
      }
      ImGui::TextWrapped(Strings::PUBLISH_DESCRIPTOR, pending.plan->project.c_str());
      ImGui::PushID(probe.c_str());
      const bool confirmed = ImGui::Button(Strings::PUBLISH_CONFIRM);
      context.probe.MarkLastItem(probe + ".confirm");
      ImGui::SameLine();
      const bool cancelled = ImGui::Button(Strings::CANCEL);
      context.probe.MarkLastItem(probe + ".cancel");
      ImGui::PopID();
      if (confirmed) {
        const AeProject::Catalog *generator = lab.App().View().Catalog();
        if (generator == nullptr) {
          pending.result = {};
          pending.message = Strings::PUBLISH_NO_GENERATOR;
        } else {
          pending.result = bench.PublishTemplate(*generator, *pending.plan);
          if (pending.result.ok) {
            std::snprintf(line, sizeof(line), Strings::PUBLISHED, pending.plan->to.catalogId.c_str(), pending.plan->to.catalogVersion.c_str(), pending.plan->project.c_str());
            pending.message = line;
          } else {
            pending.message = pending.result.message;
          }
          lab.App().View().Refresh(); // el descriptor cambió: el catálogo se vuelve a abrir con la versión nueva
        }
        pending.plan.reset();
      } else if (cancelled) {
        pending.plan.reset();
      }
    }
    if (!pending.problems.empty()) {
      AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      context.probe.MarkLastItem(probe + ".problems");
      for (std::size_t i = 0; i < std::min(pending.problems.size(), SHOWN_PROBLEMS); ++i) {
        WrappedBullet(pending.problems[i]);
      }
    }
    if (!pending.message.empty()) {
      if (!pending.result.ok) {
        AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      }
      ImGui::TextWrapped("%s", pending.message.c_str());
      context.probe.MarkLastItem(probe + ".result");
    }
  }

  const AeEditor::PanelInfo &LibraryPanel::Info() const {
    static const AeEditor::PanelInfo info{LIBRARY_PANEL, Strings::PANEL_LIBRARY, AeEditor::DockSlot::Center, AeEditor::WorkspaceBit(AeEditor::Workspace::Characters),
                                          ImVec2(460.f, 320.f)};
    return info;
  }

  void LibraryPanel::Refresh(Workbench &bench) {
    std::vector<std::string> projects;
    for (const ProjectEntry &entry : bench.Projects()) {
      projects.push_back(entry.id);
    }
    items_ = LibraryItems(*catalog_, bench.Packages(), bench.Selected()->id, RootPalettes(bench.Root(), projects));
    if (chosen_ && std::ranges::find(items_, *chosen_) == items_.end()) {
      // Sigue elegido si el paquete solo cambió de versión.
      const auto same = std::ranges::find_if(items_, [&](const LibraryItem &item) { return item.kind == chosen_->kind && item.id == chosen_->id && item.package == chosen_->package; });
      chosen_ = same != items_.end() && !chosen_->package.empty() ? std::optional<LibraryItem>(*same) : std::nullopt;
    }
    stale_ = false;
  }

  void LibraryPanel::Choose(Workbench &bench, const LibraryItem &item) {
    chosen_ = item;
    insert_ = {};
    insertLine_.clear();
    problem_.clear();
    note_.clear();
    palette_.reset();
    // El alias de un paquete que ya se importa es el declarado; el de uno nuevo, por defecto, su ID.
    const std::optional<DeclaredImport> declared = item.package.empty() ? std::nullopt : ImportOf(bench.Root(), bench.Selected()->catalog, item.package);
    alias_ = declared ? declared->alias : item.package;
    if (item.kind == LibraryKind::Palette) {
      std::string ignored;
      const std::string owner = item.origin.empty() ? bench.Selected()->id : item.origin;
      palette_ = LoadPalette(PalettesFolder(bench.Root(), owner) / AeProject::Text::PathFromUtf8(item.id + ".json"), ignored);
    }
  }

  void LibraryPanel::PreviewPart(AeEditor::PanelContext &context, Workbench &bench, const CharacterCatalog2D &source, const CharacterPart2D &art) {
    if (art.regions.empty() || art.regions.front().page >= source.Pages().size()) {
      return;
    }
    // Su primer dibujo, de la página que publica su catálogo: se lee una vez por pieza elegida.
    const CharacterRegion2D &region = art.regions.front();
    const std::string &key = source.Pages()[region.page].texture;
    if (pageKey_ != key) {
      pageKey_ = key;
      page_ = std::make_unique<sf::Texture>();
      if (!page_->loadFromFile(bench.Root() / "Content" / "Textures" / AeProject::Text::PathFromUtf8(key))) {
        page_.reset();
      }
    }
    if (!page_ || region.rect.width < 1 || region.rect.height < 1) {
      return;
    }
    const float side = PREVIEW_SIDE * context.scale;
    const float zoom = std::max(1.f, std::floor(std::min(side / static_cast<float>(region.rect.width), side / static_cast<float>(region.rect.height))));
    const sf::Sprite sprite(*page_, sf::IntRect({region.rect.left, region.rect.top}, {region.rect.width, region.rect.height}));
    ImGui::Image(sprite, sf::Vector2f(static_cast<float>(region.rect.width) * zoom, static_cast<float>(region.rect.height) * zoom));
    context.probe.MarkLastItem("characterlab.library.preview");
  }

  void LibraryPanel::PackageMark(AeEditor::PanelContext &context, std::set<std::string> &marked, const std::string &id) {
    bool in = marked.contains(id);
    if (ImGui::Checkbox(Strings::LIBRARY_IN_PACKAGE, &in)) {
      if (in) {
        marked.insert(id);
      } else {
        marked.erase(id);
      }
      package_.reset(); // lo preparado llevaba otra lista
    }
    context.probe.MarkLastItem("characterlab.library.pack");
  }

  void LibraryPanel::Detail(AeEditor::PanelContext &context, Workbench &bench, const LibraryItem &item) {
    char line[768];
    const SharedPackage *package = item.package.empty() ? nullptr : bench.Package(item.package);
    const CharacterCatalog2D *source = item.package.empty() ? catalog_.get() : (package != nullptr ? package->catalog.get() : nullptr);
    ImGui::SeparatorText(item.id.c_str());
    if (source == nullptr) {
      return;
    }
    const std::string from = package != nullptr ? package->reference.catalogId + "@" + package->reference.catalogVersion : std::string();
    // Cómo importa ya el proyecto ese paquete, si lo hace: con una versión anterior, antes de tomar nada más hay que actualizarla.
    const std::optional<DeclaredImport> declared = package != nullptr ? ImportOf(bench.Root(), bench.Selected()->catalog, item.package) : std::nullopt;
    const bool outdated = declared && declared->version != package->reference.catalogVersion;

    if (IsPart(item.kind)) {
      const CharacterPart *part = source->Model().FindPart(item.id);
      const CharacterPart2D *art = source->FindArt(item.id);
      if (part != nullptr && art != nullptr) {
        std::snprintf(line, sizeof(line), Strings::LIBRARY_DETAIL_PART, part->slot.c_str(), static_cast<int>(art->fragments.size()), static_cast<int>(art->regions.size()));
        ImGui::TextWrapped("%s", line);
        context.probe.MarkLastItem("characterlab.library.detail");
        PreviewPart(context, bench, *source, *art);
      }
      if (package == nullptr) {
        PackageMark(context, packParts_, item.id);
      } else if (declared && !outdated && std::ranges::find(declared->exports, item.id) != declared->exports.end()) {
        std::snprintf(line, sizeof(line), Strings::LIBRARY_IMPORTED_AS, (declared->alias + ":" + item.id).c_str());
        AeEditor::Widgets::Hint(line);
        context.probe.MarkLastItem("characterlab.library.imported");
      } else if (!outdated) {
        // Importarla: el alias de un paquete que ya se importa no se cambia.
        ImGui::BeginDisabled(declared.has_value());
        ImGui::SetNextItemWidth(160.f * context.scale);
        if (AeEditor::Widgets::InputString("##library-alias", alias_, 0, Strings::LIBRARY_ALIAS)) {
          insert_.plan.reset();
        }
        ImGui::EndDisabled();
        context.probe.MarkLastItem("characterlab.library.alias");
        ImGui::SameLine();
        ImGui::BeginDisabled(alias_.empty() || insert_.plan.has_value());
        if (ImGui::Button(Strings::LIBRARY_IMPORT)) {
          insert_ = {};
          insert_.plan = bench.PlanPartImport(item.package, alias_, item.id, insert_.problems);
          if (insert_.plan) {
            std::snprintf(line, sizeof(line), Strings::LIBRARY_IMPORT_PLAN, item.id.c_str(), from.c_str(), insert_.plan->imported.c_str(), insert_.plan->to.catalogId.c_str(),
                          insert_.plan->to.catalogVersion.c_str(), insert_.plan->from.catalogVersion.c_str());
            insertLine_ = line;
          }
        }
        ImGui::EndDisabled();
        context.probe.MarkLastItem("characterlab.library.import");
      }
    } else if (item.kind == LibraryKind::Rig || item.kind == LibraryKind::Clip) {
      const bool rig = item.kind == LibraryKind::Rig;
      if (rig) {
        if (const CharacterRigTemplate2D *entry = source->FindRigTemplate(item.id)) {
          std::snprintf(line, sizeof(line), Strings::LIBRARY_DETAIL_RIG, entry->rig.revision, entry->rig.scale, entry->rig.canvas.x, entry->rig.canvas.y,
                        static_cast<int>(entry->rig.sockets.size()), entry->rig.projection.c_str());
          ImGui::TextWrapped("%s", line);
          context.probe.MarkLastItem("characterlab.library.detail");
          // Su reposo, o su primera acción, en la primera vista que dibuja.
          const auto action = entry->rig.poses.contains("idle") ? entry->rig.poses.find("idle") : entry->rig.poses.begin();
          if (action != entry->rig.poses.end()) {
            const auto view = std::ranges::find_if(action->second, [](const CharacterPoseFrames2D &frames) { return !frames.empty(); });
            if (view != action->second.end()) {
              std::vector<int> parents;
              for (const CharacterSocket2D &socket : entry->rig.sockets) {
                const std::optional<std::size_t> parent = socket.parent.empty() ? std::nullopt : entry->rig.SocketIndex(socket.parent);
                parents.push_back(parent ? static_cast<int>(*parent) : -1);
              }
              DrawPose(context, entry->rig.canvas, view->front(), parents);
              context.probe.MarkLastItem("characterlab.library.preview");
            }
          }
        }
      } else if (const CharacterClipTemplate2D *entry = source->FindClipTemplate(item.id)) {
        char fps[32];
        std::snprintf(fps, sizeof(fps), "%.4g", static_cast<double>(entry->clip.fps));
        const int views = static_cast<int>(std::ranges::count_if(entry->poses, [](const CharacterPoseFrames2D &frames) { return !frames.empty(); }));
        std::snprintf(line, sizeof(line), Strings::LIBRARY_DETAIL_CLIP, entry->clip.frames, fps, entry->rigRevision, entry->scale, static_cast<int>(entry->sockets.size()), views);
        ImGui::TextWrapped("%s", line);
        context.probe.MarkLastItem("characterlab.library.detail");
        // Sus sockets, cuadro a cuadro a su frecuencia, en la primera vista que coloca.
        const auto view = std::ranges::find_if(entry->poses, [](const CharacterPoseFrames2D &frames) { return !frames.empty(); });
        if (view != entry->poses.end() && entry->clip.fps > 0.f) {
          const std::size_t frame = static_cast<std::size_t>(ImGui::GetTime() * static_cast<double>(entry->clip.fps)) % view->size();
          DrawPose(context, entry->canvas, (*view)[frame], {});
          context.probe.MarkLastItem("characterlab.library.preview");
        }
      }
      if (package == nullptr) {
        PackageMark(context, rig ? packRigs_ : packClips_, item.id);
      } else if (rig ? catalog_->FindRigTemplate(item.id) != nullptr : catalog_->FindClipTemplate(item.id) != nullptr) {
        AeEditor::Widgets::Hint(Strings::LIBRARY_IN_CATALOG);
        context.probe.MarkLastItem("characterlab.library.present");
      } else {
        ImGui::BeginDisabled(insert_.plan.has_value());
        if (ImGui::Button(Strings::LIBRARY_COPY)) {
          insert_ = {};
          insert_.plan = bench.PlanTemplateCopy(item.package, rig ? TemplateKind::Rig : TemplateKind::Clip, item.id, insert_.problems);
          if (insert_.plan) {
            std::snprintf(line, sizeof(line), Strings::LIBRARY_COPY_PLAN, item.id.c_str(), from.c_str(), insert_.plan->to.catalogId.c_str(), insert_.plan->to.catalogVersion.c_str(),
                          insert_.plan->from.catalogVersion.c_str());
            insertLine_ = line;
          }
        }
        ImGui::EndDisabled();
        context.probe.MarkLastItem("characterlab.library.copy");
      }
    } else if (item.kind == LibraryKind::Palette) {
      if (palette_) {
        std::snprintf(line, sizeof(line), Strings::LIBRARY_DETAIL_PALETTE, static_cast<int>(palette_->colors.size()));
        ImGui::TextWrapped("%s", line);
        context.probe.MarkLastItem("characterlab.library.detail");
        const float side = 16.f * context.scale;
        for (std::size_t i = 0; i < palette_->colors.size(); ++i) {
          const Rgba color = palette_->colors[i];
          ImGui::PushID(static_cast<int>(i));
          (void)ImGui::ColorButton("##library-swatch", ImVec4(color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f), ImGuiColorEditFlags_AlphaPreviewHalf,
                                   ImVec2(side, side));
          ImGui::PopID();
          if ((i + 1) % SWATCHES_PER_ROW != 0 && i + 1 < palette_->colors.size()) {
            ImGui::SameLine(0.f, 2.f * context.scale);
          }
        }
      }
      if (!item.origin.empty()) {
        if (ImGui::Button(Strings::LIBRARY_COPY_PALETTE)) {
          note_.clear();
          problem_ = CopyPalette(bench.Root(), item.origin, bench.Selected()->id, item.id);
          if (problem_.empty()) {
            std::snprintf(line, sizeof(line), Strings::LIBRARY_PALETTE_COPIED, item.id.c_str(), item.origin.c_str());
            note_ = line;
            bench.RefreshPalettes();
            stale_ = true;
          }
        }
        context.probe.MarkLastItem("characterlab.library.palette.copy");
      }
    } else {
      std::snprintf(line, sizeof(line), item.kind == LibraryKind::Family ? Strings::LIBRARY_DETAIL_FAMILY : Strings::LIBRARY_DETAIL_PERSPECTIVE, item.tags.c_str());
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.library.detail");
    }

    // Actualizar el paquete (04 §14.2): el proyecto decide cuándo pasa a su versión nueva, con otra publicación de su catálogo.
    if (outdated) {
      std::snprintf(line, sizeof(line), Strings::LIBRARY_UPDATE_HINT, item.package.c_str(), declared->version.c_str(), declared->alias.c_str(),
                    package->reference.catalogVersion.c_str());
      AeEditor::Widgets::Hint(line);
      context.probe.MarkLastItem("characterlab.library.outdated");
      ImGui::BeginDisabled(insert_.plan.has_value());
      if (ImGui::Button(Strings::LIBRARY_UPDATE)) {
        insert_ = {};
        insert_.plan = bench.PlanImportUpdate(item.package, insert_.problems);
        if (insert_.plan) {
          std::snprintf(line, sizeof(line), Strings::LIBRARY_UPDATE_PLAN, insert_.plan->movedImport.c_str(), from.c_str(), insert_.plan->to.catalogId.c_str(),
                        insert_.plan->to.catalogVersion.c_str(), insert_.plan->from.catalogVersion.c_str());
          insertLine_ = line;
        }
      }
      ImGui::EndDisabled();
      context.probe.MarkLastItem("characterlab.library.update");
    }
    if (insert_.plan) {
      ImGui::TextWrapped("%s", insertLine_.c_str());
      context.probe.MarkLastItem("characterlab.library.plan");
    }
    ConfirmPublish(context, *lab_, bench, insert_, "characterlab.library.insert");
    if (!problem_.empty()) {
      AeEditor::Widgets::Error(problem_);
      context.probe.MarkLastItem("characterlab.library.problem");
    }
    if (!note_.empty()) {
      ImGui::TextWrapped("%s", note_.c_str());
      context.probe.MarkLastItem("characterlab.library.note");
    }
  }

  void LibraryPanel::Package(AeEditor::PanelContext &context, Workbench &bench) {
    const bool open = ImGui::CollapsingHeader(Strings::LIBRARY_PACKAGE_TITLE);
    context.probe.MarkLastItem("characterlab.library.package");
    if (!open) {
      return;
    }
    char line[512];
    AeEditor::Widgets::Hint(Strings::LIBRARY_PACKAGE_HINT);
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString("##library-package-id", packageId_, 0, Strings::LIBRARY_PACKAGE_ID)) {
      package_.reset();
    }
    context.probe.MarkLastItem("characterlab.library.package.id");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.f * context.scale);
    if (AeEditor::Widgets::InputString("##library-package-owner", packageOwner_, 0, Strings::LIBRARY_PACKAGE_OWNER)) {
      package_.reset();
    }
    context.probe.MarkLastItem("characterlab.library.package.owner");
    std::snprintf(line, sizeof(line), Strings::LIBRARY_PACKAGE_PICKED, static_cast<int>(packParts_.size()), static_cast<int>(packRigs_.size() + packClips_.size()));
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.library.package.picked");
    ImGui::BeginDisabled(packageId_.empty() || packageOwner_.empty() || package_.has_value());
    if (ImGui::Button(Strings::LIBRARY_PACKAGE_PREPARE)) {
      packageProblems_.clear();
      packageMessage_.clear();
      package_ = bench.PlanPackage(packageId_, packageOwner_, std::vector<std::string>(packParts_.begin(), packParts_.end()),
                                   std::vector<std::string>(packRigs_.begin(), packRigs_.end()), std::vector<std::string>(packClips_.begin(), packClips_.end()), packageProblems_);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("characterlab.library.package.prepare");
    if (package_) {
      std::snprintf(line, sizeof(line), Strings::LIBRARY_PACKAGE_PLAN, package_->to.catalogId.c_str(), package_->to.catalogVersion.c_str(), package_->owner.c_str(),
                    static_cast<int>(package_->parts.size()), static_cast<int>(package_->rigTemplates.size() + package_->clipTemplates.size()),
                    static_cast<int>(package_->files.size()));
      ImGui::TextWrapped("%s", line);
      context.probe.MarkLastItem("characterlab.library.package.plan");
      ImGui::PushID("library-package");
      const bool confirmed = ImGui::Button(Strings::PUBLISH_CONFIRM);
      context.probe.MarkLastItem("characterlab.library.package.confirm");
      ImGui::SameLine();
      const bool cancelled = ImGui::Button(Strings::CANCEL);
      context.probe.MarkLastItem("characterlab.library.package.cancel");
      ImGui::PopID();
      if (confirmed) {
        const PublishResult result = bench.PublishPackage(*package_);
        packageOk_ = result.ok;
        if (result.ok) {
          std::snprintf(line, sizeof(line), Strings::LIBRARY_PACKAGE_DONE, package_->to.catalogId.c_str(), package_->to.catalogVersion.c_str());
          packageMessage_ = line;
        } else {
          packageMessage_ = result.message;
        }
        package_.reset();
        stale_ = true; // la raíz tiene otro paquete, o una versión nueva de uno
      } else if (cancelled) {
        package_.reset();
      }
    }
    if (!packageProblems_.empty()) {
      AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      context.probe.MarkLastItem("characterlab.library.package.problems");
      for (std::size_t i = 0; i < std::min(packageProblems_.size(), SHOWN_PROBLEMS); ++i) {
        WrappedBullet(packageProblems_[i]);
      }
    }
    if (!packageMessage_.empty()) {
      if (!packageOk_) {
        AeEditor::Widgets::Error(Strings::PUBLISH_FAILED);
      }
      ImGui::TextWrapped("%s", packageMessage_.c_str());
      context.probe.MarkLastItem("characterlab.library.package.result");
    }
  }

  void LibraryPanel::Draw(AeEditor::PanelContext &context) {
    Workbench &bench = lab_->Update();
    if (bench.Root().empty() || bench.Selected() == nullptr || !bench.Catalog().catalog) {
      catalog_.reset();
      items_.clear();
      chosen_.reset();
      insert_ = {};
      package_.reset();
      if (bench.Root().empty()) {
        AeEditor::Widgets::Hint(Strings::NO_ROOT);
      } else if (bench.Selected() == nullptr) {
        AeEditor::Widgets::Hint(bench.Projects().empty() ? Strings::NO_PROJECTS : Strings::PROJECT_NONE);
      } else {
        AeEditor::Widgets::Warning(Strings::APPEARANCE_NO_CATALOG);
      }
      return;
    }
    // Otra versión del catálogo, como la que nace al insertar, u otro proyecto: lo preparado era contra la anterior.
    if (bench.Catalog().catalog != catalog_) {
      catalog_ = bench.Catalog().catalog;
      insert_.plan.reset();
      package_.reset();
      if (project_ != bench.Selected()->id) {
        project_ = bench.Selected()->id;
        chosen_.reset();
        insert_ = {};
        packParts_.clear();
        packRigs_.clear();
        packClips_.clear();
        packageProblems_.clear();
        packageMessage_.clear();
        problem_.clear();
        note_.clear();
      }
      stale_ = true;
    }
    if (stale_ || ImGui::IsWindowAppearing()) {
      Refresh(bench); // al volver al panel, las paletas y los paquetes pueden ser otros
    }

    char line[768];
    AeEditor::Widgets::Hint(Strings::LIBRARY_HINT);
    std::string names;
    for (const SharedPackage &package : bench.Packages()) {
      names += (names.empty() ? "" : ", ") + package.reference.catalogId + "@" + package.reference.catalogVersion;
    }
    std::snprintf(line, sizeof(line), Strings::LIBRARY_PACKAGES, names.empty() ? Strings::NO_VALUE : names.c_str());
    ImGui::TextWrapped("%s", line);
    context.probe.MarkLastItem("characterlab.library.packages");
    for (const SharedPackage &package : bench.Packages()) {
      if (!package.catalog) {
        std::snprintf(line, sizeof(line), Strings::LIBRARY_PACKAGE_BROKEN, (package.reference.catalogId + "@" + package.reference.catalogVersion).c_str(),
                      package.problems.empty() ? Strings::NO_VALUE : package.problems.front().c_str());
        AeEditor::Widgets::Warning(line);
      }
    }

    // El filtro: un tipo, o todos, y un texto que se busca en el ID, en el origen y en las etiquetas.
    ImGui::SetNextItemWidth(200.f * context.scale);
    if (ImGui::BeginCombo(Strings::LIBRARY_KIND, kind_ < 0 ? Strings::LIBRARY_ALL : KIND_LABELS[static_cast<std::size_t>(kind_)])) {
      if (ImGui::Selectable(Strings::LIBRARY_ALL, kind_ < 0)) {
        kind_ = -1;
      }
      context.probe.MarkLastItem("characterlab.library.kind.all");
      for (std::size_t k = 0; k < LIBRARY_KINDS; ++k) {
        if (ImGui::Selectable(KIND_LABELS[k], kind_ == static_cast<int>(k))) {
          kind_ = static_cast<int>(k);
        }
        context.probe.MarkLastItem(std::string("characterlab.library.kind.") + KIND_PROBES[k]);
      }
      ImGui::EndCombo();
    }
    context.probe.MarkLastItem("characterlab.library.kind");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.f * context.scale);
    (void)AeEditor::Widgets::InputString("##library-search", search_, 0, Strings::LIBRARY_SEARCH);
    context.probe.MarkLastItem("characterlab.library.search");

    const std::vector<LibraryItem> shown = FilterLibrary(items_, kind_ < 0 ? std::nullopt : std::optional<LibraryKind>(static_cast<LibraryKind>(kind_)), search_);
    std::snprintf(line, sizeof(line), Strings::LIBRARY_COUNT, static_cast<int>(shown.size()));
    AeEditor::Widgets::Hint(line);
    context.probe.MarkLastItem("characterlab.library.count");
    if (shown.empty()) {
      AeEditor::Widgets::Hint(Strings::LIBRARY_NONE);
    }
    std::optional<LibraryItem> picked;
    ImGui::BeginChild("##library-list", ImVec2(0.f, 150.f * context.scale), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY);
    for (const LibraryItem &item : shown) {
      std::snprintf(line, sizeof(line), Strings::LIBRARY_ITEM_LINE, item.id.c_str(), KIND_LABELS[static_cast<std::size_t>(item.kind)],
                    item.origin.empty() ? Strings::LIBRARY_OWN : item.origin.c_str());
      const std::string probe = ItemProbe(item);
      if (ImGui::Selectable((std::string(line) + "##" + probe).c_str(), chosen_ && *chosen_ == item)) {
        picked = item;
      }
      context.probe.MarkLastItem("characterlab.library.item." + probe);
    }
    ImGui::EndChild();
    if (picked) {
      Choose(bench, *picked);
    }

    ImGui::BeginChild("##library-detail", ImVec2(0.f, 0.f), ImGuiChildFlags_None);
    if (chosen_) {
      const LibraryItem item = *chosen_; // la publicación de dentro puede cambiar lo elegido
      Detail(context, bench, item);
    } else {
      AeEditor::Widgets::Hint(Strings::LIBRARY_PICK);
    }
    Package(context, bench);
    ImGui::EndChild();
  }
} // namespace AeCharacterLab
