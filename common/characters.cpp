// The character table (characters.h). Credit: rows ported with permission from TrollTaylor/stranded-together@781ee2a
// (native/mod/body_table.cpp, body_fit.hpp); the `offered` flags and the fit seeds are ours to set from our own tours.
#include "characters.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace characters {
namespace {

// Ids are the wire format: append only, never renumber. Game data: docs/game-data-index.md "Cutscene actor bodies".
// `offered`: stage 6's tour (dskit chartour, 2026-12-14) spawned, validated and posed every body here in our games: 84 of 84
// ok, no crash, 77 joints on Sam's layout each, +0 to +77 MB per first body. Sam is the fallback drawn by today's path, so
// he is always offered. Not offered: 20, 21, 38, 43, 45, which the partner found draw nothing outside their cutscene (their
// materials need the cutscene's own effect), and 86 (not toured yet: the tour read ids as numbers and its row names CHAR_LAST_ID). Our tour cannot see drawing, only spawn,
// validation and pose.
#ifdef MUTANT_CHAR_ID_REUSED
#define CHAR_LAST_ID 85
#else
#define CHAR_LAST_ID 86
#endif
const Body kBodies[] = {
    {1, "sam", "Sam (porter suit)", "ds/entities/cinematics/demo_sam_clean", "514b5705-aaf0-a447-a82e-0bb83b855201", true, kSamSkeleton | kRecommended},
    {2, "porter", "Porter", "ds/entities/cinematics/demo_bdv_body_suits", "d210ec9c-8f91-bc43-816d-40173a5ad3cc", true, kSamSkeleton | kRecommended},
    {3, "fragile", "Fragile", "ds/entities/cinematics/demo_fgl_new", "336f4328-1381-4947-8e6d-7def29e654bd", true, 0},
    {4, "diehardman", "Die-Hardman", "ds/entities/cinematics/demo_dhm_body_new", "3e20c5a3-1829-1c46-a7af-12b8fa56a2d8", true, 0},
    {5, "cliff", "Cliff Unger", "ds/entities/cinematics/demo_fth_father_new02", "dcf18e42-aa86-6f45-85bd-db75052a185f", true, 0},
    {6, "porter_plain", "Bridges porter (no suit)", "ds/entities/cinematics/demo_bdv_body_def", "ab317812-6fce-ec44-874c-26532bfe3ba0", true, kSamSkeleton},
    {7, "deadman", "Deadman", "ds/entities/cinematics/demo_ddm_new", "4f44c8dd-c7ab-974c-9b55-fbeee6f33039", true, 0},
    {8, "heartman", "Heartman", "ds/entities/cinematics/demo_htm_body_def", "807b739b-397a-8741-bce1-6255fa332a0b", true, 0},
    {9, "mama", "Mama", "ds/entities/cinematics/demo_mam_body_def", "b164763f-300b-dd47-ba13-ececde97d6e4", true, 0},
    {10, "lockne", "Lockne", "ds/entities/cinematics/demo_lkn_body_def", "59612099-ba7c-f94a-9b8a-18032fac78e2", true, 0},
    {11, "amelie", "Amelie", "ds/entities/cinematics/demo_aml_body_new", "921db5fb-6fb7-f844-9a54-73075865ab29", true, 0},
    {12, "higgs", "Higgs", "ds/entities/cinematics/demo_hgs_body_def_new", "17cbc331-ea36-1043-a9f5-9871f6dcddde", true, 0},
    {13, "guard", "Bridges guard", "ds/entities/cinematics/demo_bgs_body_def_v01", "73817e25-9845-d443-b209-b3065497fb6e", true, kSamSkeleton},
    {14, "medic", "Bridges medic", "ds/entities/cinematics/demo_bme_body_def", "6b9fe7c0-630c-1442-a34f-717850672b80", true, kSamSkeleton},
    {15, "sam_mule", "Sam (MULE suit)", "ds/entities/cinematics/demo_sam_body_suitmule_demo_new", "ee0118b9-947a-fa46-b38d-bbacb6675c85", true, kSamSkeleton},
    {16, "fragile_suit", "Fragile (porter suit)", "ds/entities/cinematics/demo_fgl_body_suiti", "dbbb2d95-8583-f046-a5aa-fc7b0dafa8f6", true, kRecommended},
    {17, "sam_wear", "Sam (casual clothes)", "ds/entities/cinematics/demo_sam_body_wear_new", "e767883e-d25a-fe47-b9ea-36042ec28b37", true, kSamSkeleton},
    {18, "sam_private", "Sam (private room clothes)", "ds/entities/cinematics/demo_sam_body_private_02", "ca25139d-a1c2-7148-8f05-fafc0e1e859a", true, kSamSkeleton},
    {19, "sam_private_v01", "Sam (private room clothes, variant)", "ds/entities/cinematics/demo_apv_sam_body_private_v01", "cd9d5883-4546-9f4c-a2b1-17d06fdc7c8b", true, kSamSkeleton},
    {20, "sam_private_wet", "Sam (private room clothes, wet)", "ds/entities/cinematics/demo_sam_body_private_wet", "b9763b18-2dff-1849-b6c5-cad5a12188bf", false, kSamSkeleton},
    {21, "sam_private_tar", "Sam (private room clothes, tar)", "ds/entities/cinematics/demo_part_sam_body_private_tar_demo_new", "c31a6270-894f-a648-9800-5087faa2e0c8", false, kSamSkeleton},
    {22, "sam_naked", "Sam (naked)", "ds/entities/cinematics/demo_sam_body_naked_new", "b4193ac9-5111-124f-a5b4-cc0741f49bbb", true, kSamSkeleton},
    {23, "sam_mule_flutter", "Sam (MULE suit, flutter)", "ds/entities/cinematics/demo_sam_body_suitmule_flutter", "45a6025b-f22a-7746-86c2-c41f2ee636d8", true, kSamSkeleton},
    {24, "sam_child", "Sam (child)", "ds/entities/cinematics/demo_sam_body_child", "64b07ac0-bcc6-8142-b48b-255c66f4ef09", true, 0},
    {25, "fragile_aged", "Fragile (aged)", "ds/entities/cinematics/demo_fgl_body_aging", "1336c7c6-9691-5c43-8c79-7953db082454", true, 0},
    {26, "fragile_naked", "Fragile (naked)", "ds/entities/cinematics/demo_fgl_body_naked", "07b020e3-b308-6e4d-8331-44ac5fcddc12", true, 0},
    {27, "fragile_v01", "Fragile (black suit, variant)", "ds/entities/cinematics/demo_apv_fgl_body_def_v01", "7946706f-9551-8545-a437-a14b05d42a01", true, 0},
    {28, "diehardman_fbk", "Die-Hardman (flashback)", "ds/entities/cinematics/demo_dhm_body_fbk", "d1ac9a65-02d0-7f4d-921a-57113edeb392", true, kSamSkeleton},
    {29, "cliff_fbk", "Cliff (flashback)", "ds/entities/cinematics/demo_apv_fth_body_fbk_v00", "db5c4c49-dbfa-7840-b6bc-9b767501b44e", true, 0},
    {30, "cliff_vietnam", "Cliff (Vietnam war, tar)", "ds/entities/cinematics/demo_apv_fth_body_tar_pnt", "ad97c614-d3f8-7c40-b284-015dc7205212", true, 0},
    {31, "cliff_tar", "Cliff (tar)", "ds/entities/cinematics/demo_apv_fth_body_tar_v00", "5d5025f0-4a90-6046-b0ef-b0d6ec01efe9", true, 0},
    {32, "cliff_naked", "Cliff (naked)", "ds/entities/cinematics/demo_fth_body_naked", "80b4af28-271f-a944-96b0-23fa9a18134e", true, 0},
    {33, "deadman_lab", "Deadman (lab coat)", "ds/entities/cinematics/demo_ddm_body_lab", "eaf71f96-bd69-2e4d-bf11-39d24a976cb6", true, 0},
    {34, "deadman_wet", "Deadman (wet)", "ds/entities/cinematics/demo_ddm_body_def_wet", "0637eba1-c0aa-9b48-8408-7a2da3f95df4", true, 0},
    {35, "deadman_v01", "Deadman (variant 1)", "ds/entities/cinematics/demo_apv_ddm_body_def_v01", "356b9c95-0c94-4945-b2dd-987944485f45", true, 0},
    {36, "deadman_v02", "Deadman (variant 2)", "ds/entities/cinematics/demo_apv_ddm_body_def_v02", "04082299-d103-8f49-ae8b-54b4340c4591", true, 0},
    {37, "mama_v01", "Mama (variant)", "ds/entities/cinematics/demo_apv_mam_body_def_v01", "4267a6f3-6336-1448-b734-3a949f08a2ea", true, 0},
    {38, "mama_particle", "Mama (particles)", "ds/entities/cinematics/demo_mam_body_particle_def", "fc9b8d77-b747-7e4b-a92d-88866cc4d900", false, 0},
    {39, "lockne_ben", "Lockne (variant)", "ds/entities/cinematics/demo_lkn_body_ben", "1af0b37c-87ec-f74d-ba2e-334a4af20d42", true, 0},
    {40, "amelie_red", "Amelie (red dress)", "ds/entities/cinematics/demo_aml_body_red_new", "83080e2c-b88d-134c-b555-cac536d7cc40", true, 0},
    {41, "amelie_wet", "Amelie (red dress, wet)", "ds/entities/cinematics/demo_apv_aml_body_def_v01_wet", "3c0eca8d-5ceb-c44f-886c-067466373edc", true, 0},
    {42, "amelie_v02", "Amelie (variant 2)", "ds/entities/cinematics/demo_apv_aml_body_def_v02_new", "a292f213-8681-144c-a8b4-4fcbd40d0306", true, 0},
    {43, "amelie_gold", "Amelie (gold)", "ds/entities/cinematics/demo_aml_body_gold_demo", "0a93cdd7-58b6-b747-8a15-321f7168e9cc", false, 0},
    {44, "amelie_bridget", "Amelie (Bridget's body)", "ds/entities/cinematics/demo_aml_body_bgt", "a8ac1dc3-15bc-024d-8d51-cee89a457a8d", true, 0},
    {45, "higgs_gold", "Higgs (gold mask)", "ds/entities/cinematics/demo_hgs_body_gold_demo", "d46bf427-f688-ca40-90c3-71a9024e881c", false, 0},
    {46, "higgs_porter", "Higgs (porter disguise)", "ds/entities/cinematics/demo_hgs_body_bdv", "d7cf52f9-4cee-c441-a3f9-aefc1e4dbbda", true, 0},
    {47, "higgs_tar", "Higgs (tar)", "ds/entities/cinematics/demo_hgs_body_tar_demo", "ee71f2c6-1dbe-8148-9645-f9ba26424a24", true, 0},
    {48, "higgs_amelie", "Higgs (Amelie's beach)", "ds/entities/cinematics/demo_hgs_body_aml", "c4216958-717e-0548-9bde-bf9eb8ce1c09", true, 0},
    {49, "bridget", "Bridget", "ds/entities/cinematics/demo_bgt_body_def", "9b551760-ff36-cf4e-a6b3-5e16deab325d", true, 0},
    {50, "bridget_young", "Bridget (young, flashback)", "ds/entities/cinematics/demo_bgt_body_fbk", "c4428449-70d1-4d4d-99d7-dabb522ce394", true, 0},
    {51, "lisa", "Lisa", "ds/entities/cinematics/demo_lsa_body_def", "9dd75d09-656b-1245-8481-400c36f9913e", true, 0},
    {52, "porter_v01", "Porter (variant 1)", "ds/entities/cinematics/demo_bdv_body_suits_v01", "ed08d664-877a-7643-9c94-dc72ce494bc3", true, kSamSkeleton},
    {53, "porter_v02", "Porter (variant 2)", "ds/entities/cinematics/demo_bdv_body_suits_v02", "bbe1d0a2-4334-dc47-a8fa-e3de74acdc93", true, kSamSkeleton},
    {54, "bridges_captain", "Bridges captain", "ds/entities/cinematics/demo_bgm_body_captain_new", "201d09e9-599a-b74d-a7dc-23ea714d77a3", true, kSamSkeleton},
    {55, "bridges_captain_v01", "Bridges captain (variant)", "ds/entities/cinematics/demo_apv_bgm_body_captain_v01", "a46a13d9-d096-ac4b-aa73-fe5e6a28ca9e", true, kSamSkeleton},
    {56, "bridges_member", "Bridges member", "ds/entities/cinematics/demo_apv_bgm_body_def_v00", "4f8cc212-d445-4b43-bdfe-a47277ca4417", true, kSamSkeleton},
    {57, "bridges_member_v01", "Bridges member (variant)", "ds/entities/cinematics/demo_apv_bgm_body_def_v01", "a01c946b-9014-0743-8f4e-1acdd2315657", true, kSamSkeleton},
    {58, "bridges_driver", "Bridges driver", "ds/entities/cinematics/demo_bgm_body_driver_new", "a88fde94-4899-d04f-957e-2c6a40fb21b9", true, kSamSkeleton},
    {59, "bridges_driver_v01", "Bridges driver (variant)", "ds/entities/cinematics/demo_apv_bgm_body_driver_v01", "3f7ed3b1-33f6-db4d-bcb5-c051a6098550", true, kSamSkeleton},
    {60, "bridges_driver_ntm", "Bridges driver (variant 2)", "ds/entities/cinematics/demo_bgm_body_driver_ntm", "8a665367-85b7-5143-a285-68e97426e907", true, kSamSkeleton},
    {61, "guard_fbk", "Bridges guard (flashback)", "ds/entities/cinematics/demo_bgs_body_fbk", "9f972806-8763-2243-a82f-042ea95f0d3f", true, kSamSkeleton},
    {62, "medic_v01", "Bridges medic (variant)", "ds/entities/cinematics/demo_bme_body_def_v01", "8153e30f-8cba-b14e-b264-19733523693f", true, kSamSkeleton},
    {63, "doctor", "Bridges doctor", "ds/entities/cinematics/demo_bdm_body_def", "a2d2e2ee-b04b-1d4b-ad9e-179eca85e31c", true, kSamSkeleton},
    {64, "doctor_f", "Bridges doctor (woman)", "ds/entities/cinematics/demo_bdf_body_def", "37c5d844-c04c-4d4e-9fd1-090f3d1af42d", true, 0},
    {65, "security", "Security police", "ds/entities/cinematics/demo_part_spl_body_def_v00", "e0b318ad-1337-944e-bc31-705906d7b508", true, kSamSkeleton},
    {66, "security_v01", "Security police (variant 1)", "ds/entities/cinematics/demo_part_apv_spl_body_def_v01", "3e16b5b3-2994-384d-8fae-37368ee0766d", true, kSamSkeleton},
    {67, "security_v02", "Security police (variant 2)", "ds/entities/cinematics/demo_part_spl_body_def_v02", "03041d5b-62a1-9649-8c95-069fcb2c8678", true, kSamSkeleton},
    {68, "security_v02b", "Security police (variant 2b)", "ds/entities/cinematics/demo_part_apv_spl_body_def_v02", "d20859c5-0f5b-7c46-a9ee-0ceac3845b16", true, kSamSkeleton},
    {69, "security_v03", "Security police (variant 3)", "ds/entities/cinematics/demo_part_spl_body_def_v03", "6106f5e3-a94c-8248-9ca3-e5656e499396", true, kSamSkeleton},
    {70, "security_v04", "Security police (variant 4)", "ds/entities/cinematics/demo_part_spl_body_def_v04", "a70385e0-dc49-fa4d-a90a-f766f85bd2b2", true, kSamSkeleton},
    {71, "demens", "Demens (MULE terrorist)", "ds/entities/cinematics/demo_mut_body_def", "5f06a154-19a4-144d-a2c3-4926b4a5e6af", true, kSamSkeleton},
    {72, "demens_v01", "Demens (MULE terrorist, variant)", "ds/entities/cinematics/demo_apv_mut_body_def_v01", "a520ef4f-88d8-e34f-b2e4-63cdcd171f4a", true, kSamSkeleton},
    {73, "prepper", "Prepper", "ds/entities/cinematics/demo_ppm_body_def_v00", "6248135a-c16e-5448-abc7-e62ef9edb67b", true, kSamSkeleton},
    {74, "prepper_f", "Prepper (woman)", "ds/entities/cinematics/demo_ppf_body_jct_v00", "8df07e23-1ecb-5045-a505-94b1e0297aad", true, 0},
    {75, "prepper_f_v01", "Prepper (woman, variant)", "ds/entities/cinematics/demo_apv_ppf_body_def_v00", "248b1766-633b-c844-adaa-e11c694c925b", true, 0},
    {76, "soldier_ww1", "Soldier (World War I, tar)", "ds/entities/cinematics/demo_apv_wwo_body_def_tar_v01", "9fbe73e9-5882-614c-b286-431343ba3bdf", true, kSamSkeleton},
    {77, "soldier_ww1_v02", "Soldier (World War I, tar, variant 2)", "ds/entities/cinematics/demo_apv_wwo_body_def_tar_v02", "e5074a14-0311-1d48-923b-f4ac0870f70c", true, kSamSkeleton},
    {78, "soldier_ww1_v03", "Soldier (World War I, tar, variant 3)", "ds/entities/cinematics/demo_apv_wwo_body_def_tar_v03", "d57d9c5b-6e3e-0f49-a176-eefdcb356cb0", true, kSamSkeleton},
    {79, "soldier_ww1_v04", "Soldier (World War I, tar, variant 4)", "ds/entities/cinematics/demo_apv_wwo_body_def_tar_v04", "6e711233-e187-8741-80f2-0a31c371a801", true, kSamSkeleton},
    {80, "soldier_ww2", "Soldier (World War II)", "ds/entities/cinematics/demo_wwt_new", "e1a02528-f5a8-b54d-b6ce-d842770bcafe", true, kSamSkeleton},
    {81, "soldier_ww2_v01", "Soldier (World War II, variant 1)", "ds/entities/cinematics/demo_apv_wwt_body_def_v01", "a53be652-7e5a-4245-8852-b7d3d13fbad4", true, kSamSkeleton},
    {82, "soldier_ww2_v02", "Soldier (World War II, variant 2)", "ds/entities/cinematics/demo_apv_wwt_body_def_v02", "597bbde3-8fa0-2047-a2b3-56c5ae89db84", true, kSamSkeleton},
    {83, "soldier_ww2_v03", "Soldier (World War II, variant 3)", "ds/entities/cinematics/demo_apv_wwt_body_def_v03", "639d56df-bb38-d047-abb7-f2aa61556217", true, kSamSkeleton},
    {84, "soldier_ww2_v04", "Soldier (World War II, variant 4)", "ds/entities/cinematics/demo_apv_wwt_body_def_v04", "8e20e399-a9b8-934e-bbc9-af85209326da", true, kSamSkeleton},
    {85, "soldier_vietnam", "Soldier (Vietnam War)", "ds/entities/cinematics/demo_wvt_body_def", "884ce779-aaef-fc45-818c-7c925a1f56ac", true, kSamSkeleton},
    {CHAR_LAST_ID, "soldier_afghan", "Soldier (Afghanistan)", "ds/entities/cinematics/demo_wwa_body_def", "2a6e7fd9-dc11-ca41-9156-daa4f5a53e5d", false, kSamSkeleton},
};
constexpr std::size_t kCount = sizeof(kBodies) / sizeof(kBodies[0]);
static_assert(kCount == IdCount, "the table holds ids 1..86");

std::vector<std::uint8_t> g_override;
bool g_overridden = false;

int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool sameKey(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
#ifdef MUTANT_CHAR_KEY_CASE
        if (*a != *b) return false;
#else
        if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
#endif
    }
    return !*a && !*b;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// Fit seeds: the partner's latch lines for ids 1-16 (Sam-skeleton bodies are 1.000); stage 6 records ours.
struct RatioRow { std::uint8_t id; float pelvis, leg; };
const RatioRow kRatios[] = {
    {3, 0.957f, 0.990f}, {16, 0.975f, 0.990f}, {25, 0.957f, 0.990f}, {26, 0.957f, 0.990f}, {27, 0.957f, 0.990f},
    {4, 1.060f, 1.073f}, {5, 1.060f, 1.049f}, {12, 1.060f, 1.049f}, {7, 0.986f, 0.964f}, {9, 0.995f, 1.022f},
    {10, 0.995f, 1.022f}, {11, 0.975f, 0.991f}, {8, 0.619f, 1.049f},
};
// Bodies whose own mesh covers the head (helmet, mask, hood, cap): Sam's hats and glasses are hidden on them.
const std::uint8_t kCoverIds[] = {2, 4, 12, 52, 53, 61, 65, 66, 67, 68, 69, 70, 71, 72, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86};
// The porter-suit bodies (the raised hood is drawn on them).
const std::uint8_t kSuitIds[] = {1, 2, 15, 16, 23, 46, 52, 53};
// Deadman's bodies: his torso is much wider than Sam's, so Sam's arm angles lay his black gloves against (and into) his black
// jacket and belly, where a tester saw no hands (2026-12-15). Degrees each upper arm is turned out.
struct ArmRow { std::uint8_t id; float spread; };
const ArmRow kArmRows[] = {{7, 14.f}, {33, 14.f}, {34, 14.f}, {35, 14.f}, {36, 14.f}};
// Fragile's bodies and the child have a lower head.
const std::uint8_t kLowTagIds[] = {3, 16, 24, 25, 26, 27};
template <std::size_t N> bool has(const std::uint8_t (&a)[N], std::uint8_t id) { return std::find(a, a + N, id) != a + N; }

}  // namespace

