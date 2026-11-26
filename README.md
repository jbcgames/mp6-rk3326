# Starlit Party — Fork RK3326 / PortMaster (`Mario Party 6`)

Adaptación y optimización de [iirg4x/mp6-native-port](https://github.com/iirg4x/mp6-native-port) (*Starlit Party*, port nativo de *Mario Party 6*) con el backend **OpenGL ES 3.0 / KMSDRM** (`third_party/aurora-gles`, basado en [encounter/aurora](https://github.com/encounter/aurora)) y soporte completo de los **81 minijuegos** usando las descompilaciones de [iirg4x/marioparty6](https://github.com/iirg4x/marioparty6), optimizado para consolas portátiles **Rockchip RK3326 / Mali-G31 MP2** bajo **PortMaster** (verificado en `dArkOS4Clone`, resolución nativa `640×480`).

> **Aviso legal (sin contenido con derechos de autor):** Ni este repositorio ni los paquetes de *Release* incluyen la imagen de disco del juego (`game.rvz` / `.iso` / `.gcm`), archivos extraídos del disco original ni arte protegido por derechos de autor. El binario `mp6-rk3326` se compila con `MP6_NO_DISC_ASSETS=1` (sin recursos incrustados en el ejecutable). Debes aportar tu propia copia legal de **Mario Party 6 (USA, `GP6E01`)** en `/roms/ports/mp6/game.rvz`. Este proyecto no está afiliado ni respaldado por Nintendo ni Hudson Soft.

---

## Estado y novedades en RK3326

### 1. Cobertura completa de modos y los 81 minijuegos
Todos los tableros del Modo Fiesta, Modo Solo, Modo Minijuegos, Modo Micrófono, Banco de Estrellas, Opciones, secuencia de apertura/créditos y **los 81 minijuegos del juego** funcionan de forma nativa (sin emulador):
- **34 minijuegos adicionales habilitados** respecto al port base (antes omitidos con `minigame-stub`), compilados en `compat/rk3326_extra_rel/` y `tools/rk3326_extra_minigames.py`:
  - **13 overlays en C**: `m601dll`, `m606dll`, `m607dll`, `m614dll`, `m615dll`, `m641dll`, `m645dll`, `m661dll`, `m663dll`, `m669dll`, `m678dll`, `m679dll`, `m699dll`.
  - **21 overlays en C++**: `m603dll`, `m604dll`, `m605dll`, `m610dll`, `m611dll`, `m622dll`, `m623dll`, `m624dll`, `m628dll`, `m634dll`, `m639dll`, `m648dll`, `m652dll`, `m653dll`, `m654dll`, `m655dll`, `m671dll`, `m672dll`, `m673dll`, `m677dll`, `m681dll`.

### 2. Optimizaciones gráficas, de rendimiento y estabilidad en Mali-G31 / RK3326
- **Lógica a `60 Hz` con renderizado adaptativo a `~30 FPS` (`MP6_RENDER_SKIP=1`)**: `VIWaitForRetrace()` alterna el renderizado manteniendo la simulación de juego, entradas y contadores a 60 Hz (`src/gx/aurora_bridge.c`, [compat/decomp/src/game/wipe.c.patch](compat/decomp/src/game/wipe.c.patch)).
- **Prevención de degradación progresiva de CPU/RAM en sesiones largas (`third_party/aurora-gles/lib/gx/command_processor.cpp`)**: `invalidate_dl_memory_ranges()` vacía inmediatamente el caché de display lists estáticas cuando `s_gxDiscArrayInvalidateGen` avanza y `store_static_dl_entry()` acota `s_dlVtxStates` a `512` entradas (~1.4 MB máx.), evitando la acumulación de decenas de miles de estados muertos (`>135 MB` / escaneo lineal que saturaba la CPU al 100% dejando la Mali-G31 inactiva).
- **Corrección de transiciones y liberación ANM (`wipe.c.patch`, `anim_native.c`, `malloc_direct.c`)**: `WipeExecAlways()` avanza `wipeData.time++`, libera `wipeData.image[0..1]` mediante `WipeImageRelease()` (comprobando `mp6_anim_is_registered()`) incluso en frames saltados por `MP6_RENDER_SKIP=1`, evitando pantallas blancas bloqueadas (`WIPE_TYPE_WHITE`) y cierres por `direct free bypassed ANM ownership teardown`; además `HuMemDirectFree()` registra un aviso con el llamador y aplica teardown automático seguro ante liberaciones directas de ANM.
- **Corrección de endianness big-endian → little-endian**: convertidas tablas crudas `u8[]` de cámara, luz, audio y puntos de ruta en `compat/rk3326_extra_rel/src/REL/m699Dll/main.c` y `m634DLL/scene.cpp` a estructuras tipadas nativas, restaurando la escena 3D completa de *Dunk Bros.* (`m699dll`).
- **Emparejamiento `GXBegin`/`GXEnd` y limpieza de FIFO GX**: añadidos `GXEnd()` faltantes en `m603DLL/{draw_dispatch,draw_node,ufo}.cpp` y `m699Dll/m699effect.c` (`gxwarn=0`).
- **Estabilidad de heap y C/C++ AArch64**:
  - `compat/decomp/src/game/actman.c.patch`: guarda `MGPLAYER *` en `obj->work[0..1]` mediante `memcpy` para evitar `free()` inválido al cerrar `m624dll`.
  - `m606Dll/camera.c` (inicialización segura de `overlayModel`) y `m605DLL/player_character.cpp` (prototipos y conversiones `Vector3` para Clang AArch64).
  - Enlace nativo de `libaurora_mtx.a` (`PSMTX*`/`PSVEC*`) también en compilación `--headless` (`tools/build.py`, `src/os/sdk_native.c`, `src/os/rel_section_reset.c`).
- **Integración PortMaster con pantalla de carga (*splash logo*)**:
  - `port/portmaster/mp6/MP6.sh` auto-detecta el controlador Mali (`libmali-bifrost-g31-rxp0-gbm.so`), selecciona el logo `Logo*.jpg` adaptado a la resolución del dispositivo (`sdl_resolution`), lo muestra con `sdl2imgshow -S fit -c "000000" -b mp6-rk3326` y libera DRM limpiamente al iniciar el juego.
  - Configura gobernadores de CPU/GPU/DMC, `zram0` (512 MiB), audio ALSA preservando el volumen de EmulationStation, mapeo nativo de `GO-Super Gamepad` y salida rápida con **`Select + Start`**.

---

## Verificación en hardware real (`RK3326 / Mali-G31 MP2`, `640×480`)

| Prueba | Alcance | Resultado observado |
|---|---|---|
| **Batería headless (34 nuevos minijuegos)** | `mp6-rk3326-headless`, `MP6_HEAP_CHECK=1` | **34 / 34 PASS** (`heap=0 err=0`). |
| **Barrido GLES3 con ventana (`MP6_RENDER_SKIP=1`)** | 34 nuevos minijuegos capturados e inspeccionados | **34 / 34** renders correctos (`0` crasheos/asertos), **`44.6–60.4 ticks/s`** estables (~23–30 FPS render / 60 Hz lógica; pico puntual en `m623dll` a `38.7–51.4`, `m603dll` `41.6–59.9`, `m699dll` `46.7–57.8`). |
| **Reentrada C++ en `selmenu`** | `selmenu → instdll → m628dll → resultdll` ×2 | `starts=2 rets=2 errs=0`, sin fugas ni corrupción de heap. |
| **Recorrido continuo de tablero** | `bootdll → fileseldll → mdseldll → mdpartydll → w01dll → instdll` (~200 s) | `45.5–60.0 ticks/s` en `w01dll`, `54.4–60.0` en menús, `0` underruns ALSA, guardado `.gci` verificado. |

---

## Instalación en PortMaster (RK3326)

1. Descarga el archivo `mp6-rk3326-<version>-portmaster.zip` (y verifica con `SHA256SUMS.txt`) desde **Releases**.
2. Extrae el contenido en `/roms/ports/` de tu consola para obtener:
   - `/roms/ports/Mario Party 6.sh`
   - `/roms/ports/mp6/MP6.sh`
   - `/roms/ports/mp6/mp6-rk3326`
   - `/roms/ports/mp6/mp6.gptk`
   - `/roms/ports/mp6/Logo*.jpg`
   - `/roms/ports/mp6/libs.aarch64/` (`libSDL3.so.0`, `libpng16.so.16`, `libstdc++.so.6`)
3. Coloca tu copia legal de **Mario Party 6 (USA, `GP6E01`)** en:
   ```text
   /roms/ports/mp6/game.rvz   # (también admite .iso o .gcm)
   ```
4. Lanza **Mario Party 6** desde EmulationStation → Ports.
   - **Salir del juego**: `Select + Start`.
   - **Partidas guardadas (`.gci`)**: `/roms/ports/mp6/saves/USA/Card A/`.
   - **Opciones en `MP6.sh`**: `MP6_RENDER_SKIP=1` (por defecto, ~30 FPS render / 60 Hz lógica; `0` para desactivar), `MP6_VSYNC=1`, `MP6_WIDESCREEN=0`.

---

## Compilación desde el código fuente

Requiere toolchain cruzado `aarch64-linux-gnu`, `clang++` y el sysroot RK3326 (`/opt/rk3326-sysroot`), además del submódulo/checkout de descompilación en `build/deps/marioparty6` (y `build/deps/marioparty6-full` para los 34 minijuegos extra):

```bash
# Binario principal PortMaster (GLES3 / KMSDRM, sin RmlUi ni recursos del disco)
python3 tools/build.py --target aarch64-rk3326 --windowed --configuration release
aarch64-linux-gnu-strip -o port/portmaster/mp6/mp6-rk3326 build/rk3326/mp6-rk3326

# Binario headless para regresión automatizada
python3 tools/build.py --target aarch64-rk3326 --headless --configuration release
aarch64-linux-gnu-strip -o port/portmaster/mp6/mp6-rk3326-headless build/rk3326/mp6-rk3326-headless
```

Consulta [docs/RK3326_PORT.md](docs/RK3326_PORT.md) para la guía detallada de RK3326, [docs/BUILDING.md](docs/BUILDING.md) para compilación en Windows/Android/Web y [docs/TESTING.md](docs/TESTING.md) para pruebas.

---

## Mapa del repositorio

| Directorio | Propósito |
|---|---|
| `src/` | Runtime nativo, puente GX/Aurora (`src/gx/`), audio, E/S de disco (`nod`) y host Linux |
| `include/` | Cabeceras del port y compatibilidad GameCube |
| `compat/` | Parches sobre descompilación (`compat/decomp/`) y adaptaciones de minijuegos extra (`compat/rk3326_extra_rel/`) |
| `third_party/aurora-gles/` | Capa Aurora adaptada para OpenGL ES 3.0 en Mali-G31 |
| `port/portmaster/` | Scripts de PortMaster (`Mario Party 6.sh`, `MP6.sh`), `mp6.gptk` y logos de inicio `Logo*.jpg` |
| `packaging/` | Empaquetado para Android y web |
| `res/` | Hojas de estilo y fuentes abiertas (`Inter`, `Alegreya SC`, `Material Symbols`) |
| `tools/`, `setup/`, `cmake/` | Scripts de compilación, toolchains y configuración |
| `docs/` | Documentación técnica ([docs/RK3326_PORT.md](docs/RK3326_PORT.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), etc.) |

---

## Aspectos legales y créditos

Este repositorio no contiene recursos ni código binario propietario extraído del juego. Todos los recursos de juego se leen en tiempo de ejecución desde la imagen de disco legal proporcionada por el usuario. La descompilación se consume en modo solo lectura según [docs/DECOMP_DEPENDENCY.md](docs/DECOMP_DEPENDENCY.md).

Basado en el trabajo de:
- [iirg4x/mp6-native-port](https://github.com/iirg4x/mp6-native-port) y [iirg4x/marioparty6](https://github.com/iirg4x/marioparty6) (*Starlit Party* y descompilación de *Mario Party 6*).
- El proyecto [Aurora](https://github.com/encounter/aurora) (encounter) y la comunidad de descompilación GC/Wii.
- [mariopartyrd/partyboard](https://github.com/mariopartyrd/partyboard), [ImWhoreHay](https://x.com/ImWhoreHay) (fuente *N64 Party*), justcamtro (UI original), [RmlUi](https://github.com/mikke89/RmlUi), [nod](https://github.com/encounter/nod), SDL3 y las fuentes bajo licencia abierta de `res/fonts/LICENSES.txt`.
- Adaptación RK3326 / Mali-G31 / PortMaster y verificación en hardware: **Jbcgames** (`@jbcgames`) con asistencia de desarrollo de **Antigravity**.
