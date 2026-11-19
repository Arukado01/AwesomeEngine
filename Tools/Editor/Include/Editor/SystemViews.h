#pragma once

#include "Managers/SaveManager.h"
#include "Utils/InputBindings.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Lo que los paneles de los sistemas del motor (4C.8, Docs 12 §7) calculan sin dibujar: se prueba sin ventana.
namespace AeEditor {
  // Tiempos de frame de una sesión: p50 y p95 sin guardar cada muestra, con un histograma de casillas fijas.
  class FrameStats {
  public:
    static constexpr float BIN_MS = 0.01f; // ancho de cada casilla, en milisegundos
    static constexpr float MAX_MS = 250.f; // lo que pase de aquí cuenta en la última casilla

    void Add(float milliseconds); // una muestra; las negativas o no finitas no cuentan
    void Reset();
    std::uint64_t Count() const { return count_; }
    float Last() const { return last_; }
    float Max() const { return max_; }
    float Mean() const;
    // El valor bajo el que queda esa fracción de las muestras (0,5 es p50), con la precisión de una casilla; 0 sin muestras.
    float Percentile(float fraction) const;

  private:
    std::vector<std::uint32_t> bins_; // vacío hasta la primera muestra: no ocupa memoria si nadie mide
    std::uint64_t count_ = 0;
    double sum_ = 0.0;
    float last_ = 0.f;
    float max_ = 0.f;
  };

  // Un control enlazado en palabras para el panel Entrada: «Teclado: Espacio», «Mando 0: Sur», «Mando 1: eje X-».
  std::string DescribeBinding(const Input::Binding &binding);

  // Una carga fallida que ResourceManager dejó en el registro: «Failed to load texture: hero.png».
  struct ResourceFailure {
    std::string kind; // texture, sound, font o music, como lo escribe el motor
    std::string name; // relativo a la carpeta de su tipo dentro de Content/

    bool operator==(const ResourceFailure &) const = default;
  };
  std::optional<ResourceFailure> ParseResourceFailure(std::string_view message); // vacío si el mensaje es de otra cosa

  // El valor de una clave de Save.json escrito a mano en el panel Guardado: JSON, como queda en el archivo.
  std::optional<nlohmann::json> ParseSaveValue(std::string_view text, std::string &error); // vacío y la causa si no es JSON

  // Un cambio de Save.json pedido en el panel Guardado; solo se aplica cuando el usuario lo confirma.
  struct SaveChange {
    std::string key;
    std::optional<nlohmann::json> value; // vacío: borrar la clave
  };
  // Por la API pública del motor, y escrito enseguida con Flush: no queda nada pendiente para el cierre del editor.
  SaveResult ApplySaveChange(SaveManager &save, const SaveChange &change);
  // Save.json se puede editar: el motor lo leyó, o no existía. Si estaba dañado, el motor no lo sobrescribe y el panel tampoco.
  bool SaveEditable(const SaveManager &save);
} // namespace AeEditor
