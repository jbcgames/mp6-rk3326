"""Build and isolate the 34 remaining Mario Party 6 minigames (plus C++ framework)
from build/deps/marioparty6-full (0278362) for the RK3326 native build.

Design:
- Keeps build/deps/marioparty6 (8d1bfae) and all 309 compat/decomp patches untouched.
- Maps upstream DOL fn_80xxxxxx / lbl_80xxxxxx symbols to the local 8d1bfae symbols
  via generated upstream_sym_aliases.h matched by address.
- Compiles each extra minigame cleanly, links its TUs + reset wrapper with `ld -r -d`,
  renames .data/.bss into per-module sections (mp6d_<mod> / mp6b_<mod>), and localizes
  all internal strong symbols via `objcopy` so zero fn_1_*/lbl_1_* collisions occur.
- Builds src/REL/framework (with static low-4GB BSS allocator heap_native.cpp) once
  and bundles framework + all C++ minigames into rel_cpp_bundle.o with all internal
  C++/STL/new/delete symbols localized (never leaking into Aurora/SDL3/glibc).
"""
import hashlib
import os
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor

NATIVE_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FULL_DECOMP = os.path.join(NATIVE_ROOT, "build", "deps", "marioparty6-full")
EXTRA_COMPAT = os.path.join(NATIVE_ROOT, "compat", "rk3326_extra_rel")

# 13 C-only minigames from 0278362 (runtime.c excluded)
C_MINIGAMES = {
    "m601": ("m601Dll", ("sequence_callbacks.c", "shared.c")),
    "m606": ("m606Dll", ("camera.c",)),
    "m607": ("m607DLL", ("minigame.c", "shared/prolog.c")),
    "m614": ("m614Dll", ("main.c",)),
    "m615": ("m615DLL", ("main.c", "startup.c", "geometry.c", "collision.c", "game.c")),
    "m641": ("m641Dll", ("collision.c", "ease.c", "main.c", "player.c", "score.c", "stage.c", "vector.c")),
    "m645": ("m645DLL", ("collision.c", "object.c", "process.c", "route_node.c", "route_selection.c", "setup.c", "shared/prolog.c", "vector_bounds.c")),
    "m661": ("m661dll", ("main.c", "object_motion.c", "object_setup.c", "player_paths.c", "round_result.c", "score.c", "score_display.c", "sound.c")),
    "m663": ("m663dll", ("com_player.c", "game.c", "game_init.c", "main.c", "score.c", "sound_control.c", "sound_stop.c", "text_bss.c", "transition.c", "transition_constants.c")),
    "m669": ("m669DLL", ("startup.c", "collision.c", "game.c")),
    "m678": ("m678Dll", ("sequence_hooks.c",)),
    "m679": ("m679dll", ("prolog.c", "maze.c", "timer.c")),
    "m699": ("m699Dll", ("collision.c", "m699effect.c", "main.c", "model.c", "player.c", "player_setup.c", "score.c", "system.c")),
}

