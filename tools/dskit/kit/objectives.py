"""Native Windows, read-only: one order's objective state, or named facts.
Usage: objectives.py PID [mission=0x7f]
       objectives.py PID [--json] [fact=NAME ...] [factfile=CORE_PATH] [facts=order16|order38]
Prints the mission-system entry (state/mask/flags, DSMissionInfo 0xa0 bytes in the arrays at image+0x7c0aff8
+0x108/+0x110/+0x118), the mission resource's ProgressFact, every BooleanFact/IntegerFact the order's mission graph
exposes, and the todo nodes' display/state facts. Fact values come from the game's global FactDatabase
(*(image+0x5794720), global context UUID at image+0x48887b0, the two robin-hood hash maps), falling back to the fact resource's DefaultValue like the game does.

The fact options read outside the mission graph: fact=NAME (repeatable) prints one named BooleanFact/IntegerFact
from the static FACTS table below; factfile=CORE_PATH prints every fact of a known ldf core (full path or
basename); facts=order16 prints all 45 facts of ldf_00130.core plus ldfp_00120_start and ldfp_00120_success;
facts=order38 prints the facts that show when order 38's countdown starts (ldf_00270.core; see
docs/reference/features/order-timers.md). The table embeds each resource's UUID and DefaultValue (built offline from
ds/mission/main_sub_mission/00130, 00120 and 00270 with offline core and RTTI readers), so a live Windows Python
needs no core dump. The lookup is the same
FactDatabase lookup the mission graph uses, in the global context at image+0x48887b0 (the FactDatabaseGlobalContext
the mission scripts pass): ldfp_ facts are persistent; ldfn_ facts are non-persistent per run and readable while
set, otherwise their DefaultValue. Persistent and non-persistent facts share that context in the scripts.

The recycle refusal for order 15 reads BooleanFact idfp_00127_CrystalWarning (DSUIMenuResource
Fact_M127_RecycleCrystalWarning): true means the terminal will answer "You have not completed all the necessary
objectives..." when crystals are recycled (DSUIDeviceBaggageMenuDataSourceResource.Dialog_RecycleCrystal). This
reader prints it beside GoToBTArea, BloodGrenadeGazerKill, GazerKillComplete, progress and RecycleCrystal, and the
four m00127_todo_0N_StateFact integers, so a live run shows which objective is still missing. Nothing here writes."""
import ctypes, ctypes.wintypes as w, json, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map

MISSION_SYSTEM = 0x7c0aff8          # *(image+...) = DSMissionSystem
FACT_DATABASE = 0x5794720           # *(image+...) = FactDatabase object
FACT_GLOBAL_CONTEXT = 0x48887b0     # 16 bytes: the global context UUID the UI tests facts with
ENTRY_SIZE = 0xa0

