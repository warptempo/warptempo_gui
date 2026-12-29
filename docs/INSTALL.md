# Installing and keeping warptempo_gui

This file is how warptempo_gui is installed, built, run for the first time and kept running on its two devices. It is a copy-paste recipe: paste one block at a time into a terminal on the laptop, read what it prints (the `#` lines say what to expect), and only then go on to the next. Blocks run from the root of this repository unless they say otherwise. How to use the program is not here: its keys' names, shown under the hovering pen, and [`HELP.md`](HELP.md) carry that.

The two devices are one Android tablet (a Galaxy Tab S10 FE), which runs the program, and an Arch Linux laptop, which builds the tablet's APK and renders nothing. The laptop owns this repository and the tablet owns the projects: the pieces' marker files live in their own public repository, [warptempo_projects](https://github.com/warptempo/warptempo_projects), and the tablet holds the one clone of it; the laptop holds no project. On the tablet the program itself commits, pushes and pulls those files (Save and Commit: the SAVE key's long press in the main window; Force Save and Commit: SAVE in the history view). What git does not carry, the source audio and the scores, the laptop keeps as plain files outside any project and sends to the tablet as a file opened with the app, a WAV or a score's zip (Daily use), on a new tablet as on any day; `scripts/warptempo_setup` carries no piece's files (Put the projects on it). A render never leaves the tablet by the laptop: it is in the render player's archive, and Share hands it to another app (Daily use).

Every value that belongs to one person's setup is an environment variable. Export these in your shell profile (`~/.bashrc` or the like) and open a new terminal:

| Variable | What it holds |
|---|---|
| `WARPTEMPO_TABLET_ADDR` | the tablet's wireless adb address, host:port (e.g. `192.168.0.20:5555`); read by `scripts/warptempo_setup` |
| `WARPTEMPO_TABLET_DEPLOY_KEY` | path of the tablet's GitHub deploy key; its `.pub` lies beside it; read by `scripts/warptempo_setup` |
| `WARPTEMPO_KEYSTORE_BACKUP` | path of your backup copy of `~/.android/debug.keystore` |
| `WARPTEMPO_SIGNING_CERT_SHA256` | the SHA-256 fingerprint of that keystore's certificate, as keytool prints it |
| `ANDROID_SERIAL` | the tablet's USB serial (adb's own variable) |

adb obeys `ANDROID_SERIAL` on every command, so with it exported a plain `adb …` talks to the tablet over the cable, even when the wireless link is up too. Over wireless alone, name the device: `adb -s "$WARPTEMPO_TABLET_ADDR" …`. Until you know the serial (a new tablet, below), leave it unset.

## The laptop

The laptop builds the tablet's APK (The tablet, below) and nothing else: the tree builds one product, the tablet's native library, and there is no laptop render and no CLI (2026-12-09). It runs no window of the program and holds no project.

### Packages

The APK's build needs cmake, pkg-config, git and adb and the Android build's host tools: meson and ninja (the cross-built libraries), zip and unzip, and curl (every download of the toolchain and the libraries; 2026-12-11). The setup script also needs the OpenSSH client's `ssh-keygen` and `ssh-keyscan` (GitHub's host keys). The build renders nothing: the launcher icon and every key's drawing are Android's own XML drawables inside the repository, and the program's typeface is the tablet's own, so no renderer, no Rust and no font package is installed (resvg, ImageMagick and rustup were needed until 2026-11-30 and may be removed). The APK cross-builds every native library it links (The prebuilt libraries), so the laptop installs none of them: THE HOST'S fftw PACKAGE LEFT THE LIST WITH THE LAPTOP'S CLI (2026-12-09), which alone linked it, and the build has not been run on a host without it since, so if a build on a fresh laptop stops at fftw or FFTW3, look here first (`CMakeLists.txt` finds fftw through the toolchain's pkg-config wrapper and `apk/configure.sh`'s `FFTW3_THREADS_LIB`, both pointing into `deps/prebuilt/`); its Java libraries, Google's Material components, are fetched with the toolchain (The Android toolchain). The score tool (A movement's score, below) adds poppler for a PDF.

```bash
# Arch (the host it is developed on):
sudo pacman -S --needed base-devel cmake pkgconf git \
    android-tools meson ninja zip unzip poppler curl openssh
pacman -Q git cmake android-tools meson ninja zip unzip poppler curl openssh
# every line shows a version; "was not found" names a package still to install

# Debian / Ubuntu:
sudo apt install build-essential cmake pkg-config git \
    adb meson ninja-build zip unzip poppler-utils curl openssh-client

# Fedora:
sudo dnf install gcc gcc-c++ cmake pkgconf-pkg-config git \
    android-tools meson ninja-build zip unzip poppler-utils curl openssh-clients
```

### The laptop builds the APK alone

There is no laptop build and no `make install`: `bash apk/build_apk.sh` (The tablet, below) is the one product. A plain `cmake -B build -S .` stops at configure with one line naming that script. The laptop is an x86-64 Linux host: the toolchain's pinned NDK, build tools and JDK are that host's builds. There is no laptop render to compare the tablet's renders against, and the laptop has no config file and no projects clone: the score tool and `adb push` are given their paths on the command line.

### A project's files

A project is a folder directly under `projects_path` on the tablet, named by its folder, and THE FOLDER'S NAME IS THE PIECE, on the tablet and on GitHub. It holds exactly one `.wav`, the source, under whatever name it has (a dropped WAV keeps its own file name), and the three sidecars under FIXED NAMES, `.warpmarkers`, `.phaseresetmarkers` and `.settings`, in the folder. A folder with one wav and none of the three is a new project whose first open writes them; a folder with some of them must have all three; no wav or several wavs refuse ("No wav in '<name>'", "Several wavs in '<name>'"); a file in the folder's root that carries one of those extensions under a stem (`<anything>.warpmarkers`) refuses the folder, "Move '<file>' out of the project folder". The sidecars are program-written and strictly validated: a hand edit that breaks one fails the load, with the first error on stderr. A name that is `.` or `..`, begins or ends with whitespace, or holds a line break is not a project. The source is stereo WAV, 16- or 24-bit PCM, 44100 Hz or above; convert anything else once with an external tool (ffmpeg). The program writes `tmp/` beside the source (the batch renders the render player walks, one folder a batch: `<N>_grid`, `<N>_misc`, bpm and presets), and each piece's FINAL RENDER, NAMED BY ITS PROJECT'S FOLDER, `archive/<folder>.wav` (`550 - 1.wav`) with its `.fingerprint`, a new one replacing the last, into the archive, one flat folder beside the projects folder (the `archive/` beside `projects/`), which nothing prunes: the render player's Delete in its archive list removes one. `main` is the only branch; the program refuses any other.

### A movement's score

