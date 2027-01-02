# OpenBF1942-Plus

<p align="center"><img src="docs/banner.svg" alt="OpenBF1942-Plus" width="100%"></p>

![Status: alpha](https://img.shields.io/badge/status-alpha-orange)
![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)
![Platform: Linux | Windows | Android (experimental)](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20Android%20(experimental)-lightgrey)
![C++17 | OpenGL 3.3](https://img.shields.io/badge/C%2B%2B17-OpenGL%203.3-lightgrey)
![Battlefield 1942](https://img.shields.io/badge/Battlefield-1942-8a7a52)
[![Docs](https://img.shields.io/badge/docs-online-f2b766)](https://opengameplus.github.io/OpenBF1942-Plus/)

**Español** · [English](README.md) · [Português](README.pt.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · [Русский](README.ru.md)

**Battlefield 1942 en un motor nuevo.** OpenBF1942-Plus es una reimplementación independiente de Refractor 1, el motor de Battlefield 1942, escrita desde cero: lee los archivos del propio juego desde tu instalación y los ejecuta en sistemas modernos. El objetivo es jugar con y contra el juego original: clientes originales en nuestro servidor, nuestro cliente en servidores originales.

<p align="center"><img src="docs/images/original_client.jpg" alt="El cliente original de Battlefield 1942 jugando en nuestro servidor: una calle de Berlín con bots y un T-34" width="100%"></p>
<p align="center"><sub>El juego original, sin modificar, jugando en nuestro servidor: a los soldados y tanques de alrededor los mueve OpenBF1942-Plus.</sub></p>

<table>
  <tr>
    <td><img src="docs/images/first_person.jpg" alt="El Alamein en primera persona, eligiendo un arma en la barra de abajo"></td>
    <td><img src="docs/images/landing.jpg" alt="Soldados saliendo del agua en Omaha Beach, con un Sherman en la arena"></td>
  </tr>
  <tr>
    <td><img src="docs/images/aircraft.jpg" alt="Un Spitfire sobre El Alamein con el tren de aterrizaje recogido"></td>
    <td><img src="docs/images/tanks.jpg" alt="Un Tiger en Kursk, tripulado por bots"></td>
  </tr>
  <tr>
    <td><img src="docs/images/stalingrad.jpg" alt="Un T-34 tripulado por bots en Stalingrado"></td>
    <td><img src="docs/images/menu.jpg" alt="El menú original de batalla instantánea, dibujado por nuestro motor"></td>
  </tr>
  <tr>
    <td><img src="docs/images/spawn.jpg" alt="La pantalla de aparición original: equipos, mapa grande y puntos de aparición"></td>
    <td><img src="docs/images/scoreboard.jpg" alt="El marcador original en Berlín"></td>
  </tr>
</table>
<p align="center"><sub>El Alamein, Omaha Beach, Stalingrado y el menú original, dibujados por OpenBF1942-Plus a partir de los archivos del juego original. Los vehículos y los compañeros los llevan sus bots.</sub></p>

## Qué funciona hoy

- **Los 78 mapas de Battlefield 1942, Road to Rome y Secret Weapons of WWII cargan y se dibujan**: terreno, edificios, árboles, agua, cielo, niebla e iluminación según la configuración de cada mapa.
- **Cinco modos de juego contra bots**: conquista, captura la bandera, duelo por equipos, cooperativo y objetivos, cada uno en los mapas que lo incluyen, con tickets, límite de tiempo, rondas y rotación de mapas. Los equipos se llenan de forma pareja hasta 64 jugadores, y los muertos vuelven en oleadas.
- **Infantería**: los cinco kits con cargadores y recargas, pistolas, granadas, minas, cargas explosivas y botiquines, depósitos de suministros, agacharse y tumbarse, escaleras, nado y paracaídas, en primera persona, con las animaciones del juego.
- **Vehículos**: coches, tanques, aviones y barcos que puedes conducir, con asientos para artilleros y pasajeros, tren de aterrizaje, armas con munición limitada que se recargan en los depósitos de vehículos, reparación con la llave del ingeniero o en los talleres, y restos destruidos. Los destruidos vuelven a aparecer, y el jugador puede desembarcar una lancha llena de bots bajando la rampa.
- **Bots con un plan**: cada equipo elige una estrategia de los scripts de IA del propio mapa y manda a sus bots a atacar o defender áreas, una versión simplificada de la IA estratégica del original (conquista y cooperativo). Siguen los mapas de navegación de cada nivel, tripulan tanques y lanchas de desembarco, manejan los cañones de los barcos, vuelan y bombardean, se cubren, lanzan granadas, colocan minas, curan a los heridos, reparan vehículos dañados, abandonan los que arden y recurren a la pistola.
- **Reglas leídas del servidor original**: ritmo de captura y de tickets, oleadas de reaparición, fuego amigo, dispersión de las armas a pie y en vehículos, tiempos de reaparición de vehículos y gravedad; lo que no se pudo leer está marcado como suposición en la documentación.
- **El menú principal original**, dibujado a partir de los propios archivos de menú del juego con sus fuentes, fundidos, animaciones y sonidos: SINGLEPLAY → INSTANT BATTLE → un mapa → START lo pone en marcha, y el panel de perfiles usa, crea y borra los perfiles de tu juego. CREATE GAME abre un servidor para tus amigos en la red local, CUSTOM GAME cambia de mod y OPTIONS cambia teclas, vídeo y sonido, con ratón o teclado.
- **Tus propios controles**: teclas, ejes del ratón, sensibilidad e inversión salen de tu perfil de Battlefield 1942; el ratón pilota los aviones, como en el original.
- **Efectos, sonido y HUD a partir de los datos del juego**: fogonazos, explosiones, impactos, humo y fuego en vehículos dañados, restos en llamas, polvo, escape y estelas; armas, motores, pasos, voces, radio y sonido ambiente; un HUD dispuesto como el original (vida y cargador, tickets, minimapa, mensajes de bajas, botones de radio, paneles de vehículo).
- **Comparado con el cliente original** en los mismos puntos de Berlín y El Alamein: edificios, bruma, cielo, vehículos y arena dentro de un 15 % aproximado; el HUD medido sobre capturas del original.
- **Investigación de red**: dos sesiones entre cliente y servidor originales grabadas; transporte, consulta del servidor, servidor maestro, 51 eventos de juego y todas las actualizaciones de objetos grabadas decodificados ([network.md](docs/formats/network.md)); nuestro propio servidor, `obf_server`, ejecuta un nivel con sus bots y varias personas pueden unirse desde la ventana del juego (`--connect`) con el protocolo del original (un cliente original se une y juega en Berlin, El Alamein, Midway y Kursk; inicial, con carencias conocidas).

> [!NOTE]
> **Alfa.** Se puede jugar de principio a fin, contra bots y en red, pero lo ha probado una sola persona, en pocos mapas, y muchos valores siguen siendo suposiciones. El menú principal original funciona salvo la campaña; su lista de internet muestra los servidores de la comunidad, y la clave de tu juego instalado permite entrar en ellos (probado en uno); la velocidad máxima y las marchas de los tanques y la carrera del soldado están calibradas con una grabación del original, los coches aún no. El juego original funciona en nuestro servidor (probado por una persona en Berlin, El Alamein, Midway y Kursk), pero no con dos de sus jugadores a la vez; el nuestro ha entrado desde un PC y un teléfono a la vez, en Berlin. Los bots aún se atascan en algunos sitios.

> [!IMPORTANT]
> **No se incluye contenido del juego: trae tus propios datos.** Este repositorio es solo código fuente: sin ejecutables, archivos, mapas, modelos, texturas ni sonidos. El motor los lee de una copia de Battlefield 1942 que **posees legalmente**, indicada aquí como `<BF1942_DIR>`.

## Cómo jugar

**Windows:** descarga el zip de [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases), descomprímelo y ejecuta `play.bat`; la primera vez pide tu carpeta de Battlefield 1942, la que contiene `Mods/`. Abre el menú principal original: SINGLEPLAY → INSTANT BATTLE → un mapa → START. Desde la v0.8.0, cuando hay una versión más nueva el menú pregunta y, con YES, la instala, aquí y en Linux; en Android solo avisa. El `README.txt` del zip explica cómo empezar directamente en un mapa. Si algo falla: [abre un issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) con el `play.log` que escribe.

**Linux** (x86-64; desde la v0.5.1): descomprime el `linux-x86_64.tar.gz`, instala SDL2 y libepoxy desde tu distribución (`sudo apt install libsdl2-2.0-0 libepoxy0`) y ejecuta `./play.sh`, o `./server.sh` para el servidor; el resto es como en Windows. Nadie lo ha probado aún en un escritorio Linux: cuéntanos.

**Android** (experimental; ARM de 64 bits, Android 8 o posterior; desde la v0.7.0): copia tu carpeta de Battlefield 1942 al teléfono, instala el `.apk` desde [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases) (Android te pedirá permitir apps de fuera de su tienda) y, la primera vez, elige esa carpeta. La app hace su propia copia de `Mods`, así que necesita otro tanto de espacio; después puedes borrar la tuya. Abre el mismo menú y se juega con botones en la pantalla, que EDIT permite mover. Probado en un solo teléfono: [cuéntanos cómo va en el tuyo](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose).

**El juego original en nuestro servidor** (se buscan probadores): ejecuta `server.bat` del zip y luego, en un símbolo del sistema dentro de tu carpeta de Battlefield 1942, `BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0` (desde otro PC, la dirección del PC servidor). Úsalo en casa o con gente de confianza, no como servidor público. Una persona lo ha jugado en Berlin, El Alamein, Midway y Kursk, con aviones y barcos; no se han probado otros mapas ni varios jugadores a la vez: [cuéntanos cómo va](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose), con el `server.log` que escribe.

**Desde el código** (Linux, Windows): compila el motor (ver [Compilación](#compilación)) y apúntalo a esa carpeta:

```sh
build/obf_mapview "<BF1942_DIR>" bf1942 --menu                   # el menú principal original
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --play 2      # conquista en el equipo 2, kit de asalto
build/obf_mapview "<BF1942_DIR>" bf1942 Omaha_Beach --play 2 --mode coop   # cooperativo con la IA estratégica
build/obf_mapview "<BF1942_DIR>" bf1942 Wake                     # cámara libre
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --drive Willy  # un vehículo delante de la cámara
build/obf_sim "<BF1942_DIR>" bf1942 El_Alamein --play 2 --sim 600 # sin ventana: 10 minutos de conquista, en texto
```

| Controles | |
|---|---|
| Moverse, mirar | WASD, ratón (capturado; F10 lo libera), shift camina, espacio salta, 9 abre el paracaídas al caer |
| Armas | clic izquierdo dispara, clic derecho hace zoom, R recarga, 1–9 armas del kit (o la rueda: disparar toma la resaltada en la barra), con las cargas explosivas el clic derecho saca el detonador y disparar las detona; las granadas salen a plena fuerza con el clic izquierdo y, con el derecho, más fuerte cuanto más se mantiene; en un vehículo el clic derecho (o el 0 del teclado numérico) suelta bombas o dispara la ametralladora coaxial |
| Postura, vista | ctrl izquierdo agacharse, Z tumbarse, C o V en un vehículo: desde dentro o desde fuera |
| Aparición, mapa | elige un punto de aparición en el mapa y una clase (ratón o 1–5) y luego DONE; Intro abre esa pantalla en cualquier momento, M muestra el mapa grande, Tab pulsado la tabla de puntuaciones |
| Vehículos | E subir / bajar, 1–8 cambiar de asiento, WASD conducir, el ratón apunta las torretas |
| Radio | F1–F7 abre un menú, luego F1–F7 envía un mensaje; F8 muestra u oculta los botones de radio |
| Aviones | W / S gas, ratón o flechas cabeceo y alabeo, A / D timón |
| Lanchas de desembarco | flecha arriba baja la rampa (en la orilla, los bots se bajan), flecha abajo la sube |
| Cámara libre | botón derecho mira, WASD / QE mueven, shift rápido; C muestra las mallas de colisión; Esc sale |

Estos son los valores por defecto; a pie, en vehículos y en aviones se usan las teclas de tu perfil del juego.

## Hoja de ruta

El orden, con los motivos y los criterios de salida, está en [docs/roadmap/roadmap.md](docs/roadmap/roadmap.md):

1. **Consolidar** (hecho): el juego como biblioteca, un renderizador y ejecutables finos; integración continua.
2. **Investigación del protocolo de red** (dos sesiones grabadas, la mayor parte del tráfico decodificado): en paralelo con los pasos siguientes.
3. **IA** (navegación e IA estratégica hechas; los bots aún se atascan en algunos sitios), **audio** (casi todos los sonidos), **HUD** (dispuesto como el original; quedan algunas piezas).
4. **Soldados y armas completos** (casi hecho), **tripulaciones de vehículos** (tierra, mar y pilotos hechos), **efectos** (partículas y restos en llamas hechos).
5. **Fidelidad**: medir el original y calibrar (velocidades de tanques y soldados hechas).
6. **Modos de juego** (hecho: los cinco modos, límite de tiempo, rotación), **menús** (el menú principal funciona salvo la campaña).
7. **Red**: servidor y cliente propios (el juego original entra en nuestro servidor y juega en cuatro mapas), y luego nuestro cliente en servidores originales (entra y juega en seis mapas, a pie y con tanques, aviones y barcos; por internet ha entrado en uno, con la clave del juego instalado; por ahora solo en servidores sin control de contenido).
8. **Render**, **distribución** (paquetes para Windows, Linux y, de forma experimental, Android en cada versión; pantalla panorámica, mods).

## Para colaboradores

Toda ayuda cuenta: probarlo e informar de lo que falla, compararlo con el juego original, o código. Los [issues](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues) llevan etiquetas por área (rendering, vehicles, bots, menus, network, platform); `good first issue` marca un buen sitio para empezar. La documentación técnica, en inglés, empieza en [docs/README.md](docs/README.md): formatos de archivo, decisiones de arquitectura y deuda conocida. [AGENTS.md](AGENTS.md) es el punto de entrada para agentes de programación con IA.

## Compilación

C++17, CMake, SDL2, OpenGL 3.3 (libepoxy) y Jolt Physics, que CMake descarga al configurar la primera vez. En Debian o Ubuntu:

```sh
sudo apt install cmake g++ git libsdl2-dev libepoxy-dev
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
# -> build/obf_mapview (ventana), build/obf_sim (sin ventana), build/obf_server (servidor)
```

En Windows: MSVC (Visual Studio 2019 Build Tools o posterior) con vcpkg; los comandos exactos están en [SYSTEM_SUMMARY](docs/ai/SYSTEM_SUMMARY.md#commands). La app de Android se compila con `android/build.sh`; lo que necesita también está ahí.

<details>
<summary><b>Herramientas en Python</b></summary>

Lectores de los formatos del juego, solo con la librería estándar de Python 3.

```sh
python3 tools/rfa.py list    "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa"
python3 tools/rfa.py extract "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa" out/
python3 tools/conscript.py "<BF1942_DIR>" bf1942 Wake    # cargar un mapa, imprimir un resumen
python3 tools/sm.py "<BF1942_DIR>" bf1942 standardMesh/willy_hul_m1 out/jeep   # OBJ + texturas
python3 -m unittest discover tools     # tests
python3 tools/check_docs.py            # chequeos de documentación
```

</details>

<details>
<summary><b>Qué hay en cada sitio</b></summary>

| Ruta | Contenido |
|---|---|
| `engine` | El motor en C++: archivos, scripts, mallas, terreno, animación, física, reglas de juego, IA, audio, HUD, renderizador y los ejecutables |
| `android` | La app de Android: sus pantallas en Java y el script que la compila |
| `tools` | Lectores de los formatos en Python, el comprobador de documentación y sus tests |
| `docs/formats` | Las especificaciones de los formatos de archivo y de red |
| `docs/architecture` | Capas, límites y las decisiones de arquitectura (ADR) |
| `docs/roadmap` | La hoja de ruta y la deuda conocida |
| `docs/ai` | La capa de memoria para agentes de IA |

</details>

## Transparencia

- **Quién lo mantiene:** OpenGamePlus. Me gustan los juegos antiguos y quiero seguir jugando a Battlefield 1942 con amigos en los sistemas actuales, con un motor abierto que la comunidad pueda mantener vivo.
- **Cómo se hace el trabajo:** trabajo con [Claude Code](https://claude.com/claude-code), el asistente de programación de Anthropic. El código y la documentación, incluidos este README y sus traducciones, se escriben con su ayuda. Los commits hechos así llevan una línea `Co-Authored-By: Claude` en su mensaje, de modo que se pueden identificar en el historial con `git log`.
- **Código original:** no se copia código del motor original en este repositorio. El motor se escribe a partir de los archivos de datos del juego, de observar el juego original en marcha y de datos leídos en investigaciones de terceros, entre ellas las descompilaciones publicadas del servidor dedicado de Linux y del cliente de Mac, que se leen para extraer datos y nunca se copian ([referencias](docs/references.md)).
- **Qué no es:** no es un proyecto oficial y no está afiliado a Electronic Arts ni a DICE. No contiene archivos del juego.

## Aviso

Esta es una reimplementación independiente del motor Refractor 1. No está afiliada, autorizada, patrocinada ni respaldada por Electronic Arts Inc., EA Digital Illusions CE (DICE) ni ninguna de sus filiales.

"Battlefield" y "Battlefield 1942" son marcas comerciales de Electronic Arts Inc. En este repositorio se usan solo con fines de identificación e interoperabilidad, para describir lo que ejecuta el motor. No se reclama ningún derecho sobre esas marcas.

Este proyecto no proporciona datos del juego protegidos por derechos de autor ni ayuda a obtenerlos. Para usarlo con contenido real del juego, debes aportar los archivos de datos de una copia de Battlefield 1942 que poseas legalmente.

Si eres titular de derechos y crees que algo de aquí no debería distribuirse, abre una issue o contacta con el mantenedor y se atenderá con prontitud.

Las capturas de pantalla muestran contenido de Battlefield 1942, propiedad de Electronic Arts Inc., solo con fines de identificación.

## Licencia

[GNU Affero General Public License v3.0](LICENSE). Quien distribuya el motor, o ejecute una versión modificada como servidor de red para otros, debe ofrecer su código fuente bajo la misma licencia. Las bibliotecas de terceros mantienen las suyas: SDL2 (zlib), libepoxy (MIT) y Jolt Physics (MIT).

## Créditos

- [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [SDL](https://www.libsdl.org/) y [libepoxy](https://github.com/anholt/libepoxy)
- Electronic Arts / DICE, por el juego
