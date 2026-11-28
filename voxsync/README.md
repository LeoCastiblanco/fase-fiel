# Pimp My Background · Alineador de voces

Plugin (VST3 y AU) que **alinea automáticamente una voz doblada con una voz guía**: corrige cuándo empieza y termina cada sílaba de tu doble para que caiga junto a la guía, sin cambiarle el tono.

![Interfaz](docs/interfaz.png)

## Cómo funciona en Ableton (sin ARA)

Ableton todavía no tiene ARA, así que el plugin no puede "ver" los clips. Por eso trabaja **por captura**, igual que los alineadores profesionales cuando no hay ARA:

1. **Graba**: mientras suena la canción, el plugin graba al mismo tiempo la voz guía (que le llega por *Sidechain*) y tu doble (la pista donde está puesto).
2. **Analiza**: compara las dos voces cada 5 milisegundos (energía en 28 bandas de frecuencia y dónde empieza cada sílaba) y encuentra qué momento del doble corresponde a cada momento de la guía.
3. **Alinea**: estira o comprime el doble en esos puntos sin cambiar el tono, aprovechando sobre todo los silencios entre palabras para que la voz suene natural.
4. **Reproduce**: desde ese momento, cuando le das PLAY, la pista suena con el doble alineado, sincronizado con la canción.

## Paso a paso en Ableton Live

1. Pon **Pimp My Background** en la pista de la **voz doblada** (la que quieres corregir).
2. En el plugin, abre la sección **Sidechain** (el triángulo/flecha en la barra del dispositivo) y en **Audio From** elige la pista de la **voz guía**.
   - El medidor **GUÍA** se mueve cuando llega la guía y el medidor **TU VOZ** cuando llega el doble.
3. Pulsa **CAPTURAR** (el LED rojo parpadea).
4. Pon el cursor al inicio de la sección y dale **PLAY**. Deja que suene toda la parte que quieres alinear.
5. Dale **STOP**. La pantalla muestra **ALINEANDO...** unos segundos.
6. Dale **PLAY** otra vez: ya escuchas el doble alineado.

En la pantalla, arriba ves la **guía en azul** con la **voz alineada en celeste brillante** encima (deben coincidir) y abajo tu **voz original en violeta**.

### Para dejarla como audio

- **Arrastra** el recuadro **ARRASTRA LA VOZ** a una pista de audio nueva y suéltalo en el **compás 1**: es un WAV con la voz ya alineada, en su sitio. (Si haces clic en el recuadro, te muestra el archivo en Finder.)
- O usa **Freeze → Flatten** en la pista.

Los archivos quedan en la carpeta **Música → Pimp My Background**.

## Controles

| Control | Para qué sirve |
| --- | --- |
| **CAPTURAR / DETENER** | Prepara la grabación (empieza al darle PLAY). DETENER termina y alinea sin esperar al STOP. |
| **ALINEAR** | Vuelve a analizar lo ya capturado. |
| **BORRAR** | Borra la captura: la pista vuelve a sonar normal. |
| **FUERZA** | Cuánto se acerca el doble a la guía. 100 %: igualito. 70-90 %: más natural. 0 %: sin cambios. |
| **FLEXIBILIDAD** | Alto: sigue cada detalle (sílabas, consonantes). Bajo: solo mueve palabras enteras. 60 % es un buen punto de partida. |
| **ESCUCHAR ALINEADA** | Apágalo para comparar con tu voz original. |
| **VOLUMEN** | Volumen final. |

FUERZA y FLEXIBILIDAD se aplican al momento (vuelve a calcular en segundo plano), no hace falta capturar de nuevo.

**Consejos**
- Alinea voces **secas** (sin reverb ni delay); los efectos ponlos después.
- Puede capturar hasta **6 minutos** de una vez. Una palabra se puede mover hasta 0,75 segundos.
- La alineación se guarda con tu proyecto: al abrirlo de nuevo, el plugin la recupera solo.

## Descargar e instalar (Mac)

Descarga directa (siempre la última versión):
**https://github.com/LeoCastiblanco/fase-fiel/releases/download/background-descarga/PimpMyBackground-macOS.zip**

1. Abre el zip.
2. Copia `Pimp My Background.vst3` a `/Library/Audio/Plug-Ins/VST3/` (y si quieres `Pimp My Background.component` a `/Library/Audio/Plug-Ins/Components/`).
3. Abre la **Terminal** y pega esto (te pide tu contraseña de la Mac; al escribirla no se ve nada, es normal):
   ```
   sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Pimp My Background.vst3" "/Library/Audio/Plug-Ins/Components/Pimp My Background.component"
   ```
4. En Ableton: **Settings → Plug-Ins → Rescan**. Aparece en **Plug-Ins → LEO → Pimp My Background**.

**Windows:** copia `Pimp My Background.vst3` a `C:\Program Files\Common Files\VST3\`.

## Compilar (opcional)

```
cd voxsync
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El programa de pruebas (`VoxSyncTests`) crea voces sintéticas con sílabas adelantadas, atrasadas, más largas y más cortas, las alinea y comprueba que cada sílaba caiga sobre la guía (hoy: unos 3 ms de error promedio), que el tono no cambie y que el plugin capture y reproduzca bien en un host simulado.

## Licencia

Construido con [JUCE](https://juce.com). Para uso personal no hay problema. Si algún día lo vendes, revisa las condiciones de licencia de JUCE.
