# Installing and keeping warptempo_gui

This file is how warptempo_gui is installed, built, run for the first time and kept running on its two devices. It is a copy-paste recipe: paste one block at a time into a terminal on the laptop, read what it prints (the `#` lines say what to expect), and only then go on to the next. Blocks run from the root of this repository unless they say otherwise. How to use the program is not here: its keys' names, shown under the hovering pen, and [`HELP.md`](HELP.md) carry that.

The two devices are one Android tablet (a Galaxy Tab S10 FE), which runs the program, and an Arch Linux laptop, which builds the tablet's APK and renders with the headless `warptempo_cli`. The pieces' marker files live in their own public repository, [warptempo_projects](https://github.com/warptempo/warptempo_projects), and each device keeps its own clone of it. On the tablet the program itself commits, pushes and pulls those files (Save and Commit: the SAVE key's long press in the main window; Force Save and Commit: SAVE in the history view); the laptop never commits, taking the tablet's commits with plain git when it wants them. What git does not carry, the source audio and the scores in and nothing out, reaches the tablet as a file opened with the app, a WAV or a score's zip (Daily use), and a new tablet takes every piece's at once from `scripts/warptempo_setup` (Put the projects on it); a render is never brought back from the tablet: the laptop pulls the committed markers and renders the same file again.

Every value that belongs to one person's setup is an environment variable. Export these in your shell profile (`~/.bashrc` or the like) and open a new terminal:

| Variable | What it holds |
|---|---|
| `WARPTEMPO_TABLET_ADDR` | the tablet's wireless adb address, host:port (e.g. `192.168.0.20:5555`); read by `scripts/warptempo_setup` |
| `WARPTEMPO_TABLET_DEPLOY_KEY` | path of the tablet's GitHub deploy key; its `.pub` lies beside it; read by `scripts/warptempo_setup` |
| `WARPTEMPO_PROJECTS_PATH` | the laptop's projects folder: the `projects/` folder of its projects clone (e.g. `$HOME/.warptempo/warptempo_projects/projects`); read by `scripts/warptempo_setup` |
| `WARPTEMPO_KEYSTORE_BACKUP` | path of your backup copy of `~/.android/debug.keystore` |
| `WARPTEMPO_SIGNING_CERT_SHA256` | the SHA-256 fingerprint of that keystore's certificate, as keytool prints it |
| `ANDROID_SERIAL` | the tablet's USB serial (adb's own variable) |

adb obeys `ANDROID_SERIAL` on every command, so with it exported a plain `adb …` talks to the tablet over the cable, even when the wireless link is up too. Over wireless alone, name the device: `adb -s "$WARPTEMPO_TABLET_ADDR" …`. Until you know the serial (a new tablet, below), leave it unset.

## The laptop

The laptop builds the tablet's APK (The tablet, below) and renders with the headless `warptempo_cli`; it runs no window of the program.

### Packages

The CLI needs a C++23 compiler (GCC 12+ or Clang 16+), CMake 3.20+, pkg-config, fftw3 (with fftw3_threads) and git. Where the distribution's compiler is older than GCC 12 (Ubuntu 22.04 ships GCC 11), install `g++-12` or later and configure with `-DCMAKE_CXX_COMPILER=g++-12` added. Under WSL2 the CLI builds and runs from the Debian / Ubuntu packages. macOS is not supported.

The APK's build adds adb and the Android build's host tools: meson and ninja (the cross-built libraries), zip and unzip. The build renders nothing: the launcher icon and every key's drawing are Android's own XML drawables inside the repository, and the program's typeface is the tablet's own, so no renderer, no Rust and no font package is installed (resvg, ImageMagick and rustup were needed until 2026-11-30 and may be removed). The APK cross-builds every native library it links (The prebuilt libraries), so the laptop installs none of them; its Java libraries, Google's Material components, are fetched with the toolchain (The Android toolchain). The score tool (A movement's score, below) adds poppler for a PDF.

```bash
# Arch (the host it is developed on):
sudo pacman -S --needed base-devel cmake pkgconf git fftw \
    android-tools meson ninja zip unzip poppler
pacman -Q git cmake fftw android-tools meson ninja zip unzip poppler
# every line shows a version; "was not found" names a package still to install

# Debian / Ubuntu:
sudo apt install build-essential cmake pkg-config git libfftw3-dev \
    adb meson ninja-build zip unzip poppler-utils

# Fedora:
sudo dnf install gcc gcc-c++ cmake pkgconf-pkg-config git fftw-devel \
    android-tools meson ninja-build zip unzip poppler-utils
```

### Build

```bash
cmake -B build -S .
cmake --build build -j$(nproc)
# the laptop's one product: build/warptempo_cli
```

Leave `CMAKE_BUILD_TYPE` unset: the flags `-O3 -march=native -ffp-contract=off` are always on, and asserts stay live. A debug build goes in its own folder (`cmake -B build-debug -S . -DCMAKE_BUILD_TYPE=Debug`), never over `build/`. `-march=native` makes the binary fit this CPU alone, so build on the machine that runs it; `-ffp-contract=off` is what keeps a rebuilt binary rendering byte for byte what the last one did. What can still move the bytes, by a least significant bit here and there, is an upgrade of glibc or FFTW underneath: after one, re-render anything you mean to compare against.

There is no `make install`: the CLI is run from `build/`.

### Rendering

```bash
./build/warptempo_cli "path/to/project/source.wav"
# it renders the project's <title>.wav into its render/ folder, the active tab's trim applied:
# the file the tablet's render writes, through the same stages, to within a few ULPs
```

It reads the three sidecars beside the source it is given and writes nothing else into the project: no `.fingerprint`, and an older title's render in `render/` is left standing. A folder without its sidecars refuses with `Missing '<path>'`: a new project is begun on the tablet, from its WAV opened with the app (Daily use), whose first open writes them, and reaches the laptop as its commit.

A project is a folder directly under `projects_path`, named by its folder. It either carries the three sidecars `<stem>.warpmarkers`, `<stem>.phaseresetmarkers` and `<stem>.settings` beside `<stem>.wav`, or carries none and holds exactly one `.wav`, which makes it a new project whose first open on the tablet writes the three. A folder with some sidecars must have all three; any other shape refuses to open with the reason stated. The sidecars are program-written and strictly validated: a hand edit that breaks one fails the load, with the first error on stderr. A name that is `.` or `..`, begins or ends with whitespace, or holds a line break is not a project. The source is stereo WAV, 16- or 24-bit PCM, 44100 Hz or above; convert anything else once with an external tool (ffmpeg). The program writes into two folders beside the source: `render/` holds the deliverable, `<title>.wav` and its `.fingerprint`, and nothing else (other pairs there are deleted at the next publish); `tmp/` holds the batch renders the render player walks.

