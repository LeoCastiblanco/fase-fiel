# LACH Background · Alineador de voces

(Antes se llamaba *Pimp My Background*. Tus proyectos guardados lo siguen encontrando.)

Plugin (VST3 y AU) que **alinea automáticamente una voz doblada con una voz guía**: corrige cuándo empieza y termina cada sílaba de tu doble para que caiga junto a la guía, sin cambiarle el tono.

![Interfaz](docs/interfaz.png)

## Cómo funciona en Ableton (sin ARA y sin Sidechain)

Ableton todavía no tiene ARA, así que el plugin no puede "ver" los clips. Por eso trabaja **por captura**: mientras suena la canción, graba las voces y después las alinea.

Para no tener que configurar Sidechain, el plugin tiene dos modos (**ROL DE ESTA PISTA**, arriba en la interfaz):

- **GUÍA**: se pone en la voz principal. Graba la guía cada vez que le das PLAY y la deja sonar igual, sin tocarla.
- **DOBLE**: se pone en cada doble. Al alinear, toma la guía directamente de la copia en modo GUÍA.

Las copias de un plugin funcionan dentro del mismo Ableton, así que se pueden pasar el audio entre ellas sin cables ni ruteo. (Si igual quieres usar Sidechain, también funciona.)

Después de capturar, el plugin:
1. **Compara** las dos voces cada 5 milisegundos (energía en 28 bandas de frecuencia y dónde empieza cada sílaba).
2. **Encuentra** qué momento del doble corresponde a cada momento de la guía.
3. **Estira o comprime** el doble sin cambiar el tono, aprovechando sobre todo los silencios entre palabras.
4. **Reproduce** el doble alineado cada vez que le das PLAY, pegado a la canción.

## Más rápido: arrastra el audio en vez de capturar

Si no quieres darle PLAY a toda la canción:
1. En Ableton consolida cada voz (selecciona el clip y **Cmd+J**).
2. Arrastra el audio consolidado de la **guía** encima del plugin en modo **GUÍA**, y el de cada **doble** encima de su plugin en modo **DOBLE** (o usa el botón **CARGAR**).
3. Dale **PLAY en cualquier parte de la canción** unos segundos. Cada plugin escucha su pista, encuentra solo dónde va su clip (al sample exacto) y el doble se alinea enseguida.

CAPTURAR sigue funcionando igual. Si mueves el clip en la canción, vuelve a arrastrarlo.

## Paso a paso en Ableton Live

1. En la pista de la **voz guía** pon **LACH Background** y elige **GUÍA**.
2. En cada pista de **doble** pon **LACH Background** (queda en **DOBLE**) y pulsa **CAPTURAR** en cada una.
3. Pon el cursor al inicio de la canción y dale **PLAY**. Puede ser **la canción completa** (hasta 10 minutos).
4. Al final dale **STOP**. Cada doble muestra **ALINEANDO...** unos segundos (una canción de 4 minutos tarda unos 2 segundos en las pruebas).
5. Dale **PLAY** otra vez: todos los dobles suenan alineados.

**La pantalla del doble:**
- **Arriba:** la **guía** (azul) contra **lo que estás escuchando**. Con **ESCUCHAR ALINEADA** encendido ves la voz alineada en **celeste**, encima de la guía. Si lo apagas, ves tu voz original en **rosa** y se nota qué palabras entran antes o después.
- **Barra de sincronía** (debajo): **celeste** donde la voz y la guía arrancan y terminan juntas, **roja** donde no coinciden.
- **Abajo:** tu voz original con el contorno de la guía.
- **Zoom:** rueda del mouse o pellizca el trackpad (también los botones **−**, **+** y **TODO**). Arrastra para moverte. Doble clic: acerca / vuelve a ver todo. Si estás con zoom y le das PLAY, la pantalla sigue la canción.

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

**Medidor de salida** (arriba a la derecha): verde normal, amarillo cuando va caliente y rojo cerca de 0 dB. La luz **CLIP** se prende 2 segundos si la salida se pasa de 0 dB (clic para apagarla).

**Compases:** abajo de la pantalla se ven los compases de Ableton (con zoom, compás.tiempo); a la izquierda siempre está el número del compás que estás viendo, y arriba el contador **COMPÁS 12 · 3** muestra dónde va Ableton.

