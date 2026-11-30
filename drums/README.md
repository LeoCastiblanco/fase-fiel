# LACH Drums · Alineador de batería multicanal

(Antes se llamaba Pimp My Drums. Las canciones guardadas con el nombre viejo abren igual.)

Plugin (VST3 y AU) que **pega la batería a la grilla en todas las pistas a la vez** (bombo, caja, toms, overheads, room... 15 o más) **sin desfasar los micrófonos**: le das **ALINEAR** y listo.

![Interfaz](docs/interfaz.png)

## Por qué no se desfasa

La regla de oro: **un solo mapa de edición para toda la batería**. Cada pista se corta **en el mismo punto** y cada pedazo se mueve **exactamente la misma cantidad de muestras** en todas las pistas. Así la distancia en el tiempo entre micrófonos (que es la fase) queda idéntica a la grabación. Las pruebas lo comprueban muestra por muestra.

Cómo se mueve cada golpe:
- **El corte va antes del golpe, nunca encima del ataque.** El plugin busca, entre 2 y 20 ms antes, el momento en que **toda la batería está más callada** (así no parte un hi-hat o un tom que entra justo antes).
- **Golpe adelantado:** se acorta el pedazo anterior. **Golpe atrasado:** el hueco se rellena con la **cola del golpe anterior** (nunca silencio, nunca un segundo ataque).
- **Fades de 4 ms con curva**, que se adaptan en cada pista: potencia constante en colas tipo ruido (crash, ride), ganancia constante en colas tonales (bombo). Sin clicks ni bajones de volumen, también con un crash largo sonando encima de los cortes.
- Golpes de la misma línea de la grilla (un flam, un hi-hat justo antes del bombo) se mueven **juntos**, guiados por el más fuerte.
- Si un golpe ya está casi en la grilla, **no se corta**.
- Si un micrófono SIGUE tiene un golpe que empieza un poco antes del de la GUÍA (un repique, un flam, un hi-hat adelantado), el corte va **antes** de ese golpe, para que se mueva junto y no quede atrás.

## Cómo funciona en Ableton

Ableton no deja que un plugin edite los clips, así que el plugin **graba lo que suena** y lo vuelve a tocar ya alineado. Tus clips originales nunca se tocan: apaga el plugin en Ableton y oyes el original.

1. Pon **LACH Drums** en **cada pista de batería**. Las copias se conectan solas entre ellas (no hay que rutear nada).
2. En las pistas que marcan los golpes (normalmente **bombo** y **caja**) elige **GUÍA**. Las demás quedan en **SIGUE**. La primera copia que pones ya arranca en GUÍA.
3. Dale **PLAY** a la parte que quieres editar (puede ser la canción entera, hasta 10 minutos). Todas las copias graban a la vez.
4. Dale **ALINEAR** en cualquiera de las copias: se alinean **todas** juntas.
5. Dale **PLAY** otra vez: cada pista suena pegada a la grilla.
6. (Opcional) **EXPORTAR WAVS**: guarda cada pista alineada en `Música/LACH Drums`. Empiezan en el compás 1: arrástralas a tus pistas.

**La pantalla:**
- **Izquierda:** todas las pistas que tienen el plugin, desde cualquier copia que abras. Ves la onda **original** (marrón) y la **alineada** (verde; antes de ALINEAR lo grabado se ve ámbar), las **líneas punteadas son los cortes, iguales en todas las pistas**, y la grilla. Clic en **GUÍA/SIGUE** para cambiar el modo de esa pista. Doble clic en el nombre para renombrarla. Rueda: más pistas (scroll). Cmd + rueda o pellizcar: zoom. Arrastra la onda para moverte, doble clic para volver a seguir la canción.
- **Derecha, FASE EN VIVO:** cada pista comparada con la REF (la primera GUÍA) mientras suena. La barra rellena es **lo que suena ahora**, el marco es **la grabación original**. Si coinciden (✓), la fase entre esos micrófonos está intacta. Arriba: **TODO EN FASE**.

## Controles

