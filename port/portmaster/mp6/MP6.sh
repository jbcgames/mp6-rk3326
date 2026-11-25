#!/bin/bash
# =============================================================================
# PortMaster Launch Script for Mario Party 6 (Starlit Party / GP6E01)
# Target: Rockchip RK3326 / Mali-G31 MP2 / OpenGL ES 3.0 / KMSDRM
# =============================================================================

# Pre-kill any stale instances to ensure DRM master and inputs are free
sudo killall -9 mp6-rk3326 mp6-rk3326-headless gptokeyb gptokeyb2 sdl2imgshow sdl2imgshow.aarch64 2>/dev/null || true

GAMEDIR="$(cd "$(dirname "$0")" && pwd)"
cd "$GAMEDIR" || exit 1

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -z "${controlfolder:-}" ]; then
  if [ -d "/opt/system/Tools/PortMaster/" ]; then
    controlfolder="/opt/system/Tools/PortMaster"
  elif [ -d "/opt/tools/PortMaster/" ]; then
    controlfolder="/opt/tools/PortMaster"
  elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
    controlfolder="$XDG_DATA_HOME/PortMaster"
  else
    controlfolder="/roms/ports/PortMaster"
  fi
fi

[ -f "$controlfolder/control.txt" ] && source "$controlfolder/control.txt"
[ -f "${controlfolder}/mod_${CFW_NAME:-}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
type get_controls >/dev/null 2>&1 && get_controls

export MP6_HOST_BASE="$GAMEDIR"
export MP6_USER_DIR="${MP6_USER_DIR:-$GAMEDIR}"
export HOME="$MP6_USER_DIR"
mkdir -p "$MP6_USER_DIR/saves"

> "$MP6_USER_DIR/log.txt" && exec > >(tee "$MP6_USER_DIR/log.txt") 2>&1

echo "=================================================="
echo "Starting Mario Party 6 - Starlit Party (RK3326)"
echo "Date: $(date)"
echo "Target: RK3326 Mali-G31 MP2 KMSDRM (OpenGL ES 3.0)"
echo "=================================================="

# =============================================================================
# 1. AUTO-DETECT MALI GPU DRIVER & CREATE SYMLINKS (needed by splash & game)
# =============================================================================
MALI_TMP="/tmp/mp6_mali"
rm -rf "$MALI_TMP"
mkdir -p "$MALI_TMP"

MALI_BLOB=""
if [ -f "$GAMEDIR/libs.aarch64/libmali-bifrost-g31-rxp0-gbm.so" ]; then
  MALI_BLOB="$GAMEDIR/libs.aarch64/libmali-bifrost-g31-rxp0-gbm.so"
elif [ -f "/usr/lib/aarch64-linux-gnu/libmali-bifrost-g31-rxp0-gbm.so" ]; then
  MALI_BLOB="/usr/lib/aarch64-linux-gnu/libmali-bifrost-g31-rxp0-gbm.so"
elif [ -f "/usr/lib/aarch64-linux-gnu/libMali.so" ]; then
  MALI_BLOB="/usr/lib/aarch64-linux-gnu/libMali.so"
else
  MALI_BLOB=$(find /usr/lib -name "libmali-bifrost-g31-*.so" -o -name "libMali.so" -o -name "libmali.so" 2>/dev/null | head -n 1 || true)
fi

if [ -n "$MALI_BLOB" ]; then
  for soname in libEGL.so libEGL.so.1 libGLESv2.so libGLESv2.so.2 libgbm.so libgbm.so.1; do
    ln -sf "$MALI_BLOB" "$MALI_TMP/$soname"
  done
  echo "[mali] Using Mali blob: $MALI_BLOB"
fi

# =============================================================================
# 2. SPLASH / LOADING SCREEN (Resolution-matched, centered, exits on binary)
# =============================================================================
SPLASH_PID=""
cleanup() {
  [ -n "$SPLASH_PID" ] && kill -9 "$SPLASH_PID" 2>/dev/null || true
  rm -rf "$MALI_TMP"
}
trap cleanup EXIT

CUR_RES=""
if [ -x "$controlfolder/sdl_resolution.${DEVICE_ARCH:-aarch64}" ]; then
  CUR_RES=$("$controlfolder/sdl_resolution.${DEVICE_ARCH:-aarch64}" 2>/dev/null | grep -a 'Current' | awk -F ': ' '{print $2}')
fi
if [ -z "$CUR_RES" ] && [ -n "${DISPLAY_WIDTH:-}" ] && [ -n "${DISPLAY_HEIGHT:-}" ]; then
  CUR_RES="${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}"
fi
if [ -z "$CUR_RES" ] && [ -f "/sys/class/graphics/fb0/virtual_size" ]; then
  CUR_RES=$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null | tr ',' 'x')