**TODAS LAS PISTAS:** el botón PISTAS (panel CAPTURA) muestra todas las pistas de la canción que tienen LACH Background, una debajo de otra, con su onda sobre los compases de Ableton (en los dobles, la línea azul es la guía). **CAPTURAR TODAS** prepara todos los dobles a la vez: PLAY a la canción, STOP al final, y se alinean todos solos. **ALINEAR TODAS** vuelve a alinear los que ya tienen captura. Si Ableton no le pasa el nombre de la pista al plugin, sale como PISTA 1, PISTA 2...

**Respiraciones:** el plugin ya no confunde las respiraciones de la guía con el canto (antes los coros quedaban antes de tiempo), y en los silencios el doble puede esperar lo que haga falta.

**Notas largas y respiraciones del doble (prueba real de LEO, 16-dic):** si el doble sostiene la última nota de la frase más que la guía, la nota se toca entera a su velocidad (antes se recortaba). La respiración del doble conserva su largo y queda pegada justo antes de la palabra que sigue. Ningún doble se mueve más de 120 ms (la búsqueda mira ±250 ms, antes ±750 ms, que permitía confundir sílabas).

**Estirado:** el doble queda fijo al inicio y al final de cada sílaba y entre medio va a una velocidad pareja, como los marcadores de warp de Ableton. **VOZ** (por defecto): consonantes más exactas. **SUAVE**: estirado espectral tipo Complex Pro (librería Signalsmith Stretch, licencia MIT, en ThirdParty/).

**Shift + rueda** mueve la vista hacia los lados; **rueda (o Cmd + rueda)**: hacia adelante aleja, hacia atrás acerca, como en LACH Level.

**Deshacer / rehacer** (flechas arriba, junto al nombre, o Cmd+Z / Cmd+Shift+Z): vuelve atrás los cambios de FUERZA, FLEXIBILIDAD, VOLUMEN, ESCUCHAR ALINEADA, el rol y también BORRAR (la voz alineada vuelve).

**Tamaño de la ventana:** arrastra la esquina de abajo a la derecha para hacerla más grande o más pequeña (de 50 % a 200 %). Mantiene la forma, no gasta CPU extra y cada copia del plugin recuerda su tamaño.

FUERZA y FLEXIBILIDAD se aplican al momento (vuelve a calcular en segundo plano), no hace falta capturar de nuevo.

**Consejos**
- Alinea voces **secas** (sin reverb ni delay); los efectos ponlos después.
- Puede capturar hasta **10 minutos** de una vez (una canción completa). Una palabra se puede mover hasta 0,75 segundos.
- La alineación se guarda con tu proyecto: al abrirlo de nuevo, el plugin la recupera solo.

## Descargar e instalar (Mac)

Descarga directa (siempre la última versión):
**https://github.com/LeoCastiblanco/fase-fiel/releases/download/background-descarga/LACHBackground-macOS.zip**

1. Abre el zip.
2. Copia `LACH Background.vst3` a `/Library/Audio/Plug-Ins/VST3/` (y si quieres `LACH Background.component` a `/Library/Audio/Plug-Ins/Components/`).
3. Abre la **Terminal** y pega esto (te pide tu contraseña de la Mac; al escribirla no se ve nada, es normal):
   ```
   sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Background.vst3" "/Library/Audio/Plug-Ins/Components/LACH Background.component"
   ```
4. En Ableton: **Settings → Plug-Ins → Rescan**. Aparece en **Plug-Ins → LEO → LACH Background**.

**Windows:** copia `LACH Background.vst3` a `C:\Program Files\Common Files\VST3\`.

## Compilar (opcional)

```
cd voxsync
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El programa de pruebas (`VoxSyncTests`) crea voces sintéticas con sílabas adelantadas, atrasadas, más largas y más cortas, las alinea y comprueba que cada sílaba caiga sobre la guía (hoy: unos 3 ms de error promedio), que el tono no cambie y que el plugin capture y reproduzca bien en un host simulado.

## Licencia

Construido con [JUCE](https://juce.com). Para uso personal no hay problema. Si algún día lo vendes, revisa las condiciones de licencia de JUCE.
