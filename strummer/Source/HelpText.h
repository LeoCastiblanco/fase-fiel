// What every control of LACH Strummer does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
// Synth/MIDI terms stay in English, as LEO asked.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent strummerHelp()
{
    using lach::u8;
    return {
        "LACH STRUMMER",
        u8 ("Rasguea los acordes: cuando le llega un acorde por MIDI (de tu teclado o de un clip), suelta las notas una tras otra, "
            "como una mano rasgueando, y se las manda a tu instrumento (piano, órgano, Arturia, guitarra de Native Instruments, el que sea). "
            "Va ANTES del instrumento. En Ableton: pon LACH Strummer en una pista MIDI; en otra pista pon tu instrumento, en \"MIDI From\" "
            "elige la pista de LACH Strummer y en Monitor pon \"In\"."),
        {
            { u8 ("Arriba"), {
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas. Deshacen o rehacen el último cambio.") },
                { u8 ("ACTIVO"), u8 ("Prendido: rasguea. Apagado: las notas pasan tal cual, sin cambios (para comparar).") },
                { u8 ("MIDI OUT VELOCITY"), u8 ("Muestra qué tan fuerte salen las notas (velocity). Verde: suave o normal. Amarillo: fuerte. Rojo: casi al máximo. "
                                                "La luz 127 se queda encendida si alguna nota salió al máximo; haz clic para apagarla. "
                                                "Como este plugin no suena por sí solo, no mide audio sino la fuerza de las notas MIDI.") },
            } },
            { u8 ("NOTAS (la pantalla)"), {
                { u8 ("Las barras"), u8 ("Cada barra es una nota del último acorde que tocaste (las teclas de la izquierda dicen cuál; grave abajo, agudo arriba). "
                                         "Donde empieza la barra es cuándo sale esa nota, en milisegundos. Más clara = más suave. "
                                         "La línea punteada sigue el rasgueo. Antes de tocar muestra un acorde de ejemplo.") },
                { u8 ("Círculo con flecha"), u8 ("Dice si el último rasgueo fue UP (de grave a agudo) o DOWN (de agudo a grave).") },
            } },
            { u8 ("DIRECTION"), {
                { "UP", u8 ("Primero la nota más grave y sube hasta la más aguda.") },
                { "DOWN", u8 ("Primero la nota más aguda y baja hasta la más grave.") },
                { "ALTERNATE", u8 ("Un acorde UP, el siguiente DOWN, y así: uno y uno.") },
                { "GROOVE", u8 ("Según dónde cae el acorde en el compás: en el tiempo va UP, en el contratiempo (el \"y\") va DOWN. "
                                "Funciona con el DAW en play; con el DAW parado va siempre UP.") },
                { "RANDOM", u8 ("Cada acorde escoge UP o DOWN al azar.") },
                { u8 ("SOLO ACORDES"), u8 ("Prendido: si tocas una nota sola (una melodía, un bajo) pasa igual, sin rasgueo ni cambios de fuerza. "
                                            "Apagado: las notas sueltas también reciben VELOCITY y HUMANIZE.") },
            } },
            { u8 ("FEEL"), {
                { "SPEED", u8 ("Cuánto dura el rasgueo, desde la primera hasta la última nota. 0 ms = todas juntas (sin rasgueo). "
                               "20 a 60 ms suena natural; más largo suena a arpa. Doble clic: vuelve a 40 ms.") },
                { "MS / SYNC", u8 ("MS: SPEED en milisegundos. SYNC: SPEED en figuras al tempo de tu DAW (1/64, 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4), "
                                   "así el rasgueo cambia solo si cambias el tempo.") },
                { "CURVE", u8 ("Cómo se reparten las notas. 0 = parejas. Hacia + el rasgueo arranca despacio y acelera. "
                               "Hacia − arranca rápido y frena al final. Doble clic: 0.") },
                { "VELOCITY", u8 ("Cambia la fuerza a lo largo del rasgueo. Hacia − las últimas notas suenan más suaves (como una mano que pierde fuerza). "
                                  "Hacia + las últimas suenan más fuertes. 0 = cada nota con su fuerza original. Doble clic: 0.") },
                { "HUMANIZE", u8 ("Pequeñas variaciones al azar en el tiempo y la fuerza de cada nota, para que no suene a máquina. 0 = exacto.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para mover. Doble clic: valor inicial.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Tamaño"), u8 ("Arrastra la esquina de abajo a la derecha para agrandar o achicar el plugin. Se acuerda del tamaño.") },
            } },
        }
    };
}