std::size_t count() { return kCount; }
const Body& at(std::size_t i) { return kBodies[i < kCount ? i : 0]; }
const Body& sam() { return kBodies[0]; }

const Body* findById(std::uint8_t id) {
    for (const Body& b : kBodies)
        if (b.id == id) return &b;
    return nullptr;
}
const Body* findByKey(const char* key) {
    if (!key || !*key) return nullptr;
    for (const Body& b : kBodies)
        if (sameKey(b.key, key)) return &b;
    return nullptr;
}

Fit fitFor(std::uint8_t id) {
    Fit f;
    const Body* b = findById(id);
    if (!b) return f;
    f.own_skeleton = !(b->flags & kSamSkeleton);
    f.odra = f.own_skeleton ? kOdraChest : kOdraShoulder;
    for (const RatioRow& r : kRatios)
        if (r.id == id) f.pelvis_ratio = r.pelvis, f.leg_ratio = r.leg;
    if (has(kCoverIds, id)) f.cover = kCoverAll;
    f.porter_suit = has(kSuitIds, id);
    if (has(kLowTagIds, id)) f.tag_height_mm = -100;
    if (id == 16) f.feet = kFeetOwn;  // her own boots
#ifndef MUTANT_CHAR_ARM_SPREAD_IGNORED
    for (const ArmRow& r : kArmRows)
        if (r.id == id) f.arm_spread_deg = r.spread;
#endif
    return f;
}

