// Núcleo de CharacterLab sin ventana (5B.1, Docs 04 §9): imagen, capas, composición, historial, Base64 y textos.
#include "CharacterLab/Base64.h"
#include "CharacterLab/Bitmap.h"
#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/LayerStack.h"
#include "CharacterLab/Strings.h"
#include "TestSupport.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
  using namespace AeCharacterLab;

  constexpr Rgba RED{255, 0, 0, 255};
  constexpr Rgba BLUE{0, 0, 255, 255};

  // Cabecera de una capa leída de un archivo: Restore pone la imagen.
  Layer Header(LayerId id, std::string name, int opacity = 100) {
    Layer layer;
    layer.id = id;
    layer.name = std::move(name);
    layer.opacity = opacity;
    return layer;
  }

  // Fusión normal con enteros: valores exactos, iguales en cualquier equipo.
  void TestOver() {
    EXPECT_TRUE(Over(RED, BLUE, 100) == BLUE); // opaca, tapa
    EXPECT_TRUE(Over(RED, BLUE, 0) == RED); // opacidad cero, no se ve
    EXPECT_TRUE(Over(TRANSPARENT_PIXEL, BLUE, 100) == BLUE);
    EXPECT_TRUE(Over(RED, TRANSPARENT_PIXEL, 100) == RED);
    EXPECT_TRUE(Over(RED, BLUE, 50) == (Rgba{127, 0, 128, 255})); // mitad y mitad, redondeado
    EXPECT_TRUE(Over(TRANSPARENT_PIXEL, (Rgba{255, 255, 255, 128}), 100) == (Rgba{255, 255, 255, 128})); // sobre nada conserva su alfa
    EXPECT_TRUE(Over(RED, BLUE, 250) == BLUE && Over(RED, BLUE, -5) == RED); // la opacidad se recorta a 0–100
  }

  void TestBitmap() {
    Bitmap image(3, 2);
    EXPECT_TRUE(image.Width() == 3 && image.Height() == 2 && image.Pixels().size() == 6 && image.Empty());
    EXPECT_TRUE(image.Set(2, 1, RED) && !image.Set(2, 1, RED)); // el segundo no cambia nada
    EXPECT_FALSE(image.Set(3, 0, RED) || image.Set(-1, 0, RED)); // fuera de la imagen
    EXPECT_TRUE(image.At(2, 1) == RED && image.At(5, 5) == TRANSPARENT_PIXEL && !image.Empty());
    EXPECT_TRUE(image.Bytes()[(1 * 3 + 2) * 4] == 255 && image.Bytes()[(1 * 3 + 2) * 4 + 3] == 255); // canales seguidos, fila a fila
    EXPECT_TRUE(Bitmap(-4, 2).Pixels().empty());
  }

  void TestLayerStack() {
    LayerStack stack(4, 4);
    const LayerId bottom = stack.Insert(0, "Fondo");
    const LayerId top = stack.Insert(9, "Arriba"); // más allá del final: arriba del todo
    EXPECT_TRUE(bottom == 1 && top == 2 && stack.Count() == 2 && stack.IndexOf(top) == 1u);
    // Duplicar comparte la imagen hasta que se pinta en una de las dos.
    const LayerId copy = stack.Duplicate(bottom, "Fondo copia");
    EXPECT_TRUE(copy == 3 && stack.IndexOf(copy) == 1u && stack.Find(copy)->pixels.get() == stack.Find(bottom)->pixels.get());
    stack.Pixels(copy)->Set(0, 0, RED);
    EXPECT_TRUE(stack.Find(copy)->pixels.get() != stack.Find(bottom)->pixels.get() && stack.Find(bottom)->pixels->At(0, 0) == TRANSPARENT_PIXEL);
    EXPECT_TRUE(stack.Duplicate(77, "x") == 0 && stack.Pixels(77) == nullptr);
    // Cambios que no cambian nada devuelven false.
    EXPECT_TRUE(stack.Move(top, 0) && !stack.Move(top, 0) && stack.Layers().front().id == top);
    EXPECT_TRUE(stack.Rename(top, "Delante") && !stack.Rename(top, "Delante"));
    EXPECT_TRUE(stack.SetVisible(top, false) && !stack.SetVisible(top, false));
    EXPECT_TRUE(stack.SetLocked(top, true) && !stack.SetLocked(top, true));
    EXPECT_FALSE(stack.SetOpacity(top, 140)); // ya era 100: 140 se recorta a 100 y no cambia nada
    EXPECT_TRUE(stack.SetOpacity(top, 40) && stack.Find(top)->opacity == 40 && !stack.SetOpacity(top, 40));
    EXPECT_TRUE(stack.Restore(Header(copy, "otra"), Bitmap(4, 4)) == 0); // un ID repetido no entra
    EXPECT_TRUE(stack.Remove(top) && !stack.Remove(top) && stack.Count() == 2);

    // Composición de abajo arriba: la de arriba tapa, una oculta no cuenta y la opacidad mezcla.
    LayerStack paint(2, 1);
    const LayerId back = paint.Insert(0, "atrás");
    const LayerId front = paint.Insert(1, "delante");
    paint.Pixels(back)->Set(0, 0, RED);
    paint.Pixels(back)->Set(1, 0, RED);
    paint.Pixels(front)->Set(0, 0, BLUE);
    EXPECT_TRUE(paint.Composite().At(0, 0) == BLUE && paint.Composite().At(1, 0) == RED);
    paint.SetOpacity(front, 50);
    EXPECT_TRUE(paint.Composite().At(0, 0) == (Rgba{127, 0, 128, 255}));
    paint.SetVisible(front, false);
    EXPECT_TRUE(paint.Composite().At(0, 0) == RED);
    paint.Move(front, 0); // ahora queda detrás: aunque se vea, el rojo opaco la tapa
    paint.SetVisible(front, true);
    paint.SetOpacity(front, 100);
    EXPECT_TRUE(paint.Composite().At(0, 0) == RED);
  }

  DrawingDocument Make(int width, int height) {
    std::string problem;
    std::optional<DrawingDocument> document = DrawingDocument::Create(width, height, problem);
    if (!document) {
      std::fprintf(stderr, "Create: %s\n", problem.c_str());
      std::exit(1);
    }
    return std::move(*document);
  }

  void TestCreate() {
    std::string problem;
    EXPECT_FALSE(DrawingDocument::Create(0, 8, problem).has_value());
    EXPECT_TRUE(problem.find("not 0x8") != std::string::npos);
    EXPECT_FALSE(DrawingDocument::Create(MAX_SIDE + 1, 8, problem).has_value());
    const DrawingDocument document = Make(16, 8);
    EXPECT_TRUE(document.Width() == 16 && document.Height() == 8 && document.Layers().Count() == 1);
    EXPECT_TRUE(document.ActiveLayer() != nullptr && document.ActiveLayer()->name == Strings::LAYER_BACKGROUND);
    EXPECT_TRUE(document.Mirror() == (Symmetry{false, false, 16, 8})); // el espejo nace centrado
    EXPECT_TRUE(!document.CanUndo() && !document.CanRedo() && document.Revision() == 0);
  }

  void TestLayerActions() {
    DrawingDocument document = Make(4, 4);
    const LayerId background = document.Active();
    // Nueva capa: encima de la activa y pasa a ser la activa; deshacer la quita y devuelve la activa.
    EXPECT_TRUE(document.AddLayer("Capa 2"));
    const LayerId second = document.Active();
    EXPECT_TRUE(second != background && document.Layers().IndexOf(second) == 1u && document.UndoLabel() == Strings::STEP_ADD_LAYER);
    EXPECT_TRUE(document.Undo() && document.Layers().Count() == 1 && document.Active() == background && document.RedoLabel() == Strings::STEP_ADD_LAYER);
    EXPECT_TRUE(document.Redo() && document.Layers().Count() == 2 && document.Active() == second);
    // Nombres que no valen: vacío, demasiado largo, controles y UTF-8 roto o con formas largas.
    for (const std::string &bad : {std::string(), std::string(MAX_NAME_BYTES + 1, 'a'), std::string("a\tb"), std::string("\xC3\x28"),
                                   std::string("\xC0\xAF"), std::string("\xED\xA0\x80"), std::string("x\xC2\x85")}) {
      EXPECT_FALSE(document.AddLayer(bad) || document.RenameLayer(second, bad));
    }
    EXPECT_TRUE(document.RenameLayer(second, "Ñandú y ojo") && document.ActiveLayer()->name == "Ñandú y ojo"); // UTF-8 válido sí
    // Duplicar, mover, visibilidad, bloqueo y opacidad: cada uno es un paso.
    EXPECT_TRUE(document.DuplicateLayer(second, "Ojo copia") && document.Layers().Count() == 3 && document.Layers().IndexOf(document.Active()) == 2u);
    const LayerId copy = document.Active();
    EXPECT_TRUE(document.MoveLayer(copy, 0) && document.Layers().Layers().front().id == copy && !document.MoveLayer(copy, 0));
    EXPECT_TRUE(document.SetLayerVisible(copy, false) && document.SetLayerLocked(copy, true) && document.SetLayerOpacity(copy, 30));
    EXPECT_TRUE(document.Layers().Find(copy)->opacity == 30 && document.SetLayerOpacity(copy, 500) && document.Layers().Find(copy)->opacity == 100);
    // Una bloqueada no se pinta ni se elimina; la última capa tampoco se elimina.
    EXPECT_TRUE(document.Active() == copy && !document.CanPaint() && !document.Paint(0, 0, RED) && !document.RemoveLayer(copy));
    EXPECT_TRUE(document.SetLayerLocked(copy, false) && document.RemoveLayer(copy) && document.Layers().Count() == 2);
    EXPECT_TRUE(document.Active() == background); // la activa eliminada estaba en el fondo: pasa a la nueva del fondo
    EXPECT_TRUE(document.RemoveLayer(second) && !document.RemoveLayer(background) && !document.CanRemoveLayer(background));
    // Elegir capa no es un paso del historial, pero sí cambia la revisión (se guarda con el dibujo).
    EXPECT_TRUE(document.AddLayer("Capa 3"));
    const std::size_t steps = document.UndoSteps();
    const std::uint64_t revision = document.Revision();
    EXPECT_TRUE(document.SelectLayer(background) && document.UndoSteps() == steps && document.Revision() > revision);
    EXPECT_FALSE(document.SelectLayer(background) || document.SelectLayer(999));
    // El límite de capas.
    while (document.CanAddLayer()) {
      EXPECT_TRUE(document.AddLayer("Más"));
    }
    EXPECT_TRUE(document.Layers().Count() == MAX_LAYERS && !document.AddLayer("Una de más") && !document.DuplicateLayer(background, "Copia"));
    // Simetría: ejes en medios píxeles, dentro del lienzo.
    EXPECT_TRUE(document.SetSymmetry(Symmetry{true, false, 3, 8}) && document.Mirror().axisX2 == 3);
    EXPECT_FALSE(document.SetSymmetry(Symmetry{true, false, 3, 8}) || document.SetSymmetry(Symmetry{true, true, 9, 0}) ||
                 document.SetSymmetry(Symmetry{false, true, 0, -1}));
  }

  void TestPaintAndHistory() {
    DrawingDocument document = Make(8, 8);
    EXPECT_TRUE(document.Paint(1, 1, RED) && document.Composite().At(1, 1) == RED && document.UndoLabel() == Strings::STEP_PAINT);
    EXPECT_FALSE(document.Paint(1, 1, RED) || document.Paint(8, 0, RED) || document.Paint(-1, 3, RED)); // sin cambio no hay paso
    EXPECT_TRUE(document.UndoSteps() == 1);
    // Un cambio nuevo descarta lo que se podía rehacer.
    EXPECT_TRUE(document.Undo() && document.CanRedo() && document.Paint(2, 2, BLUE) && !document.CanRedo());

    // Transacción: una pincelada de varios píxeles es un solo paso; sin cambios no deja ninguno.
    const std::size_t before = document.UndoSteps();
    document.Begin(Strings::STEP_PAINT);
    for (int x = 0; x < 8; ++x) {
      document.Paint(x, 5, RED);
    }
    EXPECT_TRUE(document.InTransaction() && document.CanUndo() && document.UndoLabel() == Strings::STEP_PAINT);
    document.End();
    EXPECT_TRUE(document.UndoSteps() == before + 1 && !document.InTransaction());
    document.Begin("nada");
    document.End();
    EXPECT_TRUE(document.UndoSteps() == before + 1);
    EXPECT_TRUE(document.Undo() && document.Composite().At(4, 5) == TRANSPARENT_PIXEL && document.Composite().At(2, 2) == BLUE);
    // Deshacer con una transacción abierta la cierra y la deshace entera.
    document.Begin("arrastre");
    document.Paint(0, 0, RED);
    document.Paint(1, 0, RED);
    EXPECT_TRUE(document.Undo() && document.Composite().At(0, 0) == TRANSPARENT_PIXEL && !document.InTransaction());

    // Las capas que no se pintan se comparten con todos los pasos guardados: el historial no las copia.
    DrawingDocument shared = Make(16, 16);
    const LayerId still = shared.Active();
    EXPECT_TRUE(shared.AddLayer("Pintada"));
    const LayerId painted = shared.Active();
    for (int i = 0; i < 5; ++i) {
      EXPECT_TRUE(shared.Paint(i, 0, RED));
    }
    EXPECT_TRUE(shared.Layers().Find(still)->pixels.use_count() == 7); // la actual y los seis pasos guardados
    EXPECT_TRUE(shared.Layers().Find(painted)->pixels.use_count() == 1); // la de la última pincelada es solo suya

    // Historial acotado: de setenta pasos se pueden deshacer los últimos sesenta y cuatro.
    DrawingDocument deep = Make(80, 1);
    for (int x = 0; x < 70; ++x) {
      EXPECT_TRUE(deep.Paint(x, 0, RED));
    }
    EXPECT_TRUE(deep.UndoSteps() == HISTORY_DEPTH);
    int undone = 0;
    while (deep.Undo()) {
      ++undone;
    }
    EXPECT_TRUE(undone == static_cast<int>(HISTORY_DEPTH) && deep.RedoSteps() == HISTORY_DEPTH);
    EXPECT_TRUE(deep.Composite().At(5, 0) == RED && deep.Composite().At(6, 0) == TRANSPARENT_PIXEL); // los seis primeros ya no se deshacen
    while (deep.Redo()) {
    }
    EXPECT_TRUE(deep.Composite().At(69, 0) == RED && deep.UndoSteps() == HISTORY_DEPTH);
  }

  void TestFromState() {
    std::string problem;
    const auto state = [](int width, int height) {
      DrawingDocument::State result;
      result.layers = LayerStack(width, height);
      result.symmetry = Symmetry{false, false, width, height};
      return result;
    };
    DrawingDocument::State good = state(4, 4);
    good.active = good.layers.Restore(Header(5, "Fondo"), Bitmap(4, 4));
    EXPECT_TRUE(DrawingDocument::FromState(good, problem).has_value());

    DrawingDocument::State wrongSize = state(4, 4);
    wrongSize.active = wrongSize.layers.Restore(Header(1, "Fondo"), Bitmap(3, 4));
    EXPECT_FALSE(DrawingDocument::FromState(wrongSize, problem).has_value());
    EXPECT_TRUE(problem.find("its image is 3x4, not the canvas 4x4") != std::string::npos);

    DrawingDocument::State noActive = good;
    noActive.active = 9;
    EXPECT_FALSE(DrawingDocument::FromState(noActive, problem).has_value());
    EXPECT_TRUE(problem.find("the active layer 9 does not exist") != std::string::npos);

    DrawingDocument::State opacity = state(4, 4);
    opacity.active = opacity.layers.Restore(Header(1, "Fondo", 101), Bitmap(4, 4));
    EXPECT_FALSE(DrawingDocument::FromState(opacity, problem).has_value());
    EXPECT_TRUE(problem.find("opacity 101 is outside 0-100") != std::string::npos);

    DrawingDocument::State axis = good;
    axis.symmetry.axisY2 = 9;
    EXPECT_FALSE(DrawingDocument::FromState(axis, problem).has_value());
    EXPECT_TRUE(problem.find("symmetry axes") != std::string::npos);

    DrawingDocument::State empty = state(4, 4);
    EXPECT_FALSE(DrawingDocument::FromState(empty, problem).has_value());
    EXPECT_TRUE(problem.find("between 1 and 32 layers, not 0") != std::string::npos);

    DrawingDocument::State name = state(4, 4);
    name.active = name.layers.Restore(Header(1, ""), Bitmap(4, 4));
    EXPECT_FALSE(DrawingDocument::FromState(name, problem).has_value());
    EXPECT_TRUE(problem.find("printable UTF-8") != std::string::npos);
  }

  std::vector<std::uint8_t> Bytes(std::string_view text) { return std::vector<std::uint8_t>(text.begin(), text.end()); }

  void TestBase64() {
    // Vectores de la RFC 4648 §10, de ida y de vuelta.
    const std::pair<const char *, const char *> vectors[] = {{"", ""},         {"f", "Zg=="},         {"fo", "Zm8="},        {"foo", "Zm9v"},
                                                             {"foob", "Zm9vYg=="}, {"fooba", "Zm9vYmE="}, {"foobar", "Zm9vYmFy"}};
    for (const auto &[plain, encoded] : vectors) {
      EXPECT_TRUE(EncodeBase64(Bytes(plain)) == encoded);
      EXPECT_TRUE(DecodeBase64(encoded) == Bytes(plain));
    }
    const std::vector<std::uint8_t> all = [] {
      std::vector<std::uint8_t> bytes;
      for (int i = 0; i < 256; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(i));
      }
      return bytes;
    }();
    EXPECT_TRUE(DecodeBase64(EncodeBase64(all)) == all);
    // Estricta: longitud, alfabeto, relleno solo al final y bits sobrantes a cero.
    for (const char *bad : {"Zg=", "Zg=a", "Z===", "Zh==", "Zm9=", "Zm9v!A==", "Zg==Zg==", "Zm 9v", "Zm9v\n"}) {
      EXPECT_FALSE(DecodeBase64(bad).has_value());
    }
  }

  // Regla de Strings.h: las fuentes del editor solo cargan Latin-1 (como editor.fonts para los textos del editor).
  void TestStringsLatin1() {
    int strings = 0;
    for (const char *text : Strings::ALL) {
      ++strings;
      const std::string_view view(text);
      for (std::size_t i = 0; i < view.size();) {
        const auto lead = static_cast<unsigned char>(view[i]);
        std::uint32_t code = lead;
        std::size_t length = 1;
        if (lead >= 0xF0) {
          code = lead & 0x07u;
          length = 4;
        } else if (lead >= 0xE0) {
          code = lead & 0x0Fu;
          length = 3;
        } else if (lead >= 0xC0) {
          code = lead & 0x1Fu;
          length = 2;
        }
        for (std::size_t k = 1; k < length && i + k < view.size(); ++k) {
          code = (code << 6) | (static_cast<unsigned char>(view[i + k]) & 0x3Fu);
        }
        if (code > 0xFF) {
          std::fprintf(stderr, "U+%04X fuera de Latin-1 en: %s\n", static_cast<unsigned>(code), text);
        }
        EXPECT_TRUE(code <= 0xFF);
        i += length;
      }
    }
    EXPECT_TRUE(strings > 40); // la tabla llegó entera
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestOver();
  TestBitmap();
  TestLayerStack();
  TestCreate();
  TestLayerActions();
  TestPaintAndHistory();
  TestFromState();
  TestBase64();
  TestStringsLatin1();
  return TestSupport::Result();
}
