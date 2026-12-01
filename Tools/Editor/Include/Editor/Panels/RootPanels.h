#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/ProjectView.h"

#include <SFML/Audio/Music.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>

namespace AeEditor {
  class EditorApp;

  // Árbol de la raíz por juego, doble clic lo abre.
  class ExplorerPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::string message_; // resultado de restaurar o terminar una retirada
    bool messageIsError_ = false;

  public:
    explicit ExplorerPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Contenido con miniaturas, filtros, vista previa e importación.
  class ContentPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    AssetFilter filter_;
    std::string selected_; // asset elegido, relativo a Content/
    int revision_ = -1; // revisión con la que se cargaron las miniaturas
    std::map<std::string, std::unique_ptr<sf::Texture>> thumbnails_; // texturas cargadas, por ruta
    std::optional<sf::Font> previewFont_;
    std::optional<sf::RenderTexture> fontSample_;
    std::string fontPath_; // la fuente del texto de muestra
    std::optional<sf::Music> music_; // audio de la vista previa, cargado al pedirlo
    std::string musicPath_;
    AssetPreview preview_;
    std::string previewPath_;
    std::string message_;
    bool messageIsError_ = false;

    const sf::Texture *Thumbnail(const std::string &path);
    void DrawPreview(PanelContext &context, const AssetEntry &asset);

  public:
    explicit ContentPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
    const AssetFilter &Filter() const { return filter_; }
    const std::string &Selected() const { return selected_; }
    const AssetPreview &Preview() const { return preview_; }
    const sf::Texture *ThumbnailOf(const std::string &path) { return Thumbnail(path); } // para las pruebas
    bool HasFontSample() const { return fontSample_.has_value(); } // el texto de muestra se dibujó con la fuente elegida
  };

  // Detalles del juego o del archivo elegido.
  class DetailsPanel final : public EditorPanel {
  private:
    // El menú tal como está en los campos.
    struct MenuDraft {
      std::string title;
      std::string controls;
      int order = 0; // 0 sin posición fija
      bool visible = true;

      bool operator==(const MenuDraft &) const = default;
    };

    EditorApp &app_;
    std::string editing_; // juego cuyo menú está en los campos
    int revision_ = -1;
    MenuDraft draft_; // lo que hay en los campos
    MenuDraft base_; // menú leído, un campo igual no lo tocó el usuario
    bool changedOnDisk_ = false; // otro escritor cambió un campo aún sin guardar
    bool retry_ = false; // chocó con otro escritor, repetir puede funcionar
    std::string message_;
    bool messageIsError_ = false;
    std::string removeId_; // juego que se va a retirar
    std::vector<std::string> removeFiles_; // lo que se moverá a .ae-trash, para confirmarlo antes

  public:
    explicit DetailsPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };
} // namespace AeEditor
