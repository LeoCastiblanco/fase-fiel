# LACH Mirror

Dobles realistas de voz o guitarra que **no suenan a chorus**: cada doble entra unos ms antes o después en cada sílaba, con su propia afinación, vibrato, nivel y formante, y el aire se hace nuevo (no se copia). Los dos dobles siguen la misma "interpretación" y quedan igual de fuertes a cada lado, sin nada en el centro.

## Cómo se usa (Ableton)
1. Duplica la pista de la voz (o guitarra) y pon **LACH Mirror** en la copia.
2. Pulsa **CAPTURAR**, dale **PLAY** a la canción y **STOP** al final. (O arrastra el clip consolidado con Cmd+J a la pantalla / botón CARGAR.)
3. El plugin estudia la toma y hace los dobles (unos segundos). Dale PLAY: en esa pista suenan los dobles, uno a la izquierda y otro a la derecha.

## Controles
- **FUENTE**: VOZ o GUITARRA. **DOBLES**: 1, 2 o 4. **NUEVA TOMA**: otra interpretación distinta.
- **TIMING** (ms), **AFINACIÓN** (cents), **VIBRATO**, **NIVEL** (dB por sílaba), **FORMANTE**.
- **S / AIRE**: baja las eses en los dobles. **RESPIRACIONES**: QUITAR … ORIGINAL. **ANCHO**: 100 % = nada en el centro.
- **SALIDA**: SOLO DOBLES L/R · ORIGINAL L + DOBLE R · ORIGINAL + DOBLES. **VOLUMEN DOBLES**.
- Pantalla: arrastra de lado para escoger un pedazo, luego arriba/abajo para subirlo o bajarlo en los dobles (también cada respiración). Clic derecho quita un pedazo, doble clic lo deja en 0 dB. Rueda = zoom, Shift = mover. Cmd+clic = escuchar desde ahí con Ableton parado.
- **DESHACER / REHACER** (Cmd+Z / Cmd+Shift+Z). **ARRASTRA WAV**: los dobles en un WAV estéreo listo para el compás 1.

Instalar en Mac: copia `LACH Mirror.vst3` a `/Library/Audio/Plug-Ins/VST3`, reinicia Ableton.

Usa el vocoder WORLD (M. Morise, licencia BSD modificada, ver `third_party/world/LICENSE.txt`).