The laptop has no config file (the `~/.config/warptempo_gui/` folder of the laptop GUI's days was retired 2026-11-06): `scripts/warptempo_setup` finds the laptop's projects at `$WARPTEMPO_PROJECTS_PATH`, the score tool and `adb push` are given their paths on the command line, and the CLI reads no config at all.

On a new laptop, make the projects clone so that `$WARPTEMPO_PROJECTS_PATH` is its `projects/` folder. It is public, so the clone needs no key; plain git's fetches and pulls then go over SSH on port 443 with the laptop's deploy key (Trouble, "the laptop has no deploy key"):

```bash
git clone https://github.com/warptempo/warptempo_projects.git ~/.warptempo/warptempo_projects
git -C ~/.warptempo/warptempo_projects remote set-url origin ssh://git@ssh.github.com:443/warptempo/warptempo_projects.git
git -C ~/.warptempo/warptempo_projects config core.sshCommand "ssh -F /dev/null -i ~/.ssh/warptempo_projects_deploy_key -o IdentitiesOnly=yes -o UserKnownHostsFile=~/.ssh/known_hosts"
# the last line makes plain git in the clone use the deploy key
```

The audio is not in the repository: put each piece's source `.wav` into its folder under `projects/`, named `<stem>.wav` after the stem its sidecars share (a piece begun from a dropped WAV is `<name>/<name>.wav`). `main` is the only branch; the program refuses any other.

### A movement's score

The score viewer (the SCORE key; [`HELP.md`](HELP.md)'s Score) shows the pages of a sheet-music video or of a PDF of the printed score. Make the pages once per video or PDF with the tool (python3 with numpy and Pillow; ffmpeg and ffprobe on the PATH for a video, poppler's `pdftoppm` and `pdfinfo` for a PDF). From a video it writes `page001.jpg`, `page002.jpg` … (grayscale JPEG, each page already the size the tablet's viewer shows it at, about a tenth of the PNG the tool wrote before), `pages.txt` and `audio.wav` (the video's soundtrack, which the viewer plays: 16-bit stereo at the soundtrack's own rate, 265 MB for a 23-minute symphony) into the folder it is given, creating it, and prints one line per page found:

```bash
tools/score_extract.py "<the video or the PDF>" "$WARPTEMPO_PROJECTS_PATH/<piece>/score" --fit 2304:1028
# --fit: the score's page box on the tablet (below); a few minutes for a 4K video; the last line: "wrote N pages, pages.txt and audio.wav to …"
# (for a PDF: "wrote N pages and pages.txt to …")
```

It needs no other option: a page is a still frame that carries bar lines, so a cover, a title card or a flash is left out by itself, and each page holds the video from where it first shows until the next one shows, so the pages cover the whole video. A second run reuses the first one's scan. `--fit` is the box the score's page shows a page in, between its top bar and its foot row, in device pixels: 2304x1028 on the tablet since 2026-12-06. For another screen or scale, open the score viewer there once and read its box off the log (`adb logcat -s warptempo:I`), the line `score page box <W>x<H>`, then run the tool again with `--fit` and that pair. The tool's own default, 2304x1166, is the tablet's box of 2026-11-20, which the score no longer has, so give `--fit` always; a page sized for another box is fitted when it is shown, scaled as it is decoded. A rerun deletes the folder's old `page<NNN>.png`, and the score's zip, unpacked on the tablet, deletes the tablet's (below).

From a PDF (the file starting `%PDF-`; `--rate` is refused, `--fit` and `--url` work as for a video) the tool cuts each printed page between its systems: one scale for the whole PDF, set by its tallest system, so a page the viewer shows holds whole systems with their staves at one size, the first staff at the same height, and the next system's top may show cut off at the bottom as a preview; a page whose systems the tool cannot read (a recitative's short systems) is cut where the other pages are cut on average, each cut moved to a blank row where one lies within reach and else left where it stands, so that page may be cut through a staff and an occasional slice may repeat part of another; a page of the PDF without staves (the cover, a preface, a catalog) is left out, with one line saying so. Its folder has no `audio.wav` (a rerun into a folder that held one deletes it, as the score's zip, unpacked on the tablet, deletes the tablet's), so the viewer turns its pages by hand.

SCORE, the top row's key after READ-ONLY, is live once the piece's folder holds `score/pages.txt`, with nothing typed: a score added by its zip at once (Daily use), one placed by setup at the piece's next open. For another movement of the same video, open that movement's piece, open Settings (a key of the top row), tap Score Path and type its value in the dialog that opens, `../<the first piece>/score` (for instance `../550 - 1/score`), ending it with OK; the path is relative to the piece's folder, and an empty value turns the score off. Score is live once the folder is read; a path with no score folder behind it is kept and says so in a notice, and a folder whose `pages.txt` is out of the tool's grammar, or misses a page it names, is refused in that dialog. At a piece's open such a folder only means no score (the Score item dimmed, one line in the log); the piece loads as ever. A score folder without a playable `audio.wav` (missing, or not 16-bit stereo at `pages.txt`'s rate) is still a score: the viewer turns its pages by hand, and one line in the log says why. `score_path`, the page range and each tab's remembered position (with a soundtrack the exact point it was left at, else the start of the page shown) live in the piece's `score/viewer.txt`, written by the app at every change and never saved with the piece, committed, zipped or carried by the setup script: the tablet keeps its own (a score added by its zip sets that piece's `score_path` to `./score`, its own folder), and a missing or damaged one only means the defaults (a damaged one says so in the log and is rewritten at the next change). The TRIM key's named trim presets live beside them in the piece's `trim/presets.txt`, likewise written by the app and never committed (the projects repository ignores `projects/*/trim/`) or carried: a damaged one reads as no presets, with one line in the log, and is rewritten at the next change. The score reaches the tablet as a zip (Daily use): `tools/score_extract.py --zip` packs the pages, `pages.txt` and `audio.wav`, and the tablet's unpack deletes there what the zip no longer holds: a page `pages.txt` does not name, and the `audio.wav` of a folder now made from a PDF. `scripts/warptempo_setup` carries every piece's score folder to a new tablet the same way.

### Restoring a laptop

After an OS reinstall, install the packages (above), then restore these from your backup before anything else:

- `~/.android/debug.keystore` (the key that signs the APK) and `~/.android/adbkey` (the tablet already trusts it)
- the laptop's deploy key pair, `~/.ssh/warptempo_projects_deploy_key` and its `.pub`
- the tablet's deploy key pair at `$WARPTEMPO_TABLET_DEPLOY_KEY`, and the keystore copy at `$WARPTEMPO_KEYSTORE_BACKUP`
- this repository, with `deps/prebuilt/` if you keep it (else rebuild it: The tablet)
- the projects clone, with its audio and renders
- the Android toolchain's folder, `~/.local/android`, restored to the same path: its `cache/` and `maven/` hold every pinned download, so The Android toolchain's bootstrap fetches nothing

```bash
ls -l ~/.android/debug.keystore ~/.android/adbkey ~/.ssh/warptempo_projects_deploy_key "$WARPTEMPO_TABLET_DEPLOY_KEY"
ls -d "$WARPTEMPO_PROJECTS_PATH"
# the projects folder of the clone scripts/warptempo_setup reads
```

```bash
projects="$WARPTEMPO_PROJECTS_PATH"
git -C "$projects/.." fetch
git -C "$projects/.." status -sb
# first line:  ## main...origin/main
# "[ahead N]"  = commits here GitHub has not got
# "[behind N]" = GitHub has newer: git -C "$projects/.." pull --ff-only takes them
# "Are you sure you want to continue connecting": check the fingerprint is one of GitHub's,
#   SHA256:+DiY3wvvV6TuJJhbpZisF/zLDA0zPMSvHdkr4UvCOqU (ed25519)
#   SHA256:p2QAMXNIC1TJYWeIOttrVc98/R1BUFWu3/LiyKgUfQM (ECDSA)
#   SHA256:uNiVztksCsDhcc0u9e8BujQXVUpKZIDTMczCvj3tD2s (RSA)
#   then type yes. Anything else: type no and stop.
# "Permission denied (publickey)" = the deploy key is missing (Trouble)
```

Then build the CLI (Build, above) and render a piece with it (Rendering). With the cable in, `adb devices` shows the tablet's serial, then `device`: the restored `adbkey` means the tablet still trusts the laptop.

## The tablet

### The Android toolchain

```bash
bash deps/toolchain/bootstrap.sh
# no sudo; into ~/.local/android. About 1.1 GB downloaded (NDK, build tools, android.jar,
# a JDK, and the 54 files of Google's Material components and what they need), about 3 GB
# on disk, every download checked against a pinned checksum. Safe to run again: it skips
# what is there. The last lines list
#   NDK 29.0.14206865, build-tools 36.0.0, android.jar API 35, material <the folder>
```

### The prebuilt libraries

The APK links fftw, freetype, harfbuzz, pixman, cairo and git (OpenSSL 3.6.4's libcrypto under libssh2 1.11.1 under libgit2 1.9.7) statically from `deps/prebuilt/`, which is not in the repository. `THIRD_PARTY.md` lists each with its licence, and the Java libraries beside them. (A `libresvg.a`, `resvg.h` and `resvg.pc` left in `deps/prebuilt/` by a build from before 2026-11-30 are read by nothing; delete them at will.)

```bash
ls deps/prebuilt/arm64-v8a/lib/libgit2.a
# present: skip the next line. Missing: build them all (about 12 minutes)
bash deps/build_all.sh
```

### The signing key

The tablet accepts an update only when it is signed by the same key as the installed app. That key is `~/.android/debug.keystore`.

```bash
~/.local/android/jdk/bin/keytool -list -v -keystore ~/.android/debug.keystore -storepass android | grep -c "$WARPTEMPO_SIGNING_CERT_SHA256"
# expect:  1
# 0, or "Keystore file does not exist": restore it, then run the line above again
mkdir -p ~/.android && cp "$WARPTEMPO_KEYSTORE_BACKUP" ~/.android/debug.keystore
```

Never let a build make a new one: an APK signed by another key will not install over the app, and uninstalling the app deletes everything it holds on the tablet. `build_apk.sh` refuses to mint a key when none is there. Only for a brand-new app identity (a first install, nothing on the tablet to keep) run it once as `WT_NEW_KEYSTORE=1 bash apk/build_apk.sh`, then copy the new keystore to `$WARPTEMPO_KEYSTORE_BACKUP` and record its fingerprint, the `SHA256:` line of the keytool command above without the `grep`, in `WARPTEMPO_SIGNING_CERT_SHA256`. (`WT_KEYSTORE` points the build at a keystore elsewhere.)

### Build the APK

```bash
bash apk/build_apk.sh
# six VERIFY steps, then near the end "APK: …/apk/build-android/warptempo.apk"
# "no keystore at …": do The signing key
```

### A new tablet

For a new tablet, a replacement, or this one after a factory reset.

```bash
# 1. first boot: join the wifi, sign in to Google, skip every restore or transfer offer
# 2. Settings > Security and privacy > Auto Blocker > OFF (it blocks USB debugging);
#    if it offers to turn itself back on in 30 minutes, press Cancel
# 3. Settings > About tablet > Software information > tap "Build number" 7 times;
#    Settings > Developer options > USB debugging > ON
#    (optional: Default USB configuration > Transferring files, or the "charging via USB"
#    notification comes back at every plug-in)
# 4. Settings > Lock screen and AOD > Screen lock type > None. With a lock, closing the
#    cover locks the tablet, and Samsung cuts USB debugging while it is locked.
```

```bash
# 5. connect the cable; on the tablet: "Allow USB debugging?" > Always allow > Allow
adb devices
# one line: the tablet's serial, then "device" ("unauthorized": accept the prompt).
# Export that serial as ANDROID_SERIAL in your profile now.
adb shell settings list secure | grep rampart
# with Auto Blocker really off, every line printed ends in 0
# if step 4's menu hid "None" behind a PIN:
#   adb shell locksettings clear --old <PIN>
#   adb shell locksettings set-disabled true
```

```bash
# 6. sound: only media may make a noise. Settings > Sounds and vibration: sound mode Sound;
#    Notification 0, System 0, Ringtone and Alarm lowest; "Use volume buttons for media" ON.
#    Notification and system from the laptop:
adb shell cmd media_session volume --stream 5 --set 0
adb shell cmd media_session volume --stream 1 --set 0
# 7. Settings > Display > Font size and style > Font style > Default (the keys and the
#    dialogs follow the system's typeface; the ruler's digits and the markers' labels are drawn
#    in the system's default typeface and do not see a custom style, so a custom one would
#    part the two). Font size to taste: every text follows it. Software update: auto download OFF (an update can change audio and
#    USB behaviour; update by hand when you can test). Screen timeout to taste. Pair Bluetooth (Bluetooth headphones, below).
#    Settings > Display > Motion smoothness > Adaptive: the app runs the panel at 90 Hz, and
#    under Standard the panel tops at 60 Hz whatever the app asks. The app's frames come three
#    refreshes of the 90 Hz panel apart, 30 a second at frame_beat=3, the safe beat, or 45 at 2 (no default is named: a first run takes the defaults file's value, the snapshot of the tablet); on
#    Standard every second refresh of 60 gives 30 at either value, but the beat is counted, stamped
#    and measured on the 90 Hz panel, so Adaptive stays.
#    The same from the laptop (0 = Standard, 1 = Adaptive):
adb shell settings put secure refresh_rate_mode 1
```

```bash
# 8. install the app over the cable (build it first)
adb install -r apk/build-android/warptempo.apk
# expect:  Success
# Play Protect or "unknown app": More details > Install anyway
```

A tablet of another model is a risk in three places. Another panel: `frame_beat` counts refreshes of a 90 Hz panel, one unit of the canvas is 2 device pixels on this one (its density), and the score's pages are pre-sized to this one's box by `--fit` (A movement's score: read the new box off the log and make the pages again). Another screen width: the unfinished pieces restart (Daily use, its last paragraph). A newer Android: the app targets API 34 (`deps/toolchain/00_env.sh`, which says why), and a newer release may treat an app of that target differently; open a piece, play it, save and commit before you rely on it.

### Put the projects on it

`scripts/warptempo_setup` makes the tablet ready in one command, with no verb. It reads the laptop's projects from `$WARPTEMPO_PROJECTS_PATH`, finds the tablet on the cable first, then at `$WARPTEMPO_TABLET_ADDR`, and runs only from a terminal. It shows its plan (every file it would delete or copy over, the settings file it would write, the audio and the scores) and asks `Proceed? [y/N]`; any answer but `y` changes nothing, and nothing is backed up. `-n` shows the plan alone and asks nothing; `-v` adds the commands under each line. It starts the app once if it never ran (with no piece yet, it closes), places a fresh clone of GitHub's projects on the tablet, gives the tablet its deploy key from `$WARPTEMPO_TABLET_DEPLOY_KEY`, corrects the tablet's config (the projects repository, and each line of the repository's `assets/device_config_defaults` — the app's first-run values, below — but `projects_repo`, `projects_path` and `last_project`, where its key has no line (a line already there is kept, whatever it holds), and no retired key — `gui_scale=` of 2026-11-30, with the lamp word `tips` taken out of the `lit_lamps=` line (The config, below), the seven of 2026-11-29 (`true_colors=`, `calibration=` and the background sound's five, `noise=` to `noise_crossfade_s=`; The config, below) and the `bevel_light=`, `bevel_dark=`, `strip_pad=`, `rain_fade_in_ms=`, `rain_fade_out_ms=`, `rain_level=`, `rain_crossfade_ms=`, `noise_crossfade_ms=`, `role=`, `waveform_column_px=`, `waveform=`, `chrome=`, `caption=`, `tooltip_gap=` and `audio_level=` lines deleted among them), copies every piece's source WAV and score folder (its `pages.txt`, the pages it names and its `audio.wav`, never `viewer.txt`) and starts the app. If you have no tablet key yet, make one as the laptop's (Trouble, "the laptop has no deploy key") with `-f "$WARPTEMPO_TABLET_DEPLOY_KEY"`, titled `tablet` on GitHub, with write access.

```bash
scripts/warptempo_setup -n
# the plan alone, and nothing on the tablet changes
scripts/warptempo_setup
# the same plan, then "Proceed? [y/N]": read it, then type y. The last line starts "done:"
```

Then check. On the tablet, tap HISTORY in the top row (hold the S Pen just above a key to read its name); after a moment SAVE there is no longer grey (its name: Force Save and Commit) and no dialog reports a GitHub failure. From the laptop:

```bash
adb logcat -d -s warptempo:I | grep -E 'working_column|GitHub'
# a line with working_column= (a piece opened), and none with "GitHub refused", "GitHub offline" or "GitHub could not be checked"
adb shell run-as com.warptempo.gui cat /data/user/0/com.warptempo.gui/files/warptempo_gui/config
# seven lines, in this order (the values here an example; a first run writes the lines of the repository's assets/device_config_defaults, below):
#   projects_repo=github.com/warptempo/warptempo_projects
#   projects_path=/storage/emulated/0/Android/data/com.warptempo.gui/files/projects
#   last_project=<the piece open>
#   waveform_grow=1               (required; the waveform's antialiasing grow in device pixels, a multiple of 0.25 in [0, 2]; the first run and setup write the defaults file's value; change it in the app)
#   palette=system                (required; the colors the app wears, system or material; the first run and setup write the defaults file's value; change it in the app, read at the next launch)
#   frame_beat=3                  (required; the frame rate, 3 refreshes of the 90 Hz panel a frame, 30 a second, or 2, 45 a second; the first run and setup write the defaults file's value; change it in the app, read at the next launch)
#   lit_lamps=                    (required; the lamps standing lit, magnify,follow,restrict,release in that order, comma-separated, empty all dark; follow and restrict never together; the first run and setup write the defaults file's value; the lamps change it)
# /storage/emulated/0 and /sdcard are one folder; the tablet's clone is its files/ folder.
```

### The config

The program's config is the tablet's, `files/warptempo_gui/config` in the app's private folder (`/data/user/0/com.warptempo.gui/files/warptempo_gui`, beside the deploy key), reachable only through `adb shell run-as com.warptempo.gui` (the APK is a debuggable build). Change it in the app (SETTINGS, a key of the top row), not by editing the file: a hand edit is for when the app is stopped, and a bad line stops the app. Seven lines, in this order (`projects_repo=`, `projects_path=`, `last_project=`, `waveform_grow=`, `palette=`, `frame_beat=`, `lit_lamps=`), every one required: a missing line stops the startup, naming it. `palette=` AND `frame_beat=` JOINED 2026-12-04 (the colors the program wears, then one of three: the tablet's own palette, a frozen copy of it, Google's own default scheme, and since 2026-12-05 one of two, `frozen` dropped and `tablet` renamed `system`; and the frame rate, 30 or 45 a second): a config from before them stops the startup on the missing line, so an APK built from then on is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which appends the defaults file's lines for them (`palette=system` and `frame_beat=3` now), and then starts the app (Update the app, below). `waveform_dim=` JOINED AND WAS RETIRED 2026-12-02 (the strength of the lit waveform's dim, a setting for part of that day while it was tuned on the glass; the dim was then removed, the lit waveform wearing the full ink): a config still carrying the line stops the startup as an unknown key, so an APK built from then on is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which deletes the line and then starts the app (Update the app, below). `gui_scale=` AND THE LAMP WORD `tips` WERE RETIRED 2026-11-30 (the port to Android's own Material design: the program's scale is the display's own density, read at every launch, and the keys' names show under the hovering pen always, with no lamp for them): a config still carrying the `gui_scale=` line, or `tips` in its `lit_lamps=` line, stops the startup, so an APK built from then on is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which deletes the line and the word and then starts the app (Update the app, below). SEVEN KEYS WERE RETIRED 2026-11-29: `true_colors=` and `calibration=` (the sRGB -> Display-P3 conversion and the display calibration: the window is an ordinary sRGB layer and the program converts nothing) and the background sound's five, `noise=`, `noise_level=`, `noise_restore_level=`, `noise_attenuation_level=` and `noise_crossfade_s=` (the program plays no background sound): a config still carrying any of them stops the startup as an unknown key, so after installing an APK built from then on and BEFORE ITS FIRST LAUNCH run `scripts/warptempo_setup`, which deletes the seven lines from a tablet that still carries them (or delete them by hand, the app stopped). `osk_key_w=`, `osk_key_h=` AND `osk_font_px=` WERE RETIRED 2026-11-26 (the on-screen keyboard's key box and label size, settled as the program's own numbers: the program's key turned on its side, 28 U by 36 U, and 12 U): a config still carrying one of them stops the startup as an unknown key, so after installing an APK built from then on and BEFORE ITS FIRST LAUNCH run `scripts/warptempo_setup`, which deletes the three lines (or delete them by hand, the app stopped). `lit_lamps=` JOINED 2026-11-24 (the standing lamps' words, the config's last): a config from before it stops the startup on the missing line ("missing required key"), so run `scripts/warptempo_setup` before the first launch of the APK that has it, or with the program not running add `lit_lamps=` by hand (`scripts/warptempo_setup` adds it on the tablet, the defaults file's line). THE STANDING RULE FOR ANY ADDED KEY: the key is required from the build that reads it, so the tablet's existing config lacks its line and the app refuses to start until `scripts/warptempo_setup` has appended it (setup appends each missing line of the defaults file at the config's end, the tablet's own values kept); the app's next launch rewrites the whole file in the writer's order and spelling (at every startup a config that is not byte for byte what the app would write is written once, its values untouched; the log says "Device config rewritten in the writer's order"), and after that launch `tools/snapshot_device_defaults.sh` accepts the tablet's file, its key column being the tracked file's exactly. `key_height=`, `key_width=`, `run_gap=`, `lamp_hold_ms=`, `tooltip_delay_ms=`, `sweep_highlight=` AND `waveform_fade_px=` WERE REMOVED 2026-11-22 (the seven settings under tuning, each built in at its settled number: the buttons 36 x 28 U and their runs 6 U apart, Arc's own; the lamps' hold 85 ms, the tablet's; the tooltip's waits GTK's own, 500 ms, or 60 ms once a tooltip has shown; the sweep's lightening Arc's own 3 %; the waveform's fade over the whole zoom from one level to the next): a config still carrying any of them stops the startup like any unknown key, so with the program not running delete the lines (`scripts/warptempo_setup` deletes them on the tablet). `theme=` AND `icons=` WERE REMOVED 2026-11-21 (one look, Arc-Dark; one icon set, Papirus): a config still carrying either stops the startup like any unknown key, so with the program not running delete both (`scripts/warptempo_setup` deletes them on the tablet). `bright_mix=` WAS REMOVED 2026-11-21 (the mix fixed at 100: the program paints the theme's own numbers): a config still carrying it stops the startup on the unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `audio_level=` WAS REMOVED 2026-11-11 (the level of the program's own sound, set by the icon row's AUDIO slider, retired with the slider: the program plays its files at their own level): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `tooltip_gap=` WAS REMOVED 2026-11-07 (the space between a tooltip and the button it stands above, a setting under tuning for part of that day, settled at 1 U, two of the tablet's pixels, and built in): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `waveform_switch_px=` WAS REMOVED 2026-11-14, the day it joined (the waveform's switch width, built in at 2 device pixels): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `waveform=` WAS REMOVED 2026-11-01 (the waveform color presets dropped: the program has one palette, Ableton Live's colors, built in): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `waveform_column_px=` WAS REMOVED 2026-11-01 night (the waveform's column width, a tuning key required for part of that day, settled at one device pixel: every column and stem of the waveform is one device pixel at every scale): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `role=` WAS REMOVED 2026-10-30 (one device runs the program, so no device is a mirror): a config still carrying it stops the startup like any unknown key, so with the app stopped delete the line (`scripts/warptempo_setup` deletes it). `rain_fade_in_ms=`, `rain_fade_out_ms=`, `rain_level=`, `rain_crossfade_ms=` AND `noise_crossfade_ms=` WERE THE BACKGROUND SOUND'S FIRST KEYS (2026-10-28, renamed and settled within the day, the sound itself retired 2026-11-29): a config still carrying one stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes them on the tablet). The lit lamps' glow, a tuning key of 2026-10-23 (named with the retired keys under Migrating), WAS REMOVED 2026-10-26, settled at 4 and built in (the glow itself went 2026-11-01 with the lamps, the keys now flat): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `cue_triangle_rows=`, `cue_triangle_aa=`, `cue_text=`, `cue_lead=` and `cue_shadow=` WERE REMOVED 2026-10-26 (the cue tuning keys of 2026-10-26: `cue_shadow=` settled that morning at on; `cue_triangle_rows=`, `cue_triangle_aa=`, `cue_text=` and `cue_lead=` settled the same day at 8 rows authored at 300 %, the staircase, 22 and a gap of 8, now built in): a config still carrying any of them stops the startup like any unknown key, so with the program not running delete the lines (`scripts/warptempo_setup` deletes them on the tablet). `strip_pad=` WAS REMOVED 2026-10-23 (a tuning key, the toolbar's pad, 2026-10-22 to 2026-10-23; the pad was then built in at 13 Windows pixels, 39 device pixels at 300 %): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). THE TUNING KEYS `bevel_light=` AND `bevel_dark=` WERE REMOVED 2026-10-23 with the walnut chrome (required 2026-10-21 to 2026-10-23), and `text_shadow=` beside them 2026-10-22: a config still carrying any of them stops the startup like any unknown key, so with the program not running delete the lines (`scripts/warptempo_setup` deletes them on the tablet). THE COLOR KEY WAS RENAMED AND THE CAPTION KEY REMOVED 2026-10-21: `chrome=` is `waveform=` (its value unchanged), and `caption=` is gone with the title bar's color schemes (the program draws no title bar since 2026-10-24); a config still carrying `chrome=` or `caption=` stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes both on the tablet; `waveform=` itself went 2026-11-01, above). (`font=` was removed 2026-10-12: Liberation Sans is the only face, built in; an old line stops the startup like any unknown key, so with the program not running delete it. `icons=` was removed the same day, was a key again from 2026-11-17 and was removed again 2026-11-21, above.) There is one window style, Android's own Material design, and no key chooses it; `palette=` chooses its colors. (The keys were renamed once before, 2026-10-13: `caption=` was `scheme=` and `chrome=` was `palette=`; a config still carrying a `scheme=` line stops the startup like any unknown key, so with the program not running delete the line. `palette=` is a key again since 2026-12-04, with its own three words: an old color name on that line stops the startup as a word outside its grammar.)

| Key | What it is |
|---|---|
| `projects_repo=` | the projects repository the history view commits to |
| `projects_path=` | the absolute folder whose subfolders are the projects |
| `last_project=` | the folder name opened last, written by the program at every open |
| `waveform_grow=` | how far the waveform's drawn shape is grown on every side before its edge pixels take their coverage, in device pixels (the one length on the waveform that is a setting: the waveform's bars are counted in the screen's own pixels while its lines and the rest of the window scale with the display's density, so the waveform keeps this one number of its own, and keeps it for good, since another tablet may not have this screen's density): a multiple of 0.25 in [0, 2] written as the shortest exact decimal (`0.5`, `0.75`, `1`, `1.25`; never `0.50` or `.5`); 1 the thickness chosen beside the two-pixel lines of the window; 0.5 the thickness at which the neighboring pixels share the weight exactly, 0.75 a step thicker than the picture of Ableton Live at 125 % Windows scale (which sits between the two at 0.625). Required; set it in the app, live: the Settings page's Waveform Grow line lists 0 up to 2 in steps of a quarter, a tap applying one at once; any other spelling stops the startup |
| `palette=` | the colors the program wears, one of two words: `system`, the default, the tablet's own palette as it stands (Material's dynamic color, as other apps wear it); `material`, Google's own default scheme, its purple, the reference. (`tablet` and `frozen` were retired 2026-12-05: `tablet` is now `system`, and `frozen`, the tablet's palette as read on 2026-12-03 kept inside the program, is gone; a config still carrying either is turned into `palette=system` by `scripts/warptempo_setup`.) Read once at each launch, before the window is made, so a change takes effect at the next launch. Required; set it in the app: the Settings page's Palette line lists System and Material, a tap writing one for the next launch; any other word stops the startup |
| `frame_beat=` | the frame rate, as the number of refreshes of the panel (pinned at 90 Hz) each frame is followed by: `3`, the safe beat, 30 frames a second, or `2`, 45 a second (no default is named: a first run writes the defaults file's value, the snapshot of the tablet's own config, `2` today); one rate for every frame, whatever it draws (at 45 a frame with MAGNIFY lit can take longer than a frame on this tablet). Read once at each launch, so a change takes effect at the next launch. Required; set it in the app: the Settings page's Frame Rate line lists 30 and 45, a tap writing one for the next launch; any other value stops the startup |
| `lit_lamps=` | the sticky lamps standing lit: their words, `magnify`, `follow`, `restrict` and `release`, in that order, comma-separated with no space, each at most once, `follow` and `restrict` never together; empty is every lamp dark. Seated at every project's open and written at every lamp's edge; TRIM, ADD SEL, VALUE DRAG, GRID ITERATIONS and every overlay and modal are no word of it and stand dark or closed at every open. The first run writes the defaults file's value. Required; set by the lamps themselves, live — the Settings page has no line for it; any other spelling stops the startup |
There is no theme setting and no scale key, and one color key, `palette=`: the program wears Android's own Material design, by default in the tablet's own palette (`palette=system`: Material's dynamic color, applied whole at every launch, the palette the wallpaper's palette sets, as other apps wear it, light or dark as the system is set; a change of the tablet's palette while the program is open ends the program, the next launch wearing the new palette), or in Google's own default scheme (`palette=material`, the manifest's theme, which the starting window wears under either word); under `system` the ground changes once at the launch, from the starting window's baseline to the tablet's; no palette is frozen into the APK (2026-12-05); `apk/res/values/themes.xml`'s head says who wins where. A switch of the system's light or dark mode while the program is open is followed whole only at its next launch. The program runs at the display's own density, and the waveform's place is painted in the theme's roles, whichever palette stands (`canvas_tones_from_scheme` in `src/gui/gui_theme.h`, each told at its line); no theme file, folder or key exists (`theme=`, `icons=` and `bright_mix=` WERE REMOVED 2026-11-21, above). The tablet's old `files/warptempo_gui/themes/` folder, where one stands, is orphaned data nothing reads; remove it by hand if wanted. The `chromes/` and `captions/` folders the color picker kept until 2026-10-14 are never read; delete them at will.

The drawings ship inside the APK as Android's own vector drawables and are never copied: Google's Material Symbols at Material's grade for the system's light or dark mode, grade 0 for the light mode in `apk/res/drawable/ic_*.xml` and grade -25 for the dark mode under the same names in `apk/res/drawable-night/` (Android picks the folder by the mode by itself), one line a use in the list `tools/icons/material_symbols.txt`, both folders written by `tools/icons/import_material_symbols.py` from a pinned commit of Google's repository (rerun it after editing the list to re-pick one; it needs the network); the app's two own drawings (`ic_own_*.xml`, Restrict and Jump to Defining Marker) are kept by hand at both grades in the same two folders, and the importer never touches them; the launcher's icon is XML too (`apk/res/mipmap-anydpi-v26/ic_launcher.xml`). The APK packs one asset, `device_config_defaults`.

The typeface ships with nothing either: at every launch the program asks Android for its default sans-serif and opens that file for the ruler's digits and the markers' labels (the keys and dialogs wear it by themselves). A tablet that cannot give one stops the launch with one line in its log beginning "the canvas's face"; a launch that could prints one line beginning "the canvas's faces", naming the file.

A `noise/` folder (`files/warptempo_gui/noise/`) that a tablet still holds from the days of the background sound is dead data the program never reads and `scripts/warptempo_setup` neither writes nor deletes; remove it by hand if wanted.

The first run writes the file's lines of the repository's `assets/device_config_defaults` — the same seven keys in the same order, their values the tablet's own config as last snapshotted (`tools/snapshot_device_defaults.sh <adb serial>` refreshes it from the tablet at the end of each arc of work, and the changed file is committed with it; the APK packs the file and the app reads it at every launch, so a file that breaks the grammar stops the startup like a bad config). Its `projects_path=` is `/storage/emulated/0/Android/data/com.warptempo.gui/files/projects`, the `projects/` of the app's external files folder, where `scripts/warptempo_setup` places the tablet's clone; its `last_project=` names the piece the tablet had open, and a fresh tablet without that folder opens its first valid project instead. Change every key but `last_project` in the app (SETTINGS, a key of the top row, lists each key by its name over its value; a tap on one opens its value to edit, or, for Waveform Grow, Palette and Frame Rate, lists the key's values, a tap applying one (Palette's and Frame Rate's at the next launch); `lit_lamps` has no line there: the lamps set it). A hand edit is for when the app is stopped (it rewrites the whole file at every commit), and a line that breaks the grammar stops the app at startup, naming the line in its log (`adb logcat -s warptempo:I`).

### Wireless adb

The tablet has one USB-C port, so the cable and a USB stick or DAC cannot share it.

```bash
adb tcpip 5555
# unplug the cable, then:
adb connect "$WARPTEMPO_TABLET_ADDR"
adb devices
# the address, then "device". It is lost at every tablet reboot: plug in and repeat.
# The address is in Settings > About tablet > Status information > IP address; a new
# tablet gets a new one: change WARPTEMPO_TABLET_ADDR in your profile.
```

### Update the app

```bash
bash apk/build_apk.sh
adb install -r apk/build-android/warptempo.apk
adb shell am start -n com.warptempo.gui/.MainActivity
adb logcat -s warptempo:I
# the app's log, live; Ctrl+C stops it. Over wireless, add -s "$WARPTEMPO_TABLET_ADDR" after adb.
```

An APK that adds a key to the device config (The config, above), or retires one, needs `scripts/warptempo_setup`: the app refuses to start on a missing line and on a line it no longer knows. The clean order, because setup's last step starts whatever app is installed: build the APK, `adb install -r` it AND DO NOT START IT, then run `scripts/warptempo_setup` from the same tree and read its plan (it must show the settings file rewritten), then answer `y`; it corrects the config and starts the app. Run the other way round, setup starts the old app on the new config, which refuses the start with one line in the log and writes nothing; the install and a launch after it then work. THE APK OF 2026-11-30 (the port to Android's own Material design) IS SUCH A ONE: it retires `gui_scale=` and the lamp word `tips`. SO IS THE FIRST APK WITHOUT `waveform_dim=` (2026-12-02): it retires that key, and setup deletes its line. SO IS THE FIRST APK WITH `palette=` AND `frame_beat=` (2026-12-04): it adds those two keys, and setup appends the defaults file's lines for them; its plan must show both lines. SO IS THE FIRST APK WITHOUT THE PALETTE WORDS `tablet` AND `frozen` (2026-12-05): it retires both words, and setup turns a config's `palette=tablet` or `palette=frozen` into `palette=system` (`RETIRED_PALETTES`, beside the retired lamp word's correction); its plan must show the settings file rewritten.

HOW THE APP WAS STARTED DECIDES WHAT ANDROID'S BACK DOES ON THE MAIN PAGE, for as long as that start lives. Started from its icon, Back sends it to the background, as any app (stock Android; it keeps running, and it ends when its card is swiped away on the Recents screen, which asks nothing). Started by `adb shell am start` (the line above, and setup's last step), Android's own answer is to close it, and the app then asks about unsaved work first. For the everyday behavior after an install, swipe the card away and start the app from its icon.

