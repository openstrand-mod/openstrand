"""Offline coverage of the B10 setting-match/subtitle acceptance smoke: its plan and switches, the SETTINGS/SUBRELAY
parsers, the native difficulty decoder on fake process memory, the fake two-copy run (different and same difficulty) and
the mutants that must fail the check they break.

The smoke is run exactly as dskit would (argv TAG) with group_live.Live replaced by FakeLive: no Windows, no slot, no
sleeping. A passing world writes the mod's real log lines and the server's `setting`/`subtitle` events; a mutant removes
or breaks one answer and the smoke must fail (or skip, for a premise that cannot be proven) with the named check.
"""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import settingmatch_smoke as smoke  # noqa: E402
import settingmatch_read as reader  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke  # noqa: E402

SMOKE = KIT / 'settingmatch_smoke.py'
ROOT = Path(__file__).resolve().parents[3]
MOD_SETTINGSMATCH = ROOT / 'mod' / 'settingsmatch.h'
MOD_CONFIG = ROOT / 'mod' / 'config.cpp'
BASE = 0x140000000

WORLD = 'UI state: gameplay flags=- next=- page=0 phase=0 layers=0/0 world=1 item=unknown'
# The real title/New Game/first-run lines (same evidence as test_titleflow_smoke) for the opt-in newgame route.
TITLE_CONTINUE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                  'item=unknown menu=- focus=itm_continue#0 text="Continue|Continue" dialog=none')
TITLE_NEWGAME = TITLE_CONTINUE.replace('focus=itm_continue#0 text="Continue|Continue"',
                                       'focus=itm_new_game#1 text="New Game|New Game"')
DIALOG_START_CANCEL = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                       'item=unknown menu=- focus=itm_hdr_title_menu_common_dialog_ng#1 text="Cancel" '
                       'dialog=pnl_title_menu_common_dialog dialogtext="Are you sure you want to start a new game?"')
DIALOG_START_OK = DIALOG_START_CANCEL.replace('itm_hdr_title_menu_common_dialog_ng#1 text="Cancel"',
                                              'itm_hdr_title_menu_common_dialog_ok#0 text="OK"')
DIALOG_CONFIRM_CANCEL = DIALOG_START_CANCEL.replace(
    'dialogtext="Are you sure you want to start a new game?"',
    'dialogtext="Start the game at the selected difficulty level?"')
DIALOG_CONFIRM_OK = DIALOG_CONFIRM_CANCEL.replace('itm_hdr_title_menu_common_dialog_ng#1 text="Cancel"',
                                                  'itm_hdr_title_menu_common_dialog_ok#0 text="OK"')
TEXT_SIZE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
             'item=unknown menu=- focus=itm_title_menu_fontsize_large#1 text="Large|Large" dialog=none')
SDR = ('UI state: paused flags=Setup+SystemPause page=14:ui_sdr_config_menu_view phase=2 layers=6/0 '
       'world=1 item=unknown menu=- focus=lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5" '
       'dialog=none')
SDR_CONFIRM = SDR.replace('lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"',
                          'pnl_config_menu_decide_panel#1 text="Confirm"')
SDR_UNPINNED = SDR.replace('focus=lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"',
                           'focus=lst_item_sdr_config_sdr#1 text="Color Space"')
BIRTHDAY_MONTH = SDR.replace('14:ui_sdr_config_menu_view', '11:ui_birthday_menu_view').replace(
    'lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"', 'itm_birthday_list_month#3 text="1|1"')
BIRTHDAY_DAY = BIRTHDAY_MONTH.replace('list_month', 'list_date')
BIRTHDAY_CONFIRM = BIRTHDAY_MONTH.replace('itm_birthday_list_month#3 text="1|1"',
                                          'pnl_birthday_menu_confirmation#2 text="Is this your birthday?"')
BIRTHDAY_CONTINUE = BIRTHDAY_MONTH.replace('itm_birthday_list_month#3 text="1|1"',
                                           'pnl_birthday_menu_decided#3 text="Higher levels of DOOMS abilities have been observed"')
CUTSCENE = ('UI state: cutscene flags=Cutscene+Movie page=unknown world=1 item=unknown menu=unknown '
            'focus=unknown dialog=unknown')


def difficulty_line(value):
    label = smoke.DIFFICULTY_LABELS[value]
    return ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
            f'item=unknown menu=- focus=itm_title_menu_difficulty_{label.lower().replace(" ", "_")}#{value} '
            f'text="{label}|{label}" dialog=none')
SHOWN = 'OTHERS near 1 connected 1 bodies made 1 shown 1'
ON = 'SUBRELAY on: this game\'s subtitles are said to the group (showing the group\'s is off: subtitle_relay_apply)'
ON_APPLY = 'SUBRELAY on: this game\'s subtitles are said to the group and the group\'s shown'
WOULD = 'SUBRELAY would show (subtitle_relay_apply is off): Bring it to the distribution centre.'
SHOWN_LINE = 'SUBRELAY Host Sam shown: Bring it to the distribution centre.'


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'DS_', 'SETTINGMATCH_')) and k not in ('W', 'T', 'EV')}


def dry(*args, **extra):
    env = offline_env(); env.update(extra)
    out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry', *args],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


