# LACH Drum Level

Nivela cada golpe de batería (bombo, redoblante, hi-hat, toms) para que todos queden al mismo
nivel, **solo con volumen**, como si automatizaras golpe por golpe a mano. No comprime, no colorea,
no toca el transiente ni el release: dentro de cada golpe el volumen no se mueve nada.

## Cómo funciona

- El plugin escucha 36 ms adelantado (Ableton compensa ese retardo solo), encuentra cada golpe y
  mide su pico.
- A cada golpe le da **un volumen fijo** para que llegue a la línea **NIVEL**.
- El volumen cambia en una rampa de 3 ms que termina justo antes del siguiente golpe, en la cola del
  anterior. Así el ataque y la caída de cada golpe quedan exactamente iguales.
- Los golpes más suaves que el **UMBRAL** (ghost notes, sangrado) se dejan igual: conservan el
  volumen del golpe anterior, así siguen igual de suaves frente a los golpes fuertes.

## Perillas

- **NIVEL**: adónde llega cada golpe (pico, dB). También puedes arrastrar la línea verde en la pantalla.
- **UMBRAL**: lo que esté por debajo se deja igual. Línea naranja, también se arrastra.
- **CUÁNTO**: 100 % = todos los golpes exactamente iguales; menos = se emparejan solo un poco.
- **RANGO**: lo máximo que se le sube o baja a un golpe.
- **ESCUCHAR ORIGINAL**: para comparar (mismo retardo, sin nivelar).
- **DESHACER / REHACER** arriba (Cmd+Z / Cmd+Shift+Z). La ventana se agranda arrastrando la esquina.

## Grabar el resultado en Ableton

**CAPTURAR** (lo más fácil): pulsa CAPTURAR, dale PLAY (desde donde quieras) y al final STOP.
La batería nivelada queda en un WAV de 32 bits (en Música/LACH Drum Level/Capturas). Arrastra el
recuadro "ARRASTRA LA BATERÍA" a una pista de audio y suéltalo en el compás 1: queda alineado.

También funciona en vivo, así que cualquiera de estas sirve:
- Clic derecho en la pista → **Freeze Track** y luego **Flatten**.
- O crea una pista de audio con entrada "Resampling" / la pista de la batería y graba.
- O exporta la pista (Export Audio/Video) con el plugin puesto.

## Instalar a mano (Mac)

1. Descomprime `LACHDrumLevel-macOS.zip`.
2. Copia `LACH Drum Level.vst3` a `/Library/Audio/Plug-Ins/VST3`.
3. En Terminal: `xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Drum Level.vst3"`
4. Abre Ableton y haz Rescan en Preferencias → Plug-Ins.
