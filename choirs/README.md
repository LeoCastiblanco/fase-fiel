# LACH Level Choirs · Nivelador natural de voz

Plugin (VST3 y AU) que **nivela una voz como si movieras el fader a mano**: sube lo que cantaste pasito o aireado y baja lo fuerte, sílaba por sílaba, para que todo quede parejo. **No toca las respiraciones** y **no procesa el sonido**: solo cambia el volumen con una curva suave.

![Interfaz](docs/interfaz.png)

## Por qué suena natural

- **No hay compresor, ni EQ, ni copia del audio.** El plugin multiplica tu propia pista por una curva de volumen, nada más. Con CUÁNTO en 0 % (o ESCUCHAR NIVELADA apagado) la salida es idéntica, bit por bit.
- **No corta nada.** La curva es continua, como una automatización: aunque cantes una frase pegada ("hola cómo estás"), el volumen pasa de una sílaba a la otra sin saltos, así que no hay clics.
- **Escucha la toma completa antes de decidir.** Vocal Rider y similares trabajan en vivo y reaccionan tarde. LACH Level graba la toma, sabe qué viene después y prepara cada cambio a tiempo.
- **Va por sílaba, no por onda.** Las consonantes (s, t, f) y el final natural de cada nota suben o bajan junto con su sílaba. Así no se infla el final de las notas.
- **Respiraciones aparte.** Las detecta (sonido de aire, sin tono, entre frases, aunque no haya silencio antes ni después) y las deja como estaban. Con RESPIRACIONES las subes, las bajas o las silencias todas juntas, y en la pantalla puedes cambiar cada una por separado.
- **Los silencios no suben**, así que no aparece ruido de fondo.

## Paso a paso en Ableton Live

1. Pon **LACH Level** en la pista de la voz (antes del compresor y el resto de efectos).
2. Pulsa **CAPTURAR**, pon el cursor al inicio y dale **PLAY**. Puede ser la canción completa (hasta 10 minutos). Mientras graba, la voz suena exactamente igual.
3. Al final dale **STOP**. En menos de un segundo aparece **NIVELADA**.
4. Dale **PLAY** otra vez: la voz suena nivelada, pegada a la canción.

## Más rápido: arrastra la voz (sin esperar a que suene)

Para una voz larga (por ejemplo un video de 10 minutos) no hace falta capturar en tiempo real:

1. En Ableton selecciona el clip de la voz y **consolídalo** (Cmd+J), para que quede un solo archivo.
2. **Arrástralo a la pantalla** de LACH Level (o pulsa **CARGAR VOZ** y elígelo). Se analiza al instante: 10 minutos en menos de un segundo.
3. Dale **PLAY en cualquier parte** de la canción. En unos 3 segundos el plugin reconoce solo dónde va la voz (compara lo que suena con el archivo) y queda nivelada de principio a fin.

Si después mueves el clip, arrástralo de nuevo. **Freeze** también sirve: pulsa CAPTURAR y congela la pista (Freeze Track); Ableton pasa la voz mucho más rápido que en tiempo real y el plugin la captura completa. Luego descongélala.

## La pantalla

- **Gris:** el contorno de tu voz original.
- **Ámbar:** tu voz nivelada.
- **Azul:** las respiraciones.
- **Rosado:** las eses que estás moviendo con DE-ESSER (solo aparece si DE-ESSER no está en 0).
- **Línea crema:** el volumen que se aplica en cada momento (+12 / 0 / −12 dB).
- **Cambiar una sola respiración:** haz clic sobre ella y arrastra arriba o abajo. **Doble clic** la deja como estaba.
- **Si se equivocó:** **clic derecho** sobre un pedazo para decirle "esto no es respiración" (o al revés).
- **Escoger el pedazo exacto:** haz clic y **arrastra de lado** sobre la onda, desde donde empieza hasta donde termina (una palabra, una "s", una respiración, lo que quieras). Queda marcado con dos líneas. Luego **arrástralo arriba o abajo** para subirlo o bajarlo (se ve "VOZ +2.0 dB"). **Doble clic** lo deja en 0 y **clic derecho** lo quita. Nada se escoge solo.
- **Dibujar la línea blanca a mano (milimétrico):** mantén **Cmd** y arrastra sobre la onda: la línea del volumen queda exactamente donde pasa el mouse (arriba sube, abajo baja; se ve cuántos dB). **Cmd + clic derecho** borra lo dibujado en lo que ves en pantalla. Con **Cmd + Option** y arrastrar la línea queda totalmente plana (toda a la altura donde empezaste el clic). Todo se deshace con DESHACER.
- **Escuchar desde donde estás mirando:** con Ableton en pausa, **Cmd + clic** en la onda reproduce la voz desde ese punto, ya nivelada y con tus cambios, sin mover el cursor de Ableton. Otro **Cmd + clic** la detiene. Suena solo la voz (sin la pista).
- **Cortar una parte azul:** **Alt + clic** sobre ella la corta en ese punto (como unas tijeras). Así puedes mover solo el pedazo que quieras, por ejemplo la respiración y no el final de la frase. Si una respiración tiene huecos, el plugin ya la separa solo en pedazos.
- **Zoom:** rueda del mouse o pellizca el trackpad. **Moverte:** desliza de lado en el trackpad, **Shift + rueda** o **Shift + arrastrar**. La rueda hacia adelante aleja y hacia atrás acerca. Doble clic en un espacio vacío: acerca / ver todo.

