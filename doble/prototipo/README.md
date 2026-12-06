# LACH Doble – prototipo

Prueba offline (Python + WORLD vocoder) del método de dobles realistas.
Uso: `python3 doble.py voz.wav inicio_seg fin_seg carpeta_salida`

Timing por sílaba 10-40 ms (cambios en los huecos, velocidad limitada en vocales), afinación por nota (offset, deriva, vibrato, scoop), nivel por sílaba ±1.5 dB, S/respiraciones -7 dB, formantes ±2.5%, ruido regenerado por el vocoder.
