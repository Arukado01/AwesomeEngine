#pragma once

#include "ProjectGenerator/Diagnostics.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace AeProject {
  struct Catalog;

  constexpr int SCHEMA_VERSION = 1; // única versión de descriptor que lee esta herramienta
  constexpr std::size_t MAX_TITLE_LENGTH = 64; // caracteres, el botón parte el título por espacios
  constexpr std::size_t MAX_CONTROLS_LENGTH = 1000; // caracteres de la pantalla de ayuda del menú
  constexpr int MAX_MENU_ORDER = 999; // posición más alta que admite menu.order

  // Botón del menú, oculto registra la escena sin botón.
  struct MenuEntry {
    bool visible = true; // si aparece en el menú principal
    std::string title; // texto del botón, en UTF-8
    std::string controls; // ayuda de la pantalla de controles, en UTF-8
    std::optional<int> order = std::nullopt; // posición del botón desde 1, sin valor va detrás por ID
  };

  // Catálogo de personajes que abre el Character System.
  struct CharacterCatalogRef {
    std::string catalogId; // identidad del catálogo, por ejemplo "plaguefront"
    std::string catalogVersion; // versión exacta del arte, por ejemplo "1.0.0"
    std::string manifest; // ruta relativa a Content/
  };

  // Descriptor v1, única fuente del menú, registro y compilación.
  struct Descriptor {
    int schemaVersion = SCHEMA_VERSION; // versión del formato de este archivo
    int catalogVersion = 0; // versión del catálogo de módulos con la que se resolvió
    std::string id; // escena, namespace y prefijo de las cuatro rutas
    std::string profile; // perfil exacto, por ejemplo "minimal@1"
    std::vector<std::string> enable; // capacidades pedidas por el autor fuera del perfil
    std::vector<std::string> disable; // defaults del perfil que el autor apaga
    std::vector<std::pair<std::string, std::string>> enableWhen; // capacidad -> opción de CMake que la activa
    std::vector<std::string> parts; // pares auxiliares Games/{Include,Source}/<ID>/<Parte>
    std::vector<std::string> assets; // rutas relativas a Content/ que el proyecto necesita
    MenuEntry menu; // botón y ayuda del menú
    std::optional<CharacterCatalogRef> characterCatalog; // vacío sin catálogo de personajes
    std::string file; // Games/Projects/<ID>.json, para los mensajes
  };

  // Lee la forma del descriptor acumulando problemas.
  std::optional<Descriptor> ParseDescriptor(std::string_view bytes, const std::string &file,
                                            std::vector<Problem> &problems);

  // Reglas comunes al descriptor leído y al de create.
  void ValidateDescriptor(const Descriptor &descriptor, const Catalog &catalog, std::vector<Problem> &problems);

  // Un ID sirve de namespace, archivo y escena.
  void ValidateIdentifier(std::string_view name, const Catalog &catalog, const std::string &file,
                          const std::string &field, bool part, std::vector<Problem> &problems);

  std::string SerializeDescriptor(const Descriptor &descriptor); // bytes canónicos que publica create
  std::string AddPartToDescriptor(std::string_view bytes, std::string_view part); // solo toca "parts"
  std::string SetAssetsInDescriptor(std::string_view bytes, const std::vector<std::string> &assets); // solo toca "assets"
  std::string SetMenuInDescriptor(std::string_view bytes, const MenuEntry &menu); // solo toca "menu"
  // Solo cambia characterCatalog al publicar desde CharacterLab.
  std::string SetCharacterCatalogInDescriptor(std::string_view bytes, const CharacterCatalogRef &reference);
} // namespace AeProject
