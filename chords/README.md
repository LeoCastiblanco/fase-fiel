# LACH Chords · Generador de acordes

Instrumento (VST3 y AU) que **toca acordes completos con una sola tecla**, siempre dentro de tu tonalidad, con **bajo automático**, **progresiones por género** (pop, reggaetón, trap, afrobeat, R&B, lo-fi y HITS: progresiones sacadas de canciones exitosas, con nombres propios) y **su propio sintetizador** con 50 sonidos cálidos. Todo lo que toca sale también como **MIDI**, y la progresión se **arrastra a tu DAW** como clip.

![Interfaz](docs/interfaz.png)

## Paso a paso en Ableton Live

1. Crea una pista MIDI y pon **LACH Chords** como instrumento.
2. Arriba elige la **tonalidad** (por ejemplo A Menor) y un **estilo** (por ejemplo REGGAETÓN).
3. Toca en tu teclado: **las teclas blancas C D E F G A B tocan los 7 acordes de la tonalidad** (las negras añaden la 7ª). También puedes hacer clic en los **pads** o en el **piano**.
4. Los pads con un **punto rosa** son buenos acordes para tocar después.
5. Las **tarjetas** muestran una progresión típica del estilo. Cambia con **< >** o **AZAR**. Con **TOCAR CON EL DAW** encendido, al darle play a Ableton el plugin toca la progresión sola, a tempo.
6. ¿Te gustó? **Arrastra ACORDES y BAJO** (abajo a la derecha) a pistas MIDI de Ableton.

**Usar tus propios sonidos:** en otra pista MIDI elige "MIDI From: LACH Chords". Canal 1 = acordes, canal 2 = bajo.

## Página ACORDES

| Control | Para qué sirve |
| --- | --- |
| **TONALIDAD** | Nota y escala. Frigia y Menor armónica suenan muy bien en reggaetón y trap. |
| **ESTILO / PROGRESIÓN** | Progresiones típicas de cada género. Al elegir una, la escala cambia sola a la que corresponde. |
| **TOCAR CON EL DAW** | Toca la progresión sola cuando le das play, 1 acorde por compás (o 2 tiempos / 2 compases). |
| **VOLUMEN** | La perilla arriba a la derecha, al lado del medidor: el volumen general (es el mismo Volumen del sonido, se guarda con cada preset). |
| **DESHACER / REHACER** | Las flechas arriba, al lado de SONIDO: deshacen o rehacen el último cambio (perillas, acordes, presets). |
| **PROGRESIONES** | 148 progresiones: 16 por género (POP, REGGAETÓN, TRAP, AFROBEAT, R&B, LO-FI, HITS, LATINO, GOSPEL) y ELECTROPOP (4 de prueba, con voicings fijos diseñados a mano: notas pedal arriba y bajo que camina; se transponen con la tonalidad). Las de canciones famosas dicen ★ HIT (con nombre propio). Lista completa en docs/progresiones.md. **Clic derecho en una tarjeta** cambia ese acorde (tonalidad, dominantes secundarias, prestados, disminuidos de paso, color). |
| **COLOR** | Añade 7, 9, 11, 6, add9, **10** (la 3ª del acorde, mayor o menor, repetida arriba como nota más aguda), o cambia la 3ª por sus2/sus4. Un click deja solo ese color; **Shift + click** combina varios (por ejemplo sus4 + 9). **TIPO** fuerza Mayor, Menor, Disminuido o Aumentado. Las tensiones salen de la escala (por ejemplo F con 11 en C mayor da Fmaj7(#11)); si una tensión sería "nota de evitar" se omite y el pad dice "sin 11". En los dominantes se permiten b9 y b13 (E7(b9) en La menor armónica). |
| **REGISTRO** | Qué tan agudos o graves suenan los acordes. |
| **RASGUEO** | Separa las notas como una guitarra. |
| **HUMANO** | Pequeñas variaciones de tiempo y fuerza. |
| **APERTURA** | Cerrado (notas juntas), Abierto o Amplio (suena más grande). |
| **CONDUCCIÓN** | Cada acorde elige la inversión más cercana al anterior, como un pianista. |
| **BAJO** | El interruptor al lado del título prende o apaga el bajo sin perder cómo lo tienes. Modo: apagado, Raíz, Raíz + octava o Raíz + quinta, en tres octavas. |
| **ARPEGIADOR** | Toca el acorde nota por nota, a tempo con el DAW. Modo (arriba, abajo, arriba y abajo, al azar, acorde rítmico), velocidad (1/4 a 1/32, con tresillos), octavas, duración de cada nota y swing. |
| **RITMO** | Repite el acorde entero a tempo en la figura que elijas: redonda, blanca, negra, corchea, tresillo de corchea o semicorchea. Usa la duración y el swing del arpegiador. Si está prendido, manda sobre el arpegiador. |
| **TECLADO MIDI** | "Teclas blancas = grados" o "Nota real": cada nota toca el acorde de la tonalidad más cercano. |

## Página SONIDO

Tres motores propios: **ANALÓGICO** (dos osciladores y filtro), **FM** (campanas, pianos digitales) y **PIANO ELÉCTRICO** (tipo Rhodes / Wurli). Después: filtro con su envolvente, volumen (ataque, caída, sostenido, final), movimiento (LFO, vibrato, trémolo, **ANALÓGICO** = cada nota se desafina un poco distinto, como un sinte viejo) y efectos (**chorus, cinta con wow, delay a tempo y reverb**).

**Guardar tus sonidos:** ajusta las perillas y pulsa **GUARDAR** (arriba). Quedan en Música/LACH Chords/Presets y aparecen en la lista bajo "MIS SONIDOS". Doble clic en una perilla la devuelve a su valor inicial.

![Página de sonido](docs/interfaz-sonido.png)

**Tamaño de la ventana:** arrastra la esquina de abajo a la derecha (50 % a 200 %).

## Instalar a mano (Mac)

1. Descarga `LACHChords-macOS.zip` y ábrelo.
2. Copia `LACH Chords.vst3` a `/Library/Audio/Plug-Ins/VST3` (y `LACH Chords.component` a `/Library/Audio/Plug-Ins/Components` para Logic).
3. Como no está firmado por Apple, en Terminal: `sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Chords.vst3"`
4. Abre Ableton y en Preferencias > Plug-ins pulsa **Rescan**.
