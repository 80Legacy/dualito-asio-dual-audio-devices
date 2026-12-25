# Dual Audio Devices

Driver ASIO de 64 bits para Windows que une dos interfaces de audio en un solo dispositivo.
Sirve para grabar por una y escuchar por otra, o para usar las dos a la vez. Aparece en
Fender Studio Pro como **Dual Audio Devices** y no modifica el programa.

## Usarlo

1. Ejecuta `DualAudioDevices-Setup.exe` (se genera en `dist\`; ver «Compilar»).
2. En Studio Pro: Opciones > Configuración de audio > dispositivo **Dual Audio Devices**.
3. Pulsa **Panel de control** para elegir los dos equipos y marcar cuál graba y cuál suena.
   También está en el menú Inicio como «Dual Audio Devices».
4. En Configuración de la canción > Configuración de E/S, asigna los canales.

Se desinstala desde Configuración de Windows > Aplicaciones. No depende de la instalación de
Studio Pro.

## Cómo funciona

Cada interfaz tiene su propio reloj y nunca van exactamente igual. El equipo **principal** (por
defecto, el que graba) marca el ritmo y su audio pasa sin tocarse. El audio del otro equipo se
corrige de forma continua con un remuestreo de alta calidad que sigue la diferencia entre relojes.
La latencia extra es fija y se comunica a Studio Pro para que coloque bien lo grabado.

El driver mide la regularidad de cada equipo y la guarda, así que la latencia puede cambiar
ligeramente entre una sesión y la siguiente.

- Si los equipos no comparten frecuencia de muestreo, se convierte la del secundario.
- Si uno se desconecta, el otro sigue funcionando y los canales se conservan. Al volver a
  conectarlo se pide a Studio Pro que recargue el dispositivo.
- Ajustes y registro: `%APPDATA%\Dual Audio Devices`.

## Estado

Probado en Windows 11 con Fender Studio Pro 8.2.2, Neural DSP Quad Cortex y Neve 1073 SPX-D, a
48 kHz y con bloques de 64, 128 y 512: sin fallos de audio en las pruebas. Con 128 la latencia
declarada es de unos 5 ms de entrada y 9 ms de salida. El Quad Cortex sólo trabaja a 48 kHz.

Sin validar: otras interfaces y otros DAW. Baja el volumen de los monitores en la primera prueba.

## Compilar

Requiere Visual Studio con C++. `./build.ps1` compila en `build\`.

| Programa | Para qué |
|---|---|
| `bridge_test` | Deriva, pureza de audio y formatos, en tiempo simulado |
| `system_test DLL [n]` | La DLL completa con dos equipos simulados; compara latencia real y declarada |
| `live_test` | Equipos reales, con las salidas en silencio |
| `probe` | Lo que declara cada driver ASIO instalado |

Instalador: `ISCC.exe installer\setup.iss` (Inno Setup).

## Licencia

GPL-3.0. Incluye cabeceras del ASIO SDK de Steinberg bajo su opción GPLv3
(`third_party/asio/LICENSE.txt`). ASIO es una marca de Steinberg Media Technologies GmbH.

Proyecto independiente, sin relación con Fender, Neural DSP, AMS Neve ni Steinberg.
