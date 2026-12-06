# LACH Clean · Limpiador de silencios multipista

**Limpia los silencios de todas las pistas de una canción a la vez**, como un "Strip Silence" inteligente: deja sonar solo lo que se tocó o se cantó, y silencia el ruido, el zumbido y lo que se coló de otros instrumentos. Las partes que suenan quedan **exactamente iguales** al original: no comprime, no ecualiza, no cambia nada más.

![LACH Clean](docs/interfaz.png)

## Qué hace

- **Cada entrada empieza un poquito antes (ANTES)**, para no cortar nunca el ataque ni el aire antes de la nota.
- **Respeta la cola natural.** Espera a que la nota se apague sola hasta el ruido de fondo, y luego cierra con un fade suave (COLA). Nunca hay clics.
- **No pica las frases.** Las pausas cortas se dejan como están (UNIR).
- **Detecta la fuga entre pistas (FUGA).** Si el bombo se cuela en el micrófono del tom, o la batería en la voz, lo reconoce porque pasa en el mismo instante que en su propia pista y mucho más fuerte allá, y lo silencia. Las notas cantadas nunca se toman como fuga.
- **Respiraciones (solo en pistas de voz):** MANTENER, BAJAR (10 dB más bajas) o QUITAR.
- **Tú tienes la última palabra:** todo se puede cambiar a mano y deshacer.

## Paso a paso con Ableton Live

1. Prepara las pistas **todas desde el mismo punto**: selecciona desde el compás 1 hasta el final en todas las pistas y consolida (Cmd+J), o exporta cada pista por separado (Exportar audio → Pistas individuales).
2. Abre **LACH Clean** (en cualquier pista, o la app LACH Clean.app) y **arrastra todas las pistas a la pantalla** (o pulsa CARGAR PISTAS y elige varias).
3. Revisa: **menta = suena**, **gris = silencio**. Mueve las perillas si hace falta y corrige a mano lo que quieras.
4. Pulsa **EXPORTAR**. Se crean WAV nuevos (mismo largo y calidad que los originales) en `Música/LACH Clean`. Tus archivos originales no se tocan.
5. **Arrastra el recuadro ARRASTRA a Ableton** (mantén Cmd al soltar para que cada pista caiga en su propia pista) y suéltalo en el compás 1. O arrastra una sola pista desde su nombre.

## La pantalla

- Una franja por pista, todas en la misma línea de tiempo. **Menta:** suena. **Gris:** silenciado. Debajo de cada franja, una línea **naranja** marca fuga, **azul** marca respiraciones, y arriba una línea **blanca** marca lo que cambiaste a mano.
- **Escoger un pedazo exacto:** haz clic y **arrastra de lado** sobre la onda (como seleccionar en Ableton). Luego **arrastra ese pedazo hacia ARRIBA para que suene** o **hacia ABAJO para silenciarlo**. También: tecla **Supr / Borrar** = silencio, **Enter** = que suene, **Esc** = soltar.
- **Mover un borde:** pon el mouse sobre el borde de una parte (el cursor cambia a ↔) y arrástralo.
- **Doble clic** sobre una parte: si sonaba se silencia, si estaba en silencio suena.
- **Clic derecho** sobre algo que cambiaste a mano: vuelve a lo automático. Clic derecho en el nombre: quitar esa pista.
- **Escuchar:** con Ableton en pausa, **Cmd + clic** en la onda reproduce todas las pistas ya limpias desde ese punto. Otro Cmd + clic lo detiene.
- **Zoom:** la ruedita del mouse acerca o aleja donde está el cursor (hacia adelante = alejar). **Shift + ruedita** o **Shift + arrastrar** mueve a los lados. Ruedita sobre los nombres (o Alt + ruedita): subir y bajar entre pistas. Doble clic sobre los tiempos: ver todo.

## Controles

| Control | Para qué sirve |
| --- | --- |
| **UMBRAL** | Desde qué volumen algo cuenta como sonido. 0 dB = automático para cada pista, justo encima de su ruido. Derecha limpia más; izquierda deja pasar cosas más suaves. |
| **ANTES** | Margen antes de cada entrada. 30-60 ms va bien casi siempre. |
| **COLA** | Cuánto espera después de que la nota se apagó sola, antes del fade. |
| **UNIR** | Las pausas más cortas que esto se quedan. Más alto = menos cortes. |
| **FUGA** | Qué tan fuerte busca instrumentos colados de otras pistas. 0 = apagado. Necesita pistas de la misma toma. |
| **RESPIRACIONES** | MANTENER / BAJAR / QUITAR (solo en pistas de voz). |
| **DESHACER / REHACER** | Arriba. También Cmd+Z / Cmd+Shift+Z. |

El tamaño de la ventana se cambia arrastrando la esquina. Las pistas y tus cambios se guardan con la sesión de Ableton.

## Instalar en Mac

Copia `LACH Clean.vst3` en `/Library/Audio/Plug-Ins/VST3` y reinicia Ableton. La app `LACH Clean.app` va en Aplicaciones (no necesita Ableton). La primera vez, si macOS no la deja abrir: Configuración del Sistema → Privacidad y seguridad → Abrir de todos modos.
