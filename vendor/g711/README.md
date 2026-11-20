# G.711 mu-law

`g711.h` is an original implementation under this repository's MIT licence;
there is no copied reference implementation or dependency to download. The
mapping is the mu-law PCM mapping specified in [ITU-T G.711](https://www.itu.int/rec/T-REC-G.711).
The separate directory keeps the codec replaceable, like the other bundled libraries.

The initial voice transport uses 8 kHz mono, 160 samples per 20 ms frame, one
byte per sample: 64 kbit/s before transport overhead. This deliberately small
alternative to Opus has independently decodable frames, bounded work and no
build dependencies. The tradeoffs are telephone bandwidth, higher traffic than
Opus, and no codec packet loss concealment. It is a prototype choice, not a
claim of equal quality; a future Opus format must receive a separate codec id.

The launcher voice test checks known codewords, all 256 decode/encode pairs
(except the two zero representations), all signed PCM inputs, and a sine wave.
