// Texts of LACH Comp: the bar at the bottom (what the control under the mouse does, and what
// you hear with its audífonos) and the help panel (click the plugin's name). Keep in step with the UI.
#pragma once
#include "LachHelp.h"

namespace lcomp
{
struct Teach { const char* key; const char* name; const char* what; const char* listen; };

/** One entry per control. "listen" is what its audífonos let you hear (empty: it has none). */
inline const std::vector<Teach>& teachTexts()
{
    static const std::vector<Teach> t {
        { "thr", "THRESHOLD",
          "El nivel desde donde el compresor empieza a trabajar. Todo lo que pase esta raya se baja; lo que quede debajo no se toca. Más abajo = comprime más partes del sonido.",
          "Escuchas SOLO los momentos que pasan el threshold: lo que el compresor va a tocar. El resto queda en silencio." },
        { "ratio", "RATIO",
          "Cuánto baja lo que pasa el threshold. 2:1 = por cada 2 dB que se pasa, solo sale 1. 4:1 = de 4 sale 1. 10:1 o más = casi un limitador.",
          "Escuchas lo que tu ratio todavía DEJA PASAR por encima del threshold. Con más ratio esto se oye menos: el compresor es más estricto." },
        { "attack", "ATTACK",
          "Cuánto tarda el compresor en empezar a bajar el volumen cuando la señal pasa el threshold. Lento = deja pasar el golpe (más punch). Rápido = controla los picos.",
          "Escuchas SOLO el golpe inicial que tu attack deja pasar sin comprimir. Si no oyes nada, el attack se está comiendo los transientes." },
        { "release", "RELEASE",
          "Cuánto tarda en soltar (volver a la normalidad) cuando la señal baja del threshold. Corto = suena más fuerte y vivo, puede bombear. Largo = más parejo y suave. AUTO: se adapta solo a la música.",
          "Escuchas lo que tu release MANTIENE abajo después de cada golpe, comparado con soltar de inmediato. Si oyes mucho, la cola se está aplastando." },
        { "knee", "KNEE",
          "Qué tan suave entra la compresión alrededor del threshold. 0 dB = entra de golpe (duro, se nota). Más dB = entra poco a poco (natural, transparente).",
          "Escuchas la diferencia entre tu knee y un knee duro: la compresión suavecita que pasa justo alrededor del threshold." },
        { "look", "LOOKAHEAD",
          "El compresor mira un poquito hacia adelante para bajar el volumen ANTES de que llegue el golpe. Atrapa los picos más rápidos sin distorsionar. Agrega ese mismo retraso al plugin.",
          "Escuchas lo que el lookahead atrapa de más: los picos que sin él se escaparían en el primer instante." },
        { "mix", "MIX",
          "Compresión en paralelo. 100 % = solo comprimido. Menos = mezcla la señal original con la comprimida: mantienes el golpe natural y sumas el cuerpo de la compresión.",
          "Escuchas SOLO la parte original (sin comprimir) que MIX le devuelve a la mezcla." },
        { "out", "OUTPUT",
          "El volumen de salida. Al comprimir el sonido baja; aquí lo recuperas (makeup gain). AUTO: lo compensa solo según threshold y ratio.",
          "Escucha IGUALADA: el plugin suena al mismo volumen que entra. Así comparas de verdad, porque lo más fuerte siempre parece mejor." },
        { "schpf", "SC FILTRO",
          "Filtro de graves del detector (sidechain). Hace que el compresor no reaccione tanto al bombo o al bajo, así no bombea todo con cada golpe grave. OFF = apagado.",
          "Escuchas lo que OYE el detector del compresor: la señal que decide cuándo comprimir, ya con el filtro." },
        { "todo", "Δ TODO",
          "Escuchas todo lo que el compresor le QUITA al sonido. Sirve para saber si te estás pasando.",
          "Escuchas todo lo que el compresor le QUITA al sonido. Si oyes la música completa y clara, estás comprimiendo demasiado." },
        { "style", "ESTILO",
          "LIMPIO: compresor moderno de estudio (tipo VCA): transparente, todas las perillas libres. ÓPTICO: como los clásicos de celda de luz: solo eliges cuánto comprime (THRESHOLD), OUTPUT y MIX; ratio, attack, release y knee los pone la celda (suave y musical, voces y bajo). VINTAGE: como un FET clásico de transistor: rápido y agresivo, release que se adapta y color que crece mientras más comprime; knee, lookahead y filtro quedan fijos. PUMP: el release sube el volumen a ritmo constante (10 dB por cada tiempo de release), así se oye cómo respira y bombea (efecto, EDM).",
          "" },
        { "detect", "DETECCIÓN",
          "PICO: reacciona a cada pico (bueno para controlar golpes). RMS: reacciona al volumen promedio, como el oído (más suave y natural, bueno para nivelar).",
          "" },
        { "scext", "SIDECHAIN",
          "INTERNO: el compresor escucha la misma pista. EXTERNO: escucha otra pista que mandas al sidechain del plugin (por ejemplo el bombo para que el bajo le abra espacio).",
          "" },
        { "undo", "DESHACER / REHACER", "Deshacen o rehacen el último cambio. Con el teclado: Cmd+Z deshace, Cmd+Shift+Z rehace.", "" },
        { "meter", "NIVEL DE SALIDA", "Lo que sale del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda prendida si se pasó; haz clic para apagarla.", "" },
        { "display", "LO QUE HACE EL COMPRESOR",
          "Los últimos 8 segundos. Gris: lo que entra. Azul: lo que sale. Rojo desde arriba: cuántos dB está bajando el compresor. Línea naranja: el threshold. Barra GR a la derecha: cuántos dB está bajando AHORA (la rayita blanca marca el máximo reciente).", "" },
        { "curve", "CURVA",
          "Cómo responde el compresor: abajo a la izquierda lo suave, arriba a la derecha lo fuerte. Debajo del threshold la línea sigue recta; arriba se dobla según la ratio. La bolita naranja es tu sonido ahora mismo.", "" },
        { "help", "AYUDA", "Abre la explicación completa de todo el plugin.", "" },
    };
    return t;
}

/** Why a control is locked in VINTAGE / ÓPTICO (shown in the bar when you hover it). */
inline const char* lockReason (int style, const juce::String& key)
{
    static const std::pair<const char*, const char*> v[] {
        { "knee",    "Un compresor FET clásico (de transistor, rápido y agresivo) no tiene perilla de knee: entra casi duro (3 dB), por eso suena con ataque y carácter." },
        { "look",    "Un FET clásico es tan rápido que no necesita mirar hacia adelante: sin lookahead y sin latencia." },
        { "schpf",   "El FET clásico no tiene filtro en el detector: reacciona a toda la señal, graves incluidos (por eso respira con el bombo)." },
        { "detect",  "El circuito FET reacciona a cada pico, no al promedio: queda fijo en PICO." },
        { "scext",   "El FET clásico no tiene entrada de sidechain: siempre se escucha a sí mismo (INTERNO)." },
    };
    if (style == Vintage)
    {
        for (auto& e : v) if (key == e.first) return e.second;
        return nullptr;
    }
    static const std::pair<const char*, const char*> r[] {
        { "ratio",   "Un compresor óptico real no tiene perilla de ratio: la celda de luz comprime suave, cerca de 3:1, y se pone más firme cuanto más fuerte le llega." },
        { "attack",  "La celda de luz tarda unos 10 ms en reaccionar y no se puede cambiar. Por eso deja pasar un poquito del golpe y suena natural." },
        { "release", "El release lo decide la celda: suelta rápido (unos 0,1 s) después de un golpe corto y lento (hasta 1,5 s) cuando estuvo comprimiendo mucho rato. Eso lo hace tan suave." },
        { "knee",    "La celda entra poco a poco por naturaleza: knee muy suave (12 dB), fijo." },
        { "look",    "Un óptico reacciona a lo que ya pasó, no mira hacia adelante: sin lookahead y sin latencia." },
        { "schpf",   "El óptico clásico no tiene filtro en el detector: la celda escucha toda la señal." },
        { "detect",  "La celda de luz reacciona al volumen promedio, no a cada pico: queda fija en RMS." },
        { "scext",   "El óptico clásico no tiene entrada de sidechain: siempre se escucha a sí mismo (INTERNO)." },
    };
    for (auto& e : r) if (key == e.first) return e.second;
    return nullptr;
}

inline const Teach* findTeach (const juce::String& key)
{
    for (auto& t : teachTexts()) if (key == t.key) return &t;
    return nullptr;
}
} // namespace lcomp

