# LACH Sound Replacement · Kick replacer

(Antes se llamaba Pimp My Sound. Tus sesiones guardadas lo siguen abriendo.)

Plugin (VST3 y AU) que refuerza o reemplaza el **bombo (kick)** de tu pista con el sample de bombo que tú elijas, **siempre en fase** con el bombo original.

![Interfaz](docs/interfaz.png)

## Qué hace

1. **Escucha** la pista y detecta cada golpe (aunque el golpe anterior siga sonando).
2. **Alinea** cada sample con el golpe original con precisión de una fracción de muestra: compara la forma de onda del sample con la del original y lo coloca donde mejor coinciden. Si el sample está con la polaridad al revés, lo da vuelta solo (FASE AUTO).
3. **Mezcla** el sample con la pista original (WET / DRY). Como los dos están en fase, al mezclarlos no se pierde grave ni aparece ese sonido "hueco" de cancelación.

El plugin trabaja con una latencia fija de 35 ms que tu DAW compensa sola (no la vas a notar al mezclar).

## Controles

| Control | Para qué sirve |
| --- | --- |
| **ON** | Activa o apaga el reemplazo. |
| **LED azul** | Parpadea con cada golpe detectado. |
| **CARGAR** | Carga tu propio sample (WAV, AIFF, FLAC, MP3). Más rápido: **arrastra el archivo** desde el Finder o desde el navegador de Ableton y suéltalo en cualquier parte del plugin. |
| **INTERNO** | Vuelve al sonido interno. |
| **UMBRAL** | Desde qué volumen se considera un golpe. También lo puedes mover **arrastrando la línea naranja en la pantalla**. Bájalo para que agarre las ghost notes, súbelo para ignorarlas. |
| **RETRIGGER** | Tiempo mínimo entre golpes. Súbelo si salen golpes dobles. |
| **LOW CUT** | El detector ignora lo que está por debajo de esta frecuencia (retumbe, bajo, tom de piso). En 20 Hz está apagado. No cambia cómo suena el sample. |
| **HIGH CUT** | El detector ignora lo que está por encima de esta frecuencia (caja, platos). No cambia cómo suena el sample. |
| **DINÁMICA** | 100 % (por defecto): cada golpe del sample suena tan fuerte como el golpe original, así que los golpes suaves siguen suaves y los crescendos se notan. 0 %: todos los golpes iguales. |
| **NIVEL** | Volumen del sample. |
| **OFFSET** | Ajuste fino a mano. Déjalo en 0 para fase perfecta. |
| **FASE AUTO** | Invierte el sample si su polaridad está al revés respecto al original. |
| **WET / DRY** | 0 %: solo la pista original. 100 %: solo los samples. |
| **SALIDA** | Volumen final. |

**Pantalla:** abajo ves los últimos 3 segundos: tu bombo original en morado, el sample en verde y una línea verde donde entra cada golpe del sample. La línea blanca es lo que escucha el detector, y la línea naranja es el UMBRAL. Si la línea blanca pasa por encima de la naranja, ese golpe dispara el sample; si se queda en la zona oscura del medio, se ignora. Arrastra la línea naranja con el mouse para moverla (doble clic la devuelve a su valor inicial).

**DESHACER / REHACER (arriba):** deshace o rehace los cambios de perillas, botones y de la línea de UMBRAL, uno por uno. (Cargar un sample no se deshace: usa INTERNO o vuelve a cargar el anterior.)

**Medidor de SALIDA (arriba a la derecha):** verde mientras todo está bien, amarillo cerca del máximo y rojo si se pasa. La luz **CLIP** se prende si la salida llega a 0 dB; haz clic en el medidor para apagarla.

**Tamaño de la ventana:** arrastra la esquina de abajo a la derecha para hacer el plugin más grande o más pequeño (de 50 % a 200 %). Mantiene la forma y se guarda con tu sesión.

**Consejo:** pon el plugin en la pista del micrófono de bombo. Si lo pones en una pista con toda la batería, usa UMBRAL, LOW CUT y HIGH CUT para que solo detecte el bombo.

## Cómo conseguir el plugin

Cada vez que se sube código a GitHub, GitHub Actions compila el plugin para **Mac** (VST3 + AU, Intel y Apple Silicon), **Windows** (VST3) y Linux. Los archivos aparecen en la pestaña **Actions** → la última ejecución → **Artifacts**.

### Instalar

- **Mac:** copia `LACH Sound Replacement.vst3` a `/Library/Audio/Plug-Ins/VST3/` y `LACH Sound Replacement.component` a `/Library/Audio/Plug-Ins/Components/`. Como el plugin no está firmado por Apple, la primera vez abre la Terminal y ejecuta:
  `xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/LACH Sound Replacement.vst3" "/Library/Audio/Plug-Ins/Components/LACH Sound Replacement.component"`
- **Windows:** copia `LACH Sound Replacement.vst3` a `C:\Program Files\Common Files\VST3\`.

Luego vuelve a escanear plugins en tu DAW.

## Compilar en tu computadora (opcional)

Necesitas CMake y un compilador (Xcode en Mac, Visual Studio en Windows):

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

JUCE se descarga solo. El programa de pruebas (`FaseFielTests`) comprueba que los samples caen en fase con el original.

## Licencia

Construido con [JUCE](https://juce.com). Para uso personal no hay problema. Si algún día quieres vender el plugin, revisa antes las condiciones de licencia de JUCE en juce.com (tiene una opción gratuita para ingresos pequeños y licencias de pago).
