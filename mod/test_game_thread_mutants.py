"""Each disabled dispatch/puppet protection must fail an oracle, never crash."""
from pathlib import Path
import subprocess
import tempfile
import sys
import mutants
ROOT=Path(__file__).resolve().parent
families=[('groupvoidouts',['PAYLOAD','RULE','AREA','TWICE','RETRY','ECHO','NEAR','LOAD','STALE','NOTICE_AGAIN','PENDING'],['groupvoidouts_test.cpp','groupvoidouts.cpp','voidout.cpp','groupevents.cpp','discovery.cpp']),
          ('dispatch',['ABI','THREAD','CALLER','DEPTH','NETWORK','STACK','SIGNATURE','TARGET'],
           ['game_thread_test.cpp','game_thread.cpp','discovery.cpp']),
          ('puppet',['LAID_AXES','LAID_LIFT','PERMISSION','WORLD','ALIAS','LOCAL','READBACK','LIFETIME','ONCE','ARGUMENTS','REMOVE_MODE','RESOURCE'],
           ['puppet_test.cpp','puppet.cpp','pose.cpp','discovery.cpp']),
          ('double',['GRACE','PARTS_ACQUIRE','PARTS_RELEASE','PARTS_REVEAL','PARTS_HIDDEN','PARTS_PARKED','PARTS_ANY','ANCHOR','STILL','NETWORK','ACTION_OWNER','ACTION_MASK','TRANSIENT','EFFECTS','SMOOTH','YIELD_ANCHOR','PRIVATE_ROOM','PERMISSION','PARKED','IDENTITY','YIELD','READBACK','LOCAL','RELEASE','WORLD','FIND_PARENT','FIND_UNIQUE','HOLD','HIDDEN_YIELD','MIRROR_ORDER','MIRROR_CLEAR','TRIGGER_LIVE'],
           ['double_test.cpp','double.cpp','puppet.cpp','pose.cpp','discovery.cpp']),
          ('ownbody',['PARTS_BODY','PARTS_FROZEN','PARTS_SAME','PARTS_RESTORE','PARTS_FLOOR','PARTS_ARM','WORLD','ALIVE','PARK','DRESS','OWN_PARSE','MODEL_OWNER','MODEL_EXACT','DRESSED_COUNT','APPLY_ALWAYS','INPLACE_SINGLE','INPLACE_PORTER','READY','INPLACE_RESOURCE','INPLACE_SAME','STREAMING_REF','BARE','WAIT_WORLD','WORLD_SETTLE','EVENT_EXISTING','EVENT_BOOTS','EVENT_BOOTS_SETTLE','WORLD_FAILURES','REMAKE_SETTLE','DRESSABLE','EVENT','EVENT_SETTLE','BOOTS_OFF','BOOTS_PACE','BOOTS_FOLLOW','BOOTS_VISIBLE','BOOTS_DRESS','BOOTS_STATES','BOOTS_DROP'],['double_test.cpp','double.cpp','puppet.cpp','pose.cpp','discovery.cpp']),
          ('padscript',['BOUNDS','STAMP','TIMING','WAITUI_NAME','WAITUI_TIMEOUT','WAITUI_SKIP','POINT_BOUNDS'],['pad_test.cpp','pad.cpp']),
          ('ui',['UNKNOWN_IS_GAMEPLAY','PAUSE_ORDER','NEGATE','LOG_EVERY','STATE_VTABLE','MENU_VTABLE','PAGES_OWNER','LAYER_BOUND','RESOURCE_VTABLE','NAME_BOUND'],['ui_test.cpp','ui.cpp','discovery.cpp']),
          ('cargo',['ECHO','HELD','TAKEN','TOOK_ECHO','DOOM','FIND','NEAR_HELD','CARRY_FRAME','LOCAL','STAGED','MOVED','OTHER_ID','RUN','FIRST511','SLOT32','ORDER_ANY','ORDER_KIND','ORDER_STALE','POINT'],['cargo_test.cpp','cargo.cpp','discovery.cpp']),
          ('load',['DECODE_RANGE','LINK','ENDED','STRIP_TAKER','STRIP_SHARED','STRIP_CARRIED','CANCEL','DUPLICATE','STALE'],['orderload_test.cpp','orderload.cpp','cargo.cpp','discovery.cpp']),
          ('carry',['SLOT','HOLDER','CAP','DROP','DUPLICATE','REAL','LOST','VARIANT','ITEM'],['carry_visual_test.cpp','carry_visual.cpp','discovery.cpp','../core/core.cpp']),
          ('partner',['TELEPORT','ACCEL','WIRE','WIRE_ANY','OFFSET','OFFSET_RANGE','PROGRESS_RANGE','WIRE_LONG_ANY','CONTROLS_ONLY','CURSOR_ONCE','CIRCLE_SPEED','STANDIN_SAME'],['partner_test.cpp','partner_logic.cpp','../core/core.cpp']),
          ('structure',['MENU','MATERIAL_LESS','MATERIAL_LOAD','LEVEL_DOWN','LEVEL_ECHO','ALL_NET','PACK','NET','REMOVED','EARLY','FAR','OLD','HASTY','FORGET'],['structures_test.cpp','structures.cpp','discovery.cpp']),
          ('body',['ANY_CLASS'],['body_test.cpp','body.cpp','discovery.cpp']),
          ('auto',['ONCE_IN_GAME'],['auto_continue_test.cpp']),
          ('marker',['LEFT','TWICE','RATE','FOREIGN','NEAR'],['marker_test.cpp','marker.cpp','discovery.cpp']),
          ('gear',['RESOURCE','REBUILD','CARGO','HIDDEN','NESTED','STALE_WORLD','VISIBILITY','SLOTS','FLICKER','ORDINAL','MIXED','RESEND','FIELDS','SET_BUDGET','SET_KEEP','SET_MIX','SET_SITE','SET_READS','SET_LOCAL','WEAPON_OFF','WEAPON_KIND','BOOTS_CHECKS','STALE_SOURCE','HOLD','REMOVE_ORDER','SOURCE_ANY','BACKPACK_OWN','BACKPACK_SET','BACKPACK_TORN','BACKPACK_WINDOW','BACKPACK_WORN','BACKPACK_NAMES','BACKPACK_DUPLICATE','BACKPACK_SIGNATURE'],['gear_test.cpp','gear.cpp','puppet.cpp','pose.cpp','discovery.cpp']),
          ('nametag',['MARKUP','STILL','ORDER','TAGS_KEEP','TAGS_MIX','TAGS_BODY','TAGS_EVENT','TAGS_FORGET','TAGS_LIMIT','TAGS_NEAREST','TAGS_FLAP','TAGS_FIRST','TAGS_POINT'],['nametag_test.cpp','nametag.cpp','discovery.cpp','../core/core.cpp']),
          ('help',['MATERIALS','EVENT','RELEASE','AGAIN','RETRY','HANDOVER_MISSING','HANDOVER_OFF','RESCUE_MISSING','RESCUE_OFF','CARRY_MISSING','LOAD_MISSING','ROSTER_MISSING'],['help_test.cpp','help.cpp','discovery.cpp']),
          ('dialog',['CANCEL'],['debugmenu_test.cpp','debugmenu.cpp','commands.cpp','config.cpp','dialog.cpp','double.cpp','puppet.cpp','pose.cpp','discovery.cpp','spawners.cpp','bodypool.cpp','multiboss.cpp','spawnreg.cpp']),
          ('freebuild',['NOCHECK','ROLLBACK'],['freebuild_test.cpp','freebuild.cpp']),
          ('roadshare',['BUILT','TWICE','PAST_NEED'],['roadshare_test.cpp','roadshare.cpp','discovery.cpp']),
          ('groupsupply',['LIST_ANY','SAY_AGAIN','TOP','ADDS','PAST_TOP','TWICE','CREDIT_ANY','CREDIT_FIRST','QUEUE_AGAIN','OWN_LIST'],['groupsupply_test.cpp','groupsupply.cpp','groupevents.cpp','own_strand.cpp','structures.cpp','discovery.cpp']),
          ('groupweather',['ECHO','ANY_DISTANCE'],['groupweather_test.cpp','groupweather.cpp']),
          ('hudmarkers',['DRAWN','FARTHEST','SOURCE','GAMESLOT','INDEX','LAPSE','BACK','RETRY','MARKUP','NAMES_LIMIT'],['hudmarkers_test.cpp','hudmarkers.cpp','mapicons.cpp','serverinfo.cpp','playerstats.cpp','dialog.cpp','discovery.cpp']),
          ('groupreplay',['JOIN_ANYWHERE','JOIN_IN_FIGHT','REJOIN','STALE','UP','ZERO','OTHER_FIGHT','SAY_JOINED','WRONG_MISSION','LIVES_TWICE'],['groupreplay_test.cpp','groupreplay.cpp']),
          ('rescue',['STATE','RANGE','ANSWER_ANY','DEDUPE','SELF_STATE','STACK','CAP','FLOOR'],['rescue_test.cpp','rescue.cpp','vitals.cpp','nametag.cpp','discovery.cpp','../core/core.cpp']),
          ('grouppings',['IDS','LIFE','DEDUPE','RANGE','NEAREST','GATE'],['grouppings_test.cpp','grouppings.cpp','hudmarkers.cpp','likes.cpp','nametag.cpp','mapicons.cpp','serverinfo.cpp','playerstats.cpp','dialog.cpp','discovery.cpp','../core/core.cpp']),
          ('othervehicles',['UNCAPPED','NO_REUSE','KEEP_GONE','ANY_DISTANCE','PARKED_GHOST','FIRST_ONLY','NO_PUSH','SHALLOWEST','HIDE_DRIVEN'],['othervehicles_test.cpp','othervehicles.cpp','passenger.cpp','ride.cpp','providers.cpp','pose.cpp','discovery.cpp','../core/core.cpp']),
          ('groupcargo',['LOSE_EARLY_TAKE','KEEP_TAKEN','FAR'],['groupcargo_test.cpp','groupcargo.cpp']),
          ('parked',['AT_ONCE','NO_BACK','TAKE_LOST','KEEP_REMOVED','FAR','AREA','UNCAPPED','RETRY_FOREVER','HIDE_EARLY','OWN','REMOVE_USED','ARRIVAL_OLD','ARRIVAL_BODY','ARRIVAL_FAR'],['parked_test.cpp','parked.cpp']),
          ('grouporders',['ECHO','FAR','STALE','NOT_MINE','MEMBER_FAIL','UNIT_ANY','REJOIN','OLD_START','STATE'],['grouporders_test.cpp','grouporders.cpp','groupevents.cpp']),
          ('social',['PARSE'],['livebuild_test.cpp','livebuild.cpp']),
          ('social',['CODE','PACE','OWN','ID','BIND','LIKES','STALE','REPEAT','HALF'],['structure_social_test.cpp','structure_social.cpp','discovery.cpp']),
          ('livebuild',['BRIDGE','ROTATION','FULL_KEEPS','REMOVED_KEPT','REMOVE_OWN','FAR','RETRY_AT_ONCE','ROPE_ZERO','ROPE_AXES','ROPE_UNREAD','REMOVING_STANDS'],['livebuild_test.cpp','livebuild.cpp']),
          ('groupsigns',['PHRASES','EXP','FULL_KEEPS','REMOVED_KEPT','REMOVE_OWN','LIKES_STALE','FAR','RETRY_AT_ONCE','CAP'],['groupsigns_test.cpp','groupsigns.cpp','livebuild.cpp']),
          ('ziplevel',['KIND','VALUE','OWNER','DOWNGRADE','RETRY','CAP','LIMIT','DEFER'],['zipline_levels_test.cpp','zipline_levels.cpp','ziplines.cpp','groupevents.cpp','own_strand.cpp','structures.cpp','discovery.cpp']),
          ('ziplines',['STANDING','CLASS','COUNT','WORLD','RANGE','HASTY','CAP','LEVEL_ANY','LEVEL_TWICE','POSITION','LEVEL_VALUE'],['ziplines_test.cpp','ziplines.cpp','own_strand.cpp','structures.cpp','discovery.cpp']),
          ('serverworld',['GAME','ANY_ID','NO_LIST','NET_COPY','SAVE_OWN','NOCHECK','ROLLBACK','OTHER_SERVER','SAVE_PLAYER','SAVE_ALL'],['serverworld_test.cpp','serverworld.cpp','discovery.cpp']),
          ('groupmarkers',['PARTIAL','UNUSED','STAMPED','AREA','REFRESH','GAP','SPLIT','IDS','OFF','MANY','STUCK'],['groupmarkers_test.cpp','groupmarkers.cpp','mapicons.cpp','marker.cpp','serverinfo.cpp','playerstats.cpp','dialog.cpp','discovery.cpp']),
          ('mapicons',['AREA','OFF','SELF','PLACE','MANY','STUCK','NAME','SPLIT','WAIT'],['mapicons_test.cpp','mapicons.cpp','serverinfo.cpp','playerstats.cpp','dialog.cpp','discovery.cpp']),
          ('chat',['CONTROL','LONG','SURROGATE','BACKOFF','WAIT','REPEAT','NO_CURSOR','REDRAW','EVENT'],['chat_test.cpp','chat.cpp','serverinfo.cpp','playerstats.cpp','dialog.cpp','discovery.cpp']),
          ('quickchat',['EVENT','CANCEL','DIGIT','MOUSE','STICK','DEADZONE','COOLDOWN','REDRAW','RANGE','DEDUPE','EXPIRE','FORGET'],['quickchat_test.cpp','quickchat.cpp']),
          ('serverinfo',['CONTROL','NAMES','EVENT','WAIT','PAGE'],['serverinfo_test.cpp','serverinfo.cpp','playerstats.cpp','dialog.cpp','discovery.cpp']),
          ('debugmenu',['STUCK','NO_SWITCH','NEXT','FOREVER','EVENT','DEFAULT_ON','NOT_YET_RUNS','OFF_RUNS','EVENT_OPEN','NORTH_ONLY'],['debugmenu_test.cpp','debugmenu.cpp','commands.cpp','config.cpp','dialog.cpp','double.cpp','puppet.cpp','pose.cpp','discovery.cpp','spawners.cpp','bodypool.cpp','multiboss.cpp','spawnreg.cpp']),
          ('debugactions',['STAMP','RANGE','GATE','THREAD','HEALTHY','BUSY','REMOTE','ROOM_BUSY','SETTLED','FIGURES','LEFT','IDENTITY','TIMEOUT','CATALOGUE','CATALOGUE_KEY','ARITY','COORDS','PENDING','VEHICLE_CAP'],['commands_test.cpp','commands.cpp']),
          ('commands',['KEEP'],['debugmenu_test.cpp','debugmenu.cpp','commands.cpp','config.cpp','dialog.cpp','double.cpp','puppet.cpp','pose.cpp','discovery.cpp','spawners.cpp','bodypool.cpp','multiboss.cpp','spawnreg.cpp']),
          ('join',['LIFT_ANY'],['debugmenu_test.cpp','debugmenu.cpp','commands.cpp','config.cpp','dialog.cpp','double.cpp','puppet.cpp','pose.cpp','discovery.cpp','spawners.cpp','bodypool.cpp','multiboss.cpp','spawnreg.cpp']),
          ('notice',['BOUND','GROUP_ALONE','LEFT','ALONE_ONCE','NAME_WAIT','WORLD','GAP','AWAY_SETTLE','BACK_PAIRED','LIKE_ICON','JOIN_HOLD','DOWN_ONCE','FREE_DOWN','CALL_GAP','LINK_HOLD','LINK_ONCE','EPISODE_ONCE','SCAN_GAP'],['notice_test.cpp','notice.cpp','nametag.cpp','discovery.cpp','../core/core.cpp']),
          ('strand',['PARSE','FIRST','ONCE','SHARED','CHOICE','GROUP','SINCE','STOP','BACKOFF','OLD_PARSE','OLD_REFUSED'],['strand_notices_test.cpp','strand_notices.cpp','nametag.cpp','discovery.cpp','../core/core.cpp']),
          ('enemy',['ALL_UP','KIND','ECHO','TWICE','HASTY','CAMP_ECHO','CAMP_TWICE'],['enemies_test.cpp','enemies.cpp','discovery.cpp']),
          ('wheels',['ROOT','LONG_WAY'],['wheels_test.cpp','wheels.cpp']),
          ('controls',['ROSE','PULSE_HELD','SHORT','BLEND_KINDS','BLEND_WRAP','AGGREGATE'],['controls_test.cpp','controls.cpp','discovery.cpp']),
          ('voidout',['LOAD','ECHO','TWICE','CLASS','WRITABLE'],['voidout_test.cpp','voidout.cpp','discovery.cpp']),
          ('passenger',['TALL','FAR','STAY','BIKE','CART','HIGH','CLIMB','DROP','FORGET','CAB','POSE','DRIFT','RESEAT_GAP','ONE_SIDE','LANDED','DEEP','INWARD'],['passenger_test.cpp','passenger.cpp','discovery.cpp']),
          ('place',['ORDER','RESTLESS'],['carry_place_test.cpp','carry_place.cpp','structures.cpp','discovery.cpp']),
          ('road',['TOTAL_ADDS','LOAD','LESS','ECHO','TWICE','AMOUNT','LEDGER_EMPTY','HELD_OTHERS','ROOM_FLOOR'],['roads_test.cpp','roads.cpp','discovery.cpp']),
          ('own',['IDBOUND','LIST','PENDING','OWNER','ROAD','OTHERS','FAILED','LETTER','AREA','TWICE','LIKES'],['own_strand_test.cpp','own_strand.cpp','structures.cpp','discovery.cpp']),
          ('received',['OPTION','SERVER','BUILT','PLAYER','SAVED','REMOVAL','ONLINE','ONCE','RECHECK','EARLY_OPTION','PLACEMENT','AREA','RANGE','HOLD','IDENTITY','AGAIN','READBACK','ROLLBACK'],['received_test.cpp','received.cpp','own_strand.cpp','structures.cpp','discovery.cpp']),
          ('offer',['OWNER','PENDING','HELD','SHAPE','CLAMP','POLE','FLOAT','BRIDGE','OPTION','SIGNED','YES','KEPT','SETTLE','TIMEOUT','PACE','ONCE','SIGNATURE','IDENTITY','READY'],['offer_strand_test.cpp','offer_strand.cpp','received.cpp','own_strand.cpp','structures.cpp','discovery.cpp']),
          ('bt',['ALL_ALIVE','HEAL','KILL','HURT_ECHO','ECHO','UNSEEN','DYNAMIC','MASS','CLEARED_ANY','FAR','END_IDLE'],['bts_test.cpp','bts.cpp','discovery.cpp']),
          ('order',['STORY','ECHO','ANY_STATE','UNIT_ANY','UNIT_ECHO','STORY_BACK','STORY_IN','STORY_FAIL','WATCH_ANY','GOAL_BYTES','GOAL_NULL','GOAL_FILTER','GOAL_NONE'],['orders_test.cpp','orders.cpp','discovery.cpp']),
          ('story',['EMPTY','NONCE','UNASKED','GAP','EVENT','STALE','HASTY','SUM','OLD','KEYLESS','ASK_FLOOD','BUSY_LOAD','EVENT_LEFT','KEEP','FETCH_FOREVER','SIZE_BOUND'],['story_test.cpp','story.cpp','../launcher/saves.cpp','discovery.cpp','../core/core.cpp']),
          ('reward',['VTABLE','FOREIGN','RANGE','MASK','ZERO','LEVEL','ECHO','LOAD','CAP','LOWER','UNCAPPED','CONTEXT','FACT','HOLD'],['rewards_test.cpp','rewards.cpp','discovery.cpp','../core/core.cpp']),
          ('guard',['ANY_FAULT','IN_IMAGE','CULL_ANY','REPAIR_ANY','WALK_ANY','WALK_WIDE'],['guard_test.cpp']),
          ('vitals',['BIT4','UNREADABLE_DEAD','NO_HOLD','CALL_ANY','CALL_HOLD'],['vitals_test.cpp','vitals.cpp','discovery.cpp','../core/core.cpp']),
          ('online',['HOST_ANY','PATH_ANY','ASK_BUSY','ASK_FOREVER','ASK_GAP','RESUME_NEVER_SIGNED','RESUME_ANY_STEP','RESUME_FOREVER'],['online_test.cpp','online.cpp','config.cpp','discovery.cpp']),
          ('link',['NO_LOSS','PRESENCE_ONLY','FLAT','ENV_WINS'],['link_test.cpp']),
          ('signals',['KIND','SHOUT_HELD','SCAN_LEARN','SCAN_GAP','RECEIVE_GAP','SCAN_OWNER','VITALS_RANGE','INFO_OWNER','INFO_RANGE','STATE_HOLD','STEP','VITALS_CHANGED','VITALS_GAP','LABEL_GAP'],['signals_test.cpp','signals.cpp','discovery.cpp','../core/core.cpp']),
          ('likes',['GAP','CAP'],['likes_test.cpp','likes.cpp','discovery.cpp','../core/core.cpp']),
          ('stack',['PLACED_LAYOUT','EXTRA','LEAK','COLUMN','SET_BUDGET','SET_KEEP','SET_MIX','SET_FORGET'],['cargo_stack_test.cpp','cargo_stack.cpp','puppet.cpp','pose.cpp','discovery.cpp']),
          ('outfit',['COUNT','SKIP','RESEND','ELEMENTS'],['outfit_test.cpp','outfit.cpp','discovery.cpp']),
          ('weather',['KEEP','MARGIN','RENEW'],['weather_test.cpp','weather.cpp','discovery.cpp']),
          ('ride',['LEAK','IDENTITY','PAINT'],['ride_test.cpp','ride.cpp','providers.cpp','pose.cpp','discovery.cpp','../core/core.cpp'])]