inline lach::HelpContent compHelp()
{
    using lach::u8;
    lach::HelpContent h { "LACH COMP",
        u8 ("Un compresor completo hecho para APRENDER a comprimir. Pasa el mouse por encima de cualquier control y abajo te dice qué hace. "
            "Toca los audífonos de una perilla y escuchas SOLO lo que esa perilla le está haciendo al sonido."), {} };
    lach::HelpSection knobs { u8 ("PERILLAS Y SUS AUDÍFONOS"), {} };
    lach::HelpSection rest { u8 ("MENÚS, PANTALLAS Y BOTONES"), {} };
    for (auto& t : lcomp::teachTexts())
    {
        juce::String text = u8 (t.what);
        if (juce::String (t.listen).isNotEmpty() && juce::String (t.key) != "todo") text << u8 ("  Audífonos: ") << u8 (t.listen);
        (juce::String (t.listen).isNotEmpty() ? knobs : rest).items.push_back ({ u8 (t.name), text });
    }
    knobs.items.push_back ({ u8 ("Doble clic"), u8 ("En cualquier perilla vuelve al valor de fábrica.") });
    rest.items.push_back ({ u8 ("Audífonos"), u8 ("Solo uno a la vez. Toca otra vez el mismo para volver al sonido normal. Cada uno tiene su propio auto-gain: lo que escuchas suena al mismo volumen que el sonido normal, aunque exageres la perilla, y al quitarlos no salta el volumen. Apágalos antes de exportar.") });
    rest.items.push_back ({ u8 ("Estilo ÓPTICO"), u8 ("Funciona como un compresor óptico clásico (celda de luz): RATIO, ATTACK, RELEASE, KNEE, LOOKAHEAD, SC FILTRO, DETECCIÓN y SIDECHAIN quedan bloqueados (en gris, con candado) porque ese aparato no los tiene. Pasa el mouse por encima de cada uno y te digo por qué. Tus ajustes se guardan y vuelven al cambiar de estilo.") });
    rest.items.push_back ({ u8 ("Estilo VINTAGE"), u8 ("Funciona como un compresor FET clásico: KNEE (fijo en 3 dB), LOOKAHEAD, SC FILTRO, DETECCIÓN (PICO) y SIDECHAIN quedan bloqueados porque ese aparato no los tiene. THRESHOLD, RATIO, ATTACK, RELEASE, MIX y OUTPUT siguen libres.") });
    rest.items.push_back ({ u8 ("Tamaño"), u8 ("Arrastra la esquina de abajo a la derecha para agrandar o achicar el plugin.") });
    h.sections = { knobs, rest };
    return h;
}
