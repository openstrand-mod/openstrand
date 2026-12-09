# Credits

Acknowledgements for work that OpenStrand reuses. For players, contributors and anyone who wants to know where a part
comes from. OpenStrand's own code is under the [MIT licence](LICENSE).

## Stranded Together

[Stranded Together](https://github.com/TrollTaylor/stranded-together) is a DEATH STRANDING co-op mod by TrollTaylor. Its
author gave permission to reuse their work in OpenStrand. Thank you. The repository has no licence file, so this page is
the record of what OpenStrand took. Each item names the commit it was taken from (`937adbe`, release v1.0.5).

| What | Their source (path@commit) | In OpenStrand |
|---|---|---|
| Story data: cutscene, demo scene, cut root, movie and mirror fact tables (names and GUIDs) | `tools/testenv/{cutscenes,demo-scenes,cut-roots,movies,mirror-facts}.txt@937adbe` | [`data/story/`](data/story/README.md) |
| Hand review of the demo rows (boss, private room, other) | `tools/testenv/demo-review.txt@937adbe` | [`data/story/demo-review.txt`](data/story/demo-review.txt) |
| Named places and the map from changed files to test areas | `tools/testenv/{places,test-areas}.txt@937adbe` | [`data/story/places.txt`](data/story/places.txt), [`data/story/test-areas.txt`](data/story/test-areas.txt) |
| The story catalogue as C++ rows and its header | `native/mod/story_catalogue.{inc,hpp}@937adbe` | [`data/story/native/`](data/story/native) |

Items are added here in the commit that adds them.
