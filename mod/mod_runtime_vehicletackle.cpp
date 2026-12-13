#include "runtime.h"
#include "runtime_vehicletackle.h"
#include <cmath>
#include <iomanip>
#include <sstream>

namespace mod_runtime {

void Runtime::vehicleTackleUntrack(uint64_t player) {
    mod::vehicletackle::bridgeUntrackVehicle(player);
}

void Runtime::vehicleTackleReset(const char* why) {
    mod::vehicletackle::resetBridge();
    if (why && config.puppetProbe) {
        note((std::string("VEHICLE-TACKLE reset: ") + why + "\n").c_str());
    }
}

void Runtime::tickVehicleTackle(uint64_t now) {
    namespace vt = mod::vehicletackle;
    auto& st = *vehicleTackleState;
    const double nowMs = vt::clockMs();

    if (!config.vehicleDrive || !config.othersVehicles || !sampler || !config.gameThread) {
        vt::bridgeSetWorld(0, false, nowMs);
        return;
    }

    if (!st.pinsTried) {
        st.pinsTried = true;
        st.pinsWhy = vt::verify(*sampler);
        st.pinsOk = st.pinsWhy.empty();
        if (config.puppetProbe || config.vehicleDriveApply || config.hostile) {
            note((st.pinsOk
                      ? std::string("VEHICLE-TACKLE static pins verified; native emit disabled (") +
                            vt::nativeEmitBlockedReason() + ")\n"
                      : "VEHICLE-TACKLE static pins mismatch: " + st.pinsWhy + "\n")
                     .c_str());
        }
    }

    if (config.vehicleDriveApply && !st.samTried) {
        st.samTried = true;
        st.samOn = vt::installSamFilter(sampler->base, st.samWhy);
        note((st.samOn ? std::string("VEHICLE-TACKLE samdamage filter installed (local victim authority)\n")
                       : "VEHICLE-TACKLE samdamage filter off: " + st.samWhy + "\n")
                 .c_str());
    }

    const auto anchor = anchorNow();
    const bool online = crowd && crowd->client().online();
    vt::bridgeSetWorld(anchor.entity, online, nowMs);

    mod::hostiledmg::Facts facts;
    bool hostileOn = false;
    if (jobGlue && config.hostile) {
        const auto h = jobGlue->hostile();
        hostileOn = h.optedIn && h.hostileRun;
        facts.optedIn = h.optedIn;
        facts.hostileRun = h.hostileRun;
        facts.running = h.running;
        facts.inWorld = h.inWorld;
        facts.down = h.down;
        facts.safeZone = h.safeZone;
        facts.level = h.damage;
        facts.hitCap = h.hitCap;
        facts.budget = h.budget;
    }
    st.hostileOn = hostileOn;
    vt::bridgeSetSamContext(online, anchor.entity, hostileOn, facts, config.puppetProbe);

    if (config.puppetProbe) {
        for (const auto& obs : vt::bridgeTakeObserved()) {
            std::ostringstream o;
            o << "VEHICLE-TACKLE samdamage sam=0x" << std::hex << obs.sam << " attacker=0x" << obs.attacker
              << " ref=0x" << obs.ref << " ctx=0x" << obs.ctx << std::dec << " matched=" << obs.matchedVehicleId
              << " readable=" << (obs.readable ? 1 : 0) << " amount=" << std::fixed << std::setprecision(1)
              << obs.amount << " applied=" << obs.appliedAmount
              << " verdict=" << (obs.verdict == mod::samdamage::Verdict::drop ? "drop" : "keep") << "\n";
            note(o.str().c_str());
        }
    } else {
        (void)vt::bridgeTakeObserved();
    }

    // The one-shot acceptance observer's report: the first readable MsgDamage whose attacker resolved to the armed
    // vehicle. It is read-only and never changes a verdict.
    if (const auto acc = vt::bridgeTakeAcceptance(); acc.seen) {
        std::ostringstream o;
        o << "VEHICLE-TACKLE accept vehicle=" << acc.vehicleId << " entity=0x" << std::hex << acc.vehicleEntity
          << " attacker=0x" << acc.attacker << " ref=0x" << acc.ref << " ctx=0x" << acc.ctx << std::dec
          << " amount=" << std::fixed << std::setprecision(1) << acc.amount
          << " applied=" << acc.appliedAmount << " verdict="
          << (acc.verdict == mod::samdamage::Verdict::drop ? "drop" : "keep") << " capped=" << (acc.capped ? 1 : 0)
          << " hit=" << acc.hit[0] << "," << acc.hit[1] << "," << acc.hit[2] << "\n";
        note(o.str().c_str());
    }

    if (!online || !anchor.entity) return;

    const bool applyReady = config.vehicleDriveApply && parkedApi && driveApi;
    if (applyReady) {
        const auto copies = parkedApi->copies();
        const bool localOk = anchor.pose.available;
        const auto localT = localOk ? mod::puppet::transform(anchor.pose) : mod::puppet::Transform{};
        const bool localOnFoot = !localVehicle.riding && !rider.riding() && !cache.local.vehicle;
        const bool carried = rider.riding();
        const bool gameBlocked = inEvent || cache.gated || photoGuard.paused();
        const auto reader = vt::liveReader();

        for (const auto& [playerId, d] : driveSlots) {
            const auto cp = copies.find("ydrive-" + std::to_string(playerId));
            const uint64_t entity = cp != copies.end() ? cp->second.entity : 0;
            if (playerId == 0 || d.handle <= 0 || !entity || !driveApi->alive(entity, d.kind)) {
                vt::bridgeUntrackVehicle(playerId);
                continue;
            }
            const auto snap = vt::readVehicle(reader, sampler->base, entity, d.kind);
            if (snap.valid && !snap.unmannedOrNpc) {
                vt::bridgeUntrackVehicle(playerId);
                continue;
            }
            const bool hasMuleSlot = snap.valid && snap.slotMuleNonZero && d.kind == ds::Truck;
            if (!vt::bridgeSyncVehicle(playerId, entity, d.kind, true, hasMuleSlot, nowMs)) continue;

            const auto pose = driveApi->pose(entity);
            const auto body = driveApi->body(d.handle);
            double speedKmh = 0.0;
            float signedSpeedKmh = 0.0f;
            if (body) {
                const double vx = body->vel[0], vy = body->vel[1], vz = body->vel[2];
                speedKmh = std::sqrt(vx * vx + vy * vy + vz * vz) * 3.6;
                if (pose) {
                    const double fwdDot = vx * pose->rotation[3] + vy * pose->rotation[4] + vz * pose->rotation[5];
                    signedSpeedKmh = float(fwdDot * 3.6);
                }
            }
            if (snap.valid && snap.havePhysicsSpeed) {
                speedKmh = std::fabs(double(snap.physicsSpeedKmh));
                if (!body) signedSpeedKmh = snap.physicsSpeedKmh;
            }

            vt::EvalIn ev;
            ev.gameThread = true;
            ev.online = online;
            ev.porterEntity = anchor.entity;
            ev.featureOn = true;
            ev.hostileOn = hostileOn;
            ev.facts = facts;
            ev.vehicleId = playerId;
            ev.entity = entity;
            ev.kind = d.kind;
            ev.hasMuleSlot = hasMuleSlot;
            ev.tackleFlagBlocked = snap.valid && snap.tackleFlagBlocked;
            ev.localOk = localOk && pose.has_value();
            ev.localOnFoot = localOnFoot;
            ev.carried = carried;
            ev.gameBlocked = gameBlocked;
            ev.samRoot = localT.position;
            if (pose) {
                ev.vehiclePos = pose->position;
                ev.vehicleRows = pose->rotation;
            }
            ev.speedKmh = speedKmh;
            ev.signedSpeedKmh = signedSpeedKmh;
            ev.directAdapterVerified = false;
            ev.bracketAdapterVerified = false;
            ev.nowMs = nowMs;
            (void)vt::bridgeEvaluate(ev);
        }
    }

    vt::bridgePruneStale(nowMs);

    if (config.puppetProbe && now >= st.notedAt + 30000) {
        const auto sum = vt::bridgeSummary();
        const auto& s = sum.stats;
        if (s.wouldEmit || s.samMatched || s.samDropped || s.samCapped || s.invalidRefused || s.staleRefused) {
            st.notedAt = now;
            std::ostringstream o;
            o << "VEHICLE-TACKLE tracked=" << sum.tracked << " limiters=" << sum.limiters
              << " pins_ok=" << (st.pinsOk ? 1 : 0) << " sam_filter=" << (sum.samFilterOn ? 1 : 0)
              << " native_emit=" << (sum.nativeEmitOn ? 1 : 0) << " eval=" << s.evaluated
              << " would_emit=" << s.wouldEmit << " emitted=" << s.emitted
              << " sam_matched=" << s.samMatched << " sam_capped=" << s.samCapped
              << " sam_dropped=" << s.samDropped << " sam_holdoff=" << s.samHoldOffDropped
              << " invalid=" << s.invalidRefused << " stale=" << s.staleRefused
              << " last=" << vt::blockName(s.lastBlock) << "\n";
            note(o.str().c_str());
        }
    }
}

void Runtime::runVehicleTackle(const std::string& line, bool gameContext, uint64_t now) {
    namespace vt = mod::vehicletackle;
    auto& st = *vehicleTackleState;
    (void)now;

    const auto cmd = vt::parseLabCommand(line, mod::runStamp());
    if (!cmd.ok) {
        note("VEHICLE-TACKLE refused: expected vehicletackle arm|fire ID [STAMP] or status|reset [STAMP]\n");
        return;
    }
    const uint64_t vehicleId = cmd.vehicleId;

#ifdef COOP_RELEASE
    note("VEHICLE-TACKLE refused: lab only (release build)\n");
    return;
#else
    if (!config.puppetProbe) {
        note("VEHICLE-TACKLE refused: needs puppet_probe (the lab's command files)\n");
        return;
    }

    if (!gameContext) {
        note("VEHICLE-TACKLE refused: not on the game thread\n");
        return;
    }
    if (!sampler) {
        note("VEHICLE-TACKLE refused: no sampler\n");
        return;
    }

    if (cmd.kind == vt::LabCommandKind::Status) {
        const auto sum = vt::bridgeSummary();
        const auto& s = sum.stats;
        std::ostringstream o;
        o << "VEHICLE-TACKLE status abi=" << (sum.abiResolved ? "resolved" : "unresolved")
          << " acceptance=" << vt::acceptanceStateName(sum.acceptance)
          << " acceptance_proven=" << (sum.acceptanceProven ? 1 : 0)
          << " native_emit=" << (sum.nativeEmitOn ? "on" : "off")
          << " one_shot=" << (st.oneShotUsed ? "used" : "unused")
          << " one_shot_vehicle=" << st.oneShotVehicle
          << " pins=" << (st.pinsOk ? "ok" : (st.pinsTried ? "mismatch" : "unchecked"))
          << " tracked=" << sum.tracked << " limiters=" << sum.limiters
          << " accept_armed=" << s.acceptArmed << " accept_seen=" << s.acceptSeen
          << " accept_refused=" << s.acceptRefused << "\n";
        note(o.str().c_str());
        return;
    }
    if (cmd.kind == vt::LabCommandKind::Reset) {
        vt::bridgeDisarmAcceptance();
        st.oneShotUsed = false;
        st.oneShotVehicle = 0;
        note("VEHICLE-TACKLE reset\n");
        return;
    }

    // The same once-per-image pin check the tick performs; the bracket ABI may not be called on a different build.
    if (!st.pinsTried) {
        st.pinsTried = true;
        st.pinsWhy = vt::verify(*sampler);
        st.pinsOk = st.pinsWhy.empty();
    }
    if (!st.pinsOk) {
        note(("VEHICLE-TACKLE refused: static pins differ: " + st.pinsWhy + "\n").c_str());
        return;
    }
    // Victim authority: the local Sam MsgDamage filter must be installed, so a delivered tackle is capped and
    // refused outside hostile mode rather than landing raw.
    if (!vt::samFilterInstalled()) {
        note("VEHICLE-TACKLE refused: the local Sam damage filter is not installed (vehicle_drive_apply)\n");
        return;
    }

    const auto tv = vt::bridgeFindTracked(vehicleId);
    if (!tv.found) {
        note("VEHICLE-TACKLE refused: vehicle is not tracked by the victim filter\n");
        return;
    }
    const auto anchor = anchorNow();
    const bool online = crowd && crowd->client().online();

    vt::AcceptanceArm arm;
    arm.enabled = true;
    arm.gameThread = gameContext;
    arm.pinned = st.pinsOk;
    arm.online = online;
    arm.porterEntity = anchor.entity;
    arm.vehicleId = vehicleId;
    arm.vehicleEntity = tv.entity;
    arm.tracked = tv.found;
    arm.remoteDriven = tv.remoteDriven;
    arm.expectedAttack = vt::attackForPath(vt::Path::Bracket, tv.hasMuleSlot);
    const auto armed = vt::bridgeArmAcceptance(arm);
    if (armed != vt::AcceptanceRefusal::None && armed != vt::AcceptanceRefusal::AlreadyArmed) {
        note((std::string("VEHICLE-TACKLE refused: acceptance observer ") + vt::acceptanceRefusalName(armed) + "\n").c_str());
        return;
    }
    if (cmd.kind == vt::LabCommandKind::Arm) {
        std::ostringstream o;
        o << "VEHICLE-TACKLE acceptance armed vehicle=" << vehicleId << " entity=0x" << std::hex << tv.entity << std::dec
          << " attack=0x" << std::hex << arm.expectedAttack << std::dec << "\n";
        note(o.str().c_str());
        return;
    }

    // fire: one explicit bracket call. The direct 0x29934e0 path stays disabled.
    const auto reader = vt::liveReader();
    const auto snap = vt::readVehicle(reader, sampler->base, tv.entity, tv.kind);
    vt::BracketEmitInput bi;
    bi.releaseBuild = false;
    bi.labEnabled = config.puppetProbe;
    bi.gameThread = gameContext;
    bi.pinned = st.pinsOk;
    bi.alreadyUsed = st.oneShotUsed;
    bi.tracked = tv.found;
    // NoActor only: the emitter must take the +0xa00/0x158 branch and must not write a driver id into a slot owner.
    bi.remoteDriven = tv.remoteDriven && snap.valid && snap.unmannedOrNpc;
    bi.tackleFlagBlocked = snap.valid && snap.tackleFlagBlocked;
    bi.rideStateKnown = snap.valid;
    bi.rideState = snap.rideState;
    bi.speedKnown = snap.valid && snap.havePhysicsSpeed;
    bi.speedKmh = snap.valid && snap.havePhysicsSpeed ? std::fabs(double(snap.physicsSpeedKmh)) : 0.0;
    bi.playerSlotReady = snap.valid && snap.slotPlayerNonZero;
    const auto plan = vt::planBracketEmit(bi);
    if (!plan.allow) {
        note((std::string("VEHICLE-TACKLE fire refused: ") + vt::bracketAbortName(plan.abort) + "\n").c_str());
        return;
    }

    // One shot even when the call itself fails: a second `fire` must not repeat the native write.
    st.oneShotUsed = true;
    st.oneShotVehicle = vehicleId;
    std::string why;
    const bool ok = vt::invokeBracketEmitOnce(*sampler, tv.entity, plan, why);
    std::ostringstream o;
    o << "VEHICLE-TACKLE fire vehicle=" << vehicleId << " entity=0x" << std::hex << tv.entity << std::dec
      << " speed=" << std::fixed << std::setprecision(1) << bi.speedKmh
      << " capped=" << (plan.writeSpeed ? 1 : 0) << " result=" << (ok ? "called" : "refused");
    if (!ok) o << " why=" << why;
    o << "\n";
    note(o.str().c_str());
#endif
}

std::string Runtime::vehicleTackleStatusJson() const {
    namespace vt = mod::vehicletackle;
    const auto& st = *vehicleTackleState;
    const auto sum = vt::bridgeSummary();
    const auto& s = sum.stats;
    std::ostringstream o;
    o << "{\"on\":" << ((config.vehicleDrive && config.othersVehicles) ? "true" : "false")
      << ",\"apply\":" << (config.vehicleDriveApply ? "true" : "false")
      << ",\"hostile_on\":" << (st.hostileOn ? "true" : "false")
      << ",\"pins_ok\":" << (st.pinsOk ? "true" : "false")
      << ",\"sam_filter_on\":" << (sum.samFilterOn ? "true" : "false")
      << ",\"native_abi_resolved\":" << (sum.abiResolved ? "true" : "false")
      << ",\"native_emit_ready\":" << (sum.nativeEmitOn ? "true" : "false")
      << ",\"native_acceptance_proven\":" << (sum.acceptanceProven ? "true" : "false")
      << ",\"acceptance_state\":\"" << vt::acceptanceStateName(sum.acceptance) << "\""
      << ",\"one_shot_used\":" << (st.oneShotUsed ? "true" : "false")
      << ",\"one_shot_vehicle\":" << st.oneShotVehicle
      << ",\"accept_armed\":" << s.acceptArmed
      << ",\"accept_seen\":" << s.acceptSeen
      << ",\"accept_refused\":" << s.acceptRefused
      << ",\"tracked\":" << sum.tracked
      << ",\"limiters\":" << sum.limiters
      << ",\"world_epoch\":" << sum.worldEpoch
      << ",\"evaluated\":" << s.evaluated
      << ",\"would_emit\":" << s.wouldEmit
      << ",\"emitted\":" << s.emitted
      << ",\"sam_seen\":" << s.samSeen
      << ",\"sam_matched\":" << s.samMatched
      << ",\"sam_kept_own\":" << s.samKeptOwn
      << ",\"sam_capped\":" << s.samCapped
      << ",\"sam_dropped\":" << s.samDropped
      << ",\"sam_holdoff_dropped\":" << s.samHoldOffDropped
      << ",\"invalid_refused\":" << s.invalidRefused
      << ",\"stale_refused\":" << s.staleRefused
      << ",\"ownership_clears\":" << s.ownershipClears
      << ",\"resets\":" << s.resets
      << ",\"last_block\":\"" << vt::blockName(s.lastBlock) << "\"}";
    return o.str();
}

}  // namespace mod_runtime
