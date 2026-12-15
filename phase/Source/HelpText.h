// What every control of LACH Phase does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent phaseHelp()
{
    using lach::u8;
    return {
        "LACH PHASE",
        u8 ("Ponlo al final del máster. Mide si la izquierda y la derecha están en fase, por separado en graves, medios y agudos, "
            "te dibuja la imagen estéreo y te dice en palabras qué arreglar. No cambia nada del sonido."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último movimiento de perillas. Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Volumen que sale del plugin (el mismo que entra). Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Imagen estéreo (la pantalla redonda)"), {
                { u8 ("Hacia arriba (MONO)"), u8 ("Lo que suena igual en los dos lados se dibuja como una línea vertical. Así deben verse los graves.") },
                { u8 ("Hacia la L o la R"), u8 ("Lo que está cargado a un lado se inclina hacia ese lado.") },
                { u8 ("Hacia los costados (FUERA DE FASE)"), u8 ("Lo que se cancela al escuchar en mono se abre hacia los lados. Una mancha redonda es normal en reverbs y agudos; "
                                                             "en los graves es un problema.") },
                { u8 ("Colores"), u8 ("Ámbar: graves. Verde: medios. Azul: agudos.") },
                { u8 ("Tamaño"), u8 ("La imagen se ajusta sola al volumen, para que siempre llene la pantalla.") },
            } },
            { u8 ("Las tres bandas (GRAVES, MEDIOS, AGUDOS)"), {
                { u8 ("Barra y número grande"), u8 ("La correlación de fase de esa banda. +1: igual en los dos lados (perfecto en mono). 0: muy ancho. "
                                                    "Negativo: se cancela en mono. La barra se pinta verde, amarilla o roja según lo que es sano para esa banda "
                                                    "(los graves deben estar casi en +1; los agudos pueden ser más anchos).") },
                { u8 ("Rayita en la barra"), u8 ("El valor más bajo de los últimos segundos, para que no se te escape un bajón rápido.") },
                { u8 ("Línea de abajo"), u8 ("Lo que hizo la correlación en los últimos 10 segundos.") },
                { u8 ("Luz al lado del nombre"), u8 ("Verde: bien. Amarilla: revisa. Roja: hay un problema de fase.") },
                { u8 ("EN MONO"), u8 ("Cuántos dB pierde esa banda cuando la canción suena en mono (celular, club, parlante bluetooth). 0 dB: no pierde nada.") },
                { u8 ("ANCHO"), u8 ("Qué tanto de esa banda está en los lados. 0 %: todo al centro. 100 %: todo en los lados.") },
                { u8 ("L / R"), u8 ("Cuántos dB más hay a la izquierda (+) o a la derecha (−).") },
                { u8 ("Clic en una banda"), u8 ("La imagen estéreo muestra solo esa banda. Otro clic vuelve a mostrar las tres.") },
            } },
            { u8 ("Abajo"), {
                { u8 ("CORRELACIÓN TOTAL"), u8 ("La correlación de toda la mezcla junta, como la de los medidores normales.") },
                { u8 ("CORTE GRAVES"), u8 ("Dónde terminan los graves y empiezan los medios (150 Hz de fábrica). Doble clic: vuelve a 150 Hz.") },
                { u8 ("CORTE AGUDOS"), u8 ("Dónde terminan los medios y empiezan los agudos (4 kHz de fábrica). Doble clic: vuelve a 4 kHz.") },
                { u8 ("RESPUESTA"), u8 ("Qué tan rápido se mueven los medidores. Corto: ves cada golpe. Largo: ves el promedio, más tranquilo. Doble clic: 0,8 s.") },
                { u8 ("CONSEJOS"), u8 ("Lo que el plugin ve y cómo arreglarlo, lo más grave primero: graves abiertos, algo con la polaridad al revés, "
                                       "un lado que llega tarde (y cuántos milisegundos moverlo), bandas cargadas a un lado. Se actualizan solos cada segundo.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Tamaño"), u8 ("Arrastra la esquina de abajo a la derecha para agrandar o achicar el plugin.") },
            } },
        }
    };
}
