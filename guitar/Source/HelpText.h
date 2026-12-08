// What every control of LACH Guitar Polish does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent guitarPolishHelp()
{
    using lach::u8;
    return {
        "LACH GUITAR POLISH",
        u8 ("Pule tu guitarra después del amplificador: EQ inteligente con tu propia curva, compresor funk, cinta y cuarto. "
            "Ponlo después del amp (o del simulador) en la pista de guitarra."),
        {
            { u8 ("Arriba"), {
                { u8 ("Presets  <  nombre  >"), u8 ("Las flechas pasan al preset anterior o siguiente. Clic en el nombre: la lista completa.") },
                { u8 ("Guardar (disquete)"), u8 ("Guarda tu propio preset con el nombre que quieras.") },
                { u8 ("DESHACER / REHACER (flechas)"), u8 ("Deshacen o rehacen el último cambio. Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("VU L / R"), u8 ("Las agujas muestran el volumen que sale del plugin; la lucecita se prende en los picos.") },
                { u8 ("Medidor de LEDs"), u8 ("Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz de clip queda encendida si se pasó; haz clic en el medidor para apagarla.") },
                { u8 ("SALIDA"), u8 ("Volumen de salida del plugin.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("EQ (el EQ inteligente)"), {
                { u8 ("Botón de encendido"), u8 ("Prende o apaga el EQ.") },
                { u8 ("Pantalla de la curva"), u8 ("Tu curva de EQ en vivo. Los puntos se arrastran hacia arriba o abajo. Las bajadas se mueven solas cuando una zona suena de más: "
                                                    "ese es el EQ inteligente. Doble clic en un punto: vuelve a tu curva.") },
                { u8 ("CUERPO"), u8 ("El corte en 250 Hz (el barro, lo retumbón). Centro: tu curva. Derecha: corta más. Izquierda: no corta.") },
                { u8 ("MEDIOS"), u8 ("El corte en 700 Hz (lo nasal, a caja de cartón). Centro: tu curva.") },
                { u8 ("FILO"), u8 ("Los cortes en 2.5 kHz y 4 a 4.5 kHz (lo que pica y lastima el oído). Centro: tu curva.") },
                { u8 ("BRILLO"), u8 ("El brillo tipo amplificador Fender en 7 kHz y el corte de todo lo de arriba de 10 kHz. Derecha: más brillante. Izquierda: más oscuro.") },
            } },
            { u8 ("COMP (compresor funk)"), {
                { u8 ("Botón de encendido"), u8 ("Prende o apaga el compresor.") },
                { u8 ("Aguja GR"), u8 ("Cuánto está bajando el compresor en este momento.") },
                { u8 ("COMP"), u8 ("Cuánto aprieta. 0: apagado. Más: más sustain y más \"squish\".") },
                { u8 ("ATAQUE"), u8 ("Qué tan rápido agarra. Lento (derecha): deja pasar el golpe de la púa, más funk. Rápido: más parejo.") },
                { u8 ("RELEASE"), u8 ("Qué tan rápido suelta. Lento: más sustain y bombeo.") },
                { u8 ("NIVEL"), u8 ("Volumen después del compresor (ya sube solo lo que baja; aquí lo ajustas).") },
            } },
            { u8 ("CINTA"), {
                { u8 ("Botón de encendido"), u8 ("Prende o apaga la cinta.") },
                { u8 ("Pantalla de la cinta"), u8 ("Solo para ver: los carretes giran mientras la canción está en Play.") },
                { u8 ("CINTA"), u8 ("Cuánta cinta: de un toque suave hasta muy saturada, con más graves y un agudo más dulce. El volumen se mantiene igual. 0: apagado.") },
                { u8 ("WOW"), u8 ("Cuánto se desafina como una cinta vieja (wow y flutter). Funciona aunque CINTA esté en 0. 0: nada, 100 %: muy desafinado.") },
                { u8 ("VELOCIDAD"), u8 ("Qué tan rápido se mueve el WOW: izquierda lento (ondulado), derecha rápido (temblor). Se puede automatizar en Live.") },
            } },
            { u8 ("CUARTO"), {
                { u8 ("Botón de encendido"), u8 ("Prende o apaga el cuarto.") },
                { u8 ("Pantalla del cuarto"), u8 ("El cuarto donde suena tu guitarra. Clic en la flecha izquierda o derecha para cambiar de cuarto: "
                                                   "ESTUDIO A (madera grande), ESTUDIO B (más pequeño), CABINA (seca), PIEDRA.") },
                { u8 ("CUARTO"), u8 ("Cuánto cuarto se oye (seco o mojado). 0: apagado.") },
                { u8 ("DISTANCIA"), u8 ("El micrófono cerca (izquierda) o lejos (derecha) del amplificador.") },
                { u8 ("COLA"), u8 ("Qué tan larga es la cola del cuarto.") },
            } },
            { u8 ("Abajo"), {
                { u8 ("Cadena (EQ · COMP · CINTA · CUARTO)"), u8 ("El orden en que pasa tu guitarra. Arrastra un módulo encima de otro para cambiarlos de lugar.") },
                { u8 ("LOW CUT"), u8 ("Quita los graves de abajo (después de la cinta, antes del cuarto). De fábrica 90 Hz. Todo a la izquierda: apagado.") },
                { u8 ("HIGH CUT"), u8 ("Quita los agudos de arriba (después de la cinta, antes del cuarto). De fábrica 10 kHz. Todo a la derecha: apagado.") },
                { u8 ("ENTRADA"), u8 ("Cuánta señal le entra al plugin. Más entrada = el compresor y la cinta trabajan más. Doble clic: 0 dB.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
