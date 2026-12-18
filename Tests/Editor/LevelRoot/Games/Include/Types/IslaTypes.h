#pragma once

#include "Config/IslaConfig.h"

namespace Isla {
  // Acciones lógicas que Start enlaza a teclado y mando.
  enum Action {
    MoveLeft,
    MoveRight,
    MoveUp,
    MoveDown
  };

  // Mueve su objeto y lo tiñe mientras pisa una meta.
  class PlayerController : public DocumentWorld::Behavior {
  private:
    DocumentScene &scene; // da acceso a ctx y a los sonidos del nivel
    float speed; // parámetro "speed" del nivel, en píxeles por segundo
    SceneDocument::Color color{255, 255, 255, 255}; // color inicial, vuelve al salir de la meta

  public:
    PlayerController(DocumentScene &scene, const DocumentWorld::Params &params);

    void Start(DocumentWorld &world, DocumentWorld::Instance &self) override;
    void Update(DocumentWorld &world, DocumentWorld::Instance &self, float deltaTime) override;
    void OnTriggerEnter(DocumentWorld &world, DocumentWorld::Instance &self, DocumentWorld::Instance &other) override;
    void OnTriggerExit(DocumentWorld &world, DocumentWorld::Instance &self, DocumentWorld::Instance &other) override;
  };
} // namespace Isla
