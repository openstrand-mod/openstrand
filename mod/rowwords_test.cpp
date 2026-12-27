// The rows of the game's own text elements in another language (rowwords.h), with a small table of its own.
#include "rowwords.h"
#include "../common/tongue.h"
#include <cstdio>
#define TEST_LABEL "rowwords"
#include "../common/test_support.h"
using namespace mod;
static common::tongue::Table table(
    "4 cases\t4 Teile\n{#1} cases\t{#1} Teile\ndelivered {#1}\tabgeliefert {#1}\n{#1} delivered\t{#1} abgeliefert\non the ground {#1}\tam Boden {#1}\nYou {#1}\tDu {#1}\n"
    "Still to pick up: {#1} cases\tNoch abzuholen: {#1} Teile\nConfirm {1} finishes for you; friends keep theirs.\t{1} beendet ihn für dich. Freunde behalten ihren.\n"
    "Friends delivered: {#1}\tVon Freunden abgeliefert: {#1}\ncases {#1} by {*2}\tTeile {#1} von {*2}\ncase {#1} by {*2}\tTeil {#1} von {*2}\n"
    "Meet at the destination: {#1} of {#2} there\tTrefft euch am Ziel: {#1} von {#2} da\n{#1} of {#2} there\t{#1} von {#2} da\nwaiting for {1}\twarte auf {1}\n"
    "Hold the {1}\tHalte {1}\nlost\tverloren\nEverything is in.\tAlles ist da.\nHand it in\tGib es ab\ncases {#1}\tTeile {#1}\nNow\tJetzt\nagreed\tdafür\nyou\tdu\nCase {#1}\tTeil {#1}\n{*1} carries it\tbei {*1}\non the ground, free to take\tam Boden, frei\nHand in at the terminal {1}\tAm Terminal {1} abgeben\nalready asked\tschon gefragt\nThe host decides\tDer Host entscheidet\nSKIP?\tÜBERSPRINGEN?\n[Order No. {#1}] {*2}\t[Auftrag Nr. {#1}] {*2}\n");
static std::u16string said(const std::u16string& s){return rowwords::row(s,[](const std::string& t){return table.say(t,common::tongue::Said::Name);});}
static hudtext::Line line(){return hudtext::Line(80);}
int main(){
    // Names and numbers stay, the pieces around them are said.
    CHECK(said(u"[Y][B][g][+]   You 1, Bob 1, on the ground 1, delivered 1")==u"[Y][B][g][+]   Du 1, Bob 1, am Boden 1, abgeliefert 1");
    CHECK(said(u"Bob 2, lost")==u"Bob 2, verloren");
    // The colour is on the same words, a button in the same place of the line.
    CHECK(said(line().colour("yellow","Still to pick up: 2 cases").text(", 1 delivered").str())==u"<color name=yellow>Noch abzuholen: 2 Teile</color>, 1 abgeliefert");
    CHECK(said(line().text("Meet at the destination: ").colour("yellow","2 of 3 there").text(", waiting for Bob").str())==u"Trefft euch am Ziel: <color name=yellow>2 von 3 da</color>, warte auf Bob");
    CHECK(said(line().text("Confirm ").glyph("actc_Decide").text(" finishes for you; friends keep theirs.").str())==u"<ds-ficon name=actc_Decide> beendet ihn f\u00fcr dich. Freunde behalten ihren.");
    // The words that had the colour are gone in the translation: the whole row has it.
    {auto t=said(line().text("Hand ").colour("yellow","it").text(" in").str());CHECK(t==u"<color name=yellow>Gib es ab</color>");}
    // Lists of numbers are not taken apart.
    CHECK(said(u"Friends delivered: 3 (cases 1, 2 by Cy, case 4 by Bob)")==u"Von Freunden abgeliefert: 3 (Teile 1, 2 von Cy, Teil 4 von Bob)");
    CHECK(said(u"Everything is in. Bob")==u"Alles ist da. Bob");
    CHECK(said(u"On (cases 1, 2, 3, 5 ..)")==u"On (Teile 1, 2, 3, 5 ..)"&&said(u"cases 1, 2, 41 s")==u"Teile 1, 2, 41 s");
    // What stands behind a button or a title is a piece of its own.
    CHECK(said(line().text("Hand in at the terminal ").glyph("actc_Decide").text(" (already asked), ").colour("yellow","41 s").str())==u"Am Terminal <ds-ficon name=actc_Decide> abgeben (schon gefragt), <color name=yellow>41 s</color>");
    CHECK(said(u"[Order No. 7] Bread: white: 4 cases")==u"[Auftrag Nr. 7] Bread: white: 4 Teile");
    CHECK(said(u"  [g] Case 3: on the ground, free to take")==u"  [g] Teil 3: am Boden, frei"&&said(u"  [B] Case 2: Bob carries it")==u"  [B] Teil 2: bei Bob");
    CHECK(said(u"    agreed: you & Bob; waiting for Cy")==u"    daf\u00fcr: du & Bob; warte auf Cy");
    {auto t=said(line().colour("yellow","SKIP?").text("  The host decides . ").colour("yellow","37 s").str());CHECK(t==u"<color name=yellow>\u00dcBERSPRINGEN?</color>  Der Host entscheidet . <color name=yellow>37 s</color>");}
    // A name with a tag in it stays text, and a line nobody knows is left as it was.
    CHECK(said(u"case 4 by &lt;b>Bob")==u"Teil 4 von &lt;b>Bob");
    CHECK(said(u"Smart Drug Delivery")==u"Smart Drug Delivery"&&said(u"").empty()&&said(u"  ")==u"  ");
    {const auto same=line().text("What is this ").glyph("actc_Decide").colour("yellow"," 5").str();CHECK(said(same)==same);}
    if(failures)return 1;
    std::puts("rowwords: ok");return 0;}