The score viewer (the SCORE key; [`HELP.md`](HELP.md)'s Score) shows the pages of a sheet-music video or of a PDF of the printed score. Make the pages once per video or PDF with the tool (python3 with numpy and Pillow; ffmpeg and ffprobe on the PATH for a video, poppler's `pdftoppm` and `pdfinfo` for a PDF). From a video it writes `page001.jpg`, `page002.jpg` … (grayscale JPEG, each page already the size the tablet's viewer shows it at, about a tenth of the PNG the tool wrote before), `pages.txt` and `audio.wav` (the video's soundtrack, which the viewer plays: 16-bit stereo at the soundtrack's own rate, 265 MB for a 23-minute symphony) into the folder it is given, creating it, and prints one line per page found:

Keep each piece's score material in a folder of its own, named as the project is, with the source video or PDF inside it, and run the tool into that same folder:

```bash
tools/score_extract.py "<the score's folder>/<the video or the PDF>" "<the score's folder>" --fit 2304:1028
# --fit, required: the score's page box on the tablet (below); a few minutes for a 4K video; the last line: "wrote N pages, pages.txt and audio.wav to …"
# (for a PDF: "wrote N pages and pages.txt to …")
```

It needs no option but `--fit`: a page is a still frame that carries bar lines, so a cover, a title card or a flash is left out by itself, and each page holds the video from where it first shows until the next one shows, so the pages cover the whole video. A second run reuses the first one's scan. `--fit` is the box the score's page shows a page in, between its top bar and its foot row, in device pixels: 2304x1028 on the tablet since 2026-12-06. For another screen or scale, open the score viewer there once and read its box off the log (`adb logcat -s warptempo:I`), the line `score page box <W>x<H>`, then run the tool again with `--fit` and that pair. THE SCORE KEY IS LIVE ONLY ON A PIECE THAT HAS A SCORE (2026-12-11), so on a new tablet drop a zip made for the old box first (its pages are fitted when shown), open the viewer, read the line, and make the pages again. THE TOOL HAS NO DEFAULT BOX (2026-12-11: a default would be some tablet's number under some layout): a run without `--fit` is refused, naming that log line; a page sized for another box is fitted when it is shown, scaled as it is decoded. A rerun deletes the folder's old `page<NNN>.png`, and the score's zip, unpacked on the tablet, deletes the tablet's (below).

From a PDF (the file starting `%PDF-`; `--rate` is refused, `--fit` and `--url` work as for a video) the tool cuts each printed page between its systems: one scale for the whole PDF, set by its tallest system, so a page the viewer shows holds whole systems with their staves at one size, the first staff at the same height, and the next system's top may show cut off at the bottom as a preview; a page whose systems the tool cannot read (a recitative's short systems) is cut where the other pages are cut on average, each cut moved to a blank row where one lies within reach and else left where it stands, so that page may be cut through a staff and an occasional slice may repeat part of another; a page of the PDF without staves (the cover, a preface, a catalog) is left out, with one line saying so. Its folder has no `audio.wav` (a rerun into a folder that held one deletes it, as the score's zip, unpacked on the tablet, deletes the tablet's), so the viewer turns its pages by hand.

SCORE, the top row's key after READ-ONLY, is live once the piece's folder holds `score/pages.txt`, with nothing typed: a score added by its zip at once (Daily use). A PIECE'S SCORE IS ITS OWN `score/` FOLDER AND NOTHING ELSE: nothing is typed and no piece reads another's, so for another movement of the same video the same zip is added to that movement's project too. A folder whose `pages.txt` is out of the tool's grammar, or misses a page it names, only means no score at a piece's open (the Score item dimmed, one line in the log); a project with no `score/` at all is no score with nothing in the log; the piece loads as ever. DELETE, the last key at the left of the score page's foot row, removes the piece's `score/` folder whole (pages, `pages.txt`, `audio.wav`, `viewer.txt`) after asking `Delete the score of '<name>'?`; the Score item is then dimmed until a zip is added again, and a removal that fails says `Could not delete the score of '<name>'`. A score folder without a playable `audio.wav` (missing, or not 16-bit stereo at `pages.txt`'s rate) is still a score: the viewer turns its pages by hand, and one line in the log says why. The page range and each tab's remembered position (with a soundtrack the exact point it was left at, else the start of the page shown), four lines, live in the piece's `score/viewer.txt`, written by the app at every change and never saved with the piece, committed or zipped: the tablet keeps its own (a score added by its zip leaves it as it stands), and a missing or damaged one only means the defaults (a damaged one says so in the log and is rewritten at the next change). The TRIM key's named trim presets live beside them in the piece's `trim/presets.txt`, likewise written by the app and never committed (the projects repository ignores `projects/*/trim/`): a damaged one reads as no presets, with one line in the log, and is rewritten at the next change. The score reaches the tablet as a zip (Daily use): `tools/score_extract.py --zip` packs the pages, `pages.txt` and `audio.wav`, and the tablet's unpack deletes there what the zip no longer holds: a page `pages.txt` does not name, and the `audio.wav` of a folder now made from a PDF. A new tablet takes every score the same way, by its zip (Put the projects on it).

### Restoring a laptop

After an OS reinstall, install the packages (above), then restore these from your backup before anything else:

- `~/.android/debug.keystore` (the key that signs the APK) and `~/.android/adbkey` (the tablet already trusts it)
- the tablet's deploy key pair at `$WARPTEMPO_TABLET_DEPLOY_KEY`, and the keystore copy at `$WARPTEMPO_KEYSTORE_BACKUP`
- `~/.ssh/known_hosts`, whose GitHub lines the setup script carries to the tablet (else connect once: `ssh -T -p 443 git@ssh.github.com`)
- this repository, with `deps/prebuilt/` if you keep it (else rebuild it: The tablet)
- the pieces' source audio and scores, the plain files the laptop keeps outside any project (the projects themselves are the tablet's, and GitHub's)
- the Android toolchain's folder, `~/.local/android`, restored to the same path: its `cache/` and `maven/` hold every pinned download, so The Android toolchain's bootstrap fetches nothing

```bash
ls -l ~/.android/debug.keystore ~/.android/adbkey "$WARPTEMPO_TABLET_DEPLOY_KEY"
```

With the cable in, `adb devices` shows the tablet's serial, then `device`: the restored `adbkey` means the tablet still trusts the laptop.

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

The JDK is the toolchain's own, the pinned one under `~/.local/android/jdk`, installed whatever Java the laptop has (2026-12-11): the build names it by its path, and a pinned JDK is the same on every host and in every year.

### The prebuilt libraries

