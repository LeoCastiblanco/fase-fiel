# LACH Clean · Limpiador de silencios

**Limpia los silencios de una pista**, como un "Strip Silence" inteligente: deja sonar solo lo que se tocó o se cantó, y silencia el ruido y el zumbido entre las partes. Las partes que suenan quedan **exactamente iguales** al original: no comprime, no ecualiza, no cambia nada más.

![LACH Clean](docs/interfaz.png)

## Qué hace

- **Cada entrada empieza un poquito antes (ANTES)**, para no cortar nunca el ataque ni el aire antes de la nota.
- **Respeta la cola natural.** Espera a que la nota se apague sola hasta el ruido de fondo, y luego cierra con un fade suave (COLA). Nunca hay clics.
- **No pica las frases.** Las pausas cortas se dejan como están (UNIR).
- **Tú tienes la última palabra:** todo se puede cambiar a mano y deshacer.

## Dos formas de usarlo

**A) Capturar (sirve en cualquier programa: Ableton, Logic, Pro Tools...)**

1. Pon **LACH Clean** en la pista.
2. Pulsa **CAPTURAR**, pon el cursor al inicio de la canción y dale **PLAY**. Mientras graba, la pista suena igual.
3. Al final dale **STOP**. El plugin analiza la pista y la muestra en la pantalla.
4. Desde ahí, **cada vez que le das PLAY la pista suena limpia**, sin exportar nada. Con **ESCUCHAR LIMPIA** apagado escuchas el original para comparar.

**B) Arrastrar el clip (Ableton)**: consolida la pista desde el compás 1, suéltala en la pantalla y dale PLAY: suena limpia. EXPORTAR es opcional (para llevar el WAV limpio a otro proyecto).

**La línea amarilla es el UMBRAL**: lo que pase por encima suena, lo que quede por debajo se silencia. Arrástrala con el mouse o usa la perilla UMBRAL. La línea blanca delgada es el volumen de la pista.

## Paso a paso arrastrando el clip

1. Consolida la pista **desde el compás 1** (selecciona desde el compás 1 hasta el final y Cmd+J).
2. Pon **LACH Clean** en esa pista (o abre la app LACH Clean.app) y **arrastra el clip a la pantalla** (o pulsa CARGAR PISTA).
3. Revisa: **menta = suena**, **gris = silencio**. Mueve las perillas si hace falta y corrige a mano lo que quieras.
4. Pulsa **EXPORTAR**. Se crea un WAV nuevo (mismo largo y calidad que el original) en `Música/LACH Clean`. Tu archivo original no se toca.
5. **Arrastra el recuadro ARRASTRA a una pista de Ableton** y suéltalo en el compás 1.

## La pantalla

- **Verde menta:** suena. **Gris:** silenciado. Arriba, una línea **blanca** marca lo que cambiaste a mano.
- **Escoger una sección exacta:** haz clic y **arrastra de lado** sobre la onda (como seleccionar en Ableton). Luego **arrastra esa sección hacia ARRIBA para que suene** o **hacia ABAJO para silenciarlo**. También: tecla **Supr / Borrar** = silencio, **Enter** = que suene, **Esc** = soltar.
- **Mover un borde:** pon el mouse sobre el borde de una parte (el cursor cambia a ↔) y arrástralo.
- **Doble clic** sobre una parte: si sonaba se silencia, si estaba en silencio suena.
- **Clic derecho** sobre algo que cambiaste a mano: vuelve a lo automático.
- **Escuchar:** con Ableton en pausa, **Cmd + clic** en la onda reproduce la pista ya limpia desde ese punto. Otro Cmd + clic lo detiene.
- **Zoom:** la ruedita del mouse acerca o aleja donde está el cursor (hacia adelante = alejar). **Shift + ruedita** o **Shift + arrastrar** mueve a los lados. Doble clic sobre los tiempos: ver todo.

## Controles

| Control | Para qué sirve |
| --- | --- |
| **UMBRAL** | Desde qué volumen algo cuenta como sonido. 0 dB = automático para cada pista, justo encima de su ruido. Derecha limpia más; izquierda deja pasar cosas más suaves. |
| **ANTES** | Margen antes de cada entrada. 30-60 ms va bien casi siempre. |
| **COLA** | Cuánto espera después de que la nota se apagó sola, antes del fade. |
| **UNIR** | Las pausas más cortas que esto se quedan. Más alto = menos cortes. |
| **DESHACER / REHACER** | Arriba. También Cmd+Z / Cmd+Shift+Z. |

El tamaño de la ventana se cambia arrastrando la esquina. La pista y tus cambios se guardan con la sesión de Ableton.

## Instalar en Mac

Copia `LACH Clean.vst3` en `/Library/Audio/Plug-Ins/VST3` y reinicia Ableton. La app `LACH Clean.app` va en Aplicaciones (no necesita Ableton). La primera vez, si macOS no la deja abrir: Configuración del Sistema → Privacidad y seguridad → Abrir de todos modos.
