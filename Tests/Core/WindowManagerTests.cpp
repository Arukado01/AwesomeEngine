#include "Managers/WindowManager.h"
#include "TestSupport.h"

#include <cstdlib>
#include <vector>

namespace {
  const std::vector<sf::Vector2u> WINDOWED_SIZES = {{1280, 720}, {1600, 900}, {1920, 1080}};
  const std::vector<sf::Vector2u> SCREEN_SIZES = {{1280, 720}, {1920, 1080}};

  // Gestor como lo deja el motor con ventana propia.
  WindowManager OwnWindow(bool maximizable = true) {
    WindowManager window;
    window.SetCapabilities({true, maximizable, {720, 450}, WINDOWED_SIZES, SCREEN_SIZES});
    window.Sync({false, {1440, 900}}, {1440, 900});
    return window;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }

  // Sin permiso del motor no admite peticiones.
  {
    WindowManager window;
    EXPECT_FALSE(window.CanChange() || window.CanMaximize() || window.IsFullscreen() || window.IsMaximized());
    EXPECT_TRUE(window.Resolutions(false).empty() && window.Resolutions(true).empty());
    EXPECT_TRUE(window.Revision() == 0);
    window.SetFullscreen(true);
    window.SetResolution({1600, 900});
    window.SetMaximized(true);
    window.Request({true, {}, {1920, 1080}}, true);
    EXPECT_FALSE(window.HasRequest());
    EXPECT_FALSE(window.TakeRequest().has_value());
    // La escena ve el tamaño de la ventana ajena.
    window.Sync({}, {900, 600});
    EXPECT_TRUE(window.Size() == sf::Vector2u(900, 600) && window.Revision() == 1);
  }

  // La revisión solo cambia si cambia algo.
  {
    WindowManager window = OwnWindow();
    EXPECT_TRUE(window.CanChange() && window.CanMaximize());
    EXPECT_TRUE(window.Size() == sf::Vector2u(1440, 900) && !window.IsFullscreen() && !window.IsMaximized());
    EXPECT_TRUE(window.Resolutions(false) == WINDOWED_SIZES && window.Resolutions(true) == SCREEN_SIZES);
    const auto revision = window.Revision();
    window.Sync({false, {1440, 900}}, {1440, 900});
    EXPECT_TRUE(window.Revision() == revision); // lo mismo otra vez no rehace nada
    window.Sync({false, {1440, 900}}, {1500, 900}); // el jugador arrastró el borde
    EXPECT_TRUE(window.Revision() == revision + 1 && window.Size() == sf::Vector2u(1500, 900));
    window.Sync({false, {1500, 900}, {}, true}, {1920, 1017}); // y la maximizó
    EXPECT_TRUE(window.Revision() == revision + 2 && window.IsMaximized());
    EXPECT_TRUE(window.Mode().windowedSize == sf::Vector2u(1500, 900)); // conserva el tamaño propio de la ventana
  }

