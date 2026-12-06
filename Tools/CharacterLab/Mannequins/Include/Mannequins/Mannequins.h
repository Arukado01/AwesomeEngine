#pragma once

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// Los dos maniquíes de prueba del motor (Docs 04 §19, R47 y CH-08): un guion los dibuja píxel a píxel con las formas del editor de dibujo
// (líneas, elipses y rectángulos), monta sus esqueletos y sus acciones con las operaciones del panel Rig y de la línea de tiempo, guarda sus
// plantillas y los publica como paquete compartido de la biblioteca. Ejecutarlo dos veces da los mismos bytes.
namespace AeMannequins {
  inline constexpr const char *WORKSHOP = "MannequinWorkshop"; // el proyecto de la raíz de trabajo, donde se montan y se revisan
  inline constexpr const char *WORKSHOP_CATALOG = "mannequin-workshop";
  inline constexpr const char *WORKSHOP_VERSION = "1.6.0"; // la versión de su catálogo con todo publicado
  inline constexpr const char *PACKAGE = "mannequins"; // el paquete compartido que viaja con el motor
  inline constexpr const char *PACKAGE_FOLDER = "Mannequins"; // su carpeta en Content/Characters/ y en Content/Textures/
  inline constexpr const char *PACKAGE_VERSION = "1.0.0";

  // Una acción del juego base, con los cuadros y el ritmo de su clip.
  struct ActionSpec {
    std::string id;
    int frames = 1;
    float fps = 1.f;
    bool loop = true;
    int stride = 0; // unidades del suelo que avanza por cuadro; 0: no avanza
  };
  const std::vector<ActionSpec> &Actions(); // reposo, andar, correr, saltar (subir, arriba y caer), aterrizar, agacharse, golpe y muerte

  // Uno de los dos maniquíes: el lateral, de seis piezas, o el de ocho direcciones en vista elevada, de piernas y torso.
  struct Kind {
    std::string name; // «side» o «iso»: prefijo de sus piezas, y parte del nombre de sus plantillas de clip
    std::string definition;
    std::string rig;
    std::string rigTemplate;
    std::string projection;
    CharacterPoint canvas;
    CharacterPoint root; // los pies, en el lienzo
    int directions = 4;
    bool lateral = false; // vista de lado pura: la profundidad no desplaza las piezas
    std::vector<CharacterView> drawn; // las vistas con dibujo propio; las demás salen por espejo o las sustituye otra
    std::vector<CharacterView> outputs; // las vistas distintas que da: las dibujadas y sus espejos
    std::vector<std::string> parts;
  };
  const std::vector<Kind> &Kinds();
  std::string ClipId(std::string_view action); // «mannequin.walk»: el clip de cada acción, el mismo para los dos, con un nombre que no choca con los de un juego
  std::string ClipTemplateId(const Kind &kind, std::string_view action); // «mannequin.side.walk»

  // Monta la raíz de trabajo en una carpeta vacía o que no existe: el proyecto con los dos maniquíes, sus plantillas y el paquete compartido.
  // generator es la carpeta Tools/ProjectGenerator del motor. false y una línea por causa si algo falla. notes recibe lo que midió: cuánto
  // se doblan las articulaciones y cuánto cambia la silueta de cada acción.
  bool Build(const std::filesystem::path &root, const std::filesystem::path &generator, std::vector<std::string> &problems, std::vector<std::string> *notes = nullptr);
  // Los archivos del paquete compartido de una raíz ya montada: ruta relativa a Content/, con «/», y sus bytes.
  std::map<std::string, std::string> PackageFiles(const std::filesystem::path &root);
  // Los archivos de una carpeta Content/ cualquiera, con las mismas claves: la copia del paquete que viaja con el motor.
  std::map<std::string, std::string> ContentFiles(const std::filesystem::path &content);
  // Lo que cambia entre dos juegos de archivos, una línea por archivo; los de texto se comparan sin distinguir CRLF de LF.
  std::vector<std::string> Differences(const std::map<std::string, std::string> &expected, const std::map<std::string, std::string> &found);
  // Las hojas de contacto de la revisión visual (04 §18) de una raíz ya montada: una por maniquí y vista, con una fila por acción, a la
  // escala pedida (de 1 a 8).
  bool ExportSheets(const std::filesystem::path &root, const std::filesystem::path &folder, int scale, std::vector<std::string> &problems);
} // namespace AeMannequins