# 21 C++ minigames using src/REL/framework (runtime.c, ptmf.c, global_destructor_chain.* excluded)
CPP_MINIGAMES = {
    "m603": ("m603DLL", ("angle.cpp", "draw_dispatch.cpp", "draw_node.cpp", "heap_config.c", "minigame.cpp", "minigame_init.cpp", "motion_model.cpp", "player.cpp", "score_sprite.cpp", "shadow_model.cpp", "singleton_lifetime.cpp", "ufo.cpp", "zako.cpp")),
    "m604": ("m604DLL", ("animation_menu.cpp", "camera_setup.cpp", "game_sequence.cpp", "lens_flare.cpp", "manager_start.cpp", "misc.cpp", "opening_effect.cpp", "particle_motion.cpp", "patapata.cpp", "player.cpp", "player_input.cpp", "score_display.cpp", "score_particle.cpp", "screen_projection.cpp", "stage.cpp", "particle_effects.cpp")),
    "m605": ("m605DLL", ("animation_owner.cpp", "board_view.cpp", "player_states.cpp", "entry.cpp", "motion_controller.cpp", "particle.cpp", "particle_effect.cpp", "scene_controller.cpp", "scene_stage.cpp", "falling_rock.cpp", "player_character.cpp", "timed_model_object.cpp")),
    "m610": ("m610DLL", ("camera_transition.cpp", "collision_node.cpp", "playing_piece.cpp", "capture_effect.cpp", "model_group.cpp", "ground_sprite.cpp", "scene_models.cpp", "particle_motion.cpp", "path_follower.cpp", "position_correction.cpp", "quad_check.cpp", "rigid_box.cpp", "scene_create.cpp", "scene_owner.cpp", "segment_distance.cpp", "effect_manager.cpp", "torch_effect.cpp")),
    "m611": ("m611DLL", ("angle.c", "camera.cpp", "heap_size.cpp", "lighting.cpp", "minigame_thread_owner.cpp", "module_setup.cpp", "motion_candidates.cpp", "motion_effect.cpp", "particle_effect.cpp", "player.cpp", "random_motion.cpp", "score_controller.cpp", "text_particles.cpp", "texture_motion.cpp")),
    "m622": ("m622DLL", ("player.cpp", "minigame_thread_owner.cpp", "scene.cpp", "main.cpp", "camera_owner.cpp", "singleton_callback_owner.cpp", "model_setup_owner.cpp", "score_display_owner.cpp", "texture_capture_owner.cpp")),
    "m623": ("m623DLL", ("player_state.cpp", "player_body.cpp", "circle_draw.cpp", "item_effects.cpp", "particle_effects.cpp", "particle_update.cpp", "player_table_1vs3.cpp", "scene_camera.cpp", "scene_models.cpp", "scene_setup.cpp", "score.cpp", "target_input.cpp", "scene_entry.cpp")),
    "m624": ("m624DLL", ("actor_route_update.cpp", "actor_sequence.cpp", "camera_transition.cpp", "heap_capacity.cpp", "module_lifetime.cpp", "node_callbacks.cpp", "pad_control.cpp", "man_map.cpp", "scene_start.cpp", "attacker.cpp", "player.cpp", "player_runner.cpp")),
    "m628": ("m628DLL", ("act_player.cpp", "actor.cpp", "camera_setup.cpp", "effects.cpp", "scene_model.cpp", "module_entry.cpp", "object_tracker.cpp", "player_controllers.cpp", "round_resources.cpp", "board_positions_light.cpp", "scene_thread.cpp", "shape_overlap.cpp", "scene_includes.cpp", "sphere_overlap.cpp")),
    "m634": ("m634DLL", ("act_player.cpp", "camera.cpp", "character_motion.cpp", "choice_control.cpp", "collision_shape.cpp", "game_manager.cpp", "model_cleanup.cpp", "motion_effect.cpp", "motion_event.cpp", "object_work.cpp", "pad_control.cpp", "player_setup.cpp", "scene_callback.cpp", "scene_event.cpp", "scene_object.cpp", "scene_setup.cpp", "sound_sequence.cpp", "sprite_animation.cpp", "scene.cpp", "texture_controller.cpp")),
    "m639": ("m639DLL", ("camera_owner.cpp", "charger.cpp", "game_master.cpp", "toudai.cpp", "line_object.cpp", "man_map.cpp", "material_animation.cpp", "mode_selection.cpp", "model_pair_owner.cpp", "participant_owner.cpp", "player.cpp", "resource_parameters.cpp", "shadow_fit.cpp", "control.cpp")),
    "m648": ("m648DLL", ("angle_difference.cpp", "animation_owners.cpp", "camera_follow.cpp", "first_list_object.cpp", "heap_settings.cpp", "kuribo.cpp", "light_shadow.cpp", "multi_model_owner.cpp", "particle_update.cpp", "player.cpp", "scene.cpp", "scene_create.cpp", "timer_owner_create.cpp")),
    "m652": ("m652DLL", ("camera_arc_motion.cpp", "camera_view.cpp", "computer_control.cpp", "game_owner.cpp", "man_map.cpp", "item.cpp", "player.cpp", "root.cpp")),
    "m653": ("m653DLL", ("boundary_plane.cpp", "camera_controller.cpp", "collision_sphere.cpp", "minigame_setup.cpp", "model_sequence.cpp", "dossun.cpp", "particle_effects.cpp", "player_motion.cpp", "player_steering.cpp", "resource_owner.cpp", "car.cpp", "game_controller.cpp")),
    "m654": ("m654DLL", ("camera.cpp", "cpu_control.cpp", "man_map.cpp", "module_root.cpp", "pad_control.cpp", "player.cpp", "scene_object_owner.cpp", "score_display.cpp", "sprite_draw.cpp", "switch_panel.cpp")),
    "m655": ("m655DLL", ("board_view_setup.cpp", "man_map.cpp", "goal.cpp", "icon.cpp", "heiho.cpp", "motion_timing.cpp", "rope.cpp", "screen_sprite_work.cpp", "sequence.cpp", "camera.cpp", "player.cpp")),
    "m671": ("m671DLL", ("collision.cpp", "control.cpp", "particle_effect.cpp", "player.cpp", "position_table.cpp", "resources.cpp", "scene_object.cpp", "sprite.cpp", "animation_owner.cpp", "callback_receiver.cpp", "object_setup.cpp", "camera_owner.cpp")),
    "m672": ("m672DLL", ("collision_object.cpp", "effect_motion.cpp", "module_setup.cpp", "particle_effect.cpp", "particles.cpp", "player.cpp", "player_controller.cpp", "resources.cpp", "scene_effects.cpp", "scene_sequence.cpp", "singleton_node.cpp", "sprite_draw.cpp", "sprite_transform.cpp", "camera_owner.cpp")),
    "m673": ("m673DLL", ("animation_resources.cpp", "camera.cpp", "collision_shapes.cpp", "computer_direction.cpp", "ground_sprite.cpp", "event_scene_objects.cpp", "follow_effect.cpp", "module_setup.cpp", "particle_effect.cpp", "position_table.cpp", "scene_init.cpp", "moving_actor.cpp", "player_actor.cpp", "vector_check.cpp", "particle_emitter.cpp")),
    "m677": ("m677DLL", ("player_work.cpp", "particle_model_effect.cpp", "bubble_falls_model.cpp", "seer_terror_camera.cpp", "stage_rotation_event.cpp", "board_view.cpp", "path_follower.cpp", "seer_terror_scene.cpp", "event_table.cpp", "board_setup.cpp", "event_base.cpp", "rope_release_sequence.cpp", "golden_koopa_event.cpp", "pitfall_event.cpp", "particle_animations.cpp", "map.cpp", "player_input_interface.cpp", "camera_facing_scene_models.cpp", "meteoric_fall_event.cpp", "bubble_falls_event.cpp", "bomb_hey_falls_event.cpp", "koopa_bomb_event.cpp", "koopa_falls_event.cpp", "coins_stolen_event.cpp", "kinoko_get_event.cpp", "coins_get_event.cpp", "taru_falls_event.cpp", "dossun_falls_event.cpp", "tarai_falls_event.cpp", "togezoh_falls_event.cpp", "jump_up_event.cpp", "screen_capture_projection.cpp", "material_colors.cpp", "host_character.cpp", "icon.cpp", "trail_burst.cpp", "rope.cpp", "message_sequence_window.cpp", "wan_wan_chase_event.cpp", "route_runner.cpp")),
    "m681": ("m681DLL", ("board_setup.cpp", "camera_sequence.cpp", "character_model.cpp", "game_controller.cpp", "game_sequence.cpp", "game_start.cpp", "model_pair.cpp", "model_resource.cpp", "monitor.cpp", "motion_object.cpp", "player.cpp", "player_input.cpp", "texture_circle.cpp")),
}