bool isOffered(std::uint8_t id) {
    const Body* b = findById(id);
    if (!b) return false;
    if (id == SamId) return true;
    if (g_overridden) return std::find(g_override.begin(), g_override.end(), id) != g_override.end();
    return b->offered;
}
std::size_t offeredCount() {
    std::size_t n = 0;
    for (const Body& b : kBodies) n += isOffered(b.id) ? 1 : 0;
    return n;
}
const Body& offeredAt(std::size_t i) {
    for (const Body& b : kBodies)
        if (isOffered(b.id) && i-- == 0) return b;
    return sam();
}
void setOfferedOverride(const std::vector<std::uint8_t>& ids) {
    g_override = ids;
    g_overridden = true;
}
void clearOfferedOverride() {
    g_override.clear();
    g_overridden = false;
}

bool parseGuid(const char* text, std::uint8_t (&out)[16]) {
    if (!text || std::strlen(text) != 36) return false;
    std::uint8_t raw[16] = {};
    unsigned n = 0;
    for (unsigned i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (text[i] != '-') return false;
            continue;
        }
        const int hi = hex(text[i]), lo = hex(text[i + 1]);
        if (hi < 0 || lo < 0) return false;
        raw[n++] = static_cast<std::uint8_t>(hi * 16 + lo);
        ++i;
    }
    if (n != 16) return false;
