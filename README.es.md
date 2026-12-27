# Dualito - ASIO® Dual Audio Devices

<img src="docs/images/dualito-icon.png" alt="Icono de Dualito" width="96"> <img src="docs/images/asio-compatible-logo.png" alt="Compatible con ASIO. ASIO es una marca registrada de Steinberg Media Technologies GmbH" width="102">

[English](README.md) · **Español**

**Usa dos interfaces de audio a la vez en un solo DAW de Windows.** Dualito es un driver ASIO de
64 bits, gratis y de código abierto, que une dos interfaces de audio ASIO, aunque sean de marcas
distintas, en un solo dispositivo. Graba por una y escucha por la otra, o usa las entradas y salidas
de las dos.

**[Descargar el instalador](https://github.com/80Legacy/dualito-asio-dual-audio-devices/releases/latest)** (Windows 10 u 11, 64 bits)

![Ventana de ajustes de Dualito en español: dos interfaces de audio, sus entradas y salidas, reloj principal y margen de seguridad](docs/images/dualito-es.png)

## Qué hace

- Une dos interfaces ASIO en un solo dispositivo, y tu DAW ve los canales de las dos.
- Mantiene los dos equipos sincronizados corrigiendo sin parar la diferencia entre sus relojes. El
  audio del equipo principal pasa sin tocarse; sólo se remuestrea el del otro.
- Declara su latencia, para que el DAW coloque lo grabado. Lo que las interfaces no declaran se puede
  [medir con un cable](#grabaciones-unos-milisegundos-tarde) y sumar.
- Sigue funcionando si se desconecta un equipo y pide al DAW que lo recargue cuando vuelve. Con los dos
  apagados, el DAW sigue abierto en silencio.
- Mantiene un icono junto al reloj de Windows, para hacer cambios rápidos con el DAW abierto o cerrado.
- Funciona en inglés y español. No modifica tu DAW.

## Instalar y usar

1. Cierra tu DAW y ejecuta `Dualito-Setup.exe`. El instalador todavía no tiene firma digital, así
   que Windows SmartScreen puede mostrar un aviso. También puedes [compilarlo tú](#compilar).
2. Abre **Dualito** desde el menú Inicio. Elige los dos equipos y cuál graba y cuál suena.
3. En los ajustes de audio de tu DAW, elige el dispositivo ASIO **Dualito - Dual Audio Devices**.
4. Baja el volumen de los monitores en la primera prueba.

### El icono junto al reloj

El icono de Dualito está en el área de notificación de Windows, junto al reloj, con el DAW abierto o
cerrado. Haz clic para abrir los ajustes, clic derecho para ir directo a los ajustes de cualquiera de
los dos equipos, o pasa el ratón por encima mientras el DAW usa Dualito para ver la latencia. Arranca
con Windows; en su menú puedes desactivarlo o cerrarlo.

![Menú del icono de Dualito, con los ajustes de Dualito y de cada interfaz de audio](docs/images/dualito-tray-es.png)

Al principio Windows esconde los iconos nuevos. Para tenerlo a la vista, pulsa la flecha **^** y
arrastra Dualito a la barra de tareas, o activa **Dualito - Dual Audio Devices** en Configuración >
Personalización > Barra de tareas > Otros iconos de la bandeja del sistema. Si no ves la
flecha **^**, esa lista es la única forma.

Para desinstalar Dualito, usa Configuración de Windows > Aplicaciones. Dualito no depende de la instalación de
tu DAW.

## Qué está probado

| Estado | Qué |
|---|---|
| Probado | Windows 11, Neural DSP Quad Cortex + Neve 1073 SPX-D a 48 kHz, con bloques de 64, 128 y 512, sin cortes en pruebas de hasta 7 minutos |
| Probado | Fender Studio Pro 8.2 abre los dos equipos y funciona sin cortes |
| Probado | Desconexiones, equipos ocupados y cambios de frecuencia, con equipos simulados |
| **Sin confirmar todavía** | Una grabación completa comprobada de oído |
| **Sin probar** | Cualquier otra interfaz (Focusrite, Allen & Heath SQ, etc.) y cualquier otro DAW (REAPER, Cubase, Ableton Live, FL Studio, etc.) |

Con un bloque de 128 a 48 kHz, la latencia declarada fue de unos 5 ms de entrada y 9 ms de salida:
14,3 ms en total. La ida y vuelta real, medida con un cable del Neve al Quad Cortex, fue de 17,8 ms. En
una prueba de 10 minutos no varió más de 0,1 ms tras el primer minuto; recién abiertos los equipos
puede moverse hasta 0,9 ms. Con la diferencia medida ya guardada, una toma en Studio Pro quedó a 0,1 ms
de su sitio en vez de 3,6 ms tarde. Ningún driver tiene latencia cero.

**¿Lo probaste con otros equipos?** [Cuéntanos cómo fue](https://github.com/80Legacy/dualito-asio-dual-audio-devices/issues/new/choose).
Los informes y las mejoras son bienvenidos: mira [CONTRIBUTING](CONTRIBUTING.md).

## Preguntas frecuentes

**¿Puedo usar dos interfaces de audio a la vez en Windows?**
Sí. La mayoría de los DAW sólo abren un driver ASIO a la vez. Dualito es ese driver, y por detrás
abre tus dos interfaces.

**¿Es como un dispositivo agregado (Aggregate Device) de Mac?**
Es la misma idea para ASIO en Windows, limitada a dos equipos.

**¿Puedo usar una interfaz de entrada y otra de salida?**
Sí, ése es el uso principal. Por ejemplo, grabar con un Quad Cortex y escuchar por un Neve.

**¿En qué se diferencia de ASIO4ALL o FlexASIO?**
Ésos llegan al equipo a través del audio de Windows. Dualito usa el driver ASIO propio de cada
interfaz.

**¿Los dos equipos necesitan la misma frecuencia de muestreo?**
No. Si es distinta, se convierte la del segundo. Aun así, lo mejor es usar la misma.

**¿Puedo usar dos equipos del mismo modelo?**
Sólo si el fabricante instala un driver ASIO distinto para cada unidad. Casi ninguno lo hace.

## Grabaciones unos milisegundos tarde

Dualito suma la latencia que declara el driver de cada fabricante y la suya. Si un equipo no declara
todo su retardo, lo grabado queda tarde por esa diferencia: 3,6 ms en la pareja que medimos. Para
corregirlo, compila las herramientas, cierra el DAW, silencia los monitores, conecta un cable de la
salida del equipo que reproduce a la entrada analógica 1 o 2 del que graba y ejecuta:

`loopback_test DualAudioDevices.dll 128 120 -20 1 result.csv save`

Reproduce barridos suaves, muestra la ida y vuelta real y la declarada, y guarda la diferencia para
esa pareja de equipos, frecuencia de muestreo y tamaño de bloque (aquí, 128). Repítelo con cada
tamaño de bloque que uses. Funciona cuando un equipo graba y el otro reproduce.

## Cómo funciona

Cada interfaz tiene su propio reloj, y dos relojes nunca van exactamente igual. El equipo
**principal**, por defecto el que graba, marca el ritmo. Un búfer sin bloqueos, un remuestreador
sinc y un control lento siguen la diferencia del otro equipo. El driver mide la regularidad de cada
equipo, así que la latencia puede cambiar un poco entre sesiones.

Ajustes y registro: `%APPDATA%\Dual Audio Devices`.

## Compilar

Requiere Visual Studio con C++. `./build.ps1` compila en `build\`. El instalador se crea con
[Inno Setup](https://jrsoftware.org/isinfo.php): `ISCC.exe installer\setup.iss`.

| Programa | Para qué |
|---|---|
| `bridge_test` | Deriva, pureza de audio y formatos, en tiempo simulado |
| `system_test DLL [n]` | La DLL completa con dos equipos simulados; compara latencia real y declarada |
| `loopback_test` | Ida y vuelta real por un cable, comparada con la latencia declarada |
| `live_test` | Equipos reales, con las salidas en silencio |
| `probe` | Lo que declara cada driver ASIO instalado |

## Licencia

[GPL-3.0](LICENSE). Incluye cabeceras del ASIO SDK de Steinberg bajo su opción GPLv3
([licencia](third_party/asio/LICENSE.txt)). El logo de ASIO es de Steinberg y no lo cubre la GPL.

ASIO es una marca registrada de Steinberg Media Technologies GmbH. Dualito es un proyecto
independiente, sin relación con Steinberg, Fender, Neural DSP, AMS Neve ni otra marca mencionada.