FRAMEWORK_UNITS = (
    "camera.cpp", "camera_ut0.cpp", "camera_ut1.cpp", "category_sphere.cpp",
    "chara.cpp", "chara_motion.cpp", "debug.cpp", "debug_geometry.cpp",
    "event.cpp", "event_hm.cpp", "game_object.cpp",
    "game_object2.cpp", "game_object_man.cpp", "gxdl.cpp", "handle.cpp",
    "hu_archive.cpp", "linknode.cpp", "list_object.cpp",
    "minigame_core.cpp", "misc_diff_deg.cpp", "misc_rotarc.cpp",
    "model.cpp", "model_motion.cpp", "mt19937.cpp",
    "octtree.cpp", "octtree_debug.cpp", "octtree_man.cpp",
    "p_chara.cpp", "p_info.cpp", "pad_control.cpp", "particle.cpp",
    "plane.cpp", "player_table_1vs1.cpp", "random.cpp", "scene_shadow.cpp",
    "sound.c", "sphere.cpp", "subthread.cpp", "thread.cpp", "timer.cpp",
    "tri_colli.cpp",
    "heap_native.cpp",  # replaces startup.cpp, new.cpp, heap.cpp, memory_manager.cpp
)


def _write_if_changed(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):
        with open(path, "r", encoding="utf-8") as f:
            if f.read() == text:
                return
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def _parse_symbols(path):
    out = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*\.[^:]+:(0x[0-9a-fA-F]+);", line)
            if m:
                out[m.group(2).lower()] = m.group(1)
    return out