class Plan(unittest.TestCase):
    def test_plan_is_game_free_and_names_the_acceptance(self):
        with tempfile.TemporaryDirectory() as folder:
            code, plan = dry()
            self.assertEqual(code, 0, plan)
            self.assertEqual(plan['feature'], 'settingmatch')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertEqual(plan['copies'], 2)
            self.assertFalse(plan['writes_game'])
            self.assertFalse(plan['live_verified'])
            self.assertEqual((plan['mode'], plan['subtitle']), ('auto', 'observe'))
            for key in ('setting_match', 'subtitle_relay', 'subtitle_relay_apply', 'auto_continue'):
                self.assertIn(key, plan['config_keys'])
            for name in ('both_shown', 'warnings_both_ways', 'difficulty_values_differ', 'server_relay_s0',
                         'subtitle_no_replay_while_off', 'alive'):
                self.assertIn(repr(name), plan['assertions'])
            self.assertTrue(any('read-only' in step for step in plan['steps']))
            self.assertTrue(any('read-only capture' in finding for finding in plan['findings']))
            self.assertTrue(any('no setting route' in finding for finding in plan['findings']))
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_playback_is_accepted_and_names_the_write_proof(self):
        code, plan = dry(SETTINGMATCH_SUBTITLE='playback')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['subtitle'], 'playback')
        for name in ("f'subrelay_apply_on_s{slot}'", "'subtitle_played'", "f'subtitle_from_peer_s{slot}'",
                     "f'subtitle_once_s{slot}'"):
            self.assertIn(name, plan['assertions'])
        self.assertTrue(any('subtitle_relay_apply' in line and 'playback' in line for line in plan['configuration']))

    def test_switches_and_refusals(self):
        code, plan = dry(SETTINGMATCH_MODE='different', SETTINGMATCH_SAVE='savepair --per-slot',
                         SETTINGMATCH_DIFFICULTY_S0='1', SETTINGMATCH_DIFFICULTY_S1='4',
                         SETTINGMATCH_SUBTITLE='off', SETTINGMATCH_READ_WAIT_S='20')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['baseline'], 'savepair --per-slot')
        self.assertEqual((plan['mode'], plan['subtitle']), ('different', 'off'))
        self.assertEqual(plan['expected_difficulty'], {'s0': 1, 's1': 4})
        self.assertEqual(plan['settings']['read_wait_s'], 20.0)
        for bad in (dict(SETTINGMATCH_MODE='both'), dict(SETTINGMATCH_SAVE='../secret'),
                    dict(SETTINGMATCH_SAVE='savepair --only autosave1'), dict(SETTINGMATCH_DIFFICULTY_S0='5'),
                    dict(SETTINGMATCH_DIFFICULTY_S1='x'), dict(SETTINGMATCH_SUBTITLE='on'),
                    dict(SETTINGMATCH_READ_WAIT_S='1'), dict(SETTINGMATCH_FRESH_S='0')):
            with self.subTest(bad=bad):
                self.assertNotEqual(dry(**bad)[0], 0)

    def test_a_live_run_needs_a_valid_tag(self):
        out = subprocess.run([sys.executable, '-B', str(SMOKE)], env=offline_env(), capture_output=True, text=True, timeout=20)
        self.assertNotEqual(out.returncode, 0)
        out = subprocess.run([sys.executable, '-B', str(SMOKE), 'bad tag!'], env=offline_env(), capture_output=True, text=True, timeout=20)
        self.assertNotEqual(out.returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        plan = dry()[1]
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)

    def test_commands_never_write_game_memory_or_drive_a_setting(self):
        plan = dry()[1]
        commands = ' '.join(plan['commands'])
        for unsafe in ('memwrite', 'WriteProcessMemory', 'profile.set', 'nativeSet', 'puppet.story', 'titleflow',
                       'titleload'):
            self.assertNotIn(unsafe, commands)
        source = SMOKE.read_text()
        for unsafe in ('WriteProcessMemory', 'memwrite', 'nativeSet', '0x2dcf930'):
            self.assertNotIn(unsafe, source)


