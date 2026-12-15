// What every control of LACH Clean does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent cleanHelp()
{
    using lach::u8;
    return {
        "LACH CLEAN",
        u8 ("Limpia los silencios de una pista (strip silence inteligente): quita el ruido entre frase y frase, sin cortar ataques ni colas. "
            "Dos formas: arrastrar el clip (consolidado desde el compás 1) o CAPTURAR con PLAY (sirve en cualquier programa). En las dos, al darle PLAY la pista suena limpia. Tu archivo original nunca se toca."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio (perillas y cambios a mano). Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Volumen que sale del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Pantalla: colores"), {
                { u8 ("suena (verde menta)"), u8 ("Las partes que se quedan sonando.") },
                { u8 ("silencio (gris)"), u8 ("Las partes que el plugin va a silenciar.") },
                { u8 ("a mano"), u8 ("Las partes que tú cambiaste a mano.") },
                { u8 ("Línea amarilla (UMBRAL)"), u8 ("Lo que pase por encima de la línea suena; lo que quede por debajo se silencia. Muestra su valor en dB. "
                                                     "Arrástrala con el mouse hacia arriba (limpia más) o hacia abajo (deja pasar cosas más suaves).") },
                { u8 ("Línea blanca delgada"), u8 ("El volumen de la pista en cada momento, en la misma escala que el UMBRAL.") },
                { u8 ("Línea naranja"), u8 ("Dónde va la canción mientras suena. Arriba dice el COMPÁS (compás.tiempo) y el tiempo. La pantalla la sigue sola.") },
                { u8 ("Números de arriba"), u8 ("Los compases de la canción, como en tu DAW (con el tempo y el compás que te da el DAW). Sin PLAY todavía muestra el tiempo.") },
                { u8 ("Regla de arriba"), u8 ("El tiempo de la pista. Al lado derecho, el nombre de la pista y en cuántas partes quedó.") },
                { u8 ("Franja de abajo"), u8 ("Te recuerda los gestos del mouse y los colores, y dice qué estás haciendo con el mouse.") },
            } },
            { u8 ("Pantalla: con el mouse"), {
                { u8 ("Arrastrar de lado"), u8 ("Escoges una sección exacta de la pista, de aquí hasta allá.") },
                { u8 ("Arrastrar la sección escogida"), u8 ("Hacia arriba: esa sección suena. Hacia abajo: esa sección queda en silencio. Hacia los lados: escoges otra sección.") },
                { u8 ("Arrastrar un borde"), u8 ("Agarra el borde entre lo que suena y el silencio y córrelo: lo que había al otro lado se estira hasta donde está el mouse.") },
                { u8 ("Clic"), u8 ("Suelta la sección escogida.") },
                { u8 ("Doble clic en la pista"), u8 ("Cambia esa parte: si sonaba queda en silencio, y si estaba en silencio vuelve a sonar.") },
                { u8 ("Clic derecho en la pista"), u8 ("Quita los cambios a mano que hiciste ahí: vuelve a lo automático.") },
                { u8 ("Cmd + clic"), u8 ("Escuchas desde ahí dentro del plugin. Otro Cmd + clic lo para.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor: rueda hacia adelante aleja, hacia atrás acerca. Un paso por cada clic de la rueda.") },
                { u8 ("Shift + rueda / Shift + arrastrar"), u8 ("Te mueves hacia los lados.") },
                { u8 ("Doble clic en la regla de arriba"), u8 ("Vuelve a ver toda la canción.") },
                { u8 ("Arrastrar el clip encima"), u8 ("Suelta aquí el clip de la pista (SUELTA LA PISTA AQUÍ). Consolídalo antes desde el compás 1 con Cmd+J. Si ya había una pista, la reemplaza.") },
            } },
            { u8 ("LIMPIEZA"), {
                { u8 ("UMBRAL"), u8 ("Mueve la línea amarilla de la pantalla: desde qué volumen algo cuenta como sonido. 0 dB: automático (justo encima del ruido de la pista). "
                                     "Derecha: limpia más. Izquierda: deja pasar cosas más suaves.") },
                { u8 ("ANTES"), u8 ("Margen antes de cada entrada, para no cortar el ataque ni el aire antes de la nota. 30 a 60 ms va bien casi siempre.") },
                { u8 ("COLA"), u8 ("Cuánto espera después de que la nota se apaga sola (la caída natural siempre se respeta) antes de cerrar con un fade suave.") },
                { u8 ("UNIR"), u8 ("Las pausas más cortas que esto se dejan como están, para no picar las frases. Más alto: menos cortes.") },
            } },
            { u8 ("PISTA"), {
                { u8 ("Texto de estado"), u8 ("Arriba a la derecha del panel: dice si la pista ya está exportada o qué falta.") },
                { u8 ("CAPTURAR"), u8 ("Sirve en cualquier programa (Ableton, Logic...). Púlsalo, pon el cursor al inicio de la canción, dale PLAY y STOP al final (o DETENER). "
                                       "Mientras graba, la pista suena igual. Después, cada vez que le das PLAY, la pista suena limpia: no hace falta exportar.") },
                { u8 ("ESCUCHAR LIMPIA"), u8 ("Encendido: la pista suena limpia al darle PLAY (clip arrastrado o capturado). Apagado: escuchas el original para comparar.") },
                { u8 ("CARGAR PISTA"), u8 ("Elige el audio de la pista (consolídalo antes desde el compás 1 con Cmd+J). También puedes arrastrarlo a la pantalla.") },
                { u8 ("BORRAR"), u8 ("Quita la pista de la pantalla (tu archivo no se toca).") },
                { u8 ("EXPORTAR"), u8 ("Opcional: escribe la pista limpia en un WAV nuevo (mismo largo, misma calidad) en Música / LACH Clean, para llevarla a otro proyecto. Tu original no se toca.") },
                { u8 ("LIMPIA (el cuadro)"), u8 ("Arrastra este cuadro a una pista de Ableton y suéltalo en el compás 1: es tu pista limpia en WAV (32 bits, mismo largo que el original). "
                                                   "Un clic abre la carpeta.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
