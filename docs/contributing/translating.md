# Translating OpenStrand

How what OpenStrand says gets into another language, and how to correct or add one. For players who speak it and for
contributors.

| What | Its language |
|---|---|
| The launcher and Setup | The one of Windows |
| What the mod says in the game: building, F11, matches, the title card, its lines in the message feed, its captions and dialogues | The one the game's texts are set to |
| Logs, the status page (F5), the server's console and dashboard | English |

The globe at the lower left of the launcher (or **Settings**, **Language**) sets both to another one.

- [Correct a line](#correct-a-line)
- [Add a language](#add-a-language)
- [The files](#the-files)
- [For contributors](#for-contributors)

## Correct a line

You need no tools and no build:

1. Make a text file `lang.tsv` (UTF-8) in `%LOCALAPPDATA%\OpenStrand`.
2. Put your lines in it: the English line, one **Tab**, your translation. Your file counts more than ours.
3. Start the launcher or the game again and look at it.
4. Send us the lines: an issue or a pull request on GitHub, or Discord.

The English lines are in [`lang/keys.txt`](../../lang/keys.txt); they have to be the same to the letter.

## Add a language

Copy `lang/keys.txt`, translate what you want (a line that is missing stays English), put `@name`, a Tab and the
language's own name on top, and try it as `lang.tsv` as above. Then add it as `lang/CODE.tsv` with a pull request; the
code is the one Windows uses (`de`, `pt-BR`, `zh-Hans`). German, French, Spanish, Brazilian Portuguese, Russian, Japanese, Korean and Simplified Chinese are
there; none of them has been read through by a player who speaks it yet.

## The files

| In a line | Means |
|---|---|
| `{1}`, `{2}` | A name or another line goes here. Keep each once; their order may change |
| `{#1}` | A number, a time or a distance goes here |
| `{*1}` | A player's name goes here; it is never translated |
| `# ...` | A remark, not a line |
| `@name` | The language in its own words |
| `@join`, `@comma`, `@stop` | What stands between two sentences, between parts with commas, and at the end of a sentence, when it is not a space, `, ` and `.` |

- Lines of several sentences are taken apart at `. ` and lines with parts at `, `, when every part is known.
- Use the game's own words for its things (timefall, MULE, chiral crystals) as the game's version in your language has them.
- Address the player as the game does. Short is better than exact: many lines stand on buttons.
- Names of players, jobs and songs are never translated.

## For contributors

- `common/tongue.h` reads the tables; `tools/lang.py embed` builds them into the mod and the launcher.
- `python3 tools/lang.py check` (part of `make -C common tongue-test`) refuses a line that is not in `keys.txt` and places that do not
  fit, and says how much of each language is there. `tools/lang.py todo CODE` lists what is missing.
- The rows drawn with the game's own text elements (the story strip, the cards) are taken apart by `mod/rowwords.h`: a list of numbers ("cases 1, 2, 5") counts as one `{#1}`, a button as `{1}`.
- A new English line in the code belongs in `lang/keys.txt`. `LANGUAGE_CODE=de MISSES=1 mod/build/overlay-shot SCREEN ...` draws a screen of
  the overlay in a language and prints the lines it did not know.
- Say a whole line, not pieces: `"{1} wants to play {2}"` can be translated, `" wants to play "` cannot.
