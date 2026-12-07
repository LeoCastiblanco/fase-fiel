// What every control of LACH Mirror does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent mirrorHelp()
{
    using lach::u8;
    return {
        "LACH MIRROR",
        u8 ("Crea dobles realistas de tu voz o tu guitarra (no suena a chorus): uno a la izquierda y otro a la derecha, igual de fuertes. "
            "Pon LACH Mirror en una copia de la pista, captura o arrastra la toma, y al darle PLAY suenan los dobles."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio (perillas y pedazos). Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida (L / R)"), u8 ("Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Pantalla"), {
                { u8 ("VOZ ORIGINAL / DOBLE IZQ · L / DOBLE DER · R"), u8 ("Arriba tu toma; abajo los dobles de la izquierda (azul) y de la derecha (verde).") },
                { u8 ("Clic"), u8 ("Escoge (o suelta) la respiración o el pedazo que está debajo del mouse.") },
                { u8 ("Arrastrar hacia los lados"), u8 ("Escoges exactamente el pedazo que quieres, de aquí hasta allá.") },
                { u8 ("Arrastrar hacia arriba o abajo"), u8 ("Sube o baja el volumen de ese pedazo o respiración en los dobles (todo abajo: QUITADA).") },
                { u8 ("Alt + clic (tijeras)"), u8 ("Corta justo ahí, para cambiar solo una parte (o una sola \"s\"). Se puede deshacer.") },
                { u8 ("Clic derecho"), u8 ("En una respiración: deja de tratarla como respiración (o vuelve a serlo). En un pedazo cortado a mano: lo quita.") },
                { u8 ("Doble clic en un pedazo"), u8 ("Vuelve ese pedazo o respiración a como estaba.") },
                { u8 ("Doble clic en un espacio vacío"), u8 ("Hace zoom ahí; otro doble clic vuelve a ver todo.") },
                { u8 ("Cmd + clic"), u8 ("Con Ableton parado: escuchas desde ahí dentro del plugin, sin mover Ableton. Otro Cmd + clic lo para.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor: rueda hacia adelante aleja, hacia atrás acerca. Un paso por cada clic de la rueda.") },
                { u8 ("Shift + rueda / Shift + arrastrar"), u8 ("Te mueves hacia los lados.") },
                { u8 ("Arrastrar un archivo encima"), u8 ("Suelta aquí la voz o la guitarra ya consolidada (Cmd+J) en vez de capturarla.") },
            } },
            { u8 ("FUENTE, DOBLES y MEZCLA"), {
                { u8 ("VOZ"), u8 ("Para voces: cambia afinación, vibrato y formantes, y hace el aire nuevo.") },
                { u8 ("GUITARRA"), u8 ("Para guitarras y acordes: mueve el tiempo nota por nota con una afinación muy lenta, como cinta.") },
                { u8 ("DOBLES: 1 / 2"), u8 ("1: un doble (igual en los dos lados). 2: uno a la izquierda y otro a la derecha.") },
                { u8 ("MEZCLA: ORIGINAL / DOBLE L / DOBLE R"), u8 ("Un canal para tu voz original (al centro) y uno para cada doble. La barra es el volumen (doble clic: 0 dB). "
                                                                 "La original empieza en mute, porque el plugin va en una copia de la pista: así solo suenan los dobles, uno a cada lado.") },
                { u8 ("M (mute)"), u8 ("Silencia ese canal.") },
                { u8 ("S (solo)"), u8 ("Escuchas solo ese canal; si prendes varios solos, suenan esos. Por ejemplo S en DOBLE L para oír solo el doble izquierdo.") },
            } },
            { u8 ("Perillas"), {
                { u8 ("TIMING"), u8 ("Qué tan lejos cae cada sílaba de la original (unos ms antes o después, distinto en cada sílaba). 15 a 25 ms suena a otra toma real.") },
                { u8 ("AFINACIÓN"), u8 ("Diferencia de afinación en cada nota, como cuando cantas otra vez. 5 a 12 cents es natural.") },
                { u8 ("VIBRATO"), u8 ("Cuánto cambia el vibrato de cada nota en los dobles.") },
                { u8 ("NIVEL"), u8 ("Cambio de volumen por sílaba (igual en los dos lados, para que ninguno se adelante).") },
                { u8 ("FORMANTE"), u8 ("Cambia un poquito el color de la voz en cada doble (uno arriba, otro abajo).") },
                { u8 ("S / AIRE"), u8 ("Baja las eses y sonidos de aire (s, z, ch, sh) en los dobles. 0 dB: como en la toma.") },
                { u8 ("RESPIRACIONES"), u8 ("Respiraciones en los dobles. Todo a la izquierda (QUITAR): se quitan. Todo a la derecha: como en la toma. "
                                            "Cada una también se puede escoger en la pantalla y subir o bajar.") },
                { u8 ("ANCHO"), u8 ("100 %: un doble solo a la izquierda y el otro solo a la derecha, nada en el centro. Menos: se acercan al centro.") },
                { u8 ("Texto de estado"), u8 ("Debajo de las perillas: te dice en qué paso vas (por ejemplo DOBLES LISTOS · DALE PLAY). Al mover TIMING, AFINACIÓN, VIBRATO, NIVEL o FORMANTE los dobles se vuelven a hacer en unos segundos (HACIENDO LOS DOBLES): mientras tanto suenan los anteriores.") },
            } },
            { u8 ("Toma"), {
                { u8 ("CAPTURAR / DETENER"), u8 ("Prepara la grabación: dale PLAY a la canción y STOP al final. Mientras graba, la pista suena igual.") },
                { u8 ("NUEVA TOMA"), u8 ("Otra interpretación distinta de los dobles (si no te gusta cómo quedó alguna parte).") },
                { u8 ("CARGAR"), u8 ("Elige el archivo de la toma (consolídala antes con Cmd+J). Luego dale PLAY y el plugin encuentra solo dónde va.") },
                { u8 ("BORRAR"), u8 ("Borra la toma y los dobles.") },
                { u8 ("EXPORTAR WAV (el cuadro)"), u8 ("Arrastra este cuadro a una pista de audio de Ableton y suéltalo en el compás 1: son los dobles en un WAV estéreo "
                                                      "(izquierda y derecha, 32 bits). Un clic lo muestra en el Finder.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
