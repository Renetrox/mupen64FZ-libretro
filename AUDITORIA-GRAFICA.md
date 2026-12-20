# Auditoría gráfica experimental de FZ

El primer caso usa Killer Instinct Gold PAL, identificado en la base
de FZ por el MD5 `C93D92F10A1A97D2BA87386BE7D178FD`. Usar la misma
revisión, el mismo recorrido y el mismo VI al comparar. Un VI es una
interrupción de vídeo emulada. Dos VI consecutivos pueden mostrar la
misma imagen aunque el salto de cuadros esté desactivado.

Desde este directorio, después de `./build.sh`, ejecutar:

```sh
./graphics-audit.sh /ruta/Killer-Instinct-Gold.z64 /ruta/auditoria-nueva
# Para incluir Mupen64Plus-ReARMed como referencia de software:
FZ_AUDIT_REFERENCE=/ruta/mupen64plus_rearmed_libretro.so \
    ./graphics-audit.sh /ruta/Killer-Instinct-Gold.z64 /ruta/otra-auditoria
```

La prueba emplea Mesa por software, directorios de guardado independientes,
mando neutro y 1.000 llamadas por caso. Guarda una imagen PPM cada 100
llamadas, el registro del núcleo, la huella de la ROM y, cuando está
disponible, la configuración del núcleo. El tercer argumento permite
cambiar la duración. Los PPM son imágenes para inspeccionar localmente.
En cada caso de FZ se aplica la plantilla de fábrica por el administrador
de perfiles, con `fz_frameskip=0`, `fz_glide_skip=0`, `fz_gln_skip=0`
y `fz_rice_skip_frame=disabled`. GLideN64 solo ofrece OpenGL de escritorio
en esta compilación del port. El modo de referencia pide Angrylion y CXD4
en otro proceso y conserva su propia resolución.

## Perfil efectivo y configuración

| Plantillas | Diferencias de fábrica | Variables que quedan al desactivar saltos |
| --- | --- | --- |
| Gln64, Glide64 y Rice | Fast habilita saltos en el plugin correspondiente | Misma configuración dentro de cada pareja |
| GlideN64 | Fast fija resolución nativa, desactiva la iluminación y la escritura de profundidad de fragmentos, y usa anisotropía 0 | Accurate usa resolución configurable, iluminación, escritura de profundidad y anisotropía 8. Ambos perfiles llevan la emulación de framebuffer desactivada. |

El `emulation.cfg` de Android alimenta las plantillas del port. En
Android, `NativeConfigFiles.java` escribe `mupen64plus.cfg` y la
configuración de GLES2N64 a partir del perfil por juego, las preferencias
globales y las capacidades del dispositivo. Por ejemplo, fija
`Mipmapping=0` en Rice, toma el desplazamiento de polígonos de las
preferencias globales, y puede sustituir la copia de color de GLideN64
según las capacidades GLES. Con netplay modifica copias de color y
profundidad. Rutas de texturas, fuentes y caché también dependen de la
instalación Android.

En Libretro, `profiles.c` resuelve plantilla y opciones del frontend.
`core.c` escribe los parámetros en la API de configuración tras iniciar
el plugin, fija 640×480 y desactiva el hilo de vídeo de GLideN64. GLES2N64
carga `gln64.conf`, aplica los valores por callback y después carga
`gln64rom.conf`. Los parámetros del archivo exportado corresponden
a la API del núcleo. Los valores privados que un plugin cargue
posteriormente de su base por ROM pueden diferir.

Para PAL, `mupen64plus.ini` selecciona EEPROM de 4 KB y admite Mempak.
Rice tiene una ficha PAL sin opciones de vídeo adicionales y dos fichas
estadounidenses con `ForceScreenClear`. Glide64mk2 sobreescribe el
filtrado, la niebla y el borrado de búfer por nombre de cabecera
(`filtering=1`, `fog=0`, `buff_clear=0`). GLES2N64 y GLideN64
carecen de una ficha gráfica específica de Killer Instinct Gold en los
archivos distribuidos.

## Atribución a partir del código

