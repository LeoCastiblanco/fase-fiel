// What every control of LACH Wall does, for the help panel (click the plugin's name).
// Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent wallHelp()
{
    using lach::u8;
    return {
        "LACH WALL",
        u8 ("Limitador de mastering. Ponlo de último en el máster: sube el volumen de la canción hasta el TECHO y nada pasa por encima, "
            "ni siquiera los picos entre muestras (true peak). Está hecho para sonar fuerte sin aplastar el golpe del bombo y la caja y sin ensuciar los graves."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio. Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Lo que sale del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla. Con LACH Wall nunca debería prenderse.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Pantalla grande"), {
                { u8 ("Gris"), u8 ("Lo que entra (ya con GANANCIA), los últimos 8 segundos.") },
                { u8 ("Azul"), u8 ("Lo que sale. Nunca pasa la línea punteada.") },
                { u8 ("Línea punteada"), u8 ("El TECHO.") },
                { u8 ("Curva verde desde arriba"), u8 ("Cuántos dB está bajando el muro en cada momento; cada bajada tiene su número en dB. Si casi siempre pasa de 6 dB, estás empujando mucho.") },
            } },
            { u8 ("Números (derecha)"), {
                { u8 ("GR"), u8 ("Reducción de ganancia: cuánto baja el muro ahora (barra verde) y el máximo (rayita blanca).") },
                { u8 ("LUFS CORTO / INTEGRADO / MOMENTÁNEO"), u8 ("El volumen como lo mide Spotify, Apple o YouTube. CORTO: últimos 3 segundos. MOMENTÁNEO: último medio segundo. "
                                                                 "INTEGRADO: toda la canción desde que diste REINICIAR (pon la canción completa). Referencias: Spotify −14, pop y urbano moderno entre −9 y −7.") },
                { u8 ("TRUE PEAK SALIDA"), u8 ("El pico más alto que salió, contando los picos entre muestras. Verde: por debajo del TECHO.") },
                { u8 ("TRUE PEAK ENTRADA"), u8 ("El pico más alto que entró (antes de GANANCIA). En rojo si tu mezcla ya pasa de 0 dB.") },
                { u8 ("GAIN MATCH"), u8 ("Cuántos dB más fuerte suena la salida que la entrada (lo que se baja si prendes GAIN MATCH).") },
                { u8 ("CUERPO"), u8 ("Cuántos dB está subiendo CUERPO las partes suaves.") },
                { u8 ("REINICIAR"), u8 ("Pone en cero el integrado, los máximos de true peak y la reducción máxima.") },
            } },
            { u8 ("Modo y botones"), {
                { u8 ("LIMPIO"), u8 ("Limpio y natural. El punto de partida para casi todo.") },
                { u8 ("GOLPE"), u8 ("Ataque más corto: deja respirar el golpe del bombo y la caja. Ideal para funk, rock, urbano.") },
                { u8 ("FUERTE"), u8 ("Lo más fuerte: release rápido y clipper más duro. Para música moderna y densa. Escucha que no bombee.") },
                { u8 ("SUAVE"), u8 ("Lo más suave y sin artefactos, release lento. Para acústico, jazz, clásica, o cuando solo quieres proteger los picos.") },
                { u8 ("1x / 2x / 4x / 8x"), u8 ("Oversampling del clipper: lo hace a mayor resolución para que no ensucie los agudos. 4x es lo ideal; 8x lo más limpio (más CPU).") },
                { u8 ("GAIN MATCH"), u8 ("Baja la salida al mismo volumen que entra para comparar con el bypass sin que lo fuerte te engañe. Solo para escuchar: apágalo antes de exportar.") },
                { u8 ("DELTA"), u8 ("Escuchas solo lo que el muro le quita a la mezcla. Si oyes el bombo o la voz claritos, te estás pasando. Apágalo antes de exportar.") },
                { u8 ("BAJA LATENCIA"), u8 ("Para grabar o tocar con el máster puesto: casi sin retraso (lookahead máximo 1 ms). Suena un poco menos limpio.") },
            } },
            { u8 ("Perillas"), {
                { u8 ("GANANCIA"), u8 ("Cuánto empujas la mezcla contra el muro. Más = más volumen y más reducción. Doble clic: 0 dB.") },
                { u8 ("TECHO"), u8 ("El máximo absoluto que sale, en true peak. −1 dBTP es lo seguro para las plataformas. Doble clic: −1 dB.") },
                { u8 ("Release"), u8 ("Qué tan rápido suelta después de un pico. Corto: más volumen, puede bombear. Largo: más limpio. "
                                      "Ya es adaptativo: suelta rápido tras golpes sueltos y lento cuando la mezcla está siempre arriba.") },
                { u8 ("Lookahead"), u8 ("Cuánto mira hacia adelante para bajar antes del golpe. Largo: más suave. Corto: más ataque (punch). No cambia la latencia.") },
                { u8 ("Clip"), u8 ("Cuánto del trabajo hace un clipper suave antes del limitador. 0 %: apagado. Más: recorta las puntas de los golpes para que el limitador "
                                   "no aplaste el punch. A 100 % casi todo lo hace el clipper.") },
                { u8 ("Cuerpo"), u8 ("Compresión hacia arriba: sube hasta 6 dB las partes suaves (colas, versos, reverbs) sin tocar los golpes. 0 %: apagado.") },
                { u8 ("Graves"), u8 ("Protección de graves: el muro no se mueve dentro de una onda del bajo, que es lo que suena a distorsión. Siempre hay una base encendida; más: graves aún más limpios, a cambio de un poco menos de volumen.") },
                { u8 ("Frec. Graves"), u8 ("Hasta dónde son graves para la protección. 100 Hz va bien casi siempre.") },
                { u8 ("Link"), u8 ("100 %: izquierda y derecha bajan juntas. Menos: cada lado aparte, pero lo del centro (voz, bombo, bajo) siempre baja unido.") },
                { u8 ("Doble clic"), u8 ("En cualquier perilla vuelve al valor de fábrica.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Tamaño"), u8 ("Arrastra la esquina de abajo a la derecha para agrandar o achicar el plugin.") },
            } },
        }
    };
}
