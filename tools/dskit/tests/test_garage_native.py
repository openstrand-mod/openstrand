"""Game-free checks of the cold native-garage store/retrieve acceptance recipe: its dry plan, the exact-row and
dialog guards, the before/after receipt gate (residual/unknown states are never a pass), the live driver with a
scripted UI, and the static rule that the recipe only reads, never calls the garage store export and never writes."""
import copy
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import garage_accept as ga  # noqa: E402
import garage_native as gn  # noqa: E402

MODULE = KIT / 'garage_native.py'


def run(*args, extra=None):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'LAB_', 'DS_', 'GARAGE_NATIVE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra or {})
    return subprocess.run([sys.executable, '-B', str(MODULE), *args], env=env, capture_output=True, text=True,
                          timeout=30)


class Plan(unittest.TestCase):
    def test_dry_needs_no_session_windows_or_game_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = subprocess.run([sys.executable, '-B', str(MODULE), '--dry'], cwd=folder,
                                 env={k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_'))},
                                 capture_output=True, text=True, timeout=30)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertEqual(list(Path(folder).iterdir()), [])
            plan = json.loads(out.stdout)
            self.assertTrue(plan['ok'], plan.get('pins_error'))
            self.assertEqual(plan['format'], 'garage-native-1')
            self.assertEqual((plan['baseline'], plan['copies'], plan['cold']), ('ep3-28h', 1, True))
            self.assertEqual(plan['stages'], ['store', 'retrieve'])
            self.assertTrue(all(plan['self_check']['checks'].values()))

    def test_the_plan_names_the_known_setup_and_the_receipt_tool(self):
        plan = json.loads(run('--dry').stdout)
        truck = plan['setup']['garage_truck']
        self.assertEqual(truck['vtable_rva'], '0x3e26790')
        self.assertEqual(truck['actor_id'], '0x2000b')
        self.assertIn('does not drive', truck['role'])
        self.assertEqual(plan['setup']['terminal']['stance'], [1052.25, 410.97, 143.63, 291.1])
        self.assertEqual(plan['setup']['terminal']['name'], 'Lake Knot City Distribution Center')
        self.assertEqual(plan['setup']['garage_row']['label'], 'Garage')
        self.assertEqual(plan['setup']['garage_row']['focus_prefix'], 'itm_delivery_first_menu')
        self.assertEqual(plan['setup']['vehicle_menu']['menu'], 'Vehicle')
        self.assertEqual(plan['setup']['vehicle_menu']['sub_page'], 0x11)
        self.assertEqual(plan['receipts']['tool'], 'garage_accept.py')
        self.assertIn('0x2d6eea0', ' '.join(plan['guards']))
        self.assertIn('post-state', plan['receipts']['residual'])
        self.assertTrue(any('Garage text node' in step for step in plan['steps']))
        self.assertTrue(any('lift -> declared storing' in step for step in plan['steps']))
        self.assertEqual(plan['native'], dict(store_export='0x2d6eea0', store_export_called=False,
                                             menu='Vehicle', sub_page=0x11))

    def test_labels_are_unpinned_by_default_and_can_be_supplied_exactly(self):
        plan = json.loads(run('--dry').stdout)
        self.assertEqual(plan['actions']['store'], dict(label=None, confirm=None))
        self.assertEqual(plan['actions']['retrieve'], dict(label=None, confirm=None))
        pinned = json.loads(run('--dry', extra=dict(GARAGE_NATIVE_STORE_LABEL='Store',
                                                    GARAGE_NATIVE_STORE_CONFIRM='pnl_garage_store',
                                                    GARAGE_NATIVE_RETRIEVE_LABEL='Retrieve',
                                                    GARAGE_NATIVE_RETRIEVE_CONFIRM='pnl_garage_retrieve')).stdout)
        self.assertEqual(pinned['actions']['store'], dict(label='Store', confirm='pnl_garage_store'))
        self.assertEqual(pinned['actions']['retrieve'], dict(label='Retrieve', confirm='pnl_garage_retrieve'))
        self.assertTrue(pinned['actions']['labels_pinned']['store'] and pinned['actions']['labels_pinned']['retrieve'])

    def test_a_label_with_a_pipe_or_too_long_is_refused(self):
        for value in ('Store|Retrieve', 'x' * 65, ' bad', ''):
            with self.subTest(value=value):
                out = run('--dry', extra=dict(GARAGE_NATIVE_STORE_LABEL=value))
                if value == '':
                    self.assertEqual(out.returncode, 0, out.stderr)
                else:
                    self.assertEqual(out.returncode, 1)
                    self.assertIn('GARAGE_NATIVE_STORE_LABEL', out.stderr)

    def test_help_and_bad_arguments(self):
        self.assertEqual(run('--help').returncode, 0)
        self.assertIn('--dry', run('--help').stdout)
        for args in (['run'], ['--dry', '--exe'], ['--exe', 'x'], ['unknown']):
            self.assertEqual(run(*args).returncode, 2, args)


class Parsers(unittest.TestCase):
    def test_ui_fields_page_menu_focus_dialog_and_text(self):
        fields = gn.ui_fields(gn.VEHICLE_UI)
        self.assertEqual((fields['page'], fields['menu'], fields['focus'], fields['focus_id'], fields['dialog']),
                         ('0:ui_device_menu_view', 'Vehicle', 'lst_item_vehicle#0', 'lst_item_vehicle', 'none'))
        self.assertIn('Your vehicles.|Truck|Retrieve', fields['text'])
        dialog = gn.ui_fields(gn.RETRIEVE_DIALOG)
        self.assertEqual((dialog['dialog'], dialog['focus_id']), ('pnl_garage_retrieve', 'pnl_garage_retrieve_ok'))
        self.assertIn('Retrieve this vehicle?', dialog['dialog_text'])

    def test_exact_node_never_matches_a_substring(self):
        self.assertTrue(gn.exact_node('Take a vehicle out of the garage.|Garage|Garage', 'Garage'))
        self.assertTrue(gn.exact_node('Garage', 'garage'))
        self.assertFalse(gn.exact_node('Drive a vehicle out of the garage.|Recycle', 'Garage'))
        self.assertFalse(gn.exact_node('', 'Garage'))
        self.assertEqual(gn.text_nodes('<TS> One | Two |'), ['One', 'Two'])
        self.assertEqual(gn.plain('<TS> One | Two'), 'one two')

    def test_row_is_requires_the_exact_node_and_the_menu_prefix(self):
        fields = gn.ui_fields(gn.GARAGE_UI)
        self.assertTrue(gn.row_is(fields, 'Garage', 'itm_delivery_first_menu'))
        self.assertFalse(gn.row_is(fields, 'Garage', 'itm_delivery_second_menu'))
        decoy = gn.ui_fields('UI state: menu menu=Delivery focus=itm_delivery_first_menu#3 '
                             'text="Drive a vehicle out of the garage.|Recycle" dialog=none')
        self.assertFalse(gn.row_is(decoy, 'Garage', 'itm_delivery_first_menu'))
        self.assertFalse(gn.row_is(dict(fields, focus='none'), 'Garage'))

    def test_dialog_is_exact_name_focus_or_text_node(self):
        fields = gn.ui_fields(gn.RETRIEVE_DIALOG)
        self.assertTrue(gn.dialog_is(fields, 'pnl_garage_retrieve'))
        self.assertTrue(gn.dialog_is(fields, 'pnl_garage_retrieve_ok#0'))
        self.assertTrue(gn.dialog_is(fields, 'Retrieve this vehicle?'))
        self.assertFalse(gn.dialog_is(fields, 'pnl_other'))
        self.assertFalse(gn.dialog_is(fields, 'Retrieve'))

    def test_vehicle_identity_requires_the_device_page_and_the_vehicle_sub_page(self):
        identity = gn.vehicle_identity(gn.VEHICLE_UI)
        self.assertEqual((identity['menu'], identity['page']), ('Vehicle', '0:ui_device_menu_view'))
        self.assertIsNone(gn.vehicle_identity('UI state: gameplay flags=- page=none world=1 menu=- focus=none '
                                               'dialog=none'))
        self.assertIsNone(gn.vehicle_identity('UI state: menu flags=TerminalOperation page=none menu=Vehicle '
                                               'focus=lst_item#0 text="Truck" dialog=none'))


class GarageMenu(unittest.TestCase):
    def test_selects_the_exact_garage_row_then_the_vehicle_page(self):
        flow = gn.GarageMenuFlow()
        self.assertEqual(flow.step(gn.TERMINAL_UI)['action'], 'down')
        entered = flow.step(gn.GARAGE_UI)
        self.assertEqual((entered['action'], flow.phase), ('enter', 'vehicle_wait'))
        vehicle = flow.step(gn.VEHICLE_UI)
        self.assertEqual((vehicle['action'], flow.phase), ('vehicle', 'vehicle'))
        self.assertTrue(flow.evidence()['rows'])

    def test_the_garage_row_is_not_entered_twice_on_a_stale_line(self):
        flow = gn.GarageMenuFlow()
        flow.step(gn.TERMINAL_UI)
        self.assertEqual(flow.step(gn.GARAGE_UI)['action'], 'enter')
        self.assertEqual(flow.step(gn.GARAGE_UI)['action'], 'wait')
        self.assertTrue(flow.entered)

    def test_a_description_that_mentions_garage_is_not_selected(self):
        flow = gn.GarageMenuFlow()
        flow.step(gn.TERMINAL_UI)
        decoy = ('UI state: menu flags=TerminalOperation page=0:ui_device_menu_view menu=Delivery '
                 'focus=itm_delivery_first_menu#3 text="Drive a vehicle out of the garage.|Recycle|Recycle" '
                 'dialog=none')
        self.assertEqual(flow.step(decoy)['action'], 'down')

    def test_missing_garage_row_stops_after_the_bound(self):
        flow = gn.GarageMenuFlow(max_scrolls=3)
        flow.step(gn.TERMINAL_UI)
        other = ('UI state: menu flags=TerminalOperation page=0:ui_device_menu_view menu=Delivery '
                 'focus=itm_delivery_first_menu#0 text="Take on Orders" dialog=none')
        self.assertEqual(flow.step(other)['action'], 'down')
        self.assertEqual(flow.step(other)['action'], 'down')
        with self.assertRaises(gn.NativeStop) as caught:
            flow.step(other)
        self.assertEqual(caught.exception.kind, 'garage_row_not_found')

    def test_a_closed_terminal_stops_at_the_bound(self):
        flow = gn.GarageMenuFlow()
        with self.assertRaises(gn.NativeStop) as caught:
            for _ in range(gn.MAX_WAITS + 1):
                flow.step('UI state: gameplay flags=- page=none world=1 menu=- focus=none dialog=none')
        self.assertEqual(caught.exception.kind, 'ui_state_not_reached')


class VehicleAction(unittest.TestCase):
    def test_without_a_pinned_label_it_only_discovers_and_skips(self):
        flow = gn.VehicleActionFlow(max_scrolls=2)
        self.assertEqual(flow.step(gn.VEHICLE_UI)['action'], 'down')
        self.assertEqual(flow.step(gn.VEHICLE_UI)['action'], 'down')
        with self.assertRaises(gn.NativeSkip) as caught:
            flow.step(gn.VEHICLE_UI)
        self.assertEqual(caught.exception.kind, 'labels_unpinned')
        self.assertIsNone(flow.selected_label)
        self.assertTrue(flow.evidence()['rows'])

    def test_an_exact_label_is_selected_and_a_substring_is_not(self):
        exact = gn.VehicleActionFlow('Retrieve', max_scrolls=2)
        self.assertEqual(exact.step(gn.VEHICLE_UI)['action'], 'enter')
        self.assertEqual(exact.selected_label, 'Retrieve')
        substring = gn.VehicleActionFlow('Retrieve this vehicle', max_scrolls=2)
        self.assertEqual(substring.step(gn.VEHICLE_UI)['action'], 'down')

    def test_a_dialog_is_confirmed_only_when_it_matches_exactly(self):
        flow = gn.VehicleActionFlow('Retrieve', 'pnl_garage_retrieve', max_scrolls=2)
        flow.step(gn.VEHICLE_UI)
        self.assertEqual(flow.step(gn.RETRIEVE_DIALOG)['action'], 'enter')
        self.assertEqual(flow.step(gn.RETRIEVE_DIALOG)['action'], 'wait')   # stale confirm line: never enter twice
        self.assertEqual(flow.step(gn.VEHICLE_UI)['action'], 'done')
        unknown = gn.VehicleActionFlow('Retrieve', 'pnl_other_dialog', max_scrolls=2)
        unknown.step(gn.VEHICLE_UI)
        self.assertEqual(unknown.step(gn.RETRIEVE_DIALOG)['action'], 'escape')
        self.assertEqual(unknown.evidence()['aborted'], 'unknown_dialog')
        unpinned = gn.VehicleActionFlow('Retrieve', None, max_scrolls=2)
        unpinned.step(gn.VEHICLE_UI)
        self.assertEqual(unpinned.step(gn.RETRIEVE_DIALOG)['action'], 'escape')

    def test_leaving_the_vehicle_page_without_a_selection_is_an_abort(self):
        flow = gn.VehicleActionFlow('Retrieve', max_scrolls=2)
        self.assertEqual(flow.step('UI state: menu flags=TerminalOperation menu=Delivery focus=x dialog=none')['action'],
                         'escape')
        self.assertEqual(flow.evidence()['aborted'], 'left_vehicle_menu')


class Receipts(unittest.TestCase):
    def setUp(self):
        self.fixtures = gn.receipt_fixtures()
        self.lift, self.stored = self.fixtures['lift'], self.fixtures['stored']

    def test_store_and_retrieve_pass_with_the_same_exact_vehicle(self):
        stored = gn.receipt_verdict(self.lift, self.stored, 'store')
        retrieved = gn.receipt_verdict(self.stored, self.lift, 'retrieve')
        self.assertEqual((stored['status'], stored['comparison'], stored['identity']), ('pass', 'same', 'guid'))
        self.assertEqual((retrieved['status'], retrieved['comparison'], retrieved['identity']),
                         ('pass', 'same', 'guid'))

    def test_residual_state_is_always_a_skip_never_a_pass(self):
        store = gn.receipt_verdict(self.stored, self.stored, 'store')
        retrieve = gn.receipt_verdict(self.lift, self.lift, 'retrieve')
        self.assertEqual(store['status'], 'skip')
        self.assertTrue(store['residual'])
        self.assertEqual(retrieve['status'], 'skip')
        self.assertTrue(retrieve['residual'])
        self.assertNotEqual(gn.stage_verdict('store', store, dict(status='pass'))['status'], 'pass')

    def test_a_different_vehicle_fails_and_unknown_never_passes(self):
        other = copy.deepcopy(self.stored)
        other['garage']['storing']['guid'] = [7] * 16
        self.assertEqual(gn.receipt_verdict(self.lift, other, 'store')['status'], 'fail')
        unknown = copy.deepcopy(self.stored)
        unknown['garage']['managerKnown'] = False
        self.assertEqual(gn.receipt_verdict(self.lift, unknown, 'store')['status'], 'unknown')
        missing = copy.deepcopy(self.lift)
        missing['garage']['lift'] = ga.blank_vehicle('lift')
        self.assertEqual(gn.receipt_verdict(missing, self.stored, 'store')['status'], 'skip')

    def test_a_different_vehicle_class_on_the_lift_or_storing_is_a_skip(self):
        bike = copy.deepcopy(self.lift)
        bike['garage']['lift'].update(kind='bike', kindValue=1, vtableRva=0x3e26070)
        self.assertEqual(gn.receipt_verdict(bike, self.stored, 'store')['status'], 'skip')
        stored_bike = copy.deepcopy(self.stored)
        stored_bike['garage']['storing'].update(kind='bike', kindValue=1, vtableRva=0x3e26070)
        self.assertEqual(gn.receipt_verdict(stored_bike, self.lift, 'retrieve')['status'], 'skip')

    def test_an_empty_census_is_unknown_not_a_pass(self):
        missing = copy.deepcopy(self.lift)
        missing['census']['actors'] = []
        self.assertEqual(gn.receipt_verdict(missing, self.stored, 'store')['status'], 'unknown')
        self.assertEqual(gn.receipt_verdict(self.lift, missing, 'store')['status'], 'unknown')

    def test_the_census_must_name_the_vehicle_in_both_captures(self):
        moved = copy.deepcopy(self.stored)
        for row in moved['census']['actors']:
            row['actorId'] = row.get('actorId', 0) + 1
        self.assertEqual(gn.receipt_verdict(self.lift, moved, 'store')['status'], 'unknown')

    def test_actor_id_identity_is_scoped_to_one_process_creation(self):
        lift = copy.deepcopy(self.lift)
        stored = copy.deepcopy(self.stored)
        lift['garage']['lift']['guid'] = [0] * 16
        stored['garage']['storing']['guid'] = [0] * 16
        self.assertEqual(gn.receipt_verdict(lift, stored, 'store')['status'], 'pass')
        stored['process'] = dict(pid=4243, created=20261212)
        self.assertEqual(gn.receipt_verdict(lift, stored, 'store')['status'], 'unknown')

    def test_the_comparison_is_garage_accepts(self):
        with mock.patch.object(ga, 'compare_snapshots', wraps=ga.compare_snapshots) as compare:
            gn.receipt_verdict(self.lift, self.stored, 'store')
            compare.assert_called_once()
            self.assertEqual(compare.call_args.kwargs.get('expect'), 'stored')

    def test_a_stage_passes_only_with_the_menu_and_the_receipt(self):
        receipt = gn.receipt_verdict(self.lift, self.stored, 'store')
        self.assertEqual(gn.stage_verdict('store', receipt, dict(status='pass'))['status'], 'pass')
        self.assertEqual(gn.stage_verdict('store', receipt, dict(status='skip', kind='labels_unpinned'))['status'],
                         'skip')
        self.assertNotEqual(gn.stage_verdict('store', dict(status='unknown'), dict(status='pass'))['status'], 'pass')


class ScriptedLive:
    """The ui/wait_ui/pad_done/ds calls the live driver makes, one scripted UI line per pad script."""

    def __init__(self, lines, mode='cold'):
        self.lines, self.at, self.mode = list(lines), 0, mode
        self.pads, self.ds_calls = [], []

    def ui(self, slot):
        return self.lines[min(self.at, len(self.lines) - 1)]

    def wait_ui(self, slot, predicate, timeout, step=.25):
        while self.at < len(self.lines):
            if predicate(self.lines[self.at]):
                return self.lines[self.at]
            self.at += 1
        return None

    def pad_done(self, slot, lines, timeout=60):
        self.pads.append(list(lines))
        self.at += 1
        return 'PAD script finished'

    def ds(self, slot, *args, timeout=600):
        self.ds_calls.append((slot, args))
        return ''


GAMEPLAY = 'UI state: gameplay flags=- page=none world=1 menu=- focus=none dialog=none'
STORE_UI = ('UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=0 layers=1/0 '
            'world=1 item=unknown menu=Vehicle focus=lst_item_vehicle#0 '
            'text="Your vehicles.|Truck|Store" dialog=none')
STORE_STAGE_LINES = [gn.TERMINAL_UI, gn.TERMINAL_UI, gn.GARAGE_UI, STORE_UI, GAMEPLAY]
RETRIEVE_STAGE_LINES = [gn.TERMINAL_UI, gn.TERMINAL_UI, gn.GARAGE_UI, gn.VEHICLE_UI, gn.RETRIEVE_DIALOG,
                        gn.VEHICLE_UI, GAMEPLAY]


class Captures:
    def __init__(self, before, after):
        self.before, self.after, self.calls = before, after, 0

    def __call__(self, slot):
        self.calls += 1
        return self.before if self.calls == 1 else self.after


class LiveDriver(unittest.TestCase):
    def setUp(self):
        self.fixtures = gn.receipt_fixtures()
        self.settings = gn.recipe_settings({})
        self.settings.update(store_label='Store', store_confirm=None,
                             retrieve_label='Retrieve', retrieve_confirm='pnl_garage_retrieve')

    def test_a_pinned_store_runs_the_exact_menu_and_both_receipts(self):
        live = ScriptedLive(STORE_STAGE_LINES)
        result = gn.run_stage(live, 0, 'store', Captures(self.fixtures['lift'], self.fixtures['stored']),
                              self.settings)
        self.assertEqual(result['status'], 'pass', result)
        self.assertEqual(result['flow']['identity']['menu'], 'Vehicle')
        self.assertEqual(result['flow']['selected_label'], 'Store')
        self.assertTrue(any('key F 2000' in ' '.join(pad) for pad in live.pads))
        self.assertIn('puppet.ride', ' '.join(map(str, live.ds_calls[0][1])))

    def test_a_retrieve_uses_the_exact_confirm_dialog(self):
        live = ScriptedLive(RETRIEVE_STAGE_LINES)
        result = gn.retrieve(live, 0, Captures(self.fixtures['stored'], self.fixtures['lift']), self.settings)
        self.assertEqual(result['status'], 'pass', result)
        self.assertEqual(result['flow']['selected_label'], 'Retrieve')
        self.assertEqual(result['receipt']['expect'], 'retrieved')

    def test_unpinned_labels_skip_read_only_without_entering_a_vehicle_row(self):
        settings = gn.recipe_settings({})
        settings['max_vehicle_scrolls'] = 1
        live = ScriptedLive([gn.TERMINAL_UI, gn.TERMINAL_UI, gn.GARAGE_UI, gn.VEHICLE_UI, gn.VEHICLE_UI])
        result = gn.run_stage(live, 0, 'store', Captures(self.fixtures['lift'], self.fixtures['stored']), settings)
        self.assertEqual(result['status'], 'skip')
        self.assertEqual(result['kind'], 'labels_unpinned')
        self.assertIsNone(result['flow']['selected_label'])
        enters = [i for i, pad in enumerate(live.pads) if 'tap ENTER' in pad]
        self.assertEqual(len(enters), 1)   # only the exact Garage row
        self.assertTrue(live.pads[enters[0] - 1][0].startswith('tap DOWN'))

    def test_residual_state_is_skipped_after_a_real_menu_action(self):
        live = ScriptedLive(STORE_STAGE_LINES)
        result = gn.run_stage(live, 0, 'store', Captures(self.fixtures['stored'], self.fixtures['stored']),
                              self.settings)
        self.assertEqual(result['status'], 'skip', result)
        self.assertEqual(result['receipt']['kind'], 'receipt_precondition')
        self.assertTrue(result['receipt']['residual'])

    def test_a_warm_session_or_another_cold_setting_is_refused(self):
        warm = ScriptedLive(STORE_STAGE_LINES, mode='warm')
        with self.assertRaises(gn.Refused):
            gn.run_stage(warm, 0, 'store', Captures(self.fixtures['lift'], self.fixtures['stored']), self.settings)
        self.assertEqual(warm.pads, [])
        settings = gn.recipe_settings({})
        settings['cold'] = False
        with self.assertRaises(gn.Refused):
            gn.run_stage(ScriptedLive(STORE_STAGE_LINES), 0, 'store', lambda slot: self.fixtures['lift'], settings)

    def test_a_terminal_that_never_opens_stops(self):
        live = ScriptedLive(['UI state: loading flags=Loading page=none menu=- focus=none dialog=none'])
        with self.assertRaises(gn.NativeStop) as caught:
            gn.run_stage(live, 0, 'store', lambda slot: self.fixtures['lift'], self.settings)
        self.assertEqual(caught.exception.kind, 'terminal_not_open')


class Safety(unittest.TestCase):
    def test_the_recipe_only_reads_and_never_calls_the_store_export(self):
        source = MODULE.read_text()
        for forbidden in ('WriteProcessMemory', 'CreateRemoteThread', 'CreateThread', 'VirtualProtectEx',
                          'ctypes.windll', 'memwrite', 'puppet.mem', 'SetGarageVehicle', 'setGarage'):
            self.assertNotIn(forbidden, source)
        # The export is named as evidence and kept in a constant; no call site and no address-to-function plumbing.
        self.assertIn('0x2d6eea0', source)
        self.assertNotIn('0x2d6eea0(', source)
        self.assertNotIn('garage_store_export(', source)
        self.assertNotIn('GARAGE_STORE_EXPORT(', source)
        self.assertIn('import garage_accept as ga', source)

    def test_the_dry_plan_runs_no_game_tool(self):
        source = MODULE.read_text()
        for forbidden in ('import subprocess', 'subprocess.run', 'savebase.py', 'launch_instance', 'ds.py '):
            self.assertNotIn(forbidden, source)

    def test_existing_garage_accept_routes_are_unchanged(self):
        # The recipe reuses garage_accept; it must not grow a second acceptance path in that module.
        self.assertFalse(hasattr(ga, 'native'))
        self.assertTrue(ga.self_check()[0])


if __name__ == '__main__':
    unittest.main()
