#pragma once
// [inf] Pure BT arbitration on authority::Table's claims/epochs, not a native perception emulation.
// Numbers are policy, NOT extracted game constants. See research/bt-multi-sam.md: exact breath bits and scan
// causality remain unknown. Gazer noise reach: breath 12 m (crouched 6), movement 20 m per m/s (crouched half),
// vehicle 80 m. Movement below 0.1 m/s is still. Reach caps at 80 m. Scanning adds no noise until established.
// Interest = 80-distance, positive only inside audible reach; the nearest audible Sam wins.
// Hunters/catchers use 80 m reach for any able Sam. Table sees distance = 80-interest; its 8 point margin,
// 1500 ms hold, 2500 ms minimum keep, 3000 ms stale and decaying hit threat stay unchanged (authority.h).
// All silent: its holder is kept while it speaks; an unheld or silent one is the nearest able Sam's. Explicit grab pins survive missing telemetry until releaseGrab.
#include "authority.h"
#include "bt_identity.h"
namespace mod::bt_authority {
struct Observation {
    uint64_t player=0;authority::Vec3 place{};double speed=0;
    bool crouched=false,breathHeld=false,odradekScanning=false,inVehicle=false,able=true,caught=false;
};
double interest(bt_identity::Kind,const authority::Vec3& bt,const Observation&);
class Table {
public:
    Table():table_(own_){}
    // A facade over a table that other members share (the runtime's trapAuth): the BT keys live beside the trap and world keys.
    explicit Table(authority::Table& shared):table_(shared){}
    Table(const Table&)=delete;Table& operator=(const Table&)=delete;
    bool track(uint64_t key,uint64_t owner,uint64_t now);
    // Observations are scoped to THIS BT: caught means this BT's committed grab/struggle/drag victim.
    authority::Why decide(uint64_t key,bt_identity::Kind,const authority::Vec3& place,
        const std::vector<Observation>&,uint64_t self,uint64_t now);
    // Release only on an explicit native grab-end event; absence of telemetry does not release a victim.
    void releaseGrab(uint64_t key);
    void heard(uint64_t key,uint64_t from,uint8_t epoch,uint64_t now);
    void threat(uint64_t key,uint64_t player,double points,uint64_t now){table_.threat(key,player,points,now);}
    const authority::Table& claims() const {return table_;}
    bool grabbed(uint64_t key) const {return grabs_.count(key)!=0;}
    uint64_t of(uint64_t key) const {return table_.of(key);}
    const authority::Entry* find(uint64_t key) const {return table_.find(key);}
    void keep(const std::set<uint64_t>&);
private:
    authority::Table own_;authority::Table& table_;std::map<uint64_t,uint64_t> grabs_;
};
}