def generate_sym_aliases(pin_decomp, out_path):
    """Map fn_80xxxxxx / lbl_80xxxxxx and descriptive msm_* defines in 0278362 to 8d1bfae."""
    pin_syms = _parse_symbols(os.path.join(pin_decomp, "config", "GP6E01", "symbols.txt"))
    full_syms = _parse_symbols(os.path.join(FULL_DECOMP, "config", "GP6E01", "symbols.txt"))
    lines = [
        "/* AUTOGENERATED by tools/rk3326_extra_minigames.py -- do not hand-edit. */",
        "#ifndef MP6_RK3326_UPSTREAM_SYM_ALIASES_H",
        "#define MP6_RK3326_UPSTREAM_SYM_ALIASES_H",
    ]
    for addr in sorted(set(pin_syms) & set(full_syms)):
        up = full_syms[addr]
        loc = pin_syms[addr]
        if up != loc and up.startswith(("fn_80", "lbl_80")) and not loc.startswith(("fn_80", "lbl_80")):
            lines.append(f"#define {up} {loc}")
    for hdr_name in ("msm_stream.h", "msm_se.h"):
        full_hdr = os.path.join(FULL_DECOMP, "include", hdr_name)
        if os.path.isfile(full_hdr):
            with open(full_hdr, "r", encoding="utf-8", errors="replace") as f:
                for raw_line in f:
                    m = re.match(r"^\s*#define\s+(MSM_(?:STREAM|SE)_[A-Za-z0-9_]+)\s+(.+?)\s*$", raw_line)
                    if m:
                        name, val = m.group(1), m.group(2)
                        lines.append(f"#ifndef {name}")
                        lines.append(f"#define {name} {val}")
                        lines.append("#endif")
    lines.append("#endif")
    _write_if_changed(out_path, "\n".join(lines) + "\n")
    return out_path


def generate_include_root_shims(shim_root):
    """Create forwarding headers under shim_root/include/* so `#include \"include/...\"`
    routes back through our patched-first -I include order instead of bypassing it."""
    inc_refs = set()
    mods = [d for d, _ in C_MINIGAMES.values()] + [d for d, _ in CPP_MINIGAMES.values()] + ["framework"]
    for mod in mods:
        base = os.path.join(FULL_DECOMP, "src", "REL", mod)
        if not os.path.isdir(base):
            continue
        for root, _, files in os.walk(base):
            for fn in files:
                if not fn.endswith((".c", ".cpp", ".h", ".hpp")):
                    continue
                with open(os.path.join(root, fn), "r", encoding="utf-8", errors="replace") as f:
                    txt = f.read()
                for m in re.findall(r'#include\s*[<"](include/[^>"]+)[>"]', txt):
                    inc_refs.add(m)
    for ref in sorted(inc_refs):
        inner = ref[len("include/"):]
        dst = os.path.join(shim_root, "include", inner)
        _write_if_changed(dst, f"/* forwarding shim */\n#include <{inner}>\n")
    return shim_root


def resolve_rel_source(rel_subpath):
    """Resolve `src/REL/...` preferring port-local compat/rk3326_extra_rel overrides."""
    override = os.path.join(EXTRA_COMPAT, rel_subpath.replace("/", os.sep))
    if os.path.isfile(override):
        return override
    full = os.path.join(FULL_DECOMP, rel_subpath.replace("/", os.sep))
    if not os.path.isfile(full):
        raise FileNotFoundError(f"Missing extra REL source: {full}")
    return full


def _needs_rebuild(out_path, deps):
    if not os.path.isfile(out_path):
        return True
    out_mtime = os.path.getmtime(out_path)
    for d in deps:
        if os.path.isfile(d) and os.path.getmtime(d) > out_mtime:
            return True
    return False


def _run_tool(cmd, desc):
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(f"{desc} failed:\nCMD: {' '.join(cmd)}\n{proc.stdout}\n{proc.stderr}")


def _compile_tu(clang, clangxx, c_flags, cpp_flags, src, obj, force=False):
    is_cpp = src.endswith(".cpp")
    compiler = clangxx if is_cpp else clang
    flags = cpp_flags if is_cpp else c_flags
    d_file = obj + ".d"
    # Simple mtime check (source + depfile headers if present)
    deps = [src]
    if os.path.isfile(obj) and not force and os.path.isfile(d_file):
        # Parse Makefile .d tokens conservatively
        with open(d_file, "r", encoding="utf-8", errors="replace") as f:
            raw = f.read().replace("\\\n", " ")
        parts = raw.split(":", 1)
        if len(parts) == 2:
            deps.extend(tok for tok in parts[1].split() if tok)
        if not _needs_rebuild(obj, deps):
            return False
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    cmd = [compiler] + flags + ["-MMD", "-MF", d_file, "-c", src, "-o", obj]
    _run_tool(cmd, f"compile {os.path.relpath(src, NATIVE_ROOT)}")
    return True