AT THAT APK'S FIRST LAUNCH, read the log (`adb logcat -d -s warptempo:I warptempo:F`): one line prints the platform's numbers the program now takes ("the platform's numbers: density N %, touch slop N px, double-tap slop N px, double-tap timeout N ms, minimum scaling span N px, long-press timeout N ms"), one names the typeface it opened ("the canvas's faces: ..."), and a line beginning "the canvas's face" or naming the canvas's color roles under FATAL is why a launch stopped.

### Bluetooth headphones

For the AirPods Pro: SBC, encoded in software (architect 2026-11-25). Three settings on the tablet, under Settings > Developer options:

1. **Disable Bluetooth A2DP hardware offload: ON.** Set it once: it takes effect at once and survives reboots (`persist.bluetooth.a2dp_offload.disabled=1`).
2. **Bluetooth Audio Codec: SBC, after every connect.** The tablet does not remember the choice: every reconnect comes back on AAC. Bluetooth Audio Sample Rate stays at 44.1 kHz, the only rate the AirPods accept.
3. **Disable absolute volume: ON.** The tablet's volume and the Bluetooth device's own volume are then two separate controls, not one shared. Kept on by preference, not by measurement (architect 2026-11-27: "I'm not sure if it's helping ... I do feel like it seems better. In either case, it's certainly not hurting.").

