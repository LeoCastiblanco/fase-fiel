# LACH Wall — limitador de mastering (LACH Music)

Ponlo de último en el máster. Sube el volumen hasta el **TECHO** (true peak) sin que nada lo cruce,
cuidando el golpe del bombo y la caja y los graves.

## Instalar (Mac)
1. Copia `LACH Wall.vst3` a `/Library/Audio/Plug-Ins/VST3` (y `LACH Wall.component` a `/Library/Audio/Plug-Ins/Components` para Logic).
2. Abre Ableton y busca **LACH Wall** en Plug-ins.

## Uso rápido
- Empieza en **LIMPIO**, TECHO −1 dB, y sube **GANANCIA** hasta el volumen que quieres.
- Mira la barra **GR**: si casi siempre pasa de 6 dB, estás empujando mucho.
- **GAIN MATCH** para comparar sin que lo fuerte te engañe; **DELTA** para oír lo que el muro quita. Apágalos antes de exportar.
- Clic en el nombre del plugin: ayuda de cada control.

## Cómo está hecho (resumen técnico)
Entrada → GANANCIA → CUERPO (compresión hacia arriba)
→ oversampling 2x/4x/8x (FIR fase lineal) → CLIP suave (tanh con rodilla) → limitador principal
(detección true peak 8x/32 taps, mínimo deslizante + promedios = garantía de no pasar el techo,
release adaptativo con hold de graves siempre activo (la ganancia nunca se mueve dentro de una onda del bajo), link estéreo consciente de la correlación) → guardia true peak
(8x/64 taps) → seguridad final por muestra → medición (LUFS BS.1770, true peak) → GAIN MATCH / DELTA.
Latencia constante (~11,5 ms a 48 kHz con 4x); BAJA LATENCIA la reduce (lookahead máx 1 ms).

## Pruebas
`LACHWallTests [interfaz.png]` — detector de true peak, LUFS (EBU 3341: −23,0), transparencia
bit a bit bajo el techo, DELTA nulo, techo en 64 combinaciones extremas (+12 dB) medido con
reconstrucción ideal 16x, volumen ganado por modo y CPU.
`LACHWallTests render entrada.wav salida.wav [modo] [ganancia] [clip] [cuerpo] [techo] [os] [graves]` procesa un WAV.
