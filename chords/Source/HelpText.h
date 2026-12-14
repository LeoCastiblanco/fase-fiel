// What every control of LACH Chords does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
// Synth terms stay in English (Filter, Cutoff, Attack...), as LEO asked.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent chordsHelp()
{
    using lach::u8;
    return {
        "LACH CHORDS",
        u8 ("Instrumento que genera acordes: eliges tonalidad y estilo, y te da progresiones que suenan bien, con bajo, arpegios y ritmo. "
            "Tócalas con el mouse o con tu teclado MIDI, o arrástralas como MIDI a tu DAW. Ponlo en una pista MIDI."),
        {
            { u8 ("Arriba"), {
                { u8 ("ACORDES / SONIDO"), u8 ("Cambian de página: ACORDES (armar la progresión) o SONIDO (el sintetizador).") },
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas. Deshacen o rehacen el último cambio.") },
                { u8 ("<  Sonidos  >"), u8 ("Escoge un sonido de la lista (50 de fábrica y los que tú guardes). Las flechas pasan al anterior o al siguiente.") },
                { u8 ("GUARDAR"), u8 ("Guarda el sonido actual con tu propio nombre (en Música / LACH Chords / Presets).") },
                { u8 ("Volumen"), u8 ("Volumen general del plugin (se guarda con cada sonido). Doble clic: 0 dB.") },
                { u8 ("Medidor de salida"), u8 ("Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Página ACORDES: TONALIDAD, ESTILO y PROGRESIÓN"), {
                { u8 ("Tonalidad y escala"), u8 ("La nota (C, D, E...) y la escala. Frigia y Menor armónica suenan muy bien en reggaetón y trap.") },
                { u8 ("ESTILO"), u8 ("POP, REGGAETÓN, TRAP, AFROBEAT, R&B, LO-FI, HITS, LATINO (bachata, salsa, bolero, cumbia...), GOSPEL y ELECTROPOP: cada botón trae progresiones típicas de ese género. En ELECTROPOP cada acorde viene ya armado a mano (notas pedal arriba, bajo que camina, clusters y tensiones): suena exacto, se transpone con la tonalidad, y los botones de COLOR, Registro y Apertura no lo cambian. Las que salen de canciones famosas dicen ★ HIT junto al nombre (con nombre propio, nunca el de la canción).") },
                { u8 ("<  >"), u8 ("Pasan a la progresión anterior o siguiente del estilo. El nombre aparece en el medio.") },
                { u8 ("AZAR"), u8 ("Una progresión al azar de cualquier género.") },
                { u8 ("TOCAR CON EL DAW"), u8 ("Cuando le das play al DAW, el plugin toca la progresión solo, a tempo.") },
                { u8 ("Duración"), u8 ("Cuánto dura cada acorde cuando toca la progresión: 1 compás, 2 tiempos o 2 compases.") },
                { u8 ("Tarjetas grandes (la progresión)"), u8 ("Una tarjeta por acorde; la que está sonando se ilumina. Haz clic en una tarjeta para escucharla.") },
                { u8 ("Clic derecho en una tarjeta"), u8 ("Cambia ese acorde: abre los 7 acordes de la tonalidad y acordes de afuera que funcionan: dominantes secundarias (V7/ii, V7/V...), acordes prestados (iv, bVI, bVII...), disminuidos de paso y acordes de color. Un puntito rosa marca la tarjeta que cambiaste; \"Volver al original\" la deja como venía. Se puede deshacer, y al cambiar de progresión vuelve la original.") },
                { u8 ("Tarjetas pequeñas (los 7 acordes de la tonalidad)"), u8 ("Clic (y mantén) para tocar cada acorde. Un puntito marca los acordes que suenan bien después (SIGUIENTE SUGERIDO).") },
            } },
            { u8 ("Página ACORDES: TECLADO"), {
                { u8 ("Teclado de 2 octavas"), u8 ("Muestra en colores las notas del ACORDE y del BAJO que están sonando. También puedes hacer clic en las teclas para tocar notas sueltas.") },
                { u8 ("OCTAVA  <  >"), u8 ("Mueven el teclado de la pantalla una octava abajo o arriba.") },
            } },
            { u8 ("Página ACORDES: COLOR y FORMA"), {
                { u8 ("7  9  11  sus2  sus4  add9  6"), u8 ("Color del acorde: añaden notas (7ª, 9ª, 11ª, 6ª) o cambian la 3ª por la 2ª o la 4ª (sus). Clic: uno a la vez. Shift + clic: combinas varios.") },
                { u8 ("10"), u8 ("Repite la 3ª del acorde una octava arriba, como nota más aguda.") },
                { u8 ("Tipo"), u8 ("Auto: el acorde que corresponde a la tonalidad. O fuerza Mayor, Menor, Disminuido o Aumentado.") },
                { u8 ("Registro"), u8 ("Qué tan agudos o graves suenan los acordes.") },
                { u8 ("Rasgueo"), u8 ("Separa las notas del acorde como un rasgueo de guitarra (milisegundos).") },
                { u8 ("Humano"), u8 ("Pequeñas variaciones de tiempo y fuerza, como un músico real.") },
                { u8 ("Apertura"), u8 ("Cerrado: notas juntas. Abierto y Amplio: más separadas, suenan más grandes.") },
                { u8 ("CONDUCCIÓN"), u8 ("Conducción de voces: cada acorde elige la inversión más cercana al anterior, como un pianista.") },
            } },
            { u8 ("Página ACORDES: BAJO"), {
                { u8 ("Interruptor del bajo"), u8 ("Prende o apaga el bajo sin perder cómo lo tienes configurado.") },
                { u8 ("Bajo"), u8 ("Qué toca el bajo: Apagado, Raíz, Raíz + 8va o Raíz + 5ta.") },
                { u8 ("Octava"), u8 ("Bajo Grave, Medio o Agudo.") },
                { u8 ("Nivel"), u8 ("Volumen del bajo.") },
            } },
            { u8 ("Página ACORDES: MIDI"), {
                { u8 ("Cuadro de acordes"), u8 ("Arrastra los acordes de la progresión a una pista MIDI de tu DAW.") },
                { u8 ("Cuadro de bajo"), u8 ("Arrastra el bajo de la progresión a una pista MIDI de tu DAW.") },
                { u8 ("Teclado MIDI"), u8 ("Teclas blancas = grados: C D E F G A B tocan los 7 acordes de la tonalidad (las negras añaden la 7ª). "
                                           "Nota real: cada nota toca el acorde de la tonalidad más cercano.") },
            } },
            { u8 ("Página ACORDES: ARPEGGIATOR y RITMO"), {
                { u8 ("ACTIVAR (Arpeggiator)"), u8 ("Toca las notas del acorde una por una, a tempo con el DAW. Con el DAW parado usa su último tempo. El bajo sigue sonando largo.") },
                { u8 ("Modo"), u8 ("Orden de las notas: Arriba, Abajo, Arriba y abajo, Abajo y arriba, Al azar. Acorde rítmico: el acorde entero repetido a tempo.") },
                { u8 ("Velocidad"), u8 ("Cada cuánto suena una nota, siguiendo el tempo del DAW.") },
                { u8 ("Octavas"), u8 ("Cuántas octavas recorre el arpegio.") },
                { u8 ("Duración"), u8 ("Notas cortas (staccato) o largas (ligadas).") },
                { u8 ("Swing"), u8 ("Retrasa las notas de contratiempo para darle groove.") },
                { u8 ("ACTIVAR (Ritmo)"), u8 ("Repite el acorde entero en la figura elegida, a tempo con el DAW. Si está prendido manda sobre el arpegiador.") },
                { u8 ("Figura"), u8 ("Cada cuánto se repite el acorde: redonda, blanca, negra, corchea, tresillo de corchea o semicorchea.") },
            } },
            { u8 ("Página SONIDO: ENGINE"), {
                { u8 ("Motor"), u8 ("Analógico: ondas y filtro. FM: campanas y pianos digitales. Piano eléctrico: tipo Rhodes / Wurli. Cada motor muestra sus propias perillas.") },
                { u8 ("Wave 1 / Wave 2"), u8 ("La forma de onda de cada oscilador (cambia el carácter del sonido).") },
                { u8 ("Octave 2"), u8 ("Sube o baja el segundo oscilador por octavas.") },
                { u8 ("Detune"), u8 ("Desafina un poco los osciladores entre sí: más ancho y gordo.") },
                { u8 ("Osc Mix"), u8 ("Mezcla entre el oscilador 1 y el 2.") },
                { u8 ("Sub"), u8 ("Agrega una onda una octava abajo, para más cuerpo.") },
                { u8 ("Noise"), u8 ("Agrega ruido (aire) al sonido.") },
                { u8 ("Ratio (FM)"), u8 ("La relación entre las dos ondas del FM: cambia qué tan campana o metálico suena.") },
                { u8 ("Index (FM)"), u8 ("Cuánto brillo / metal tiene el sonido FM.") },
                { u8 ("Decay (FM)"), u8 ("Qué tan rápido se apaga ese brillo.") },
                { u8 ("Feedback (FM)"), u8 ("Más aspereza en el sonido FM.") },
                { u8 ("Dureza (piano eléctrico)"), u8 ("Qué tan fuerte golpea el martillo: más dureza = más ataque y brillo.") },
                { u8 ("Campana (piano eléctrico)"), u8 ("El \"ding\" metálico del ataque del piano eléctrico.") },
            } },
            { u8 ("Página SONIDO: FILTER y AMP"), {
                { u8 ("Cutoff"), u8 ("Qué tan brillante (abierto) u oscuro (cerrado) suena.") },
                { u8 ("Reso"), u8 ("Resonancia: resalta la zona del Cutoff, suena más \"silbante\".") },
                { u8 ("Env Amt"), u8 ("Cuánto mueve el FILTER ENVELOPE al Cutoff en cada nota.") },
                { u8 ("Attack / Decay / Sustain / Release (FILTER ENVELOPE)"), u8 ("Cómo se abre y se cierra el filtro en cada nota: cuánto tarda en abrir, en bajar, dónde se queda y cuánto tarda en cerrar al soltar.") },
                { u8 ("Attack / Decay / Sustain / Release (AMP)"), u8 ("El volumen de cada nota: cuánto tarda en sonar, en bajar, a qué volumen se queda mientras la mantienes y cuánto tarda en apagarse al soltar.") },
            } },
            { u8 ("Página SONIDO: MODULATION"), {
                { u8 ("LFO Rate"), u8 ("Velocidad del movimiento (LFO) que usan Vibrato, LFO Filter y Tremolo.") },
                { u8 ("Vibrato"), u8 ("La afinación ondula.") },
                { u8 ("LFO Filter"), u8 ("El brillo ondula (el Cutoff sube y baja).") },
                { u8 ("Tremolo"), u8 ("El volumen ondula.") },
                { u8 ("Analog"), u8 ("Imperfección: cada nota se desafina un poco distinto, como un sinte viejo.") },
                { u8 ("Velocity"), u8 ("Cuánto cambia el sonido según la fuerza con que tocas.") },
                { u8 ("Width"), u8 ("Qué tan abierto en estéreo suena.") },
            } },
            { u8 ("Página SONIDO: EFFECTS"), {
                { u8 ("Chorus / Rate / Depth"), u8 ("Chorus: cuánto efecto. Rate: qué tan rápido ondula. Depth: qué tan profundo.") },
                { u8 ("Drive (TAPE)"), u8 ("Saturación cálida de cinta.") },
                { u8 ("Wow (TAPE)"), u8 ("El \"wow\" de una cinta vieja: la afinación ondula suave.") },
                { u8 ("Tone"), u8 ("Más oscuro o más brillante al final de la cadena.") },
                { u8 ("Delay / Time / Feedback"), u8 ("Delay: cuánto eco. Time: cada cuánto se repite, siguiendo el tempo. Feedback: cuántas repeticiones.") },
                { u8 ("Reverb / Size"), u8 ("Reverb: cuánta reverberación. Size: qué tan grande es el cuarto.") },
            } },
            { u8 ("Página SONIDO: BAJO Y SALIDA"), {
                { u8 ("Sonido del bajo"), u8 ("Qué tipo de sonido tiene el bajo.") },
                { u8 ("Nivel bajo"), u8 ("Volumen del bajo.") },
                { u8 ("Volume"), u8 ("Volumen general (el mismo de arriba).") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