The APK links fftw, freetype, harfbuzz, pixman, cairo and git (OpenSSL 3.6.4's libcrypto under libssh2 1.11.1 under libgit2 1.9.7) statically from `deps/prebuilt/`, which is not in the repository. `THIRD_PARTY.md` lists each with its licence, and the Java libraries beside them. KEEP `deps/prebuilt/` AND THE TOOLCHAIN'S FOLDER, ITS `cache/` WITH IT, IN YOUR BACKUP (Restoring a laptop): every source is pinned by its checksum, but a download may leave its host in time (pixman and cairo come from Debian's snapshot archive, which keeps every file for good; the others from their projects' own sites), and the pinned sources are built by the laptop's own meson, cmake and ninja, which roll on with the system, so a rebuild years on may need a hand; the kept files need none. (A `libresvg.a`, `resvg.h` and `resvg.pc` left in `deps/prebuilt/` by a build from before 2026-11-30 are read by nothing; delete them at will.)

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
#    LOCATION OFF, AND LEFT OFF (2026-12-11): Settings > Location > off (or the quick panel's Location
#    tile). Under One UI 9 every app that starts reading location raises the system's location
#    indicator, a small blue dot at the battery's corner over every app, and each time it appears the
#    waveform's motion stutters for about a third of a second; Google's own services ask every two
#    minutes. With Location off nothing raises it. To check from the laptop:
adb shell settings get secure location_mode
# expect:  0
# 7. Settings > Display > Font size and style > Font style > Default (the keys and the
#    dialogs follow the system's typeface; the ruler's digits and the markers' labels are drawn
#    in the system's default sans-serif, and whether that follows a custom style is not
#    verified, so a custom one may part the two). Font size to taste: every text follows it. Software update: auto download OFF (an update can change audio and
#    USB behaviour; update by hand when you can test). Screen timeout to taste. Pair Bluetooth (Bluetooth headphones, below).
#    Settings > Display > Screen zoom: the level that gives density 2.0, one notch above this tablet's
#    default (`adb shell wm density` then reads `Override density: 320` under `Physical density: 280`):
#    the window is designed at 2 device pixels a dp. Another level works, everything laid in dp at that
#    density (the default's 175 % seen 2026-12-10), and the app takes a change at its next launch, not
#    while it runs. The waveform's bars are counted in the screen's own pixels and do not follow the
#    zoom, but THE WAVEFORM'S GROW DOES, and it is no setting: the grow is one constant of the app, 1
#    pixel at density 2.0, drawn times the screen's density over 2, to the nearest quarter of a pixel,
#    so another level needs nothing set for it; where that is not exact (the default's 175 % is not)
#    the app says so at its start, "The waveform is not proportional at this screen zoom", and the
#    answer to it is this Screen zoom, nothing in the app.
#    Settings > Display > Motion smoothness > Adaptive: the app runs the panel at 90 Hz, and
#    under Standard the panel tops at 60 Hz whatever the app asks. The app's frames come
#    frame_beat refreshes of the panel as this setting runs it apart (no default is named: a first run takes the defaults file's value, the snapshot of the tablet): on
#    Adaptive, 22.5 a second at frame_beat=4, 30 at 3, the safe beat, 45 at 2, or 90 at 1; on
#    Standard 15, 20, 30 or 60 (4 is for a panel of 120 Hz or more, 30 a second there). The beat is counted in the refreshes of whatever panel runs, so either setting gives true
#    rates (the Settings page's Refreshes per Frame line shows each word with its rate), but the beat
#    is tuned and measured on the 90 Hz panel, 45 on Adaptive being the tablet's rate, so Adaptive stays.
#    Change the setting with the app away and it is read anew when you come back to it.
#    The same from the laptop (0 = Standard, 1 = Adaptive):
adb shell settings put secure refresh_rate_mode 1
```

```bash
# 8. install the app over the cable (build it first)
adb install -r apk/build-android/warptempo.apk
# expect:  Success
# Play Protect or "unknown app": More details > Install anyway
```

A tablet of another model, or this one after a system update (2026-12-11, the sweep for what would need a hand on another tablet or in another year). WHAT FOLLOWS BY ITSELF, read by the app: the panel's rates (the window's vote takes the panel's top rate from the platform, the highest refresh rate of the display's modes at its current resolution, at every launch and every return to the front; `frame_beat` counts the refreshes of whatever panel runs, the working period learned from the platform's frame timelines (Android 13, API 33, on) and the vote's own period until one is learned and on an older Android; the update tick is half the panel's refresh period in whole milliseconds, never over 5: 5 ms on this tablet, 4 ms on a 120 Hz panel); the display keep-alive's period, four fifths of the idle timer the tablet's build states (the system property `ro.surface_flinger.set_idle_timer_ms`, 250 on this tablet, so 200 ms; the build's stated default, which a build may override for a display, so not always the timer in force: here it agrees with the measured one), the 200 ms measured here where a build states none, one launch line saying which (`keep-alive 200 ms (the build's idle timer 250 ms)`); the density and every length (one unit of the canvas is 2 device pixels on this tablet; the canvas carries the density as a whole percent, exact at 1.5, 1.75 and 2.0, this tablet's three Screen zoom notches, so at a density that is not a whole hundredth, 2.625 or 2.8125, a length of the canvas can stand 1 device pixel off the keys' own); the gestures' numbers (the launch line "the platform's numbers", and the value drag's step, half the touch slop); the palette, the face and the system bars' insets; the GPU's limits, asked at the start (a texture past the GPU's limit stops the app with one line naming both: at the launch for the window's own, at the first waveform that needs it for the bars'); and the zoom's grid, each screen's own width (the working column, 2.4 s across the display at the working zoom): a piece carried to a screen of another width CONTINUES there (2026-12-11), its markers where they stood, the picture at each zoom level and the frames the pen reaches there that screen's own grid's (Daily use, its last paragraph). WHAT IS YOURS TO SET: `frame_beat` (The config; `4` for a panel of 120 Hz or more: the frames a second are the WORKING panel's refreshes over the beat, 30 while that panel works at 120 and 15 where a Motion smoothness holds it at 60); the Screen zoom (step 7); the score's box, read off the new tablet's log and given to `--fit`, the pages made again (A movement's score); each Bluetooth output's playback trim, set on the Settings page with the output connected (a tablet's trims are its own, never carried or snapshotted, so every output starts at 0.0 dB; the trim is kept under a key read from the address Android hands the app, and an address of another form gives no key and leaves the output untrimmed, the log's `Audio output:` line saying which). WHAT CANNOT FOLLOW: the top row needs about 1040 dp of width (25 keys of 40 dp and the three pairs; this tablet gives 1152 dp at density 2.0, about 110 to spare), so on a narrower screen, a smaller tablet or this one a Screen zoom notch larger, the piece's name is squeezed out and then the pairs are cut off, which only a new layout of the row would answer. The keys' names, the canvas's hover and the barrel's zoom need a pen that hovers and has a button; without one the pinch zooms and no name can be read. Our status row's clock, date and battery stand where this One UI's own bar draws them (its height is read), so elsewhere a swiped-in system bar lands off ours for its moment. The clock's and the date's weight is read from that bar's own layout at every launch (One UI 9 draws them heavier than 8.5 did, 600; the launch line `status row: the system bar's clock weight 600, read` says what was read, and `not read (...), 600 stands` that a later system moved the place it is read from). The fling's curve, the stretch at the walls and the hover's fade are copies of Android 15's own (`engineering/stock_deviations.md`), their distances and speeds read live: a later Android that retunes its own leaves the canvas on 15's feel. The app targets API 34 (`deps/toolchain/00_env.sh` says why), stands in landscape alone, asks before Back closes it over unsaved markers, is set up by the setup script writing into its folder as adb's shell, and has its shaders compiled by each GPU's own driver: each rests on the platform's policy or its insides, and each works on this tablet today, under Android 17 (API 37) and One UI 9.0 (read 2026-12-11, after the update), Back's close alone excepted: One UI 9 moved the method its Back calls, found by the check below and answered the same day. Read on the web the same day, as reports and not as Google's documentation: Android 14 refuses to install an app that targets an API below 23 and Android 15 below 24, Android 16 the same, and `adb install` has a flag past that floor (`--bypass-low-target-sdk-block`); Google's developer verification (from 2026-09-30 in four countries, everywhere in 2027) leaves an adb install of an app it has not verified allowed, by Google's own pages. Material's library is pinned at 1.14.0 and the app reaches some of its insides by their structure and by their names: the pin keeps them, and a newer library is a hand. The SSH the APK speaks to GitHub is frozen in it (libssh2 1.11.1 over OpenSSL 3.6.4): should GitHub one day refuse its algorithms, a rebuild with newer libraries is the hand. A graphics driver that loses its context (the standard allows one to, across a sleep) closes the app, unsaved markers with it; it has not happened on this tablet. ANDROID 17 BRINGS TWO RULES THAT REACH EVERY APP, WHATEVER IT TARGETS (Google's pages, read 2026-12-11), and so this tablet since its update: SOUND PLAYED WHILE NO PAGE OF THE APP IS VISIBLE, the cover closed in the car, is owed a foreground service the app does not have, and is silenced with nothing said to the app, "whether or not the app targets API level 37" by Google's page; and an app that passes a memory limit set by the tablet's RAM may be closed, a long piece's render being this app's peak. WHAT THIS TABLET'S BUILD DOES (read 2026-12-11, after the update): while the app targets below API 37 (it targets 34) it is exempt from the first rule: the audio server's line at each open of the app's stream reads `creating track with enforcement level 0 reason TARGET_SDK`, and the log's `AudioHardening` line says `background playback would be muted` ("would be": not muted); AOSP's later Android 17 code reads the same. The foreground service is owed only at a target of 37 or on a system that drops the exemption (the check below says how to see that; `engineering/ruled_not_built.md`, sections 2 and 7). The memory limit is `disabled` on this tablet (`adb shell am memory-limiter status`). And this file's own tablet steps (the Screen zoom notch that gives density 2.0, Samsung's setting names, the Bluetooth steps) are this model's. AN OLDER ANDROID, should the app ever be carried back to one (2026-12-11): the package installs from Android 11 (API 30); the app starts only from Android 12 (API 31, the input it takes from the platform; under it one fatal line names what is missing); and a page's fade takes the canvas with it only from Android 14 (API 34: before it the platform draws the canvas's surface at whole opacity or none, so the canvas switches at the fade's end, the platform's reference for `SurfaceView` read that day).

A CHECK ON A NEW TABLET OR AFTER A SYSTEM UPDATE, before you rely on it:

- open a piece, play it, save and commit;
- started by `adb shell am start` (Update the app), Back on the main page over an unsaved marker asks before it closes (found failing after the update to One UI 9 and fixed, Back 01);
- run `scripts/warptempo_setup` through to its `done:` line;
- hold the pen over a key: its name shows under one hover, not two stacked;
- in the car, turn the screen off with the app in front: the car's controls still play and stop (the log says `onStop keeps the media session`, not `releases`);
- open a page (Settings): no system status bar stands over ours;
- `adb shell settings get secure location_mode` still reads `0` (step 6: an update may switch Location back on, and under One UI 9 the system's blue location dot then returns with its stutter); the launch line `status row: the system bar's clock weight ..., read` (`adb logcat -d -s warptempo:I | grep "status row"`: `not read` says the system moved its clock's layout, and our clock keeps 600);
- AFTER AN UPDATE TO ANDROID 17 OR LATER, before a drive relies on it. THE QUICK READING FIRST, with nothing changed: after a launch, `adb logcat -d | grep "creating track with enforcement level"` (`level 0 reason TARGET_SDK` says the app is exempt), and, with the screen out for five seconds with a sound playing, `adb shell dumpsys audio`'s "Hardening enforcement" lines (`would be muted` says it is not muted; `muted` without "would be" says the app needs the foreground service). THEN, to see what the rule would do, force it: `adb shell cmd audio set-hardening enable` (Google's page names it `set-enable-hardening`; this tablet's own help names `set-hardening <enable|disable|throw|default>`), the app relaunched so that its stream is opened under it (the override takes hold where a stream is opened), then one car session (play with the cover open, close it while it plays, pause for a while, play again from the car; Release, then the car's Play and a play): listen, and read the log for lines starting `AudioHardening` that name `com.warptempo.gui` (`level: partial` and `muted` say the app has no foreground service); put the tablet back with `adb shell cmd audio clear-hardening` and relaunch the app;
- after the same update, save before the first render of a long piece: if the app disappears during it, the system's exit reason names the memory limiter.

### Put the projects on it

`scripts/warptempo_setup` makes the tablet ready in one command, with no verb, and CARRIES NO PIECE'S FILES: no audio and no score (2026-12-09; the laptop holds no project, the tablet is the one that authors, and the drop is the one road for audio and scores). It finds the tablet on the cable first, then at `$WARPTEMPO_TABLET_ADDR`, and runs only from a terminal. It shows its plan (every file it would delete or copy over, the settings file it would write) and asks `Proceed? [y/N]`; any answer but `y` changes nothing, and nothing is backed up. `-n` shows the plan alone and asks nothing; `-v` adds the commands under each line. It starts the app once if it never ran (on a tablet with no projects folder yet the app refuses to start and closes by itself), places a fresh clone of GitHub's projects on the tablet (each piece's folder with its three sidecars and no audio, which is not yet a project the app lists; the clone is made in Git's `files` reference format whatever the laptop's Git would choose by itself, 2026-12-11, the one format the app's own Git library reads), gives the tablet its deploy key from `$WARPTEMPO_TABLET_DEPLOY_KEY` and, beside it, GITHUB'S HOST KEYS (`github_host_keys`, 2026-12-11: the keys the app accepts from GitHub's server, made from THIS LAPTOP'S OWN `~/.ssh/known_hosts`, the keys its ssh accepted for `github.com` and `[ssh.github.com]:443`, so the tablet trusts what the laptop's ssh trusts; setup stops before its plan where the laptop holds none, saying to connect once first with `ssh -T -p 443 git@ssh.github.com`, or where the two names give one type different keys), corrects the tablet's config (the projects repository, and each line of the repository's `assets/device_config_defaults` — the app's first-run values, below — but `projects_repo`, `projects_path` and `last_project`, where its key has no line (a line already there is kept, whatever it holds), and no retired key — `gui_scale=` of 2026-11-30, with the lamp word `tips` taken out of the `lit_lamps=` line (The config, below), the seven of 2026-11-29 (`true_colors=`, `calibration=` and the background sound's five, `noise=` to `noise_crossfade_s=`; The config, below) and the `bevel_light=`, `bevel_dark=`, `strip_pad=`, `rain_fade_in_ms=`, `rain_fade_out_ms=`, `rain_level=`, `rain_crossfade_ms=`, `noise_crossfade_ms=`, `role=`, `waveform_column_px=`, `waveform=`, `chrome=`, `caption=`, `tooltip_gap=` and `audio_level=` lines, and the `palette=` and `waveform_grow=` lines of 2026-12-10 whatever they hold, deleted among them), opens the folders adb made to the app, and starts the app. A file the tablet already holds that GitHub tracks is written as the app, not pushed as the shell user (after the app's own pull or save a project's sidecars are the app's, mode 640). If you have no tablet key yet, make one (Trouble, "the tablet has no deploy key") with `-f "$WARPTEMPO_TABLET_DEPLOY_KEY"`, titled `tablet` on GitHub, with write access.

AFTER SETUP ON A NEW TABLET the app stands with NO PROJECT, a blank main page (only Open and Settings are live): the clone holds each piece's sidecars but no audio. Each piece comes back in four steps. Push the piece's audio to the tablet's Download folder (`adb push "<the piece's audio>.wav" /sdcard/Download/`) and open it with the app (Daily use, A new piece), typing THE PIECE'S OWN NAME, the folder's name: that name is taken, since setup placed the piece's folder, so the app asks `Replace '<name>'?`, and Replace starts the piece over, its markers the templates, the wav placed under its own file name. Then HISTORY: the piece's checkpoints are there, and LOAD on the newest brings the markers, the scale and the BPM back (Getting markers back, below). Then the piece's score, by its zip (Daily use, A score).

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
# six lines, in this order (the values here an example; a first run writes the lines of the repository's assets/device_config_defaults, below):
#   projects_repo=github.com/warptempo/warptempo_projects
#   projects_path=/storage/emulated/0/Android/data/com.warptempo.gui/files/projects
#   last_project=<the piece open>
#   frame_beat=3                  (required; the refreshes of the panel a frame: 4, 3, 2 or 1, on the panel as Motion smoothness runs it 22.5, 30, 45 or 90 a second at Adaptive and 15, 20, 30 or 60 at Standard; the first run and setup write the defaults file's value; change it in the app, read at the next launch)
#   playback_trims=               (required; the playback trim of each trimmed Bluetooth output, <key>:<trim> entries, comma-separated, empty with none; the first run and setup write it empty; the app writes it, from the Settings page's slider; in force at once)
#   lit_lamps=                    (required; the lamps standing lit, magnify,follow,restrict,release in that order, comma-separated, empty all dark; follow and restrict never together; the first run and setup write the defaults file's value; the lamps change it)
# /storage/emulated/0 and /sdcard are one folder; the tablet's clone is its files/ folder.
```

### The config

The program's config is the tablet's, `files/warptempo_gui/config` in the app's private folder (`/data/user/0/com.warptempo.gui/files/warptempo_gui`, beside the deploy key), reachable only through `adb shell run-as com.warptempo.gui` (the APK is a debuggable build). Change it in the app (SETTINGS, a key of the top row), not by editing the file: a hand edit is for when the app is stopped, and a bad line stops the app. Six lines, in this order (`projects_repo=`, `projects_path=`, `last_project=`, `frame_beat=`, `playback_trims=`, `lit_lamps=`), every one required: a missing line stops the startup, naming it. `playback_trim=` JOINED AND WAS RETIRED 2026-12-29 (one trim in dB under full scale for everything the program sounded, retired the same day for `playback_trims=`, one trim per Bluetooth output; its value goes nowhere, every output starting at 0.0 dB): a config still carrying the line stops the startup as an unknown key, and one without `playback_trims=` stops it on the missing line, so the APK that has the new key is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which takes the old line off, appends the defaults file's `playback_trims=` line, empty, and then starts the app (Update the app, below). `waveform_grow=` WAS RETIRED 2026-12-10 (the waveform's grow is one constant of the program, drawn in proportion to the screen's density, and no setting names it; where the app says at its start that the waveform is not proportional at this screen zoom, the answer is the tablet's Screen zoom): a config still carrying the line, whatever value it holds, stops the startup as an unknown key, so the APK that retires it is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which takes the line off and then starts the app (Update the app, below). `palette=` WAS RETIRED 2026-12-10 (the program always wears the tablet's own palette, and no setting names it): a config still carrying the line, whatever word it holds, stops the startup as an unknown key, so the APK that retires it is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which takes the line off and then starts the app (Update the app, below). `palette=` AND `frame_beat=` HAD JOINED 2026-12-04 (the colors the program wore, then one of three: the tablet's own palette, a frozen copy of it, Google's own default scheme, and since 2026-12-05 one of two, `frozen` dropped and `tablet` renamed `system`; and the frame rate, 30 or 45 a second): a config from before them stops the startup on the missing line, so an APK that has a key the config lacks is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which appends the defaults file's line for it (`frame_beat=`'s today; while `palette=` was a key, until 2026-12-10, its line too), and then starts the app (Update the app, below). `waveform_dim=` JOINED AND WAS RETIRED 2026-12-02 (the strength of the lit waveform's dim, a setting for part of that day while it was tuned on the glass; the dim was then removed, the lit waveform wearing the full ink): a config still carrying the line stops the startup as an unknown key, so an APK built from then on is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which deletes the line and then starts the app (Update the app, below). `gui_scale=` AND THE LAMP WORD `tips` WERE RETIRED 2026-11-30 (the port to Android's own Material design: the program's scale is the display's own density, read at every launch, and the keys' names show under the hovering pen always, with no lamp for them): a config still carrying the `gui_scale=` line, or `tips` in its `lit_lamps=` line, stops the startup, so an APK built from then on is installed WITHOUT BEING STARTED and `scripts/warptempo_setup` is run next, which deletes the line and the word and then starts the app (Update the app, below). SEVEN KEYS WERE RETIRED 2026-11-29: `true_colors=` and `calibration=` (the sRGB -> Display-P3 conversion and the display calibration: the window is an ordinary sRGB layer and the program converts nothing) and the background sound's five, `noise=`, `noise_level=`, `noise_restore_level=`, `noise_attenuation_level=` and `noise_crossfade_s=` (the program plays no background sound): a config still carrying any of them stops the startup as an unknown key, so after installing an APK built from then on and BEFORE ITS FIRST LAUNCH run `scripts/warptempo_setup`, which deletes the seven lines from a tablet that still carries them (or delete them by hand, the app stopped). `osk_key_w=`, `osk_key_h=` AND `osk_font_px=` WERE RETIRED 2026-11-26 (the on-screen keyboard's key box and label size, settled as the program's own numbers: the program's key turned on its side, 28 U by 36 U, and 12 U): a config still carrying one of them stops the startup as an unknown key, so after installing an APK built from then on and BEFORE ITS FIRST LAUNCH run `scripts/warptempo_setup`, which deletes the three lines (or delete them by hand, the app stopped). `lit_lamps=` JOINED 2026-11-24 (the standing lamps' words, the config's last): a config from before it stops the startup on the missing line ("missing required key"), so run `scripts/warptempo_setup` before the first launch of the APK that has it, or with the program not running add `lit_lamps=` by hand (`scripts/warptempo_setup` adds it on the tablet, the defaults file's line). THE STANDING RULE FOR ANY ADDED KEY: the key is required from the build that reads it, so the tablet's existing config lacks its line and the app refuses to start until `scripts/warptempo_setup` has appended it (setup appends each missing line of the defaults file at the config's end, the tablet's own values kept); the app's next launch rewrites the whole file in the writer's order and spelling (at every startup a config that is not byte for byte what the app would write is written once, its values untouched; the log says "Device config rewritten in the writer's order"), and after that launch `tools/snapshot_device_defaults.sh` accepts the tablet's file, its key column being the tracked file's exactly. `key_height=`, `key_width=`, `run_gap=`, `lamp_hold_ms=`, `tooltip_delay_ms=`, `sweep_highlight=` AND `waveform_fade_px=` WERE REMOVED 2026-11-22 (the seven settings under tuning, each built in at its settled number: the buttons 36 x 28 U and their runs 6 U apart, Arc's own; the lamps' hold 85 ms, the tablet's; the tooltip's waits GTK's own, 500 ms, or 60 ms once a tooltip has shown; the sweep's lightening Arc's own 3 %; the waveform's fade over the whole zoom from one level to the next): a config still carrying any of them stops the startup like any unknown key, so with the program not running delete the lines (`scripts/warptempo_setup` deletes them on the tablet). `theme=` AND `icons=` WERE REMOVED 2026-11-21 (one look, Arc-Dark; one icon set, Papirus): a config still carrying either stops the startup like any unknown key, so with the program not running delete both (`scripts/warptempo_setup` deletes them on the tablet). `bright_mix=` WAS REMOVED 2026-11-21 (the mix fixed at 100: the program paints the theme's own numbers): a config still carrying it stops the startup on the unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `audio_level=` WAS REMOVED 2026-11-11 (the level of the program's own sound, set by the icon row's AUDIO slider, retired with the slider: the program plays its files at their own level; since 2026-12-29 the playback trim, `playback_trims=`, lowers the level sounded through a Bluetooth output by up to 6 dB): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `tooltip_gap=` WAS REMOVED 2026-11-07 (the space between a tooltip and the button it stands above, a setting under tuning for part of that day, settled at 1 U, two of the tablet's pixels, and built in): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `waveform_switch_px=` WAS REMOVED 2026-11-14, the day it joined (the waveform's switch width, built in at 2 device pixels): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `waveform=` WAS REMOVED 2026-11-01 (the waveform color presets dropped: the program has one palette, Ableton Live's colors, built in): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `waveform_column_px=` WAS REMOVED 2026-11-01 night (the waveform's column width, a tuning key required for part of that day, settled at one device pixel: every column and stem of the waveform is one device pixel at every scale): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `role=` WAS REMOVED 2026-10-30 (one device runs the program, so no device is a mirror): a config still carrying it stops the startup like any unknown key, so with the app stopped delete the line (`scripts/warptempo_setup` deletes it). `rain_fade_in_ms=`, `rain_fade_out_ms=`, `rain_level=`, `rain_crossfade_ms=` AND `noise_crossfade_ms=` WERE THE BACKGROUND SOUND'S FIRST KEYS (2026-10-28, renamed and settled within the day, the sound itself retired 2026-11-29): a config still carrying one stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes them on the tablet). The lit lamps' glow, a tuning key of 2026-10-23 (named with the retired keys under Migrating), WAS REMOVED 2026-10-26, settled at 4 and built in (the glow itself went 2026-11-01 with the lamps, the keys now flat): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). `cue_triangle_rows=`, `cue_triangle_aa=`, `cue_text=`, `cue_lead=` and `cue_shadow=` WERE REMOVED 2026-10-26 (the cue tuning keys of 2026-10-26: `cue_shadow=` settled that morning at on; `cue_triangle_rows=`, `cue_triangle_aa=`, `cue_text=` and `cue_lead=` settled the same day at 8 rows authored at 300 %, the staircase, 22 and a gap of 8, now built in): a config still carrying any of them stops the startup like any unknown key, so with the program not running delete the lines (`scripts/warptempo_setup` deletes them on the tablet). `strip_pad=` WAS REMOVED 2026-10-23 (a tuning key, the toolbar's pad, 2026-10-22 to 2026-10-23; the pad was then built in at 13 Windows pixels, 39 device pixels at 300 %): a config still carrying it stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes it on the tablet). THE TUNING KEYS `bevel_light=` AND `bevel_dark=` WERE REMOVED 2026-10-23 with the walnut chrome (required 2026-10-21 to 2026-10-23), and `text_shadow=` beside them 2026-10-22: a config still carrying any of them stops the startup like any unknown key, so with the program not running delete the lines (`scripts/warptempo_setup` deletes them on the tablet). THE COLOR KEY WAS RENAMED AND THE CAPTION KEY REMOVED 2026-10-21: `chrome=` is `waveform=` (its value unchanged), and `caption=` is gone with the title bar's color schemes (the program draws no title bar since 2026-10-24); a config still carrying `chrome=` or `caption=` stops the startup like any unknown key, so with the program not running delete the line (`scripts/warptempo_setup` deletes both on the tablet; `waveform=` itself went 2026-11-01, above). (`font=` was removed 2026-10-12: Liberation Sans is the only face, built in; an old line stops the startup like any unknown key, so with the program not running delete it. `icons=` was removed the same day, was a key again from 2026-11-17 and was removed again 2026-11-21, above.) There is one window style, Android's own Material design, and no key chooses it or its colors (`palette=` chose them from 2026-12-04 to 2026-12-10). (The keys were renamed once before, 2026-10-13: `caption=` was `scheme=` and `chrome=` was `palette=`; a config still carrying a `scheme=` line stops the startup like any unknown key, so with the program not running delete the line. `palette=` was a key again from 2026-12-04, with its own three words, until it was retired 2026-12-10, above.)

| Key | What it is |
|---|---|
| `projects_repo=` | the projects repository the history view commits to |
| `projects_path=` | the absolute folder whose subfolders are the projects |
| `last_project=` | the folder name opened last, written by the program at every open |
| `frame_beat=` | the beat, as the number of refreshes of the working panel (the panel as the tablet's Motion smoothness runs it: 90 Hz at Adaptive, 60 at Standard) each frame is followed by: `4`, 22.5 frames a second at Adaptive and 15 at Standard, the word for a panel of 120 Hz or more (30 a second there; 2026-12-11); `3`, the safe beat, 30 and 20; `2`, 45 and 30; or `1`, 90 and 60 (no default is named: a first run writes the defaults file's value, the snapshot of the tablet's own config, `2` today); one rate for every frame, whatever it draws (at 45 a frame with MAGNIFY lit can take longer than a frame on this tablet). Read once at each launch, so a change takes effect at the next launch. Required; set it in the app: the Settings page's Refreshes per Frame line lists the four, each with the rate it gives on the panel as it runs (`2 (45 FPS)`), a tap writing one for the next launch; any other value stops the startup |
| `playback_trims=` | the playback trim of each Bluetooth output: the level everything the program sounds is played at through it, under the files' own level. A comma-separated list of `<key>:<trim>` entries (`454E:-1.5`), empty with no output trimmed; the key is the last two bytes of the output's address as Android hands it to the app, four hex digits, and the trim is from `-6.0` to `-0.1` in steps of 0.1; sorted by key, each key once; an output with no entry is at 0.0 dB, and the tablet's speaker and a wired output are never trimmed. It changes no render and no file. In force at once. Required; the app writes it, from the Settings page's Playback Trim slider with the output connected, when the handle is lifted, and it is never typed by hand; the first run and setup write it empty; any other spelling stops the startup |
| `lit_lamps=` | the sticky lamps standing lit: their words, `magnify`, `follow`, `restrict` and `release`, in that order, comma-separated with no space, each at most once, `follow` and `restrict` never together; empty is every lamp dark. Seated at every project's open and written at every lamp's edge; TRIM, ADD SEL, VALUE DRAG, GRID ITERATIONS and every overlay and modal are no word of it and stand dark or closed at every open. The first run writes the defaults file's value. Required; set by the lamps themselves, live — the Settings page has no line for it; any other spelling stops the startup |
There is no theme setting, no scale key and no color key at all (the `palette=` key, `system` or `material`, was retired 2026-12-10): the program wears Android's own Material design always in the tablet's own palette (Material's dynamic color, applied whole at every launch, the palette One UI sets from the wallpaper where you set one and Samsung's own theme where you set none, as other apps wear it, light or dark as the system is set; a change of the tablet's palette while the program is open ends the program, the next launch wearing the new palette); Google's own default scheme stands only beneath it as the fallback where dynamic color is not available, never on this tablet, a choice no setting offers; no palette is frozen into the APK (2026-12-05); `apk/res/values/themes.xml`'s head says who wins where. A switch of the system's light or dark mode while the program is open is followed whole only at its next launch. The program runs at the display's own density, and the waveform's place is painted in the theme's roles (`canvas_tones_from_scheme` in `src/gui/gui_theme.h`, each told at its line); no theme file, folder or key exists (`theme=`, `icons=` and `bright_mix=` WERE REMOVED 2026-11-21, above). The tablet's old `files/warptempo_gui/themes/` folder, where one stands, is orphaned data nothing reads; remove it by hand if wanted. The `chromes/` and `captions/` folders the color picker kept until 2026-10-14 are never read; delete them at will.

The drawings ship inside the APK as Android's own vector drawables and are never copied: Google's Material Symbols at Material's grade for the system's light or dark mode, grade 0 for the light mode in `apk/res/drawable/ic_*.xml` and grade -25 for the dark mode under the same names in `apk/res/drawable-night/` (Android picks the folder by the mode by itself), one line a use in the list `tools/icons/material_symbols.txt`, both folders written by `tools/icons/import_material_symbols.py` from a pinned commit of Google's repository (rerun it after editing the list to re-pick one; it needs the network); the app's two own drawings (`ic_own_*.xml`, Restrict and Jump to Defining Marker) are kept by hand at both grades in the same two folders, and the importer never touches them; the launcher's icon is XML too (`apk/res/mipmap-anydpi-v26/ic_launcher.xml`). The APK packs one asset, `device_config_defaults`.

The typeface ships with nothing either: at every launch the program asks Android for its default sans-serif and opens that file for the ruler's digits and the markers' labels (the keys and dialogs wear it by themselves). A tablet that cannot give one stops the launch with one line in its log beginning "the canvas's face"; a launch that could prints one line beginning "the canvas's faces", naming the file.

A `noise/` folder (`files/warptempo_gui/noise/`) that a tablet still holds from the days of the background sound is dead data the program never reads and `scripts/warptempo_setup` neither writes nor deletes; remove it by hand if wanted.

The first run writes the file's lines of the repository's `assets/device_config_defaults` — the same six keys in the same order, their values the tablet's own config as last snapshotted (`tools/snapshot_device_defaults.sh <adb serial>` refreshes it from the tablet at the end of each arc of work, and the changed file is committed with it; the APK packs the file and the app reads it at every launch, so a file that breaks the grammar stops the startup like a bad config). One value is never snapshotted: the `playback_trims=` line is always empty, the list naming this tablet's own Bluetooth outputs and the repository being public, so a tablet's trims are its own, never carried and never snapshotted. Its `projects_path=` is `/storage/emulated/0/Android/data/com.warptempo.gui/files/projects`, the `projects/` of the app's external files folder, where `scripts/warptempo_setup` places the tablet's clone; its `last_project=` names the piece the tablet had open, and a fresh tablet without that folder opens its first valid project instead, or the blank page where no project resolves. Change every key but `last_project` in the app (SETTINGS, a key of the top row, lists each key by its name over its value; a tap on one opens its value to edit, or, for Refreshes per Frame, lists the key's values, a tap applying one (at the next launch), while Playback Trim carries its slider on the page itself, live with a Bluetooth output connected and greyed without one; `lit_lamps` has no line there: the lamps set it). A hand edit is for when the app is stopped (it rewrites the whole file at every commit), and a line that breaks the grammar stops the app at startup, naming the line in its log (`adb logcat -s warptempo:I`).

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

An APK that adds a key to the device config (The config, above), or retires one, needs `scripts/warptempo_setup`: the app refuses to start on a missing line and on a line it no longer knows. The clean order, because setup's last step starts whatever app is installed: build the APK, `adb install -r` it AND DO NOT START IT, then run `scripts/warptempo_setup` from the same tree and read its plan (it must show the settings file rewritten), then answer `y`; it corrects the config and starts the app. Run the other way round, setup starts the old app on the new config, which refuses the start with one line in the log and writes nothing; the install and a launch after it then work. THE APK OF 2026-11-30 (the port to Android's own Material design) IS SUCH A ONE: it retires `gui_scale=` and the lamp word `tips`. SO IS THE FIRST APK WITH `playback_trim=` (2026-12-29): it adds that key, and setup appends the defaults file's line for it; its plan must show the line. SO IS THE FIRST APK WITH `playback_trims=` (2026-12-29, the same day): it retires `playback_trim=` and adds `playback_trims=`; setup takes the one line off (`RETIRED_KEYS`) and appends the defaults file's empty line for the other, and its plan must show the settings file rewritten, no `playback_trim=` line left. SO IS THE FIRST APK WITHOUT `waveform_dim=` (2026-12-02): it retires that key, and setup deletes its line. SO IS THE FIRST APK WITH `palette=` AND `frame_beat=` (2026-12-04): it adds those two keys, and setup appends the defaults file's lines for them; its plan must show both lines. SO IS THE FIRST APK WITHOUT THE PALETTE WORDS `tablet` AND `frozen` (2026-12-05): it retires both words, and setup turned a config's `palette=tablet` or `palette=frozen` into `palette=system` (`RETIRED_PALETTES`, beside the retired lamp word's correction, gone since the next one). SO IS THE FIRST APK WITHOUT `palette=` (2026-12-10, Palette 01): it retires the key whatever word it holds, and setup takes the line off the tablet's config (`RETIRED_KEYS`); its plan must show the settings file rewritten, no `palette=` line left. SO IS THE FIRST APK WITHOUT `waveform_grow=` (2026-12-10, Grow 02): it retires the key whatever value it holds, and setup takes the line off the tablet's config (`RETIRED_KEYS`) the same way; the plan must show the settings file rewritten, no `waveform_grow=` line left. AND SO IS THE FIRST APK THAT READS GITHUB'S HOST KEYS FROM A FILE (2026-12-11, Sweep 01): it changes no key, but setup's step 4 places the file it needs beside the deploy key (`github_host_keys`, from this laptop's known hosts), and until a setup has run through that step the app starts and works but refuses every GitHub act ("GitHub refused this device"; the log: `no GitHub host keys at …`); the plan must show the host keys copied. The same holds for any tablet whose app is newer than its last setup run.

HOW THE APP WAS STARTED DECIDES WHAT ANDROID'S BACK DOES ON THE MAIN PAGE, for as long as that start lives. Started from its icon, Back sends it to the background, as any app (stock Android; it keeps running, and it ends when its card is swiped away on the Recents screen, which asks nothing). Started by `adb shell am start` (the line above, and setup's last step), Android's own answer is to close it, and the app then asks about unsaved work first. For the everyday behavior after an install, swipe the card away and start the app from its icon.

AT THAT APK'S FIRST LAUNCH, read the log (`adb logcat -d -s warptempo:I warptempo:F`): one line prints the platform's numbers the program now takes ("the platform's numbers: density N %, touch slop N px, double-tap slop N px, double-tap timeout N ms, minimum scaling span N px, long-press timeout N ms"), one names the typeface it opened ("the canvas's faces: ..."), one, at every open of the sound's stream, names the output it opened onto ("Audio output: deviceId=N, type=..., address='...', key=..., trim=N dB": the address as Android hands it to the app, the key the output's trim is kept under or why there is none, and the trim seated; no line with no piece open or with RELEASE lit, no stream being opened), one the display keep-alive's period and where it came from ("keep-alive 200 ms (the build's idle timer 250 ms)"), and a line beginning "the canvas's face" or naming the canvas's color roles under FATAL is why a launch stopped.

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

A new piece, or a piece's audio on a new tablet. The laptop keeps each piece's audio as a plain file outside any project, under the name it has (the drive backs that copy up); the drop is the one road it reaches the tablet by. Push it to the tablet's Download folder:

```bash
adb push "<the piece's audio>.wav" /sdcard/Download/
# a line saying "1 file pushed"
```

On the tablet: My Files, Download, the file; Share (or Open with), Warptempo; the app may be standing on its blank page (no project), where the drop is taken up too. The app asks for the piece's name in a dialog whose field starts empty: type `<name>` (the piece's folder name, a number as a rule) and OK. The audio is placed under ITS OWN FILE NAME in `<name>/`; a file name the tablet's storage will not keep is placed as `<name>.wav`. A name the tablet cannot keep as a folder (empty, a slash, a line break, a space at either end) is refused on the field's own line. A name already taken asks `Replace '<name>'?`: Cancel returns to the name as typed; Replace makes that piece's folder new, its markers the templates again (the old ones stay in GitHub's history: Getting markers back, below). The app then copies the file into its own projects folder ("Copying...", with a Cancel that leaves nothing) and checks it as a new piece's source (stereo WAV, 16- or 24-bit, 44100 Hz or above; a refusal says why). Then it closes the piece open and opens the new one, writing its markers' templates: where the piece open is another with unsaved markers, it asks first as OPEN does; where it is the piece replaced, it asks nothing and saves nothing. The copy in Download is then not needed: delete it at will.

