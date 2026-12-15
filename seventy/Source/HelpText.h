// What every control of LACH Seventy does, for the help panel (click the plugin's name).
// Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent seventyHelp()
{
    using lach::u8;
    return {
        "LACH SEVENTY",
        u8 ("Caja de ritmos con sonido de batería grabada en los 60s y 70s (funk, soul, disco, indie): seca, con toalla, comprimida y en cinta. "
            "Todos los sonidos están hechos desde cero por LACH (no son samples de nadie), y puedes cargar tus propios samples en cualquier pista. "
            "Ponlo en una pista MIDI de Ableton: toca solo a tempo cuando le das play al DAW."),
        {
            { u8 ("Arriba"), {
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda. Clic en cualquier parte o Esc para cerrarla.") },
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas. Deshacen o rehacen el último cambio (pasos, perillas, patrones...).") },
                { u8 ("KIT"), u8 ("El juego de tambores: Funk 70s (bombo apretado, redoblante brillante), Seco 70s (todo con toalla, muy muerto), Garaje 60s (más suelto y con más resonancia) y Disco 70s (bombo con mazo duro, hi-hats abiertos).") },
                { u8 ("▶ (play)"), u8 ("Toca el patrón aunque el DAW esté parado, para probar. Cuando el DAW está en play, LACH Seventy lo sigue solo y este botón no hace falta.") },
                { u8 ("TEMPO"), u8 ("En un DAW se toma del DAW (dice \"sigue al DAW\"). Si usas el plugin solo (fuera de un DAW), arrastra arriba / abajo para cambiarlo.") },
                { u8 ("SWING"), u8 ("Atrasa las semicorcheas pares para que el groove tenga swing. 50 % = recto, 54-58 % = funk suave, 66 % = tresillo. Vale para todos los sonidos que tengan su SWING en GLOBAL. Arrastra arriba / abajo; doble clic lo devuelve a 54 %.") },
                { u8 ("TAMAÑO"), u8 ("Tamaño de la ventana (50 % a 150 %). También puedes arrastrar la esquina de abajo a la derecha.") },
                { u8 ("Medidor de salida"), u8 ("Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic para apagarla.") },
            } },
            { u8 ("Patrones"), {
                { u8 ("A ... P"), u8 ("16 patrones. A a H ya traen grooves de fábrica (funk, disco, garaje 60s, balada seca, indie recto, shuffle, latino, break 70s); I a P están vacíos para los tuyos. "
                                    "Clic: lo eliges para tocar y editar. Si está sonando, cambia cuando termina el patrón actual (el botón nuevo queda marcado con borde naranja mientras espera).") },
                { u8 ("Shift + clic en un patrón"), u8 ("Encadena patrones: suenan uno detrás del otro en el orden en que los marcas (un puntito naranja marca los encadenados). Clic normal en un patrón quita la cadena.") },
                { u8 ("Clic derecho en un patrón"), u8 ("Copiar, pegar o borrar la variación que estás viendo, y quitar la cadena.") },
                { u8 ("VAR 1 - VAR 4"), u8 ("Cada patrón tiene 4 variaciones del mismo groove (en los de fábrica: VAR 2 más llena, VAR 3 con redoble al final, VAR 4 con menos hi-hat). Clic: suena y se edita esa variación.") },
                { u8 ("FILL"), u8 ("Con el patrón sonando: clic y el siguiente compás toca el fill (y vuelve solo). Parado: clic para ver y editar el fill. Clic derecho: \"Fill automático\" cada 4, 8 o 16 compases.") },
                { u8 ("PÁG 1 2 3 4"), u8 ("Aparecen cuando una pista tiene más de 16 pasos: cada página muestra 16 pasos (1-16, 17-32...).") },
                { u8 ("ARRASTRA MIDI"), u8 ("Arrastra el patrón a una pista MIDI de Ableton: queda como clip MIDI con notas de batería estándar (General MIDI), para usarlo con otra batería o editarlo en Ableton. Clic: muestra el archivo.") },
            } },
            { u8 ("Las 8 pistas (secuenciador)"), {
                { u8 ("Nombre de la pista"), u8 ("Clic: la eliges (sus perillas aparecen abajo) y suena el sonido.") },
                { u8 ("M / S"), u8 ("M = silenciar la pista. S = solo: suenan solo las pistas con S.") },
                { u8 ("Pasos (clic)"), u8 ("Clic en un paso vacío lo enciende; clic en uno encendido lo apaga. El color del paso es más fuerte cuanto más fuerte suena, y la barrita oscura a la izquierda muestra la fuerza.") },
                { u8 ("Pasos (arrastrar arriba / abajo)"), u8 ("Sobre un paso encendido: cambia la fuerza (velocidad) del golpe. Arriba = más fuerte. Sirve para ghost notes en el redoblante.") },
                { u8 ("Shift + clic en un paso"), u8 ("Lo elige sin encenderlo ni apagarlo (para editarlo abajo).") },
                { u8 ("Clic derecho en un paso"), u8 ("Menú del paso: fuerza, redoble, condición, probabilidad, mover, tom / golpe, flam, color y borrar.") },
                { u8 ("Marcas en los pasos"), u8 ("▮▮ = redoble. 1:2, 70 %, FILL... = condición o probabilidad. Una letra abajo (A, M, B / A, S) = qué tom o qué golpe de conga. Punto blanco = flam. Borde dorado = COLOR en ese paso. Borde naranja = el paso que está sonando.") },
                { u8 ("Número a la derecha (16)"), u8 ("Largo de la pista en pasos (de 3 a 64). Clic para cambiarlo. Si una pista tiene otro largo (por ejemplo 12 contra 16) se va desfasando y crea polirritmos.") },
                { u8 ("Arrastrar un archivo sobre una pista"), u8 ("Carga ese sample en esa pista.") },
            } },
            { u8 ("Sonido elegido (panel oscuro)"), {
                { u8 ("COLOR"), u8 ("La otra versión del sonido: aro (rimshot) en el redoblante, mazo duro en el bombo, hi-hat más suelto, toms con más resonancia, pandereta sacudida... Aplica a toda la pista; también se puede activar solo en algunos pasos.") },
                { u8 ("CARGAR SAMPLE"), u8 ("Carga tu propio sonido en esta pista (WAV, AIFF, FLAC, MP3; hasta 10 segundos). También puedes arrastrar el archivo desde Ableton o el Finder. El sample se guarda dentro de tu proyecto.") },
                { u8 ("REPARTIR"), u8 ("Reparte golpes lo más parejo posible en la pista (por ejemplo 5 golpes en 16 pasos) y ROTAR los corre. Da ritmos latinos y africanos al instante. APLICAR los escribe (se puede deshacer).") },
                { u8 ("TONO"), u8 ("Afinación del tambor (más grave o más agudo). Con un sample: lo acelera o lo frena, como un sampler.") },
                { u8 ("ATAQUE"), u8 ("El golpe inicial (la transiente). Arriba: pega más, más palo. Abajo: más suave y redondo.") },
                { u8 ("DECAY"), u8 ("Cuánto suena después del golpe.") },
                { u8 ("TOALLA"), u8 ("Como poner una toalla sobre el parche (el truco de los 70s): menos resonancia, menos brillo, más seco.") },
                { u8 ("SWING (del sonido)"), u8 ("Swing propio de este sonido. Todo a la izquierda = GLOBAL: sigue el SWING de arriba. Si lo subes, este sonido usa el suyo (por ejemplo hi-hat con 60 % y bombo recto con 50 %). Doble clic lo devuelve a GLOBAL.") },
                { u8 ("DAÑAR"), u8 ("Lo daña: menos bits y menos calidad, como un sampler viejo. En 0 no hace nada.") },
                { u8 ("VOLUMEN / PAN"), u8 ("Volumen de la pista y su lugar a la izquierda o derecha. Doble clic en cualquier perilla la devuelve a su valor inicial.") },
                { u8 ("Paso elegido (abajo)"), u8 ("Con un paso elegido aparecen sus opciones: FUERZA, REDOBLE (2, 3 o 4 golpes dentro del paso), CONDICIÓN (1:2 = suena la primera de cada 2 vueltas, 2:4 = la segunda de cada 4, SOLO EN FILL...), "
                                                 "PROB (probabilidad de que suene), FLAM (un golpecito justo antes), COLOR PASO, MOVER (adelanta o atrasa el golpe unos milisegundos, para un groove más humano) y el tom o golpe de conga.") },
            } },
            { u8 ("Con un sample cargado"), {
                { u8 ("La onda e INICIO / FIN"), u8 ("Arrastra las marcas amarillas para recortar el pedazo del sample que suena.") },
                { u8 ("SINTE / SAMPLE / LOS DOS"), u8 ("Qué suena en la pista: el sonido de LACH, tu sample, o los dos juntos (por ejemplo tu redoblante con el cuerpo del nuestro).") },
                { u8 ("INVERTIR"), u8 ("Toca el sample al revés.") },
                { u8 ("QUITAR"), u8 ("Quita el sample y vuelve al sonido de LACH.") },
            } },
            { u8 ("Efectos (abajo a la derecha)"), {
                { u8 ("EFECTOS DE: sonido / MASTER"), u8 ("Cada sonido tiene su propia Cinta, Compresor 70s, Tape Delay y Cuarto. Al elegir un sonido (clic en su nombre) las perillas de efectos son SOLO de ese sonido: lo que muevas en el bombo no toca el redoblante. "
                                                         "MASTER es otra cadena igual que pasa por toda la batería junta, al final.") },
                { u8 ("CINTA: SATURACIÓN"), u8 ("Pasa el sonido (o todo, en MASTER) por una cinta: de calientito a muy saturado.") },
                { u8 ("CINTA: BRILLO"), u8 ("Abajo: cinta opaca y oscura (muy 70s). Arriba: abierta y brillante.") },
                { u8 ("CINTA: WOW / RUIDO"), u8 ("WOW: la cinta \"baila\" un poco (variación de velocidad). RUIDO: el siseo de la cinta.") },
                { u8 ("COMPRESOR 70S: CANTIDAD"), u8 ("Cuánto comprime (este sonido, o toda la batería en MASTER). Es un compresor rápido y agresivo, de los 70s.") },
                { u8 ("COMPRESOR 70S: BOMBEO"), u8 ("Hace que respire con el bombo: cada bombo lo baja y luego vuelve (el bombeo del french house). Funciona en cualquier sonido y en MASTER.") },
                { u8 ("COMPRESOR 70S: MEZCLA"), u8 ("Mezcla la batería comprimida con la original (compresión en paralelo). 100 % = solo la comprimida.") },
                { u8 ("APLASTAR"), u8 ("Modo brutal: relación 20:1 y ataque instantáneo, todos los golpes quedan al frente.") },
                { u8 ("VU de la cinta / GR / VU del eco"), u8 ("Agujas de verdad: nivel que entra a la cinta, cuánto está bajando el compresor (GR) y la salida del eco.") },
                { u8 ("TAPE DELAY: TIEMPO"), u8 ("Tiempo del eco a tempo: 1/16, 1/8, 1/8 con punto, 1/4, 1/4 con punto, 1/2 o 1 compás. Al cambiarlo, la cinta cambia de velocidad como una máquina real.") },
                { u8 ("TAPE DELAY: REPETIC."), u8 ("Cuántas repeticiones. Muy arriba se autooscila (el eco crece solo), como un eco de cinta de verdad: cuidado con el volumen.") },
                { u8 ("TAPE DELAY: DESGASTE"), u8 ("Cada repetición más oscura, sucia y temblorosa.") },
                { u8 ("TAPE DELAY: MEZCLA"), u8 ("Volumen de los ecos. En 0 no hay eco.") },
                { u8 ("CUARTO: TAMAÑO / MEZCLA"), u8 ("El cuarto donde suena: pequeño y seco o más grande. El dibujo se agranda al subir TAMAÑO. MEZCLA = cuánto cuarto se oye.") },
                { u8 ("CUARTO: LOW CUT / HIGH CUT"), u8 ("Le dan color al cuarto (no a la batería directa): LOW CUT le quita el retumbe de abajo; HIGH CUT lo oscurece.") },
            } },
            { u8 ("Con teclado MIDI"), {
                { u8 ("Notas"), u8 ("Toca el kit con notas de batería estándar: C1 bombo, C#1 cross-stick, D1 redoblante, F#1 hi-hat, A#1 hat abierto, toms en D2 / B1 / G1, F#2 pandereta, congas en D#3 / D3 / E3.") },
            } },
        }
    };
}
