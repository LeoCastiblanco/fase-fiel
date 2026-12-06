// What every control of LACH P.I Análisis does, for the help panel
// (click the plugin's name). Keep it in step with the interface.
#pragma once
#include "LachHelp.h"

inline lach::HelpContent analisisHelp()
{
    using lach::u8;
    return {
        u8 ("LACH P.I ANÁLISIS"),
        u8 ("Laboratorio de plugins: cargas cualquier plugin dentro de este y te muestra qué le hace a tu sonido "
            "(frecuencias, fase, distorsión, latencia y CPU). La música sigue sonando mientras mides."),
        {
            { u8 ("Arriba"), {
                { u8 ("DESHACER / REHACER"), u8 ("Las flechas. Deshacen o rehacen el último cambio. Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.") },
                { u8 ("Medidor de salida"), u8 ("Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic para apagarla.") },
                { u8 ("Nombre del plugin"), u8 ("Abre esta ayuda.") },
            } },
            { u8 ("El plugin que mides"), {
                { u8 ("CARGAR PLUGIN"), u8 ("Abre el buscador: escribe arriba para buscar, a la izquierda están las marcas y a la derecha los plugins de la A a la Z. "
                                            "Doble clic en un plugin (o CARGAR) para cargarlo. También puedes buscar el archivo .vst3 o .component a mano, "
                                            "o arrastrarlo encima de este plugin.") },
                { u8 ("Recuadro del nombre"), u8 ("Al lado aparecen el nombre y los datos del plugin cargado.") },
                { u8 ("VER PLUGIN"), u8 ("Abre la ventana del plugin cargado para mover sus perillas.") },
                { u8 ("QUITAR"), u8 ("Saca el plugin cargado.") },
                { u8 ("ANALIZAR"), u8 ("Mide el plugin otra vez (tarda menos de un segundo; la música no se detiene).") },
            } },
            { u8 ("Gráfico"), {
                { u8 ("FRECUENCIA"), u8 ("Qué frecuencias sube o baja el plugin (graves a la izquierda, agudos a la derecha).") },
                { u8 ("FASE"), u8 ("Cuánto corre la fase el plugin en cada frecuencia.") },
                { u8 ("DISTORSIÓN"), u8 ("Qué armónicos le agrega el plugin al sonido (saturación).") },
                { u8 ("?  EXPLICAR"), u8 ("Muestra u oculta una explicación sencilla del gráfico que estás viendo.") },
                { u8 ("Mover el mouse encima"), u8 ("Muestra el valor exacto en el punto donde está el mouse.") },
            } },
            { u8 ("RESULTADO"), {
                { u8 ("LATENCIA"), u8 ("Cuánto retrasa el plugin el sonido.") },
                { u8 ("VOLUMEN (a 1 kHz)"), u8 ("Cuánto sube o baja el volumen en el medio.") },
                { u8 ("DISTORSIÓN (THD)"), u8 ("Cuánta distorsión agrega, en porcentaje.") },
                { u8 ("CAMBIO DE FASE"), u8 ("Lo máximo que corre la fase.") },
                { u8 ("CPU (prueba / en vivo)"), u8 ("Cuánto procesador gasta el plugin: en la prueba y ahora mismo con tu música.") },
                { u8 ("ESCUCHAR PLUGIN"), u8 ("Encendido: escuchas la pista a través del plugin cargado. Apagado: escuchas la pista sin él.") },
                { u8 ("AUTO (al mover perillas)"), u8 ("Vuelve a medir solo cada vez que mueves algo en el plugin cargado.") },
                { u8 ("SEÑAL DE PRUEBA: BARRIDO"), u8 ("Mide con un tono que recorre todas las frecuencias: el plugin reacciona como con música sostenida.") },
                { u8 ("SEÑAL DE PRUEBA: CLIC"), u8 ("Mide con un solo golpe: compresores y saturadores casi no alcanzan a reaccionar. Es como miden otros analizadores.") },
                { u8 ("NIVEL DE PRUEBA"), u8 ("Qué tan fuertes son las señales de prueba. Úsalo con compresores o saturadores: cambia lo que miden.") },
            } },
            { u8 ("DÓNDE ACTÚA"), {
                { u8 ("Seis bandas"), u8 ("GRAVES, MEDIOS BAJOS, MEDIOS, MEDIOS ALTOS, ALTOS y AIRE: una tarjeta por banda con el cambio promedio en dB. La que más cambia se ilumina con AQUÍ. CORTADO: esa banda casi desaparece.") },
            } },
            { u8 ("Ventana"), {
                { u8 ("Esquina de abajo a la derecha"), u8 ("Arrástrala para hacer el plugin más grande o más pequeño. El tamaño se guarda con tu sesión.") },
            } },
        }
    };
}
