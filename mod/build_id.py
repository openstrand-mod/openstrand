"""Verify the complete production adapter + core source identity (not compiler flags)."""
from pathlib import Path
import hashlib
import sys
root = Path(__file__).resolve().parent
names = ['bossstate.h', 'bossstate.cpp', 'vehiclebody.h', 'vehiclebody.cpp', 'quickchat.h', 'quickchat.cpp', 'colours.h', 'colours.cpp', '../world/colours.h', 'board.h', 'board.cpp', '../world/board.h', 'structure_social.h', 'structure_social.cpp', 'livebuild.h', 'livebuild.cpp', '../common/diag_log.h', 'bugmark.h', '../core/core.h', '../core/core.cpp', '../core/build_id.h', 'controls.h', 'controls.cpp', 'voidout.h', 'voidout.cpp', 'guard_win.h', 'enemies.h', 'enemies.cpp', 'enemy_poses.h', 'enemy_poses.cpp', 'mule_goal.h', 'mule_goal.cpp', 'spawners.h', 'spawners.cpp', 'orders.h', 'orders.cpp', 'ordernames.h', 'ordernames.cpp', 'story.h', 'story.cpp', '../launcher/saves.h', '../launcher/saves.cpp', 'orderload.h', 'orderload.cpp', 'environment.h', 'environment.cpp', 'join.h', 'join.cpp', 'game_thread.h', 'game_thread.cpp', 'puppet.h', 'puppet.cpp', 'double.h', 'double.cpp', 'pad.h', 'pad.cpp', 'ui.h', 'ui.cpp', 'cargo.h', 'cargo.cpp', 'carry_visual.h', 'carry_visual.cpp', 'marker.h', 'marker.cpp', 'help.h', 'help.cpp', 'dialog.h', 'dialog.cpp', 'debugmenu.h', 'debugmenu.cpp', 'commands.h', 'commands.cpp', 'serverinfo.h', 'serverinfo.cpp', 'playerstats.h', 'playerstats.cpp', 'chat.h', 'chat.cpp', 'notice.h', 'notice.cpp', 'strand_notices.h', 'strand_notices.cpp', '../world/json.h', '../common/json.h', '../common/hash.h', '../common/random.h', '../common/http.h', '../common/http_client.h', '../common/fileio.h', '../common/utf8.h', '../common/win_include.h', '../core/api.h', 'online.h', 'online.cpp', 'vitals.h', 'vitals.cpp', 'structures.h', 'structures.cpp', 'vehicle.h', 'vehicle.cpp', 'discovery_options.h', 'discovery.h', 'discovery.cpp', 'discovery_signatures.h', 'timing.h', 'mod.h', 'mod.cpp', 'config.h', 'config.cpp', 'providers.h', 'providers.cpp', 'pose.h', 'pose.cpp', 'signature.h', 'signals.h', 'signals.cpp', '../core/relay.h', '../core/broadcast.h', '../core/broadcast_client.h', '../core/broadcast_client.cpp', 'others.h', 'others.cpp','death_pose.h','death_pose.cpp','photo_mode.h','photo_mode.cpp', 'crowd.h', 'crowd.cpp', 'fights.h', 'fights.cpp','storyboss.h','storyboss.cpp', 'route.h', 'route.cpp', 'testmode.h', 'testmode.cpp', 'grouppings.h', 'grouppings.cpp', 'ziplines.h', 'ziplines.cpp', 'zipline_levels.h', 'zipline_levels.cpp', 'groupsignals.h', 'groupsignals.cpp', 'carryplayer.h', 'carryplayer.cpp', 'rescue.h', 'rescue.cpp', 'travel.h', 'travel.cpp','spectate.h','spectate.cpp', 'groupvoidouts.h', 'groupvoidouts.cpp', 'groupevents.h', 'groupevents.cpp', '../world/voidouts.h', 'groupmules.h', 'groupmules.cpp', 'groupscan.h', 'groupscan.cpp', 'together.h', 'together.cpp', 'roster.h', 'roster.cpp']
names += ['storycases.h', 'storycases.cpp', '../world/storycases.h']
names += ['storyfinish.h', 'storyfinish.cpp', '../world/storyfinish_format.h', '../world/storysave_format.h']
names += ['cutscenevote.h', 'cutscenevote.cpp', '../world/cutscenevote.h']
h = hashlib.sha256()
names += ['bossapi.h', 'bossapi.cpp', 'roomexit.h', 'roomexit.cpp', 'arenaplan.h', 'arenaplan.cpp', 'arenakinds.h', 'arenakinds.cpp', 'arenaload.h', 'arenaload.cpp', 'humanload.h', 'humanload.cpp', 'bosstrap.h', 'bosstrap.cpp', 'multiboss.h', 'multiboss.cpp', 'bodypool.h', 'bodypool.cpp', 'btareas.h', 'btareas.cpp']
names += ['gestures.h', 'gestures.cpp', 'fast_timers.h']
names += ['jobs.h', 'jobs.cpp', 'hostile.h', 'hostile.cpp', 'jobaction.h', 'jobaction.cpp', 'jobrunner.h', 'jobrunner.cpp', 'jobclient.h', 'jobclient.cpp', 'jobeditor.h', 'jobeditor.cpp']
names += ['muleat.h', 'muleat.cpp', 'weaponslots.h', 'weaponslots.cpp', 'mulepool.h', 'mulepool.cpp', 'whaleclamp.h', 'whaleclamp.cpp', 'moverclamp.h', 'moverclamp.cpp']
names += ['storyjobs.inc', 'jobboard.h', 'jobboard.cpp']
names += ['unitcensus.h', 'unitcensus.cpp']
names += ['census.h', 'tickcensus.h', 'entityreg.h']
names += ['spawnkinds.h', 'spawnreg.h', 'spawnreg.cpp']
names += ['spawners_internal.h', 'spawners_mule.cpp', 'spawners_human.cpp', 'spawners_higgs.cpp', 'spawners_native.cpp', 'spawners_lab.cpp']
names += ['writewatch.h', 'writewatch.cpp']
names += ['mstate.h', 'mstate.cpp', 'mstate_glue.inc']
names += ['labreads.h', 'labreads.cpp', 'labreads_glue.inc']
names += ['patrolpath.h', 'patrolpath.cpp']
# Enemy animation samples between the games of a trap (ACT payload).
names += ['enemyanim.h', 'enemyanim.cpp', 'animmsg.h', 'animmsg.cpp']
# The world's MULEs under the authority scheme: their keys ride in the same STEER and ACT payloads.
names += ['worldmules.h', 'worldmules.cpp']
names += ['enemyhit.h', 'enemyhit.cpp', 'enemypose.h', 'enemypose.cpp', 'posehook.h', 'posehook.cpp']
names += ['bt_identity.h', 'bt_identity.cpp', 'bt_authority.h', 'bt_authority.cpp', 'bt_snapshot.h', 'bt_snapshot.cpp']
# A MULE that notices a Sam: the notice, the sight rule and the keep-alive (the Say's engaged byte rides on the wire).
names += ['muleengage.h', 'muleengage.cpp']
# The game's own damage record on the wire (ACT hits section).
names += ['mulehit.h', 'mulehit.cpp']
# The resident feature-module loader (docs/design/hot-reload.md). The reloadable module (modfeat.cpp) is not part of
# the wire identity: it is lab-only, carries nothing on the wire, and is replaced while the game runs.
names += ['hotload.h', 'hotload.cpp', 'hotload_host.h', 'hotload_host.cpp', 'hotload_name.h', 'modfeat_abi.h']
names += ['spawnfront.h', 'spawnfront.cpp', 'spawnwire.h', 'spawnwire.cpp', 'trapwants.h', 'trapwants.cpp']
names += ['bossfront.h', 'bossfront.cpp', 'bossplace.h', 'bossplace.cpp']
# The private runtime declaration and out-of-class feature definitions.
names += ['runtime.h', 'mod_runtime_spawn.cpp', 'mod_runtime_registry.cpp', 'mod_runtime_world.cpp', 'mod_runtime_presence.cpp', 'mod_runtime_social.cpp', 'mod_runtime_interface.cpp', 'mod_runtime_events.cpp', 'mod_runtime_replay.cpp', 'mod_runtime_network.cpp', 'mod_runtime_tick.cpp', 'tarstructs_glue.inc']
names += ['cargo_snapshot.h', 'cargo_snapshot.cpp', 'worldcargo.h', 'worldcargo.cpp']
names += ['cutscene.h', 'cutscene.cpp']
names += ['cutscene_game.h', 'cutscene_game.cpp', 'cutscene_native.cpp', 'mod_runtime_cutscene.cpp']
names += ['earlyfinish.h', 'earlyfinish.cpp']
names += ['../world/storystate.h', 'mod_runtime_storystate.cpp']
names += ['btprobe.h', 'btprobe.cpp']
names += ['promptlab.h', 'promptlab.cpp']
names += ['uiprobe.h', 'uiprobe.cpp', 'ui_native.h', 'ui_native.cpp']
names += ['hudrow.h', 'hudrow.cpp', 'handprompt.h', 'handprompt.cpp', 'handover.h', 'handover.cpp']
names += ['handin_gate.h', 'handin_gate.cpp', 'handin_native.cpp', 'mod_runtime_handin.cpp']
names += ['mulecargo.h', 'mulecargo.cpp', 'caseledger.h', 'caseledger.cpp', 'worldgen.h', 'worldgen.cpp', 'worldpost.h', 'worldpost.cpp', 'worldlab.h', 'worldlab.cpp', 'mod_runtime_cases.cpp', 'mod_runtime_worldlab.cpp', 'crystals.h', 'crystals.cpp']
for name in names:
    b = (root/name).read_bytes()
    h.update(name.encode()+b'\0'+len(b).to_bytes(8, 'little')+b)
identity = h.digest()[:16]
s = '#pragma once\n#include <array>\nnamespace mod { constexpr std::array<unsigned char,16> WireBuild = {' + ','.join(str(x) for x in identity) + '}; }\n'
p = root/'identity.h'
if sys.argv[1:] == ['--write']:
    p.write_text(s)
elif not p.exists() or p.read_text() != s:
    sys.exit('adapter identity stale: review changes, then python3 build_id.py --write')
print('adapter_build=' + identity.hex())
