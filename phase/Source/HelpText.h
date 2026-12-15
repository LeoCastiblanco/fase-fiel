// What every control of LACH Phase does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent phaseHelp()
{
    using lach::u8;
    return {
        "LACH PHASE PRISM",
        u8 ("Ponlo al final del máster. Mide si la izquierda y la derecha están en fase, por separado en cinco bandas (de los subs a los agudos), "
            "te dibuja la imagen estéreo, te dice en palabras qué arreglar y trae los arreglos (MONO, ANCHO y polaridad). Mientras no actives un arreglo, no cambia nada del sonido."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio (perillas, MONO, ANCHO, polaridad). Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Volumen que sale del plugin (el mismo que entra). Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Imagen estéreo (la pantalla redonda)"), {
                { u8 ("Hacia arriba (MONO)"), u8 ("Lo que suena igual en los dos lados se dibuja como una línea vertical. Así deben verse los subs.") },
                { u8 ("Hacia la L o la R"), u8 ("Lo que está cargado a un lado se inclina hacia ese lado.") },
                { u8 ("Hacia los costados (FUERA DE FASE)"), u8 ("Lo que se cancela al escuchar en mono se abre hacia los lados. Una mancha redonda es normal en reverbs y agudos; "
                                                             "en los subs es un problema.") },
                { u8 ("Puntos rojos"), u8 ("Lo que está fuera de fase y se cancela en mono se pinta de rojo, en la banda que tenga problema. "
                                           "Las dos zonas rojizas a los lados son la zona fuera de fase. Si no ves rojo, vas bien.") },
                { u8 ("Colores"), u8 ("Azul oscuro: subs. Azul claro: medios bajos. Verde: medios. Dorado: medios altos. Lila: agudos.") },
                { u8 ("Tamaño"), u8 ("La imagen se ajusta sola al volumen, para que siempre llene la pantalla.") },
            } },
            { u8 ("Gráfica grande (arriba a la derecha)"), {
                { u8 ("Líneas de colores"), u8 ("La correlación de cada banda en los últimos 15 segundos. Arriba (+1): en fase. Abajo (−1): se cancela en mono.") },
                { u8 ("Puntas rojas desde arriba"), u8 ("Los momentos en que alguna banda tuvo problemas de fase. Entre más larga la punta, peor.") },
                { u8 ("Todas / Subs / M. bajos / Medios / M. altos / Agudos"), u8 ("Escoge qué banda ves en la gráfica y en la imagen estéreo. Todas: las cinco juntas.") },
            } },
            { u8 ("Las cinco bandas (tarjetas)"), {
                { u8 ("Subs, Medios bajos, Medios, Medios altos, Agudos"), u8 ("La mezcla partida en cinco. De fábrica: hasta 80 Hz, 80-300 Hz, 300 Hz-2 kHz, 2-6 kHz y desde 6 kHz.") },
                { u8 ("Número grande y barrita"), u8 ("La correlación de fase de esa banda. +1: igual en los dos lados (perfecto en mono). 0: muy ancho. "
                                                  "Negativo: se cancela en mono. Verde, amarillo o rojo según lo que es sano para esa banda "
                                                  "(los subs deben estar casi en +1; los agudos pueden ser más anchos).") },
                { u8 ("Puntico de color"), u8 ("Verde: bien. Amarillo: revisa. Rojo: hay un problema de fase.") },
                { u8 ("En mono"), u8 ("Cuántos dB pierde esa banda cuando la canción suena en mono (celular, club, parlante bluetooth). 0 dB: no pierde nada.") },
                { u8 ("Ancho"), u8 ("Qué tanto de esa banda está en los lados. 0 %: todo al centro. 100 %: todo en los lados.") },
                { u8 ("L / R"), u8 ("Cuántos dB más hay a la izquierda (+) o a la derecha (−).") },
                { u8 ("Clic en una tarjeta"), u8 ("Muestra solo esa banda en la imagen y en la gráfica. Otro clic vuelve a mostrar todas.") },
            } },
            { u8 ("Arreglos (cambian el sonido, vienen apagados)"), {
                { u8 ("ARREGLO: barra de Ancho"), u8 ("Abre o cierra esa banda. 100 %: como viene (no toca nada). Menos: más al centro; 0 % es mono. "
                                                      "Más de 100 %: más abierta. Doble clic: 100 %.") },
                { u8 ("MONO"), u8 ("Pone esa banda en mono: lo mismo a la izquierda y a la derecha. El arreglo clásico para subs y medios bajos abiertos.") },
                { u8 ("SOLO"), u8 ("Escuchas solo esa banda (puedes prender varias a la vez) para oír qué está pasando ahí. "
                                   "Mientras haya un SOLO prendido, CONSEJOS muestra SOLO ACTIVO: apágalo antes de exportar la canción.") },
                { u8 ("FASE LINEAL"), u8 ("Hace ANCHO, MONO y SOLO con filtros de fase lineal: no mueven la fase en ninguna frecuencia, como los plugins de gama alta. "
                                          "A cambio agrega unos 85 ms de retraso, que Ableton compensa solo (no lo uses mientras grabas). Apagado: filtros normales, sin retraso.") },
                { u8 ("Ø L / Ø R (arriba)"), u8 ("Invierten la polaridad del lado izquierdo o del derecho. Solo si los consejos dicen que un lado está al revés.") },
                { u8 ("ARREGLOS ACTIVOS"), u8 ("Aparece en CONSEJOS cuando algún arreglo está cambiando el sonido. Con todo apagado el sonido sale exactamente igual que entra.") },
                { u8 ("Lo que ves"), u8 ("Los medidores muestran el sonido ya arreglado, para que veas el arreglo funcionando.") },
            } },
            { u8 ("Abajo a la izquierda"), {
                { u8 ("CORRELACIÓN TOTAL"), u8 ("La correlación de toda la mezcla junta, como la de los medidores normales.") },
                { u8 ("Fin Subs, Fin M.Bajos, Fin Medios, Fin M.Altos"), u8 ("Dónde termina cada banda (80 Hz, 300 Hz, 2 kHz y 6 kHz de fábrica). Doble clic: vuelve al de fábrica.") },
                { u8 ("Respuesta"), u8 ("Qué tan rápido se mueven los medidores. Corto: ves cada golpe. Largo: ves el promedio, más tranquilo. Doble clic: 0,8 s.") },
            } },
            { u8 ("Consejos"), {
                { u8 ("CONSEJOS"), u8 ("Lo que el plugin ve y cómo arreglarlo, lo más grave primero: bandas abiertas o en contrafase, un lado con la polaridad al revés, "
                                       "un lado que llega tarde (y cuántos milisegundos moverlo), bandas cargadas a un lado. Se actualizan solos cada segundo.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Tamaño"), u8 ("Arrastra la esquina de abajo a la derecha para agrandar o achicar el plugin.") },
            } },
        }
    };
}