A score. Make its pages in its folder (A movement's score, above), then zip the folder to a zip named as the project, push it (or land it in the tablet's files by any road, Google Drive among them) and open it with the app:

```bash
tools/score_extract.py "<the score's folder>/<the video or the PDF>" "<the score's folder>" --fit 2304:1028
tools/score_extract.py --zip "<the score's folder>" "<project name>.zip"
# the zip holds pages.txt, the pages it names and audio.wav, nothing else: the source file and the scan cache beside them are left out, and never viewer.txt
adb push "<project name>.zip" /sdcard/Download/
```

On the tablet: My Files, Download, the zip; Share (or Open with), Warptempo. A list titled Add Score shows the projects, the open one marked: tap the one the score belongs to (Cancel leaves nothing; the zip's own name is not read). A project that already holds a score asks `Replace the score of '<name>'?`. The app copies and unpacks the zip ("Copying...") and says `Score added to '<name>'`; that piece's SCORE then shows the new pages, at once where it is the piece open. A zip the tool did not make is refused, `Not a score zip`. Another movement of the same video takes the same zip, added to its own project, as A movement's score says.

Deleting a piece: OPEN (Open Project), then on the Projects page walk the marked row to the piece with the down and up keys at the page's foot (a tap on a row opens it), and DELETE; `Delete '<name>'?`, Delete. The folder goes whole, the audio, the markers, the batch renders and the score with it; the piece's final render stays in the archive. Deleting the piece open opens the next project that can be opened, asking nothing and saving nothing, and where there is none the app stands on its blank page. GitHub is not told: the piece and its checkpoints stay there.

Getting markers back after a Replace or a Delete: GitHub holds the three marker files alone, so the audio comes from the laptop. Drop the piece's audio in again under the project's name (A new piece, above), then on the tablet HISTORY: the piece's checkpoints are there, the folder's name being what joins them. A piece's checkpoints are seen from 2026-12-09 on, the day its sidecars took their fixed names; the earlier ones stand on GitHub and the app does not read them. LOAD on the newest checkpoint restores both marker columns and the settings `scale` and `bpm` (a checkpoint written before 2026-12-09's change, still carrying `title`, `notes`, `url` or `cover`, is not read, below); THE TRIM IS NOT RESTORED by anything in the history view: set it again. A new audio file shorter than a marker's place refuses the load whole. Load before you commit: SAVE in the history view (Force Save and Commit) pressed first commits the templates as a new checkpoint, the older ones still there one step back.