  // Pantalla completa se pide con el modo entero.
  {
    WindowManager window = OwnWindow();
    window.SetFullscreen(true);
    EXPECT_TRUE(window.HasRequest());
    EXPECT_FALSE(window.IsFullscreen()); // pedir no es aplicar
    const auto request = window.TakeRequest();
    EXPECT_TRUE(request && *request == (WindowRequest{{true, {1440, 900}}, false}));
    EXPECT_FALSE(window.HasRequest() || window.TakeRequest().has_value());
    window.Sync({true, {1440, 900}}, {1920, 1080});
    EXPECT_TRUE(window.IsFullscreen() && !window.CanMaximize()); // en pantalla completa no hay qué maximizar
    window.SetFullscreen(false);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}}, false}));
  }

  // La resolución es la del modo actual.
  {
    WindowManager window = OwnWindow();
    window.SetResolution({1600, 900});
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1600, 900}}, false}));
    window.SetResolution({1700, 950}); // una ventana admite cualquier tamaño
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1700, 950}}, false}));
    window.SetResolution({200, 100}); // pero no menos que su mínimo
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {720, 450}}, false}));

    window.Sync({true, {1440, 900}}, {1920, 1080});
    window.SetResolution({1280, 720});
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}, {1280, 720}}, false}));
    window.SetResolution({1024, 768}); // no la ofrece el sistema, usa la del escritorio
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}}, false}));
  }

  // Fijar un tamaño quita la maximización.
  {
    WindowManager window = OwnWindow();
    window.SetMaximized(true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}, {}, true}, false}));
    window.Sync({false, {1440, 900}, {}, true}, {1920, 1017});
    window.SetResolution({1280, 720});
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1280, 720}}, false}));
    window.SetMaximized(false);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}}, false}));

    window.Sync({true, {1440, 900}}, {1920, 1080});
    window.SetMaximized(true); // en pantalla completa no se pide nada
    EXPECT_FALSE(window.HasRequest());

    WindowManager plain = OwnWindow(false); // un sistema que no sabe maximizar
    EXPECT_FALSE(plain.CanMaximize());
    plain.SetMaximized(true);
    EXPECT_TRUE(plain.TakeRequest() == (WindowRequest{{false, {1440, 900}}, false}));
  }

  // Dos peticiones en un frame se suman.
  {
    WindowManager window = OwnWindow();
    window.SetFullscreen(true);
    window.SetResolution({1280, 720}); // ya es la resolución de la pantalla completa
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}, {1280, 720}}, false}));
  }

  // El modo a prueba lleva pregunta y cuenta atrás.
  {
    WindowManager window = OwnWindow();
    window.Request({true, {1600, 900}, {1920, 1080}, true}, true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1600, 900}, {1920, 1080}}, true})); // sin maximizar porque es pantalla completa
  }

  // La escena puede responder el cambio a prueba.
  {
    WindowManager window = OwnWindow();
    EXPECT_FALSE(window.Trial().has_value());
    window.Keep(); // sin cambio a prueba no hay nada que responder
    window.Revert();
    EXPECT_FALSE(window.TakeAnswer().has_value());
    window.SyncTrial(15.f);
    EXPECT_TRUE(window.Trial() == 15.f);
    EXPECT_FALSE(window.TakeAnswer().has_value()); // ver la prueba no es responderla
    window.SyncTrial(9.5f);
    EXPECT_TRUE(window.Trial() == 9.5f);
    window.Keep();
    EXPECT_TRUE(window.TakeAnswer() == true);
    EXPECT_FALSE(window.TakeAnswer().has_value());
    window.Revert();
    EXPECT_TRUE(window.TakeAnswer() == false);
    window.Keep(); // con dos respuestas vale la última
    window.Revert();
    EXPECT_TRUE(window.TakeAnswer() == false);
    // Una respuesta sobrante no pasa a la siguiente prueba.
    window.Keep();
    window.SyncTrial(std::nullopt);
    EXPECT_FALSE(window.Trial().has_value() || window.TakeAnswer().has_value());
    window.SyncTrial(15.f);
    EXPECT_FALSE(window.TakeAnswer().has_value());
    // Pedir otro modo mientras tanto sigue siendo una petición aparte.
    window.SetFullscreen(true);
    EXPECT_TRUE(window.HasRequest() && window.Trial() == 15.f);
  }

  // Reglas de la ventana sin bordes.
  {
    WindowManager window = OwnWindow();
    window.SetBorderless(true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}, {}, false, true}, false}));
    window.Sync({false, {1440, 900}, {}, false, true}, {1920, 1080});
    EXPECT_TRUE(window.IsBorderless() && !window.IsFullscreen() && !window.IsMaximized() && window.CanMaximize());
    window.SetMaximized(false); // sin bordes no está maximizada
    EXPECT_FALSE(window.HasRequest());
    window.SetMaximized(true); // maximizada lleva marco
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}, {}, true}, false}));
    window.SetResolution({1280, 720}); // recuerda el tamaño para cuando vuelva el marco
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1280, 720}, {}, false, true}, false}));
    window.SetFullscreen(true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}}, false}));
    window.SetBorderless(false);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}}, false}));

    WindowManager plain = OwnWindow(false); // sin maximizar posible, no quita los bordes
    plain.Sync({false, {1440, 900}, {}, false, true}, {1920, 1080});
    plain.SetMaximized(true);
    EXPECT_FALSE(plain.HasRequest());

    window.Sync({true, {1440, 900}}, {1920, 1080});
    EXPECT_FALSE(window.IsBorderless());
    window.SetBorderless(true); // en pantalla completa no se pide nada
    EXPECT_FALSE(window.HasRequest());
    window.Request({true, {}, {}, false, true}); // y el modo entero no puede ser las dos cosas
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true}, false}));
  }

  // VSync y límite de FPS se piden aparte.
  {
    WindowManager host; // con la ventana de un anfitrión no se pide nada
    host.SetVerticalSync(true);
    host.SetFrameRateLimit(60u);
    EXPECT_FALSE(host.TakeVideoRequest().has_value());

    WindowManager window = OwnWindow();
    EXPECT_TRUE(window.Video() == VideoSettings{}); // sin elegir, sin VSync y con el límite del proyecto
    window.SetVerticalSync(true);
    EXPECT_TRUE(window.Video() == VideoSettings{}); // pedir no es aplicar
    EXPECT_FALSE(window.HasRequest()); // ni es un cambio de modo
    EXPECT_TRUE(window.TakeVideoRequest() == (VideoSettings{true}));
    EXPECT_FALSE(window.TakeVideoRequest().has_value());
    window.SetFrameRateLimit(144u);
    window.SetVerticalSync(false); // dos peticiones en el mismo frame se suman
    EXPECT_TRUE(window.TakeVideoRequest() == (VideoSettings{false, 144u}));
    window.SyncVideo({false, 144u});
    EXPECT_TRUE(window.Video() == (VideoSettings{false, 144u}));
    window.SetVerticalSync(true); // el límite elegido se conserva para cuando se quite
    EXPECT_TRUE(window.TakeVideoRequest() == (VideoSettings{true, 144u}));
    window.SetFrameRateLimit(5000u); // no más que el máximo de Config.json
    EXPECT_TRUE(window.TakeVideoRequest() == (VideoSettings{false, FRAME_RATE_LIMIT_MAXIMUM}));
    window.SetFrameRateLimit(0u); // sin límite
    EXPECT_TRUE(window.TakeVideoRequest() == (VideoSettings{false, 0u}));
    window.SetFrameRateLimit(std::nullopt); // vuelve al del proyecto
    EXPECT_TRUE(window.TakeVideoRequest() == (VideoSettings{false}));
  }

  return TestSupport::Result();
}
