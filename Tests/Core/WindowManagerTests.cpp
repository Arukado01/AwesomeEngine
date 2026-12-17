#include "Managers/WindowManager.h"
#include "TestSupport.h"

#include <cstdlib>
#include <vector>

namespace {
  const std::vector<sf::Vector2u> WINDOWED_SIZES = {{1280, 720}, {1600, 900}, {1920, 1080}};
  const std::vector<sf::Vector2u> SCREEN_SIZES = {{1280, 720}, {1920, 1080}};

  // Un gestor como lo deja el motor con su propia ventana: en ventana de 1440 x 900 y con sus listas de tamaños.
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

  // 1. Sin que el motor diga nada, el gestor no admite peticiones: así queda con la ventana de un anfitrión.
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
    // Aun así el motor le cuenta el tamaño de la ventana ajena, y la escena lo ve.
    window.Sync({}, {900, 600});
    EXPECT_TRUE(window.Size() == sf::Vector2u(900, 600) && window.Revision() == 1);
  }

  // 2. Lo que el motor aplica se ve; la revisión solo cambia cuando cambia algo.
  {
    WindowManager window = OwnWindow();
    EXPECT_TRUE(window.CanChange() && window.CanMaximize());
    EXPECT_TRUE(window.Size() == sf::Vector2u(1440, 900) && !window.IsFullscreen() && !window.IsMaximized());
    EXPECT_TRUE(window.Resolutions(false) == WINDOWED_SIZES && window.Resolutions(true) == SCREEN_SIZES);
    const auto revision = window.Revision();
    window.Sync({false, {1440, 900}}, {1440, 900});
    EXPECT_TRUE(window.Revision() == revision); // lo mismo otra vez: nada que rehacer
    window.Sync({false, {1440, 900}}, {1500, 900}); // el jugador arrastró el borde
    EXPECT_TRUE(window.Revision() == revision + 1 && window.Size() == sf::Vector2u(1500, 900));
    window.Sync({false, {1500, 900}, {}, true}, {1920, 1017}); // y la maximizó
    EXPECT_TRUE(window.Revision() == revision + 2 && window.IsMaximized());
    EXPECT_TRUE(window.Mode().windowedSize == sf::Vector2u(1500, 900)); // conserva el tamaño propio de la ventana
  }

  // 3. Pantalla completa: se pide el modo entero, cada modo conserva su tamaño y el motor recoge la petición una vez.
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

  // 4. La resolución es la del modo en que se está: el tamaño de la ventana o la resolución de la pantalla completa.
  {
    WindowManager window = OwnWindow();
    window.SetResolution({1600, 900});
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1600, 900}}, false}));
    window.SetResolution({1700, 950}); // una ventana admite cualquier tamaño, no solo los de la lista
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1700, 950}}, false}));
    window.SetResolution({200, 100}); // pero no menos que su mínimo
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {720, 450}}, false}));

    window.Sync({true, {1440, 900}}, {1920, 1080});
    window.SetResolution({1280, 720});
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}, {1280, 720}}, false}));
    window.SetResolution({1024, 768}); // el sistema no la ofrece: la del escritorio
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}}, false}));
  }

  // 5. Maximizar es cosa de la ventana; fijar un tamaño la devuelve a ventana normal.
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

  // 6. Dos peticiones en el mismo frame se suman: la segunda parte de la primera.
  {
    WindowManager window = OwnWindow();
    window.SetFullscreen(true);
    window.SetResolution({1280, 720}); // ya es la resolución de la pantalla completa
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}, {1280, 720}}, false}));
  }

  // 7. El modo entero, a prueba: el motor lo aplicará con su pregunta y su cuenta atrás.
  {
    WindowManager window = OwnWindow();
    window.Request({true, {1600, 900}, {1920, 1080}, true}, true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1600, 900}, {1920, 1080}}, true})); // sin maximizar: es pantalla completa
  }

  // 8. Un cambio a prueba lo ve la escena, con lo que le queda, y lo responde ella: el motor recoge la respuesta una vez.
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
    window.Keep(); // dos respuestas en el mismo frame: vale la última
    window.Revert();
    EXPECT_TRUE(window.TakeAnswer() == false);
    // Si la prueba termina por otro lado, vencida o deshecha con Alt + Enter, la respuesta que quedara no pasa a la siguiente.
    window.Keep();
    window.SyncTrial(std::nullopt);
    EXPECT_FALSE(window.Trial().has_value() || window.TakeAnswer().has_value());
    window.SyncTrial(15.f);
    EXPECT_FALSE(window.TakeAnswer().has_value());
    // Pedir otro modo mientras tanto sigue siendo una petición aparte.
    window.SetFullscreen(true);
    EXPECT_TRUE(window.HasRequest() && window.Trial() == 15.f);
  }

  // 9. Sin bordes: una forma de ventana que no está maximizada; maximizarla le devuelve el marco, la pantalla completa la quita y en ella no se pide.
  {
    WindowManager window = OwnWindow();
    window.SetBorderless(true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}, {}, false, true}, false}));
    window.Sync({false, {1440, 900}, {}, false, true}, {1920, 1080});
    EXPECT_TRUE(window.IsBorderless() && !window.IsFullscreen() && !window.IsMaximized() && window.CanMaximize());
    window.SetMaximized(false); // sin bordes no está maximizada: no se pide nada
    EXPECT_FALSE(window.HasRequest());
    window.SetMaximized(true); // maximizada lleva marco
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}, {}, true}, false}));
    window.SetResolution({1280, 720}); // el tamaño de ventana se recuerda para cuando vuelva a tener marco
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1280, 720}, {}, false, true}, false}));
    window.SetFullscreen(true);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{true, {1440, 900}}, false}));
    window.SetBorderless(false);
    EXPECT_TRUE(window.TakeRequest() == (WindowRequest{{false, {1440, 900}}, false}));

    WindowManager plain = OwnWindow(false); // donde no se sabe maximizar, maximizar no le quita los bordes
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

  // 10. La sincronización vertical y el límite de FPS se piden aparte del modo y sin prueba; el motor los recoge una vez.
  {
    WindowManager host; // con la ventana de un anfitrión no se pide nada
    host.SetVerticalSync(true);
    host.SetFrameRateLimit(60u);
    EXPECT_FALSE(host.TakeVideoRequest().has_value());

    WindowManager window = OwnWindow();
    EXPECT_TRUE(window.Video() == VideoSettings{}); // sin elegir nada: sin sincronización y con el límite del proyecto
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