A render leaves the tablet by the archive: the final render of every piece is one file in the render player's archive list (the Archive lamp, a key of the player's foot row), and SHARE there hands the lit render to Android's share sheet, to Drive or any app that takes a file.

A shell on the tablet as the app, for the rare look inside: `adb shell run-as com.warptempo.gui` opens one in the app's data folder, with the app running; the projects are under `/sdcard/Android/data/com.warptempo.gui/files/projects`.

The tablet commits the marker files: in the app, SAVE in the history view (HISTORY; its name under the pen: Force Save and Commit) saves the piece and sends it to GitHub under the title `Update <piece>`, with nothing asked — any change git sees in the piece's files, a trim or view change alone included; with none it says `Nothing to commit`; to undo a checkpoint, load the one before it in place (HISTORY, then LOAD) and commit again. In the main window a tap on SAVE is the plain save, and a long press on it (Hold to save and commit) saves and commits the same way, only while SAVE is lit. When GitHub has newer checkpoints the same press pulls them instead (in the history view SAVE then reads PULL), and while the device is offline it asks GitHub again (in the history view SAVE then reads CHECK). When the pull changes the open piece it asks `Pull GitHub's newer checkpoint and reload this piece?`: Pull pulls and reopens the piece as GitHub has it, its undo history and any unsaved edits gone; Cancel leaves everything as it was. A pull that does not change the open piece runs without asking.

The tablet's pull overwrites whatever it changes: a file GitHub's newer checkpoints change becomes GitHub's even when the tablet holds saved edits to it, or a file of its own at that name. If a pull fails partway (`Pull failed: the files were updated but the branch did not move`), pull again.

The laptop holds no projects clone and never commits; GitHub is the hub, and the markers are read there.

The tablet is the one device that authors: if it breaks, the unfinished movements wait for the replacement, and continue on it where GitHub left off, whatever its screen (2026-12-11: the same grid on two tablets is not required, its difference being of the order of a few frames as the architect reads it, far under the millisecond he hears; on a screen of another width the zoom's grid is that screen's own, and nothing restarts).

## Trouble

`adb devices` is empty with the cable in: the tablet is locked (A new tablet, step 4), Auto Blocker came back on, or USB debugging is off. Try another cable or port. `no permissions` in the list: install `android-udev` (`sudo pacman -S android-udev`).

`more than one device/emulator`: the cable and wireless are both connected and `ANDROID_SERIAL` is not set. Set it, unplug the cable, or drop wireless with `adb disconnect`.

Wireless stopped answering: the tablet rebooted. Plug in the cable and redo Wireless adb.

Screenshots are black, or taps do nothing: the cover is closed, which turns off the screen and the touch panel. Open it.

The taskbar's icons sit a little off their place (a few dp left, a dp up) after the Screen zoom was changed, by Settings or by `adb shell wm density`: One UI's taskbar does not land where it stood, and each change adds to it. Restart One UI Home, which draws it:

```bash
adb shell am force-stop com.sec.android.app.launcher
# it comes back by itself within a few seconds, the taskbar laid out afresh; the app in front stays in
# front and wireless adb keeps answering. The recent apps at the taskbar's right end start over.
```

A reboot does the same and costs wireless adb (above).

`INSTALL_FAILED_UPDATE_INCOMPATIBLE`, or signatures do not match: the APK was signed with another keystore. Restore it (The signing key) and rebuild. Do not uninstall the app: that deletes everything it holds on the tablet, the commits GitHub has not got and the renders included.

The app closes at launch:

```bash
adb logcat -d -s warptempo:I | tail -20
# the last lines name the reason: usually the config file, or a piece folder missing a file
```

With no project on the tablet the app does not close: it stands on its blank page, where a dropped WAV is taken up (A new piece). Only a tablet with no `projects` folder at all refuses the start (`No projects folder at …`): run `scripts/warptempo_setup` (Put the projects on it).

`The file could not be opened` after a file was opened with the app or shared to it: Android would not hand its bytes over, and the app's log has the reason (`adb logcat -d -s warptempo | tail -20`); push the file to Download and open it from My Files. One cause is the other app's, not the file's: an app that offers the file as a part of a larger one of its own is refused by Android before the app reads a byte, and the copy in Download opens. `Not a score zip`: the zip was not made by `tools/score_extract.py --zip`, or was changed after; make it again. `The score zip is damaged`: push it again. `The file could not be copied` or `The score could not be added`: the tablet's storage is likely full; the log names the reason.

The dialog "GitHub refused this device" on the tablet (at a piece's open, or on entering the history view): the log says why (`adb logcat -d -s warptempo:I | grep 'GitHub refused'`). `no GitHub host keys at …`, `bad GitHub host keys at …, line N` or `no GitHub host key in …`: the file of GitHub's host keys beside the deploy key is missing (the app was updated to one that reads it and setup has not run since, or a setup stopped before its step 4; Update the app) or damaged (a hand's doing); run `scripts/warptempo_setup`, which places it again. `GitHub's host key did not match the keys setup placed`: GitHub presents a key the laptop's ssh has not accepted, as on the day GitHub replaces one; let the laptop's ssh accept it under both names (`ssh -T git@github.com` and `ssh -T -p 443 git@ssh.github.com`; where ssh refuses a changed key, `ssh-keygen -R github.com` and `ssh-keygen -R '[ssh.github.com]:443'` first), checking what it shows against GitHub's published fingerprints ("GitHub's SSH key fingerprints", docs.github.com), then run `scripts/warptempo_setup`, which carries the new key with no build (it stops, saying so, where the two names still give one type different keys). Otherwise its deploy key is missing (`no deploy key at …`). Setup replaces the tablet's history and backs nothing up, so first copy the tablet's files home, in case it holds commits GitHub never got:

