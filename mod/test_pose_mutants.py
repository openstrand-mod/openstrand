"""Each broken pose-exchange protection must fail its own host oracle (exit 1, 'oracle' on stderr), never crash."""
from pathlib import Path
import subprocess
import mutants as runner
import tempfile
ROOT = Path(__file__).resolve().parent
SOURCES = ['pose.cpp', 'providers.cpp', 'discovery.cpp', '../core/core.cpp']
P = 'pose.cpp'
V = 'providers.cpp'
D = 'discovery.cpp'
L = 'localplayer.h'   # the one local-player resolver every reader uses
mutants = [
 # (mutant name, test to run, [(file, before, after)])
 ('axes not swapped', 'convert_axes', [(V, 's.position={p.position[0],p.position[2],p.position[1]};', 's.position={p.position[0],p.position[1],p.position[2]};')]),
 ('yaw from the right-vector row', 'yaw_live', [(V, 'yawFromForward(p.rotation[3],p.rotation[4],previousYaw)', 'yawFromForward(p.rotation[0],p.rotation[1],previousYaw)')]),
 ('yaw sign flipped', 'yaw_live', [(V, 'return std::atan2(fx,fy);', 'return std::atan2(-fx,fy);')]),
 ('yaw sign flipped (axes)', 'yaw_axes', [(V, 'return std::atan2(fx,fy);', 'return std::atan2(-fx,fy);')]),
 ('yaw as map heading', 'yaw_matches_velocity', [(V, 'return std::atan2(fx,fy);', 'return std::atan2(fy,fx);')]),
 ('yaw degenerate keeps nothing', 'yaw_axes', [(V, 'if(!(std::hypot(fx,fy)>1e-3)) return previous;', '')]),
 ('gate always false', 'gate', [('providers.h', 'return !available_;', 'return false;')]),
 ('velocity not clamped', 'velocity_clamp', [(V, 'double scale=speed>MaxSpeed?MaxSpeed/speed:1.;', 'double scale=1.;')]),
 ('velocity gap ignored', 'velocity_gap', [(V, 'us-t_<=MaxGapUs', 'true')]),
 ('velocity jump ignored', 'velocity_jump', [(V, 'if(d>JumpMetres) m.teleport=true;', '')]),
 ('velocity from the first sample', 'velocity_basic', [(V, 'if(!have_ || us>t_) {have_=true;t_=us;p_=position;}', 'if(!have_) {have_=true;t_=us;p_=position;}')]),
 ('teleport flag dropped', 'provider_flow', [(V, 'if(motion.teleport) s.flags|=ds::Teleport;', '')]),
 ('self_tick catches up', 'self_tick_no_catch_up', [('timing.h', 'deadline=nextDeadline(deadline,now,period);return true;', 'deadline+=period;return true;')]),
 ('self_tick wrong period', 'self_tick_rate', [('timing.h', 'explicit FixedRate(uint64_t us):period(us) {}', 'explicit FixedRate(uint64_t us):period(us/2) {}')]),
 ('presence not rate limited', 'presence_rate', [(V, 'if(started_ && (us<last_ || us-last_<PeriodUs)) return false;', '')]),
 ('presence not size bounded', 'presence_cap', [(V, 'if(!budget_.append(text.size()))', 'if(false)')]),
 ('presence keeps writing after failure', 'presence_write_failure', [(V, 'if(!write_(text)) {stopped_=true;', 'if(!write_(text)) {stopped_=false;')]),
 ('manager null accepted', 'pose_manager_null', [(L, 'if(!pointerLike(l.manager)){l.manager=0;l.reason="manager null";return l;}', '')]),
 ('selection record followed', 'pose_slow_selection', [(L, 'if(!read(s,l.manager+g::PlayerManager::Count,count)', 'int32_t sel[4]{};if(!s.read(s.base+g::PlayerManager::Selection,sel,16)||sel[1]!=1||sel[2]!=2||sel[3]!=0)count=0;else if(!read(s,l.manager+g::PlayerManager::Count,count)')]),
 ('cached pick read', 'pose_cached_pick_ignored', [(L, 'l.slot=l.list+8ull*uint32_t(i);l.record=p;break;', 'l.slot=l.manager+g::PlayerManager::Cached+16;read(s,l.slot,l.record);break;')]),
 ('missing player 0 accepted', 'pose_player_null', [(L, 'if(!l.record){l.reason="no player 0";return l;}', '')]),
 ('any player number accepted', 'pose_no_player_0', [(L, 'if(number!=0)continue;', '')]),
 ('first entry taken', 'pose_number_picks_entry', [(L, 'if(number!=0)continue;', 'if(number!=0){l.slot=l.list;l.record=p;break;}')]),
 ('bad entry ends the walk', 'pose_bad_entry_skipped', [(L, '||!pointerLike(p)||!read(s,p+g::Player::Number,number))continue;', '||!pointerLike(p)||!read(s,p+g::Player::Number,number))break;')]),
 ('player cap removed', 'pose_list_cap', [(L, 'count<1||count>MaxPlayers', 'count<1')]),
 ('empty list accepted', 'pose_list_cap', [(L, 'count<1||count>MaxPlayers', 'count>MaxPlayers')]),
 ('list null accepted', 'pose_list_null', [(L, '||!pointerLike(l.list)){', '){')]),
 ('entity null accepted', 'pose_entity_null', [(P, 'if(!entity) return fail("entity null");', '')]),
 ('non-finite position accepted', 'pose_nonfinite_position', [(P, 'for(double v:p.position) if(!std::isfinite(v)) return fail("non-finite pose");', '')]),
 ('non-finite rotation accepted', 'pose_nonfinite_rotation', [(P, 'for(float v:p.rotation) if(!std::isfinite(v)) return fail("non-finite pose");', '')]),
 ('local-human flags unchecked', 'pose_not_human', [(P, 'if(human[0]!=1||human[1]!=0) return fail("not local human");', '')]),
 ('only the first human byte checked', 'pose_not_human', [(P, 'human[0]!=1||human[1]!=0', 'human[0]!=1')]),
 ('unreadable pose accepted', 'pose_unreadable', [(P, 'if(!s.read(entity+g::Entity::Rotation,p.rotation.data(),36)) return fail("pose unreadable");', 's.read(entity+g::Entity::Rotation,p.rotation.data(),36);')]),
 ('coherence recheck removed', 'pose_incoherent_entity', [(P, 'if(!localplayer::same(s,local)) return fail("incoherent chain");', '')]),
 ('entity recheck removed', 'pose_incoherent_entity', [(L, '&&read(s,l.record+g::Player::Entity,entity)&&(pointerLike(entity)?entity:0)==l.entity', '')]),
 ('player recheck removed', 'pose_incoherent_player', [(L, '&&read(s,l.slot,record)&&record==l.record', '')]),
 ('list recheck removed', 'pose_incoherent_list', [(L, '&&read(s,l.manager+g::PlayerManager::Players,list)&&list==l.list', '')]),
 ('manager recheck removed', 'pose_incoherent_manager', [(L, 'read(s,s.base+g::PlayerManager::Slot,manager)&&manager==l.manager', 'true')]),
 ('torn copies accepted', 'pose_torn', [(D, '||std::memcmp(x,y,n)!=0', '')]),
]
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    # Sources are copied so a mutated header is seen by every translation unit.
    def one(job):
        index, (name, test, edits) = job
        work = tmp/f'w{index}'
        (work/'core').mkdir(parents=True)
        (work/'mod').mkdir()
        for f in list(ROOT.glob('*.h'))+list(ROOT.glob('*.cpp')):
            (work/'mod'/f.name).write_text(f.read_text())
        for f in (ROOT.parent/'core').glob('*'):
            if f.suffix in ('.h', '.cpp'):
                (work/'core'/f.name).write_text(f.read_text())
        (work/'common').mkdir()
        for f in (ROOT.parent/'common').glob('*.h'):
            (work/'common'/f.name).write_text(f.read_text())
        (work/'dist').mkdir()
        (work/'dist'/'sha256.h').write_text((ROOT.parent/'dist'/'sha256.h').read_text())   # image.h's code hash
        for file, before, after in edits:
            path = work/'mod'/file if not file.startswith('..') else work/'core'/Path(file).name
            text = path.read_text()
            assert before in text, (name, file, before)
            path.write_text(text.replace(before, after, 1))
        exe = work/'mutant'
        subprocess.run(['g++', '-std=c++17', '-O1', '-pthread', '-DDS_TESTING', str(work/'mod'/'pose_test.cpp'), str(work/'mod'/'pose.cpp'),
                        str(work/'mod'/'providers.cpp'), str(work/'mod'/'discovery.cpp'), str(work/'core'/'core.cpp'), '-o', str(exe)],
                       check=True, capture_output=True)
        result = subprocess.run([str(exe), test], text=True, capture_output=True, timeout=120)
        assert result.returncode == 1 and 'oracle' in result.stderr, (name, test, result.returncode, result.stderr)
        return name, result.stderr.strip()
    for name, oracle in runner.parallel(one, list(enumerate(mutants))):
        print('KILLED pose mutant', name, '->', oracle)
    print('all', len(mutants), 'pose mutants killed')
