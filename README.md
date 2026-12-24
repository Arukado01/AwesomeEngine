# Awesome Engine

<p align="center">
  <a href="https://awesomeengine.tech/">
    <img src="Content/Media/awesome-engine-cover.png" width="1000" alt="Logo A de Awesome Engine. Ideas en código. Mundos en movimiento." />
  </a>
</p>

[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](CMakeLists.txt)
[![SFML](https://img.shields.io/badge/SFML-3.1.0-8cc445.svg)](https://github.com/SFML/SFML/tree/3.1.0)
[![CMake](https://img.shields.io/badge/CMake-3.28%2B-064f8c.svg)](CMakeLists.txt)
[![Windows](https://img.shields.io/badge/Windows-demos%20verificadas-8b5cf6.svg)](#plataformas)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE.md)
[![Sitio oficial](https://img.shields.io/badge/Web-sitio%20oficial-c2b2ff.svg)](https://awesomeengine.tech/)

**Un motor de videojuegos 2D en C++20, construido sobre SFML, con escenas, renderizado, audio y servicios compartidos que puedes estudiar desde el código.**

Desarrollado por **Carlos Cortina**. Este repositorio contiene el motor: la biblioteca `awesome_engine`, el runner reutilizable, el editor, la herramienta `ae-project` y sus pruebas. Los juegos son proyectos propios que consumen el motor, como **[AwesomeDemos](https://github.com/Arukado01/AwesomeDemos)**, que reúne las nueve demos. La [web oficial](https://awesomeengine.tech/) conecta la documentación con las fuentes, muestra la evolución del proyecto y presenta capturas y videos de juegos ejecutándose realmente.

**[Empezar](#compilar-y-ejecutar)** · **[Documentación](https://awesomeengine.tech/docs/)** · **[Capturas](#capturas-de-pantalla)** · **[Showcase y videos](https://awesomeengine.tech/showcase/)** · **[Evolución](https://awesomeengine.tech/evolucion/)**

## ✨ Qué puedes explorar

| Sistema | Implementación |
| --- | --- |
| **Renderizado 2D** | Drawables de SFML, texturas intermedias, vistas y posprocesado Bloom + Monitor mediante GLSL. |
| **Escenas** | Contrato `Start / Update / Render`, eventos, pausa, limpieza y transiciones diferidas. |
| **Entrada** | Acciones de teclado, ratón y gamepad; mapeos de botones Xbox/PlayStation. |
| **Audio y recursos** | Volumen global, sonidos y música; carga de texturas, fuentes y buffers de sonido. |
| **Interfaz** | Widgets TGUI, overlay de pausa y cursor propio. |
| **Partículas** | Emisión y actualización en CPU, utilizadas por escenas como Runner. |
| **Personajes** | Character System: personajes 2D por piezas sobre catálogos versionados, con apariencias que se guardan como JSON, cuatro u ocho direcciones con espejo autorizado y un reloj por actor. |
| **Niveles** | Documento de escena en JSON con capas, cámara, marcadores, disparadores y comportamientos C++ registrados por nombre; el perfil `level-2d@1` de `ae-project` crea un juego que lo valida, lo carga y lo juega. En el editor de la raíz, el espacio de trabajo «Niveles» los edita: jerarquía, inspector, manipuladores con rejilla, deshacer y rehacer, capas, prefabs que el juego también crea al jugar, texturas arrastradas desde Contenido y jugar sobre una copia sin guardar. La muestra **[Luciérnagas](https://github.com/Arukado01/AwesomeLevels)**, un juego pequeño hecho con él, se instala desde la pestaña Muestras del gestor. |
| **Tableros hexagonales** | Casillas axiales, rutas por coste con presupuesto y proyección con altura; el perfil `tactical-hex@1` de `ae-project` crea un juego con un tablero con relieve, una ficha que sigue la ruta más barata y selección con zoom y desplazamiento. |
| **Sigilo con altura** | Proyección de un escenario en vista de frente desde arriba, con dos alturas, y una consulta de visión con un obstáculo; el perfil `tactical-stealth@1` de `ae-project` crea un juego con un actor que recorre las dos alturas, un observador y un obstáculo que se anula sin mover a nadie. |
| **Red** | Opcional, con `AE_ENABLE_LAN`: transporte TCP con compresión para la red local, salas que se anuncian solas, apertura del puerto por UPnP y código de sala; salas por internet con retransmisión a través del punto de encuentro `ae-rooms`, que también se compila en Linux. |
| **Persistencia** | Configuración y guardado local en JSON. |
| **Herramientas** | Capturas PNG con F12, tiempo, temporizadores, azar, portapapeles y logs. |

La arquitectura organiza estos servicios en **15 gestores dentro de `EngineContext`**. Las colisiones y reglas de juego se implementan en las escenas y sus utilidades. El alcance actual es 2D: no hay un ECS ni un sistema físico general.

El **Character System** compone cada personaje con una pieza por slot (torso, pelo, herramienta…) sobre el rig de su definición. Un proyecto declara su catálogo, una versión exacta de su arte en `Content/Characters/` y `Content/Textures/`, y el motor lo valida entero al cargarlo: que cada combinación de piezas se pueda dibujar en cada acción y dirección, las huellas de sus páginas y que no use recursos de otro juego. La apariencia de un personaje (qué pieza, variante, colores y visibilidad hay en cada slot) se guarda como JSON y se migra entre versiones del catálogo de forma explícita. Un rig puede repartir sus capas en pistas con acciones distintas unidas por un socket, como unas piernas que andan y un torso que apunta, y cambiar el orden de sus capas con la postura. También declara el rango de cada articulación en cada vista, y cada dibujo de una pieza, el punto que debe tocar el socket siguiente. Al cargar se comprueba cada cuadro: una rodilla doblada al revés o una unión abierta más de un píxel no pasan. Un rig puede derivar de una plantilla del catálogo con la misma revisión, escala y árbol de sockets. También puede declarar el largo de cada hueso y, por acción, cuánto avanza el personaje en un ciclo, qué pie lo apoya y cuánto puede cambiar su silueta: un pie que patina no carga, y la escena pide ese avance para mover al actor al paso de su animación. Un catálogo publica además plantillas de clip, movimientos con sus poses para derivarlos en otros personajes, y cada pieza puede decir para qué proyección está dibujada, para que el arte de una perspectiva no se use en otra. Se activa con la capacidad `character-2d` de `ae-project`; la herramienta de autoría, CharacterLab, se describe más abajo.

El **editor** ofrece un marco de ventanas, con paneles acoplables que también pueden salir de la ventana principal, distribuciones guardadas, consola, preferencias y el cursor del motor. Se abre con el **gestor de proyectos**, en su propia ventana: lista las raíces con su estado, añade una que ya existe y crea juegos con un asistente que produce lo mismo que `ae-project create`. Al abrir una raíz, el **Explorador** muestra los archivos de cada juego, **Contenido** reúne sus texturas, sonidos, músicas y fuentes con su vista previa, y **Detalles** edita el menú del juego en su descriptor. Un doble clic abre el archivo en el editor de código que se configure en Preferencias. Eliminar nunca pierde nada sin avisar:
- Desde el gestor, una raíz se quita de la lista sin tocar su carpeta.
- Su compilación se limpia conservando los guardados, los slots y las capturas, también los de lo que se jugó dentro del editor.
- Una raíz se envía entera a la papelera de Windows tras escribir su nombre, y solo si pasa las guardas de seguridad.

Desde Detalles, un juego se retira de su raíz y vuelve desde el Explorador. Lo mismo se puede hacer por línea de órdenes, con `ae-project remove` y `ae-project restore`.

Sin terminal, desde el gestor o desde el panel **Compilación**, una raíz se configura, se compila, pasa sus pruebas y se juega en ventana aparte. El editor lanza los mismos comandos de CMake y CTest que esta guía:
- La salida se ve mientras compila.
- Los errores aparecen con su archivo y su línea, y se abren con un clic.
- «Cancelar» no deja procesos a medias.
- Si falta CMake, Ninja o el compilador en `PATH`, el editor lo dice al arrancar.

Las [demos](https://github.com/Arukado01/AwesomeDemos) y [Luciérnagas](https://github.com/Arukado01/AwesomeLevels), la muestra del editor de niveles, no vienen con el motor. El gestor ofrece descargar las demos en su primer arranque, y las dos siempre desde la pestaña **Muestras**. Hasta que se pulsa «Descargar», no se conecta a nada. Se bajan por git en la etiqueta fijada, se comprueba el commit y solo entonces se instalan en `Samples/demos` o `Samples/luciernagas` de la carpeta de proyectos. Para quitarlas, van a la papelera.

Cada raíz tiene **su propio editor**, porque las escenas son C++ compilado. «Abrir» en el gestor lo compila y lo abre en otra ventana. Ahí el juego se ve en la **Vista de juego**, un panel más que se puede acoplar donde quieras, sacar o maximizar (Alt+Enter dentro del juego):
- La barra de reproducción tiene Jugar, Pausa, Paso (un solo fotograma de lógica) y Detener, y el selector de juego con el menú y todos los juegos de la raíz.
- Un clic en la vista le da el teclado y el ratón al juego; Mayús+F1 o un clic fuera se los devuelven al editor. Sin ellos, los atajos del juego (Esc, M, R, F12) no se disparan.
- Al cambiar el código, **Compilar → Compilar y reabrir**: el editor se cierra, el gestor lo vuelve a compilar y lo abre con la misma distribución y la misma escena.

Los paneles que sacas de la ventana, la Vista de juego incluida, se guardan con su monitor: al reabrir vuelven a él aunque haya cambiado de sitio, y si ya no está conectado aparecen dentro de la ventana principal. Si un juego encierra el ratón, el editor lo encierra en la Vista de juego, esté donde esté; Mayús+F1 o Esc lo sueltan.

Con **Ventana → Espacio de trabajo → Depuración**, el editor de una raíz muestra los sistemas del motor mientras el juego corre: tiempo, entrada, audio, animaciones, partículas, guardado, recursos cargados y fallidos, y el coste de cada frame (p50 y p95). Los volúmenes se cambian desde su panel, y la política de render, desde el botón «Vista» de la barra. Las claves de `Save.json` se editan siempre con confirmación. **Proyecto → Ajustes del proyecto** edita `Content/Config.json` y marca, antes de guardar, cada valor que el motor no aceptaría, con su campo y su causa.

Con **Ventana → Espacio de trabajo → Personajes** se abre **CharacterLab**, la herramienta de personajes del motor, en AwesomeEditor y en el editor de cada raíz. Se elige un juego de la raíz con catálogo de personajes, el Character System comprueba ese catálogo y CharacterLab guarda dibujos por capas, con deshacer y rehacer, como borradores de la raíz fuera de `Content/`. Su editor de pixel art tiene lápiz, borrador, relleno, líneas y formas, espejo, selección rectangular y a mano alzada, transformaciones, zoom entero de 1× a 32× y paletas del proyecto (GIMP `.gpl` y `.hex`), e importa y exporta PNG. Su mesa de importación corta imágenes y hojas de sprites por cuadrícula, a mano o por transparencia, pone a cada celda su pivote, conservado al recortar la transparencia, y sus etiquetas (fragmento, variante, acción, vista y cuadro), también por la fórmula de una hoja con contrato. Valida la pieza preparada con el Character System en un catálogo candidato, sin tocar el del juego, y la previsualiza con el compositor del motor, ensamblada con las demás piezas de su definición y con el color de cada canal tintable. Una pieza dibujada en el lienzo pasa a la mesa con un clic, entera o con un fragmento por capa en el orden del dibujo. Al publicarla, CharacterLab crea una versión nueva e inmutable del catálogo con la pieza y su atlas, la valida antes de instalarla y cambia solo `characterCatalog` en el descriptor del juego, sin pisar lo que haya cambiado otro editor o `ae-project`. Su panel Personaje ensambla un personaje con las piezas publicadas, con dos actores de apariencia propia, y comprueba su equipo vista a vista: dónde cae cada socket y cada fragmento. Guarda la apariencia en un slot de SaveManager de la raíz que el juego lee sin CharacterLab, y si el catálogo cambia de versión la migra sobre una copia. La ficha de pieza dice quién usa una pieza publicada y la cambia con su mismo ID, como versión PATCH o MINOR. Su panel Rig hace los rigs sin escribir JSON: el árbol de sockets, las capas y su orden en cada vista, las acciones con su clip y la pose de cada cuadro, arrastrando los sockets sobre el lienzo con los pies en su sitio, y el rango de cada articulación, del que el arrastre no deja salir. Tiene deshacer y un borrador en la raíz, y valida el rig con el Character System antes de publicarlo en una versión nueva del catálogo: un rig nuevo es MINOR, y uno publicado se cambia con su mismo ID como PATCH o MINOR. La ficha de pieza coloca cada fragmento en su socket y su capa del rig, dice qué capas de otras piezas tapa, une cada dibujo al socket que debe tocar y elige el dibujo de cada cuadro, para que una pieza con un dibujo por ángulo no gire uno solo. El panel Rig enseña las piezas compuestas por el motor sobre el rig en edición y marca las uniones que se abren al mover un socket, antes de publicar. Un rig se guarda como plantilla del catálogo y se aplica a las definiciones compatibles, con su misma revisión y escala: cada una pasa a un rig derivado, que nace con todo lo de la plantilla y se edita sin tocarla, salvo su árbol de sockets. La biblioteca de esqueletos del panel lista las plantillas y saca de ellas rigs nuevos. Su línea de tiempo crea y edita el clip de cada acción: sus cuadros, que se duplican y se quitan con sus marcas, su frecuencia, su modo y sus marcas de entrada y de cruce; copia y pega poses; elige el dibujo de cada pieza en cada cuadro, y declara el avance, los apoyos y la silueta de la acción y mide sus huesos. Reproduce con el reloj del motor, así que lo que se ve es lo que muestrea el juego, y exporta la hoja de contacto de una acción, con la versión publicada encima para compararlas. El clip, las poses y las piezas se publican juntos, en una sola versión validada. Una acción se guarda como plantilla de clip y se deriva en otro rig compatible, que nace con su clip, sus poses y su movimiento y los edita sin tocar la plantilla. Su panel Biblioteca reúne, por tipo y con búsqueda, lo que publican el catálogo del proyecto y los paquetes compartidos de la raíz: de un paquete se copian plantillas, con su procedencia, y se importan piezas con un alias, y un proyecto publica el suyo con sus piezas y sus plantillas. Cada juego decide cuándo pasa a la versión nueva de un paquete. Una familia tiene una variante por perspectiva, cenital, isométrica o lateral: otra definición con el rig de su proyección, las piezas dibujadas para ella y un clip propio para cada acción, sin conversión automática entre unas y otras. El motor trae dos maniquíes de prueba hechos por un guion, `ae-mannequins`, que dibuja cada píxel con las formas del editor y monta sus esqueletos y sus acciones con las operaciones de CharacterLab: uno lateral, de seis piezas y con espejo, y otro de ocho direcciones en vista elevada, con piernas y torso unidos por la pelvis. Los dos llevan reposo, andar, correr, saltar, aterrizar, agacharse, golpe y muerte, y viajan como paquete compartido, con sus plantillas de rig y de clip, en `Tools/CharacterLab/Mannequins/Content/`. Los juegos no enlazan CharacterLab.

Un proyecto puede añadir paneles propios a su editor sin tocar el motor (más abajo, en «Arquitectura y configuración»).

## Capturas de pantalla

Estas imágenes proceden de **ejecuciones reales**, conservan su encuadre y proporción originales y no son mockups. Las tomas se realizaron el **1 de noviembre de 2026** sobre las copias locales documentadas en el [registro de captura](https://github.com/Arukado01/awesome-engine-website/blob/main/docs/CAPTURE.md).

### Runner

Carrera entre plataformas y obstáculos, con ciudad en parallax, animación de sprites, partículas y HUD de distancia.

[![Runner en ejecución: personaje corriendo sobre plataformas, obstáculos y ciudad nocturna en varias capas.](Content/Media/runner-city.png)](https://awesomeengine.tech/showcase/#runner)

*Captura nativa de 800 × 800. Runner es una de las demos del proyecto AwesomeDemos.*

**[▶ Ver gameplay y galería de Runner](https://awesomeengine.tech/showcase/#runner)**

### Plaguefront — La frontera gris

Un proyecto independiente construido sobre Awesome Engine: tácticas por turnos, unidades, órdenes y un tablero hexagonal. Sus sistemas específicos de combate, terreno y economía pertenecen al juego.

[![Plaguefront en ejecución: tablero hexagonal, ejército azul, unidad Saber seleccionada y panel de órdenes.](Content/Media/plaguefront-orders.png)](https://awesomeengine.tech/showcase/#plagetale)

*Captura nativa de 1440 × 900. [Código de Plaguefront](https://github.com/Arukado01/Plagefront).*

<details>
  <summary>Ver el menú de Plaguefront</summary>
  <p><img src="Content/Media/plaguefront-menu.png" width="1000" alt="Menú real de Plaguefront — La frontera gris, con castillo medieval y opciones de juego." /></p>
</details>

**[▶ Ver gameplay y galería de Plaguefront](https://awesomeengine.tech/showcase/#plagetale)**

El showcase completo contiene **10 capturas y cuatro videos H.264 a 30 FPS**: dos de Runner y dos de Plaguefront. Mantienen la velocidad real del gameplay. Los videos publicados no incluyen audio; esta limitación de la captura no describe la capacidad de audio del motor. Las demostraciones corresponden al código local registrado, no a una release binaria certificada.

## 🎮 Demos

Las nueve demos forman el proyecto **[AwesomeDemos](https://github.com/Arukado01/AwesomeDemos)**, generado con `ae-project` y compilado contra este motor como dependencia fijada. Cada demo tiene su descriptor en `Games/Projects/`; el menú muestra ocho en este orden y Bounce queda registrada sin botón.

| Demo | Qué demuestra |
| --- | --- |
| Clicker | Objetivos, tiempo, entrada de ratón/gamepad y récord persistente. |
| Memory Card | Pares de cartas, mezcla y progresión de rondas. |
| Tic-Tac-Toe | Turnos locales y rival controlado por el juego. |
| Minesweeper | Tablero, minas, banderas y revelado de casillas. |
| Runner | Plataformas, carrera, salto, deslizamiento, parallax y sprites. |
| Tetris | Piezas, rotación, caída, líneas y puntuación. |
| Pong | Contra la máquina o a dos jugadores locales, con vidas, rebotes y música. |
| Breakout | Paleta, ladrillos, bonus, vidas y récord persistente. |
| Bounce | Paleta, rebotes, vidas, audio y guardado de récord (sin botón: se abre por nombre). |

**Plaguefront se desarrolla en [otro repositorio](https://github.com/Arukado01/Plagefront)** y se presenta como ejemplo de un juego construido sobre el motor.

## Compilar y ejecutar

### Requisitos

- Compilador con C++20 y una biblioteca estándar compatible con `std::format`.
- **CMake 3.28 o posterior**, **Git** y conexión para la primera descarga de dependencias, que se bajan por git.
- **Ninja** si utilizas los comandos siguientes.
- En Windows, una terminal con el compilador y sus herramientas disponibles en `PATH`. La configuración de `.vscode` usa MinGW/GCC y GDB; CMake también contempla MSVC.
- Para compilar desde el editor, esas herramientas tienen que estar en el `PATH` de Windows, no solo en el de una terminal: el editor las lanza él mismo.
- Opcional, con GCC: **LLVM**. Su `ld.lld` enlaza el editor de cada raíz mucho antes que el enlazador de GCC (`AE_FAST_LINKER`, en las opciones de compilación); en `C:\Program Files\LLVM\bin` no hace falta ponerlo en el `PATH`.

Desde una terminal:

```sh
git clone https://github.com/Arukado01/AwesomeEngine.git
cd AwesomeEngine
cmake -S . -B Build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build Build --parallel
```

El build del motor produce la biblioteca `awesome_engine`, el editor (`Build/Editor/AwesomeEditor.exe`), la herramienta `ae-project` (`Build/ae-project.exe`), las pruebas (`ctest --test-dir Build`) y un ejecutable mínimo. Con `-DAE_BUILD_EDITOR=OFF` el editor y sus dependencias no se descargan ni se compilan.

El editor arranca desde cualquier carpeta: sus recursos viajan junto al ejecutable. Guarda sus preferencias y distribuciones en `%APPDATA%/AwesomeEngine/Editor/`, o en la carpeta que indique la variable `AE_EDITOR_HOME`. El editor de cada raíz (`<proyecto>_editor`) lo compila y lo abre el gestor, desde la carpeta `Build/Editor/` de la raíz, donde está su `Content/`; para compilarlo a mano, configura la raíz con `-DAE_BUILD_EDITOR=ON`.

El ejecutable mínimo se ejecuta desde la **raíz del repositorio**, junto a la carpeta `Content`:

```powershell
.\Build\AwesomeEngine.exe
```

Sin proyectos, su menú muestra «Sin juegos disponibles»: sirve para comprobar ventana, menú, pausa, capturas y pantalla completa. No cambies antes al directorio `Build`: la configuración y los recursos utilizan rutas relativas.

Para jugar las demos, clona AwesomeDemos, compílalo contra este checkout y ejecuta `demos.exe` desde su carpeta `Build`, donde el build deja su `Content/`:

```powershell
git clone https://github.com/Arukado01/AwesomeDemos.git
cmake -S AwesomeDemos -B AwesomeDemos/Build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAE_ENGINE_DIR=<este repositorio>
cmake --build AwesomeDemos/Build
```

Sin el motor en disco, AwesomeDemos también lo descarga en un commit fijo: su README explica cómo.

El ejecutable de un proyecto, como `demos.exe`, lleva su `Content/` al lado: al arrancar se sitúa en su carpeta, así que también se puede lanzar desde cualquier otra. El ejecutable mínimo no lo lleva, y por eso se lanza desde la raíz.

Para otra configuración puedes emplear un directorio separado, por ejemplo `-B BuildRelease -DCMAKE_BUILD_TYPE=Release`. No mezcles generadores ni compiladores en la misma caché. Las rutas absolutas que puedan aparecer en `.vscode` deben adaptarse al equipo.

El motor arranca siempre en la escena `Menu`. Cada proyecto añade sus escenas y sus botones desde sus descriptores (`Games/Projects/*.json`); `ae-project create` crea un proyecto nuevo con su propio ejecutable. `ae-project remove` retira un proyecto de su raíz, moviendo sus archivos a `Games/Projects/.ae-trash/` sin borrar nada, y `ae-project restore` lo devuelve.

**[Guía de instalación](https://awesomeengine.tech/docs/instalacion/)** · **[Solución de problemas](https://awesomeengine.tech/docs/problemas/)**

### Opciones de compilación

Se pasan al configurar, como `-DAE_ENABLE_LAN=ON`:

| Opción | Por defecto | Qué hace |
| --- | --- | --- |
| `AE_BUILD_EDITOR` | `ON` en el motor; `OFF` en una raíz | Compila el editor, CharacterLab y sus herramientas, y baja Dear ImGui e ImGui-SFML. |
| `AE_ENABLE_LAN` | `OFF` | Compila el transporte de red opcional (SFML Network) y sus pruebas. |
| `AE_PERFORMANCE_PROBES` | `OFF` | Compila las sondas de rendimiento de `Tests/Performance/`: programas que miden un escenario y escriben su traza (`perf.csv`), no pruebas de CTest. Un proyecto añade las suyas con `ae_add_project_probe`. Solo en Windows. |
| `AE_DEPENDENCY_DEBUG_INFO` | `OFF` | En una raíz que compila el motor con su editor, conserva la información de depuración de SFML, spdlog, TGUI e ImGui-SFML. Sin ella, con GCC o Clang, el editor de la raíz pesa menos; el código del motor y del proyecto la conserva siempre. |
| `AE_FAST_LINKER` | `ON` | Con GCC en Windows y el motor compilado con su editor, enlaza con `ld.lld`, de LLVM, el juego, el editor y las pruebas (`ae_add_project_test`) de cada proyecto, si lo encuentra en el `PATH` o en `C:\Program Files\LLVM\bin`. Tras un cambio del motor, el editor de una raíz se enlaza unas quince veces antes (en Luciérnagas, en 1 s en lugar de en unos 17 s). Sin LLVM, o con `OFF`, enlaza el de GCC, como siempre; también los demás ejecutables de la raíz y las sondas de rendimiento. |

### Plataformas

| Plataforma | Estado verificado |
| --- | --- |
| **Windows** | El motor, el editor y las demos se compilan y pasan sus pruebas con GCC 15 y Ninja, también desde una configuración limpia que baja todas las dependencias. Runner y Plaguefront se ejecutaron para las demostraciones. Esto no sustituye una prueba de instalación en cada equipo. |
| **macOS** | Sin compilación ni ejecución validadas en esta entrega. |
| **Linux** | Sin compilación ni ejecución validadas en esta entrega. Hay discrepancias `utils` / `Utils` que deben revisarse en sistemas sensibles a mayúsculas. |

El uso de bibliotecas multiplataforma no equivale a una matriz de compatibilidad probada del proyecto.

### Controles globales

| Control | Acción |
| --- | --- |
| **Escape** | Abrir o cerrar el overlay de pausa. |
| **R** | Reiniciar la escena actual. |
| **M** | Volver al menú. |
| **F12** | Guardar una captura en `Content/Screenshots`. |
| **Alt+Enter** | Alternar pantalla completa, con confirmación. |

El menú vive en el motor y cada proyecto añade sus botones. Los controles propios de cada juego se encuentran en sus fuentes y en la documentación.

## ⚙️ Arquitectura y configuración

El bucle principal llama a `ProcessEvent()`, `Update()` y `Render()`. Cada juego implementa [Scene](Engine/Include/Scene/Scene.h) y recibe acceso al [EngineContext](Engine/Include/Core/EngineContext.h). La fábrica conserva las escenas y `SceneManager` solicita sus transiciones.

Un programa puede alojar el motor en su propia ventana a través de [EngineHost](Engine/Include/Core/EngineHost.h): decide el rectángulo donde se ve el juego (o una textura), qué eventos le llegan, cuándo tiene el foco, si avanza, se pausa, da un paso o se detiene, y dónde encerrar el ratón cuando el juego lo pide. Es lo que hace la Vista de juego del editor. Sin anfitrión, como en el ejecutable de cada proyecto, el motor se comporta igual que siempre.

Un proyecto añade paneles propios a su editor desde su `CMakeLists.txt`. Cada panel deriva de [EditorPanel](Tools/Editor/Include/Editor/EditorPanel.h), y una función del proyecto los registra con `app.AddPanel(...)`. El juego no enlaza esas fuentes:

```cmake
ae_add_project(MiJuego
  EDITOR_SOURCES Editor/MiPanel.cpp
  EDITOR_REGISTER RegistrarMisPaneles   # void RegistrarMisPaneles(AeEditor::EditorApp &app)
)
```

```mermaid
flowchart LR
  A["Scene::Render()"] --> B["RenderTexture"]
  B --> C["Bloom + Monitor"]
  C --> D["Ventana SFML"]
  E["TGUI + cursor"] --> D
```

Este diagrama resume el pipeline de [RenderManager](Engine/Source/Managers/RenderManager.cpp). Los efectos se activan cuando hay soporte de shaders; Glitch e inversión tienen código existente, pero no forman parte de la cadena activa documentada.

[Content/Config.json](Content/Config.json) controla tamaño y título de ventana, límite de frames, delta máximo, volumen y cursor. Se lee al arrancar; no hay recarga automática. Los parámetros de cada juego están en el `Games/Include/Config` de su proyecto y requieren recompilación. `Content/Save.json` contiene el guardado local.

El límite configurado de 120 FPS es un objetivo de la ventana, **no un resultado de benchmark**. La pérdida de foco pausa la escena y el bucle omite el renderizado hasta recuperarlo.

### Dependencias

Las versiones están declaradas en [CMakeLists.txt](CMakeLists.txt) y en [Tools/Editor/CMakeLists.txt](Tools/Editor/CMakeLists.txt). `FetchContent` las baja por git con su etiqueta y comprueba que la etiqueta apunte al commit fijado: si alguien la moviera, la configuración se detiene.

| Dependencia | Versión | Uso |
| --- | --- | --- |
| SFML | 3.1.0 | Ventana, eventos, gráficos y audio. |
| TGUI | 1.13.0 | Interfaz del juego sobre el backend SFML Graphics. |
| nlohmann/json | 3.12.0 | Configuración y guardado. |
| spdlog | 1.16.0 | Logs y diagnóstico. |
| magic_enum | 0.9.8 | Utilidades para enumeraciones. |
| Dear ImGui | 1.91.9b (rama docking) | Interfaz del editor. Solo con `AE_BUILD_EDITOR`. |
| ImGui-SFML | 3.0 | Puente entre Dear ImGui y SFML. Solo con `AE_BUILD_EDITOR`. |

SFML Network y TGUI GUI Builder están deshabilitados en esta configuración. Los juegos no enlazan Dear ImGui ni el editor.

### Organización

```text
AwesomeEngine/
├── Engine/
│   ├── Include/         Contratos, contexto, gestores y utilidades
│   └── Source/          Bucle, escenas, menú, renderizado y servicios
├── Tools/
│   ├── CharacterLab/    CharacterLab: autoría de personajes, dentro del editor
│   ├── Editor/          Editor: marco de ventanas, paneles y sus recursos
│   └── ProjectGenerator/  ae-project: catálogo, plantillas y generador de proyectos
├── cmake/               ae_add_project para los proyectos y la descarga fijada de dependencias
├── Tests/               Pruebas CTest del motor y del generador, y sondas de rendimiento (Performance/)
├── Content/             Base del motor: configuración, fuente, tema, shaders, icono, fondo y audio del menú
│   └── Media/           Portada y capturas reales de este README
├── CMakeLists.txt       Compilación y dependencias
└── LICENSE.md           Licencia del código
```

## 📚 Documentación y evolución

La [documentación oficial](https://awesomeengine.tech/docs/) reúne nueve guías de instalación, configuración, arquitectura, renderizado, recursos, escenas, entrada/audio y diagnóstico. Las afirmaciones técnicas de referencia se contrastaron con el commit [`26f8796`](https://github.com/Arukado01/AwesomeEngine/tree/26f87960712bb1d5ff91ddce9370ff65256bf191).

El [sitio oficial tiene su propio repositorio](https://github.com/Arukado01/awesome-engine-website): Astro y TypeScript, temas claro/oscuro/sistema, documentación buscable, galerías y videos reales, Firebase Hosting y validación/despliegue con GitHub Actions. Su pipeline comprueba la web; no certifica la compilación de este motor. El envío desde el formulario web permanece pendiente de configurar las credenciales de Gmail SMTP y Turnstile y confirmar una recepción real.

## 🤝 Contribuir

Para comunicar un problema, abre una [incidencia](https://github.com/Arukado01/AwesomeEngine/issues) con el commit, sistema operativo, compilador, comando, directorio de trabajo y pasos para reproducirlo. Incluye el error original e indica si existen cambios locales.

Para proponer una mejora, trabaja en una rama, limita el cambio a un problema concreto y explica qué comportamiento cambia y cómo lo verificaste. Conserva los avisos de autoría y la procedencia de cualquier recurso añadido.

## 📄 Licencia y recursos

El código del proyecto se distribuye bajo [MIT](LICENSE.md), copyright © 2026 Carlos Cortina. [AwesomeDemos](https://github.com/Arukado01/AwesomeDemos) publica su código, sus texturas, sus sonidos y sus músicas bajo la misma licencia; conserva también los avisos específicos presentes en sus fuentes, incluido el de `Games/Include/Tetris.h`. [AwesomeLevels](https://github.com/Arukado01/AwesomeLevels) publica Luciérnagas, con su código y las texturas que dibuja su propio programa, bajo la misma licencia. La fuente de interfaz del editor, Roboto Medium, viaja con su licencia Apache 2.0 en `Tools/Editor/Assets/Fonts/`. Los maniquíes de prueba de `Tools/CharacterLab/Mannequins/`, con el guion que los dibuja, se distribuyen bajo la misma licencia MIT que el código.

Las capturas muestran recursos de los videojuegos; no conceden una licencia adicional sobre cada textura, fuente, música o material de terceros. Consulta el [registro de procedencia y atribuciones](https://github.com/Arukado01/awesome-engine-website/blob/main/docs/ASSETS.md) y el [registro de captura](https://github.com/Arukado01/awesome-engine-website/blob/main/docs/CAPTURE.md). La portada reutiliza el logo A y el diseño aprobados para la web oficial.
