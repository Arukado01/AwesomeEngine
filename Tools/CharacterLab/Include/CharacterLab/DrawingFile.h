#pragma once

#include "CharacterLab/DrawingDocument.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Borradores de dibujo en disco (Docs 04 §9.2): un JSON por dibujo con cada capa como PNG en Base64, dentro de la raíz.
namespace AeCharacterLab {
  inline constexpr std::string_view DRAWING_FORMAT = "awesome-characterlab-drawing";
  inline constexpr int DRAWING_SCHEMA = 1;
  inline constexpr std::size_t MAX_DRAWING_NAME = 48;

  // Lo que se escribe de un dibujo, sin su historial (H-56): copiarlo es barato, porque las imágenes de las capas se comparten.
  struct DrawingSnapshot {
    int width = 0;
    int height = 0;
    Symmetry symmetry;
    LayerId active = 0;
    std::vector<Layer> layers; // de abajo arriba; mientras alguien retiene una imagen, pintar en su capa la copia antes
  };
  DrawingSnapshot Snapshot(const DrawingDocument &document);

  // El PNG en Base64 de cada capa ya codificada (H-56). Retiene la imagen: si la capa sigue con el mismo puntero, no cambió.
  class LayerPngCache {
  private:
    struct Entry {
      std::shared_ptr<const Bitmap> pixels;
      std::string png;
    };
    std::map<LayerId, Entry> entries_;
    std::size_t encoded_ = 0;

  public:
    std::optional<std::string> Encode(const Layer &layer); // el de antes si es la misma imagen; si no, la codifica y lo recuerda
    void Keep(const std::vector<Layer> &layers); // olvida las capas que ya no están
    std::size_t Encoded() const { return encoded_; } // cuántas imágenes ha codificado desde que existe
    std::size_t Size() const { return entries_.size(); } // capas que recuerda
  };

  // Bytes canónicos: claves en orden fijo, sangría de dos espacios y salto final. El mismo dibujo da los mismos bytes.
  std::optional<std::string> WriteDrawing(const DrawingDocument &document, std::string &problem);
  // Lo mismo desde una instantánea; con caché, solo se codifican las capas que cambiaron, y los bytes son los mismos.
  std::optional<std::string> WriteDrawing(const DrawingSnapshot &drawing, std::string &problem, LayerPngCache *cache = nullptr);
  // Lectura estricta: formato, versión, campos conocidos, PNG válidos del tamaño del lienzo y el documento entero.
  std::optional<DrawingDocument> ReadDrawing(std::string_view bytes, std::string &problem);

  // Carpeta de los dibujos de un proyecto: <raíz>/Games/Projects/.ae-characterlab/<ID>/drawings/, fuera de Content/.
  std::filesystem::path DrawingsFolder(const std::filesystem::path &root, std::string_view project);
  // Letras ASCII, dígitos, «-» y «_», hasta 48, empezando por letra o dígito; nunca un nombre reservado de Windows.
  bool ValidDrawingName(std::string_view name, std::string &problem);
  std::vector<std::string> ListDrawings(const std::filesystem::path &folder); // los nombres, sin «.json», ordenados
  // Escribe sin dejar el archivo a medias: bloqueo, temporal en la misma carpeta y sustitución atómica. Vacío si salió bien.
  std::string WriteAtomically(const std::filesystem::path &file, std::string_view bytes);
  std::string SaveDrawing(const std::filesystem::path &file, const DrawingDocument &document);
  std::string SaveDrawing(const std::filesystem::path &file, const DrawingSnapshot &drawing, LayerPngCache *cache = nullptr); // vale en otro hilo
  std::optional<DrawingDocument> LoadDrawing(const std::filesystem::path &file, std::string &problem);

  // Imágenes sueltas: importar y exportar PNG RGBA (04 §9.1). Escribir da los mismos bytes para la misma imagen.
  inline constexpr int MAX_IMPORT_SIDE = 8192; // una imagen mayor no se importa: el tope de una página de catálogo
  std::optional<Bitmap> ReadPng(const std::filesystem::path &file, std::string &problem);
  std::optional<Bitmap> ReadPngBytes(std::string_view bytes, std::string &problem); // lo mismo, con los bytes ya leídos y sin el nombre
  std::string WritePng(const std::filesystem::path &file, const Bitmap &image); // atómico; vacío si salió bien
  std::optional<std::string> PngBytes(const Bitmap &image); // el PNG en memoria, con los mismos bytes que WritePng
  std::string FileStem(const std::filesystem::path &file, std::size_t limit); // nombre válido para un dibujo o un archivo: ASCII, '-' y '_'
} // namespace AeCharacterLab
