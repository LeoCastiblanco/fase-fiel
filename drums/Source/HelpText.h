// What every control of LACH Drums does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent drumsHelp()
{
    using lach::u8;
    return {
        "LACH DRUMS",
        u8 ("Cuadra la batería a la grilla con TODAS las pistas a la vez y con los mismos cortes, así nunca se pierde la fase entre micrófonos. "
            "Pon LACH Drums en cada pista de batería, dale PLAY a la parte y luego ALINEAR."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio: ALINEAR, CUÁNTO, la grilla o un golpe movido a mano.") },
                { u8 ("SALIDA (medidor L / R)"), u8 ("Volumen que sale del plugin: verde bien, amarillo fuerte, rojo casi al tope. "
                                                     "La luz CLIP se prende roja si algo pasó de 0 dB. Haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Pistas (la pantalla grande)"), {
                { u8 ("Luz de arriba"), u8 ("Dice en qué paso vas, por ejemplo GRABADO, SIN ALINEAR.") },
                { u8 ("Ondas"), u8 ("Cada fila es una pista de batería que tiene LACH Drums. En verde, el audio ya alineado, para que se vea qué cambió el plugin.") },
                { u8 ("GUÍA / SIGUE (en cada fila)"), u8 ("Haz clic para cambiar el modo de esa pista. GUÍA: esa pista dice dónde están los golpes (bombo, caja). "
                                                          "SIGUE: se mueve igual que las GUÍA (overheads, room, toms).") },
                { u8 ("Nombre de la pista"), u8 ("Doble clic para ponerle otro nombre. Enter para guardarlo.") },
                { u8 ("Flechitas"), u8 ("Marcan cada golpe que se va a mover. Arrastra una flechita para mover ese golpe a mano: todas las pistas lo siguen. "
                                        "Con Cmd apretado se mueve libre, sin pegarse a la grilla. Doble clic en la flechita: vuelve a automático.") },
                { u8 ("Rueda del mouse sobre la onda (o Cmd + rueda)"), u8 ("Zoom donde está el cursor, un paso por cada clic de la rueda. En el trackpad, pellizca.") },
                { u8 ("Shift + rueda"), u8 ("Te mueves hacia los lados.") },
                { u8 ("Rueda sobre los nombres (o Alt + rueda)"), u8 ("Sube o baja la lista de pistas, si hay muchas.") },
                { u8 ("Arrastrar la onda"), u8 ("Te mueves por la canción.") },
                { u8 ("Doble clic en un espacio vacío"), u8 ("Hace zoom; otro doble clic vuelve a ver 2 compases siguiendo la canción. Al darle PLAY vuelve a seguir la canción.") },
            } },
            { u8 ("FASE EN VIVO (a la derecha)"), {
                { u8 ("Barras de cada pista"), u8 ("Muestran la fase de cada pista contra la REF (la pista de referencia), de −1 a +1. "
                                                   "El relleno es cómo está ahora y el marco es la grabación original: si coinciden, la fase no cambió.") },
                { u8 ("REF / ✓ / !"), u8 ("REF es la pista de referencia. ✓ quiere decir que esa pista sigue en fase. ! quiere decir que hay que revisarla.") },
                { u8 ("TODO EN FASE / REVISAR"), u8 ("Resumen: verde si todas las pistas siguen en fase, rojo si alguna cambió. "
                                                     "ESPERANDO AUDIO quiere decir que todavía no suena nada.") },
            } },
            { u8 ("Abajo"), {
                { u8 ("CUÁNTO"), u8 ("100 %: los golpes quedan pegados a la grilla. Menos: se acercan a la grilla pero conservan parte del groove. "
                                     "La pantallita al lado muestra el valor.") },
                { u8 ("ALINEAR"), u8 ("Alinea TODAS las pistas a la vez, con los mismos cortes: la batería queda en fase. "
                                      "Antes dale PLAY a la parte que quieres alinear.") },
                { u8 ("Pantallita de estado"), u8 ("Te dice qué está pasando y qué hacer (por ejemplo DALE PLAY Y LUEGO ALINEAR, o si no llega el tempo de Ableton).") },
                { u8 ("ESTA PISTA: GUÍA / SIGUE"), u8 ("Lo mismo que el botón de la fila, para la pista donde tienes abierto el plugin.") },
                { u8 ("GRILLA: 1/4  1/8  1/16  1/32"), u8 ("A qué figura se pegan los golpes: negras, corcheas, semicorcheas o fusas.") },
                { u8 ("RECTO / TRESILLO / AUTO"), u8 ("RECTO: grilla normal. TRESILLO: 3 en el tiempo de 2. "
                                                      "AUTO: decide en cada tiempo si se tocó recto o en tresillo (para música que mezcla los dos).") },
                { u8 ("EXPORTAR WAVS"), u8 ("Guarda cada pista ya alineada como WAV (empiezan en el compás 1) en Música / LACH Drums.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
            } },
        }
    };
}
