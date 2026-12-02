#pragma once

#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/Palette.h"

#include "Graphics/Characters/CharacterCatalog2D.h"
#include "ProjectGenerator/Descriptor.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Sesión de CharacterLab que comparten los paneles.
namespace AeCharacterLab {
  // Proyecto que declara catálogo de personajes.
  struct ProjectEntry {
    std::string id; // ID del juego
    AeProject::CharacterCatalogRef catalog;
  };

  // Catálogo del proyecto validado, o su fallo.
  struct CatalogStatus {
    std::shared_ptr<const CharacterCatalog2D> catalog; // vacío si no se pudo abrir
    std::vector<std::string> problems; // una línea por problema, en inglés como los del motor
  };

  class Workbench {
  public:
    using Report = std::function<void(bool error, const std::string &text)>; // hacia la Consola del editor

    static constexpr double AUTOSAVE_DELAY = 2.0; // segundos sin tocar el dibujo antes de guardarlo solo

  private:
    Report report_;
    std::filesystem::path root_; // vacía sin raíz abierta
    int viewRevision_ = -1; // la lectura de descriptores que ya se aplicó
    std::vector<ProjectEntry> projects_;
    std::string selected_; // ID del proyecto elegido
    CatalogStatus catalog_;
    AeProject::CharacterCatalogRef loadedRef_; // referencia con la que se abrió el catálogo
    std::vector<std::string> drawings_;
    std::optional<DrawingDocument> document_;
    std::uint64_t serial_ = 0; // sube al abrir, crear o cerrar un dibujo
    std::string drawingName_;
    std::uint64_t savedRevision_ = 0; // revisión del documento que está en el disco
    std::uint64_t seenRevision_ = 0; // última revisión observada por Tick
    double changedAt_ = 0.0; // cuándo vio Tick esa revisión
    std::string saveProblem_; // último fallo al guardar
    std::vector<Palette> palettes_; // paletas del proyecto, o la básica

    void Say(bool error, const std::string &text) const;
    bool Place(std::string name, DrawingDocument document, std::string &problem); // guarda un dibujo nuevo y lo abre
    std::string FreeName(const std::vector<std::string> &taken, std::string base) const; // «base», «base-2», «base-3»...
    void LoadCatalog(const ProjectEntry &entry); // lo abre con el Character System y anota el resultado
    bool Persist(); // guarda si hay cambios, false si falló
    void Drop(); // olvida el dibujo abierto, sin guardar

  public:
    explicit Workbench(Report report = nullptr);
    ~Workbench(); // guarda el dibujo abierto

    Workbench(const Workbench &) = delete;
    Workbench &operator=(const Workbench &) = delete;

    // Sincroniza con la raíz, guardando al cambiarla.
    void Sync(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games, int revision);
    const std::filesystem::path &Root() const { return root_; }
    const std::vector<ProjectEntry> &Projects() const { return projects_; }
    const ProjectEntry *Selected() const;
    // Cambia de proyecto guardando el dibujo anterior.
    bool Select(std::string_view project);
    const CatalogStatus &Catalog() const { return catalog_; }
    const std::vector<std::string> &Drawings() const { return drawings_; }
    void RefreshDrawings();
    std::filesystem::path Folder() const; // carpeta de dibujos del proyecto

    bool Create(std::string_view name, int width, int height, std::string &problem); // lo crea, lo guarda y lo abre
    bool Open(std::string_view name, std::string &problem);
    bool Close(std::string &problem); // guarda antes, si falla sigue abierto
    DrawingDocument *Document() { return document_ ? &*document_ : nullptr; }
    const DrawingDocument *Document() const { return document_ ? &*document_ : nullptr; }
    std::uint64_t DocumentSerial() const { return serial_; } // otro dibujo puede ocupar la misma dirección que el anterior
    const std::string &DrawingName() const { return drawingName_; }
    std::filesystem::path DrawingPath() const; // vacía sin dibujo abierto
    bool Dirty() const { return document_ && document_->Revision() != savedRevision_; }
    bool Save(std::string &problem); // ahora mismo, si hay cambios
    void Tick(double now); // autoguarda tras AUTOSAVE_DELAY segundos sin tocar los cambios
    const std::string &SaveProblem() const { return saveProblem_; }

    // Paletas del proyecto elegido.
    const std::vector<Palette> &Palettes() const { return palettes_; }
    void RefreshPalettes();
    bool StorePalette(const Palette &palette, std::string &problem); // crea o sustituye <nombre>.json
    std::string NewPaletteName(std::string_view base) const; // un nombre libre a partir de base
    bool ImportPalette(const std::filesystem::path &file, std::string &problem); // .gpl, .hex o una paleta de CharacterLab
    std::optional<std::filesystem::path> ExportPalette(const Palette &palette, std::string &problem); // <nombre>.gpl y .hex en exports/

    // Las hojas de sprites entran por la mesa.
    bool CreateFromImage(const std::filesystem::path &file, std::string &problem); // dibujo nuevo con el tamaño de la imagen
    bool ImportLayer(const std::filesystem::path &file, std::string &problem); // capa nueva en el dibujo abierto, recortada al lienzo
    std::optional<std::filesystem::path> ExportImage(bool activeLayer, std::string &problem); // compuesto o capa activa, en exports/
  };
} // namespace AeCharacterLab
