// What every control of LACH Vista does, for the help panel (click the plugin's name).
// Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent vistaHelp()
{
    using lach::u8;
    return {
        "LACH VISTA",
        u8 ("Tu pantalla de medición de estudio. Ponlo al final del máster: mide el volumen como lo miden Spotify, Apple Music, YouTube y la TV "
            "(LUFS, estándar EBU R128 / BS.1770), el pico real (True Peak), el espectro y la imagen estéreo, y te dice en palabras qué arreglar. "
            "No cambia nada del sonido."),
        {
            { u8 ("Arriba"), {
                { u8 ("PAUSA"), u8 ("Congela la medición para leer los números con calma. El sonido sigue pasando. Otro clic: sigue midiendo.") },
                { u8 ("REINICIAR"), u8 ("Borra todo lo medido (integrado, máximos, LRA, historia) y empieza de cero. Dale antes de poner la canción desde el principio.") },
                { u8 ("GUARDAR"), u8 ("Guarda la medición en un archivo .csv (se abre en Excel o Numbers): el resumen y el volumen de cada segundo.") },
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio (tiempo de la gráfica, forma del espectro, referencia del vúmetro). Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Volumen que sale del plugin (el mismo que entra). Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
                { u8 ("Tamaño"), u8 ("Arrastra la esquina de abajo a la derecha para hacer la ventana más grande o más pequeña.") },
            } },
            { u8 ("Columna izquierda: los números"), {
                { u8 ("Integrado (número grande)"), u8 ("El volumen promedio de toda la canción, en LUFS. Es el número que miran las plataformas. "
                                                         "El objetivo es −14 LUFS y máximo −1 dBTP (el de Spotify, YouTube, Tidal y Amazon). Verde: en el objetivo. Amarillo: un poco alto. Rojo: muy alto. Azul: bajo. Debajo te dice cuántos dB te faltan o te sobran.") },
                { u8 ("Corto · 3 s"), u8 ("El volumen de los últimos 3 segundos. Sirve para comparar partes (verso contra coro).") },
                { u8 ("Momentáneo"), u8 ("El volumen de este instante (0,4 segundos). Se mueve con cada golpe.") },
                { u8 ("Rango dinámico (LRA)"), u8 ("Cuánto cambia el volumen entre las partes suaves y las fuertes, en LU. Pop y EDM: 3 a 7. Rock y acústico: 6 a 12. Muy alto: las partes suaves se pierden en el carro.") },
                { u8 ("True Peak máximo"), u8 ("El pico más alto de la canción, medido entre muestras (4 veces más fino), en dBTP. Las plataformas piden máximo −1 (Spotify −2 si tu canción está más fuerte que −14). En rojo si te pasas.") },
                { u8 ("Pico \xe2\x86\x94 volumen (PLR)"), u8 ("La distancia entre el pico máximo y el volumen integrado. Mucho menos de 8 dB: la mezcla está aplastada por el limitador. Más de 10: con golpe.") },
                { u8 ("Corto máximo / Momentáneo máximo"), u8 ("Lo más fuerte que llegó la canción en 3 segundos y en un instante.") },
                { u8 ("Tiempo medido"), u8 ("Cuánto lleva midiendo. El integrado es confiable después de unos 10 segundos; lo ideal es la canción completa.") },
                { u8 ("Vúmetro L y R"), u8 ("El volumen de cada lado con la velocidad de un VU clásico (300 ms): muestra el cuerpo del sonido, no los picos. "
                                            "Azul: normal. Dorado: cerca de 0. Rojo: arriba de 0. La rayita marca lo más alto de los últimos segundos y el número es el valor exacto.") },
                { u8 ("0 VU = −18 / −14 / −10"), u8 ("A cuántos dBFS marca 0 el vúmetro. −18: lo clásico para grabar y mezclar. −14 o −10: para un máster fuerte, así la aguja no se queda pegada arriba.") },
                { u8 ("Consejos (recuadro de abajo)"), u8 ("Lo más importante que deberías arreglar, en palabras. Rojo: problema. Dorado: revisa. Verde: todo bien.") },
            } },
            { u8 ("Historia de volumen"), {
                { u8 ("Línea dorada"), u8 ("El volumen corto (3 s) a lo largo del tiempo. Lo más nuevo está a la derecha.") },
                { u8 ("Línea gris"), u8 ("El volumen momentáneo (cada golpe).") },
                { u8 ("Franja verde punteada"), u8 ("El objetivo de −14 LUFS. Lo ideal es que la línea dorada pase por ahí en los coros.") },
                { u8 ("Barrita M (izquierda)"), u8 ("El volumen de este instante, con el color del objetivo.") },
                { u8 ("1 min / 5 min / Canción"), u8 ("Cuánto tiempo ves: el último minuto, los últimos 5 minutos o todo desde que empezó a medir.") },
            } },
            { u8 ("Espectro"), {
                { u8 ("Barras"), u8 ("31 bandas de tercio de octava, de 20 Hz a 20 kHz. La rayita encima de cada barra es el máximo reciente. 0 dB arriba.") },
                { u8 ("Barras / Curva"), u8 ("Escoge si lo ves como barras o como una curva.") },
                { u8 ("Mono / L/R / Todo"), u8 ("Mono: la suma de los dos lados. L/R: cada lado por separado (L azul, R dorado), para ver si un lado tiene más graves o más brillo. "
                                           "Todo: las tres a la vez, la suma en barras (o curva) y encima las líneas de L y R.") },
            } },
            { u8 ("Imagen estéreo"), {
                { u8 ("La nube"), u8 ("Tu mezcla dibujada en estéreo. Arriba (MONO) es el centro. Hacia la L o la R: cargado a ese lado.") },
                { u8 ("Abanico azul"), u8 ("Se abre según lo ancho de la mezcla y se inclina hacia el lado que suena más fuerte. Lo que cae adentro se pinta azul. "
                                           "Las líneas punteadas marcan lo más ancho que llegó en los últimos segundos.") },
                { u8 ("Puntos rojos y zonas rojizas"), u8 ("Lo que está fuera de fase (se cancela cuando se escucha en mono) se pinta de rojo, en las zonas de los lados. Si no ves rojo, vas bien.") },
                { u8 ("Ancho"), u8 ("Qué tan abierto está el abanico. 0 %: mono. 100 %: muy ancho. Más de 100 %: ya se está yendo fuera de fase.") },
                { u8 ("Fase"), u8 ("Cuánto de la mezcla está fuera de fase. Debe estar en 0 %.") },
                { u8 ("Bal."), u8 ("Qué lado suena más fuerte y por cuántos dB. Lo normal: casi en el centro.") },
            } },
            { u8 ("Abajo a la derecha"), {
                { u8 ("Correlación"), u8 ("+1: igual en los dos lados (mono). 0: muy ancho. Negativo (rojo): se cancela en mono. Una mezcla sana anda entre +0,3 y +0,9.") },
                { u8 ("Balance L \xe2\x86\x94 R"), u8 ("Qué lado suena más fuerte, en dB.") },
                { u8 ("Mid \xe2\x86\x94 Side"), u8 ("Cuánto suenan los lados (side) frente al centro (mid). A la izquierda: mezcla angosta. En el centro o a la derecha: muy abierta.") },
                { u8 ("Pico real (dBTP)"), u8 ("El True Peak de cada lado en este momento. La rayita y el número marcan el más alto de los últimos segundos (en rojo si pasa el máximo del objetivo).") },
            } },
        }
    };
}
