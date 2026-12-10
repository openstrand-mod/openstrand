#include "rideprompt.h"
#include "../common/test_support.h"
using namespace mod::rideprompt;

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
    return failures ? 1 : 0;
}
