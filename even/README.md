# LACH Even · Nivelador natural de instrumentos

Plugin (VST3 y AU) que **nivela un instrumento como si movieras el fader a mano**: guitarra, bajo, piano, trompeta, lo que sea. Sube las notas que tocaste pasito y baja las fuertes, para que todo quede parejo, **sin comprimir**: solo cambia el volumen con una curva suave.

## Cómo suena natural

- **Nota por nota.** Encuentra el inicio de cada nota, acorde o rasgueo (aunque toques una nota suave mientras la anterior todavía suena) y pone cada una al mismo nivel.
- **Respeta la caída natural.** El final de una nota de piano o de guitarra baja como siempre: no la "infla" como un compresor.
- **No importa el tono.** Funciona con acordes, guitarras distorsionadas y sonidos sin nota clara.
- **Los silencios no suben**, así que no aparece ruido de amplificador.

## Paso a paso en Ableton Live

1. Pon **LACH Even** en la pista del instrumento (antes del compresor y el resto de efectos).
2. Pulsa **CAPTURAR**, pon el cursor al inicio y dale **PLAY**. Al final dale **STOP**.
3. Dale **PLAY** otra vez: el instrumento suena nivelado.

Más rápido: consolida el clip (Cmd+J) y **arrástralo a la pantalla** (o pulsa CARGAR). Dale PLAY en cualquier parte y el plugin encuentra solo dónde va.

## La pantalla

- **Gris:** el contorno de tu toma original. **Morado:** tu toma nivelada. **Línea crema:** el volumen que se aplica (+12 / 0 / −12 dB).
- **Subir o bajar un pedazo a mano:** **haz clic y arrastra de lado** sobre la onda para escoger el pedazo exacto que quieres (como seleccionar en Ableton). Luego **arrastra ese pedazo arriba o abajo** para subirle o bajarle volumen (se ve "PEDAZO +x dB"). **Doble clic** lo deja en 0, **clic derecho** lo quita y **Alt + clic** corta en un punto. Todo se puede deshacer.
- **Escuchar desde donde estás mirando:** con Ableton en pausa, **Cmd + clic** en la onda reproduce desde ese punto, ya nivelado. Otro **Cmd + clic** lo detiene.
- **Dibujar la línea blanca a mano (milimétrico):** mantén **Cmd** y arrastra sobre la onda: la línea del volumen queda exactamente donde pasa el mouse (arriba sube, abajo baja; se ve cuántos dB). **Cmd + clic derecho** borra lo dibujado en lo que ves en pantalla. Con **Cmd + Option** y arrastrar la línea queda totalmente plana (toda a la altura donde empezaste el clic). Todo se deshace con DESHACER.
- **Zoom (con mouse o trackpad):** la **ruedita** del mouse acerca o aleja donde está el cursor (también pellizcando el trackpad). **Shift + ruedita**, la rueda de lado del trackpad o **Shift + arrastrar** mueve a los lados. **Doble clic** en un espacio vacío: acerca / ver todo.

## Controles

| Control | Para qué sirve |
| --- | --- |
| **CUÁNTO** | 100 %: todas las notas al mismo volumen. 60-80 %: más parejo pero con algo de tu dinámica. 0 %: sin cambios. |
| **NIVEL** | A qué volumen queda. 0 dB = el volumen típico de tu toma. |
| **VELOCIDAD** | **LENTO:** por frase, más suave. **AUTO** (recomendado): cada nota pareja, con su caída natural. **RÁPIDO:** nota por nota, lo más parejo posible. |
| **TRANSIENTES** | El golpe del inicio de cada nota. Derecha: más ataque y presencia. Izquierda: más suave y redondo. 0 %: no lo toca. Funciona en vivo, aunque no hayas capturado. |
| **DESHACER / REHACER** | Arriba. También Cmd+Z / Cmd+Shift+Z. |

## Instalar en Mac

Copia `LACH Even.vst3` en `/Library/Audio/Plug-Ins/VST3` (y `LACH Even.component` en `/Library/Audio/Plug-Ins/Components` para Logic). Reinicia Ableton.