That codec row is the check before playing. The app cannot make it for you: an app cannot read the active codec (only system apps can), cannot see Samsung's bitrate cuts (they are in the system log alone), and cannot hear a silent right bud (the AirPods relay between the buds themselves).

From the laptop:

```bash
adb -s "$WARPTEMPO_TABLET_ADDR" logcat -d | grep -E "SOFTWARE_ENCODING_DATAPATH|a2dp_sbc_send_frames"
# expect A2DP_SOFTWARE_ENCODING_DATAPATH, then every 30 s a line with level 0, avoid false, bitpool 53
# level 2 with bitpool 35: the link is weak (below)
```

SBC everywhere, and the buds stay in. A room away from the tablet a weak link can break the AirPods' left-to-right relay: it happened once on 2026-11-25, the stack cutting the bitpool to 35 for about a minute, while the tablet kept sending stereo throughout. To bring the right bud back, switch Bluetooth Audio Codec to AAC and back to SBC, which restarts the stream. The AirPods' noise cancelling works on with the link down, so staying in is the better trade than taking them out.

Why SBC, and why in software:

- The tablet offers SSC, LDAC, aptX, AAC and SBC; the AirPods accept AAC and SBC alone. Of those two the architect judged SBC the better on the glass. AAC is always encoded in software on this tablet, at a flat 256 kbps.
- With the hardware offload on, the audio chip encodes SBC, and three things go wrong:
  - The right AirPod drops out. After a restart of the stream (a Revert, Open Project, a codec switch, a reconnect) it can stay silent, the left alone playing.
  - Samsung's adapter cuts the bitrate: the bitpool from 53 (328 kbps) to 35 (229 kbps) for 1 to 4 s, 19 times in about 50 minutes, mostly right after a restart.
  - The audio is converted twice. The app is granted a 48 kHz stream (`hwRate=48000`) and converts the 44.1 kHz source to it, and the chip converts it back to 44.1 kHz for SBC.