fi
[ -z "$CUR_RES" ] && CUR_RES="640x480"

SPLASH_IMG=""
if [ -f "$GAMEDIR/Logo_${CUR_RES}.jpg" ]; then
  SPLASH_IMG="$GAMEDIR/Logo_${CUR_RES}.jpg"
fi

if [ -z "$SPLASH_IMG" ] && [ -n "$CUR_RES" ]; then
  RES_W=$(echo "$CUR_RES" | cut -d'x' -f 1)
  RES_H=$(echo "$CUR_RES" | cut -d'x' -f 2)
  if [ -n "$RES_W" ] && [ -n "$RES_H" ] && [ "$RES_H" -gt 0 ]; then
    RATIO=$(( (RES_W * 100) / RES_H ))
    if [ "$RATIO" -ge 165 ]; then
      [ -f "$GAMEDIR/Logo_16x9.jpg" ] && SPLASH_IMG="$GAMEDIR/Logo_16x9.jpg"
    elif [ "$RATIO" -ge 140 ] && [ "$RATIO" -le 160 ]; then
      [ -f "$GAMEDIR/Logo_3x2.jpg" ] && SPLASH_IMG="$GAMEDIR/Logo_3x2.jpg"
    elif [ "$RATIO" -ge 120 ] && [ "$RATIO" -le 139 ]; then
      [ -f "$GAMEDIR/Logo_4x3.jpg" ] && SPLASH_IMG="$GAMEDIR/Logo_4x3.jpg"
    elif [ "$RATIO" -le 110 ]; then
      [ -f "$GAMEDIR/Logo_1x1.jpg" ] && SPLASH_IMG="$GAMEDIR/Logo_1x1.jpg"
    fi
  fi
fi

if [ -z "$SPLASH_IMG" ] || [ ! -f "$SPLASH_IMG" ]; then
  if [ -f "$GAMEDIR/Logo_640x480.jpg" ]; then
    SPLASH_IMG="$GAMEDIR/Logo_640x480.jpg"
  elif [ -f "$GAMEDIR/Logo.jpg" ]; then
    SPLASH_IMG="$GAMEDIR/Logo.jpg"
  fi
fi

if [ -n "$SPLASH_IMG" ] && [ -f "$SPLASH_IMG" ]; then
  if [ -x "$controlfolder/sdl2imgshow.${DEVICE_ARCH:-aarch64}" ]; then
    echo "[splash] Showing $SPLASH_IMG for $CUR_RES ($controlfolder/sdl2imgshow.${DEVICE_ARCH:-aarch64})"
    LD_LIBRARY_PATH="$MALI_TMP${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$controlfolder/sdl2imgshow.${DEVICE_ARCH:-aarch64}" -i "$SPLASH_IMG" -S fit -c "000000" -b mp6-rk3326 &
    SPLASH_PID=$!
  elif [ -x "$controlfolder/sdl2imgshow" ]; then
    echo "[splash] Showing $SPLASH_IMG for $CUR_RES ($controlfolder/sdl2imgshow)"
    LD_LIBRARY_PATH="$MALI_TMP${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$controlfolder/sdl2imgshow" -i "$SPLASH_IMG" -S fit -c "000000" -b mp6-rk3326 &
    SPLASH_PID=$!
  fi
fi

# =============================================================================
# 3. HARDWARE AUDIO SETUP
# =============================================================================
ES_VOL=$(/usr/local/bin/current_volume 2>/dev/null | tr -dc '0-9')
if [ -z "$ES_VOL" ]; then
  ES_VOL=$(amixer sget Playback 2>/dev/null | awk -F'[][]' '/%/ {print $2; exit}' | tr -dc '0-9')
fi
if [ -z "$ES_VOL" ]; then
  ES_VOL=$(amixer sget Master 2>/dev/null | awk -F'[][]' '/%/ {print $2; exit}' | tr -dc '0-9')
