# Mario Party 6 (`GP6E01`) — Native Port for RK3326 (PortMaster / OpenGL ES 3.0)

Native AArch64 port of **Mario Party 6 (USA / `GP6E01`)** targeting Rockchip **RK3326** handhelds (ARM Cortex-A35 quad-core, ~895 MiB RAM, Mali-G31 MP2 GPU with OpenGL ES 3.0 under KMSDRM / PortMaster).

## Architecture Overview
- **CPU / Memory Model**: Native AArch64 (`-no-pie -Wl,-Ttext-segment=0x10000000`, `PT_LOAD` < 4 GB) paired with a 256 MB low-4 GB arena reservation (`src/host/host_linux.c`) compatible with Linux kernel `4.4.189` (uses plain-hint `mmap` + `/proc/self/maps` overlap verification + `MAP_FIXED`, without `MAP_FIXED_NOREPLACE`).
- **Legal Disc Streaming (`nod`)**: Compiled with **`MP6_NO_DISC_ASSETS=1`** (zero disc bytes embedded in binaries or committed to the repository). Streams assets on demand from user-supplied `game.rvz` / `.iso` / `.gcm` via `src/dvd/dvd_nod.c`, and loads runtime DOL/`.rel` data tables via `src/dvd/dvd_dol_assets.c`.
- **Direct Boot**: Pre-boot RmlUi launcher (`MP6_NO_RMLUI=1`) and XeGTAO ambient occlusion (`MP6_NO_AO=1`) are omitted via `src/gx/ui/launcher_rk3326.c` and `src/gx/ambient_occlusion_stub.c` so the game boots straight into gameplay.
- **Graphics & Present (`third_party/aurora-gles/`)**: OpenGL ES 3.0 backend with `sdl2shim_present` (3 `EGLImage`-backed EFB slots decoupling the render worker from the KMSDRM display thread), Mali binary shader cache (`$MP6_USER_DIR/gpu-cache-v3/{pipeline_cache.db,program_binary_cache.db}`), and static HSF vertex/normal/ST/color marking (`GXSetArrayExt(..., leMode=2)` in `src/gx/gxarray_registry.c` / `src/hsf/hsf_load_native.c`).
- **30 FPS Render / 60.00 Hz Logic Pacing**: On RK3326 (`MP6_RENDER_SKIP` defaults to `1`), alternate non-wipe frames skip GX/Hu3D/font draw submission while game processes, physics, AI, camera/sprite/texture animation timers, audio (`32000 Hz` stereo S16 ALSA), and inputs continue advancing at **60.00 Hz**, with `GXCallStaticDisplayList` caching, batched memory/DL invalidation (`mp6_drain_pending_memory_invalidations`), mutable vertex tracking on `DCFlushRange`/`DCStoreRange*`, wipe-time blocking pipeline compile (`aurora_pipeline_cache_set_wait`), corrected single-period resnap anchoring, and clean `_exit(0)` shutdown after `mp6_audio_out_shutdown()` + `aurora_shutdown()`.

## Cross-Compilation (Linux / WSL2 x86_64 -> AArch64)
1. Pre-build Aurora GLES 3.0 archives (`build/rk3326-aurora/`):
   ```bash
   cmake -S third_party/aurora-gles -B build/rk3326-aurora -G Ninja \
     --toolchain=cmake/toolchains/aarch64-linux-gnu.cmake \
     -DCMAKE_BUILD_TYPE=Release \
     -DAURORA_ENABLE_GX=ON -DAURORA_ENABLE_DVD=ON -DAURORA_ENABLE_CARD=ON \
     -DAURORA_ENABLE_THP=ON -DAURORA_ENABLE_RMLUI=OFF
   ninja -C build/rk3326-aurora aurora_core aurora_gx aurora_main aurora_vi aurora_pad aurora_si aurora_card aurora_mtx aurora_dvd
   ```
2. Build and strip Release RK3326 binaries:
   ```bash
   python3 tools/build.py --target aarch64-rk3326 --windowed --configuration release
   python3 tools/build.py --target aarch64-rk3326 --headless --configuration release
   aarch64-linux-gnu-strip -o port/portmaster/mp6/mp6-rk3326 build/rk3326/mp6-rk3326
   aarch64-linux-gnu-strip -o port/portmaster/mp6/mp6-rk3326-headless build/rk3326/mp6-rk3326-headless
   ```