- With the offload off, the Bluetooth stack encodes in software and the path is 44.1 kHz end to end:
  - The app's audio is not converted: Android grants the app 44.1 kHz, so the source passes through as it is.
  - Stereo survives a Revert.
  - The bitpool mostly holds at 53; it is cut to 35 only when the link really weakens, once in more than an hour of streaming.

What it costs:

- More delay in the app's stream. Android has no low-latency path on the software route, so the app's request falls back from low latency (2 ms blocks, a 4 ms buffer, `perf=LOW_LATENCY`) to normal (20 ms blocks, a 40 ms buffer, `perf=NONE`): about 36 ms more, small beside Bluetooth's own delay. The app needs no change for the rate: it opens its stream at an unspecified rate and adapts to whatever Android grants (`src/gui/playback_aaudio.cpp`'s THE RATE).
- The setting applies to every Bluetooth sink, the car included.

### Bluetooth in the car

The car's head unit offers AAC and SBC, and the tablet always connects on AAC. For SBC in the car (architect 2026-11-26), with the car connected and Warptempo open:

1. **Press RELEASE** (Release Sound Device: the key wearing the Bluetooth sign, in the top row, after the lock). It lights: the app has let go of the sound device, and nothing plays.
2. **Settings > Developer options: switch HD audio off** for the car. Bluetooth Audio Codec then reads SBC.
3. **Come back to Warptempo.** The lamp goes out by itself as the app returns: the sound device is taken again before any play.

