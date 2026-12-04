# Tests that need a person

The harness cannot do these: Safari's folder picker takes no script, a background window gets no pointer
lock, synthetic mouse events carry no raw motion, and nobody listens to a muted page.

## Set-up (once per session)

1. Build: `web/build.sh`.
2. Serve: `web/run/serve-host.sh` (port 38790, 127.0.0.1 only). Keep the terminal open; Ctrl+C stops it.
3. Open the page in the browser under test. To start in a level, add the query
   `?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01`.
4. Open the console of the page: the engine writes its log there.
   - Safari: Settings > Advanced > "Show features for web developers", then Develop > Show JavaScript Console.
   - Chrome: View > Developer > JavaScript Console. Firefox: Tools > Browser Tools > Web Developer Tools.
5. At the end, remove the copy of the retail files: Safari > Settings > Privacy > Manage Website Data >
   `127.0.0.1` > Remove. In Chrome or Firefox, clear the site data of `127.0.0.1:38790`.

Write down for each step: pass or fail, and the console lines that the step names.

## 1. Safari (about 20 minutes)

| Step | Do | Expected |
|---|---|---|
| 1.1 | Open `http://127.0.0.1:38790/index.html`, click the folder button, pick `~/games/tron2` | Copy progress (a copy from an earlier build copies only the three movies), then the Disney, LithTech and NVIDIA logos with sound (a key or a click skips one), then the main menu. Console: `opfs: copy done`, three `video: start`, `screen: ScreenMain` |
| 1.2 | Listen in the main menu | Music plays. Console: `audio: playing a long buffer (music)` |
| 1.3 | Single Player > New Game | The intro plays with sound and subtitles |
| 1.4 | In `m01-01`, click the game | Pointer lock. Console: `input: pointer locked`. The mouse turns the view |
| 1.5 | Walk with the keys of your layout (Z Q S D on AZERTY), jump, fire | The player moves as the keys say |
| 1.6 | Press Escape | Safari leaves pointer lock (no Keyboard Lock in Safari); the game menu opens |
| 1.7 | Resume, press F5 (quick save, as retail Tron; the page keeps F5 from reloading), reload the page, click Play (it starts from the copy of the earlier visit), then F9 | The save loads. Console: `persist: page wrote /persist/Save/...Quick.sav` before the reload |
| 1.8 | Fullscreen button, then Escape | Fullscreen ends and the game menu opens |
| 1.9 | Leave the page open in `m01-01` for 1 minute | Console every 10 s: `frame loop: ... fps`. Write down the fps and the `work median` |

## 2. Raw mouse (Chrome and Firefox, about 10 minutes)

Use a real USB or Bluetooth mouse, not the trackpad.

| Step | Do | Expected |
|---|---|---|
| 2.1 | Chrome, `m01-01`, click the game | Console: `input: pointer locked` and no `unadjustedMovement refused` line |
| 2.2 | Move the mouse slowly, then fast, over the same distance on the desk | The view turns by the same angle: no OS acceleration |
| 2.3 | Reload with `&mouse=adjusted` and repeat 2.2 | A fast move now turns further: OS acceleration is on |
| 2.4 | Repeat 2.1 to 2.3 in Firefox | If Firefox refuses raw motion, the console says `unadjustedMovement refused ... trying without it` |
| 2.5 | Compare the turn speed at the same in-game sensitivity with the native Mac build | About the same |

## 3. Sound with headphones (about 5 minutes)

| Step | Do | Expected |
|---|---|---|
| 3.1 | `m01-01`, headphones on, "Headphones (HRTF)" not ticked | Sounds pan left and right |
| 3.2 | Tick "Headphones (HRTF)" | Console: `audio: 3D panning model HRTF`. Sounds behind and in front now differ |
| 3.3 | Choose the default | Tell which model sounds better; the default is one line in `audio.mjs` |

## 4. Firefox storage prompt (about 3 minutes)

| Step | Do | Expected |
|---|---|---|
| 4.1 | New Firefox profile, open the page, pick the folder | Firefox asks to store data. Answer Allow |
| 4.2 | Console | `storage: persist() from ...: granted`, then `opfs: copy done` |

## 5. A weak GPU (about 15 minutes, if you have an Intel laptop or an older Mac)

| Step | Do | Expected |
|---|---|---|
| 5.1 | Chrome, main menu and `m01-01`, 1 minute each | Write down `frame loop` fps and `work median` |
| 5.2 | Repeat with `&env=LT_GL_NO_UP_POOL=1` | Same or lower fps. If higher, report it |

## 6. Native Mac build (about 10 minutes; it takes the screen)

The GL shim (user-pointer vertex pool) and the ClientFx fix of the light cycle derez are shared with this build.

| Step | Do | Expected |
|---|---|---|
| 6.1 | Run `m01-01` and `m01-02` | Same picture as before; no `GL error` in `lithtech.log` with `LT_DEBUG_GL=1` |
| 6.2 | Play the first light cycle race to a crash | The derez chunks fly out at a normal speed |