fi
amixer -c 0 sset 'Playback Path' 'SPK' >/dev/null 2>&1 || true
if [ -n "$ES_VOL" ]; then
  amixer -c 0 -q sset 'Playback' "${ES_VOL}%" >/dev/null 2>&1 || true
  echo "[audio] Preserved EmulationStation volume: ${ES_VOL}%"
fi

export LD_LIBRARY_PATH="$MALI_TMP:$GAMEDIR/libs.aarch64:$GAMEDIR:/usr/lib/aarch64-linux-gnu:/usr/local/lib:${LD_LIBRARY_PATH:-}"
unset LD_PRELOAD

# =============================================================================
# 3. SDL2 / KMSDRM / ALSA CONFIGURATION
# =============================================================================
export SDL_VIDEODRIVER="sdl2"
export SDL3SHIM_SDL2_VIDEODRIVER="kmsdrm"
[ -n "$MALI_BLOB" ] && export SDL_VIDEO_GL_DRIVER="$MALI_BLOB"
export SDL_AUDIODRIVER="sdl2"
export SDL3SHIM_SDL2_AUDIODRIVER="alsa"
export SDL_AUDIO_ALSA_SET_BUFFER_SIZE=1
export SDL_AUDIO_ALSA_BUFFER_SIZE=4096
export SDL_AUDIO_ALSA_PERIOD_SIZE=1024

# =============================================================================
# 4. HARDWARE PERFORMANCE GOVERNORS & MEMORY TUNING
# =============================================================================
for cpu in /sys/devices/system/cpu/cpu[0-3]/online; do
  [ -f "$cpu" ] && echo 1 | sudo tee "$cpu" >/dev/null 2>&1 || true
done

if [ -f /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor ]; then
  if grep -q "schedutil" /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_governors 2>/dev/null; then
    echo schedutil | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor >/dev/null 2>&1 || true
    echo 816000 | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_min_freq >/dev/null 2>&1 || true
    echo 1200000 | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_max_freq >/dev/null 2>&1 || true
  else
    echo performance | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor >/dev/null 2>&1 || true
  fi
fi

for gpu_gov in /sys/devices/platform/*.gpu/devfreq/*.gpu/governor /sys/class/devfreq/*gpu*/governor; do
  [ -f "$gpu_gov" ] && echo performance | sudo tee "$gpu_gov" >/dev/null 2>&1 || true
done

for dmc_gov in /sys/devices/platform/dmc/devfreq/dmc/governor /sys/class/devfreq/*dmc*/governor; do
  [ -f "$dmc_gov" ] && echo performance | sudo tee "$dmc_gov" >/dev/null 2>&1 || true
done

if [ -b /dev/zram0 ]; then
  ZRAM_SIZE=$(cat /sys/block/zram0/disksize 2>/dev/null || echo 0)
  if [ "$ZRAM_SIZE" -lt 536870912 ]; then
    echo "[swap] Setting /dev/zram0 to 512MB..."
    echo ark | sudo -S /sbin/swapoff -a >/dev/null 2>&1 || true
    echo 1 | sudo tee /sys/block/zram0/reset >/dev/null 2>&1 || true
    echo 536870912 | sudo tee /sys/block/zram0/disksize >/dev/null 2>&1 || true
    echo ark | sudo -S /sbin/mkswap /dev/zram0 >/dev/null 2>&1 || true
    echo ark | sudo -S /sbin/swapon -p 10 /dev/zram0 >/dev/null 2>&1 || true
  fi
fi

echo ark | sudo -S /sbin/sysctl -w vm.overcommit_memory=1 >/dev/null 2>&1 || true
echo ark | sudo -S /sbin/sysctl -w vm.min_free_kbytes=16384 >/dev/null 2>&1 || true
echo ark | sudo -S /sbin/sysctl -w vm.vfs_cache_pressure=200 >/dev/null 2>&1 || true
echo ark | sudo -S /sbin/sysctl -w vm.swappiness=60 >/dev/null 2>&1 || true

