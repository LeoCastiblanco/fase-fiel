// What every control of LACH Drum Level does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent drumLevelHelp()
{
    using lach::u8;
    return {
        "LACH DRUM LEVEL",
        u8 ("Empareja el volumen de cada golpe de batería (bombo, caja, toms), golpe por golpe. Es solo volumen: no comprime ni cambia el sonido. "
            "Las ghost notes y el sangrado de otros tambores se dejan igual. Funciona en vivo mientras suena la canción."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas. Deshacen o rehacen el último cambio. Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("NIVEL DE SALIDA (L / R)"), u8 ("Volumen que sale del plugin: verde bien, amarillo fuerte, rojo casi al tope. "
                                                       "La luz CLIP se prende si se pasó de 0 dB. Haz clic en el medidor para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
                { u8 ("Texto sobre la pantalla"), u8 ("Muestra el último golpe (su volumen y cuánto se le subió o bajó), cuántos golpes se nivelaron y cuántos se dejaron igual.") },
                { u8 ("COMPÁS"), u8 ("El compás de Ableton donde estás.") },
            } },
            { u8 ("GOLPES (la pantalla)"), {
                { u8 ("Línea blanca"), u8 ("La batería como entra.") },
                { u8 ("Azul"), u8 ("Como sale, con cada golpe al mismo nivel.") },
                { u8 ("Línea verde (NIVEL)"), u8 ("Adonde llegan los golpes. Arrástrala hacia arriba o abajo (es la perilla NIVEL).") },
                { u8 ("Línea rosada (UMBRAL)"), u8 ("Los golpes más suaves que esta línea (ghost notes) se dejan igual. Arrástrala hacia arriba o abajo (es la perilla UMBRAL).") },
                { u8 ("VOLUMEN QUE RECIBE CADA GOLPE"), u8 ("La franja de abajo: cuánto se le sube (+) o se le baja (−) a cada golpe, de −24 a +24 dB.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor, un paso por cada clic de la rueda. En el trackpad, pellizca.") },
                { u8 ("Shift + rueda o arrastrar de lado"), u8 ("Te mueves por la canción.") },
                { u8 ("Doble clic"), u8 ("Hace zoom; otro doble clic vuelve a la vista normal siguiendo la canción. Al darle PLAY vuelve a seguir la canción.") },
            } },
            { u8 ("CAPTURA"), {
                { u8 ("CAPTURAR / DETENER"), u8 ("Pulsa CAPTURAR y dale PLAY: graba la batería nivelada. Al dar STOP queda lista para arrastrarla a tu proyecto. "
                                                 "También funciona con Freeze.") },
                { u8 ("BORRAR"), u8 ("Borra la captura para empezar de nuevo.") },
                { u8 ("ESTADO"), u8 ("La pantallita te dice qué está pasando y qué hacer después.") },
            } },
            { u8 ("NIVELADO"), {
                { u8 ("NIVEL"), u8 ("Solo con NIVEL AUTO apagado: adónde llega cada golpe (su pico).") },
                { u8 ("UMBRAL"), u8 ("Los golpes más suaves que esto (ghost notes, sangrado de otros tambores) no se tocan. Súbelo si quieres que las ghost notes se queden suaves.") },
                { u8 ("CUÁNTO"), u8 ("100 %: todos los golpes exactamente iguales. Menos: se emparejan solo un poco y queda algo de la dinámica.") },
                { u8 ("RANGO"), u8 ("Lo máximo que se le sube o se le baja a un golpe.") },
            } },
            { u8 ("SALIDA"), {
                { u8 ("NIVEL AUTO"), u8 ("Encendido: los golpes suaves suben hasta el nivel de los golpes fuertes, y los fuertes casi no se tocan. "
                                         "Apagado: todos los golpes van a la perilla NIVEL.") },
                { u8 ("ESCUCHAR ORIGINAL"), u8 ("Escuchas la batería sin nivelar (con el mismo retardo) para comparar.") },
                { u8 ("BATERÍA NIVELADA (el cuadro)"), u8 ("Después de capturar, arrastra este cuadro a una pista de audio de Ableton y suéltalo en el compás 1: "
                                                   "es la batería nivelada ya grabada en un WAV. Un clic la muestra en el Finder.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
