# Seguimiento del port experimental

FZ se obtuvo de [fz-master](https://github.com/fzurita/mupen64plus-ae/tree/fz-master)
en `f3c381bcc58e4adce897aba323193d3f407e30e3`. La revisión integra sus
dependencias como árboles normales. `git ls-files -s` mostró cero entradas
de modo 160000. Las revisiones de importación que constan en los archivos
`.gitrepo` aparecen abajo. El árbol de FZ en la revisión indicada es la
referencia efectiva para compilar.

| Componente | Revisión de importación |
| --- | --- |
| Mupen64Plus Core | 3c4182f7473ba77e4fa1145f4de0eae098b12972 |
| RSP HLE | f22dc143771f1a0784c7d62977722a68fa0bdf85 |
| RSP CXD4 | b252fc1ebc32f3d52400f327cf5910bb7cc586ae |
| ParaLLEl RSP | a6566dad6c09a925e7ae7d714b8fd24fb9667627 |
| GLideN64 | a2f16608b395515c60067f29c12d95c63975d33b |
| Glide64mk2 | e54bfef074a63291569b4bd666a1ccb73b41d8ff |
| Rice | 677257a3110abc4a5ce2fa3dd7e58443c2cdc7a0 |
| Angrylion Plus | 3744ec766ed8d2c15fd5cbb4ac3c241b852b6e69 |
| ParaLLEl RDP | 20e39fd12e879e080b059678531bfdfce9163f14 |
| Entrada Raphnet | 5715b943fd70f3ed801f1493e9b92cd5b38ab84a |

GLES2N64 vive en `mupen64plus-video-gln64`, con árbol Git
`75c5f659cd57a7e226163a0d4ed3fcc9fdb33dcb` en la revisión de FZ.

La referencia local [ReARMed de Renetrox](https://github.com/Renetrox/Mupen64Plus-ReARMed)
está en `5007d9f0d5fc18e05eb7261e2ee744ca9bba3cbb`.
De ese árbol se tomó solamente la cabecera de la API pública de Libretro,
que conserva su licencia.

## Comparación de código

- En GLideN64 se compararon con `git diff --no-index --ignore-space-at-eol`
  `FrameBuffer.cpp`, `DepthBuffer.cpp`, `TextureFilterHandler.cpp` y
  `gSP.cpp`. Cambian la validación de las copias en RDRAM y la resolución
  de texturas con multimuestreo, la creación y copia de texturas de
  profundidad, las opciones del filtrador de texturas y la iluminación
  y transformación de vértices. En ReARMed hay además un tratamiento
  específico del tamaño del búfer de profundidad a resolución nativa y
  comprobaciones de rango en la ruta T3DUX.
- En RSP HLE, `src/hle.c` de ReARMed agrega detección por firma para
  Battle for Naboo e Indiana Jones and the Infernal Machine y código para
  ejecutar segmentos HLE con retorno a LLE. En FZ se conservan como
  módulos separados CXD4 y ParaLLEl RSP. Se comparó también el código
  vectorial `vu/vu.c` de CXD4 y se observaron diferencias.
- FZ incorpora Glide64mk2, GLN64, Rice, GLideN64, Angrylion Plus y
  ParaLLEl RDP. ReARMed integra `glide2gl`, `gles2n64`, `gles2rice`,
  GLideN64, Angrylion y ParaLLEl. Glide64mk2 de FZ configura frameskip
  automático o manual en `Glide64/Main.cpp` y lo usa en `Glide64/rdp.cpp`.
  `glide2gl` tiene un adaptador en C con reloj de Libretro y contabiliza
  los saltos de RDP por intervalo. En el GLN64 de FZ, `gles2N64.cpp`
  exporta `SetFrameSkipping` y `FrameSkipper.cpp` compara los cuadros
  esperados según el reloj con los procesados. En Rice se comparó
  `FrameBuffer.cpp` con su equivalente en GLES2Rice. Ambos usan un
  marcador de cuadro guardado para el backbuffer y siguen las direcciones
  de color y VI.
- FZ controla la velocidad mediante `apply_speed_limiter` en
  `main/main.c`. ReARMed usa `retro_run` y `retro_return`, acumula
  audio por llamada y tiene frameskip HLE global y rutas separadas
  para GLES2N64 y Glide64. Este port usa VI para delimitar la ejecución y
  remuestrea el audio de AI a 48 kHz para el frontend.
- El Android.mk del puente de FZ enlaza EGL y Android. El audio Android
  usa Oboe y selecciona OpenSL ES en una de sus rutas. Los perfiles
  Java bajo `persistent/` y `profile/` consumen, entre otros archivos,
  `profiles/emulation.cfg`. El port usa directamente `mupen64plus.ini`
  y la copia de `GLideN64.custom.ini` incluida en los datos Android.
- `mupen64plus-core.mk` define ramas de Ari64 con `NEW_DYNAREC` para
  ARM, ARM64, x86 y x86-64. Esta compilación Linux emplea el Makefile
  Unix del núcleo de FZ. Queda pendiente medir ARM/ARM64 y comparar
  cada backend de recompilación.

## Compilación y alcance

Desde `app/`, ejecutar `fz-libretro/mupen64FZ-libretro/build.sh`. La biblioteca de Libretro
y sus dependencias se generan juntas en `fz-libretro/mupen64FZ-libretro/build/`. Mantenerlas
en la misma carpeta. La prueba `fz-libretro/mupen64FZ-libretro/smoke.sh` usa EGL/Mesa y un
cartucho de prueba creado dentro del proyecto.

El puente usa RSP HLE con los cuatro renderizadores de la tabla. El selector de perfiles
Android y la recuperación transparente tras pérdida del contexto siguen pendientes.
La compatibilidad con juegos y guardados reales requiere verificación.

El primer acceso Git falló con `Could not resolve host: github.com`.
La descarga con acceso de red recuperó la revisión. El Makefile Unix
mostró su ayuda sin el objetivo explícito `all`. GCC 12 reportó símbolos
`jump_exit` duplicados. La compilación del core avanzó con `all`
y `OPTFLAGS="-O2 -fcommon"`.

La salida de GLideN64 se abre con ámbito local y prioridad a sus propios
símbolos internos. El primer arranque se caía porque las variables de
punteros a la API en el plugin coincidían con los nombres de las funciones
exportadas por el núcleo. GDB no pudo inspeccionar el proceso porque
`ptrace` devolvió `Operation not permitted`. Una traza local ubicó el
fallo en `PluginAPI::PluginStartup`. La prueba con un framebuffer
distinto de cero detectó además que GLideN64 borraba el framebuffer
prestado al cerrar el juego. La adaptación conserva la propiedad de
ese framebuffer en el frontend y obtiene las funciones de OpenGL por
el callback de Libretro.

Los estados se guardan mediante el serializador de FZ al terminar una
interrupción VI. La restauración utiliza el cargador nativo y espera su
resultado. La envoltura Libretro contiene una longitud de cuatro bytes
seguida del estado FZ comprimido. La interoperabilidad con estados
anteriores de Android y la recuperación de partidas reales siguen sin
verificar.

## Verificación

- La compilación nativa generó `build/mupen64plus_fz_libretro.so`,
  junto con GLideN64, RSP HLE, el núcleo nativo y los módulos de entrada
  y audio. Se corrigieron la ruta de salida CMake de GLideN64 y la copia
  de los avisos `LICENSES`, que son archivos en el núcleo y en RSP HLE.
- `smoke.sh` salió con código 0 en Linux x86-64 con Mesa por software.
  En dos cargas y descargas de una ROM casera hubo 28 llamadas de vídeo,
  28 presentaciones, 28 cuadros con el píxel rojo esperado en el
  framebuffer del frontend y 756 muestras estéreo. Ambas cargas
  probaron reinicio, escritura del estado, rechazo de una entrada
  truncada y restauración. El framebuffer del frontend sobrevivió a
  los dos cierres. La prueba no ejercita un mando físico ni una ROM comercial.
- `cargo build --offline` compiló el visor. `rebuild_check` aprobó
  la compilación y la captura del visor de 922 × 769 píxeles.

## Frameskip de presentación

La opción Presentation frameskip repite cero, uno o dos cuadros tras cada
cuadro nuevo si el frontend de Libretro admite cuadros duplicados. Puede
cambiarse durante el juego. GLideN64 sigue dibujando y el núcleo ejecuta
cada VI con audio y entrada activos. Rice tiene su propia opción para
omitir trabajo gráfico.

La prueba envió 14 cuadros nuevos con la opción desactivada y 7 con un salto.
Ambas cargas probaron la restauración de estados y produjeron audio. En
total hubo 28 llamadas de vídeo y 756 muestras estéreo.

## Selección de renderizador en RetroArch

En **Menú rápido → Opciones del núcleo**, cambia **Renderer**. Puedes
guardar las opciones por juego en **Administrar opciones del núcleo**.
Cierra y vuelve a abrir el contenido para aplicar el cambio. GLES2N64 es
el valor inicial. Los tres módulos ligeros ofrecen OpenGL 2.1 de
compatibilidad o GLES 2.0, y GLideN64 sigue usando OpenGL 3.3 Core.

### Auditoría de la negociación gráfica

- Mupen64Plus-ReARMed pasa la creación del contexto a glsm y reinicializa
  el módulo gráfico en `context_reset`. La ruta de escritorio solicita
  un perfil Core con versión explícita cuando la selección del
  renderizador lo requiere. [Código de ReARMed](https://github.com/Renetrox/Mupen64Plus-ReARMed/blob/frameskip-modern/libretro/libretro.c)
- Mupen64Plus-Next usa glsm para pedir un contexto de acuerdo con las
  opciones de compilación de GLideN64. Distingue OpenGL de compatibilidad,
  OpenGL 3.3 Core y varias versiones GLES. glsm recibe las funciones GL
  y el framebuffer de Libretro. [Selección del contexto en glsm](https://github.com/libretro/mupen64plus-libretro-nx/blob/master/libretro-common/glsm/glsm.c#L3116)
- FZ prepara módulos por API y usa `SET_HW_RENDER` para confirmar cuál
  acepta el frontend. En ausencia de una preferencia, prueba primero
  OpenGL de escritorio en x86-64 y GLES en ARM64. Conserva el agrupamiento,
  la caché y las opciones de salto de FZ. En escritorio, Rice usa su
  ruta OpenGL nativa, mientras que GLES2N64 y Glide64mk2 usan sus
  combinadores de FZ con GLSL 1.20 y resuelven las funciones de framebuffer
  con el frontend, incluida la variante EXT para controladores antiguos.

### Auditoría de los módulos originales de FZ

| Opción | Optimizaciones y comportamiento del código FZ | Dependencias y adaptación a Linux |
| --- | --- | --- |
| GLES2N64 | El GLN64 de FZ agrupa triángulos con `__TRIBUFFER_OPT`, reutiliza texturas con `__HASHMAP_OPT` y conserva las variantes de CRC y vectores. Sus combinadores generan shaders GLES. El reloj monotónico en `ticks.c` alimenta `FrameSkipper.cpp`. | GLESv2 y extensión de vídeo Mupen64Plus. Se cargan `gln64.conf` y `gln64rom.conf`. El arranque de OpenGL pasa de `InitiateGFX` a `RomOpen` para esperar el contexto de Libretro. La compilación Linux usa C++ portable, sin los archivos NEON con ensamblador ARMv7 del Android.mk. |
| Glide64mk2 | Traduce Glide a GLES mediante Glitch64. Conserva los búferes de texturas, GlideHQ y el salto automático o manual de `Glide64/FrameSkipper.cpp`. Android añade rutinas NEON de matemáticas y CRC para ARMv7 y ARM64. | GLESv2, SDL2, libpng, zlib y Boost Filesystem/System en la compilación Unix con GlideHQ. Usa `Glide64mk2.ini` de FZ. Glitch64 recupera el framebuffer del frontend al salir de un búfer de texturas. |
| Rice | Usa el combinador GLES, caché de texturas, carga rápida y CRC de texturas, además de perfiles para copias de framebuffer, dibujo a textura y actualización de pantalla. `RSP_Parser.cpp` puede omitir listas completas. | GLESv2, SDL2 y libpng. Lee `RiceVideoLinux.ini` de FZ. El Makefile Unix ahora reconoce aarch64 y selecciona la ruta portable de 64 bits. |
| GLideN64 | Conserva el framebuffer y la profundidad de FZ, las copias a RDRAM, el filtrado de texturas GLideNHQ y los ajustes por juego. Los caminos de sincronización y las copias dependen de la configuración. | CMake, OpenGL/Mesa, FreeType, libpng y zlib. Usa `GLideN64.custom.ini`. Recibe las funciones GL y el framebuffer por la extensión de vídeo del núcleo, con el hilo de vídeo del plugin desactivado. |

### Rice y Linux ARM64

Se compararon `RSP_Parser.cpp` y `FrameBuffer.cpp` de Rice con el
archivo local de ReARMed `frameskip-modern` de revisión
`14b3933bd131f098e124426d7a6bc7593a0e4aab`. Ambos parsers terminan antes de
interpretar una lista de cada dos y emiten las interrupciones DP y SP
para que el juego siga avanzando. La copia de ReARMed usa sus estructuras
globales de Libretro y un contador sin signo que vuelve a cero al
desactivar la opción. El árbol FZ usa los callbacks de la API de plugins
y mantiene sus perfiles Android en el mismo formato. Los dos árboles
tienen un marcador de guardado del backbuffer y seguimiento de direcciones
CI y VI, con distintos accesos a RDRAM y a los registros de vídeo. Se
conservó Rice de FZ. [Código de ReARMed](https://github.com/Renetrox/Mupen64Plus-ReARMed)

**Rice display-list frameskip** activa `Video-Rice/SkipFrame` al
reabrir el contenido y viene desactivado. El salto ocurre por lista
HLE, por lo que un juego que emite varias listas por VI puede perder
partes de la imagen. También se omiten las operaciones de dibujo y las
copias de texturas que esa lista habría ejecutado. El mecanismo es C++
portable y puede ahorrar trabajo de CPU y GPU en Linux ARM64. Falta
medir el tiempo por cuadro y comprobar efectos de framebuffer en
hardware ARM64. El salto de presentación es un ajuste independiente.

Para recompilar se necesitan también las cabeceras de EGL/GLESv2,
SDL2, libpng, zlib y Boost Filesystem/System. La prueba usa EGL de Mesa
y el cartucho de diagnóstico incluido en el árbol de FZ para los tres
módulos GLES.

Al cerrar un juego se vacían también los índices y el estado de carga
de la base de datos de ROM. Así el siguiente `CoreStartup` reconstruye
los índices antes de abrir el cartucho.

La compilación final y `smoke.sh` pasaron en Linux x86-64 con Mesa.
Los cuatro módulos mostraron imagen y restauraron estados tras cargar
contenido dos veces. GLideN64 entregó 21 cuadros rojos y 756 muestras
estéreo. En 36 llamadas de vídeo por carga, Rice mostró 22 cuadros con
color con el salto nativo desactivado y 10 con él activado. GLES2N64 y
Glide64mk2 mostraron 23 en cada carga. La comprobación de Make para
aarch64 seleccionó GLES y la ruta sin ensamblador de Rice. La prueba
en hardware ARM64 queda pendiente. `rebuild_check` aprobó el visor.

## Auditoría de texturas I16 con Killer Instinct Gold

FZ recibía un tamaño de tile `2` (16 bits) y un formato `4` (I). Las
tablas `textureFormatIA` y `textureFormatRGBA` devolvían `FORMAT_NONE`.
Tanto la carga desde TMEM como la de fondos desde RDRAM registraban el
aviso y seguían con parámetros de subida OpenGL fijados a cero en lugar de valores
válidos. El registro anterior de RetroArch con OpenGL 2.1 contiene 340
avisos de esa combinación.

- El manual del RDP enumera I4 e I8 como formatos de intensidad. Para el
  caso I16 sin TLUT, el muestreo de Angrylion Plus produce RGBA
  `(byte alto, byte bajo, byte alto, byte bajo)`. La versión antigua
  anotada de Angrylion usaba el bit 0 para el alfa. Esta corrección sigue
  la implementación actual, que coincide con el conversor RGBA8888 de
  GLideN64 incluido en FZ.
  [Manual RDP](https://jrra.zone/n64/doc/pro-man/pro13/13-04.htm) ·
  [Angrylion Plus, fetch_texel](https://github.com/ata4/angrylion-rdp-plus/blob/master/src/core/n64video/rdp/tmem.c#L367) ·
  [Angrylion anotado](https://emudev.org/2021/09/21/Angrylion_RDP_Comments#texture-fetching)
- GLES2N64 de ReARMed (`5007d9f0`, `gles2n64/src/Textures.c`) usa
  `GetNone` para I16 en sus cuatro tablas de TLUT. Rice
  (`ConvertImage.cpp`) dirige I16 a `ConvertIA16`, que replica el
  byte alto en los tres canales de color. GLideN64 (`Textures.cpp`)
  distingue I16 directo de la ruta de paleta y también ofrece salida
  compacta RGBA4444 para su modalidad de menor precisión.
- Las fichas de Rice activan `ForceScreenClear` para CRC estadounidenses
  `4CCA08F9-27434636` y `BAE28F9E-7007278B`. Su ficha PAL
  `3E269B97-040047F8`, usada en esta prueba, no añade opciones.
  Glide64mk2 fija filtrado y desactiva niebla y borrado de búfer.
  Los perfiles distribuidos de GLES2N64 y GLideN64 no contienen una
  entrada para el título o esos CRC. El problema se resuelve por formato
  de tile.
- El parche instala el conversor en ambas tablas y comparte la resolución
  previa al acceso a la caché entre las cargas normales y de fondo. TMEM
  conserva la selección de texel de las filas impares. El fondo
  usa las filas reordenadas por `UnswapCopy`. La subida usa RGBA8 mediante
  `GL_RGBA` y `GL_UNSIGNED_BYTE`, disponibles en OpenGL 2.1 y GLES 2.0.
  Se conservan CRC rápido, búsqueda por hash y las rutas de conversión
  existentes. Cuando la combinación carece de conversor, incluido I16
  con TLUT, se registra el estado de la paleta y se enlaza la textura
  vacía existente sin reservar una entrada ni intentar la subida.

### Prueba de regresión en el equipo de destino

En RetroArch con Intel GM45, seleccionar el controlador `gl`, el núcleo
FZ recompilado y el renderizador GLES2N64. Con la misma revisión de la
ROM, capturar un registro detallado desde el arranque hasta completar
un combate. Revisar la introducción, la selección de luchador, las
transparencias y los fondos durante el combate. Comparar las mismas
escenas con GLideN64 y comprobar si aparece `size=2 format=4` con
`LUT=0` o con paleta activa. Repetir la secuencia en ARM64 con GLES.

En el host x86-64, `build.sh` y `smoke.sh` terminaron correctamente.
`rebuild_check` aprobó la compilación y la captura de la aplicación.
Con Mesa llvmpipe, la ROM PAL produjo imagen en dos arranques de 1.000
cuadros bajo OpenGL 2.1 y en otros dos bajo GLES 2.0 sin avisos I16.
Estas ejecuciones usaron el frontend de diagnóstico por EGL. Una prueba
del conversor con bytes conocidos verificó los cuatro canales y la
selección de texel en filas impares. La comparación visual en RetroArch sobre GM45 y en hardware ARM64 queda
pendiente.
La traza local con pulsaciones de mando no alcanzó una carga I16 durante
el tramo observado. La ausencia del aviso en ese tramo verifica el
arranque y la salida de vídeo. La escena que produjo los avisos del
registro original sigue siendo el caso de regresión en GM45.
