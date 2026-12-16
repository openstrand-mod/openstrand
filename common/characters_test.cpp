// Host test of the character table and the server rule grammar (characters.h).
// Mutants: CHAR_ID_REUSED, CHAR_KEY_CASE, CHAR_GUID_ORDER, CHAR_LIST_UNKNOWN_OK, CHAR_LIST_DUP, CHAR_SAM_REFUSED.
#include "characters.h"
#include <cstdio>
#include <cstring>
#include <set>
#define TEST_LABEL "characters"
#include "test_support.h"

using namespace characters;

static Rule parse(const char* t, bool* ok = nullptr, std::string* err = nullptr) {
    Rule r;
    std::string e;
    const bool good = parseRule(t, r, e);
    if (ok) *ok = good;
    if (err) *err = e;
    return r;
}

int main() {
    // ---- ids: 1..86 in order, unique keys, a golden list
    CHECK(count() == 86 && count() == IdCount);
    std::set<std::string> keys, paths, guids;
    for (std::size_t i = 0; i < count(); ++i) {
        const Body& b = at(i);
        CHECK(b.id == i + 1);
        CHECK(keys.insert(b.key).second);
        CHECK(paths.insert(b.path).second);
        CHECK(guids.insert(b.guid).second);
        for (const char* c = b.key; *c; ++c) CHECK((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_');
        CHECK(std::strncmp(b.path, "ds/entities/cinematics/demo_", 28) == 0 || std::strncmp(b.path, "ds/entities/cinematics/", 23) == 0);
        std::uint8_t g[16];
        CHECK(parseGuid(b.guid, g));
        CHECK(b.label && *b.label);
        CHECK(!b.offered || *b.path);  // offered implies a path
        CHECK(findById(b.id) == &b);
        CHECK(findByKey(b.key) == &b);
    }
    // The wire ids are the partner's: spot checks and a whole-list hash of "id:key;".
    struct Gold { std::uint8_t id; const char* key; };
    const Gold gold[] = {{1, "sam"}, {2, "porter"}, {3, "fragile"}, {4, "diehardman"}, {5, "cliff"}, {7, "deadman"}, {8, "heartman"},
                         {12, "higgs"}, {15, "sam_mule"}, {16, "fragile_suit"}, {24, "sam_child"}, {49, "bridget"}, {71, "demens"},
                         {80, "soldier_ww2"}, {86, "soldier_afghan"}};
    for (const Gold& g : gold) {
        const Body* b = findById(g.id);
        CHECK(b && std::strcmp(b->key, g.key) == 0);
    }
    std::uint64_t h = 1469598103934665603ull;
    for (std::size_t i = 0; i < count(); ++i) {
        std::string row = std::to_string(at(i).id) + ":" + at(i).key + ";";
        for (char c : row) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    }
    check_msg(h == 0x9a01167cf8917adbull, "the table's ids and keys match the golden list");
    CHECK(!findById(0) && !findById(87) && !findById(255));
    CHECK(sam().id == SamId && std::strcmp(sam().key, "sam") == 0);
    CHECK(at(9999).id == SamId);

    // ---- keys are case-insensitive; empty and unknown are not found
    CHECK(findByKey("FRAGILE_Suit") == findById(16));
    CHECK(findByKey("Sam") == findById(1));
    CHECK(!findByKey("") && !findByKey(nullptr) && !findByKey("fragil") && !findByKey("fragile_suitx") && !findByKey("nobody"));

    // ---- the offered list: what the tour proved (every body but the five that draw nothing and 86, not toured yet); the override is for tests
    clearOfferedOverride();
    CHECK(isOffered(SamId) && offeredCount() == count() - 6 && offeredAt(0).id == SamId && offeredAt(1).id == 2);
    CHECK(isOffered(2) && isOffered(16) && !isOffered(0) && !isOffered(200));
    for (std::uint8_t id : {20, 21, 38, 43, 45, 86}) CHECK(!isOffered(id));
    setOfferedOverride({16, 2, 3, 200});
    CHECK(isOffered(SamId) && isOffered(2) && isOffered(3) && isOffered(16) && !isOffered(4) && !isOffered(200));
    CHECK(offeredCount() == 4);
    CHECK(offeredAt(0).id == 1 && offeredAt(1).id == 2 && offeredAt(2).id == 3 && offeredAt(3).id == 16);
    CHECK(offeredAt(4).id == SamId);  // out of range
    clearOfferedOverride();
    CHECK(offeredCount() == count() - 6);

    // ---- flags
    CHECK(findById(1)->flags & kRecommended && findById(2)->flags & kRecommended && findById(16)->flags & kRecommended);
    int rec = 0;
    for (std::size_t i = 0; i < count(); ++i) rec += (at(i).flags & kRecommended) ? 1 : 0;
    CHECK(rec == 3);
    CHECK(findById(1)->flags & kSamSkeleton && !(findById(3)->flags & kSamSkeleton));

    // ---- GUID text parse: the first three groups little-endian
    std::uint8_t g[16];
    CHECK(parseGuid("336f4328-1381-4947-8e6d-7def29e654bd", g));
    const std::uint8_t want[16] = {0x28, 0x43, 0x6f, 0x33, 0x81, 0x13, 0x47, 0x49, 0x8e, 0x6d, 0x7d, 0xef, 0x29, 0xe6, 0x54, 0xbd};
    CHECK(std::memcmp(g, want, 16) == 0);
    CHECK(parseGuid("336F4328-1381-4947-8E6D-7DEF29E654BD", g) && std::memcmp(g, want, 16) == 0);
    CHECK(!parseGuid(nullptr, g) && !parseGuid("", g));
    CHECK(!parseGuid("336f4328-1381-4947-8e6d-7def29e654b", g));
    CHECK(!parseGuid("336f4328-1381-4947-8e6d-7def29e654bdd", g));
    CHECK(!parseGuid("336f43281381-4947-8e6d-7def29e654bd-", g));
    CHECK(!parseGuid("336f4328-1381-4947-8e6d-7def29e654bg", g));
    CHECK(!parseGuid("336f4328_1381_4947_8e6d_7def29e654bd", g));

    // ---- fit rows
    const Fit sf = fitFor(1), ff = fitFor(3), fs = fitFor(16), hm = fitFor(8), pt = fitFor(2), none = fitFor(0);
    CHECK(sf.pelvis_ratio == 1.0f && !sf.own_skeleton && sf.odra == kOdraShoulder && sf.porter_suit);
    CHECK(ff.own_skeleton && ff.odra == kOdraChest && ff.pelvis_ratio < 0.96f && ff.tag_height_mm < 0 && !ff.porter_suit);
    CHECK(fs.feet == kFeetOwn && fs.porter_suit && fs.leg_ratio == 0.990f);
    CHECK(hm.pelvis_ratio < 0.62f && hm.leg_ratio > 1.04f);
    CHECK(pt.cover == kCoverAll && pt.porter_suit && fitFor(65).cover == kCoverAll && fitFor(7).cover == 0);
    CHECK(fitFor(24).tag_height_mm < 0);
    // Deadman's bodies turn their arms out (his hands inside his torso, a tester's report); nobody else does
    for (std::uint8_t id : {7, 33, 34, 35, 36}) CHECK(fitFor(id).arm_spread_deg > 10.f && fitFor(id).arm_spread_deg < 20.f);
    CHECK(fitFor(1).arm_spread_deg == 0.f && fitFor(3).arm_spread_deg == 0.f && fitFor(4).arm_spread_deg == 0.f && none.arm_spread_deg == 0.f);
    CHECK(none.pelvis_ratio == 1.0f && !none.own_skeleton && none.cover == 0);

    // ---- the rule grammar
    bool ok;
    std::string err;
    Rule r = parse("", &ok);
    CHECK(ok && r.kind == Rule::Kind::All && formatRule(r) == "all");
    r = parse(" ALL ", &ok);
    CHECK(ok && r.kind == Rule::Kind::All);
    r = parse("Recommended", &ok);
    CHECK(ok && r.kind == Rule::Kind::Recommended && formatRule(r) == "recommended");
    r = parse("sam", &ok);
    CHECK(ok && r.kind == Rule::Kind::SamOnly && formatRule(r) == "sam");
    r = parse("SAM, sam", &ok);
    CHECK(ok && r.kind == Rule::Kind::SamOnly);
    r = parse("sam, Porter ,fragile_SUIT", &ok);
    CHECK(ok && r.kind == Rule::Kind::List && r.ids.size() == 3 && r.ids[0] == 1 && r.ids[1] == 2 && r.ids[2] == 16);
    CHECK(formatRule(r) == "sam,porter,fragile_suit");
    r = parse("porter,porter,PORTER,fragile", &ok);
    CHECK(ok && r.ids.size() == 2 && formatRule(r) == "porter,fragile");
    // round trip
    for (const char* t : {"all", "recommended", "sam", "porter", "fragile,porter", "sam,porter,fragile_suit"}) {
        Rule a = parse(t), b;
        std::string e;
        CHECK(parseRule(formatRule(a), b, e) && b.kind == a.kind && b.ids == a.ids);
    }
    // refusals name the key and leave the output alone
    Rule keep = parse("porter");
    for (const char* t : {"fragile,nobody", "nobody", "all,porter", "recommended,sam", "porter,,fragile", "porter,", ",porter", "fragil"}) {
        Rule out = keep;
        err.clear();
        CHECK(!parseRule(t, out, err));
        CHECK(!err.empty() && out.kind == keep.kind && out.ids == keep.ids);
    }
    parse("fragile,nobody,porter", &ok, &err);
    CHECK(!ok && err == "unknown character: nobody");
    parse("all,porter", &ok, &err);
    CHECK(!ok && err.find("all") != std::string::npos);

    // ---- allowed: Sam always; the rule otherwise
    for (const char* t : {"all", "recommended", "sam", "porter", "fragile", "sam,porter"}) CHECK(allowed(parse(t), SamId));
    CHECK(allowed(parse("porter"), 1) && allowed(parse("porter"), 2) && !allowed(parse("porter"), 3));
    CHECK(allowed(parse("all"), 86) && allowed(parse("all"), 3));
    CHECK(allowed(parse("recommended"), 2) && allowed(parse("recommended"), 16) && !allowed(parse("recommended"), 3));
    CHECK(!allowed(parse("sam"), 2) && allowed(parse("sam"), 1));
    CHECK(!allowed(parse("all"), 0) && !allowed(parse("all"), 87) && !allowed(parse("porter"), 0));
    CHECK(allowed(parse("fragile,porter"), 1));  // Sam is allowed although not listed

    // ---- the policy text
    CHECK(ruleText(parse("all")) == "Characters: players may appear as any offered character.");
    CHECK(ruleText(parse("sam")) == "Characters: everybody appears as Sam.");
    CHECK(ruleText(parse("recommended")).find("Porter") != std::string::npos && ruleText(parse("recommended")).find("Fragile (porter suit)") != std::string::npos);
    CHECK(ruleText(parse("sam,porter,fragile")) == "Characters: players may appear as: Sam, Porter, Fragile.");

    if (failures) return 1;
    std::puts("characters tests passed");
    return 0;
}