#ifdef MUTANT_CHAR_GUID_ORDER
    const std::uint8_t order[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
#else
    const std::uint8_t order[16] = {3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15};
#endif
    for (unsigned i = 0; i < 16; ++i) out[i] = raw[order[i]];
    return true;
}

namespace {
// Tuned from pictures of the body wearing Sam's gear (stage 7's live check); scale first, then the offset.
struct GearRow {
    std::uint8_t id;
    GearFit fit;
};
const GearRow kGearRows[] = {
    {24, {0.75f, {0.f, 0.f, 0.f}}},   // sam_child: a child's back is three quarters of Sam's (its latch ratio, 0.750)
};
}  // namespace

GearFit gearFitFor(std::uint8_t id) {
#ifndef MUTANT_CHAR_GEAR_FIT_IGNORED
    for (const GearRow& r : kGearRows)
        if (r.id == id) return r.fit;
#else
    (void)id;
#endif
    return GearFit{};
}

bool parseRule(const std::string& text, Rule& out, std::string& error) {
    const std::string whole = lower(trim(text));
    Rule r;
    if (whole.empty() || whole == "all") {
        out = r;
        return true;
    }
    if (whole == "recommended") {
        r.kind = Rule::Kind::Recommended;
        out = r;
        return true;
    }
    std::size_t pos = 0;
    for (;;) {
        const std::size_t comma = whole.find(',', pos);
        const std::string item = trim(whole.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos));
        if (item.empty()) {
            error = "empty entry in the character list";
            return false;
        }
        const Body* b = findByKey(item.c_str());
#ifdef MUTANT_CHAR_LIST_UNKNOWN_OK
        if (!b) b = &sam();
#endif
        if (!b) {
            error = "unknown character: " + item;
            return false;
        }
        if (std::find(r.ids.begin(), r.ids.end(), b->id) == r.ids.end()
#ifdef MUTANT_CHAR_LIST_DUP
            || true
#endif
        )
            r.ids.push_back(b->id);
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    r.kind = Rule::Kind::List;
    if (r.ids.size() == 1 && r.ids[0] == SamId) {
        r.kind = Rule::Kind::SamOnly;
        r.ids.clear();
    }
    out = r;
    return true;
}

