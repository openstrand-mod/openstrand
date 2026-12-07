// Game-free test of mod::FeatureState (featurestate.h): the state is made once, on first use, default-constructed; every
// use after that is the same object, from a const owner too; it goes with its owner, and an unused one is never made.
#define TEST_LABEL "featurestate"
#include "../common/test_support.h"
#include "featurestate.h"

namespace {
int made = 0, gone = 0;
struct State { int value = 7; State() { ++made; } ~State() { ++gone; } };
struct Owner { mod::FeatureState<State> s; int read() const { return s->value; } };
}  // namespace

int main() {
    {
        Owner o;
        CHECK(made == 0);                      // nothing until it is used
        CHECK(o.read() == 7 && made == 1);     // default-constructed on first use, through a const owner
        o.s->value = 9;
        CHECK((*o.s).value == 9 && o.read() == 9 && made == 1);   // the same object every time
    }
    CHECK(gone == 1);                          // gone with its owner
    { Owner unused; }
    CHECK(made == 1 && gone == 1);             // never made, never deleted
    if (!failures) std::puts("featurestate: made once on first use, kept, gone with its owner passed");
    return failures ? 1 : 0;
}