def _write_wrapper_source(path, mod_key, is_cpp):
    data_sec = f"mp6d_{mod_key}"
    bss_sec = f"mp6b_{mod_key}"
    if is_cpp:
        body = f'''/* AUTOGENERATED wrapper for C++ minigame {mod_key} */
#include <stddef.h>
#include "mp6_rel_section_reset.h"

extern unsigned char __start_{data_sec}[];
extern unsigned char __stop_{data_sec}[];
extern unsigned char __start_{bss_sec}[];
extern unsigned char __stop_{bss_sec}[];

__attribute__((used, section(".data"))) static unsigned char mp6_sec_pad_d = 1;
__attribute__((used, section(".bss")))  static unsigned char mp6_sec_pad_b;

__attribute__((section(".mp6_reset_desc")))
static Mp6SectionResetDesc mp6_reset_desc = {{
    __start_{data_sec}, __stop_{data_sec},
    __start_{bss_sec}, __stop_{bss_sec},
    NULL, 0
}};

extern void mp6_fw_reset(void);
extern void mp6_fw_coros_destroy_all(void);
extern void ObjectSetup(void);

__attribute__((visibility("default"))) void mp6_{mod_key}_reset(void)
{{
    mp6_fw_reset();
    mp6_rel_section_reset(&mp6_reset_desc);
}}

__attribute__((visibility("default"))) int {mod_key}_prolog(void)
{{
    mp6_{mod_key}_reset();
    ObjectSetup();
    return 0;
}}

__attribute__((visibility("default"))) void {mod_key}_epilog(void)
{{
    mp6_fw_coros_destroy_all();
}}
'''
    else:
        body = f'''/* AUTOGENERATED wrapper for C minigame {mod_key} */
#include <stddef.h>
#include "mp6_rel_section_reset.h"

extern unsigned char __start_{data_sec}[];
extern unsigned char __stop_{data_sec}[];
extern unsigned char __start_{bss_sec}[];
extern unsigned char __stop_{bss_sec}[];

__attribute__((used, section(".data"))) static unsigned char mp6_sec_pad_d = 1;
__attribute__((used, section(".bss")))  static unsigned char mp6_sec_pad_b;

__attribute__((section(".mp6_reset_desc")))
static Mp6SectionResetDesc mp6_reset_desc = {{
    __start_{data_sec}, __stop_{data_sec},
    __start_{bss_sec}, __stop_{bss_sec},
    NULL, 0
}};

typedef void (*VoidFunc)(void);
extern int _prolog(void);
extern void _epilog(void);

__attribute__((visibility("default"))) void mp6_{mod_key}_reset(void)
{{
    mp6_rel_section_reset(&mp6_reset_desc);
}}

const VoidFunc _ctors[] = {{ mp6_{mod_key}_reset, 0 }};
const VoidFunc _dtors[] = {{ 0 }};

__attribute__((visibility("default"))) int {mod_key}_prolog(void)
{{
    return _prolog();
}}

__attribute__((visibility("default"))) void {mod_key}_epilog(void)
{{
    _epilog();
}}
'''
    _write_if_changed(path, body)
    return path


def _write_fw_wrapper_source(path):
    body = '''/* AUTOGENERATED wrapper for shared C++ REL framework reset */
#include <stddef.h>
#include "mp6_rel_section_reset.h"

extern unsigned char __start_mp6d_fw[];
extern unsigned char __stop_mp6d_fw[];
extern unsigned char __start_mp6b_fw[];
extern unsigned char __stop_mp6b_fw[];

__attribute__((used, section(".data"))) static unsigned char mp6_fw_pad_d = 1;
__attribute__((used, section(".bss")))  static unsigned char mp6_fw_pad_b;

__attribute__((section(".mp6_reset_desc")))
static Mp6SectionResetDesc mp6_fw_desc = {
    __start_mp6d_fw, __stop_mp6d_fw,
    __start_mp6b_fw, __stop_mp6b_fw,
    NULL, 0
};

extern void mp6_fw_arena_reset(void);
extern void mp6_fw_coros_destroy_all(void);

__attribute__((visibility("default"))) void mp6_fw_reset(void)
{
    mp6_fw_coros_destroy_all();
    mp6_rel_section_reset(&mp6_fw_desc);
    mp6_fw_arena_reset();
}
'''
    _write_if_changed(path, body)
    return path


def _defined_symbols(elf_obj):
    proc = subprocess.run(
        ["aarch64-linux-gnu-nm", "--defined-only", "-P", elf_obj],
        capture_output=True, text=True, check=True,
    )
    strong = set()
    weak = set()
    for line in proc.stdout.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        name, sym_type = parts[0], parts[1]
        if sym_type in ("W", "V", "w", "v"):
            weak.add(name)
        elif sym_type.isupper():
            strong.add(name)
    return strong, weak