## PortMaster Installation on Console
1. Copy `port/portmaster/Mario Party 6.sh` to `/roms/ports/Mario Party 6.sh` and `port/portmaster/mp6/` to `/roms/ports/mp6/` (contains `MP6.sh`, `mp6.gptk`, `mp6-rk3326`, and `libs.aarch64/`).
2. Place your legal **Mario Party 6 (USA, `GP6E01`)** disc image at `/roms/ports/mp6/game.rvz` (`.iso` / `.gcm` also supported).
3. Launch **Mario Party 6** from EmulationStation -> Ports.
   - **Memory Card Saves**: Stored as GameCube `.gci` files under `/roms/ports/mp6/saves/USA/Card A/01-GP6E-MARIPA6.gci` (or `$MP6_USER_DIR/saves/USA/Card A/` when isolated).
   - **Exit Hotkey**: Press **`Select + Start`** (handled both natively in `aurora_bridge.c` and via `gptokeyb` + `mp6.gptk`).

## Measured Real-Hardware Verification (`dArkOS4Clone` RK3326 / Mali-G31 MP2, `640x480`)
Hardware governors via `MP6.sh`: CPU `schedutil` (`816–1200 MHz`), Mali GPU `performance` (`640 MHz`), DMC `performance` (`666 MHz`), `zram0` `512 MiB`, `oom_score_adj=-500`.

