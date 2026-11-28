# Super Mario Land Native Collection

[English](README.md) · Español

Proyecto no oficial de recompilación estática híbrida y frontend ligero para Windows, para las cuatro ediciones de Super Mario Land y Super Mario Land 2 (originales y DX). Las dos ediciones de Land 2 son experimentales. [Estado y pruebas de la colección](COLLECTION.md). Orientado a equipos de pocos recursos. **No incluye ROMs, parches IPS, código generado del juego ni ejecutables jugables.** Aportá tus propios archivos obtenidos legalmente.

## Características

- Win32 x86, objetivo de instrucciones i486, gráficos GDI y audio WaveOut.
- Recompilación AOT híbrida con intérprete de respaldo; sin JIT.
- Resolución interna de 160 × 144, escalado adaptable sin filtros, modos 10:9 y estirado, pantalla completa sin cambiar la resolución del escritorio.
- DX auténtico con gráficos Game Boy Color, no un filtro de color.
- Modo ligero y guardado automático de SRAM en las ediciones con batería; bloqueo contra escrituras simultáneas.
- Preferencias por edición, contador FPS (F4), mando WinMM y asistente gráfico de importación ZIP por hash.
- Sin SDL, ImGui ni DirectX en el ejecutable final.

## Capturas de pantalla

<table>
<tr><th>Super Mario Land (monocromático)</th><th>Super Mario Land DX 2.0</th></tr>
<tr><td><img src="assets/screenshots/screenshot-mono.png" width="320" alt="Juego monocromático"></td><td><img src="assets/screenshots/screenshot-dx.png" width="320" alt="Juego DX a color"></td></tr>
</table>

Fotogramas de pruebas anteriores del motor, recortados y redimensionados; la imagen monocromática se redujo a cuatro colores. Los gráficos del juego pertenecen a sus respectivos titulares.

### Compilador portable

![Reconstrucción ilustrativa del compilador portable](assets/screenshots/builder-preview.svg)

*Ilustración basada en el código actual de Windows Forms, no una captura de la aplicación ejecutándose en Windows.*

## Compilar en Windows 10/11 x64

1. Descargá o cloná el repositorio en una carpeta con permisos de escritura.
2. Abrí **`Abrir compilador.cmd`**. La interfaz gráfica usa Windows PowerShell 5.1 y Windows Forms.
3. Elegí una edición, ambas de Land 1 o **Coleccion completa (4 ediciones)** y pulsá **Compilar**. Importá tus ROMs y el IPS cuando se soliciten. Consultá [nombres y hashes requeridos](roms/README.md).
4. La primera vez se descargan Python y LLVM-MinGW portables en `.herramientas/` (aproximadamente 156 MiB; reservá 2 GB libres). Las siguientes compilaciones pueden reutilizarlos sin conexión. No se requiere administrador.
5. Las herramientas generan el código y las tablas AOT localmente. Abrí **`salida/Coleccion.exe`** para elegir entre las ediciones que compilaste. Elegí un proceso simultáneo si tenés poca RAM.

El lanzador opcional `Compilador.exe` se puede construir con `compilador/build_launcher.py`, configurando CLANG y LLD_LINK. No se distribuye ni es necesario. Windows 95 es un objetivo de compatibilidad **aún no verificado**, no un sistema certificado.

### Línea de comandos

Con Python 3, compilador C++20 de host y Clang/LLD, colocá primero los archivos requeridos en `roms/`:

```sh
python compilar.py --game mono --jobs 2
python compilar.py --game dx --jobs 2
python compilar.py --game both --jobs 1
python compilar.py --game sml2dx --jobs 2
python compilar.py --game all --jobs 2
```

CLANG, LLD_LINK y CXX permiten indicar las herramientas; en Windows el compilador C++ debe apuntar a x86-64 MinGW. Usá `--out-dir` para cambiar la salida. `python preparar_roms.py --game mono` (o dx) genera únicamente las fuentes locales. Borrá `build/local/` para forzar la regeneración.

## Controles

| Tecla | Acción |
|---|---|
| Flechas | Movimiento |
| X | A / saltar |
| Z | B / correr o disparar |
| Enter | Start |
| Shift | Select |
| P / Esc | Pausa |
| F2 | Modo ligero |
| F3 | Original 10:9 / estirar |
| F11 | Pantalla completa / ventana |

En Land 1 DX, Shift selecciona OPTIONS, Enter abre el menú, Shift recorre las opciones, Z cambia el valor y Enter cierra. La SRAM se guarda en `smldx.sav`. Land 2 usa `sml2.sav` y Land 2 DX usa `sml2dx.sav`.

## Código y pruebas

- `recomp/`: motor y recompilador C++ con avisos originales.
- `win95/`: frontend Win32 y compilación.
- `aot/generate.py`: traduce offsets inmutables dentro de cada banco; las excepciones usan el intérprete. Los perfiles privados de RAM no se distribuyen, por lo que esta edición no es idéntica byte a byte a compilaciones privadas.
- `compilador/`: interfaz y herramientas portables.
- `stability/`: pruebas. [CI sin ROMs](../../actions/workflows/ci.yml) verifica componentes aislados; no certifica partidas completas ni Windows 95. Las regresiones con ROMs pueden ejecutarse localmente mediante `python stability/probar-hibrido.py` en Linux, después de preparar ambos juegos.

No fuerces la inclusión de ROMs, parches, código generado o juegos compilados en Git.

## Licencia y créditos

MIT para el motor autorizado y las modificaciones. Conservá los avisos originales. Consultá [LICENSE](LICENSE), [CREDITS.md](CREDITS.md) y [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). La licencia no cubre el juego de Nintendo, sus recursos, el parche de Toruzz ni los datos generados localmente. Proyecto no afiliado ni respaldado por Nintendo o Toruzz.

## Linux (experimental)

Frontend nativo X11/ALSA sin SDL. Compilá con `python3 linux/build.py --game all --jobs 2`. [Dependencias, controles y limitaciones](COLLECTION.md#native-linux-frontend-experimental).
