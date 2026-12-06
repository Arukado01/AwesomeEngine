#pragma once

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// Los dos maniquíes de prueba, dibujados y montados por guion.
namespace AeMannequins {
  inline constexpr const char *WORKSHOP = "MannequinWorkshop"; // proyecto donde se montan y revisan
  inline constexpr const char *WORKSHOP_CATALOG = "mannequin-workshop";
  inline constexpr const char *WORKSHOP_VERSION = "1.6.0"; // la versión de su catálogo con todo publicado
  inline constexpr const char *PACKAGE = "mannequins"; // el paquete compartido que viaja con el motor
  inline constexpr const char *PACKAGE_FOLDER = "Mannequins"; // su carpeta en Content/Characters/ y en Content/Textures/
  inline constexpr const char *PACKAGE_VERSION = "1.0.0";

  // Acción con cuadros y ritmo de su clip.
  struct ActionSpec {
    std::string id;
    int frames = 1;
    float fps = 1.f;
    bool loop = true;
    int stride = 0; // avance por cuadro, 0 no avanza
  };
  const std::vector<ActionSpec> &Actions(); // acciones del juego base

  // Uno de los dos maniquíes.
  struct Kind {
    std::string name; // prefijo de piezas y plantillas
    std::string definition;
    std::string rig;
    std::string rigTemplate;
    std::string projection;
    CharacterPoint canvas;
    CharacterPoint root; // los pies, en el lienzo
    int directions = 4;
    bool lateral = false; // vista lateral pura sin profundidad
    std::vector<CharacterView> drawn; // vistas con dibujo propio
    std::vector<CharacterView> outputs; // vistas distintas que da
    std::vector<std::string> parts;
  };
  const std::vector<Kind> &Kinds();
  std::string ClipId(std::string_view action); // clip de cada acción, sin chocar con los del juego
  std::string ClipTemplateId(const Kind &kind, std::string_view action); // «mannequin.side.walk»

  // Monta la raíz de trabajo con los maniquíes.
  bool Build(const std::filesystem::path &root, const std::filesystem::path &generator, std::vector<std::string> &problems, std::vector<std::string> *notes = nullptr);
  // Archivos del paquete compartido montado.
  std::map<std::string, std::string> PackageFiles(const std::filesystem::path &root);
  // Archivos de una carpeta Content cualquiera.
  std::map<std::string, std::string> ContentFiles(const std::filesystem::path &content);
  // Diferencias entre dos juegos de archivos.
  std::vector<std::string> Differences(const std::map<std::string, std::string> &expected, const std::map<std::string, std::string> &found);
  // Exporta hojas de contacto por maniquí y vista.
  bool ExportSheets(const std::filesystem::path &root, const std::filesystem::path &folder, int scale, std::vector<std::string> &problems);
} // namespace AeMannequins