| Control | Para qué sirve |
| --- | --- |
| **ALINEAR** | Busca los golpes en las pistas GUÍA y alinea toda la batería. Vuelve a dárselo si cambias algo en las pistas. |
| **CUÁNTO** | 100 %: pegado a la grilla. Menos: se acerca a la grilla pero conserva parte del groove. Se aplica al momento. |
| **ESTA PISTA: GUÍA / SIGUE** | GUÍA dice dónde están los golpes. SIGUE se mueve igual que las GUÍA. |
| **Compases** | Abajo de las ondas: el número de cada compás (y con zoom, cada tiempo: 12.3). Arriba a la derecha de la pantalla: **COMPÁS** y tiempo donde va Ableton. |
| **DESHACER / REHACER** (arriba) | Deshace o rehace el último cambio: ALINEAR, CUÁNTO, la grilla (figura y recto/tresillo/auto) o un golpe movido a mano. Guarda hasta 50 pasos. |
| **SALIDA** (arriba a la derecha) | Medidor de lo que sale de esta pista: verde normal, amarillo cerca del tope, rojo arriba de -1 dB. La luz **CLIP** se prende si algo pasó de 0 dB; haz clic en el medidor para apagarla. |
| **Flechitas (mover a mano)** | Cada flechita marca dónde cae un golpe. Arrástrala para ponerlo a mano: se pega a la línea más cercana de la grilla (recta o tresillo) y **todas las pistas lo siguen**. Con **Cmd** apretado no se pega. Doble clic en la flechita: vuelve a automático. Las flechitas puestas a mano se ven verdes. |
| **Tamaño de la ventana** | Arrastra la esquina de abajo a la derecha: todo crece o se achica igual (de 50 % a 200 %). Cada pista recuerda su tamaño con la canción. |
| **GRILLA** | Figura: negras (1/4), corcheas (1/8), semicorcheas (1/16) o fusas (1/32). |
| **RECTO / TRESILLO / AUTO** | **RECTO**: grilla normal. **TRESILLO**: 3 golpes en el tiempo de 2 (tresillo de negra, de corchea o de semicorchea, según la figura elegida). **AUTO**: decide tiempo por tiempo si lo tocaste recto o en tresillo (solo marca tresillo cuando hay golpes claramente en tresillo; si se equivoca en un golpe, arrastra su flechita), ideal para música latina que mezcla los dos. En la pantalla, los tiempos en tresillo se ven teñidos y con un pequeño "3". |
| **EXPORTAR WAVS** | Una WAV por pista, ya alineada. |

**Consejos**
- Tempo fijo (esta versión no sigue cambios de tempo).
- La edición se guarda con tu proyecto: al abrirlo de nuevo, el plugin la recupera solo (las grabaciones quedan en `Música/LACH Drums/Capturas`).
- Si cambias los clips después de alinear, dale PLAY de nuevo a esa parte y otra vez ALINEAR.

## Descargar e instalar (Mac)

Descarga directa (siempre la última versión):
**https://github.com/LeoCastiblanco/fase-fiel/releases/download/drums-descarga/PimpMyDrums-macOS.zip**

1. Abre el zip.
2. Copia `LACH Drums.vst3` a `/Library/Audio/Plug-Ins/VST3/` (y si quieres `LACH Drums.component` a `/Library/Audio/Plug-Ins/Components/`).
3. Abre la **Terminal** y pega esto (te pide tu contraseña de la Mac; al escribirla no se ve nada, es normal):
   ```
   sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Drums.vst3" "/Library/Audio/Plug-Ins/Components/LACH Drums.component"
   ```
4. En Ableton: **Settings → Plug-Ins → Rescan**. Aparece en **Plug-Ins → LEO → LACH Drums**.

**Windows:** copia `LACH Drums.vst3` a `C:\Program Files\Common Files\VST3\`.

## Compilar (opcional)

```
cd drums
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El programa de pruebas (`PimpMyDrumsTests`) arma una batería sintética de 6 micrófonos (bombo, caja, hi-hat, overheads con un crash largo, room) tocada suelta contra la grilla y comprueba: que encuentra todos los golpes, que quedan en la grilla (peor caso ~0,5 ms), que un groove en tresillo queda en la grilla de tresillo y que AUTO separa compases rectos de compases en tresillo, que los 6 micrófonos se mueven exactamente igual (error 0), que ningún golpe se duplica, que los fades no hacen click ni bajan el volumen del crash, y que 6 copias del plugin en un host simulado se encuentran, graban, alinean, exportan y guardan la edición.

## Licencia

Construido con [JUCE](https://juce.com). Para uso personal no hay problema. Si algún día lo vendes, revisa las condiciones de licencia de JUCE.