| Scene | Unoptimized Release (`60Hz` full draw) | Optimized Release (`30 FPS render / 60 Hz logic` + immutable HSF) | `VmRSS` / `MemAvail` | Temp |
|---|---|---|---|---|
| `bootdll` (Warning / Boot) | `58.3 ticks/s` | **`60.0 ticks/s`** (`game=0.35ms`, `endframe=2.4–3.5ms`) | ~168 MiB / ~632 MiB | ~61 °C |
| `w01Dll` (Towering Treetop) | `14.1–18.3 ticks/s` | **`25.5–47.7 ticks/s`** (`game=4.8–5.7ms`, `endframe=13.2–21.7ms`) | ~385 MiB / ~393 MiB | ~61.7 °C |
| `w02Dll` (E. Gadd's Garage) | `12.3–15.9 ticks/s` | **`28.4–34.8 ticks/s`** (`game=5.9–8.7ms`, `endframe=16.7–18.0ms`) | ~394 MiB / ~382 MiB | ~62.5 °C |
| `m602Dll` (Card Flip) | `13.9–14.6 ticks/s` | **`24.2–30.7 ticks/s`** (`game=3.3–4.7ms`, `endframe=20.5–29.5ms`) | ~380 MiB / ~394 MiB | ~62.1 °C |
| `m613Dll` (Mow Town) | `17.7–18.3 ticks/s` | **`39.1–43.0 ticks/s`** (`game=3.0–3.6ms`, `endframe=16.2–17.5ms`) | ~404 MiB / ~369 MiB | ~65.4 °C |
| `m620Dll` (Meadow Bloom) | `11.1–12.9 ticks/s` | **`13.8–19.7 ticks/s`** (`game=5.4–8.2ms`, `endframe=30.2–55.3ms`) | ~379 MiB / ~395 MiB | ~64.6 °C |

- **Audio**: ALSA `32000 Hz`, 2ch S16 active with `0` underruns across all runs (including `8,468` callbacks with `0` underruns over the 3-minute continuous soak).
- **Gamepad**: `GO-Super Gamepad` (`guid=1900bb3e4b4800000011000000010000`) auto-detected natively.
- **Save Persistence**: Confirmed `01-GP6E-MARIPA6.gci` (`41,024 B`) created in File Select and reloaded cleanly across restarts.
- **Continuous Retail Playthrough (`bootdll -> fileseldll -> mdseldll -> mdpartydll -> w01dll -> instdll`, ~200s, 50 captures / `10,198` ticks)**:
  - **Before fixes**: `w01dll` dropped to `20.2–26.1 ticks/s` (`[AURORA-SUB] drain: 55.6–88.6 ms`), `idle-slack` stalled up to `32.3 ms` on resnap, `w01dll` opening pan showed black sky/missing terrain during async shader compile (`529 ms`), and bent 3D dice numbers froze mid-twist.
  - **After fixes**: `[AURORA-SUB] drain` dropped to `14.5–27.7 ms` on `w01dll`; tickrate reached **`45.5–60.0 ticks/s` (23–30 FPS)** on `w01dll` (`54.4–60.0 ticks/s` on `fileseldll`, `54.2 ticks/s` on `mdseldll`, `59.1–60.0 ticks/s` on `mdpartydll`, `57.5–58.3 ticks/s` on `instdll`); `w01dll` sky/terrain rendered cleanly from frame 1 and 3D dice numbers animated uncorrupted; `0` crashes, `0` fatal errors, SoC temp `55.9–72.9 °C`.

## Full Minigame Expansion (34 Newly Enabled Overlays from `iirg4x/marioparty6`)
All **34 previously missing minigame overlays** (previously replaced by `minigame-stub`) were integrated via `build/deps/marioparty6-full` and `compat/rk3326_extra_rel/` with zero disc assets baked into the binaries:
- **13 C overlays**: `m601dll`, `m606dll`, `m607dll`, `m614dll`, `m615dll`, `m641dll`, `m645dll`, `m661dll`, `m663dll`, `m669dll`, `m678dll`, `m679dll`, `m699dll`.
- **21 C++ overlays**: `m603dll`, `m604dll`, `m605dll`, `m610dll`, `m611dll`, `m622dll`, `m623dll`, `m624dll`, `m628dll`, `m634dll`, `m639dll`, `m648dll`, `m652dll`, `m653dll`, `m654dll`, `m655dll`, `m671dll`, `m672dll`, `m673dll`, `m677dll`, `m681dll`.

### Key Engineering Fixes
- **Headless RK3326 `MTX`/`VEC` linkage** (`tools/build.py`, `src/os/sdk_native.c`, `src/os/rel_section_reset.c`): Linked `libaurora_mtx.a` with `-Wl,--whole-archive` under `-DMP6_HAS_AURORA_MTX=1` and added `PSMTX*`/`PSVEC*` forwarders so headless builds resolve 3D math natively with zero `[SDK] MTX.*` stub warnings.
- **`actman.c` dangling-free guard** (`compat/decomp/src/game/actman.c.patch`): Stored `MGPLAYER *` in `obj->work[0..1]` via `memcpy` rather than aliasing `obj->data` so `omDelObjEx` never attempts to free `actmanWork.player`.
- **Decomp & endianness overrides** (`compat/rk3326_extra_rel/`):
  - `m606Dll/camera.c`: Initialized `overlayModel = NULL` and guarded its draw-mode dereference to eliminate uninitialized-pointer UB.
  - `m605DLL/player_character.cpp`: Added forward declaration for `fn_1_822C` and explicit `Vector3` casts for AArch64 C++ compilation.
  - `m699Dll/main.c` & `m634DLL/scene.cpp`: Converted raw big-endian GameCube `u8[]` camera/light/point tables to native little-endian typed structs (`OM_CAMERA_VIEW`, `Vec`, `M699AudioRange`).
  - `m603DLL/{draw_dispatch,draw_node,ufo}.cpp` & `m699Dll/m699effect.c`: Paired every `GXBegin(...)` vertex block with `GXEnd()` to eliminate Aurora FIFO byte-count mismatch warnings (`gxwarn=0`).
- **60 Hz wipe counter under frame skip** (`compat/decomp/src/game/wipe.c.patch`): Advanced `wipeData.time++` and transition state completion even when `mp6_rk3326_skip_draw_active()` skips rendering a frame under `MP6_RENDER_SKIP=1`, preventing white wipes (`WipeCreate(..., WIPE_TYPE_WHITE, 60)` in `m603dll`) from hanging one tick short of completion.

### Hardware Verification Summary (`MP6_RENDER_SKIP=1`, `640x480`)
- **Headless (34/34 pass)**: All 34 newly added minigames completed cleanly (`heap=0 err=0`) in headless execution on RK3326.
- **Windowed GLES3 (34/34 visually verified)**: Captured and inspected screenshots of all 34 overlays with `0` crashes/asserts; steady-state performance held **~45–60 `ticks/s`** (`~23–30 FPS` rendered / `60 Hz` logic, with `m672dll` at `44.6–49.1 ticks/s`, a brief `m623dll` dip to `38.7–51.4 ticks/s`, and `m603dll`/`m699dll` at `41.6–59.9 ticks/s` and `46.7–57.8 ticks/s` with `gxwarn=0`).
- **Overlay Re-entry (`selmenu -> instdll -> m628dll -> resultdll -> selmenu -> instdll -> m628dll -> resultdll`)**: Verified cleanly (`starts=2 rets=2 errs=0`) in windowed GLES3 mode on RK3326.


