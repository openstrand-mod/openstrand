#pragma once
// The editor's icons. From 0xE000: a character of the icon font that comes with Windows (Segoe MDL2 Assets). Below: drawn here, in
// the same line style, for what that font does not have. A drawing is on a 32 by 32 field: m x y (move), l x y (line), q x y x y
// (a curve by its handle), z (close), o x y r (circle), d x y r (dot). Header-only and pure.
#include <cstddef>
#include <cstdint>
namespace mod::icons {
enum : uint16_t { None=0,Crate,Truck,Trike,Titan,Whale,Octopus,Lion,Bt,Jellyfish,Mule,Soldier,Skull,Bridge,Ladder,Zipline,Tower,Generator,Postbox,Ramp,Rain,Storm,Capture,Tank,Plane,Gun,Mortar,Route,Delivery,Shelter,Hands,Crystal,Blank,
    DrawnLast,
    Flag=0xE7C1,Pin=0xE819,People=0xE716,Person=0xE77B,Sun=0xE706,Bolt=0xE945,Pad=0xE7FC,Message=0xE8BD,Pencil=0xE70F,Undo=0xE7A7,Bin=0xE74D,Copy=0xE8C8,Turn=0xE7AD,Search=0xE721,Play=0xE768,Tick=0xE8FB,Warn=0xE7BA,Link=0xE71B,Save=0xE74E,
    Gear=0xE713,Clock=0xE916,Walk=0xE805,Target=0xF272,Star=0xE734,Grid=0xF0E2,Wand=0xF133,Layers=0xE81E,Shield=0xEA18,Heart=0xE95E,Speed=0xEC4A,Eye=0xE890,Note=0xE8D6,Trophy=0xE735,Exit=0xF3B1,Hammer=0xE90F,Sorts=0xE8CB };
inline const char* drawing(uint16_t i){
    static constexpr const char* k[]={"",
        "m16 4 l28 10 l28 22 l16 28 l4 22 l4 10 z m4 10 l16 16 l28 10 m16 16 l16 28 m10 7 l22 13 l22 17",
        "m6 23 l3 23 l3 9 l18 9 l18 23 l12 23 m18 13 l24 13 l29 18 l29 23 l26 23 m20 23 l18 23 o9 23 3 o23 23 3",
        "o7 22 4 o25 22 4 m7 22 l13 14 l22 14 l25 22 m13 14 l11 9 l15 9 m22 14 l20 9 l25 8",
        "o16 5 2.5 m16 8 l16 17 m16 17 l12 30 m16 17 l20 30 m16 10 l9 14 l7 21 m16 10 l23 14 l25 21 m14 7 q8 3 3 7 m18 7 q24 3 29 7",
        "m3 18 q6 8 17 9 q25 10 26 17 l30 12 m26 17 l30 21 m26 17 q20 25 10 23 q5 22 3 18 d9 16 1.4",
        "m8 17 l8 14 q8 4 16 4 q24 4 24 14 l24 17 m8 17 q8 24 4 26 m13 18 q13 25 10 28 m19 18 q19 25 22 28 m24 17 q24 24 28 26 d13 13 1.4 d19 13 1.4",
        "m5 20 l7 13 l12 10 l21 10 q23 5 28 7 l29 12 l24 16 l24 28 m20 19 l20 28 m12 19 l12 28 m8 17 l8 28 m12 19 l20 19 m5 20 l3 24 d25 10 1.2",
        "o16 7 4 m16 11 l16 20 m16 14 l9 19 m16 14 l23 19 m16 20 q13 25 16 30 m11 22 q11 26 8 28 m21 22 q21 26 24 28",
        "m6 15 q6 5 16 5 q26 5 26 15 z m10 15 q7 21 10 27 m16 15 q19 21 16 28 m22 15 q25 20 22 27",
        "o12 7 3.5 m12 11 l12 20 l8 29 m12 20 l16 29 m12 14 l22 16 m12 14 l6 19 m24 4 l20 29 m21 9 l24 4 l27 9",
        "m7 15 q7 5 16 5 q25 5 25 15 l28 18 l4 18 z m9 18 l10 24 l14 28 l18 28 l22 24 l23 18",
        "m7 14 q7 4 16 4 q25 4 25 14 q25 19 21 21 l21 27 l11 27 l11 21 q7 19 7 14 o12 14 2.4 o20 14 2.4 m16 18 l16 20 m14 24 l14 27 m18 24 l18 27",
        "m4 9 l4 26 m28 9 l28 26 m1 20 l31 20 m4 9 q16 22 28 9 m10 15 l10 20 m16 16 l16 20 m22 15 l22 20",
        "m11 4 l9 28 m21 4 l23 28 m11 9 l21 9 m10 15 l22 15 m10 21 l22 21",
        "m4 7 l28 13 m4 4 l4 28 m28 10 l28 28 m14 10 l14 15 m14 15 l10 21 l18 21 z",
        "m10 5 l22 5 l22 12 l10 12 z m12 12 l8 28 m20 12 l24 28 m11 18 l21 18 m9 24 l23 24 m16 5 l16 2",
        "m6 8 l26 8 l26 26 l6 26 z m17 11 l12 18 l20 18 l15 24 m10 8 l10 5 m22 8 l22 5",
        "m6 28 l6 11 q6 5 12 5 l20 5 q26 5 26 11 l26 28 z m11 12 l21 12 m11 17 l21 17 m11 22 l17 22",
        "m3 26 l29 26 l29 9 z m13 20 l13 26 m21 14 l21 26",
        "m8 18 q3 17 4 12 q5 8 10 9 q12 3 18 4 q24 5 24 11 q29 12 28 16 q27 18 24 18 z m10 22 l8 27 m16 22 l14 28 m22 22 l20 27",
        "m8 17 q3 16 4 11 q5 7 10 8 q12 2 18 3 q24 4 24 10 q29 11 28 15 q27 17 24 17 z m17 17 l12 23 l18 23 l14 30 m8 21 l7 25 m25 21 l24 25",
        "o16 16 11 o16 16 4 m16 1 l16 8 m16 24 l16 31 m1 16 l8 16 m24 16 l31 16",
        "m3 22 l29 22 l26 28 l6 28 z m8 22 l10 15 l20 15 l22 22 m20 17 l30 13",
        "m16 3 l16 28 m16 10 l30 17 m16 10 l2 17 m16 24 l22 28 m16 24 l10 28",
        "m4 12 l22 12 l22 17 l4 17 z m22 14 l30 14 m12 17 l7 28 m14 17 l21 28 m8 12 l8 8 l13 8 l13 12",
        "m7 23 l19 6 l24 10 l12 27 z m19 18 l27 28 m4 28 l29 28",
        "o6 26 3 o26 6 3 m9 26 l18 26 q23 26 23 21 q23 16 18 16 l14 16 q9 16 9 11 q9 6 14 6 l23 6",
        "m16 30 q5 18 5 12 q5 3 16 3 q27 3 27 12 q27 18 16 30 m11 8 l21 8 l21 17 l11 17 z m11 12 l21 12",
        "m2 16 q16 0 30 16 l25 16 l25 27 l7 27 l7 16 z m13 27 l13 20 l19 20 l19 27",
        "m10 20 l5 14 m10 21 l10 9 m14 18 l14 6 m18 18 l18 7 m22 20 l22 11 m10 20 q10 30 16 30 q22 30 22 20",
        "m16 3 l22 12 l16 29 l10 12 z m10 12 l22 12 m7 14 l3 21 l9 28 m25 14 l29 21 l23 28",
        "m8 4 l19 4 l25 10 l25 28 l8 28 z m19 4 l19 10 l25 10 m16 15 l16 23 m12 19 l20 19"};
    static_assert(sizeof k/sizeof k[0]==DrawnLast);return i<DrawnLast?k[i]:"";
}
}
