// The guide for somebody who has never played with others before (F1, and "First time here?" on the first page): what to press, in order, for
// the one who hosts and the one who joins. Each line is translated on its own (face_words.cpp). The same steps with more words around them:
// docs/players/first-time.md.
#pragma once
#include <string>
namespace launcher {
inline std::string firstGuideText(){
    return
        "BEFORE YOU START\n"
        "- Each of you needs the game on your own PC, and the same version of OpenStrand. You can live anywhere.\n"
        "- Keep Steam running. If your game is from the Epic Games Store or the Xbox app, keep that app running.\n"
        "- Always start the game from OpenStrand. Started any other way it is the normal game, without your friends.\n"
        "\n"
        "ONE OF YOU HOSTS\n"
        "1. Choose Host a game. Everything there is already set the way most groups want it.\n"
        "2. Press Copy invite and send it to your friends, for example in a chat.\n"
        "3. Press Start the shared story. If you are asked where your story starts, choose Bring my own progress to go on with the save you have.\n"
        "4. If Windows asks about openstrand-server, choose Allow. Otherwise your friends may not reach you.\n"
        "5. In the game choose Continue, or New Game if you have never played.\n"
        "\n"
        "EVERYONE ELSE JOINS\n"
        "1. Wait until your friend's game is running.\n"
        "2. Choose Join a friend, paste the invite (it starts with DSG-) and press Join.\n"
        "3. Your game starts by itself. The first screen in the game says what to choose there.\n"
        "\n"
        "IN THE GAME\n"
        "- The first start takes longer, and the game shows some notices of its own. Confirm them.\n"
        "- You see your friends' names in the world. Press F4 for your group: everyone's cargo, what happened, the settings.\n"
        "- Hold F1 to see all the keys. F5 shows what works.\n"
        "- To stop, leave the game as always. The next time the host starts, the same invite works again.\n"
        "\n"
        "IF IT DOES NOT WORK\n"
        "- \"The group's server did not answer\": the host has to start first, and allow openstrand-server in Windows.\n"
        "- The game starts but nobody is there: it was not started from OpenStrand, or an antivirus program removed a file. Run OpenStrand-Setup.exe again.\n"
        "- Still stuck? Choose More, About and help, Ask on Discord.\n";
}
}