| Área | Evidencia y criterio de comparación |
| --- | --- |
| Conversión de texturas | El GLES2N64 original dejaba I16 sin conversor y podía alcanzar la subida con formato inválido. Aparece en las tablas del original, por lo que se atribuye al código heredado. El parche general I16 que ya llevaba el port cubre la ruta sin TLUT tanto en GLES como en escritorio. ReARMed también carece de ese conversor en GLES2N64, mientras su Rice trata I16 como IA16. |
| Combinadores y shaders | El port de GLES2N64 y el de Glide64mk2 ejecutan los combinadores GLES de FZ con GLSL 1.20 y sustituyen los calificadores de precisión. Rice de escritorio activa su combinador OpenGL nativo, que es un camino distinto del combinador GLES de Android. Una divergencia GL/GLES señala una diferencia de ruta, driver o precisión. Se necesita aislar el estado o shader para atribuir el defecto. |
| Framebuffer y profundidad | El port reemplaza el framebuffer cero del plugin por el del frontend y carga las variantes GL/EXT disponibles. Glide64mk2 usa `gl_FragDepth` en escritorio y requiere `GL_EXT_frag_depth` en GLES 2 para su shader de copia de profundidad. GLideN64 tiene además un cambio en la liberación del framebuffer prestado por el frontend. Separar las copias a RDRAM, el adjunto de profundidad y la presentación al confirmar un defecto. |
| Transparencia, niebla y mezcla | GLES2N64 pasa la niebla y la prueba de alfa a sus combinadores, y usa el estado GL para mezcla y profundidad. Glide64mk2 combina Glide mediante shaders y aplica la excepción de niebla de la base original. En Rice, la ruta GL puede seleccionar capacidades distintas de combinación y mezcla; contrastar el resultado con GLES en la misma escena antes de atribuirlo. Para GLideN64 las plantillas cambian iluminación y escritura de profundidad, pero ambas conservan la mezcla no heredada. |

La variante GLES de Linux conserva adaptaciones comunes de Libretro,
así que permite aislar diferencias de API con un mismo frontend. La
atribución de fallos compartidos necesita repetir la escena en FZ Android
con la configuración generada en el dispositivo. Para niebla, mezcla,
oclusión y transparencias del combate, repetir introducción, selección y
combate en Android, Libretro y la referencia usando la misma secuencia de
mando. El recorrido automático de esta primera prueba cubre el arranque
y el modo demostración.

## Resultados iniciales en Mesa llvmpipe

Comparación de cuatro capturas en VI 100, 200, 300 y 400. Los conteos
indican imágenes idénticas byte a byte. Las discrepancias entre dos
ejecuciones con la misma configuración efectiva delimitan cuánto puede
atribuirse a un cambio de API.

| Renderizador | Fast vs. Accurate en GL | Fast vs. Accurate en GLES | GL vs. GLES en Fast |
| --- | ---: | ---: | ---: |
| Glide64mk2 | 4/4 | 4/4 | 4/4 |
| GLES2N64 | 3/4 | 3/4 | 3/4 |
| Rice | 2/4 | 2/4 | 2/4 |
| GLideN64 | 4/4, las cuatro negras | — | — |

Las exportaciones de GLideN64 confirman las diferencias esperadas en
resolución nativa, iluminación y profundidad, y `EnableFBEmulation=False`
en ambas plantillas. ReARMed entregó imagen con Angrylion en las mismas
fases de arranque. Su salida de software tiene distinta resolución y
la comparación usa las escenas de referencia, con sus propios tiempos
de presentación. Las diferencias entre repeticiones de Rice y GLES2N64
impiden atribuir las discrepancias GL/GLES solo con estas capturas.

El control de GLideN64 repite Accurate cambiando solo
`EnableFBEmulation=True`. Recuperó imagen en los cuatro VI muestreados en el mismo
contexto OpenGL. Esto localiza la pantalla negra en la ruta que se usa
al desactivar la emulación de framebuffer con esas plantillas. Aún falta
reproducir con la misma opción en el APK y comparar la ruta de presentación
para distinguir una limitación de FZ de una regresión del port.
