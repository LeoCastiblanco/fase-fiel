# LACH P.I Análisis

Laboratorio de plugins: carga otro plugin adentro y te muestra qué le hace al sonido.

## Instalar (Mac)
1. Copia `LACH P.I Analisis.vst3` a `/Library/Audio/Plug-Ins/VST3`
   (y `LACH P.I Analisis.component` a `/Library/Audio/Plug-Ins/Components` si usas AU).
2. Abre Ableton y vuelve a escanear los plugins.

## Uso
1. Pon **LACH P.I Análisis** en una pista.
2. **CARGAR PLUGIN** y elige el plugin que quieres medir (o arrastra su archivo .vst3 encima).
   La pista sigue sonando a través de ese plugin (botón ESCUCHAR PLUGIN).
3. **VER PLUGIN** abre su ventana: mueve sus perillas y, con AUTO encendido, la medición se actualiza sola.

Lo que muestra:
- **FRECUENCIA**: cuánto sube o baja cada frecuencia.
- **FASE**: cuánto mueve la fase (sin contar la latencia).
- **DISTORSIÓN**: los armónicos que agrega a un tono de 1 kHz (THD).
- **DÓNDE ACTÚA**: el cambio en graves, medios bajos, medios, medios altos, altos y aire; la banda donde más actúa se marca con AQUÍ.
- **LATENCIA**, **VOLUMEN**, **CAMBIO DE FASE** y **CPU**. Si un plugin le dice a Ableton una latencia distinta a la real, te avisa.

**NIVEL DE PRUEBA** cambia qué tan fuertes son las señales de prueba (útil con compresores y saturadores).
Las mediciones se hacen en una copia escondida del plugin, así la música nunca se corta.
