# Probar Mupen64Plus FZ en RetroArch para Linux x86-64

El núcleo compilado está en:

```text
/home/Reneto/Documentos/Craft Anything/uptodown-org-mupen64plusae-v3-fzurita/app/fz-libretro/build/mupen64plus_fz_libretro.so
```

Conserva juntas las bibliotecas y los archivos de datos de `build/`. El
comando carga FZ directamente desde esa carpeta. Mupen64Plus-ReARMed sigue
disponible por separado en su ubicación habitual.

Sustituye `/ruta/a/Killer Instinct Gold.z64` por la ruta absoluta de tu ROM. Se admiten
`.z64`, `.n64` y `.v64`. El registro aparece en la terminal y se guarda
también como `mupen64plus-fz.log` en la carpeta desde donde ejecutes el comando.

```sh
retroarch --verbose -L "/home/Reneto/Documentos/Craft Anything/uptodown-org-mupen64plusae-v3-fzurita/app/fz-libretro/build/mupen64plus_fz_libretro.so" "/ruta/a/Killer Instinct Gold.z64" 2>&1 | tee mupen64plus-fz.log
```

Para que RetroArch muestre los metadatos de FZ, copia
`build/mupen64plus_fz_libretro.info` a la carpeta que indica **Ajustes →
Directorios → Información de núcleos** y reinicia RetroArch. La carga con
`-L` funciona sin copiar el archivo. [Documentación de RetroArch sobre la línea de comandos](https://docs.libretro.com/guides/cli-intro/) y [archivos de información de núcleos](https://docs.libretro.com/guides/download-cores/).

## Renderizador y salto de cuadros

Con el juego abierto, entra en **Menú rápido → Opciones del núcleo → Renderer
(restart content)**, elige el renderizador, cierra el contenido y vuelve a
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
- **GLES2N64 / Glide64mk2 native frameskip (restart content)** ofrece **0**, **1** o **2**. El valor 0 fuerza el salto nativo desactivado incluso si un perfil anterior lo activaba; 1 y 2 solicitan el salto manual original de FZ. No es equivalente al salto de presentación. Reinicia el contenido. Los efectos visuales y el ahorro real requieren pruebas con juegos.
- **Rice display-list frameskip (restart content)** ofrece **disabled**
  (predeterminado) y **enabled**. Con Rice activo, omite una de cada dos
  listas de dibujo. Cierra y vuelve a abrir el juego para aplicar el cambio.

## Dependencias verificadas

`file` identificó el núcleo como una biblioteca ELF de 64 bits para x86-64.
`ldd` resolvió todas las dependencias del núcleo, de
`libmupen64plus-fz.so.2` y de los módulos auxiliares en este equipo.
El núcleo carga `libmupen64plus-fz.so.2` desde su propia carpeta. Para
repetir la comprobación en el equipo de prueba:

```sh
cd "/home/Reneto/Documentos/Craft Anything/uptodown-org-mupen64plusae-v3-fzurita/app/fz-libretro/build"
ldd ./mupen64plus_fz_libretro.so ./libmupen64plus-fz.so.2 ./fz-*.so
```

La prueba automatizada usa una ROM de diagnóstico y Mesa por software.
Killer Instinct Gold, ARM64 y la comprobación en una GPU Intel física
requieren el equipo de destino.

## Rama de auditoría

Si se pierde el contexto gráfico durante la ejecución, recarga el contenido. Esta rama registra el problema y descarta los punteros GL antiguos, pero aún no restaura automáticamente el estado gráfico. No se ha validado esta rama en hardware real.
