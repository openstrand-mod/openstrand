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
      << ",\"native_emit_ready\":" << (sum.nativeEmitOn ? "true" : "false")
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