families.append(('storycases',['WALL','SCOPE', 'CARRIED', 'TIMEOUT', 'RECOVER', 'GATE', 'REORDER', 'PERSIST', 'JOURNAL', 'FINAL', 'RETRY', 'PENDING', 'ACK', 'STORAGE', 'SETTLE', 'LOG', 'LOADING', 'PENDING_ROLLBACK', 'LAST_HOLDER', 'DELIVERED_CARGO', 'DELIVERED_KEEP', 'DELIVERED_OWN', 'DELIVERED_STORED', 'SINGLE', 'TAKEOVER', 'TAKEOVER_REPEAT', 'GATE_RENEW', 'DELIVERED_INFO', 'HEARTBEAT_LOG', 'ARRIVAL', 'ARRIVAL_END', 'ARRIVAL_PERSIST', 'UNIT_TAG', 'PRESENT', 'FAR', 'SPREAD', 'REMAKE_WAIT', 'MAKE_LIMIT', 'MULTI_GOAL', 'WAITING_INFO', 'UNKNOWN_GOAL', 'MIGRATE', 'LOSS_FAR', 'REMAKE_PACE'],['storycases_test.cpp','storycases.cpp','groupevents.cpp']))
families.append(('story_take',['BLIND','GATE_BASELINE','ALONE','RECONNECT','BASELINE','EXISTING','WINDOW','LOAD','LAST','REMOVE','OWN','EXPIRED','RELEASE','PLACE','INFO'],['storycases_test.cpp','storycases.cpp','groupevents.cpp']))
families.append(('story_finish',['REFUSAL','POLICY_REFUSAL'],['groupevents_test.cpp','groupevents.cpp']))
families.append(('early',['PARSE','REFUSAL'],['groupevents_test.cpp','groupevents.cpp']))
families.append(('casehold',['CONFLICT_LOG'],['groupevents_test.cpp','groupevents.cpp']))
families.append(('cargosnapshot',['FIRST511','STOP','SECOND','STAMP','AREA','MOD','SUMMARY','BOUNDS'],['cargo_snapshot_test.cpp','cargo_snapshot.cpp','cargo.cpp','discovery.cpp','storycases.cpp','groupevents.cpp']))
unknown=[a for a in sys.argv[1:] if a not in [f[0] for f in families]]
if unknown:sys.exit('no such mutant family: '+' '.join(unknown))   # a misspelt name must not pass with nothing run
families=[f for f in families if not sys.argv[1:] or f[0] in sys.argv[1:]]
with tempfile.TemporaryDirectory() as directory:
    builds=mutants.MacroBuilds(directory,[ROOT,ROOT.parent/'core'])
    builds.prepare(ROOT/s for _,_,sources in families for s in sources)
    def one(job):
        family,name,sources=job;macro='MUTANT_'+family.upper()+'_'+name
        executable=builds.build(macro,[ROOT/s for s in sources],Path(directory)/macro)
        result=subprocess.run([str(executable)],text=True,capture_output=True,timeout=120)
        assert result.returncode==1 and 'oracle' in result.stderr,(macro,result.returncode,result.stderr)
        return macro
    jobs=[(family,name,sources) for family,names,sources in families for name in names]
    total=len(jobs);keep=set()
    for family,names,sources in families:keep.update(mutants.select(['MUTANT_'+family.upper()+'_'+n for n in names],[ROOT/s for s in sources],report=False))
    jobs=[j for j in jobs if 'MUTANT_'+j[0].upper()+'_'+j[1] in keep]
    if len(jobs)<total:print(f'mutants: ran {len(jobs)}, skipped {total-len(jobs)} of {total} (MUTANT_SAMPLE; see mutants.py)',flush=True)
    for macro in mutants.parallel(one,jobs):
        print('KILLED',macro,flush=True)