Why the press: while the app runs and RELEASE is dark, its sound stream never stops. Between plays it goes on sending silence, and that is what keeps the car's playback free of stutter ([`engineering/android_notes.md`](engineering/android_notes.md) §11.4a). RELEASE closes the stream, so nothing of the app is on the link while the codec changes; the link itself goes idle three seconds after the press (Android keeps its output running that long), which the walk to the switch covers. What the switch is, from the tablet's log of the car test of 2026-11-26: at every codec change Android itself stops and closes the Bluetooth stream, sends the car the new setting and starts again when the car answers. The car answered eight of that evening's nine switches within a tenth of a second (seven of them made with RELEASE dark and the stream running, the sound back within a quarter of a second) and once did not answer at all: Android waited fifteen seconds, dropped the link (its "connection failed" message) and the car was back seven seconds later. So the car does not refuse a switch on a running stream; it sometimes misses one, and whether an idle link spares the miss is not known: over that afternoon's and evening's tests, thirteen switches, the car missed three of the ten made with the app's stream running and none of the three made with RELEASE lit — every miss on a running stream, but three clean tries at that rate happen one time in three. Each of the three misses ended the same way, Android giving the car up fifteen seconds after its request. The lamp also goes out at a play (PLAY, an audition, the render player) and at a second press, each taking the sound device again; it is one of the lamps kept in `lit_lamps=`. The tablet does not remember the codec: every connection comes back on AAC, so this is done once a drive. Nothing else on the tablet makes the choice stick: the per-device setting behind the HD audio switch is ignored by Samsung's Bluetooth service at connection, and AAC's priority can be changed only on a rooted tablet. Closing Warptempo before the switch and opening it after does the same as RELEASE, at the cost of the session's undo history.

If the link gets stuck (architect 2026-11-26): when the car misses a codec switch (above), Android waits fifteen seconds for its answer, then drops the link, and the car reconnects by itself some seven seconds later and presses Play, which ends a lit RELEASE as any play does. With RELEASE dark the app's stream makes no sound through those fifteen seconds. Warptempo stays live through it: editing, undo and Save work as always, and RELEASE pressed in the middle of it lets go at once (on 2026-11-26 Android answered that close in 2 ms). PLAY pressed while the link is stuck may run its line with no sound; Stop works at once. RELEASE restores no lost link: wait for the car to reconnect. Should Android itself ever show its "isn't responding" dialog, choose Wait, never Close: Close ends the session and its undo history.

## Daily use

