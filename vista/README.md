# LACH Vista

Medidor de estudio para el máster (LACH Music). Mide el volumen como lo miden las plataformas
y la TV (LUFS momentáneo, corto e integrado, LRA, según EBU R128 / ITU-R BS.1770-4), el pico
real (True Peak, 4x), PLR, la historia del volumen, el espectro por tercios de octava, la imagen
estéreo (abanico azul, fuera de fase en rojo), correlación y balance. No cambia el sonido.

## Instalar (Mac)
Copia `LACH Vista.vst3` a `/Library/Audio/Plug-Ins/VST3` y reabre Ableton.

## Compilar
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