class Parsers(unittest.TestCase):
    def test_warnings(self):
        text = ('SETTINGS setting 1 differs in the group (here 2): Visiting Sam=4 (a warning only: nobody is refused)\n'
                'SETTINGS setting 1 differs in the group (here 2): Visiting Sam=4 Third Sam=0 (a warning only: nobody is refused)\n')
        rows = smoke.warnings(text)
        self.assertEqual(len(rows), 2)
        self.assertEqual((rows[1]['key'], rows[1]['here']), (1, 2))
        self.assertEqual([(e['name'], e['value']) for e in rows[1]['entries']],
                         [('Visiting Sam', 4), ('Third Sam', 0)])
        self.assertEqual(smoke.warning_for(text, 'Visiting Sam', 4)['here'], 2)
        self.assertIsNone(smoke.warning_for(text, 'Host Sam', 2))
        self.assertTrue(smoke.warning_named(text, 'Third Sam'))
        self.assertFalse(smoke.warning_named(text, 'Host Sam'))
        self.assertEqual(smoke.warnings('nothing here'), [])

    def test_refusal_and_subtitle_lines(self):
        self.assertTrue(smoke.SETTING_REFUSAL.search('SETTINGS setting 1 refused on the server'))
        self.assertFalse(smoke.SETTING_REFUSAL.search('SETTINGS setting 1 differs in the group (here 2): x=3'))
        on = smoke.subrelay_state(ON)
        self.assertEqual((on['kind'], 'subtitle_relay_apply' in on['detail']), ('on', True))
        self.assertEqual(smoke.subrelay_state('SUBRELAY unavailable: the game differs')['kind'], 'unavailable')
        self.assertIsNone(smoke.subrelay_state('nothing here'))
        self.assertEqual(smoke.would_show('x\n' + WOULD + '\n'), [WOULD])
        self.assertEqual(smoke.shown_lines(SHOWN_LINE), [SHOWN_LINE])
        self.assertEqual(smoke.shown_lines(WOULD), [])
        # The write proof: the playback line is different from the observe line, and a shown line yields its text.
        apply_on = smoke.subrelay_state(ON_APPLY)
        self.assertTrue(smoke.subrelay_apply_on(apply_on))
        self.assertFalse(smoke.subrelay_apply_on(smoke.subrelay_state(ON)))
        self.assertFalse(smoke.subrelay_apply_on(None))
        self.assertEqual(smoke.shown_texts(SHOWN_LINE), ['Bring it to the distribution centre.'])
        self.assertEqual(smoke.shown_texts('SUBRELAY Visiting Sam not shown (no owner yet): later\n'), [])

    def test_event_admission(self):
        view = dict(you=1, events=[dict(kind='setting', key=1, value=4, party=2, name='Visiting Sam', age=1,
                                        own=False, stamp=2)])
        good = smoke.event_admission(view, 'Visiting Sam', 4, 5)
        self.assertTrue(good['ok'], good)
        for mutant, why in ((dict(value=2), 'value'), (dict(party=1), 'own party'), (dict(name='Host Sam'), 'name'),
                            (dict(age=9), 'age'), (dict(own=True), 'own'), (dict(key=2), 'no setting')):
            with self.subTest(why=why):
                row = dict(view['events'][0], **mutant)
                self.assertFalse(smoke.event_admission(dict(view, events=[row]), 'Visiting Sam', 4, 5)['ok'])
        self.assertFalse(smoke.event_admission(dict(view, events=[]), 'Visiting Sam', 4, 5)['ok'])

    def test_subtitle_admission(self):
        view = dict(you=1, events=[dict(kind='subtitle', key=12, value=1, party=2, name='Visiting Sam', age=1,
                                        own=False, stamp=1, text='Hello', speaker='Sam', data=[1, 5, 6, 2])])
        self.assertTrue(smoke.subtitle_admission(view, 5)['ok'])
        for mutant in (dict(value=0), dict(text=''), dict(data=[1, 2]), dict(party=1), dict(own=True),
                       dict(name=''), dict(age=9)):
            with self.subTest(mutant=mutant):
                row = dict(view['events'][0], **mutant)
                self.assertFalse(smoke.subtitle_admission(dict(view, events=[row]), 5)['ok'])
        self.assertFalse(smoke.subtitle_admission(dict(view, events=[]), 5)['ok'])


class FakeMemory:
    def __init__(self):
        self.data = {}

    def put(self, address, raw):
        for i, byte in enumerate(raw):
            self.data[address + i] = byte

    def put_u8(self, address, value):
        self.put(address, struct.pack('<B', value))

    def put_i32(self, address, value):
        self.put(address, struct.pack('<i', value))

    def put_u64(self, address, value):
        self.put(address, struct.pack('<Q', value))

    def read(self, address, size):
        try:
            return bytes(self.data[address + i] for i in range(size))
        except KeyError:
            raise OSError(f'unreadable {address:#x}+{size}')


def native(forced=None, profile=None):
    """Fake memory with the forced and/or profile paths. FORCED: (on, value); PROFILE: byte or None for a null table."""
    m = FakeMemory()
    if forced is not None:
        on, value = forced
        m.put_u64(BASE + reader.FORCED_GLOBAL_RVA, 0x2000)
        m.put_u8(0x2000 + reader.FORCED_ON, on)
        m.put_u8(0x2000 + reader.FORCED_VALUE, value)
    if profile is not None:
        m.put_u64(BASE + reader.PROFILE_GLOBAL_RVA, 0x3000)
        if profile is not False:
            m.put_u64(0x3000 + reader.PROFILE_BLOCK + reader.PROFILE_BYTES, 0x4000)
            m.put_u8(0x4000 + reader.TYPE_BYTE, profile)
    return m


class Reader(unittest.TestCase):
    def test_forced_path(self):
        doc = reader.decode(native(forced=(1, 3)).read, BASE)
        self.assertEqual((doc['difficulty'], doc['source']), (3, 'forced'))
        self.assertEqual((doc['forced']['on'], doc['forced']['value']), (1, 3))

    def test_forced_off_falls_back_to_the_profile(self):
        doc = reader.decode(native(forced=(0, 4), profile=1).read, BASE)
        self.assertEqual((doc['difficulty'], doc['source'], doc['profile']['byte']), (1, 'profile', 1))

    def test_out_of_range_reads_as_two(self):
        self.assertEqual(reader.decode(native(forced=(1, 9)).read, BASE)['difficulty'], 2)
        self.assertEqual(reader.decode(native(profile=9).read, BASE)['difficulty'], 2)

    def test_unreadable_is_not_a_guess(self):
        doc = reader.decode(native(profile=False).read, BASE)
        self.assertEqual((doc['difficulty'], doc['source']), (None, 'unreadable'))
        self.assertIn('unreadable', doc['why'])
        doc = reader.decode(FakeMemory().read, BASE)
        self.assertEqual((doc['difficulty'], doc['source']), (None, 'unreadable'))
        self.assertTrue(doc['why'])

    @unittest.skipUnless(MOD_SETTINGSMATCH.exists(), 'the mod checkout is not here')
    def test_constants_match_the_mod(self):
        header = MOD_SETTINGSMATCH.read_text()
        for text in ('ForcedGlobalRva=0x7bf83c0', 'ForcedOn=0x614', 'ForcedValue=0x615',
                     'ProfileGlobalRva=0x7be6a48', 'ProfileBlock=0x260', 'ProfileBytes=0xa0', 'TypeByte=6'):
            self.assertIn(text, header)