A new piece. Keep its audio in the laptop's projects folder as `<name>/<name>.wav` (`<name>` the piece's folder name, a number as a rule): that copy is what the drive backs up and what setup carries to a new tablet. Then push it to the tablet's Download folder:

```bash
projects="$WARPTEMPO_PROJECTS_PATH"
adb push "$projects/<name>/<name>.wav" /sdcard/Download/
# a line saying "1 file pushed"
```

On the tablet: My Files, Download, the file; Share (or Open with), Warptempo. The app asks for the piece's name in a dialog whose field starts empty: type `<name>` and OK. A name the tablet cannot keep as a folder (empty, a slash, a line break, a space at either end) is refused on the field's own line. A name already taken asks `Replace '<name>'?`: Cancel returns to the name as typed; Replace makes that piece's folder new, its markers the templates again (the old ones stay in GitHub's history: Getting markers back, below). The app then copies the file into its own projects folder ("Copying...", with a Cancel that leaves nothing) and checks it as a new piece's source (stereo WAV, 16- or 24-bit, 44100 Hz or above; a refusal says why). Then it closes the piece open and opens the new one, writing its markers' templates: where the piece open is another with unsaved markers, it asks first as OPEN does; where it is the piece replaced, it asks nothing and saves nothing. The copy in Download is then not needed: delete it at will.