# =============================================================================
# 5. GAMEPAD CONFIGURATION (GO-Super Gamepad)
# =============================================================================
MAP_GO="190000004b4800000011000000010000,GO-Super Gamepad,a:b1,b:b0,back:b12,dpdown:b9,dpleft:b10,dpright:b11,dpup:b8,guide:b16,leftshoulder:b4,leftstick:b14,lefttrigger:b6,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b15,righttrigger:b7,rightx:a2,righty:a3,start:b13,x:b2,y:b3,platform:Linux,"
MAP_GO_DEB="1900bb3e4b4800000011000000010000,GO-Super Gamepad,a:b1,b:b0,back:b12,dpdown:b9,dpleft:b10,dpright:b11,dpup:b8,guide:b16,leftshoulder:b4,leftstick:b14,lefttrigger:b6,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b15,righttrigger:b7,rightx:a2,righty:a3,start:b13,x:b2,y:b3,platform:Linux,"

if [ -n "${sdl_controllerconfig:-}" ]; then
  cfg_deb=$(echo "$sdl_controllerconfig" | sed 's/190000004b4800000011000000010000/1900bb3e4b4800000011000000010000/g')
  export SDL_GAMECONTROLLERCONFIG="${sdl_controllerconfig}"$'\n'"${cfg_deb}"$'\n'"${MAP_GO}"$'\n'"${MAP_GO_DEB}"
else
  export SDL_GAMECONTROLLERCONFIG="${MAP_GO}"$'\n'"${MAP_GO_DEB}"
fi

# =============================================================================
# 6. LOCATE DISC IMAGE (.rvz / .iso / .gcm)
# =============================================================================
DISC_PATH="${MP6_DISC:-}"
if [ -z "$DISC_PATH" ] || [ ! -f "$DISC_PATH" ]; then
  DISC_PATH=""
  for candidate in "$GAMEDIR"/game.rvz "$GAMEDIR"/game.iso "$GAMEDIR"/game.gcm "$GAMEDIR"/*.rvz "$GAMEDIR"/*.iso "$GAMEDIR"/*.gcm; do
    if [ -f "$candidate" ]; then
      DISC_PATH="$candidate"
      break
    fi
  done
fi

if [ -z "$DISC_PATH" ]; then
  echo "ERROR: No GameCube disc image (.rvz / .iso / .gcm) found in $GAMEDIR"
  rm -rf "$MALI_TMP"
  type pm_finish >/dev/null 2>&1 && pm_finish
  exit 1
fi

echo "[disc] Using game disc: $DISC_PATH"
export MP6_DISC="$DISC_PATH"
export MP6_GPU="opengles"
export MP6_VSYNC="${MP6_VSYNC:-1}"
export MP6_TICK_HZ="${MP6_TICK_HZ:-60}"
export MP6_RENDER_SKIP="${MP6_RENDER_SKIP:-1}"

BIN="$GAMEDIR/mp6-rk3326"
${ESUDO:-} chmod +x "$BIN"

# Protect binary from OOM killer
(
  for _ in $(seq 1 30); do
    PID=$(pgrep -x mp6-rk3326 | head -n 1)
    if [ -n "$PID" ]; then
      echo ark | sudo -S sh -c "echo -500 > /proc/$PID/oom_score_adj" >/dev/null 2>&1 || true
      echo "[oom] Protected mp6-rk3326 (PID $PID) with oom_score_adj=-500"
      break
    fi
    sleep 0.5
  done
) &
OOM_WATCH_PID=$!

# Controller hotkey daemon (Select + Start = esc)
GPTOKEYB_PID=""
if [ -f "$GAMEDIR/mp6.gptk" ]; then
  if [ -n "${GPTOKEYB2:-}" ]; then
    $GPTOKEYB2 "$(basename "$BIN")" -c "$GAMEDIR/mp6.gptk" &
    GPTOKEYB_PID=$!
  elif [ -n "${GPTOKEYB:-}" ]; then
    $GPTOKEYB "$(basename "$BIN")" -c "$GAMEDIR/mp6.gptk" &
    GPTOKEYB_PID=$!
  fi
fi

type pm_platform_helper >/dev/null 2>&1 && pm_platform_helper "$BIN"

echo "=== Launching Mario Party 6 ($BIN) ==="
"$BIN" "$@"
RET=$?
echo "=== Mario Party 6 exited with code $RET ==="

kill "$OOM_WATCH_PID" 2>/dev/null || true
[ -n "$GPTOKEYB_PID" ] && kill "$GPTOKEYB_PID" 2>/dev/null || true
${ESUDO:-} kill -9 "$(pidof gptokeyb gptokeyb2)" 2>/dev/null || true
rm -rf "$MALI_TMP"
type pm_finish >/dev/null 2>&1 && pm_finish
exit $RET
