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

// La sesión de CharacterLab sin interfaz (R34), compartida por los paneles de «Personajes»: raíz, proyecto, catálogo y dibujo.
namespace AeCharacterLab {
  // Un proyecto de la raíz que declara catálogo de personajes en su descriptor.
  struct ProjectEntry {
    std::string id; // ID del juego
    AeProject::CharacterCatalogRef catalog;
  };

  // El catálogo del proyecto elegido, abierto y validado entero por el Character System, o por qué no se pudo.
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
    std::filesystem::path root_; // vacía: no hay raíz abierta
    int viewRevision_ = -1; // la lectura de descriptores que ya se aplicó
    std::vector<ProjectEntry> projects_;
    std::string selected_; // ID del proyecto elegido; vacío si ninguno
    CatalogStatus catalog_;
    AeProject::CharacterCatalogRef loadedRef_; // la referencia con la que se abrió (o se intentó abrir) catalog_
    std::vector<std::string> drawings_;
    std::optional<DrawingDocument> document_;
    std::uint64_t serial_ = 0; // sube cada vez que se abre, se crea o se cierra un dibujo
    std::string drawingName_;
    std::uint64_t savedRevision_ = 0; // revisión del documento que está en el disco
    std::uint64_t seenRevision_ = 0; // última revisión observada por Tick
    double changedAt_ = 0.0; // cuándo vio Tick esa revisión, en el reloj de quien llama
    std::string saveProblem_; // último fallo al guardar; vacío si el último guardado salió bien
    std::vector<Palette> palettes_; // las del proyecto elegido; sin ninguna guardada, la básica

    void Say(bool error, const std::string &text) const;
    bool Place(std::string name, DrawingDocument document, std::string &problem); // guarda un dibujo nuevo y lo abre
    std::string FreeName(const std::vector<std::string> &taken, std::string base) const; // «base», «base-2», «base-3»...
    void LoadCatalog(const ProjectEntry &entry); // lo abre con el Character System y anota el resultado
    bool Persist(); // guarda si hay cambios; false si falló, con la causa en saveProblem_
    void Drop(); // olvida el dibujo abierto, sin guardar

  public:
    explicit Workbench(Report report = nullptr);
    ~Workbench(); // guarda el dibujo abierto

    Workbench(const Workbench &) = delete;
    Workbench &operator=(const Workbench &) = delete;

    // Cada frame, con la raíz del editor y sus descriptores. Otra raíz guarda y cierra el dibujo y olvida el proyecto.
    void Sync(const std::filesystem::path &root, const std::vector<AeProject::Descriptor> &games, int revision);
    const std::filesystem::path &Root() const { return root_; }
    const std::vector<ProjectEntry> &Projects() const { return projects_; }
    const ProjectEntry *Selected() const;
    // Guarda y cierra el dibujo del proyecto anterior, abre el catálogo del nuevo y lista sus dibujos.
    bool Select(std::string_view project);
    const CatalogStatus &Catalog() const { return catalog_; }
    const std::vector<std::string> &Drawings() const { return drawings_; }
    void RefreshDrawings();
    std::filesystem::path Folder() const; // la de los dibujos del proyecto elegido; vacía sin proyecto

    bool Create(std::string_view name, int width, int height, std::string &problem); // lo crea, lo guarda y lo abre
    bool Open(std::string_view name, std::string &problem);
    bool Close(std::string &problem); // guarda antes; si no puede, el dibujo sigue abierto
    DrawingDocument *Document() { return document_ ? &*document_ : nullptr; }
    const DrawingDocument *Document() const { return document_ ? &*document_ : nullptr; }
    std::uint64_t DocumentSerial() const { return serial_; } // otro dibujo puede ocupar la misma dirección que el anterior
    const std::string &DrawingName() const { return drawingName_; }
    std::filesystem::path DrawingPath() const; // vacía sin dibujo abierto
    bool Dirty() const { return document_ && document_->Revision() != savedRevision_; }
    bool Save(std::string &problem); // ahora mismo, si hay cambios
    void Tick(double now); // autoguardado: con cambios y AUTOSAVE_DELAY segundos sin tocarlos
    const std::string &SaveProblem() const { return saveProblem_; }

    // Paletas del proyecto elegido, en .ae-characterlab/<ID>/palettes/; los dibujos del proyecto las comparten.
    const std::vector<Palette> &Palettes() const { return palettes_; }
    void RefreshPalettes();
    bool StorePalette(const Palette &palette, std::string &problem); // crea o sustituye <nombre>.json
    std::string NewPaletteName(std::string_view base) const; // un nombre libre a partir de base
    bool ImportPalette(const std::filesystem::path &file, std::string &problem); // .gpl, .hex o una paleta de CharacterLab
    std::optional<std::filesystem::path> ExportPalette(const Palette &palette, std::string &problem); // <nombre>.gpl y .hex en exports/

    // Imágenes PNG (04 §9.1): las hojas de sprites llegan por la mesa de importación (5B.3).
    bool CreateFromImage(const std::filesystem::path &file, std::string &problem); // dibujo nuevo con el tamaño y el nombre de la imagen
    bool ImportLayer(const std::filesystem::path &file, std::string &problem); // capa nueva en el dibujo abierto, recortada al lienzo
    std::optional<std::filesystem::path> ExportImage(bool activeLayer, std::string &problem); // compuesto o capa activa, en exports/
  };
} // namespace AeCharacterLab