def _isolate_relocatable(objs, out_obj, mod_key, keep_globals, localize_weak=False,
                         rename_data_bss=True, localize_all_except=None,
                         ld_script=None):
    stage1 = out_obj + ".stage1.o"
    stage2 = out_obj + ".stage2.o"
    cmd_ld = ["aarch64-linux-gnu-ld", "-r", "-d"]
    if ld_script is not None:
        cmd_ld += ["-T", ld_script]
    cmd_ld += ["-o", stage1] + objs
    _run_tool(cmd_ld, f"ld -r {mod_key}")

    strong, weak = _defined_symbols(stage1)
    keep = set(keep_globals)
    if localize_all_except is not None:
        to_localize = sorted((strong | weak) - keep)
    else:
        pool = (strong | weak) if localize_weak else strong
        to_localize = sorted(pool - keep)

    loc_list = out_obj + ".localize.txt"
    with open(loc_list, "w", encoding="utf-8", newline="\n") as f:
        for s in to_localize:
            f.write(s + "\n")

    cmd_oc = ["aarch64-linux-gnu-objcopy"]
    if rename_data_bss:
        cmd_oc += [
            "--rename-section", f".data=mp6d_{mod_key}",
            "--rename-section", f".bss=mp6b_{mod_key}",
        ]
    if to_localize:
        cmd_oc += ["--localize-symbols=" + loc_list]
    cmd_oc += [stage1, stage2]
    _run_tool(cmd_oc, f"objcopy {mod_key}")
    os.replace(stage2, out_obj)
    if os.path.isfile(stage1):
        os.remove(stage1)


