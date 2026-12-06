// What every control of LACH Sound Replacement does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent soundReplacementHelp()
{
    using lach::u8;
    return {
        "LACH SOUND REPLACEMENT",
        u8 ("Reemplaza (o refuerza) tu bombo con un sample, golpe por golpe y siempre en fase con el original. "
            "Ponlo en la pista del bombo y dale play."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas redondas. Deshacen o rehacen el último cambio de perillas o botones.") },
                { u8 ("SALIDA (medidor)"), u8 ("Muestra el volumen que sale del plugin: verde bien, amarillo fuerte, rojo casi al tope. "
                                               "La luz CLIP se prende roja si la señal se pasó de 0 dB. Haz clic en el medidor para apagar la luz CLIP.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("KICK ORIGINAL (el detector)"), {
                { u8 ("Luz"), u8 ("Parpadea cada vez que se detecta un golpe de bombo.") },
                { u8 ("ON"), u8 ("Prende o apaga el reemplazo. Apagado, solo pasa tu pista original.") },
                { u8 ("UMBRAL"), u8 ("Qué tan fuerte tiene que ser un golpe para que lo detecte. Hacia la izquierda agarra golpes más suaves (ghost notes); "
                                     "hacia la derecha solo los fuertes. Es la misma línea naranja de la pantalla.") },
                { u8 ("RETRIGGER"), u8 ("Tiempo mínimo entre dos golpes. Súbelo si te salen golpes dobles.") },
                { u8 ("LOW CUT"), u8 ("El detector ignora lo que está por debajo de esta frecuencia (retumbe, bajo, tom de piso). "
                                      "En 20 Hz está apagado. No cambia cómo suena el sample.") },
                { u8 ("HIGH CUT"), u8 ("El detector ignora lo que está por encima de esta frecuencia (caja, platos) para no confundirse. "
                                       "No cambia cómo suena el sample.") },
            } },
            { u8 ("KICK SAMPLE (el sonido nuevo)"), {
                { u8 ("CARGAR"), u8 ("Abre una ventana para elegir tu propio sample (WAV, AIFF, FLAC, MP3). "
                                     "También puedes arrastrar el archivo encima del plugin, desde el Finder o desde Ableton.") },
                { u8 ("INTERNO"), u8 ("Vuelve al bombo que trae el plugin.") },
                { u8 ("Nombre del sample"), u8 ("La pantallita muestra qué sample está sonando.") },
                { u8 ("FASE AUTO"), u8 ("Si tu sample está al revés (polaridad invertida) respecto al original, lo voltea solo para que sumen bien.") },
                { u8 ("DINÁMICA"), u8 ("100 %: cada golpe del sample suena tan fuerte como tu golpe original (los suaves suaves, los fuertes fuertes). "
                                       "0 %: todos los golpes suenan igual de fuertes.") },
                { u8 ("NIVEL"), u8 ("Volumen del sample.") },
                { u8 ("OFFSET"), u8 ("Corre el sample un poquito antes o después, a mano. Déjalo en 0 para fase perfecta.") },
            } },
            { u8 ("MEZCLA"), {
                { u8 ("WET / DRY"), u8 ("0 % (DRY): solo tu pista original. 100 % (WET): solo el sample. En medio: los dos juntos, siempre en fase.") },
                { u8 ("SALIDA"), u8 ("Volumen final del plugin.") },
            } },
            { u8 ("Pantalla (con el mouse)"), {
                { u8 ("Colores"), u8 ("Morado: tu bombo original. Verde: el sample. Línea blanca: lo que escucha el detector. "
                                      "Las líneas verdes con triangulitos marcan dónde arranca cada golpe del sample, para que veas que caen juntos.") },
                { u8 ("Arrastrar la línea naranja"), u8 ("Sube o baja el UMBRAL. Solo los golpes cuya línea blanca pasa por encima disparan el sample.") },
                { u8 ("Doble clic"), u8 ("Devuelve el UMBRAL a su valor inicial.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor, un paso por cada clic de la rueda. En el trackpad, pellizca.") },
                { u8 ("Shift + rueda"), u8 ("Mira hacia atrás o hacia adelante en el tiempo.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño (50 % a 200 %). El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
