// What every control of LACH Even does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent evenHelp()
{
    using lach::u8;
    return {
        "LACH EVEN",
        u8 ("Deja parejo cualquier instrumento (guitarra, bajo, piano, vientos), como si movieras el volumen a mano nota por nota, sin comprimir ni cambiar el color. "
            "Captura el instrumento (o arrástralo), y al darle PLAY ya suena nivelado."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio (perillas y pedazos movidos a mano). Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Volumen que sale del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("Pantalla: colores"), {
                { u8 ("ORIGINAL (línea)"), u8 ("Cómo venía el instrumento antes del plugin.") },
                { u8 ("NIVELADA (morado)"), u8 ("El instrumento ya nivelado, como va a sonar.") },
                { u8 ("VOLUMEN (línea clara)"), u8 ("La curva de volumen que el plugin le aplica.") },
                { u8 ("ZOOM x"), u8 ("Abajo de la pantalla: cuánto zoom tienes.") },
            } },
            { u8 ("Pantalla: con el mouse"), {
                { u8 ("Arrastrar hacia los lados"), u8 ("Escoges exactamente el pedazo que quieres, de aquí hasta allá (como seleccionar en Ableton).") },
                { u8 ("Arrastrar un pedazo escogido"), u8 ("Hacia arriba o abajo: sube o baja su volumen. Hacia los lados: escoges otro pedazo nuevo.") },
                { u8 ("Clic en la onda"), u8 ("Suelta el pedazo escogido.") },
                { u8 ("Alt + clic (tijeras)"), u8 ("Corta justo ahí, para mover solo una parte. Se puede deshacer.") },
                { u8 ("Clic derecho en un pedazo cortado a mano"), u8 ("Lo quita: vuelve a lo normal.") },
                { u8 ("Doble clic en un pedazo"), u8 ("Vuelve ese pedazo a como estaba.") },
                { u8 ("Doble clic en un espacio vacío"), u8 ("Hace zoom ahí; otro doble clic vuelve a ver todo.") },
                { u8 ("Cmd + clic"), u8 ("Con Ableton parado: escuchas desde ahí dentro del plugin, sin mover Ableton. Otro Cmd + clic lo para.") },
                { u8 ("Cmd + arrastrar"), u8 ("Dibujas la línea blanca del volumen a mano, milimétrico: donde pasas el mouse, la línea queda a esa altura (se ve cuántos dB). Va encima de todo lo demás.") },
                { u8 ("Cmd + Option + arrastrar"), u8 ("Igual, pero la línea queda totalmente plana, sin curvas: toda a la altura donde empezaste el clic.") },
                { u8 ("Cmd + clic derecho"), u8 ("Borra lo que dibujaste en la parte que se ve en pantalla.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor: rueda hacia adelante aleja, hacia atrás acerca.") },
                { u8 ("Shift + rueda / Shift + arrastrar"), u8 ("Te mueves hacia los lados.") },
                { u8 ("Arrastrar un archivo encima"), u8 ("Suelta aquí el audio ya consolidado (SUELTA EL AUDIO AQUÍ) en vez de capturarlo.") },
            } },
            { u8 ("CAPTURA"), {
                { u8 ("CAPTURAR / DETENER"), u8 ("Prepara la grabación: dale PLAY a la canción y STOP al final. Mientras graba, el instrumento suena igual. "
                                                 "Mientras graba dice DETENER: púlsalo para terminar.") },
                { u8 ("CARGAR"), u8 ("Elige el archivo del instrumento (consolídalo antes con Cmd+J). Se analiza al instante; luego dale PLAY y el plugin encuentra solo dónde va.") },
                { u8 ("BORRAR"), u8 ("Borra la nivelación: la pista vuelve a sonar exactamente como la grabaste.") },
                { u8 ("ENTRADA"), u8 ("Muestra si está llegando audio a la pista.") },
                { u8 ("Texto de estado"), u8 ("Te dice en qué paso vas (capturar, grabando, analizando, listo para PLAY).") },
            } },
            { u8 ("NIVELACIÓN"), {
                { u8 ("CUÁNTO"), u8 ("Qué tan parejo queda. 100 %: todo al mismo volumen. 60 a 80 %: más parejo pero conserva algo de tu dinámica. 0 %: sin cambios.") },
                { u8 ("NIVEL"), u8 ("A qué volumen queda el instrumento. 0 dB: el volumen típico de tu toma. Súbelo o bájalo para que siente en la mezcla.") },
                { u8 ("VELOCIDAD"), u8 ("Qué tan rápido mueve el volumen. LENTO: por frase, más suave. AUTO: cada nota queda pareja y conserva su caída natural. "
                                        "RÁPIDO: nota por nota, lo más parejo posible.") },
                { u8 ("TRANSIENTES"), u8 ("El golpe del inicio de cada nota (la púa, el martillo del piano, el ataque de la trompeta). Derecha: más golpe, más presente. "
                                          "Izquierda: más suave, más redondo. 0 %: no lo toca. Solo cambia el volumen, en vivo.") },
                { u8 ("ESCUCHAR NIVELADA"), u8 ("Encendido: escuchas el instrumento nivelado. Apágalo para escuchar el original y comparar.") },
            } },
            { u8 ("SALIDA"), {
                { u8 ("VOLUMEN AHORA"), u8 ("Cuánto está subiendo o bajando el plugin en este momento.") },
                { u8 ("NIVELADO (el cuadro)"), u8 ("Arrastra este cuadro a una pista de audio de Ableton y suéltalo en el compás 1: es tu instrumento ya nivelado en un WAV "
                                                   "(calidad completa, 32 bits). Un clic lo muestra en el Finder.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
