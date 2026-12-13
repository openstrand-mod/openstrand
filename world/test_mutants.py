"""Every protection of the world server has a mutant that its test must fail."""
from pathlib import Path
import os,re,subprocess,sys,tempfile
from concurrent.futures import ThreadPoolExecutor
ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT.parent/'mod'))
from mutants import MacroBuilds,select
families=[('link_events_test.cpp',['front.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['LINK_EVENTS_EXPORT','LINK_EVENTS_IMPORT','LINK_EVENTS_POLICY_OUT','LINK_EVENTS_POLICY_IN','LINK_EVENTS_OBJECT_OUT','LINK_EVENTS_AUTHORITY','LINK_EVENTS_LEADER','LINK_EVENTS_TIMEOUT','LINK_EVENTS_ATOMIC','LINK_EVENTS_PEER','LINK_EVENTS_OBJECT_IN']),
          ('swarm_test.cpp',['swarm.cpp','front.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','relay.cpp','../core/core.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['LOCKERS_SECOND_TAKE','HANDOVER_TWICE']),
          ('voidouts_test.cpp',['../mod/groupvoidouts.cpp','../mod/groupevents.cpp','../mod/voidout.cpp','../mod/discovery.cpp','front.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['VOIDOUT_PAYLOAD','VOIDOUT_EXPIRES','VOIDOUT_SAVE','VOIDOUT_PAGE']),
          ('dashboard_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['DASH_AUTH','DASH_POLICY','DASH_EXPIRED','DASH_MAP','DASH_CHAT','DASH_PRIVATE','DASH_MINT','DASH_STALE','DASH_OFF','DASH_SIGNER','DASH_REVOKE','DASH_CHOICE','DASH_RAW','DASH_EVENT_AGE','DASH_EVENT_RULE','DASH_STORY_TITLE']),
          ('structure_social_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['SOCIAL_STAMP','SOCIAL_CURSOR','SOCIAL_NAME']),
          ('world_test.cpp',['world.cpp','collections.cpp','collection.cpp'],['WORLD_NO_TOKEN','WORLD_OWNER','WORLD_OWN','WORLD_OBJECT_CAP','WORLD_PLAYER_CAP','WORLD_LIKE_RANGE','WORLD_ID_LETTER','WORLD_LIKES_MINE','WORLD_LIKES_SINCE','WORLD_ID_SHAPE','WORLD_ID_AGAIN','WORLD_ID_TAKEN','WORLD_ID_KEEP','WORLD_STRIP_STORE','WORLD_STRIP_SERVE','WORLD_BODY_SIZE','WORLD_POST_SIZE','WORLD_UPDATE_SIZE','WORLD_IDS_UNCAPPED','WORLD_FULL','JSON_VALUES','WORLD_ID_INDEX_RESTORE','WORLD_AREA_INDEX']),
          ('policy_test.cpp',['world.cpp','collections.cpp','collection.cpp'],['STORY_POLICY_PRESET','STORY_POLICY_UNKNOWN','STORY_LEAD_UNKNOWN','POLICY_PLAYERS','POLICY_BUILD_NOBODY','POLICY_BUILD_MEMBERS','POLICY_LIMIT','POLICY_ASK','POLICY_REVIEW','POLICY_PENDING_SERVED','POLICY_OFFER_NO_SERVED',
                                             'POLICY_REMNANT_CHANGE','POLICY_REMNANT_LIKES','POLICY_PLAYER_ANY','POLICY_WITHDRAW_STAY_REMOVES','POLICY_WITHDRAW_GO_KEEPS','POLICY_REMOVE_PLAYER_OTHERS',
                                             'POLICY_EXPORT_PENDING','POLICY_DAMAGE_DEFAULT','POLICY_SAVE_LOST','POLICY_HELD_SERVED','POLICY_HELD_RELEASE','POLICY_TEST_DEFAULT','POLICY_VOICE_DEFAULT','POLICY_HOSTILE_DEFAULT']),
          ('curate_test.cpp',['world.cpp','collections.cpp','collection.cpp'],['CURATE_OWN','CURATE_UNSHARED','CURATE_ORDER','CURATE_COUNTS','CURATE_UNSTABLE','CURATE_BUILDER_CAP','CURATE_SPREAD',
                                            'CURATE_SAVE_LOST','CURATE_UNBOUNDED']),
          ('highway_test.cpp',['world.cpp','collections.cpp','collection.cpp'],['HIGHWAY_OWN','HIGHWAY_ASKED','HIGHWAY_RANGE','HIGHWAY_WHOLE','HIGHWAY_KEYS','HIGHWAY_CHOICE','HIGHWAY_REVIEW','HIGHWAY_BUILD',
                                             'HIGHWAY_LIKES','HIGHWAY_WITHDRAW','HIGHWAY_REMOVE','HIGHWAY_SAVE_LOST']),
          ('lostcargo_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['LOST_OWN','LOST_KIND','LOST_TAKEN','LOST_AS_CARGO','LOST_EXPIRED','LOST_POTS','LOST_ORDER','LOST_POT_CAPS','LOST_OTHERS_KIND','LOST_FIRST','LOST_CARGO_ANYWHERE','LOST_LYING_ANY',
            'LOST_RULE','LOST_CHOICE','LOST_BUILD','LOST_FOREVER','LOST_UNLIMITED','LOST_TWICE','LOST_POLICY','LOST_ORDERED_OTHERS','LOST_NO_LIKES','LOST_DELETE_ANY',
            'LOST_READ_TOKEN','LOST_READ_OTHERS','LOST_SAVE_LOST','LOST_WITHDRAW','LOST_REMOVE','MISSIONS_ALL_LOCKERS','MISSIONS_HALF_KEPT']),
          ('wasted_test.cpp',['world.cpp','collections.cpp','collection.cpp'],
           ['WASTED_PARSE','WASTED_OWN','WASTED_AREA','WASTED_SINCE','WASTED_FOREVER','WASTED_UNLIMITED','WASTED_RULE','WASTED_DELETE_UID','WASTED_DELETE_HIDDEN',
            'WASTED_SAVE_LOST','WASTED_WITHDRAW','WASTED_REMOVE']),
          ('lockers_test.cpp',['world.cpp','collections.cpp','collection.cpp'],['LOCKERS_OWN','LOCKERS_TAKEN','LOCKERS_PLACE','LOCKERS_PER_PLACE','LOCKERS_SECOND_TAKE','LOCKERS_LIKE_TWICE',
                                             'LOCKERS_LIKE_SELF','LOCKERS_DELETE_ANY','LOCKERS_FOREVER','LOCKERS_RULE','LOCKERS_SAVE_LOST']),
          ('contracts_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['CONTRACTS_DEL','CONTRACTS_SELF','CONTRACTS_UNKNOWN','CONTRACTS_CAP','CONTRACTS_SAVE_LOST','CONTRACTS_REMOVE','CONTRACTS_CURATE','CONTRACTS_LOCKERS',
            'CONTRACTS_LOST','CONTRACTS_USERS','CONTRACTS_RULE','CONTRACTS_OTHERS_LIST']),
          ('names_test.cpp',['world.cpp','collections.cpp','collection.cpp'],['LOOKUP_HOME_MISSING','LOOKUP_LOCAL_SUFFIX','LOOKUP_CUT']),
          ('link_test.cpp',['link.cpp','world.cpp','collections.cpp','collection.cpp'],['LINK_KEEP_ID','LINK_DUPLICATE','LINK_PASS_IMPORTED','LINK_ECHO','LINK_IMPORT_OWN','LINK_IMPORT_OWNER','LINK_FILTER_TYPE','LINK_FILTER_OWNER',
                                                      'LINK_FILTER_AREA','LINK_FILTER_AGE','LINK_NO_PRUNE','LINK_FORGET_ANY','LINK_CAP','LINK_SIZE','LINK_STRICT','LINK_LIKES','LINK_VERSION']),
          ('front_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['FRONT_PREFIX','FRONT_BEARER','FRONT_LINK_KEY']),
          ('api_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['API_ONLINE_ALWAYS','API_METHOD','API_KEY','API_STRICT','API_CHOICES_MEMBER','API_CHOICES_ROOM','API_ALL_IMPLIED','API_MINE_OTHERS','API_MINE_IMPORTS','FRONT_PREFIX',
                                                                                                                                                                         'FRIENDS_SAVE_LOST','CURATE_FRIENDS_NONE']),
          ('map_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['MAP_TOKEN','MAP_OFF','MAP_STALE','MAP_SELF','MAP_CHOICE','MAP_AREA','MAP_NEAREST']),
          ('pins_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['PINS_TOKEN','PINS_OFF','PINS_OWN','PINS_STALE','PINS_CHOICE','PINS_AREA','PINS_NEAREST','PINS_PLACE','PINS_RATE','PINS_KICK']),
          ('serverworld_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['WORLD_ID_UNTAGGED','WORLD_NO_HAND_BACK','WORLD_BACK_AS_OWN','WORLD_REFRESH_AS_OWN','WORLDIDS_TOKEN','WORLDIDS_ALL','WORLDIDS_UNSERVED']),
          ('chat_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['CHAT_EXPIRY','CHAT_HISTORY','CHAT_OFF','CHAT_TEXT','CHAT_RATE','CHAT_KEEP','CHAT_WAIT']),
          ('handover_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['HANDOVER_TWICE','HANDOVER_WITHDRAW_LATE','HANDOVER_NOT_YOURS','HANDOVER_FAR','HANDOVER_VOID_RELEASE','HANDOVER_FOREVER','HANDOVER_SAVE_LOST','HANDOVER_OFF','HANDOVER_TOKEN','HANDOVER_OWN','HANDOVER_REF','LOAD_ANYONE','LOAD_TWICE','LOAD_FAR','LOAD_OFF']),
          ('timers_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['TIMER_RULE','TIMER_DATA','TIMER_KEY','TIMER_UNLIMITED','TIMER_FLOOD','TIMER_FOREVER','TIMER_OWN','TIMER_READ_RULE','TIMER_PARTY']),
          ('story_events_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['CUTPLAN_RULE','CUTPLAN_PRESET_EACH','CUTWATCH_RULE','CUTWATCH_READ_RULE','CUTWATCH_UNKNOWN','CUTWATCH_PRESET','CUTPLAN_DATA','CUTPLAN_FLOOD','CUTPLAN_UNLIMITED','CUTPLAN_READ_RULE','STEP_DATA','STEP_FLOOD','ORDERFLAGS_RULE','ORDERFLAGS_DATA','ORDERFLAGS_FLOOD','ORDERFLAGS_UNLIMITED','ORDERFLAGS_READ_RULE','ORDERFLAGS_OWN','ORDERFLAGS_KEEP','ORDERFLAGS_FIRST','ORDERFLAGS_SINCE',
            'TITLEFLOW_RULE','TITLEFLOW_READ_RULE','TITLEFLOW_DATA','TITLEFLOW_LEADER','TITLEFLOW_PARTY','TITLEFLOW_FLOOD','TITLEFLOW_UNLIMITED','TITLEFLOW_STALE','TITLEFLOW_OWN','TITLEFLOW_READ_LEADER','TITLEFLOW_KEEP','TITLEFLOW_KICK']),
          ('storyfacts_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['FACTS_LIST','FACTS_RANGE','FACTS_RISING','FACTS_LEADER','FACTS_RULE','FACTS_FLOOD','FACTS_READ_RULE','FACTS_OWN','FACTS_SAVE_LOST','FACTS_KEEP']),
          ('vehicles_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['VEHICLES_FOREVER','VEHICLES_OFF','VEHICLES_BACK_ANYONE','VEHICLES_TAKE_OWN','VEHICLES_UNLIMITED','VEHICLES_TOKEN','VEHICLES_OWN','VEHICLES_SAVE_LOST']),
          ('built_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['BUILT_TOKEN','BUILT_NO_RI','BUILT_OWN','WORLD_STAMP_INDEX','BUILT_SINCE','BUILT_UNSERVED','BUILT_GONE','EVENTS_OFF','EVENTS_UNLIMITED','EVENTS_TOKEN','EVENTS_OWN','EVENTS_FOREVER','EVENTS_PARTY','EVENTS_LEADER','EVENTS_ORDERS_RULE','EVENTS_REPLAY_HOUR','EVENTS_SUPPLY_RULE','EVENTS_SUPPLY_UNLIMITED','SUPPLY_SAVE_LOST','EVENTS_WEAR_RULE','EVENTS_WEAR_DATA','EVENTS_WEAR_UNLIMITED','EVENTS_WEAR_STALE','EVENTS_WEAR_BUILDER','EVENTS_WEAR_AUTHORITY']),
          ('signs_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['SIGNS_TOKEN','SIGNS_SINCE','SIGNS_KINDS','SIGNS_OWN','SIGNS_UNSERVED','SIGNS_LIKES_UNSHOWN','SIGNS_LIKE_UNLISTED']),
          ('notices_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['NOTICES_OTHERS','NOTICES_IMPORTS','NOTICES_TOKEN_TICKET','NOTICES_EXPIRY','NOTICES_STAMP','NOTICES_SINCE','NOTICES_KEPT_WHY','NOTICES_EPOCH','NOTICES_SAVE','TICKET_REPLACE','NOTICES_OFFER_OLD']),
          ('footpaths_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['FOOTPATH_DATA','FOOTPATH_FADE','FOOTPATH_RANK','FOOTPATH_COUNT','FOOTPATH_ROUTE_CAP','FOOTPATH_POLICY','FOOTPATH_OWN','FOOTPATH_GET_UNSHARED','FOOTPATH_DELETE_ANY',
            'FOOTPATH_READ_TOKEN','FOOTPATH_READ_OWN','FOOTPATH_SAVE_LOST','FOOTPATH_OBJECTS','FOOTPATH_WITHDRAW']),
          ('together_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['TOGETHER_FAR','TOGETHER_TWICE','TOGETHER_RULE','TOGETHER_TOKEN','TOGETHER_SELF','TOGETHER_AWAY','TOGETHER_OTHERS','TOGETHER_FOREVER','TOGETHER_SAVE_LOST','TOGETHER_UNLIMITED']),
          ('identity_test.cpp',['identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['SIGN_NO_VERIFY','SIGN_REPLAY','SIGN_WINDOW','SIGN_BODY','SIGN_TARGET','SIGN_SERVER','SIGN_NONCE_CAP','SIGN_STRANGERS']),
          ('keys_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','relay.cpp','../core/broadcast_client.cpp','../core/core.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['IDENTITY_NAME_SIGN_IN','IDENTITY_KEY_NAME','IDENTITY_OLD_SESSION','TICKET_EXPIRY','TICKET_REUSE','TICKET_REPLACE','RELAY_TOKEN_ID',
            'RELAY_TOKEN_GROUP_KEY','RELAY_TOKEN_EXPIRY','RELAY_ADMIT','RELAY_EVICT','BAN_RELAY_KEEP','API_UNSIGNED','API_SIGNER_PLAYER','API_OWNER','API_FRIENDS_ANY','TICKET_NAME','TICKET_STEAM_NAME']),
          ('ban_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['BAN_PASS','BAN_SIGN_IN','BAN_SAVE_LOST','BAN_KEEP_SESSION','BAN_KEEP_PASSES','BAN_API','BAN_RELAY_KEEP','API_OWNER']),
          ('collection_test.cpp',['collection.cpp'],['COLLECTION_CRC','COLLECTION_VERSION','COLLECTION_COUNT','COLLECTION_RANGE','COLLECTION_ORDER','COLLECTION_TRAILING',
                                                    'COLLECTION_SIZE','COLLECTION_CANONICAL','COLLECTION_TURN_SIGN']),
          ('collections_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
           ['COLLECTION_ID_UNTAGGED','COLLECTION_CREATOR_SELF','COLLECTION_UNSHARED_HIDDEN','COLLECTION_LOOKUP_NAME','COLLECTION_OWNER_LOST','COLLECTION_OTHERS','COLLECTION_IMPORT_ANYONE','COLLECTION_NO_TURN',
            'COLLECTION_CAP','COLLECTION_SPREAD','COLLECTION_SAVE_LOST','COLLECTION_SPOT_AXES']),
          ('limits_test.cpp',[],['GATE_BLOCK','GATE_CONNECTIONS','GATE_RATE','GATE_STRIKES','GATE_UNBOUNDED','CONN_EVICT']),
          ('relay_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp'],['RELAY_NO_TOKEN','RELAY_HELLO_FLOOD','RELAY_REBIND','RELAY_NO_HYSTERESIS','RELAY_AREA','RELAY_NO_POSITION',
                                           'RELAY_NO_TIMEOUT','RELAY_NO_LEAVE','RELAY_NO_RATE','RELAY_PLAYER_CAP','RELAY_HELLO_STALE','RELAY_ROSTER_ONCE','RELAY_SPOT_NO_POSITION','RELAY_ONLINE_STALE']),
          ('sealed_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp','../vendor/monocypher/monocypher.c'],
           ['RELAY_SEALED_HELLO_ID','RELAY_SEALED_TOKEN','RELAY_SEALED_NAMED','RELAY_SEALED_ROAM','RELAY_SEALED_PLAINTEXT',
            'RELAY_SEALED_FIRST_HELLO','RELAY_SEALED_RATE','RELAY_SEALED_BYE','RELAY_SEALED_SEAM','SEALED_ADAPTER_VERSION','SEALED_ADAPTER_ALL',
            'RELAY_SEALED_SEND','RELAY_SEALED_REFUSE','RELAY_SEALED_CROSS',
            'SBCAST_PLAINTEXT_FALLBACK','SBCAST_PLAINTEXT_RECV','SBCAST_ID_MISMATCH']),
          ('sealed_socket_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp','../vendor/monocypher/monocypher.c'],
           ['RELAY_SEALED_SEAM','RELAY_SEALED_SEND','RELAY_SEALED_BYE','SBCAST_PLAINTEXT_FALLBACK']),
          ('broadcast_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp'],['RELAY_BCAST_BUILD','RELAY_BCAST_SPOOF','RELAY_BCAST_ORDER','RELAY_BCAST_STAMP',
                                           'RELAY_BCAST_ANIMATION_FAR','RELAY_BCAST_TELEPORT','RELAY_BCAST_INTEREST','RELAY_BCAST_ROSE','RELAY_BCAST_BUDGET','RELAY_BCAST_ENTER_STATE',
                                           'RELAY_BCAST_STATE_OLD','RELAY_BCAST_FETCH_FAR','RELAY_NEAR_CAP','RELAY_NEAR_NEAREST','RELAY_NEAR_HYSTERESIS','RELAY_NEAR_HIDDEN',
                                           'RELAY_NEAR_FRIENDS_FIRST','RELAY_SHOW_FRIENDS','RELAY_SHOW_NOBODY','RELAY_SHOW_HELLO_FIRST',
                                           'RELAY_MARK_FAR','RELAY_MARK_HIDDEN','RELAY_MARK_RATE','RELAY_MARK_ANY_SOURCE','RELAY_SPOT_YAW',
                                           'STATS_RELAY_HOOK','STATS_RELAY_LIKE','RELAY_SIGNAL_RATE','RELAY_SIGNAL_REACH','RELAY_SIGNAL_HIDDEN','RELAY_SIGNAL_LIKE_ANY','RELAY_RESCUE_REACH','RELAY_SCAN_LIKE','RELAY_CARRY_REACH',
                                           'RELAY_STEER_RULE','RELAY_STEER_RATE','RELAY_STEER_REACH','RELAY_STEER_HIDDEN','RELAY_ACT_RULE','RELAY_ACT_RATE','RELAY_ACT_HIDDEN','RELAY_SHOT_RATE','RELAY_SHOT_HIDDEN','RELAY_SOUND_RATE','RELAY_SOUND_HIDDEN','RELAY_DRIVE_RATE','RELAY_DRIVE_HIDDEN','RELAY_RACE_EVERY','RELAY_RACE_REACH','BCAST_CLIENT_RACE_OWN','RELAY_JOB_RATE','RELAY_JOB_GAP','RELAY_JOB_TEAM','RELAY_JOB_MEMBER','RELAY_HOSTILE_POLICY','RELAY_HOSTILE_RATE','RELAY_HOSTILE_CONVOY','RELAY_HOSTILE_REACH','RELAY_HOSTILE_FRIENDS','RELAY_NEAR_CONVOY','RELAY_HOSTILE_ACTION','RELAY_POKE_RATE','RELAY_POKE_HIDDEN','RELAY_POKE_REACH','BCAST_CLIENT_POKE_RATE']),
          ('fight_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp'],['RELAY_FIGHT_REACH','RELAY_FIGHT_OWNER_GONE','RELAY_FIGHT_ONE_ROLE','RELAY_FIGHT_CAP',
                                           'RELAY_FIGHT_STATE_ANY','RELAY_FIGHT_UNJOINED','RELAY_FIGHT_SOURCE','RELAY_FIGHT_VISITOR_STATE','RELAY_FIGHT_SILENT','RELAY_BCAST_SPOOF','RELAY_STORYBOSS_MERGE']),
          ('presence_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp'],['RELAY_ONLINE_LINKS','LINK_PRESENCE_MAC','LINK_PRESENCE_REPLAY','LINK_PRESENCE_REMAP','LINK_PRESENCE_LOCAL_FIRST',
                                           'LINK_PRESENCE_STATE_ANY','LINK_PRESENCE_BUILD','LINK_PRESENCE_NAME','LINK_PRESENCE_INTEREST','LINK_PRESENCE_BUDGET','LINK_PRESENCE_TIMEOUT',
                                           'LINK_PRESENCE_GONE','LINK_PRESENCE_REEXPORT','LINK_PRESENCE_CLOCK','RELAY_NEAR_LINKED']),
          ('link_signals_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp'],['LINK_SIGNAL_SEND_OFF','LINK_SIGNAL_TAKE_OFF','LINK_SIGNAL_SOURCE','LINK_SIGNAL_RATE',
                                           'LINK_SIGNAL_REACH','LINK_SIGNAL_HIDDEN','LINK_SIGNAL_LIKE_ANY','LINK_SCAN_ACROSS']),
          ('region_link_test.cpp',['relay.cpp','../core/broadcast_client.cpp','../core/core.cpp'],['REGION_MOVED','REGION_KEY','REGION_NAME','REGION_CAP'])]
families.append(('jobs_test.cpp',['jobs.cpp','job_document.cpp','../mod/jobs.cpp','../mod/route.cpp','front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
 ['JOB_FIELDS','JOB_SIGNER','JOB_TOKEN_EXPIRY','JOB_TOKEN_PUBLISH','JOB_SCOPE','JOB_POLICY','JOB_PUBLISH_RATE','JOB_AUTHOR','JOB_LIMITS','JOB_VERSIONS','JOB_TIER','JOB_SAVES','JOB_FALLBACK','JOB_LIKES','JOB_UNLIKE','JOB_LIKE_TYPE','JOB_DIGEST','JOB_RUN_SCOPE','JOB_EVENT_RATE','JOB_EVENT_ORDER','JOB_RESULT_ONCE','JOB_VERIFY','JOB_CLOCK','JOB_RELAY','JOB_BEST','JOB_PUBLIC_BOARD','JOB_BOARD_OFF','JOB_RESTORE','JOB_FINISH_STAMP','JOB_TEAM_MIN','JOB_REFUSED_OPEN',
  'JOB_NAME','JOB_EVENTS_KEPT','JOB_REMOVED_STICKY','JOB_DOC_BYTES','JOB_PURGE','JOB_LIKES_MAX','JOB_START_RATE','JOB_START_BLOCKS','JOB_TRACK_KEPT','JOB_TRACK_CANONICAL',
  'JOB_EVENTS_REFUSED','JOB_CLAIM_FLOOR','JOB_RELAY_SPAN','JOB_CONVOY_CAP','JOB_BOARD_STRIP','JOB_BOARD_ROWS','JOB_REWARD_RATE','JOB_REWARD_ONCE','JOB_RESTORE_STRICT','JOB_HOSTILE_POLICY','JOB_HOSTILE_ALONE','JOB_SCORE_BOUNDS','JOB_HOSTILE_RULES','JOB_DASH_ANY','JOB_DASH_EXPIRED','JOB_DASH_OFF','JOB_DASH_POLICY']))
families.append(('persist_test.cpp',['persist.cpp','world.cpp','collections.cpp','collection.cpp'],['FILE_SIZE','FILE_UNCHECKED','FILE_REMOVE_FIRST','SAVE_GENERATION','SAVER_NEVER','SAVER_STOP_UNSAVED']))
families.append(('rate_limits_test.cpp',['front.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
 ['PLAYER_RATE','PLAYER_ADDRESS','PLAYER_CREDENTIALS','PLAYER_EXPIRED','PLAYER_TRACKED','PLAYER_LOOPBACK','ACCOUNT_CAP','ACCOUNT_WINDOW','ACCOUNT_TRACKED','ACCOUNT_LOOPBACK']))
families.append(('cutscenevote_test.cpp',['../mod/cutscenevote.cpp','../mod/groupevents.cpp','front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
 ['CUTSCENE_PRESET','CUTSCENE_UNKNOWN','CUTSCENE_TEXT','CUTSCENE_RULE','CUTSCENE_DATA','CUTSCENE_SERVER_FLOOD','CUTSCENE_ORDER','CUTSCENE_UNLIMITED','CUTSCENE_READ_RULE','CUTSCENE_HOST','CUTSCENE_KICK','CUTSCENE_NAME']))
families.append(('storycases_test.cpp',['../mod/storycases.cpp','../mod/earlyfinish.cpp','../mod/storydialog.cpp','../mod/dialog.cpp','../mod/discovery.cpp','../mod/handin_gate.cpp','../mod/groupevents.cpp','front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],['EARLY_SERVER_PLAYER','EARLY_SERVER_DATA','EARLY_SERVER_SEQUENCE','EARLY_RULE','EARLY_ARRIVED','EARLY_SETTLE','EARLY_IDLE','EARLY_NONCE','EARLY_REPEAT','STORY_POLICY_TEXT','STORY_LEAD_TEXT','STORY_FINISH_PLAYER','STORY_FINISH_DATA','STORY_FINISH_SEQUENCE','STORYCASES_LIFECYCLE','STORYCASES_DECLINE']))
families.append(('storystate_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
 ['STORYSTATE_VISIBILITY','STORYSTATE_REVISION','STORYSTATE_CARGO_RULE','STORYSTATE_DEADLINE','STORYSTATE_OWN_TWICE','STORYSTATE_READY_STALE','STORYSTATE_DELIVERED_BY_OTHERS','STORYSTATE_ANSWERED','STORYSTATE_ANSWER_OWN','STORYSTATE_TOGETHER_ALONE','STORYSTATE_REPLAY_FORMAT','STORYSTATE_DECLINE','STORYSTATE_REPORTED']))
families.append(('storysave_test.cpp',['front.cpp','dashboard.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
 ['STORYSAVE_DEFAULT','STORYSAVE_RULES','STORYSAVE_TEXT','STORYSAVE_TRACE','STORYSAVE_OWNER','STORYSAVE_MEMBER','STORYSAVE_IDENTITY','STORYSAVE_BANNED','STORYSAVE_POLICY','STORYSAVE_STALE','STORYSAVE_SIZE','STORYSAVE_HASH','STORYSAVE_ATOMIC','STORYSAVE_KEEP','STORYSAVE_PERSIST','STORYSAVE_DISK','STORYSAVE_RATE','STORYSAVE_TITLE','STORYSAVE_GENERATION','STORYSAVE_RANGE','SIGN_NO_VERIFY','SIGN_REPLAY']))
families.append(('cases_test.cpp',['front.cpp','api.cpp','link.cpp','world.cpp','collections.cpp','collection.cpp','identity.cpp','signatures.cpp','../vendor/monocypher/monocypher.c','../vendor/monocypher/monocypher-ed25519.c'],
 ['CASES_MULE_FIX_ROUND','CASES_MULE_FIX_OVERWRITE','CASES_MULE_FIX_FEED','CASES_MULE_FIX_SAVE','CASES_MULE_FIX_RESTOCK','CASES_MULE_GROUND_ANYWHERE','CASES_MULE_SHELF_PORTER_NEAR','CASES_MULE_ROUND','CASES_MULE_NO_ADVANCE','CASES_MULE_RELEASE_ANYWHERE','CASES_ABSENCE_DROPS_VEHICLE','CASES_SHELF_TAKE_OTHER','CASES_TAKE_IGNORES_LEASE','CASES_FROM_UNCHECKED','CASES_GIVE_ANY_DISTANCE','CASES_ABSENCE_NEVER','CASES_HELLO_KEEPS_TAKEN','CASES_FEED_LEAKS_FAR','CASES_MAKE_NOT_IDEMPOTENT','CASES_HELLO_NO_ITEM_MATCH','CASES_AMOUNT_NOT_SAVED','CASES_UNIT_MAKE_NOT_IDEMPOTENT','CASES_UNIT_DELIVERED_MOVES','CASES_UNIT_MISSION_UNCHECKED','CASES_UNIT_PRUNED','CASES_NO_HOLDER_NAME','CASES_GROUND_LIFE_RAISED','CASES_WORLD_MAKE_NOT_IDEMPOTENT','CASES_WORLD_PRUNED','CASES_WORLD_COUNTED','CASES_MAP_RETIRE','CASES_MAP_FEED','CASES_MAP_SAVE','CASES_MAP_RULE','CASES_MULE_RULE','CASES_MULE_CUSTODY_KEPT','CASES_MULE_EMPTY_NEEDS_NEAR','CASES_MULE_EXIT_ANYWHERE','CASES_WORLD_PER_PLAYER_UNCAPPED','CASES_MULES_UNBOUNDED','CASES_RETIRED_UNBOUNDED','CASES_DONE_SHARED','CASES_MULES_ALL','WORLD_RELAY_INDEX']))
with tempfile.TemporaryDirectory() as d:
    # Share unchanged objects between mutants, as the mod's runner does. MUTANT_JOBS bounds both compilation and
    # execution. Optional family filenames select a focused run; no arguments still checks every protection.
    # A shard 'i/n' runs every n-th mutant of the flat list (family by family) from the i-th, so `make -j` can run the
    # shards side by side: each shard gets a slice of every family and they come out about equally long whatever the
    # families cost (round-robin by family made shards of 583, 526, 285 and 261 s).
    shard=[a for a in sys.argv[1:] if re.fullmatch(r'\d+/\d+',a)]
    if shard:
        index,count=map(int,shard[0].split('/'));assert 1<=index<=count,'shard i/n needs 1 <= i <= n'
    elif sys.argv[1:]:
        wanted=set(sys.argv[1:]);families=[f for f in families if f[0] in wanted]
        assert {f[0] for f in families}==wanted,'unknown mutant family'
    jobs=[];total=0
    for test,sources,names in families:
        if 'api.cpp' in sources and 'link_events.cpp' not in sources:sources=[*sources,'link_events.cpp']
        if 'world.cpp' in sources and 'stats.cpp' not in sources:sources=[*sources,'stats.cpp']
        if 'api.cpp' in sources and 'dashboard.cpp' not in sources:sources=[*sources,'dashboard.cpp']
        if 'api.cpp' in sources and 'travel.cpp' not in sources:sources=[*sources,'travel.cpp']
        total+=len(names)
        jobs.extend((test,sources,name) for name in select(names,[ROOT/x for x in [test,*sources]],report=False))
    if len(jobs)<total:print(f'mutants: ran {len(jobs)}, skipped {total-len(jobs)} of {total} (MUTANT_SAMPLE, MUTANT_SEED, MUTANT_BASE; see mod/mutants.py)',flush=True)
    if shard:jobs=jobs[index-1::count]
    builds=MacroBuilds(d,[ROOT,ROOT.parent/'core',ROOT.parent/'common'])
    builds.prepare([ROOT/s for test,sources,name in jobs for s in [test,*sources]])
    def one(job):
        test,sources,name=job;exe=Path(d)/(name+'-'+test.replace('.','_'))   # a macro two families name must not share a file
        try:builds.build('MUTANT_'+name,[ROOT/test,*[ROOT/s for s in sources]],exe)
        except subprocess.CalledProcessError as e:raise AssertionError(('BUILD FAILED',name,(e.stderr or b'')[-1200:].decode(errors='replace')))
        args=['--players','10','--seconds','20'] if test=='swarm_test.cpp' else []
        r=subprocess.run([str(exe),*args],text=True,capture_output=True,timeout=120)
        assert r.returncode==1 and 'oracle' in r.stderr,('SURVIVED',name,r.returncode,r.stderr[-300:])
        assert test!='swarm_test.cpp' or 'budget' not in r.stderr,('KILLED ONLY BY A CPU OR MEMORY BUDGET',name,r.stderr[-300:])   # the swarm's first-wins must kill it
        return name
    with ThreadPoolExecutor(max(1,int(os.environ.get('MUTANT_JOBS',8)))) as pool:
        for name in pool.map(one,jobs):print('KILLED MUTANT_'+name,flush=True)
