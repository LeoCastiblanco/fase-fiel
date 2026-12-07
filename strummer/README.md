# LACH Strummer · Rasgueo para cualquier instrumento

Plugin MIDI (VST3 y AU) que **rasguea los acordes**: cuando le llega un acorde (de tu teclado o de un clip), suelta las notas una tras otra, como una mano rasgueando, y se las manda a tu instrumento: piano, órgano, Arturia, guitarras de Native Instruments, el que sea. No suena por sí solo.

![Interfaz](docs/interfaz.png)

## Instalar (Mac)

Copia `LACH Strummer.vst3` a `/Library/Audio/Plug-Ins/VST3` y reinicia (o vuelve a escanear) tu DAW.

## Paso a paso en Ableton Live

LACH Strummer va **antes** del instrumento. Ableton no deja poner plugins de otras marcas en la ranura de efectos MIDI, así que se usa con dos pistas:

1. **Pista 1:** pon **LACH Strummer**. Ahí grabas o tocas tus acordes.
2. **Pista 2:** pon tu instrumento. En **MIDI From** elige la Pista 1 y debajo **LACH Strummer**. En **Monitor** pon **In**.
3. Toca en la pista 1: suena la pista 2, rasgueado.

En Reaper y Cubase va en la misma pista, antes del instrumento. En Logic hace falta otra versión (AU MIDI FX), aún no incluida.

## Controles

| Control | Para qué sirve |
| --- | --- |
| **ACTIVO** | Apagado: las notas pasan tal cual (para comparar). |
| **DIRECTION** | UP (grave → agudo), DOWN (agudo → grave), ALTERNATE (uno y uno), GROOVE (UP en el tiempo, DOWN en el contratiempo, con el DAW en play), RANDOM. |
| **SOLO ACORDES** | Las notas sueltas (melodías) pasan sin cambios. |
| **SPEED** | Cuánto dura el rasgueo, de la primera a la última nota. **MS** en milisegundos o **SYNC** en figuras al tempo. |
| **CURVE** | + arranca despacio y acelera, − arranca rápido y frena. |
| **VELOCITY** | − las últimas notas más suaves, + más fuertes. |
| **HUMANIZE** | Pequeñas variaciones de tiempo y fuerza, como una mano real. |

Clic en el nombre del plugin abre la ayuda completa. Deshacer / rehacer arriba, y la ventana se agranda arrastrando la esquina.