![Zoom con una respiración seleccionada](docs/interfaz-zoom.png)

![RÁPIDO con DE-ESSER en −6 dB: las eses en rosado](docs/interfaz-eses.png)

## Controles

| Control | Para qué sirve |
| --- | --- |
| **CAPTURAR / DETENER** | Prepara la grabación (empieza al darle PLAY). DETENER termina sin esperar al STOP. |
| **CARGAR VOZ** | Elige el archivo de la voz en vez de capturar (igual que arrastrarlo a la pantalla). |
| **BORRAR** | Quita la nivelación: la pista vuelve a sonar como la grabaste. |
| **CUÁNTO** | 100 %: todo al mismo volumen. 60-80 %: más parejo, pero conserva algo de tu dinámica. 0 %: sin cambios. |
| **NIVEL** | A qué volumen queda la voz. 0 dB = el volumen típico de tu toma. |
| **VELOCIDAD** | Qué tan rápido se mueve el volumen. **LENTO:** por frase, más suave. **AUTO** (recomendado): deja quieta cada nota y hace los cambios entre sílabas, como a mano. **RÁPIDO:** palabra por palabra, lo más parejo posible. |
| **RESPIRACIONES** | 0 dB: como las grabaste. Más a la izquierda: más bajas. Todo a la izquierda: **MUDO**. Hasta +6 dB para subirlas. |
| **DE-ESSER** | Baja (o sube) solo las eses y sonidos parecidos (s, z, ch, sh), encima de lo que haga su palabra. 0 dB: no las toca. Prueba −4 a −8 dB. |
| **ESCUCHAR NIVELADA** | Apágalo para comparar con tu voz original (el cambio es suave, sin clics). |
| **ARRASTRA LA VOZ** | Tu voz nivelada como WAV de 32 bits (misma calidad), empieza en el compás 1. Arrástrala a una pista de Ableton. |

**DESHACER / REHACER** (arriba): deshace o rehace cada movimiento de perilla y cada cambio de respiración. También con Cmd+Z y Cmd+Shift+Z.

**Tamaño de la ventana:** arrastra la esquina de abajo a la derecha (de 50 % a 200 %). Mantiene la forma, no gasta CPU extra y cada copia del plugin recuerda su tamaño.

Los controles se aplican al momento, no hace falta capturar de nuevo. La nivelación se guarda con tu proyecto: al abrirlo, el plugin la recupera sola.

**Consejos**
- Si después de capturar **editas la voz** (mueves o cortas clips), captura otra vez: la curva está pegada a la posición de la canción.
- Las tomas grabadas se guardan en `Música/LACH Level/Capturas` (para poder exportar el WAV al reabrir el proyecto). Puedes borrarlas cuando termines la canción.

## Descargar e instalar (Mac)

Descarga directa (siempre la última versión):
**https://github.com/LeoCastiblanco/fase-fiel/releases/download/level-descarga/LACHLevel-macOS.zip**

1. Abre el zip.
2. Copia `LACH Level.vst3` a `/Library/Audio/Plug-Ins/VST3/` (y si quieres `LACH Level.component` a `/Library/Audio/Plug-Ins/Components/`).
3. Abre la **Terminal** y pega esto (te pide tu contraseña de la Mac; al escribirla no se ve nada, es normal):
   ```
   sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Level.vst3" "/Library/Audio/Plug-Ins/Components/LACH Level.component"
   ```
4. En Ableton: **Settings → Plug-Ins → Rescan**. Aparece en **Plug-Ins → LEO → LACH Level**.

**Windows:** copia `LACH Level.vst3` a `C:\Program Files\Common Files\VST3\`.

## Compilar (opcional)

```
cd level
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El programa de pruebas (`PimpMyLevelTests`) crea una voz sintética con sílabas de muy suaves a fuertes, frases ligadas, respiraciones (algunas pegadas a la frase) y eses, y comprueba que: encuentra todas las respiraciones sin confundirlas con eses, todas las sílabas quedan a ±0,6 dB, las respiraciones no cambian, el volumen nunca salta, CUÁNTO 0 % devuelve el audio idéntico bit por bit, y el plugin captura, reproduce, exporta y recuerda todo en un host simulado.

## Licencia

Construido con [JUCE](https://juce.com). Para uso personal no hay problema. Si algún día lo vendes, revisa las condiciones de licencia de JUCE.
