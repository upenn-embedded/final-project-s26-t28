# Sounds

Audio used by the robot firmware. All clips are 8-bit unsigned mono, 11025 Hz, the format `robot/src/sound.c` plays through DAC1 (PA4) and the PAM8302 amplifier.

Since 2026-12-03 every clip is played from the SD card (folder `DOGX` in the card root, read by `robot/src/sdaudio.c`). Nothing is stored in the chip's flash any more, so without the card the robot is silent but everything else works.

| File | Length | Used for | File on the SD card |
|---|---|---|---|
| `beep.wav` | 0.15 s, ~919 Hz sine with 10 ms fade in/out | Speaker test on ZR | Not stored: `BeepInit()` in `robot/src/main.c` computes it into RAM at boot |
| `song.wav` | 24.2 s | 曼波波: played once on "来一首曼波波" in hachimi mode | `DOGX/SONG.WAV` |
| `hachimi_hello.wav` | 0.96 s | Reply to the hidden-mode wake word "曼波在吗" | `DOGX/HELLO.WAV` |
| `bark.wav` | 0.44 s | Normal bark: stand and sit (random idle barks are turned off, `IDLE_BARK_ENABLE 0`) | `DOGX/BARK.WAV` |
| `happy_yip.wav` | 1.3 s | Chin touch (with the tail-wag action and heart eyes) | `DOGX/HAPPY.WAV` |
| `purr.wav` | 6.9 s | Snoring while lying down (loops with a 3 s pause) | `DOGX/PURR.WAV` |
| `[哈基米]曼波起立.mp3` | 0.7 s | Reply to "曼波起立" in hachimi mode | `DOGX/MSTAND.WAV` |
| `[哈基米]你舸这训狗呢.mp3` | 1.1 s | Reply to "曼波趴下" in hachimi mode | `DOGX/MLIE.WAV` |
| `[哈基米]曼波坐下.mp3` | 1.6 s | Reply to "曼波坐下" in hachimi mode | `DOGX/MSIT.WAV` |
| `[哈基米]我他妈来了.mp3` | 1.2 s | "曼波，前进四" in hachimi mode, part 1 | `DOGX/MGO.WAV` |
| `[哈基米]蓝莲哈.m4a` | 19.9 s | "曼波，前进四" in hachimi mode, part 2 (plays right after part 1) | `DOGX/LANLIAN.WAV` |
| `[哈基米]阿瓦达啃大瓜.mp3` | 0.8 s | "曼波，expelliarmus" in hachimi mode (with the wand action) | `DOGX/MAVADA.WAV` |
| `[哈基米]曼波来跳支舞.m4a` | 17.3 s | "曼波，来跳支舞" in hachimi mode (dance action loops until the music ends) | `DOGX/DANCE.WAV` |
| (开) | | Entering hachimi mode | `DOGX/KAI.WAV` |
| (哈基米模式摸下巴) | | Chin touch in hachimi mode | `DOGX/MPET.WAV` |
| (ManboIloveyou) | 14 s | "曼波，I love you" in hachimi mode | `DOGX/MLOVE.WAV` |

## Adding a clip

1. Convert to WAV, mono, 11025 Hz, unsigned 8-bit PCM (Audacity export, or `ffmpeg -i in.mp3 -ac 1 -ar 11025 -c:a pcm_u8 NAME.WAV`).
2. Give it an 8.3 upper-case name (at most 8 letters, e.g. `MSIT.WAV`) and copy it into `DOGX` on the SD card.
3. Play it in `main.c` with `PlayClip("NAME")` (or `SdAudioPlay("NAME")`).

`tools/wav2c.py` (flash C arrays) is no longer used by the firmware.

## Copyright

`song.wav` and `audio_song_data.c` contain copyrighted music. They are listed in `.gitignore` and must stay local; do not commit or share them.

`purr.wav` and `robot/src/audio_purr_data.c` come from a downloaded purring-cat clip ("universfield-purring-cat-156459", Pixabay). They are also git-ignored and kept local. The purr was high-passed at 120 Hz and compressed before conversion so it is audible on the small speaker. Without `audio_purr_data.c` the firmware still builds; the robot just does not snore.

`happy_yip.wav` and `robot/src/audio_happy_data.c` come from an ElevenLabs sound effect ("Happy yip: a joyful yip from a puppy seeing its owner"), trimmed to the 1.3 s with sound. They are git-ignored and kept local too. Without `audio_happy_data.c` the chin touch is silent.

`bark.wav` and `robot/src/audio_bark_data.c` come from an ElevenLabs sound effect ("Playful bark: a puppy excitedly barks while chasing a ball"), trimmed to the single 0.44 s bark. Git-ignored and kept local; without it stand, sit and idle barks are silent.

`hachimi_hello.wav` and `robot/src/audio_hello_data.c` are the reply clip for "曼波在吗", trimmed to 0.96 s. Git-ignored and kept local; without it the robot does not answer "曼波在吗".

The two hachimi-mode reply clips (`[哈基米]曼波起立.mp3`, `[哈基米]你舸这训狗呢.mp3`) and their `audio_mstand_data.c` / `audio_mlie_data.c` arrays are git-ignored and kept local. Without them the robot still obeys "曼波起立" and "曼波趴下", just silently.

The other hachimi-mode clips (曼波坐下, 我他妈来了, 蓝莲哈, 阿瓦达啃大瓜, 曼波来跳支舞) and their `audio_*_data.c` arrays are git-ignored and kept local as well. `LANLIAN.WAV` is converted from `[哈基米]蓝莲哈.m4a` (mono, 11025 Hz, 8-bit) and copied to the `DOGX` folder on the SD card.
