// What every control of LACH Level Choirs does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent levelHelp()
{
    using lach::u8;
    return {
        "LACH LEVEL CHOIRS",
        u8 ("LACH Level hecho para coros: pon el plugin en cada pista de coro y todos se conectan solos. Con las mismas perillas "
            "nivelas todos los coros, bajas sus eses y sus respiraciones. Cada coro se analiza por separado (cada voz respira a su tiempo). "
            "Deja cada voz pareja, como si movieras el volumen a mano palabra por palabra, sin comprimir ni cambiar el color. "
            "Las respiraciones y los silencios no se suben. Captura la voz (o arrástrala), y al darle PLAY ya suena nivelada."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Deshacen o rehacen el último cambio (perillas, respiraciones, pedazos movidos a mano). "
                                                 "Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Volumen que sale del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                                "La luz CLIP queda encendida si se pasó; haz clic en ella para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("COROS (todas las pistas)"), {
                { u8 ("Pistas"), u8 ("Cada pista de tu canción que tiene LACH Level Choirs aparece aquí, una debajo de otra y alineadas con la canción, "
                                     "como en Ableton. Si son muchas, se hacen más delgadas para que quepan todas.") },
                { u8 ("Nombres a la izquierda"), u8 ("El nombre de cada pista en Ableton (si Ableton no lo dice, aparece CORO 1, CORO 2...). AQUÍ marca la pista de esta ventana.") },
                { u8 ("Rayita de color junto al nombre"), u8 ("El color de esa pista en Ableton (o uno distinto por coro), para saber cuál es cuál.") },
                { u8 ("Clic en un nombre"), u8 ("Las perillas y los botones de abajo pasan a ese coro. El marco amarillo marca cuál es.") },
                { u8 ("Editar en cualquier pista"), u8 ("Todos los gestos del mouse funcionan en cada pista, directo, sin cambiar de coro.") },
                { u8 ("Zoom en una pista"), u8 ("Todas las pistas hacen el mismo zoom y se mueven juntas, para que no se descuadren.") },
                { u8 ("Luz de cada coro"), u8 ("Verde: listo y nivelado. Amarilla parpadeando: analizando o esperando PLAY para ubicar la voz. Roja: grabando. Gris: vacío.") },
                { u8 ("PROPIO (azul)"), u8 ("Ese coro tiene IGUAL A TODOS apagado: usa sus propias perillas.") },
                { u8 ("Arrastrar un archivo a una pista o a un nombre"), u8 ("Carga esa voz en ese coro.") },
                { u8 ("CAPTURAR TODOS / DETENER TODOS"), u8 ("Prepara la grabación de todos los coros a la vez: dale PLAY a la canción y STOP al final. "
                                                             "Mientras graban dice DETENER TODOS.") },
            } },
            { u8 ("Pantalla: colores"), {
                { u8 ("ORIGINAL (línea)"), u8 ("Cómo venía tu voz antes del plugin.") },
                { u8 ("NIVELADA (amarillo dorado)"), u8 ("Tu voz ya nivelada, como va a sonar.") },
                { u8 ("RESPIRACIONES (azul)"), u8 ("Las respiraciones que encontró el plugin. Se dejan como están, o como diga la perilla RESPIRACIONES.") },
                { u8 ("VOLUMEN (línea clara)"), u8 ("La curva de volumen que el plugin le aplica a la voz.") },
                { u8 ("DE-ESSER (rosado)"), u8 ("Las eses y sonidos parecidos que mueve la perilla DE-ESSER.") },
                { u8 ("LISTO PARA EDITAR (luz verde)"), u8 ("Ya puedes seleccionar, mover y dibujar. Si dice UBICANDO LA VOZ... (amarillo, parpadea), dale PLAY: "
                                                            "el plugin está buscando en qué parte de la canción va la voz que cargaste, y en cuanto la encuentra se pone en LISTO.") },
                { u8 ("Números abajo"), u8 ("Los compases de Ableton, para ubicarte. Con zoom ves también una línea suave en cada tiempo.") },
            } },
            { u8 ("Pantalla: con el mouse"), {
                { u8 ("Clic"), u8 ("Escoge (o suelta) la respiración o el pedazo que está debajo del mouse.") },
                { u8 ("Arrastrar hacia los lados"), u8 ("Escoges exactamente el pedazo de voz que quieres, de aquí hasta allá.") },
                { u8 ("Arrastrar hacia arriba o abajo"), u8 ("Sube o baja el volumen del pedazo escogido, o de la respiración azul que está debajo del mouse.") },
                { u8 ("Alt + clic (tijeras)"), u8 ("Corta justo ahí. En una respiración azul corta la respiración; en la voz amarilla corta la voz, "
                                                   "para mover solo una parte de una frase (o una sola \"s\"). Se puede deshacer.") },
                { u8 ("Clic derecho"), u8 ("En una respiración: deja de tratarla como respiración (o vuelve a serlo). En un pedazo cortado a mano: lo quita, vuelve a lo normal.") },
                { u8 ("Doble clic en un pedazo"), u8 ("Vuelve ese pedazo o esa respiración a como estaba.") },
                { u8 ("Doble clic en un espacio vacío"), u8 ("Hace zoom, o vuelve a ver toda la voz.") },
                { u8 ("Cmd + clic"), u8 ("Con Ableton parado: escuchas la voz desde ahí dentro del plugin, sin mover Ableton. Otro Cmd + clic la para.") },
                { u8 ("Cmd + arrastrar"), u8 ("Dibujas la línea blanca del volumen a mano, milimétrico: donde pasas el mouse, la línea queda a esa altura (se ve cuántos dB). Va encima de todo lo demás.") },
                { u8 ("Cmd + Option + arrastrar"), u8 ("Igual, pero la línea queda totalmente plana, sin curvas: toda a la altura donde empezaste el clic.") },
                { u8 ("Cmd + clic derecho"), u8 ("Borra lo que dibujaste en la parte que se ve en pantalla.") },
                { u8 ("Rueda del mouse (o Cmd + rueda)"), u8 ("Zoom donde está el cursor: rueda hacia adelante aleja, hacia atrás acerca. Un paso por cada clic de la rueda.") },
                { u8 ("Shift + rueda / Shift + arrastrar"), u8 ("Te mueves hacia los lados.") },
                { u8 ("Arrastrar un archivo encima"), u8 ("Suelta aquí la voz ya consolidada (SUELTA LA VOZ AQUÍ) en vez de capturarla.") },
            } },
            { u8 ("CAPTURA"), {
                { u8 ("CAPTURAR / DETENER"), u8 ("Prepara la grabación: dale PLAY a la canción y STOP al final. Mientras graba, la voz suena igual. "
                                                 "Mientras graba dice DETENER: púlsalo para terminar.") },
                { u8 ("CARGAR VOZ"), u8 ("Elige el archivo de la voz (consolídala antes con Cmd+J). Se analiza al instante; luego dale PLAY y el plugin encuentra solo dónde va.") },
                { u8 ("BORRAR"), u8 ("Borra la nivelación: la pista vuelve a sonar exactamente como la grabaste.") },
                { u8 ("ENTRADA"), u8 ("Muestra si está llegando audio a la pista.") },
                { u8 ("Texto de estado"), u8 ("Te dice en qué paso vas: CAPTURA O ARRASTRA LA VOZ, GRABANDO, ANALIZANDO, NIVELADA · DALE PLAY.") },
            } },
            { u8 ("NIVELACIÓN"), {
                { u8 ("CUÁNTO"), u8 ("Qué tan pareja queda. 100 %: todo al mismo volumen. 60 a 80 %: más pareja pero conserva algo de tu dinámica. 0 %: sin cambios.") },
                { u8 ("NIVEL"), u8 ("A qué volumen queda la voz. 0 dB: el volumen típico de tu toma. Súbelo o bájalo para que siente en la mezcla.") },
                { u8 ("VELOCIDAD"), u8 ("Qué tan rápido mueve el volumen. LENTO: por frase, más suave. AUTO: deja quieta cada nota y mueve entre sílabas, como a mano. "
                                        "RÁPIDO: palabra por palabra.") },
                { u8 ("RESPIRACIONES"), u8 ("Cambia solo las respiraciones. 0 dB: quedan como las grabaste. Todo a la izquierda: se silencian.") },
                { u8 ("DE-ESSER"), u8 ("Baja (o sube) solo las eses y sonidos parecidos (s, z, ch, sh). 0 dB: siguen a su palabra, sin cambio. Es solo volumen, no cambia el color.") },
                { u8 ("ESCUCHAR NIVELADA"), u8 ("Encendido: escuchas la voz nivelada. Apágalo para escuchar tu voz original y comparar.") },
                { u8 ("IGUAL A TODOS"), u8 ("Encendido: las perillas de arriba (y ESCUCHAR NIVELADA) mueven todos los coros a la vez. "
                                            "Apágalo y este coro queda con su propio ajuste; al prenderlo otra vez toma el ajuste de los demás.") },
            } },
            { u8 ("SALIDA"), {
                { u8 ("VOLUMEN AHORA"), u8 ("Cuánto está subiendo o bajando el plugin la voz en este momento.") },
                { u8 ("VOZ NIVELADA / ARRASTRA LA VOZ"), u8 ("Arrastra este cuadro a una pista de audio de Ableton y suéltalo en el compás 1: es tu voz ya nivelada en un WAV "
                                                              "(calidad completa, 32 bits). Un clic la muestra en el Finder.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
                { u8 ("Perillas"), u8 ("Arrastra hacia arriba o abajo para girarlas. Doble clic: vuelven a su valor inicial.") },
            } },
        }
    };
}