def difficulty_doc(slot, value, source='profile'):
    return dict(format=1, base=hex(BASE), difficulty=value, source=source, why='',
                forced=dict(global_rva='0x7bf83c0', global_=None, on=None, value=None),
                profile=dict(global_rva='0x7be6a48', global_=hex(0x3000 + slot), bytes=hex(0x4000 + slot),
                             byte=value if source == 'profile' else 1),
                type_byte=6, most=4)


def peer_event(slot, value):
    other = 1 - slot
    return dict(kind='setting', key=1, value=value, party=other + 1, name=('Host Sam', 'Visiting Sam')[other],
                age=1, own=False, stamp=10 + slot)


def subtitle_event(slot):
    other = 1 - slot
    return dict(kind='subtitle', key=100 + other, value=1, party=other + 1,
                name=('Host Sam', 'Visiting Sam')[other], age=1, own=False, stamp=20 + slot,
                text='Bring it to the distribution centre.', speaker='Sam', data=[1, 5, 6, 2])


def setting_world(values=(2, 4), *, warn=True, relay=True, mutate=False, refusal=False, subtitle=True,
                  subtitle_lines=True, would=True, wrong_warning=False, stale=False, shown_line=False,
                  subrelay=True, shown=True, stale_slot=None, out_of_phase=False, subtitle_slots=(0, 1),
                  subtitle_transient=False, bad_subtitle=False, newgame=False, newgame_mutant=None,
                  playback=False, playback_foreign=False, playback_repeat=False, playback_missing=False,
                  playback_kept=False):
    """A fake two-copy run. Mutants switch one answer off or break it."""
    w = World()
    w.ui_state = WORLD
    docs = {slot: difficulty_doc(slot, values[slot]) for slot in (0, 1)}
    reads = {slot: 0 for slot in (0, 1)}
    views_seen = {0: 0, 1: 0}
    ng_stage = {0: 'title', 1: 'title'}
    ng_target = {0: 2, 1: 3}
    first_down_lost = {0: False, 1: False}   # 'lost_first_down': the game drops one DOWN on the drawn brightness page
    playback_shown = {0: set(), 1: set()}    # the events a copy already replayed (a real run shows a line once)
    if newgame:
        w.ui_states[0] = w.ui_states[1] = TITLE_CONTINUE

    def launch(w, slot, args):
        if shown:
            w.log(slot, SHOWN)
        if subtitle:
            w.log(slot, (ON_APPLY if playback else ON) if subrelay else 'SUBRELAY unavailable: the game\'s subtitle code differs')
        if warn and values[0] != values[1] and not newgame:
            other = 1 - slot
            value = values[other] + (1 if wrong_warning and slot == 0 else 0)
            w.log(slot, f'SETTINGS setting 1 differs in the group (here {values[slot]}): '
                        f'{("Host Sam", "Visiting Sam")[other]}={value} (a warning only: nobody is refused)')
        if subtitle and subtitle_lines and would and slot == 1:
            w.log(slot, WOULD)
        if shown_line:
            w.log(slot, SHOWN_LINE)
        if refusal:
            w.log(slot, 'SETTINGS setting 1 refused by the feature')
        return ''

    def wait(w, slot, args):
        return 'AUTO in game'

    def read(w, slot, args):
        reads[slot] += 1
        if mutate and reads[slot] > 1:
            return difficulty_doc(slot, values[slot] + 1)
        return docs[slot]

    def pad(w, slot, args):
        """The native title/difficulty/first-run panels as the mod's real UI lines, one step per pad script."""
        if not newgame:
            return ''
        text = ' '.join(args)
        state = w.ui_states.get(slot)
        stage = ng_stage[slot]
        if stage == 'title' and 'tap DOWN' in text:
            w.ui_states[slot] = TITLE_NEWGAME
            ng_stage[slot] = 'row'
        elif stage == 'row' and 'tap ENTER' in text:
            w.ui_states[slot] = DIALOG_START_CANCEL
            ng_stage[slot] = 'start'
        elif stage == 'start' and 'tap LEFT' in text:
            w.ui_states[slot] = DIALOG_START_OK
        elif stage == 'start' and 'tap ENTER' in text and state == DIALOG_START_OK:
            w.ui_states[slot] = difficulty_line(ng_target[slot])
            ng_stage[slot] = 'difficulty'
        elif stage == 'difficulty' and 'tap ENTER' in text:
            w.ui_states[slot] = DIALOG_CONFIRM_CANCEL
            ng_stage[slot] = 'confirm'
        elif stage == 'confirm' and 'tap LEFT' in text:
            w.ui_states[slot] = DIALOG_CONFIRM_OK
        elif stage == 'confirm' and 'tap ENTER' in text and state == DIALOG_CONFIRM_OK:
            w.ui_states[slot] = TEXT_SIZE
            ng_stage[slot] = 'text_size'
        elif stage == 'text_size' and 'tap ENTER' in text:
            w.ui_states[slot] = SDR
            ng_stage[slot] = 'first_run'
        elif stage == 'first_run':
            if newgame_mutant == 'stuck':
                return ''
            if (newgame_mutant == 'lost_first_down' and state == SDR and not first_down_lost[slot]
                    and 'tap DOWN' in text):
                first_down_lost[slot] = True
                return ''                       # drawn but not yet taking input: the identical line stays up
            following = {SDR: SDR_CONFIRM, SDR_CONFIRM: BIRTHDAY_MONTH, BIRTHDAY_MONTH: BIRTHDAY_DAY,
                         BIRTHDAY_DAY: BIRTHDAY_CONFIRM, BIRTHDAY_CONFIRM: BIRTHDAY_CONTINUE,
                         BIRTHDAY_CONTINUE: CUTSCENE}
            if state not in following:
                return ''
            nxt = following[state]
            if newgame_mutant == 'wrong' and state == SDR:
                nxt = SDR_UNPINNED
            w.ui_states[slot] = nxt
            if nxt == CUTSCENE:
                ng_stage[slot] = 'world'
                if warn and values[0] != values[1]:
                    other = 1 - slot
                    w.log(slot, f'SETTINGS setting 1 differs in the group (here {values[slot]}): '
                                f'{("Host Sam", "Visiting Sam")[other]}={values[other]} '
                                '(a warning only: nobody is refused)')
        return ''

    def view(w, body, token):
        slot = 0 if str(token).endswith('0') else 1
        views_seen[slot] += 1
        poll = views_seen[slot]
        events = []
        if relay:
            ev = peer_event(slot, values[1 - slot])
            if out_of_phase:
                # Reproduces sequential-launch renewal phase offset: s0 and s1 are never fresh on the same poll.
                ev['age'] = 1 if (poll == 1 and slot == 0) or (poll == 2 and slot == 1) else 49
            if stale or stale_slot == slot:
                ev['age'] = 90
            events.append(ev)
        if subtitle and subtitle_lines and slot in subtitle_slots:
            if not subtitle_transient or poll == 1:
                sev = subtitle_event(slot)
                if bad_subtitle and slot == 0:
                    sev['age'] = 90
                events.append(sev)
                if playback and not playback_missing and sev.get('stamp') not in playback_shown[slot]:
                    playback_shown[slot].add(sev.get('stamp'))
                    # A line the other player emitted is replayed through this copy's own request. The mutants:
                    # a foreign text (never the peer's line) and a repeat (the same line twice).
                    text = ('synthesized text' if playback_foreign else sev['text'])
                    w.log(slot, f'SUBRELAY {sev["name"]} shown: {text}')
                    if playback_repeat:
                        w.log(slot, f'SUBRELAY {sev["name"]} shown: {text}')
                    if not playback_kept:   # the sender's remove reaches this copy: the relayed line is taken down
                        w.log(slot, f'SUBRELAY {sev["name"]} removed a line')
        return {'events': events, 'on': True, 'orders': True, 'you': slot + 1}

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'^wait AUTO in game', wait)
    w.on_ds(r'^pad ', pad)
    w.reader('settingmatch_read.py', read)
    w.route('GET', r'/coop/events', view)
    return w