A score. Make its folder (A movement's score, above), then its zip, push it and open it with the app:

```bash
projects="$WARPTEMPO_PROJECTS_PATH"
tools/score_extract.py "<the video or the PDF>" "$projects/<name>/score" --fit 2304:1028
tools/score_extract.py --zip "$projects/<name>/score" "<name> score.zip"
# the zip holds pages.txt, the pages it names and audio.wav, never viewer.txt
adb push "<name> score.zip" /sdcard/Download/
```

On the tablet: My Files, Download, the zip; Share (or Open with), Warptempo. A list titled Add Score shows the projects, the open one marked: tap the one the score belongs to (Cancel leaves nothing). A project that already holds a score asks `Replace the score of '<name>'?`. The app copies and unpacks the zip ("Copying...") and says `Score added to '<name>'`; that piece's SCORE then shows the new pages, at once where it is the piece open. A zip the tool did not make is refused, `Not a score zip`. Another movement of the same video names this score's folder by its Score Path, as A movement's score says.

Deleting a piece: OPEN (Open Project), then on the Projects page walk the marked row to the piece with the down and up keys at the page's foot (a tap on a row opens it), and DELETE; `Delete '<name>'?`, Delete. The folder goes whole, the audio, the markers, the renders and the score with it. Deleting the piece open opens the first other project, asking nothing and saving nothing (with no other project, DELETE is dimmed on it). GitHub is not told: the piece and its checkpoints stay there.

Getting markers back after a Replace or a Delete: GitHub holds the three marker files alone, so the audio comes from the laptop. Drop the piece's audio in again under the same name (A new piece, above), then on the tablet HISTORY: the piece's checkpoints are there, the name being what joins them. LOAD on the newest checkpoint restores both marker columns and the settings `title`, `scale`, `bpm`, `notes`, `url` and `cover`; THE TRIM IS NOT RESTORED by anything in the history view: set it again. A new audio file shorter than a marker's place refuses the load whole. Load before you commit: SAVE in the history view (Force Save and Commit) pressed first commits the templates as a new checkpoint, the older ones still there one step back.

No render comes back from the tablet: commit there, pull on the laptop (below) and render the piece again with the CLI, which makes the same file to within a few ULPs.

A shell on the tablet as the app, for the rare look inside: `adb shell run-as com.warptempo.gui` opens one in the app's data folder, with the app running; the projects are under `/sdcard/Android/data/com.warptempo.gui/files/projects`.

The tablet commits the marker files: in the app, SAVE in the history view (HISTORY; its name under the pen: Force Save and Commit) saves the piece and sends it to GitHub under the title `Update <piece>`, with nothing asked — any change git sees in the piece's files, a trim or view change alone included; with none it says `Nothing to commit`; to undo a checkpoint, load the one before it in place (HISTORY, then LOAD) and commit again. In the main window a tap on SAVE is the plain save, and a long press on it (Hold to save and commit) saves and commits the same way, only while SAVE is lit. When GitHub has newer checkpoints the same press pulls them instead (in the history view SAVE then reads PULL), and while the device is offline it asks GitHub again (in the history view SAVE then reads CHECK). When the pull changes the open piece it asks `Pull GitHub's newer checkpoint and reload this piece?`: Pull pulls and reopens the piece as GitHub has it, its undo history and any unsaved edits gone; Cancel leaves everything as it was. A pull that does not change the open piece runs without asking.

The tablet's pull overwrites whatever it changes: a file GitHub's newer checkpoints change becomes GitHub's even when the tablet holds saved edits to it, or a file of its own at that name. If a pull fails partway (`Pull failed: the files were updated but the branch did not move`), pull again.

The laptop never commits: it takes the tablet's work with plain git when you want it, and may stay behind GitHub as long as you like. The CLI writes only into `render/`, which the clone ignores, so the pull always fast-forwards:

```bash
projects="$WARPTEMPO_PROJECTS_PATH"
git -C "$projects/.." pull --ff-only
# "Fast-forward" and the files it changed, or "Already up to date."
./build/warptempo_cli "$projects/<piece>/<its source file name>.wav"
```

The tablet is the one device that authors: if it breaks, the unfinished movements wait for the replacement. With the same screen resolution, continue where GitHub left off; with a different one, restart the unfinished pieces.

## Trouble

`adb devices` is empty with the cable in: the tablet is locked (A new tablet, step 4), Auto Blocker came back on, or USB debugging is off. Try another cable or port. `no permissions` in the list: install `android-udev` (`sudo pacman -S android-udev`).

`more than one device/emulator`: the cable and wireless are both connected and `ANDROID_SERIAL` is not set. Set it, unplug the cable, or drop wireless with `adb disconnect`.

Wireless stopped answering: the tablet rebooted. Plug in the cable and redo Wireless adb.

Screenshots are black, or taps do nothing: the cover is closed, which turns off the screen and the touch panel. Open it.

`INSTALL_FAILED_UPDATE_INCOMPATIBLE`, or signatures do not match: the APK was signed with another keystore. Restore it (The signing key) and rebuild. Do not uninstall the app: that deletes everything it holds on the tablet, the commits GitHub has not got and the renders included.

The app closes at launch:

```bash
adb logcat -d -s warptempo:I | tail -20
# the last lines name the reason: usually the config file, or a piece folder missing a file
```

With no project on the tablet at all the app closes at launch too (`No project under …`), and a dropped WAV cannot help, the app having nothing open to take it: put the projects on it with `scripts/warptempo_setup` (Put the projects on it).

`The file could not be opened` after a file was opened with the app or shared to it: Android would not hand its bytes over, and the app's log has the reason (`adb logcat -d -s warptempo | tail -20`); push the file to Download and open it from My Files. `Not a score zip`: the zip was not made by `tools/score_extract.py --zip`, or was changed after; make it again. `The score zip is damaged`: push it again. `The file could not be copied` or `The score could not be added`: the tablet's storage is likely full; the log names the reason.

The dialog "GitHub refused this device" on the tablet (at a piece's open, or on entering the history view): its deploy key is missing. Setup replaces the tablet's history and backs nothing up, so first copy the tablet's files home, in case it holds commits GitHub never got:

```bash
adb pull /sdcard/Android/data/com.warptempo.gui/files ~/tablet_files_copy
# then run scripts/warptempo_setup again, reading its plan before you answer y
```

The laptop has no deploy key (`Permission denied (publickey)` from git in the clone):

```bash
ssh-keygen -t ed25519 -N '' -C warptempo-laptop -f ~/.ssh/warptempo_projects_deploy_key
cat ~/.ssh/warptempo_projects_deploy_key.pub
# copy the printed line. In a browser: the projects repository on GitHub > Settings >
# Deploy keys > Add deploy key: title "laptop", paste it, tick "Allow write access", Add key.
# Delete the old "laptop" key there.
```

The laptop's clone diverged (`git status -sb` says `ahead` and `behind` at once, and the pull refuses): the laptop and GitHub have both moved, which only a commit on the laptop can cause. The laptop holds nothing authored, so drop its local commits:

```bash
projects="$WARPTEMPO_PROJECTS_PATH"
git -C "$projects/.." reset --hard origin/main
# HEAD is now at … : the laptop is GitHub's again. On the tablet, diverged (the dialog
# "This device and GitHub have both moved") means its
# clone is re-placed by scripts/warptempo_setup (copy its files home first, above)
```

Moving the projects to another GitHub repository: point each clone's origin at it (`git remote set-url origin ssh://git@ssh.github.com:443/<owner>/<repository>.git`), give it the devices' deploy keys, and change Projects Repository in the app's Settings to match on the tablet. The program pins GitHub's host keys, so the projects stay on GitHub.

A config or `.settings` carrying a retired key refuses to start or to load: Migrating, below.

## Migrating an older project folder

A folder from before the project model (a bare `.warpmarkers` / `.phaseresetmarkers` pair, perhaps still in the legacy `MM:SS.mmm` timestamps, with a `renders/` folder or a stray output wav in its root) comes into the current layout like this:

1. Make a folder for the project directly under `projects_path`, named for the project, and copy the source wav into it.
2. Copy the `.warpmarkers` and `.phaseresetmarkers` in beside it.
3. If those files still hold timestamps, build the conversion tool (not part of the product build; `tools/` is its source) and convert the warp file first, then the phase-reset file, which needs the finished warp map:
   ```bash
   cmake -B build-tools -S tools && cmake --build build-tools
   build-tools/migrate_sidecar_to_frames <sample_rate> <stem>.warpmarkers
   build-tools/migrate_sidecar_to_frames <sample_rate> <stem>.phaseresetmarkers <stem>.wav
   ```
   `<sample_rate>` is the source's own (`44100`, for instance); each file is rewritten in place and the original kept as `<path>.bak`.
4. Do not bring the old `.settings` across. Move the two converted files aside, open the project with the wav alone (the first open writes all three templates), close the program (swipe its card away on the Recents screen), and copy the two back over their templates. Re-enter `title`, `notes`, `url` and `cover` by hand.
5. Rename `renders/` to `tmp/`, and move the current `title`'s `<title>.wav` and `.fingerprint` from the root into `render/` (anything else there is deleted at the next publish).

An unknown key is fatal, with no migration: the fix is deleting the line by hand, with the program not running. A device config still carrying `gui_scale=` (the scale's key until 2026-11-30), or the lamp word `tips` in its `lit_lamps=` line, stops the program at startup: `scripts/warptempo_setup` deletes both from the tablet's config. A `.settings` still carrying `score_path`, `score_first_page`, `score_last_page`, `tab_a_score_position` or `tab_b_score_position` (the score's keys for a few hours of 2026-10-26, in the piece's `score/viewer.txt` since that night) refuses to load the same way: delete those five lines. A `.settings` still carrying `gui_scale`, `audio_player`, `projects_repo`, `playback_speed`, `follow`, `centered`, `center_on_next_marker`, `waveform_magnification_level`, `font_size`, `libm_hash`, `libmvec_hash`, `fftw3_hash` or `fftw3_threads_hash` refuses to load. A device config carrying any of these stops the program at startup: `audio_player=`, `sync_path=`, `hold_delay_ms=`; any `waveform_gain_…=` or `waveform_expander_…=`; `waveform_magnified_ink=`, `waveform_ghost_ink=`; `waveform_magnified_gain=`, `waveform_ghost_reduction=`, `waveform_magnified_gain_db=`, `waveform_ghost_gain_db=`, `waveform_magnification_foreground_db=`, `waveform_magnification_background_db=`; `waveform_compressor_threshold_db=`, `waveform_compressor_ratio=`, `waveform_foreground_gain_db=`; `fg_color=`, `bg_color=`, `fg_border_color=`, `bg_border_color=`, `fg_blend_loud=`, `fg_blend_quiet=`, `waveform_widening=`; `pen_plane_distance=`, `pen_plane_enter=`, `pen_plane_exit=`; `palette_passes=`, `waveform_passes=`; `cue_triangle_rows=`, `cue_triangle_aa=`, `cue_text=` and `cue_lead=`, the cue tuning keys of 2026-10-26, settled the same day at 8 rows authored at 300 %, the staircase, 22 and a gap of 8, and `cue_shadow=`, settled that morning at on; `led_glow=`, the lit LED's glow tuning key of 2026-10-23, settled 2026-10-26 at 4; `rain_fade_in_ms=`, `rain_fade_out_ms=`, `rain_level=`, `rain_crossfade_ms=` and `noise_crossfade_ms=`, the background sound's first keys of 2026-10-28, and `true_colors=`, `calibration=`, `noise=`, `noise_level=`, `noise_restore_level=`, `noise_attenuation_level=` and `noise_crossfade_s=`, the seven retired 2026-11-29 with the conversion, the calibration and the sound (delete the lines with the program not running; `scripts/warptempo_setup` deletes them from the tablet's config). A config still carrying `theme_level=` or any of the twelve colour keys (`waveform_ink=`, `waveform_canvas=`, `waveform_outline=`, `flag_face=`, `flag_face_selected=`, `flag_label=`, `flag_label_selected=`, `invalid_face=`, `invalid_face_selected=`, `invalid_label=`, `playhead_head=`, `playhead_stem=`; 2026-10-03 to 2026-10-04, when every colour moved into the theme files) stops it too: delete those lines (`scripts/warptempo_setup` deletes them from the tablet's config). A `theme=`, `icons=` or `bright_mix=` line (removed 2026-11-21: The config) stops it as an unknown key: delete the line. So does a `key_height=`, `key_width=`, `run_gap=`, `lamp_hold_ms=`, `tooltip_delay_ms=`, `sweep_highlight=` or `waveform_fade_px=` line, the seven settings under tuning removed 2026-11-22, each now built into the program at its settled number (the buttons 36 x 28 U and 6 U apart, Arc's; the lamps' hold 85 ms; the tooltip's waits GTK's own, 500 and 60 ms; the sweep's lightening Arc's 3 %; the waveform's fade over the whole zoom from one level to the next): delete the lines (`scripts/warptempo_setup` deletes them from the tablet's config). The themes folder an earlier build left beside the config is orphaned data nothing reads: remove it by hand if wanted. A config still carrying the line of the waveform's height cap (a key from 2026-09-13 to 2026-10-07; the waveform now takes all the height the other rows leave it) stops it too, as an unknown key naming the line: delete that line. A config missing one of its seven lines stops it the same way, every line being required (a `waveform_switch_px=` line, a key of part of 2026-11-14, stops it as an unknown key, which `scripts/warptempo_setup` deletes; `waveform_grow=` joined them 2026-10-31: add `waveform_grow=1`, which `scripts/warptempo_setup` adds the same way; `osk_key_w=`, `osk_key_h=` and `osk_font_px=`, the on-screen keyboard's settings until 2026-11-26, stop it as unknown keys, which `scripts/warptempo_setup` deletes; `true_colors=`, `calibration=` and the background sound's five, required until 2026-11-29, stop it as unknown keys, which `scripts/warptempo_setup` deletes; `strip_pad=`, required 2026-10-22 to 2026-10-23, `bevel_light=` and `bevel_dark=`, required 2026-10-21 to 2026-10-23, and `text_shadow=`, required 2026-10-21 to 2026-10-22, are removed and stop it as unknown keys: delete the lines); `role=`, required 2026-10-10 to 2026-10-30, is removed and stops it as an unknown key: delete the line (`scripts/warptempo_setup` deletes it from the tablet's config). The keys `waveform=` (the waveform color preset, required 2026-10-14 to 2026-11-01, removed with the presets: the program has one palette), `waveform_column_px=` (the waveform's column width, a tuning key required for part of 2026-11-01, removed 2026-11-01 night: one device pixel at every scale), `tooltip_gap=` (the space between a tooltip and its button, a tuning key required for part of 2026-11-07, removed the same day: 1 U, built in), `chrome=` (its name until 2026-10-21), `caption=` (removed 2026-10-21 with the title bar's color schemes), `scheme=` and `palette=` (renamed `caption=` and `chrome=` 2026-10-13), `font=` (removed 2026-10-12) stop the program too, whatever they say: delete them (`scripts/warptempo_setup` deletes the tablet's `waveform=`, `waveform_column_px=`, `tooltip_gap=`, `chrome=` and `caption=`).
