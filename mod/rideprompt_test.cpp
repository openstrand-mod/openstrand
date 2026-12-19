#include "rideprompt.h"
#include "fakexbox.h"
#include "discovery.h"
#include "gamelayout.h"
#include "../common/test_support.h"
#include <cmath>
#include <memory>
using namespace mod::rideprompt;

namespace {
// The local actor-backed follower (rideprompt.h localFollower): one fake truck entity and its GameActor, as the live
// promoted ydrive-201 follower had them (truck vtable 0x3e26790, local id 0x2000a), and every gate around it.
constexpr uint64_t TestBase=0x140000000, TestEntity=0x140100000, TestActor=0x140200000;
struct Rig {
    testsup::Memory mem;
    std::unique_ptr<mod::discovery::Sampler> sampler;
    Rig() {
        mem.put<uint64_t>(TestEntity, TestBase + mod::game::DSVehicleTruck::Vtable);
        mem.put<uint32_t>(TestEntity + mod::game::Entity::ActorId, 0x2000au);
        mem.put<uint64_t>(TestEntity + mod::game::VehicleEntity::Actor, TestActor);
        const double at[3] = {10, 20, 30};
        mem.put_bytes(TestEntity + mod::game::Entity::Position, at, sizeof at);
        const float rows[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        mem.put_bytes(TestEntity + mod::game::Entity::Rotation, rows, sizeof rows);
        mem.put<uint32_t>(TestActor + mod::game::GameActor::Id, 0x2000au);
        mem.put<uint64_t>(TestActor + mod::game::GameActor::EntityWeak,
                          TestEntity + mod::game::WeakPtrRTTITarget::Bias);
        sampler = std::make_unique<mod::discovery::Sampler>(mem.reader(), TestBase);
    }
    LocalRequest valid() const {
        LocalRequest q;
        q.applied = true; q.nativeEligible = true; q.saveBusy = false;
        q.porterRead = true; q.porter = {10, 20, 30}; q.canMove = true;
        q.player = 201; q.slotPresent = true; q.slotPlayer = 201; q.slotActive = true;
        q.slotKind = ds::Truck; q.displayKind = ds::Truck;
        q.copyPresent = true; q.copyActor = TestActor; q.copyEntity = TestEntity; q.copyUsed = false;
        return q;
    }
    void actorId(uint32_t v) {
        mem.put<uint32_t>(TestActor + mod::game::GameActor::Id, v);
        mem.put<uint32_t>(TestEntity + mod::game::Entity::ActorId, v);
    }
};

void localTargets() {
    Rig r;
    auto good = localFollower(*r.sampler, r.valid());
    CHECK(good.ok && good.blocker == LocalBlocker::None);
    CHECK(good.actor == 0x2000a && good.actorPtr == TestActor && good.entity == TestEntity && good.kind == ds::Truck);
    CHECK(std::fabs(good.distance) < 1e-9 && good.at[0] == 10 && good.at[2] == 30);

    auto holding = r.valid();
    holding.heldEntity = TestEntity;
    holding.nativeEligible = false;
    holding.saveBusy = true;
    holding.porter = {40, 20, 30};  // the next pose may already be outside boarding reach
    CHECK(localFollower(*r.sampler, holding).entity == TestEntity);
    holding.heldEntity += 0x100;
    CHECK(localFollower(*r.sampler, holding).blocker == LocalBlocker::HeldOther);

    // Every gate fails closed with its own blocker. Mixing the gates proves each one is checked, not one umbrella:
    // owner (another player's slot), eligibility, save, vehicle kind, the copy, the used bit.
    auto expect = [&](LocalBlocker want, const std::function<void(LocalRequest&)>& change) {
        auto q = r.valid(); change(q);
        auto got = localFollower(*r.sampler, q);
        CHECK(!got.ok); CHECK(got.blocker == want);
    };
    expect(LocalBlocker::NotApplied, [](LocalRequest& q) { q.applied = false; });
    expect(LocalBlocker::NotEligible, [](LocalRequest& q) { q.nativeEligible = false; });
    expect(LocalBlocker::SaveBusy, [](LocalRequest& q) { q.saveBusy = true; });
    expect(LocalBlocker::NotVehicle, [](LocalRequest& q) { q.displayKind = 9; });
    expect(LocalBlocker::NoSlot, [](LocalRequest& q) { q.slotPresent = false; });
    expect(LocalBlocker::WrongOwner, [](LocalRequest& q) { q.slotPlayer = 202; });   // mixed owner: another slot
    expect(LocalBlocker::WrongOwner, [](LocalRequest& q) { q.player = 0; });
    expect(LocalBlocker::SlotInactive, [](LocalRequest& q) { q.slotActive = false; });
    expect(LocalBlocker::KindMismatch, [](LocalRequest& q) { q.slotKind = ds::Motorbike; });
    expect(LocalBlocker::NoCopy, [](LocalRequest& q) { q.copyPresent = false; });
    expect(LocalBlocker::NoCopy, [](LocalRequest& q) { q.copyActor = 0; });
    expect(LocalBlocker::CopyUsed, [](LocalRequest& q) { q.copyUsed = true; });
    // Stale or reused entities: another class, and an actor whose weak pointer names another entity.
    r.mem.put<uint64_t>(TestEntity, TestBase + mod::game::DSVehicleMotorbike::Vtable);
    { auto got = localFollower(*r.sampler, r.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::EntityKind); }
    r.mem.put<uint64_t>(TestEntity, TestBase + mod::game::DSVehicleTruck::Vtable);
    r.mem.put<uint64_t>(TestActor + mod::game::GameActor::EntityWeak,
                        TestEntity + mod::game::WeakPtrRTTITarget::Bias + 4);
    { auto got = localFollower(*r.sampler, r.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::ActorOwnsOther); }
    r.mem.put<uint64_t>(TestActor + mod::game::GameActor::EntityWeak,
                        TestEntity + mod::game::WeakPtrRTTITarget::Bias);
    // Native-prompt false ids: the pooled display's sentinel, an id above 21 bits, and an id that differs from the
    // entity's own (the start could not then be matched to this vehicle). No remote or synthetic id survives.
    r.actorId(NoActor);
    { auto got = localFollower(*r.sampler, r.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::ActorInvalid); }
    r.actorId(0x200000u);
    { auto got = localFollower(*r.sampler, r.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::ActorInvalid); }
    r.actorId(0x2000au);
    r.mem.put<uint32_t>(TestEntity + mod::game::Entity::ActorId, 0x2000bu);
    { auto got = localFollower(*r.sampler, r.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::ActorMismatch); }
    r.mem.put<uint32_t>(TestEntity + mod::game::Entity::ActorId, 0x2000au);
    r.mem.put<uint64_t>(TestEntity + mod::game::VehicleEntity::Actor, 0);
    { auto got = localFollower(*r.sampler, r.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::BackrefMissing); }
    r.mem.put<uint64_t>(TestEntity + mod::game::VehicleEntity::Actor, TestActor);
    // Reach and boardable height (the follower's own place, not the display's).
    expect(LocalBlocker::Unreachable, [](LocalRequest& q) { q.porter = {100, 20, 30}; });
    expect(LocalBlocker::Height, [](LocalRequest& q) { q.porter = {10, 20, 100}; q.canMove = false; });
    // An unreadable pose is refused, never guessed from the display.
    Rig badPose;
    badPose.mem.deny(TestEntity + mod::game::Entity::Position, 24);
    { auto got = localFollower(*badPose.sampler, badPose.valid()); CHECK(!got.ok && got.blocker == LocalBlocker::PoseUnreadable); }
    CHECK(std::string(localBlockerName(LocalBlocker::WrongOwner)) != localBlockerName(LocalBlocker::None));
}

void interception() {
    // The native TryStart path stays gated by the offer: only the published local id is intercepted, once; any other
    // actor (the display sentinel, an id above 21 bits, another vehicle) passes through untouched, and a taken offer
    // cannot be used a second time. The mod itself never registers a driver here: a match only sets the passenger key.
    Offer o;
    const uint32_t local = 0x2000a;
    o.publish(local, 1000);
    CHECK(o.press(local, 1001));
    CHECK(o.take(local, 1001));
    o.publish(0, 1001);                       // the tick expires the offer after it takes the press
    CHECK(!o.press(local, 1002));             // no offer, no interception
    o.publish(local, 1003);
    CHECK(!o.press(NoActor, 1004));           // a pooled display body's sentinel
    CHECK(!o.press(0x200000u, 1004));         // above the 21-bit actor range
    CHECK(!o.press(0x2000bu, 1004));          // another vehicle's local id
    CHECK(o.press(local, 1004));
    CHECK(!o.take(0x2000bu, 1004));           // another actor cannot take the press
    CHECK(o.press(local, 1005));
    CHECK(o.take(local, 1005));
}
}

int main() {
    Offer offer;
    offer.publish(42, 100);
    CHECK(offer.lift(3, 5, 42, 100));
    CHECK(offer.lift(6, 5, 42, 100));
    CHECK(!offer.lift(4, 5, 42, 100));
    CHECK(!offer.lift(3, 6, 42, 100));
    CHECK(!offer.lift(3, 5, 41, 100));
    CHECK(!offer.press(41, 100));
    CHECK(!offer.press(42, 99));
    CHECK(!offer.lift(3, 5, 42, 100 + FreshMs + 1));
    CHECK(offer.press(42, 103));
    CHECK(offer.take(42, 115));
    CHECK(!offer.take(42, 115));
    CHECK(offer.press(42, 116));
    offer.publish(43, 120);
    CHECK(!offer.take(43, 122));
    CHECK(!offer.press(42, 122));
    CHECK(offer.press(43, 122));
    offer.publish(0, 122);
    CHECK(!offer.take(43, 122));
    offer.publish(NoActor, 122);
    CHECK(!offer.press(NoActor, 122));
    // why(): the diagnostic names the same match result the hooks record. The mutant RIDEPROMPT_WHY (always None) dies here.
    offer.publish(42, 100);
    CHECK(offer.why(42, 100) == Mismatch::None);
    CHECK(offer.why(41, 100) == Mismatch::OtherActor);
    CHECK(offer.why(0, 100) == Mismatch::InvalidActor);
    CHECK(offer.why(NoActor, 100) == Mismatch::InvalidActor);
    CHECK(offer.why(42, 100 + FreshMs + 1) == Mismatch::Stale);
    offer.publish(0, 100);
    CHECK(offer.why(42, 100) == Mismatch::NoOffer);
    CHECK(std::string(mismatchName(Mismatch::Stale)) == "stale offer");
    // The counters record the hooks' calls and never change a decision.
    offer.publish(7, 200);
    const auto iconsBefore = offer.diagnostics().icons.load();
    const auto rideBefore = offer.diagnostics().rideIcons.load();
    CHECK(offer.lift(3, 5, 7, 200));
    CHECK(!offer.lift(4, 5, 7, 200));   // a non-ride slot can never lift
    CHECK(offer.diagnostics().icons.load() == iconsBefore + 2);
    CHECK(offer.diagnostics().rideIcons.load() == rideBefore + 1);
    CHECK(offer.diagnostics().iconMatches.load() >= 1);
    CHECK(offer.press(7, 200));
    CHECK(offer.diagnostics().startsPressed.load() >= 1);
    CHECK(offer.diagnostics().startActor.load() == 7);
    CHECK(offer.take(7, 200));
    CHECK(offer.diagnostics().takeHits.load() >= 1);
    // What an entity's actor id is: a pooled display body (the game's no-actor id) is not a prompt target, a real
    // vehicle's live id is, and an unread or out-of-range value is never guessed into either.
    CHECK(backing(42, true) == Backing::Native);
    CHECK(backing(1, true) == Backing::Native);
    CHECK(backing(NoActor - 1, true) == Backing::Native);
    CHECK(backing(NoActor, true) == Backing::Display);
    CHECK(backing(0, true) == Backing::None);
    CHECK(backing(42, false) == Backing::Unreadable);
    CHECK(backing(NoActor + 1, true) == Backing::Unreadable);
    CHECK(std::string(backingName(Backing::Display)) == "display");
    CHECK(std::string(backingName(Backing::Native)) == "native");
    localTargets();
    interception();
    {   // the Xbox app's build: the table passes on an image laid out so (the provider and start through the vtable's same slots), the
        // pinned bytes there do not
        auto img=std::make_unique<mod::fakexbox::Image>();img->put(pinTable());
        const auto why=mod::codepins::check(img->sampler,pinTable());
        if(!why.empty())std::fprintf(stderr,"xbox rideprompt: %s\n",why.c_str());
        CHECK(why.empty());
        auto steam=std::make_unique<mod::fakexbox::Image>();
        for(auto p:pinTable()){p.builds.clear();steam->put(p);}
        CHECK(!mod::codepins::check(steam->sampler,pinTable()).empty());
    }
    return failures ? 1 : 0;
}