```bash
adb pull /sdcard/Android/data/com.warptempo.gui/files ~/tablet_files_copy
# then run scripts/warptempo_setup again, reading its plan before you answer y
```

The tablet has no deploy key (`GitHub refused this device`, above): make one and add it to GitHub:

```bash
ssh-keygen -t ed25519 -N '' -C warptempo-tablet -f "$WARPTEMPO_TABLET_DEPLOY_KEY"
cat "$WARPTEMPO_TABLET_DEPLOY_KEY.pub"
# copy the printed line. In a browser: the projects repository on GitHub > Settings >
# Deploy keys > Add deploy key: title "tablet", paste it, tick "Allow write access", Add key.
# Delete the old "tablet" key there.
```

The tablet's clone diverged (the dialog "This device and GitHub have both moved"): its clone is re-placed by `scripts/warptempo_setup` (copy its files home first, above).

Moving the projects to another GitHub repository: point the tablet clone's origin at it (`git remote set-url origin ssh://git@ssh.github.com:443/<owner>/<repository>.git`), give it the tablet's deploy key, and change Projects Repository in the app's Settings to match. The program accepts GitHub's server alone (the two host names are in the program, the keys in the file the setup script places from the laptop's known hosts), so the projects stay on GitHub.

A config or `.settings` carrying a retired key refuses to start or to load: Migrating, below.

## Migrating an older project folder

A folder from before the project model (a bare `.warpmarkers` / `.phaseresetmarkers` pair, perhaps still in the legacy `MM:SS.mmm` timestamps, with a `renders/` folder or a stray output wav in its root) comes into the current layout like this:

1. Make a folder for the project directly under `projects_path`, named for the project, and copy the source wav into it.
2. The conversion tools for timestamps (`migrate_sidecar_to_frames`, `snap_sidecar_to_grid`) left the tree with the laptop's projects (2026-12-09): a pair still in timestamps is not brought forward by this repository.
3. Do not bring the old `.settings` across. Open the project with the wav alone (the first open writes the three templates under their fixed names, `.warpmarkers`, `.phaseresetmarkers` and `.settings`), close the program (swipe its card away on the Recents screen), and where the old frames-format pair is to come across, copy it over the two templates by those fixed names. Nothing of the piece is typed: its final render takes the folder's name.
4. A `renders/` folder is not read: a final render belongs in the archive beside the projects folder (`<folder>.wav`), batch renders in `tmp/`. A sidecar left in the root under a stem (`<stem>.warpmarkers`) refuses the folder.

An unknown key is fatal, with no migration: the fix is deleting the line by hand, with the program not running. A device config still carrying `gui_scale=` (the scale's key until 2026-11-30), or the lamp word `tips` in its `lit_lamps=` line, stops the program at startup: `scripts/warptempo_setup` deletes both from the tablet's config. A `.settings` still carrying `score_path`, `score_first_page`, `score_last_page`, `tab_a_score_position` or `tab_b_score_position` (the score's keys for a few hours of 2026-10-26, in the piece's `score/viewer.txt` since that night) refuses to load the same way: delete those five lines. A `.settings` still carrying `title`, `notes`, `url` or `cover` (the piece's typed keys until 2026-12-09, when a final render came to be named by its project's folder) refuses to load the same way, with no migration: delete those lines; a batch render's recipe still carrying one refuses Load in Place, and a checkpoint still carrying one is not read by the history view (its walk skips it). A piece's `score/viewer.txt` still carrying `score_path=` (the score's folder key until 2026-12-09, when a piece's score became its own `score/` folder) refuses nothing: the file reads as damaged, one line in the log and the defaults (the page range open, the remembered places at the start), and the app rewrites it at the next change; delete the line by hand to keep the range. A `.settings` still carrying `gui_scale`, `audio_player`, `projects_repo`, `playback_speed`, `follow`, `centered`, `center_on_next_marker`, `waveform_magnification_level`, `font_size`, `libm_hash`, `libmvec_hash`, `fftw3_hash` or `fftw3_threads_hash` refuses to load. A device config carrying any of these stops the program at startup: `audio_player=`, `sync_path=`, `hold_delay_ms=`; any `waveform_gain_…=` or `waveform_expander_…=`; `waveform_magnified_ink=`, `waveform_ghost_ink=`; `waveform_magnified_gain=`, `waveform_ghost_reduction=`, `waveform_magnified_gain_db=`, `waveform_ghost_gain_db=`, `waveform_magnification_foreground_db=`, `waveform_magnification_background_db=`; `waveform_compressor_threshold_db=`, `waveform_compressor_ratio=`, `waveform_foreground_gain_db=`; `fg_color=`, `bg_color=`, `fg_border_color=`, `bg_border_color=`, `fg_blend_loud=`, `fg_blend_quiet=`, `waveform_widening=`; `pen_plane_distance=`, `pen_plane_enter=`, `pen_plane_exit=`; `palette_passes=`, `waveform_passes=`; `cue_triangle_rows=`, `cue_triangle_aa=`, `cue_text=` and `cue_lead=`, the cue tuning keys of 2026-10-26, settled the same day at 8 rows authored at 300 %, the staircase, 22 and a gap of 8, and `cue_shadow=`, settled that morning at on; `led_glow=`, the lit LED's glow tuning key of 2026-10-23, settled 2026-10-26 at 4; `rain_fade_in_ms=`, `rain_fade_out_ms=`, `rain_level=`, `rain_crossfade_ms=` and `noise_crossfade_ms=`, the background sound's first keys of 2026-10-28, and `true_colors=`, `calibration=`, `noise=`, `noise_level=`, `noise_restore_level=`, `noise_attenuation_level=` and `noise_crossfade_s=`, the seven retired 2026-11-29 with the conversion, the calibration and the sound (delete the lines with the program not running; `scripts/warptempo_setup` deletes them from the tablet's config). A config still carrying `theme_level=` or any of the twelve colour keys (`waveform_ink=`, `waveform_canvas=`, `waveform_outline=`, `flag_face=`, `flag_face_selected=`, `flag_label=`, `flag_label_selected=`, `invalid_face=`, `invalid_face_selected=`, `invalid_label=`, `playhead_head=`, `playhead_stem=`; 2026-10-03 to 2026-10-04, when every colour moved into the theme files) stops it too: delete those lines (`scripts/warptempo_setup` deletes them from the tablet's config). A `theme=`, `icons=` or `bright_mix=` line (removed 2026-11-21: The config) stops it as an unknown key: delete the line. So does a `key_height=`, `key_width=`, `run_gap=`, `lamp_hold_ms=`, `tooltip_delay_ms=`, `sweep_highlight=` or `waveform_fade_px=` line, the seven settings under tuning removed 2026-11-22, each now built into the program at its settled number (the buttons 36 x 28 U and 6 U apart, Arc's; the lamps' hold 85 ms; the tooltip's waits GTK's own, 500 and 60 ms; the sweep's lightening Arc's 3 %; the waveform's fade over the whole zoom from one level to the next): delete the lines (`scripts/warptempo_setup` deletes them from the tablet's config). The themes folder an earlier build left beside the config is orphaned data nothing reads: remove it by hand if wanted. A config still carrying the line of the waveform's height cap (a key from 2026-09-13 to 2026-10-07; the waveform now takes all the height the other rows leave it) stops it too, as an unknown key naming the line: delete that line. A config missing one of its six lines stops it the same way, every line being required (a `waveform_switch_px=` line, a key of part of 2026-11-14, stops it as an unknown key, which `scripts/warptempo_setup` deletes; `waveform_grow=` joined them 2026-10-31 and was RETIRED 2026-12-10, no line of it stands now, the then advice: add `waveform_grow=1`, which `scripts/warptempo_setup` adds the same way; `osk_key_w=`, `osk_key_h=` and `osk_font_px=`, the on-screen keyboard's settings until 2026-11-26, stop it as unknown keys, which `scripts/warptempo_setup` deletes; `true_colors=`, `calibration=` and the background sound's five, required until 2026-11-29, stop it as unknown keys, which `scripts/warptempo_setup` deletes; `strip_pad=`, required 2026-10-22 to 2026-10-23, `bevel_light=` and `bevel_dark=`, required 2026-10-21 to 2026-10-23, and `text_shadow=`, required 2026-10-21 to 2026-10-22, are removed and stop it as unknown keys: delete the lines); `role=`, required 2026-10-10 to 2026-10-30, is removed and stops it as an unknown key: delete the line (`scripts/warptempo_setup` deletes it from the tablet's config). The keys `waveform=` (the waveform color preset, required 2026-10-14 to 2026-11-01, removed with the presets: the program has one palette), `waveform_column_px=` (the waveform's column width, a tuning key required for part of 2026-11-01, removed 2026-11-01 night: one device pixel at every scale), `tooltip_gap=` (the space between a tooltip and its button, a tuning key required for part of 2026-11-07, removed the same day: 1 U, built in), `chrome=` (its name until 2026-10-21), `caption=` (removed 2026-10-21 with the title bar's color schemes), `scheme=` and `palette=` (renamed `caption=` and `chrome=` 2026-10-13), `font=` (removed 2026-10-12) stop the program too, whatever they say: delete them (`scripts/warptempo_setup` deletes the tablet's `waveform=`, `waveform_column_px=`, `tooltip_gap=`, `chrome=` and `caption=`).