# Static name table for fact=NAME / factfile=CORE_PATH, generated offline from the extracted cores named below
# with offline core and RTTI readers. Value: (resource UUID, DefaultValue,
# is IntegerFact, is persistent). Nothing here reads a core at run time.
FACTS = {
    'ldfn_00130_catcher_afterdemo_skip': ('651cf870-6a11-422d-901a-3f514891b149', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03300': ('094fa4f0-b329-4829-b165-5b645a71dbc3', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03300_trigger_once': ('42eaa230-32c4-4058-9805-0b6c2689851d', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03400': ('cea1fdde-f44d-4e27-a4fc-2613386033ce', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03600': ('f0d5868e-514b-4a92-a5cc-4a3ad9734dfb', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03600_trigger_once': ('24549652-6164-44b0-bfb2-b88c22b8c848', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03610': ('5cf88165-7598-4b74-82cd-f96d97d5329d', 0, False, False),
    'ldfn_00130_demo_playing_Cs02s03700': ('454d0433-4fa5-4b97-a369-959a9c1a76d2', 0, False, False),
    'ldfn_00130_demo_transition_type_Cs02s03300': ('b3c4dabb-4264-44ab-804e-22c9a43d5953', 0, True, False),
    'ldfn_00130_demo_transition_type_Cs02s03600': ('4b8a5d1d-447e-4576-af92-1bb5f5ae6613', 0, True, False),
    'ldfn_00130_hide_close_gate': ('0b5a2428-c0ab-46f1-a215-ed071460e9bc', 0, False, False),
    'ldfn_00130_hide_open_gate': ('49be4f46-10ba-43fb-8502-09d7f558b0e9', 0, False, False),
    'ldfn_00130_hide_ship': ('42459775-aa64-4144-815e-11d2457917b1', 0, False, False),
    'ldfn_00130_is_near_107': ('e18f1c5d-07c2-4195-a6ae-4ae92861fed8', 0, False, False),
    'ldfn_00130_move_field_object_cs02_s03300': ('89d73009-9a31-4886-8909-307ac801ad83', 0, False, False),
    'ldfn_00130_move_to_gate': ('4ee2b86c-f80f-497d-bb30-cba655575ecb', 0, False, False),
    'ldfn_00130_spawned_catcher': ('f4b0284c-9d41-42b7-89c8-794a1f9044c5', 0, False, False),
    'ldfn_00130_start_loading_process_Cs02s03600_to_Cs02s03610': ('1cfa19a6-88d8-4273-b5ba-a60205a9dc03', 0, False, False),
    'ldfp_00130_Nightmare': ('efe2e9db-eae3-499a-b567-dc0dfeb9a80f', 0, False, True),
    'ldfp_00130_defeated_catcher': ('2b69ff09-3611-4d20-b955-8aff2c4ea523', 0, False, True),
    'ldfp_00130_demo_finished_Cs02s03300': ('def01188-4317-4648-aef4-4b0d10d6bc07', 0, False, True),
    'ldfp_00130_demo_finished_Cs02s03400': ('4299bf83-8ac2-49be-b31a-32a2469411c1', 0, False, True),
    'ldfp_00130_demo_finished_Cs02s03600': ('08d6358e-f228-49e5-bb6e-092f7f6b3ff9', 0, False, True),
    'ldfp_00130_demo_finished_Cs02s03610': ('5324f6ea-925d-4378-a10b-a15fa7a68473', 0, False, True),
    'ldfp_00130_demo_finished_Cs02s03700': ('9b6a9327-6d9c-4914-b5dd-eea3ca6ae3b4', 0, False, True),
    'ldfp_00130_disable_ship': ('b588e8d0-a6c0-435d-abb6-064b3190224a', 0, False, True),
    'ldfp_00130_end_lostbaggage_active': ('83433bd4-e8e1-4bab-ae10-0a1b4f42f8c7', 0, False, True),
    'ldfp_00130_finished_result': ('e2c59d64-e6a5-4063-997b-9b0e7bf709a8', 0, False, True),
    'ldfp_00130_gate_open': ('83e8d010-2b38-49fe-995c-9894da0031c0', 0, False, True),
    'ldfp_00130_lostbaggage_nightmare': ('7db306aa-4dd9-4fcc-a5f6-7971de3df77c', 0, False, True),
    'ldfp_00130_lostbaggage_nightmare_rk': ('231755f7-a984-4891-bcc7-75b8fbbdf605', 0, False, True),
    'ldfp_00130_marker_port': ('41c37aea-abe1-4870-8f98-f40160411ab3', 0, False, True),
    'ldfp_00130_mission_scene_condition': ('d5251ec4-e318-4c53-af71-b1af33815da0', 0, False, True),
    'ldfp_00130_progress': ('e20912e0-b612-4842-90ff-ed501b3a83a0', 0, False, True),
    'ldfp_00130_radio_BeforeVoyage_000': ('43367dea-2d2f-4423-b74e-1257dd04e950', 0, False, True),
    'ldfp_00130_radio_BeforeVoyage_010': ('aae8697f-904b-4c52-9113-d10605a59265', 0, False, True),
    'ldfp_00130_radio_BeforeVoyage_020': ('3adfe49f-4464-4c4a-ac6d-5fff9d8c139d', 0, False, True),
    'ldfp_00130_radio_begin_BeforeVoyage': ('811cd81e-47b3-4d79-8cc5-bdbd3f5596cf', 0, False, True),
    'ldfp_00130_radio_play_020': ('09b987d3-f600-470f-a9c3-029db4f00ff4', 0, False, True),
    'ldfp_00130_radio_realtime_finished_010': ('968b5488-76ed-4de1-8b8c-8d9db3136be8', 0, False, True),
    'ldfp_00130_start': ('decb9bb1-998b-4349-8e99-3f8bf8c1c4bb', 0, False, True),
    'ldfp_00130_start_lostbaggage_active': ('ea5001bc-bbe7-4daf-9a9c-ca259b7de0c6', 0, False, True),
    'ldfp_00130_startbefore': ('1843b391-eec8-4727-bce9-6c768174a7b2', 0, False, True),
    'ldfp_00130_success': ('da1e7b77-f850-4cc2-afb7-6e0a91111b18', 0, False, True),
    'ldfp_00130_unload_mission_scene': ('49f4dbbd-6d44-4032-8bc9-9923f355b297', 0, False, True),
    'ldfn_00120_010_realtimeradio': ('a9cc16f9-47ca-47c5-b1e2-1c42dda50a7d', 0, False, False),
    'ldfn_00120_radio_check_baggagenum': ('e31ea8bb-9e6c-4246-8b0a-1bd9fa274f66', 0, True, False),
    'ldfp_00120_010_realtimeradioEnd': ('9b950cb1-939b-4a5b-8727-a8203fade946', 0, False, True),
    'ldfp_00120_030_realtimeradioEnd': ('52f8e5b0-0074-4c45-a988-756c0fe9dd28', 0, False, True),
    'ldfp_00120_Received_m127': ('b06e12ba-342d-47a7-b2a0-cd40c2d32e3b', 0, False, True),
    'ldfp_00120_ReminderRealTimeRadio': ('0af1dd21-f1bc-4e8b-9716-911d129681e9', 0, False, True),
    'ldfp_00120_defeated_catcher': ('67ca0225-bf11-491a-b5f1-284693f12267', 0, False, True),
    'ldfp_00120_end_lostbaggage_active': ('cf626410-0957-4c3b-a490-8fa7729cdc7d', 0, False, True),
    'ldfp_00120_mission_scene_condition': ('1ccc7ff0-ddf6-492d-a747-8900da772798', 0, False, True),
    'ldfp_00120_orders_received': ('732618f6-09d4-4190-a456-c397bc0dd0c7', 0, False, True),
    'ldfp_00120_play_Cs55S00102_C002_flow': ('9e501602-315e-4eb4-9222-e92ec55208d6', 0, False, True),
    'ldfp_00120_progress': ('02f505d3-6a79-476d-80e4-9e5f800d9cc2', 0, False, True),
    'ldfp_00120_radio_BloodGrenade_end': ('a557c3d3-27fd-4f8f-813f-faf488293263', 0, False, True),
    'ldfp_00120_radio_topmenu': ('657a7e58-8d9c-4de2-87ff-b5e532372c58', 0, False, True),
    'ldfp_00120_radio_training_end': ('43c0d774-c8e3-4077-9c5d-13f813632fba', 0, False, True),
    'ldfp_00120_start': ('60a63d08-ebd3-46b6-9768-9512b4081fec', 0, False, True),
    'ldfp_00120_start_lostbaggage_active': ('cb45e34f-279c-4817-87b3-d12ae097a0ba', 0, False, True),
    'ldfp_00120_success': ('a512b908-3c88-4af6-8bfa-a7fd0a7a0074', 0, False, True),
    'ldfp_00120_unload_mission_scene': ('87c6065b-9e91-4609-b1e5-c47c59a98416', 0, False, True),
    # Order 38 / native mission 270 (ldf_00270.core). progress is the mission resource's ProgressFact, written by the
    # mission system on its start transition; progress_nuclear_event is written by the graph's StartScript. The
    # countdown waits for both and for the tar-swamp scene's MsgSceneDoneActivating handler. facts=order38 shows every
    # stage of that chain live.
    'ldfp_00270_progress': ('dd78857a-ece7-444a-9b33-c21ebe241597', 0, False, True),
    'ldfp_00270_progress_nuclear_event': ('42a84b7f-d3e3-44cd-8e11-dcab5217e643', 0, False, True),
    'ldfp_00270_already_activateed_scene_for_Cs03S01290': ('ff2aefda-7d86-44d1-b9f2-2bbe51cdbd8c', 0, False, True),
    'ldfp_00270_is_bomb_in_tar_swamp': ('3607c913-0d2e-4656-8c79-a81a669cc8e2', 0, False, True),
    'ldfp_00270_progress_nuclear_timer': ('7fd73ac0-d1ae-4b3e-b488-c636e9158713', 0, False, True),
    'ldfp_00270_start_nuclear_timer': ('d04b03c6-ac14-4cfb-921f-cc814e520505', 0, False, True),
    'ldfp_00270_start': ('2f373072-eb3a-4a69-b3f8-979c33d43bab', 0, False, True),
    'ldfp_00270_success': ('efd689ef-24c7-4a92-9b6b-d7ba4be32ade', 0, False, True),
    'ldfp_00270_is_in_trigger_around_tar': ('17b6e289-a0a6-41bd-af7e-18182c176991', 0, False, True),
    'ldfp_00270_mission_scene_activate': ('c5a3303e-bbc1-4c02-ba9e-3ade8a496ece', 0, False, True),
    'ldfp_00270_mission_scene_unloading': ('9e41875f-9a6d-4055-b491-546745a3c87f', 0, False, True),
    'ldfn_00270_play_Cs03S01290': ('bc166bf5-170f-4538-bc1c-e9136d6e6ef7', 0, False, False),
    'ldfn_00270_start_timer_at_232_sensor': ('a335d159-3fd9-4bee-b413-4c77870ddce2', 0, False, False),
    'ldfn_00270_timer_call_count_at_232_sensor': ('bd446efe-1d0b-440b-9073-ff5117a7c194', 0, True, False),
    'ldfn_00270_is_player_in_tar_swamp_when_throw_bomb': ('eb35d788-030c-4f52-a8e3-535fd4bc3576', 0, False, False),
    'ldfn_00270_nuclear_game_over_count': ('548d6a99-1667-4608-9964-fed7231c61f2', 0, True, False),
}
# The facts of each source core that this table knows (all 45 of ldf_00130.core, all 19 of ldf_00120.core); the
# table is keyed by name. ldf_00270.core holds 48, of which the countdown chain below is included.
CORE_FACTS = {
    'ds/mission/main_sub_mission/00130/ldf_00130.core':
        sorted(n for n in FACTS if n.startswith(('ldfp_00130_', 'ldfn_00130_'))),
    'ds/mission/main_sub_mission/00120/ldf_00120.core':
        sorted(n for n in FACTS if n.startswith(('ldfp_00120_', 'ldfn_00120_'))),
    'ds/mission/main_sub_mission/00270/ldf_00270.core':
        sorted(n for n in FACTS if n.startswith(('ldfp_00270_', 'ldfn_00270_'))),
}
ORDER16_FACTS = (CORE_FACTS['ds/mission/main_sub_mission/00130/ldf_00130.core'] +
                 ['ldfp_00120_start', 'ldfp_00120_success'])
# Order 38's countdown chain and its guards (all ldf_00270). Read before and after entering the tar-swamp scene:
# progress and progress_nuclear_event say whether the mission's start ran, mission_scene_activate whether the
# mission's large scene was activated, and already_activateed_scene_for_Cs03S01290 whether the tar scene finished.
ORDER38_FACTS = ['ldfp_00270_progress', 'ldfp_00270_progress_nuclear_event',
                 'ldfp_00270_mission_scene_activate', 'ldfp_00270_start',
                 'ldfp_00270_already_activateed_scene_for_Cs03S01290', 'ldfp_00270_is_in_trigger_around_tar',
                 'ldfp_00270_is_bomb_in_tar_swamp', 'ldfp_00270_progress_nuclear_timer',
                 'ldfp_00270_start_nuclear_timer', 'ldfn_00270_start_timer_at_232_sensor',
                 'ldfn_00270_nuclear_game_over_count']
PRESETS = {'order16': ORDER16_FACTS, 'order38': ORDER38_FACTS}


def crc32c(data, crc=0):
    """x86 crc32 (CRC-32C/Castagnoli), what the fact hash maps use (crc32 r64,r/m64 in 0x1b038f0/0x1b037e0)."""
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ (0x82F63B78 if crc & 1 else 0)
    return crc & 0xffffffff


def hash16(key):
    """The maps' key hash: crc32c over the 16-byte key as two 64-bit halves, top bit forced (0x1b038f0)."""
    return (crc32c(key[8:], crc32c(key[:8])) | 0x80000000) & 0xffffffff


def hash_lookup(rd, u32, entries, cap, key, stride, keyoff):
    """Index of KEY in one robin-hood map, or -1. Mirrors 0x1b038f0/0x1b037e0: home = hash & (cap-1); an entry's
    stored word0 is its own home|0x80000000, so stop when ours is before it. Entry layout: u32 hash at +0, the
    16-byte key at +keyoff, value at +0x14, stride 0x18 (0x20 for the outer map)."""
    if not entries or cap < 1: return -1
    mask = cap - 1; h = hash16(key); home = h & mask; i = home
    while True:
        w0 = u32(entries + i * stride)
        if w0 == 0 or home < (w0 & mask): return -1
        if w0 == h and rd(entries + i * stride + keyoff, 16) == key: return i
        i = (i + 1) & mask
        if i == home: return -1


def fact_value_raw(rd, q, u32, db, ctx_key, fact_uuid, default, integer):
    """Value of the fact whose 16-byte resource UUID is FACT_UUID in the global context, else DEFAULT.
    The same two-level robin-hood lookup as the game."""
    if not db: return default, 'default'
    entries = q(db + 0x20)
    oi = hash_lookup(rd, u32, entries, u32(db + 0x2c), ctx_key, 0x20, 8)
    if oi < 0: return default, 'default'
    ctx = q(entries + oi * 0x20 + 0x18)
    if not ctx: return default, 'default'
    off = 0x50 if integer else 0xb0
    entries = q(ctx + off)
    ii = hash_lookup(rd, u32, entries, u32(ctx + off + 0xc), fact_uuid, 0x18, 4)
    if ii < 0: return default, 'default'
    val = rd(entries + ii * 0x18 + 0x14, 4 if integer else 1)
    if len(val) != (4 if integer else 1): return default, 'default'
    return struct.unpack('<i' if integer else '<B', val)[0], 'factdb'


def fact_value(rd, q, u32, db, ctx_key, fact, integer):
    """Value of a live fact resource (UUID at fact+8, DefaultValue at fact+0x30), else its default."""
    default = struct.unpack('<i' if integer else '<B', rd(fact + 0x30, 4 if integer else 1) or b'\0' * (4 if integer else 1))[0]
    if not db: return default, 'default'
    return fact_value_raw(rd, q, u32, db, ctx_key, rd(fact + 8, 16), default, integer)


def parse_uuid(text):
    """An 8-4-4-4-12 UUID string of this table as the 16 bytes the fact maps key on: the bytes in memory order, as the
    MSTART log prints them. data/story/*.txt writes the first three groups little-endian; swap them when copying a row."""
    return bytes.fromhex(text.replace('-', ''))


def core_facts(path):
    """Names of a known ldf core, matched by full path, trailing path or basename; None if unknown."""
    norm = path.replace('\\', '/').strip()
    base = norm.rsplit('/', 1)[-1]
    for known, names in CORE_FACTS.items():
        if norm == known or norm.endswith('/' + known) or base == known.rsplit('/', 1)[-1]:
            return names
    return None


def read_named_facts(rd, q, u32, db, ctx_key, names):
    """Read static-table facts without printing; returns (facts_by_name, unknown_names)."""
    facts, unknown = {}, []
    for name in names:
        row = FACTS.get(name)
        if row is None:
            unknown.append(name)
            continue
        uuid, default, integer, persistent = row
        value, where = fact_value_raw(rd, q, u32, db, ctx_key, parse_uuid(uuid), default, integer)
        facts[name] = dict(value=value, where=where, uuid=uuid, integer=integer, persistent=persistent, default=default)
    return facts, unknown


def show_named(rd, q, u32, db, ctx_key, name):
    """Print one static-table fact; False when NAME is not in the table."""
    facts, unknown = read_named_facts(rd, q, u32, db, ctx_key, [name])
    if unknown:
        print(' unknown fact %s (not in the static table; try facts=order16/order38 or factfile=CORE_PATH)' % name)
        return False
    row = facts[name]
    print(' %-62s %s = %-3s (%s, %s, default %d)' %
          (name, row['uuid'], row['value'], row['where'], 'persistent' if row['persistent'] else 'non-persistent', row['default']))
    return True


def rstr(rd, q, addr):
    """A Decima String member's text: the member holds a pointer to the character data (length at ptr-8)."""
    p = q(addr)
    if not p: return '?'
    n = struct.unpack('<i', rd(p - 8, 4) or b'\0\0\0\0')[0]
    return rd(p, n).decode('utf-8', 'replace') if 0 < n < 512 else (rd(p, 128).split(b'\0')[0].decode('utf-8', 'replace') or '?')


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        print('usage: objectives.py PID [--json] [mission=0x7f] [fact=NAME ...] [factfile=CORE_PATH] [facts=order16|order38]')
        return 2
    pid = int(sys.argv[1])
    json_mode = '--json' in sys.argv[2:]
    want = next((int(a.split('=', 1)[1], 0) for a in sys.argv[2:] if a.startswith('mission=')), 0x7f)
    fact_names = [a.split('=', 1)[1] for a in sys.argv[2:] if a.startswith('fact=')]
    fact_files = [a.split('=', 1)[1] for a in sys.argv[2:] if a.startswith('factfile=')]
    fact_presets = [a.split('=', 1)[1] for a in sys.argv[2:] if a.startswith('facts=')]
    k = ctypes.WinDLL('kernel32'); ps = ctypes.WinDLL('psapi'); h = k.OpenProcess(0x0410, False, pid)
    def rd(a, n):
        b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
        return b.raw[:g.value] if a and k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
    def q(a): b = rd(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0
    def u32(a): b = rd(a, 4); return struct.unpack('<I', b)[0] if len(b) == 4 else 0
    def u16(a): b = rd(a, 2); return struct.unpack('<H', b)[0] if len(b) == 2 else 0
    def u64(a): b = rd(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0
    def u8(a): b = rd(a, 1); return b[0] if b else 0
    mods = (ctypes.c_void_p * 1024)(); need = w.DWORD(); ps.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); base = imagemap.loaded(pid, mods[0])
    S = q(base + MISSION_SYSTEM); db = q(base + FACT_DATABASE); ctx_key = rd(base + FACT_GLOBAL_CONTEXT, 16)
    if not json_mode:
        print('mission system %x fact database %x' % (S, db))
        if len(ctx_key) != 16 or not db: print('warning: fact database or global context unreadable; values fall back to DefaultValue')
    if fact_names or fact_files or fact_presets:
        wanted = list(fact_names); bad_presets = []; bad_cores = []
        for preset in fact_presets:
            if preset not in PRESETS:
                bad_presets.append(preset)
                if not json_mode:
                    print('unknown facts preset %s (known: %s)' % (preset, ', '.join(sorted(PRESETS))))
            else:
                wanted.extend(PRESETS[preset])
        for path in fact_files:
            names = core_facts(path)
            if names is None:
                bad_cores.append(path)
                if not json_mode:
                    print('unknown fact core %s (known: %s)' % (path, ', '.join(CORE_FACTS)))
            else:
                wanted.extend(names)
        ordered = []
        for name in wanted:
            if name not in ordered: ordered.append(name)
        if not ordered:
            if json_mode:
                print(json.dumps(dict(ok=False, why='no valid facts requested', bad_presets=bad_presets, bad_cores=bad_cores)))
            else:
                print('nothing to print: give fact=NAME, factfile=CORE_PATH or facts=order16/order38')
            return 2
        if json_mode:
            facts, unknown = read_named_facts(rd, q, u32, db, ctx_key, ordered)
            bad = bool(bad_presets or bad_cores or unknown)
            print(json.dumps(dict(ok=bool(db and len(ctx_key) == 16 and not bad),
                                  factdb_readable=bool(db and len(ctx_key) == 16),
                                  mission_system=hex(S), fact_database=hex(db),
                                  facts=facts, unknown=unknown, bad_presets=bad_presets, bad_cores=bad_cores)))
            return 2 if bad else 0
        bad = bool(bad_presets or bad_cores)
        print('named facts (%d, global FactDatabase context):' % len(ordered))
        for name in ordered:
            if not show_named(rd, q, u32, db, ctx_key, name): bad = True
        return 2 if bad else 0
    if json_mode:
        print(json.dumps(dict(ok=False, why='--json requires fact=NAME, factfile=CORE_PATH or facts=order16/order38')))
        return 2
    if not S: print('no mission system (not in world?)'); return 1
    STATE = {1: 'Available', 2: 'Ready', 4: 'Progress', 8: 'Failed', 16: 'Success', 32: 'Cancel', 64: 'NotAvailable',
             128: 'Returned', 256: 'Used', 512: 'Missing', 1024: 'Consign', 2048: 'CompleteAutomation'}
    def show(label, fact, integer):
        if not fact: print(' %-34s -' % label); return
        value, where = fact_value(rd, q, u32, db, ctx_key, fact, integer)
        print(' %-34s %-42s = %s (%s)' % (label, rstr(rd, q, fact + 0x20), value, where))
    found = False
    for off in (0x108, 0x110, 0x118):
        A = q(S + off)
        if not A: continue
        n = struct.unpack('<i', rd(A, 4) or b'\0\0\0\0')[0]; p = q(A + 8)
        for i in range(min(max(n, 0), 20000)):
            e = p + i * ENTRY_SIZE
            mid = u64(e + 0x38)
            if mid != want: continue
            found = True
            res, inst = q(e), q(e + 8)
            print('order %x in array +%x entry %x: resource %x instance %x' % (mid, off, e, res, inst))
            print(' entry state %s (%d) mask %x flags %x' % (STATE.get(u16(e + 0x2c), '?'), u16(e + 0x2c), u8(e + 0x2a), u32(e + 0x30)))
            if not res: continue
            print(' resource mission id %x no %d category %d' % (u64(res + 0x38), u32(res + 0x40), u8(res + 0x46)))
            show('progress fact', q(res + 0x130), False)
            gs = q(res + 0x28)
            start = q(gs + 0x38) if gs else 0
            nodes = q(start + 0x98) if start else 0
            if nodes:
                cnt = u32(nodes + 0x20); data = q(nodes + 0x28)
                print(' graph facts (%d parameters):' % cnt)
                for j in range(min(cnt, 256)):
                    pp = data + j * 0x68
                    name = rstr(rd, q, pp); tn = rstr(rd, q, pp + 8); obj = q(pp + 0x30)
                    if obj and tn in ('BooleanFact', 'IntegerFact'):
                        show('%s [%s]' % (name, tn), obj, tn == 'IntegerFact')
            groups = res + 0x150; gc = u32(groups); gd = q(groups + 8)
            total = 0
            for gi in range(min(gc, 64)):
                group = q(gd + 8 * gi)
                if not group: continue
                nc = u32(group + 0x28); nd = q(group + 0x30)
                print(' todo group %d: %d nodes' % (gi, nc))
                for ni in range(min(nc, 64)):
                    node = q(nd + 8 * ni)
                    if not node: continue
                    total += 1
                    disp, state = q(node + 0x20), q(node + 0x28)
                    print('  todo %d uuid %s' % (total, rd(node + 8, 16).hex()[:8]))
                    show('   display fact', disp, False)
                    show('   state fact', state, True)
    if not found: print('order %x not present in the mission arrays (not taken, or not loaded)' % want)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
