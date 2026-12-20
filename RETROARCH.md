# Probar Mupen64Plus FZ en RetroArch para Linux x86-64

El núcleo compilado está en:

```text
/home/Reneto/Documentos/Craft Anything/uptodown-org-mupen64plusae-v3-fzurita/app/fz-libretro/mupen64FZ-libretro/build/mupen64plus_fz_libretro.so
```

Conserva juntas las bibliotecas y los archivos de datos de `build/`. El
comando carga FZ directamente desde esa carpeta. Mupen64Plus-ReARMed sigue
disponible por separado en su ubicación habitual.

Sustituye `/ruta/a/Killer Instinct Gold.z64` por la ruta absoluta de tu ROM. Se admiten
`.z64`, `.n64` y `.v64`. El registro aparece en la terminal y se guarda
también como `mupen64plus-fz.log` en la carpeta desde donde ejecutes el comando.

```sh
retroarch --verbose -L "/home/Reneto/Documentos/Craft Anything/uptodown-org-mupen64plusae-v3-fzurita/app/fz-libretro/mupen64FZ-libretro/build/mupen64plus_fz_libretro.so" "/ruta/a/Killer Instinct Gold.z64" 2>&1 | tee mupen64plus-fz.log
```

Para que RetroArch muestre los metadatos de FZ, copia
`build/mupen64plus_fz_libretro.info` a la carpeta que indica **Ajustes →
Directorios → Información de núcleos** y reinicia RetroArch. La carga con
`-L` funciona sin copiar el archivo. [Documentación de RetroArch sobre la línea de comandos](https://docs.libretro.com/guides/cli-intro/) y [archivos de información de núcleos](https://docs.libretro.com/guides/download-cores/).

## Renderizador y salto de cuadros

Con el juego abierto, entra en **Menú rápido → Opciones del núcleo → Emulation and input → Renderer**, elige el renderizador, cierra el contenido y vuelve a
abrirlo. **GLES2N64** es el valor inicial. **GLES2N64**, **Glide64mk2**
y **Rice** negocian con Libretro un contexto OpenGL 2.1 de compatibilidad
o un contexto OpenGL ES 2.0. En RetroArch con OpenGL de escritorio,
selecciona **gl** en **Ajustes → Controladores → Vídeo** para las tres
opciones ligeras. GLideN64 sigue disponible y usa OpenGL 3.3 Core.

En Intel antiguas, la ruta de escritorio requiere GLSL 1.20 y soporte
para framebuffer por `GL_ARB_framebuffer_object` o
`GL_EXT_framebuffer_object`. Las opciones guardadas por juego conservan
el renderizador elegido. Si Killer Instinct Gold tenía GLideN64 guardado,
cambia esa opción a uno de los renderizadores ligeros antes de repetir
la prueba. El registro de FZ identifica el módulo que cargó.

- **Presentation frameskip** ofrece **0** (desactivado), **1** o **2**
  cuadros de presentación repetidos tras cada cuadro nuevo. Se puede cambiar
  durante el juego y requiere que RetroArch admita cuadros duplicados. El
  núcleo sigue ejecutando cada interrupción de vídeo con audio y entrada.
- **Rice → Skip alternate display lists** ofrece **disabled**
  (predeterminado) y **enabled**. Con Rice activo, omite una de cada dos
  listas de dibujo. Cierra y vuelve a abrir el juego para aplicar el cambio.

## Dependencias verificadas

`file` identificó el núcleo como una biblioteca ELF de 64 bits para x86-64.
`ldd` resolvió todas las dependencias del núcleo, de
`libmupen64plus-fz.so.2` y de los módulos auxiliares en este equipo.
El núcleo carga `libmupen64plus-fz.so.2` desde su propia carpeta. Para
repetir la comprobación en el equipo de prueba:

```sh
cd "/home/Reneto/Documentos/Craft Anything/uptodown-org-mupen64plusae-v3-fzurita/app/fz-libretro/mupen64FZ-libretro/build"
ldd ./mupen64plus_fz_libretro.so ./libmupen64plus-fz.so.2 ./fz-*.so
```

La prueba automatizada usa una ROM de diagnóstico y Mesa por software.
Killer Instinct Gold, ARM64 y la comprobación en una GPU Intel física
requieren el equipo de destino.

## Administrar perfiles

En **Menú rápido → Opciones del núcleo → Profiles**, elige **Emulation
profile**. Hay diez plantillas de FZ para los cuatro renderizadores del
núcleo y 32 ranuras compartidas entre juegos. **From profile** en una
opción individual toma el valor de la plantilla o ranura seleccionada.
Un valor concreto prevalece sobre el perfil. Cambia **Presentation
frameskip** durante el juego. Para las demás opciones, cierra y vuelve a
abrir el contenido.

- **Apply selected profile** copia todos los parámetros de la selección a
  las opciones visibles, incluidos los parámetros de cada renderizador y
  las opciones de CPU y entrada. Elige la acción y reanuda el juego para
  ejecutarla una vez. Los cambios manuales posteriores quedan guardados
  en el ámbito activo de RetroArch.
- **Save current options to slot** guarda la selección con todas las
  modificaciones visibles. **Duplicate selected profile to slot** copia
  la plantilla o el perfil guardado tal como está. Ambos usan la ranura
  indicada en **Destination profile slot**. **Delete profile in slot**
  elimina esa ranura.
- **Restore core defaults** restablece la selección y sus parámetros en
  el ámbito activo. Para recuperar una plantilla de FZ, selecciónala y
  usa **Apply selected profile**. Las plantillas siempre están disponibles.
- Si el frontend no admite `RETRO_ENVIRONMENT_SET_VARIABLE`, usa
  **Administrar opciones del núcleo → Restablecer opciones** en RetroArch
  y luego selecciona el perfil para que todas las opciones partan de
  **From profile**. Para repetir una acción sin sincronización, vuelve a
  **None**, reanuda y elige la acción otra vez. Las acciones guardadas
  accidentalmente en un `.opt` no se ejecutan al abrir contenido.

El editor independiente permite crear perfiles desde los valores iniciales,
editar sus parámetros sin abrir un juego, recuperar una plantilla, duplicar
en otra ranura y cambiar el nombre. Requiere Python 3 con Tkinter. Ejecuta
`python3 build/manage-profiles.py` desde la carpeta del núcleo y elige el
directorio que RetroArch muestra en **Ajustes → Directorios → Sistema/BIOS**.
En el editor, carga una plantilla o **Valores de fábrica**, cambia las
opciones, escribe un nombre y guarda en la ranura elegida. Para renombrar,
carga la ranura, cambia el nombre y guarda en la misma ranura. El nombre
se usa en el editor y en el registro del núcleo. RetroArch presenta los
identificadores estables `slot-01` a `slot-32`.

Los perfiles personalizados son archivos de texto `.fzp` en
`mupen64plus-fz-profiles` dentro del directorio Sistema/BIOS. Si el
frontend no proporciona ese directorio, se usa el de guardados.
Copia la carpeta entre x86-64 y ARM64 manteniendo los nombres de archivo.
Si también quieres conservar qué perfiles y ajustes se aplicaban a cada
juego, copia las opciones de RetroArch correspondientes. Las plantillas
`Software-Renderer` y `Parallel` requieren Angrylion, ParaLLEl y un RSP
alternativo que este núcleo no incluye.

### Prioridad y persistencia

1. RetroArch elige el archivo de opciones activo. La prioridad es juego,
   directorio del contenido y opciones del núcleo o archivo global. En
   **Administrar opciones del núcleo** puedes guardar el ámbito deseado.
   Activa la carga automática de las opciones específicas del contenido.
   Cada `.opt` es una configuración completa que sustituye al ámbito
   inferior. [Guía de opciones y archivos de RetroArch](https://docs.libretro.com/guides/overrides/#options-opt-shader-presets-cgpglslpslangp)
2. Para cada parámetro, un valor concreto de ese archivo prevalece sobre
   **From profile**. Este último usa la plantilla o ranura elegida. Una
   ranura ausente o ilegible usa los valores iniciales como base y conserva
   cualquier opción concreta del archivo activo.
3. **Plugin default** deja el parámetro a cargo de Mupen64Plus o del plugin.
   Las bases originales por ROM siguen activas. El núcleo, GLES2N64,
   GLideN64 y Rice pueden aplicar ajustes específicos de la ROM. En
   Glide64mk2, los controles avanzados usan la base de compatibilidad si
   se dejan en **Plugin default**, y un valor explícito usa el mecanismo de
   sustitución del plugin. La geometría y el contexto de vídeo se negocian
   con el frontend.

Para verificar la persistencia, guarda un perfil personalizado en una
ranura, selecciónala en un juego y guarda las opciones para ese juego.
Cambia un parámetro individual, vuelve a guardar y cierra el contenido.
Al abrirlo de nuevo, comprueba la ranura y el ajuste manual en el menú.
Repite con el ámbito de directorio y con las opciones del núcleo.
`smoke.sh` también ejercita el guardado, la duplicación, la recuperación,
el borrado y los cambios manuales con y sin sincronización.

La prueba de persistencia con RetroArch 1.19.1 en x86-64 recuperó la misma
ranura al volver a abrir la ROM con opciones de núcleo, directorio y
juego. Cada ámbito respetó su valor de renderizador y el archivo del juego
restableció una acción pendiente a `idle` sin ejecutarla. Se usó una
compilación temporal sin contexto GL compartido porque el controlador
SDL fuera de pantalla de ese frontend falla al inicializarlo.
`smoke.sh` se ejecuta contra la compilación distribuida. El formato de los
perfiles es independiente de la arquitectura y la ejecución en ARM64
queda pendiente de probar en un equipo de destino.

## Auditoría gráfica experimental

El [procedimiento y los resultados iniciales](AUDITORIA-GRAFICA.md)
incluyen las capturas con Fast y Accurate, los ajustes por ROM y la
referencia opcional de Mupen64Plus-ReARMed.
