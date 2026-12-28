// The player's language (tongue.h): what a table says of whole lines, lines with places in them, several sentences, and what it does not know.
#define TEST_LABEL "tongue"
#include "tongue.h"
#include "test_support.h"
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace common::tongue;
int main(int count,char** files){
    // Every line of the real tables can be read: one that cannot be stays English and nobody hears of it.
    for(int i=1;i<count;++i){std::ifstream in(files[i],std::ios::binary);const std::string text{std::istreambuf_iterator<char>(in),{}};std::string wrong;const Table real(text,&wrong);
        if(!wrong.empty())std::printf("%s: %s\n",files[i],wrong.c_str());
        CHECK(wrong.empty()&&real.lines()>1000);}
    std::string why;
    const Table t("# a comment\n@name\tDeutsch\nPlay\tSpielen\n{1} and {2}\t{1} und {2}\nGenerator\tGenerator\nWatchtower\tWachturm\nPlace {1}\t{1} hinstellen\nHold {1}\tHalte {1}\nLeave {1}\t{1} verlassen\nBuild with {1}\tMit {1} bauen\n{1} x{#2}\t{#2} mal {1}\n[New] {1}\t[Neu] {1}\n{1} is busy.\t{1} hat zu tun.\n{1} is far away. Travel there first.\tZu {1} musst du erst reisen.\nNot done: {1}\tNicht gemacht: {1}\nGo to the start of {1}\tZum Start von {1}\n{#1} m away\t{#1} m entfernt\n{#1} players here\t{#1} Spieler hier\n"
        "{1} wants to play {2}\t{2}: {1} will spielen\nIt rains.\tEs regnet.\nTake cover\tDeckung\nOnly you are here\tNur du bist hier\n{#1} on the way\t{#1} unterwegs\n{1} m\t{1} Meter\nNot yet\t\n",&why);
    CHECK(why.empty()&&t.own()=="Deutsch"&&t.lines()==22);
    CHECK(t.say("Play")=="Spielen"&&t.say("Unknown words")=="Unknown words"&&t.say("Not yet")=="Not yet"&&t.say("")==""&&t.say("12:30")=="12:30");
    CHECK(t.say("Place Watchtower")=="Wachturm hinstellen"&&t.say("Place Thing")=="Thing hinstellen"&&t.say("Place ")=="Place ");   // what is there, said too
    CHECK(t.say("Go to the start of Watchtower")=="Zum Start von Wachturm");
    // A name is the player's: no order in it is carried out. It is translated when it is one of our words, or our own line around one.
    CHECK(t.say("Hold the hill")=="Halte the hill"&&t.say("Hold the hill",Said::Name)=="Hold the hill"&&t.say("Go to the start of Hold the hill")=="Zum Start von Hold the hill"&&t.say("Watchtower",Said::Name)=="Wachturm");
    CHECK(t.say("Leave Hold the hill",Said::Name)=="Hold the hill verlassen"&&t.say("Build with Bea",Said::Name)=="Mit Bea bauen"&&t.say("Watchtower x3",Said::Name)=="3 mal Wachturm");
    CHECK(t.say("Generator and Watchtower")=="Generator und Wachturm"&&t.say("Start it first (this and that)")=="Start it first (this and that)");   // both known, or it is some sentence
    CHECK(t.say("Hold one thing, then click where the row of it is to end.")=="Hold one thing, then click where the row of it is to end.");
    // Sentences first: a place does not reach over the end of one.
    CHECK(t.say("It rains. Bea is busy.")=="Es regnet. Bea hat zu tun."&&t.say("[New] It rains. Take cover.")=="[Neu] Es regnet. Deckung."&&t.say("It rains. Bea is far away. Travel there first.")=="Es regnet. Zu Bea musst du erst reisen."&&t.say("Take cover. It rains. Bea is far away. Travel there first. It rains.")=="Deckung. Es regnet. Zu Bea musst du erst reisen. Es regnet."&&t.say("Not done: It rains. Take cover.")=="Nicht gemacht: Es regnet. Deckung.");
    CHECK(t.say("Bea wants to play Hold the hill")=="Hold the hill: Bea will spielen"&&t.say("Bea wants to play Play")=="Spielen: Bea will spielen");
    CHECK(t.say("310 m away")=="310 m entfernt"&&t.say("2,410 m away")=="2,410 m entfernt"&&t.say("far m away")=="far m away");             // a number only
    CHECK(t.say("It rains. Take cover.")=="Es regnet. Deckung."&&t.say("It rains. Take cover")=="Es regnet. Deckung"&&t.say("It rains. Run away.")=="It rains. Run away.");   // all or nothing
    CHECK(t.say("Only you are here, 2 on the way")=="Nur du bist hier, 2 unterwegs");
    CHECK(t.say("Take cover")==t.say("Take cover"));
    {const Table zh("@name\t\xe4\xb8\xad\xe6\x96\x87\n@join\t\n@comma\t\xef\xbc\x8c\n@stop\t\xe3\x80\x82\nIt rains.\tA\xe3\x80\x82\nTake cover\tB\n",&why);CHECK(why.empty()&&zh.say("It rains. Take cover.")=="A\xe3\x80\x82""B\xe3\x80\x82"&&zh.say("Take cover, It rains")=="Take cover, It rains");}
    for(auto bad:{"no tab here","{1}{2}\t{1}{2}","Place {1}\tPlatz {2}","{1}\t{1}","{x}\tx","@what\tx"}){Table b(bad,&why);CHECK(!why.empty()&&!b.lines());}
    // At the beginning of a line what the table has as a part of one: with a large first letter there too, of any script that has them.
    {Table t("trampled by the giant\tvom Riesen zertrampelt\ntaken by the tar\t\xc3\xa9""chou\xc3\xa9\nstruck down\t\xd1\x80\xd0\xb0\nout of time\t\xe6\x99\x82\n{#1}nd of {#2}\tPlatz {#1} von {#2}\n");
     CHECK(t.say("Trampled by the giant")=="Vom Riesen zertrampelt"&&t.say("trampled by the giant")=="vom Riesen zertrampelt"&&t.say("Trampled by the giant. 2nd of 4")=="Vom Riesen zertrampelt. Platz 2 von 4");
     CHECK(t.say("Taken by the tar")=="\xc3\x89""chou\xc3\xa9"&&t.say("Struck down")=="\xd0\xa0\xd0\xb0"&&t.say("Out of time")=="\xe6\x99\x82"&&t.say("Taken by them")=="Taken by them"&&t.say("Trampled by the giant",Said::Name)=="Trampled by the giant");}
    // A full stop is not part of what stands in the last place of a line.
    {Table t("Playing: {1}\tJoue : {1}\nMy story\tMon histoire\nPlaying: {1} - no save yet\tJoue : {1} - sans partie\n{1} - no save yet\t{1} - sans partie\nA new one.\tUne nouvelle.\n");
     CHECK(t.say("Playing: My story - no save yet")=="Joue : Mon histoire - sans partie"&&t.say("Playing: My story - no save yet.")=="Joue : Mon histoire - sans partie."&&t.say("Playing: My story - no save yet. A new one.")=="Joue : Mon histoire - sans partie. Une nouvelle."&&t.say("Playing: v1...")=="Joue : v1...");}
    // The one in use: English says nothing else; a translator's own table is asked first.
    CHECK(!foreign()&&say("Play")=="Play"&&!use("xx")&&use("xx","Play\tJouer\n")&&foreign()&&say("Play")=="Jouer"&&say("Stop it")=="Stop it"&&code()=="xx"&&use("en")&&!foreign()&&say("Play")=="Play");
    CHECK(languages().front().code=="en"&&closest("en-AU")=="en"&&ofGame(0).empty()&&ofGame(1)=="en"&&ofGame(22)=="en"&&ofGame(21)=="en"&&ofGame(99).empty()&&closest("tlh")=="en");
    CHECK(scripts("\xe4\xbd\xa0")==Han&&scripts("a \xed\x95\x9c")==Hangul&&scripts("\xe3\x81\x82\xe4\xbd\xa0")==(Kana|Han)&&!scripts("caf\xc3\xa9 \xd0\x96 \xe2\x86\x92")&&!scripts("abc")&&scriptsOf("zh-Hans")==Han&&!scriptsOf("de"));
    // "No. 25" is no end of a sentence; "No. Then ..." is one.
    {Table t("From {1}: {2}.\tVon {1}: {2}.\nMine ({1}) is kept.\tMeiner ({1}) bleibt.\nIt rains.\tEs regnet.\nNo\tNein\n");
     CHECK(t.say("From Bea: No. 25 \"Drop\" - 3:20. It rains.")=="Von Bea: No. 25 \"Drop\" - 3:20. Es regnet.");
     CHECK(t.say("Mine (No. 23 \"Drop\" - 1:02) is kept. It rains.")=="Meiner (No. 23 \"Drop\" - 1:02) bleibt. Es regnet."&&t.say("No. It rains.")=="Nein. Es regnet.");}
    // {*1}: a name, as it is, also where the table knows the same words, and also as a line that is a name itself.
    {Table t("{*1} has it\t{*1} hat es\n{*1} knocked out {*2}.\t{*2} liegt wegen {*1}.\nYou knocked out {*1}: +{#2} points.\t{*1} liegt: +{#2} Punkte.\n{1} is here\t{1} ist da\nHammer\tEin Hammer\n",&why);
     CHECK(why.empty()&&t.lines()==5&&t.say("Hammer is here")=="Ein Hammer ist da"&&t.say("Hammer has it")=="Hammer hat es"&&t.say("Hammer has it",Said::Name)=="Hammer hat es");
     CHECK(t.say("Ann knocked out Hammer.")=="Hammer liegt wegen Ann."&&t.say("You knocked out Hammer: +50 points.")=="Hammer liegt: +50 Punkte.");}
    // Cells: each on its own where the line is not known, and what comes last sees the whole line once (a key that was changed is no translation).
    {use("xx","Text chat\tTextchat\nP  All\tP  Alles\n");finish([](const std::string& english,std::string said){if(english.compare(0,3,"P  ")==0)said[0]='7';return said;});
     CHECK(sayCells("P  Text chat")=="7  Textchat"&&sayCells("P  All")=="7  Alles"&&sayCells("  P  Text chat")=="  P  Textchat"&&sayCells("P  Not known  Text chat")=="7  Not known  Textchat");
     finish(nullptr);CHECK(sayCells("P  Text chat")=="P  Textchat"&&sayCells("Text chat")=="Textchat"&&sayCells("")=="");use("en");CHECK(sayCells("P  Text chat")=="P  Text chat");}
    if(failures)return 1;
    std::puts("tongue: ok");return 0;}
