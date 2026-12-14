# LACH Mellow · Sintetizador de melodías, bajos y texturas

Instrumento (VST3 y AU) con la misma idea de LACH Chords: **sigue la tonalidad de tu canción**. Tiene **3 osciladores + sub-oscilador + ruido**, un **filtro escalera de 24 dB** hecho etapa por etapa (con la saturación de cada transistor y resonancia que auto-oscila), **mono con legato y glide** o **poli de 8 voces**, un **arpegiador que arma el acorde de la nota que tocas** (con 7, 9, 10, 11 y 13, mayor o menor según la tonalidad), efectos, y **143 sonidos propios** en 14 grupos: Melodías, Bajos, Texturas, Plucks, Arpegios, R&B / Neo Soul, Granular, Pianos, Rhodes y 5 grupos rehechos de tus presets de Serum (Melodic House, Referencia 1, EDM Pianos, Neo Soul Synths, Psych y UK Dance), y **rasgueo** (strum) para los acordes.

![Interfaz](docs/interfaz.png)

## Paso a paso en Ableton Live

1. Crea una pista MIDI y pon **LACH Mellow** como instrumento.
2. Haz clic en la pantalla roja de **CANCIÓN** y elige la tonalidad (por ejemplo La menor).
3. Haz clic en la pantalla del **PROGRAMA** (o usa ◀ ▶) para elegir un sonido.
4. ¿No quieres desafinar nunca? Pulsa **ESCALA**: cualquier tecla cae en una nota de la tonalidad. **LIBRE** = las teclas suenan tal cual.
5. Para arpegios: enciende **ON** en ARPEGIADOR. En **POLI** una sola nota arma el acorde: elige las tensiones **7 9 10 11 13** y mantén una nota (la **10** es la 3ra del acorde una octava arriba). La pantalla muestra el acorde (por ejemplo Am9: A C E G B). En **MONO** no se arma acorde: el arpegio usa solo las notas que tú tocas. Con el DAW en play va a la rejilla; parado, va solo a tempo.
6. ¿Te gustó el arpegio? **Arrastra ARRASTRAR MIDI** a una pista MIDI de Ableton (2 compases).

**Usar tus propios sonidos:** en otra pista MIDI elige "MIDI From: LACH Mellow" (las notas tocadas y arpegiadas salen por MIDI canal 1).

## Controles

| Sección | Para qué sirve |
| --- | --- |
| **PROGRAMA** | Sonido actual (A = Melodías, B = Bajos, C = Texturas, D = Plucks, E = Arpegios, F = R&B / Neo Soul, G = Granular, H = Pianos, I = Rhodes, J = Melodic House, K = Referencia 1, L = EDM Pianos, M = Neo Soul Synths, N = Psych y UK Dance). **GUARDAR** guarda el tuyo en Música/LACH Mellow/Presets ("MIS SONIDOS"). |
| **CANCIÓN** | Tonalidad, ESCALA / LIBRE, MONO / POLI, LEGATO (si tocas ligado no se reataca y el glide se desliza), GLIDE y VOLUMEN. |
| **ARPEGIADOR** | Modos ↑, ↑↓, ↓, AZAR y RITMO (el acorde completo en cada paso, mejor en POLI). Con RITMO aparecen las figuras: **blanca, negra, corchea, semicorchea** y el botón **3 (tresillo)**. VELOC. (blanca a fusa, con tresillos; se automatiza en Ableton como "Velocidad arpegio"), OCTAVAS (1 a 3), GATE y SWING. Si una tensión choca con el acorde (por ejemplo la 11 sobre un acorde mayor), se omite sola; en los dominantes se permiten b9 y b13. |
| **ACORDE** | Tocas una sola tecla y suena el acorde completo de la tonalidad (con las tensiones prendidas), sostenido y sin ritmo. Al prenderlo pasa solo a POLI y apaga el arpegiador. Se rasguea si el RASGUEO está prendido. |
| **RASGUEO (STRUM)** | En POLI, las notas de un acorde (los que tocas, los de ACORDE y los de RITMO) suenan una tras otra como una mano en la guitarra. Dirección ↑ ↓ ↑↓ GROOVE AZAR, SYNC (a tempo), Speed (ms), Curve, Velocity y Humanize. Los acordes de un clip MIDI no se retrasan; con el rasgueo prendido, una nota tocada sola sale hasta 12 ms después. |
| **OSCILADORES** | Clic en el nombre de la onda para cambiarla (sierra, cuadrada, triángulo, seno). OCT, AFIN (semitonos, para quintas u octavas), FORMA (sierra: se vuelve hueca hasta llegar a la octava; cuadrada: ancho de pulso; triángulo: se inclina; seno: se pliega), NIVEL y **UNÍS.** (cada oscilador con su propio unísono: hasta 7 copias desafinadas y abiertas en estéreo). **SUB** una o dos octavas abajo, RUIDO y DERIVA (lo que se desafina un sinte viejo). **SYNC** (el 2 se reinicia con el 1), **FM 3→1**, **ANALÓG.** (osciladores libres, deriva y transistores saturando) o **DIGITAL** (exacto y limpio). |
| **MOVIMIENTO** | LFO, VIBRATO (la rueda MOD añade más), ANCHO estéreo y TOQUE (cuánto responde a la fuerza). |
| **FILTRO ESCALERA 24 dB** | CORTE, RESON. (arriba del todo silba solo), ENVOLV. (cuánto lo abre la envolvente, también al revés), DRIVE, TECLADO (las notas agudas abren el filtro) y LFO→F. |
| **ENVOLVENTES** | AMP o FILTRO: las mismas 4 perillas (ataque, caída, sostén, soltar) editan la envolvente que elijas. Curvas tipo condensador, como los sintes analógicos. |
| **EFECTOS** | CHORUS, DELAY (a tempo), REVERB y CINTA (saturación cálida con un poco de wow). |
| **DESHACER / REHACER** | Arriba, junto al tamaño: deshace o rehace lo que cambiaste en el plugin (perillas, botones, sonido elegido), hasta 100 pasos. La automatización de Ableton no entra en el historial. |
| **Arriba a la derecha** | **Imagen estéreo** (solo visual, en tiempo real: alta y delgada = mono; ancha = estéreo; la barra va de -1 a +1) y el **medidor de salida** con luz CLIP (clic para apagarla). |

Doble clic en una perilla la devuelve a su valor inicial. Las ruedas PITCH (±2 semitonos) y MOD se pueden mover con el ratón o desde tu teclado MIDI.

**Tamaño de la ventana:** menú 50 % a 150 % arriba, o arrastra la esquina.

## Sobre el filtro

Es un modelo propio de filtro escalera de transistores de 4 etapas, con saturación en cada etapa, resonancia que auto-oscila y la pérdida de graves al subir la resonancia que tiene el hardware. Suena muy cerca de un filtro analógico clásico, pero ningún plugin puede garantizar ser idéntico a un aparato (de hecho, dos aparatos del mismo modelo suenan distinto entre sí).

## Instalar a mano (Mac)

1. Descarga `LACHMellow-macOS.zip` y ábrelo.
2. Copia `LACH Mellow.vst3` a `/Library/Audio/Plug-Ins/VST3` (y `LACH Mellow.component` a `/Library/Audio/Plug-Ins/Components` para Logic).
3. Como no está firmado por Apple, en Terminal: `sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Mellow.vst3"`
4. Abre Ableton y en Preferencias > Plug-ins pulsa **Rescan**.
