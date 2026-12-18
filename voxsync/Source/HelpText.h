// What every control of LACH Background does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent backgroundHelp()
{
    using lach::u8;
    return {
        "LACH BACKGROUND",
        u8 ("Alinea tus dobles y coros con la voz principal, sílaba por sílaba, sin cambiar el tono. "
            "Pon una copia en la voz principal (GUÍA) y otra en cada doble (DOBLE). En el doble: CAPTURAR, PLAY toda la canción, STOP. Listo."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas. Deshacen o rehacen el último cambio de perillas, ESCUCHAR, rol o BORRAR. "
                                                 "Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("ROL DE ESTA PISTA: DOBLE"), u8 ("Esta pista es un doble o coro: se va a alinear con la guía.") },
                { u8 ("GUÍA"), u8 ("Esta pista es la voz principal. Las pistas en modo DOBLE la siguen solas, sin Sidechain. "
                                   "Pon el plugin en GUÍA en la voz principal y déjalo ahí.") },
                { u8 ("NIVEL DE SALIDA (L / R)"), u8 ("Volumen que sale del plugin: verde bien, amarillo fuerte, rojo casi al tope. "
                                                       "La luz CLIP se prende si se pasó de 0 dB. Haz clic en el medidor para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Pantalla"), {
                { u8 ("Carril de arriba"), u8 ("TU VOZ ALINEADA en relleno (es lo que editas aquí). La guía es solo la línea de referencia encima; nunca se mueve.") },
                { u8 ("Carril de abajo"), u8 ("Tu voz original comparada con la guía, para que veas cuánto se movió.") },
                { u8 ("COMPÁS"), u8 ("El número de compás de Ableton donde estás mirando.") },
                { u8 ("−  /  +"), u8 ("Alejan o acercan el zoom.") },
                { u8 ("TODO"), u8 ("Vuelve a mostrar toda la captura.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor: rueda hacia adelante aleja, hacia atrás acerca (como en LACH Level). En el trackpad, pellizca.") },
                { u8 ("Shift + rueda"), u8 ("Te mueves hacia los lados.") },
                { u8 ("Arrastrar en el carril de abajo"), u8 ("Te mueves por la canción.") },
                { u8 ("Doble clic (carril de abajo)"), u8 ("Hace zoom ahí, o vuelve a ver todo.") },
                { u8 ("Arrastrar en el carril de arriba"), u8 ("Eliges un pedazo de tu voz alineada (queda con marco blanco). Un clic fuera lo suelta; Esc también.") },
                { u8 ("Arrastrar el pedazo elegido"), u8 ("Lo corres a mano hacia antes o después; mientras arrastras ves dónde va a caer y cuántos ms. Con Cmd se mueve más fino.") },
                { u8 ("Flechas ← →"), u8 ("Corren el pedazo elegido 1 ms (con Shift, 10 ms).") },
                { u8 ("Puntos WARP"), u8 ("Con zoom (30 segundos o menos en pantalla) aparece la franja WARP arriba, con un triángulo en el inicio de cada sílaba de tu voz. Arrastra un triángulo y el audio a cada lado se alarga o se acorta, como en Ableton (Cmd = fino). Los movidos se ven en ámbar.") },
                { u8 ("Doble clic en el carril de arriba"), u8 ("Pone un punto WARP nuevo ahí. Doble clic sobre uno movido a mano, o clic derecho en su triángulo, lo quita y vuelve a lo automático. Todo se puede deshacer.") },
                { u8 ("Clic derecho en un pedazo"), u8 ("Le quita el ajuste a mano: vuelve a lo automático. Los pedazos movidos a mano se ven en ámbar con sus ms. Todo se puede deshacer.") },
            } },
            { u8 ("CAPTURA"), {
                { u8 ("Luces GUÍA y TU VOZ"), u8 ("Se mueven cuando llega audio: GUÍA dice si la voz principal está conectada (o \"falta pista GUÍA\"), "
                                                   "TU VOZ muestra el audio de esta pista.") },
                { u8 ("CAPTURAR / DETENER"), u8 ("Prepara la grabación: al darle PLAY el plugin graba la guía y tu voz; al darle STOP las alinea. "
                                                 "Mientras graba dice DETENER: púlsalo para terminar. En la pista GUÍA: empieza la guía de cero "
                                                 "(la borra y la graba otra vez al darle PLAY).") },
                { u8 ("ALINEAR"), u8 ("Vuelve a analizar lo que ya está grabado (por ejemplo, después de mover FUERZA o FLEXIBILIDAD).") },
                { u8 ("BORRAR"), u8 ("Borra la captura. La pista vuelve a sonar como siempre.") },
                { u8 ("CARGAR"), u8 ("En vez de capturar: eliges el audio de esta pista ya consolidado (Cmd+J en Ableton). "
                                     "También puedes arrastrar el archivo encima del plugin. Al darle PLAY el plugin encuentra solo dónde va. "
                                     "En la pista GUÍA la guía aparece enseguida, y se guarda con la canción: al abrirla otra vez ya está.") },
                { u8 ("PISTAS"), u8 ("Abre TODAS LAS PISTAS: cada pista de la canción que tiene LACH Background, una debajo de otra, "
                                     "con su onda sobre los compases de Ableton, su rol y su estado. En los dobles, la línea azul es la guía, para comparar. "
                                     "CAPTURAR TODAS prepara todos los DOBLES a la vez: PLAY a la canción y STOP al final, y se alinean todos solos. "
                                     "ALINEAR TODAS vuelve a alinear los que ya tienen captura. Rueda: zoom; Shift + rueda: a los lados; "
                                     "rueda sobre los nombres: ver más pistas. VOLVER A ESTA PISTA cierra la vista.") },
                { u8 ("ESTADO"), u8 ("La pantallita te dice qué está pasando y qué hacer después.") },
            } },
            { u8 ("ALINEACIÓN"), {
                { u8 ("Estirado"), u8 ("Siempre suave: cuando el plugin alarga o acorta tu voz usa un estirado espectral de alta calidad (la misma familia de método que Complex Pro de Ableton), para que no suene digital. No hay que elegir nada.") },
                { u8 ("FUERZA"), u8 ("Cuánto se acerca tu voz a la guía. 100 %: igualita. 70 a 90 %: más natural, conserva un poco de tu interpretación.") },
                { u8 ("FLEXIBILIDAD"), u8 ("Alto: sigue cada detalle de la guía (sílabas, consonantes). Bajo: solo mueve las palabras enteras, suena más natural.") },
                { u8 ("ESCUCHAR ALINEADA"), u8 ("Encendido: escuchas la voz alineada. Apagado: escuchas tu voz original, para comparar.") },
            } },
            { u8 ("SALIDA"), {
                { u8 ("VOLUMEN"), u8 ("Volumen final del plugin.") },
                { u8 ("VOZ ALINEADA (el cuadro)"), u8 ("Cuando la voz está alineada, arrastra este cuadro a una pista de audio de Ableton y suéltalo en el compás 1: "
                                                   "es la voz alineada ya grabada en un WAV. Un clic la muestra en el Finder.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño (50 % a 200 %). El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