def build_extra_minigames(
    clang,
    clangxx,
    base_common_flags,
    patched_src_dir,
    rk3326_build_dir,
    rk3326_patched_inc,
    rk3326_msl_override,
    rk3326_placeholders,
    decomp_pin,
    jobs=4,
    include_cpp=True,
):
    """Compile, isolate, and return list of relocatable .o files to link into mp6-rk3326."""
    if not os.path.isdir(FULL_DECOMP):
        raise RuntimeError(
            f"Missing full decomp at {FULL_DECOMP}. Clone https://github.com/iirg4x/marioparty6.git "
            "at 0278362f97ae1734648a2badde47d090f4a11293 first."
        )

    extra_dir = os.path.join(rk3326_build_dir, "extra_rel")
    obj_root = os.path.join(extra_dir, "obj")
    gen_root = os.path.join(extra_dir, "gen")
    shim_root = os.path.join(extra_dir, "root_shim")
    os.makedirs(obj_root, exist_ok=True)
    os.makedirs(gen_root, exist_ok=True)

    aliases_h = generate_sym_aliases(decomp_pin, os.path.join(rk3326_build_dir, "upstream_sym_aliases.h"))
    generate_include_root_shims(shim_root)

    # Ensure 0278362/include/REL/* wins over 8d1bfae/include/REL/* for extra C++ RELs & framework.
    full_rel_inc = os.path.join(extra_dir, "full_rel_inc")
    os.makedirs(full_rel_inc, exist_ok=True)
    rel_link = os.path.join(full_rel_inc, "REL")
    if os.path.islink(rel_link):
        os.unlink(rel_link)
    if not os.path.exists(rel_link):
        os.symlink(os.path.join(FULL_DECOMP, "include", "REL"), rel_link)

    compat_inc = os.path.join(EXTRA_COMPAT, "include")
    full_inc = os.path.join(FULL_DECOMP, "include")
    shim_inc = os.path.join(NATIVE_ROOT, "include")
    host_inc = os.path.join(NATIVE_ROOT, "src", "host")

    # Build carefully ordered flags so patched 64-bit headers win over 0278362 headers,
    # while still finding new headers in 0278362 (REL/framework, REL/m6XX, game/matrix_angle.h).
    # Extract target/opt/sysroot flags cleanly from base_common_flags, replacing -I list order.
    filtered_base = []
    skip_next = False
    for fl in base_common_flags:
        if skip_next:
            skip_next = False
            continue
        if fl in ("-I", "-isystem"):
            skip_next = True
            continue
        if fl in ("-ffunction-sections", "-fdata-sections"):
            continue
        filtered_base.append(fl)

    # Locate sysroot usr/include/aarch64-linux-gnu from base_common_flags
    sysroot_inc = []
    for i, fl in enumerate(base_common_flags[:-1]):
        if fl == "-isystem":
            sysroot_inc.extend(["-isystem", base_common_flags[i + 1]])

    cpp_msl = os.path.join(extra_dir, "cpp_msl")
    os.makedirs(cpp_msl, exist_ok=True)
    if os.path.isdir(rk3326_msl_override):
        for fn in os.listdir(rk3326_msl_override):
            if fn == "math.h":
                continue
            src_m = os.path.join(rk3326_msl_override, fn)
            dst_m = os.path.join(cpp_msl, fn)
            if os.path.isfile(src_m):
                with open(src_m, "r", encoding="utf-8", errors="replace") as rf:
                    _write_if_changed(dst_m, rf.read())

    inc_flags_common = [
        "-I", os.path.join(patched_src_dir, "include"),
        "-I", rk3326_patched_inc,
        "-I", rk3326_placeholders,
        "-I", os.path.join(decomp_pin, "include"),
        "-I", full_inc,
        "-I", shim_root,
        "-I", shim_inc,
        "-I", host_inc,
        *sysroot_inc,
    ]
    inc_flags = ["-I", compat_inc, "-I", full_rel_inc, "-I", rk3326_msl_override] + inc_flags_common
    cpp_inc_flags = ["-I", compat_inc, "-I", full_rel_inc, "-I", cpp_msl] + inc_flags_common

    shared_tail = [
        "-fno-function-sections",
        "-fno-data-sections",
        "-fvisibility=hidden",
        "-D_FDLIBM_H",
        "-include", aliases_h,
    ]

    c_flags = (
        [f for f in filtered_base if f != "-fno-common"]
        + inc_flags
        + shared_tail
        + ["-include", "math.h", "-std=gnu11", "-fcommon", "-Wno-return-mismatch"]
    )
    # C++ flags: configure.py passes -char signed for C++ RELs/framework; disable exceptions/rtti/threadsafe-statics
    cpp_flags = [
        f for f in filtered_base
        if f not in ("-funsigned-char", "-Wno-error=implicit-function-declaration",
                     "-Wno-error=implicit-int", "-Wno-error=int-conversion",
                     "-Wno-error=incompatible-pointer-types",
                     "-Wno-error=incompatible-function-pointer-types")
    ] + cpp_inc_flags + shared_tail + [
        "-include", "cmath",
        "-DM_PI=3.14159265358979323846",
        "-DM_PI_2=1.57079632679489661923",
        "-D__fabsf=fabsf",
        "-D__fabs=__builtin_fabs",
        "-std=gnu++14",
        "-fsigned-char",
        "-fno-exceptions",
        "-fno-rtti",
        "-fno-threadsafe-statics",
    ]
    # Simpler clean flags for wrapper .c
    wrap_c_flags = []
    skip_n = False
    for fl in filtered_base:
        if skip_n:
            skip_n = False
            continue
        if fl == "-include":
            skip_n = True
            continue
        wrap_c_flags.append(fl)
    wrap_c_flags += [
        "-I", shim_inc,
        "-fno-function-sections",
        "-fno-data-sections",
        "-fvisibility=hidden",
        *sysroot_inc,
    ]

    compile_jobs = []
    mod_meta = []

    def queue_tu(mod_key, rel_src, obj_name, is_wrap=False):
        src = rel_src if is_wrap else resolve_rel_source(rel_src)
        obj = os.path.join(obj_root, mod_key, obj_name)
        compile_jobs.append((src, obj, is_wrap))
        return obj

    # 1. Queue C minigames
    c_mod_objs = {}
    for mod_key, (dir_name, units) in sorted(C_MINIGAMES.items()):
        objs = []
        for u in units:
            rel_src = f"src/REL/{dir_name}/{u}"
            obj_name = u.replace("/", "_") + ".o"
            objs.append(queue_tu(mod_key, rel_src, obj_name))
        wrap_src = _write_wrapper_source(os.path.join(gen_root, f"{mod_key}_wrap.c"), mod_key, is_cpp=False)
        objs.append(queue_tu(mod_key, wrap_src, f"{mod_key}_wrap.o", is_wrap=True))
        c_mod_objs[mod_key] = objs

    # 2. Queue C++ framework + C++ minigames if enabled
    fw_objs = []
    cpp_mod_objs = {}
    if include_cpp:
        for u in FRAMEWORK_UNITS:
            rel_src = f"src/REL/framework/{u}"
            obj_name = u.replace("/", "_") + ".o"
            fw_objs.append(queue_tu("framework", rel_src, obj_name))
        fw_wrap = _write_fw_wrapper_source(os.path.join(gen_root, "fw_wrap.c"))
        fw_objs.append(queue_tu("framework", fw_wrap, "fw_wrap.o", is_wrap=True))

        for mod_key, (dir_name, units) in sorted(CPP_MINIGAMES.items()):
            objs = []
            for u in units:
                rel_src = f"src/REL/{dir_name}/{u}"
                obj_name = u.replace("/", "_") + ".o"
                objs.append(queue_tu(mod_key, rel_src, obj_name))
            wrap_src = _write_wrapper_source(os.path.join(gen_root, f"{mod_key}_wrap.c"), mod_key, is_cpp=True)
            objs.append(queue_tu(mod_key, wrap_src, f"{mod_key}_wrap.o", is_wrap=True))
            cpp_mod_objs[mod_key] = objs

    print(f"Extra REL compilation queue: {len(compile_jobs)} units "
          f"(13 C minigames{', 21 C++ minigames + framework' if include_cpp else ''})")

    compiled_count = 0
    def run_one(job):
        src, obj, is_wrap = job
        cf = wrap_c_flags if is_wrap else c_flags
        return _compile_tu(clang, clangxx, cf, cpp_flags, src, obj)

    with ThreadPoolExecutor(max_workers=max(1, jobs)) as pool:
        for rebuilt in pool.map(run_one, compile_jobs):
            if rebuilt:
                compiled_count += 1
    if compiled_count:
        print(f"Compiled {compiled_count} extra REL unit(s)")

    out_objects = []

    # Isolate each C minigame cleanly
    for mod_key, objs in sorted(c_mod_objs.items()):
        out_o = os.path.join(extra_dir, f"rel_extra_{mod_key}.o")
        keep = (f"{mod_key}_prolog", f"{mod_key}_epilog", f"mp6_{mod_key}_reset")
        if _needs_rebuild(out_o, objs):
            _isolate_relocatable(objs, out_o, mod_key, keep_globals=keep, localize_weak=True)
        out_objects.append(out_o)

    if include_cpp:
        # 1) Isolate framework partially: rename .data/.bss to mp6d_fw/mp6b_fw,
        #    keep all framework/C++ symbols visible to C++ minigames inside the bundle.
        fw_o = os.path.join(extra_dir, "rel_extra_framework_pre.o")
        if _needs_rebuild(fw_o, fw_objs):
            stage1 = fw_o + ".stage1.o"
            _run_tool(["aarch64-linux-gnu-ld", "-r", "-d", "-o", stage1] + fw_objs, "ld -r framework")
            _run_tool([
                "aarch64-linux-gnu-objcopy",
                "--rename-section", ".data=mp6d_fw",
                "--rename-section", ".bss=mp6b_fw",
                stage1, fw_o,
            ], "objcopy framework")
            if os.path.isfile(stage1):
                os.remove(stage1)

        # 2) Pre-isolate each C++ minigame: localize strong symbols except its 3 exports,
        #    keep weak/COMDAT C++ symbols intact so framework & STL deduplicate across bundle.
        cpp_pre_objs = [fw_o]
        cpp_keep_all = []
        for mod_key, objs in sorted(cpp_mod_objs.items()):
            keep = (f"{mod_key}_prolog", f"{mod_key}_epilog", f"mp6_{mod_key}_reset")
            cpp_keep_all.extend(keep)
            mod_o = os.path.join(extra_dir, f"rel_extra_{mod_key}_pre.o")
            if _needs_rebuild(mod_o, objs):
                _isolate_relocatable(objs, mod_o, mod_key, keep_globals=keep, localize_weak=False)
            cpp_pre_objs.append(mod_o)

        # 3) Bundle framework + all 21 C++ minigames and localize ALL remaining symbols
        #    (operator new/delete, framework singletons, STL) except the 21x3 exports.
        #    Merge any C++ COMDAT .data* / .bss* (like MinigameSingleton<T>::self)
        #    into mp6d_fw / mp6b_fw while keeping .bss.mp6_fw_arena and .data.rel.ro* separate.
        fw_lds = os.path.join(gen_root, "fw_merge.lds")
        _write_if_changed(fw_lds, """SECTIONS {
  .data.rel.ro 0 : { *(.data.rel.ro) *(.data.rel.ro.*) }
  mp6d_fw 0 : { *(mp6d_fw) *(.data) *(.data.*) }
  mp6b_fw 0 : { *(mp6b_fw) *(.bss) *(.bss._Z*) *(.bss._G*) }
  .bss.mp6_fw_arena 0 : { *(.bss.mp6_fw_arena) }
}
""")
        bundle_o = os.path.join(extra_dir, "rel_cpp_bundle.o")
        if _needs_rebuild(bundle_o, cpp_pre_objs + [fw_lds]):
            _isolate_relocatable(
                cpp_pre_objs,
                bundle_o,
                "cppbundle",
                keep_globals=cpp_keep_all,
                localize_weak=True,
                rename_data_bss=False,
                localize_all_except=cpp_keep_all,
                ld_script=fw_lds,
            )
        out_objects.append(bundle_o)

    return out_objects
