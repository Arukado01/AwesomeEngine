#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  // Integración del motor a la que puede apuntar el campo binding de un módulo.
  struct Binding {
    std::string_view id; // valor del campo binding, por ejemplo "ctx.save"
    std::string_view header; // cabecera del motor que la expone; vacía si todavía no existe
    bool available; // false: integración planificada, ningún módulo disponible puede usarla
  };

  const Binding *FindBinding(std::string_view id); // nullptr si el motor no conoce esa integración

  // Ficha de Catalog/Modules/<id>.json: una capacidad con su prueba de aceptación.
  struct Module {
    std::string id; // capacidad que provee; coincide con el nombre del archivo
    int version = 0; // versión fijada por la unidad de catálogo
    bool available = false; // status "available"; si es false está "planned"
    std::string phase; // fase en la que se publica cuando está planificada
    std::vector<std::string> dependencies; // campo "requires": capacidades que arrastra
    std::vector<std::string> conflicts; // capacidades que no pueden convivir con esta
    std::vector<std::string> buildOptions; // opciones de CMake que deben estar en ON
    std::string binding; // integración conocida del motor
    std::string summary; // qué hace, en una frase
    std::string example; // uso mínimo en código
    std::string acceptanceTest; // prueba que respalda su publicación
    std::string file; // ruta relativa a la raíz de la herramienta, para los mensajes
  };

  // Ficha de Catalog/Profiles/<id>@<versión>.json: un preset versionado de capacidades.
  struct Profile {
    std::string id; // nombre sin versión, por ejemplo "minimal"
    int version = 0; // versión exacta que guarda el descriptor
    bool available = false; // solo un perfil disponible se puede seleccionar
    std::string phase; // fase en la que se publica cuando está planificado
    std::string context; // agrupación de autoría, por ejemplo "general" o "tactical"
    std::string templateId; // plantilla que crea las cuatro fuentes, por ejemplo "scene-basic@1"
    std::vector<std::string> required; // siempre activas
    std::vector<std::string> defaults; // activas salvo que el autor las desactive
    std::vector<std::string> optional; // solo sugerencias para el autor
    std::string summary; // qué ofrece, en una frase
    std::string example; // comando de ejemplo
    std::string acceptanceTest; // prueba que respalda su publicación
    std::string file; // ruta relativa a la raíz de la herramienta

    std::string Key() const { return id + "@" + std::to_string(version); } // "minimal@1"
  };

  // Catálogo completo y validado; nada se carga si una ficha es inválida.
  struct Catalog {
    std::filesystem::path root; // Tools/ProjectGenerator: contiene Catalog/ y Templates/
    int catalogVersion = 0; // versión que fijan los descriptores en su campo catalogVersion
    std::string summary; // descripción de esta versión del catálogo
    std::vector<std::string> buildOptions; // opciones booleanas de CMake registradas
    std::vector<std::string> legacyScenes; // escenas heredadas sin descriptor que ningún proyecto puede reutilizar
    std::vector<std::string> reservedIds; // nombres globales del motor que chocarían con un namespace de proyecto
    std::map<std::string, Module> modules; // por ID, en orden ordinal
    std::map<std::string, Profile> profiles; // por clave id@versión
    std::string fingerprint; // SHA-256 de todos los archivos del catálogo y las plantillas

    const Module *FindModule(std::string_view id) const;
    const Profile *FindProfile(std::string_view key) const;
    bool HasBuildOption(std::string_view option) const;
    std::string ReservedReason(std::string_view id) const; // por qué un ID está reservado; vacío si está libre
  };

  Catalog LoadCatalog(const std::filesystem::path &root); // lanza Failure(Invalid) con todos los problemas
} // namespace AeProject
