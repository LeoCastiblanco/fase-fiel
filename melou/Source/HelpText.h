// What every control of LACH Mellow does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
// Synth terms stay in English (Filter, Cutoff, Attack...), as LEO asked.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent mwHelp()
{
    using lach::u8;
    return {
        "LACH Mellow",
        u8 ("Sintetizador para melodías, bajos y texturas, con arpegiador que sigue la tonalidad de tu canción. Ponlo en una pista MIDI y toca."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Vuelven al paso anterior o al siguiente (perillas, botones, sonido elegido).") },
                { u8 ("Tamaño (50 % ... 150 %)"), u8 ("Tamaño de la ventana. También puedes arrastrar la esquina de abajo a la derecha.") },
                { u8 ("Imagen estéreo"), u8 ("Solo para ver. Nube alta y delgada: sonido mono en el centro. Nube ancha: estéreo. "
                                             "La barra de abajo va de −1 (fase invertida, cuidado) a +1 (mono).") },
                { u8 ("Medidor de salida"), u8 ("Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("PROGRAMA"), {
                { u8 ("Número y nombre del sonido (pantallitas)"), u8 ("Haz clic para elegir un sonido de la lista.") },
                { u8 ("◀  ▶"), u8 ("Sonido anterior o siguiente.") },
                { u8 ("GUARDAR"), u8 ("Guarda el sonido actual con tu propio nombre (en Música / LACH Mellow / Presets).") },
            } },
            { u8 ("CANCIÓN"), {
                { u8 ("Tonalidad (pantallita)"), u8 ("La tonalidad de tu canción. Haz clic para cambiarla. El arpegiador y el modo ESCALA la siguen.") },
                { u8 ("ESCALA"), u8 ("Cualquier tecla que toques cae en una nota de la tonalidad. Nunca desafinas.") },
                { u8 ("LIBRE"), u8 ("Las teclas suenan tal cual, como en cualquier sinte.") },
                { u8 ("MONO"), u8 ("Una nota a la vez, como los sintes clásicos de bajo y lead.") },
                { u8 ("POLI"), u8 ("Hasta 8 notas a la vez, para texturas y acordes.") },
                { u8 ("LEGATO"), u8 ("Si tocas ligado, la nota no se vuelve a atacar y el Glide se desliza entre notas.") },
                { u8 ("Glide"), u8 ("La nota se desliza hasta la siguiente (portamento).") },
                { u8 ("Volume"), u8 ("Volumen general.") },
            } },
            { u8 ("ARPEGGIATOR"), {
                { u8 ("ON"), u8 ("Enciende el arpegiador. En POLI: tocas una nota y suena su acorde (de la tonalidad, con tensiones) nota por nota. "
                                 "En MONO: arpegia solo las notas que tú tocas.") },
                { u8 ("↑  ↑↓  ↓  AZAR"), u8 ("Orden de las notas: hacia arriba, arriba y abajo, hacia abajo o al azar.") },
                { u8 ("RITMO"), u8 ("El acorde completo en cada paso (mejor en POLI).") },
                { u8 ("ACORDE"), u8 ("Tocas UNA tecla y suena el acorde completo de la tonalidad (con las tensiones que prendas), sostenido y sin ritmo, "
                                     "mientras mantengas la tecla. Al prenderlo pasa solo a POLI y apaga el arpegiador. Con el RASGUEO prendido, el acorde se rasguea. "
                                     "Ojo: con ACORDE cada nota se vuelve un acorde, así que toca una sola tecla por acorde.") },
                { u8 ("TENSIONES: 7  9  10  11  13"), u8 ("Agregan esa nota al acorde del arpegio; sale mayor o menor según la tonalidad. "
                                                          "La 10 es la 3ra del acorde una octava arriba: nunca choca.") },
                { u8 ("Pantallita del acorde"), u8 ("El acorde que está arpegiando y sus notas.") },
                { u8 ("Figuras (con RITMO)"), u8 ("Cuando RITMO está prendido, en lugar de la pantallita aparecen las figuras: blanca, negra, corchea, semicorchea, "
                                                  "y el botón de tresillo que convierte la figura elegida en tresillo. Siguen el tempo de Ableton (SINCRO CON EL DAW).") },
                { u8 ("Rate"), u8 ("Velocidad del arpegio.") },
                { u8 ("Octaves"), u8 ("Cuántas octavas recorre el arpegio.") },
                { u8 ("Gate"), u8 ("Notas cortas o largas.") },
                { u8 ("Swing"), u8 ("Retrasa las notas de contratiempo para darle groove.") },
                { u8 ("ARRASTRAR MIDI"), u8 ("Arrastra 2 compases del arpegio a una pista MIDI de tu DAW. Un clic muestra el archivo.") },
            } },
            { u8 ("RASGUEO (STRUM)"), {
                { u8 ("ON"), u8 ("Las notas de un acorde suenan una tras otra, como una mano rasgueando una guitarra. "
                                 "Funciona en POLI: con los acordes que tocas tú, con ACORDE y con RITMO del arpegiador. Una sola nota suena normal.") },
                { u8 ("↑  ↓  ↑↓  GROOVE  AZAR"), u8 ("Dirección: de grave a aguda, de aguda a grave, una vez cada una, "
                                                     "GROOVE (en el tiempo sube y en el contratiempo baja, como la mano) o al azar.") },
                { u8 ("SYNC"), u8 ("La velocidad sigue el tempo de tu canción (figura de 1/64 a 1/4) en lugar de milisegundos.") },
                { u8 ("Speed"), u8 ("Tiempo entre la primera y la última nota del acorde.") },
                { u8 ("Curve"), u8 ("Negativo: arranca rápido y se frena. Positivo: arranca lento y se acelera.") },
                { u8 ("Velocity"), u8 ("Negativo: las últimas notas más suaves. Positivo: más fuertes.") },
                { u8 ("Humanize"), u8 ("Pequeñas variaciones de tiempo y fuerza para que suene tocado a mano.") },
                { u8 ("Pantallita"), u8 ("Dibuja el rasgueo de un acorde de 6 notas: cada raya es una nota y su altura es la fuerza.") },
            } },
            { u8 ("OSCILLATORS (OSC 1, OSC 2, OSC 3)"), {
                { u8 ("Botón de onda"), u8 ("Clic para cambiar la forma de onda de ese oscilador (sierra, cuadrada, triángulo, seno...).") },
                { u8 ("Oct"), u8 ("Sube o baja el oscilador por octavas.") },
                { u8 ("Tune"), u8 ("Afinación fina del oscilador.") },
                { u8 ("Shape"), u8 ("Cambia el color de la onda. Sierra: se vuelve hueca y llega a la octava. Cuadrada: ancho de pulso. "
                                    "Triángulo: se inclina hacia sierra. Seno: se pliega y gana brillo.") },
                { u8 ("Level"), u8 ("Volumen de ese oscilador (súbelo para oírlo).") },
                { u8 ("Unison"), u8 ("Hasta 7 copias desafinadas y abiertas en estéreo, para sonidos anchos.") },
                { u8 ("SUB: octava (−1 / −2) y Level"), u8 ("Una onda una o dos octavas abajo, para más cuerpo, y su volumen.") },
                { u8 ("Noise"), u8 ("Agrega ruido (aire).") },
                { u8 ("Drift"), u8 ("Los osciladores se mueven un poquito de afinación, como un sinte viejo.") },
                { u8 ("FM 3→1"), u8 ("El oscilador 3 modula al 1: de brillo suave a campanas y metales.") },
                { u8 ("SYNC"), u8 ("El oscilador 2 se reinicia con el 1. Sube Tune del oscilador 2 para el clásico lead que grita.") },
                { u8 ("ANALOG / DIGITAL"), u8 ("ANALOG: osciladores libres con deriva y filtro con saturación de transistores. DIGITAL: todo exacto y limpio, ideal con FM.") },
            } },
            { u8 ("MOVIMIENTO"), {
                { u8 ("LFO"), u8 ("Velocidad del movimiento que usan Vibrato y LFO→F.") },
                { u8 ("Vibrato"), u8 ("La afinación ondula.") },
                { u8 ("Width"), u8 ("Qué tan abierto en estéreo suena.") },
                { u8 ("Velocity"), u8 ("Cuánto cambian el volumen y el brillo según la fuerza con que tocas.") },
            } },
            { u8 ("LADDER FILTER 24 dB"), {
                { u8 ("STAGE 1 a 4"), u8 ("Solo de adorno: muestran las 4 etapas del filtro escalera de 24 dB. No se tocan.") },
                { u8 ("Cutoff"), u8 ("Corte del filtro: más abierto = más brillante, más cerrado = más oscuro.") },
                { u8 ("Reso"), u8 ("Resonancia. Arriba del todo el filtro silba solo (auto-oscila), como en el hardware.") },
                { u8 ("Env Amt"), u8 ("Cuánto mueve la envolvente FILTER al Cutoff en cada nota.") },
                { u8 ("Drive"), u8 ("Cuánto se empujan los transistores del filtro: de limpio a gordo y saturado.") },
                { u8 ("Key Trk"), u8 ("Las notas agudas abren más el filtro, como en un instrumento real.") },
                { u8 ("LFO→F"), u8 ("El LFO mueve el Cutoff: el brillo ondula.") },
            } },
            { u8 ("ENVELOPES"), {
                { u8 ("AMP / FILTER"), u8 ("Escoge qué controlan las 4 perillas: la envolvente del volumen (AMP) o la del filtro (FILTER).") },
                { u8 ("Attack / Decay / Sustain / Release"), u8 ("Cuánto tarda la nota en sonar, en bajar, a qué nivel se queda mientras la mantienes y cuánto tarda en apagarse al soltar.") },
            } },
            { u8 ("EFFECTS"), {
                { u8 ("Chorus"), u8 ("Engrosa y abre el sonido.") },
                { u8 ("Delay"), u8 ("Eco.") },
                { u8 ("Reverb"), u8 ("Reverberación (espacio).") },
                { u8 ("Tape"), u8 ("Saturación y color de cinta.") },
            } },
            { u8 ("Abajo"), {
                { u8 ("PITCH"), u8 ("Rueda de pitch (±2 semitonos). Vuelve al centro al soltarla.") },
                { u8 ("MOD"), u8 ("Rueda de modulación: añade vibrato.") },
                { u8 ("Teclado"), u8 ("Haz clic en las teclas para tocar.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