DIFFERENT_CHECKS = ['both_shown', 'world_ui_s0', 'world_ui_s1', 'difficulty_read_s0', 'difficulty_read_s1',
                    'difficulty_values_differ', 'warnings_both_ways', 'warning_s0_names_peer', 'warning_s1_names_peer',
                    'warning_s0_here_is_own', 'warning_s1_here_is_own', 'warning_s0_exact_suffix',
                    'warning_s1_exact_suffix', 'server_relay_s0', 'server_relay_s1', 'server_token_authenticated_s0',
                    'server_token_authenticated_s1', 'server_peer_not_own_s0', 'server_peer_not_own_s1',
                    'server_event_fresh_s0', 'server_event_fresh_s1', 'difficulty_unchanged_s0',
                    'difficulty_unchanged_s1', 'difficulty_source_unchanged_s0', 'difficulty_source_unchanged_s1',
                    'no_feature_refusal_s0', 'no_feature_refusal_s1', 'subrelay_on_s0', 'subrelay_on_s1',
                    'subrelay_apply_off_s0', 'subrelay_apply_off_s1', 'subtitle_no_replay_while_off',
                    'subtitle_relayed_to_server', 'subtitle_receiver_apply_off', 'subtitle_event_admitted_s0',
                    'subtitle_event_admitted_s1', 'alive']
SAME_CHECKS = ['both_shown', 'world_ui_s0', 'world_ui_s1', 'difficulty_values_same', 'no_difference_warning_s0',
               'no_difference_warning_s1', 'server_relay_s0', 'server_relay_s1', 'server_token_authenticated_s0',
               'server_token_authenticated_s1', 'server_peer_not_own_s0', 'server_peer_not_own_s1',
               'server_event_fresh_s0', 'server_event_fresh_s1', 'difficulty_unchanged_s0', 'difficulty_unchanged_s1',
               'subtitle_no_replay_while_off', 'alive']
