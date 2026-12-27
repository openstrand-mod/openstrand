# Proximity voice chat

How to turn on and control opt-in proximity voice chat in group play through the launcher. For players and testers.
Feature status: [STATUS.md](../../STATUS.md#both-together). For protocol
and audio internals, see [docs/reference/voice.md](../reference/voice.md).

- [Requirements](#requirements)
- [Setting up voice chat](#setting-up-voice-chat)
- [Controls while playing](#controls-while-playing)
- [How proximity works](#how-proximity-works)
- [Limits and privacy](#limits-and-privacy)

## Requirements

- Both you and the OpenStrand server must enable voice chat. Every server preset starts with `voice` off; the server
  rules shown before joining state whether voice is enabled (`voice=on`).
- Voice runs in the launcher (`openstrand.exe`), not inside the game. Leave the launcher open while playing.
- No audio device is opened unless you turn voice on and host or join a group server that allows it.
- Headphones are recommended because echo cancellation is not built yet.

## Setting up voice chat

1. Open the launcher and go to **Settings**.
2. Choose **Voice mode**:
   - **Off** (default): microphone and playback stay closed.
   - **Push to talk**: transmits only while you hold your chosen PTT key.
   - **Voice activation**: transmits while speaking and releases after 200 ms of silence.
3. If using Push to talk, choose **PTT key**: **Caps Lock** (default; it does not leave your capitals switched), **Right Alt**, or **T**,
   **F4**, **Mouse 4** and **Mouse 5**, which do something else too (the list says what). A key you chose earlier stays.
4. Set **Playback volume** (`0`–`200` %) and pick your microphone and output device from the dropdowns.

Settings save immediately.

## Controls while playing

When voice is active in a group session, the **Play** tab shows a voice status bar with three buttons:

- **Mute:** stops sending from your microphone.
- **Deafen:** stops both sending and playing other players' audio.
- **Stop voice:** disconnects voice and releases your audio devices.

Switching **Voice mode** to **Off**, closing the game or closing the launcher also stops voice and releases your audio
devices.

## How proximity works

- You hear attached players who are in the same area, shown to you by the server's relay (respecting your **Who I see**
  setting and friends list) and within 30 m in 3D distance.
- Volume falls off linearly from full at 0 m to silent at 30 m.
- You never hear your own voice.
- Voice does not cross an OpenStrand link between servers and is available in group play only.

## Limits and privacy

- Voice audio is not encrypted (same LAN/VPN/trusted-server model as the rest of the relay).
- Voice audio and relay tokens are never written to logs or diagnostics zips.
- Not yet built: echo cancellation, noise suppression, adaptive voice activation and per-speaker volume sliders.