std::string formatRule(const Rule& r) {
    switch (r.kind) {
        case Rule::Kind::All: return "all";
        case Rule::Kind::Recommended: return "recommended";
        case Rule::Kind::SamOnly: return "sam";
        case Rule::Kind::List: break;
    }
    std::string s;
    for (std::uint8_t id : r.ids) {
        const Body* b = findById(id);
        if (!b) continue;
        if (!s.empty()) s += ',';
        s += b->key;
    }
    return s.empty() ? "sam" : s;
}

bool allowed(const Rule& r, std::uint8_t id) {
    const Body* b = findById(id);
    if (!b) return false;
    switch (r.kind) {
        case Rule::Kind::All: return true;
        case Rule::Kind::Recommended: return id == SamId || (b->flags & kRecommended) != 0;
        case Rule::Kind::SamOnly: return id == SamId;
        case Rule::Kind::List:
#ifdef MUTANT_CHAR_SAM_REFUSED
            return std::find(r.ids.begin(), r.ids.end(), id) != r.ids.end();
#else
            return id == SamId || std::find(r.ids.begin(), r.ids.end(), id) != r.ids.end();
#endif
    }
    return false;
}

std::string ruleText(const Rule& r) {
    switch (r.kind) {
        case Rule::Kind::All: return "Characters: players may appear as any offered character.";
        case Rule::Kind::SamOnly: return "Characters: everybody appears as Sam.";
        case Rule::Kind::Recommended: {
            std::string s;
            std::vector<std::string> names;
            for (const Body& b : kBodies)
                if (b.flags & kRecommended) names.push_back(b.label);
            for (std::size_t i = 0; i < names.size(); ++i) s += (i ? (i + 1 == names.size() ? " and " : ", ") : "") + names[i];
            return "Characters: players may appear as " + s + ".";
        }
        case Rule::Kind::List: break;
    }
    std::string s;
    for (std::uint8_t id : r.ids)
        if (const Body* b = id == SamId ? nullptr : findById(id)) s += (s.empty() ? "" : ", ") + std::string(b->label);
    return "Characters: players may appear as: Sam" + (s.empty() ? std::string() : ", " + s) + ".";
}

}  // namespace characters