PLAYBACK_CHECKS = ['both_shown', 'world_ui_s0', 'world_ui_s1', 'difficulty_values_differ',
                   'warnings_both_ways', 'subrelay_on_s0', 'subrelay_on_s1', 'subrelay_apply_on_s0', 'subrelay_apply_on_s1',
                   'subtitle_relayed_to_server', 'subtitle_played', 'subtitle_from_peer_s0', 'subtitle_from_peer_s1',
                   'subtitle_once_s0', 'subtitle_once_s1', 'subtitle_event_admitted_s0', 'subtitle_event_admitted_s1',
                   'subtitle_taken_down_s0', 'subtitle_taken_down_s1', 'alive']


class Scenario(unittest.TestCase):
    def verdict(self, world, checks, env=None, failing=None):
        report, code = run_smoke('settingmatch', world, env=env)
        if failing is None:
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            self.assertTrue(report['pass'])
            self.assertNotEqual(report.get('outcome'), 'skipped')
            for name in checks:
                self.assertIs(report.get(name), True, name)
        else:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
        return report

    def test_different_values_warn_both_ways_and_relay(self):
        report = self.verdict(setting_world((2, 4)), DIFFERENT_CHECKS)
        self.assertEqual(report['mode'], 'different')
        self.assertEqual(report['difficulty'], {0: 2, 1: 4})
        self.assertIn('Visiting Sam=4', report['setting_warnings']['s0']['line'])
        self.assertIn('Host Sam=2', report['setting_warnings']['s1']['line'])
        self.assertEqual(report['server_admission_s0']['event']['value'], 4)
        self.assertEqual(report['server_admission_s1']['event']['value'], 2)
        self.assertEqual(report['subtitle_evidence']['shown_lines'], 0)
        self.assertEqual(report['subtitle_evidence']['gap']['native_lines_not_replayed'], 2)

    def test_equal_values_are_the_same_control(self):
        report = self.verdict(setting_world((3, 3)), SAME_CHECKS)
        self.assertEqual(report['mode'], 'same')
        self.assertEqual(report['server']['s0']['event']['value'], 3)
        self.assertEqual(report['subtitle_evidence']['would_show_lines'], 1)   # log polling must not duplicate lines

    def test_newgame_route_drives_the_first_run_setup_to_the_opening_cutscene(self):
        """SETTINGMATCH_STAGE=newgame uses the same observed driver as titleflow after the native accept."""
        report = self.verdict(setting_world((2, 3), newgame=True), [], env={'SETTINGMATCH_STAGE': 'newgame'})
        for slot in (0, 1):
            self.assertEqual(report[f'stage_newgame_reached_state_s{slot}'], 'cutscene')
            self.assertIs(report[f'stage_newgame_world_s{slot}'], True)
            self.assertEqual([step['stage'] for step in report['staging']['first_run'][f's{slot}']],
                             ['brightness', 'brightness_confirm', 'birthday_month', 'birthday_day',
                              'birthday_confirm', 'birthday_decided'])
        self.assertEqual(report['difficulty'], {0: 2, 1: 3})

    def test_newgame_lost_first_down_on_the_drawn_page_is_resent(self):
        """The live case: the brightness page was up but the first DOWN over the native accept did not register.

        The fake game drops one DOWN on the exact real ``SDR`` line and then follows the real pages. The shared driver
        must re-send the same key and reach the opening cutscene on both copies.
        """
        report = self.verdict(setting_world((2, 3), newgame=True, newgame_mutant='lost_first_down'),
                              [], env={'SETTINGMATCH_STAGE': 'newgame'})
        for slot in (0, 1):
            self.assertEqual(report[f'stage_newgame_reached_state_s{slot}'], 'cutscene')
            steps = report['staging']['first_run'][f's{slot}']
            self.assertEqual([step['stage'] for step in steps],
                             ['brightness', 'brightness_confirm', 'birthday_month', 'birthday_day',
                              'birthday_confirm', 'birthday_decided'])
            self.assertEqual(steps[0]['attempts'], 2)

    def test_newgame_first_run_page_that_never_changes_is_a_documented_skip(self):
        report, code = run_smoke('settingmatch', setting_world((2, 3), newgame=True, newgame_mutant='stuck'),
                                 env={'SETTINGMATCH_STAGE': 'newgame'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertEqual(report['skipped']['kind'], 'stage_newgame_first_run_page_stuck')
        self.assertEqual(report['staging']['skip_kind'], 'stage_newgame_first_run_page_stuck')
        self.assertEqual([step['key'] for step in report['staging']['first_run']['s0']], ['DOWN'])
        self.assertEqual(report['staging']['first_run']['s0'][0]['attempts'],
                         smoke.titleflow_ui.FIRST_RUN_RESENDS + 1)

    def test_newgame_wrong_first_run_press_that_lands_off_the_pin_is_a_documented_skip(self):
        report, code = run_smoke('settingmatch', setting_world((2, 3), newgame=True, newgame_mutant='wrong'),
                                 env={'SETTINGMATCH_STAGE': 'newgame'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertEqual(report['skipped']['kind'], 'stage_newgame_first_run_page_unpinned')

    def test_out_of_phase_renewals_admit_both_slots_without_lowering_freshness(self):
        for mode, values, checks in (('same', (2, 2), SAME_CHECKS), ('different', (2, 4), DIFFERENT_CHECKS)):
            with self.subTest(mode=mode):
                report = self.verdict(setting_world(values, out_of_phase=True), checks)
                self.assertEqual(report['mode'], mode)
                self.assertEqual(report['server_admission_s0']['event']['age'], 1)
                self.assertEqual(report['server_admission_s1']['event']['age'], 1)

    def test_per_slot_different_saves_do_not_require_proximity_bodies(self):
        checks = [c for c in DIFFERENT_CHECKS if c != 'both_shown']
        report = self.verdict(setting_world((2, 4), shown=False), checks,
                              env={'SETTINGMATCH_SAVE': 'savepair --per-slot'})
        self.assertIs(report['both_shown'], False)
        self.assertEqual(report['mode'], 'different')

    def test_transient_subtitle_seen_during_relay_polling_is_preserved(self):
        report = self.verdict(setting_world((2, 2), subtitle_transient=True), SAME_CHECKS)
        self.assertIs(report['subtitle_relayed_to_server'], True)
        self.assertIs(report['subtitle_event_admitted_s0'], True)
        self.assertIs(report['subtitle_event_admitted_s1'], True)
        self.assertEqual(report['subtitle_evidence']['events'], 2)

    def test_one_way_subtitle_admits_emitting_direction_and_skips_silent_peer(self):
        report = self.verdict(setting_world((2, 2), subtitle_slots=(1,)), SAME_CHECKS)
        self.assertIs(report['subtitle_relayed_to_server'], True)
        self.assertIs(report['subtitle_event_admitted_s1'], True)
        self.assertNotIn('subtitle_event_admitted_s0', report)
        self.assertEqual(report['optional']['subtitle_event_admitted_s0']['result'], 'skipped')

    def test_early_removed_subtitle_records_apply_off_and_skips_server_capture(self):
        w = setting_world((2, 2), subtitle_slots=(), would=True)
        report, code = run_smoke('settingmatch', w, env={})
        self.assertEqual(code, 0, report.get('error'))
        self.assertIs(report['subtitle_no_replay_while_off'], True)
        self.assertIs(report['subtitle_receiver_apply_off'], True)
        self.assertNotIn('subtitle_relayed_to_server', report)
        self.assertEqual(report['optional']['subtitle_server_capture']['result'], 'skipped')
        self.assertEqual(report['subtitle_evidence']['would_show_lines'], 1)

    def test_an_unavailable_subtitle_hook_is_a_skip(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), subrelay=False), env={})
        self.assertEqual(code, 0, report.get('error'))
        self.assertIs(report.get('subrelay_on_s0'), None)
        self.assertEqual(report['optional']['subtitle_observe']['result'], 'skipped')
        self.assertIn('SUBRELAY unavailable', report['optional']['subtitle_observe']['reason'])

    def test_events_without_a_would_show_are_not_a_replay_claim(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), would=False), env={})
        self.assertEqual(code, 0, report.get('error'))
        self.assertIs(report.get('subtitle_no_replay_while_off'), True)
        self.assertIs(report.get('subtitle_relayed_to_server'), True)
        self.assertNotIn('subtitle_receiver_apply_off', report)
        self.assertEqual(report['optional']['subtitle_receiver_apply_off']['result'], 'skipped')

    def test_no_subtitle_activity_is_a_skip(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), subtitle_lines=False), env={})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'passed')
        self.assertEqual(report['optional']['subtitle_observe']['result'], 'skipped')

    def test_playback_replays_the_peers_line_once(self):
        report = self.verdict(setting_world((2, 4), playback=True, would=False), PLAYBACK_CHECKS,
                              env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(report['subtitle_evidence']['apply'], 'on')
        self.assertEqual(report['subtitle_evidence']['shown_lines'], 2)   # each copy replays the other's line
        self.assertEqual(report['subtitle_evidence']['foreign'], {'s0': [], 's1': []})

    def test_playback_mutant_foreign_text_is_not_the_peers_line(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), playback=True, playback_foreign=True, would=False),
                                 env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(code, 1, report.get('error'))
        self.assertIs(report.get('subtitle_from_peer_s0'), False)
        self.assertEqual(report['subtitle_evidence']['foreign']['s0'], ['synthesized text'])

    def test_playback_mutant_a_repeated_line_fails(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), playback=True, playback_repeat=True, would=False),
                                 env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(code, 1, report.get('error'))
        self.assertIs(report.get('subtitle_once_s0'), False)

    def test_playback_sends_the_senders_pad_and_takes_pictures(self):
        w = setting_world((2, 4), playback=True, would=False)
        report, code = run_smoke('settingmatch', w, env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertIn(('pad', 0, ('key C 3000',)), w.calls)
        self.assertEqual(set(report['subtitle_pictures']), {'shown', 'gone'})
        w = setting_world((2, 4), playback=True, would=False)
        report, code = run_smoke('settingmatch', w, env={'SETTINGMATCH_SUBTITLE': 'playback', 'SETTINGMATCH_SUBTITLE_PAD': ''})
        self.assertEqual(code, 0, report.get('error'))
        self.assertFalse(any(c[0] == 'pad' for c in w.calls))
        self.assertRaises(ValueError, smoke.settings, {'SETTINGMATCH_SUBTITLE_PAD': 'key C 3000; $(x)'})

    def test_playback_admits_a_line_its_sender_already_removed(self):
        # Live 2026-12-16: the sender's remove ended the show event before the last view; the admission seen while the
        # line was up counts (the last view alone failed subtitle_event_admitted_s1).
        report, code = run_smoke('settingmatch', setting_world((2, 4), playback=True, would=False, subtitle_transient=True),
                                 env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertIs(report.get('subtitle_event_admitted_s1'), True)
        self.assertTrue(report['subtitle_evidence']['admission']['s1']['ok'])

    def test_playback_mutant_a_line_never_taken_down_fails(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), playback=True, playback_kept=True, would=False),
                                 env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(code, 1, report.get('error'))
        self.assertIs(report.get('subtitle_taken_down_s1'), False)

    def test_playback_without_a_native_line_is_a_skip(self):
        report, code = run_smoke('settingmatch', setting_world((2, 4), playback=True, subtitle_lines=False),
                                 env={'SETTINGMATCH_SUBTITLE': 'playback'})
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'passed')
        self.assertEqual(report['optional']['subtitle_playback']['result'], 'skipped')
        self.assertNotIn('subtitle_played', report)

    def test_mutants_fail_the_named_check(self):
        cases = [
            ('no_peer_event', dict(relay=False), DIFFERENT_CHECKS, 'server_relay_s0', None),
            ('no_visible_bodies', dict(shown=False), SAME_CHECKS, 'both_shown', {'SETTINGMATCH_MODE': 'same'}),
            ('one_warning', dict(warn=False), DIFFERENT_CHECKS, 'warnings_both_ways', None),
            ('wrong_warning', dict(wrong_warning=True), DIFFERENT_CHECKS, 'warning_s0_names_peer', None),
            ('stale_event', dict(stale=True), DIFFERENT_CHECKS, 'server_relay_s0', None),
            ('one_slot_stale', dict(stale_slot=0), SAME_CHECKS, 'server_relay_s0', {'SETTINGMATCH_MODE': 'same'}),
            ('bad_subtitle_event', dict(bad_subtitle=True), DIFFERENT_CHECKS, 'subtitle_event_admitted_s0', None),
            ('difficulty_mutated', dict(mutate=True), DIFFERENT_CHECKS, 'difficulty_unchanged_s0', None),
            ('refusal_line', dict(refusal=True), DIFFERENT_CHECKS, 'no_feature_refusal_s0', None),
            ('shown_while_off', dict(shown_line=True), DIFFERENT_CHECKS, 'subtitle_no_replay_while_off', None),
            ('same_no_event', dict(relay=False), SAME_CHECKS, 'server_relay_s0', {'SETTINGMATCH_MODE': 'same'}),
        ]
        for name, kwargs, checks, failing, env in cases:
            with self.subTest(name=name):
                values = (3, 3) if env else (2, 4)
                self.verdict(setting_world(values, **kwargs), checks, env=env, failing=failing)

    def test_premise_skips_are_recorded_and_not_verified(self):
        for env, values, kind in (({'SETTINGMATCH_MODE': 'different'}, (3, 3), 'native_difficulty_not_different'),
                                  ({'SETTINGMATCH_MODE': 'same'}, (2, 4), 'native_difficulty_not_same'),
                                  ({'SETTINGMATCH_DIFFICULTY_S0': '4'}, (2, 4), 'native_difficulty_unexpected')):
            with self.subTest(kind=kind):
                report, code = run_smoke('settingmatch', setting_world(values), env=env)
                self.assertEqual(code, 0, report.get('error'))
                self.assertEqual(report['outcome'], 'skipped')
                self.assertFalse(report['live_verified'])
                self.assertEqual(report['skipped']['kind'], kind)
                self.assertEqual(report['optional']['acceptance_premise']['result'], 'skipped')

    def test_a_failed_ending_is_reported_by_the_standard_cleanup(self):
        w = setting_world((2, 4)); w.ending_ok = False
        report, code = run_smoke('settingmatch', w)
        self.assertEqual(code, 1)
        self.assertIs(report.get('saves_unchanged'), False)


class Registration(unittest.TestCase):
    def test_dskit_registers_it(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('[settingmatch]="settingmatch_smoke.py sm"', text)
        self.assertIn(' settingmatch ', text)
        self.assertEqual(feature_smoke.FEATURES['settingmatch'][0], 'setting_match')
        self.assertIn('settingmatch', feature_smoke.GROUP_BATCH)
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke settingmatch', areas)
        self.assertIn('mod/settingsmatch.*', areas)
        self.assertIn('mod/subrelay.*', areas)
        backlog = json.loads((KIT / 'backlog.json').read_text())
        self.assertEqual(backlog['features']['setting-match']['smokes'], ['settingmatch'])
        self.assertEqual(backlog['features']['subtitle-relay']['smokes'], ['settingmatch'])
        docs = (KIT.parent / 'docs' / 'group-smokes.md').read_text()
        self.assertIn('settingmatch', docs)
        self.assertIn('settingmatch_read.py', docs)
        self.assertIn('`settingmatch`', (KIT.parent / 'README.md').read_text())


if __name__ == '__main__':
    unittest.main()
