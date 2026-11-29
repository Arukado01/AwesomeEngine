#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace AeProject {
  // Integración del motor a la que apunta binding.
  struct Binding {
    std::string_view id; // valor del campo binding, por ejemplo "ctx.save"
    std::string_view header; // cabecera que la expone, vacía si aún no existe
    bool available; // false si está planificada y nadie puede usarla
  };

  const Binding *FindBinding(std::string_view id); // nullptr si el motor no conoce esa integración

  // Ficha de capacidad con su prueba de aceptación.
  struct Module {
    std::string id; // capacidad que provee, igual que su archivo
    int version = 0; // versión fijada por la unidad de catálogo
    bool available = false; // status available, si no planned
    std::string phase; // fase en la que se publica cuando está planificada
    std::vector<std::string> dependencies; // capacidades que arrastra por requires
    std::vector<std::string> conflicts; // capacidades que no pueden convivir con esta
    std::vector<std::string> buildOptions; // opciones de CMake que deben estar en ON
    std::string binding; // integración conocida del motor
    std::string summary; // qué hace, en una frase
    std::string example; // uso mínimo en código
    std::string acceptanceTest; // prueba que respalda su publicación
    std::string file; // ruta relativa para los mensajes
  };

  // Ficha de perfil con capacidades versionadas.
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

  // Catálogo validado, nada carga si una ficha falla.
  struct Catalog {
    std::filesystem::path root; // Tools/ProjectGenerator con Catalog/ y Templates/
    int catalogVersion = 0; // versión que fijan los descriptores en su campo catalogVersion
    std::string summary; // descripción de esta versión del catálogo
    std::vector<std::string> buildOptions; // opciones booleanas de CMake registradas
    std::vector<std::string> legacyScenes; // escenas heredadas sin descriptor que ningún proyecto puede reutilizar
    std::vector<std::string> reservedIds; // nombres globales que chocarían con un proyecto
    std::map<std::string, Module> modules; // por ID, en orden ordinal
    std::map<std::string, Profile> profiles; // por clave id@versión
    std::string fingerprint; // SHA-256 de todos los archivos del catálogo y las plantillas

    const Module *FindModule(std::string_view id) const;
    const Profile *FindProfile(std::string_view key) const;
    bool HasBuildOption(std::string_view option) const;
    std::string ReservedReason(std::string_view id) const; // por qué un ID está reservado, vacío si libre
  };

  Catalog LoadCatalog(const std::filesystem::path &root); // lanza Failure(Invalid) con todos los problemas
} // namespace AeProject
