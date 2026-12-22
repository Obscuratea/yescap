# yescap

Screenshots, markup, text from pictures and screen recording for **KDE Plasma 6 on Wayland**. It uses KWin's own
interfaces, so it does not work on other desktops.

> **Early Access.** yescap is new and has only been used on one PC so far: CachyOS (Arch) with Plasma 6.8 and an AMD
> Radeon RX 9070. Recording on NVIDIA and Intel graphics cards is built in but untested. If something breaks, please
> [open an issue](https://github.com/Obscuratea/yescap/issues) and say which graphics card and Plasma version you have.

![The editor, with numbered steps, a box, an arrow, a highlight and a covered code](docs/editor.png)

- **Capture** an area, a window, a screen or everything, on a frozen screen with a magnifier.
- **Mark up** with arrows, lines, pen, highlighter, boxes, ellipses, text, numbered steps, spotlight, pixelate, blur and
  crop. Marks can be moved and changed until you save.
- **Read text** in any picture and select it like on a web page, in over 40 languages, several at once. This happens on your
  PC; only the language files are downloaded, when you pick one.
- **Record** to MP4 with sound: AV1, HEVC or H.264 on the graphics card, or H.264 on the processor.

To hide a password, cover it with a **Solid** box. Pixelated and blurred text can sometimes be recovered.

| Text you can select in any picture | Settings |
|---|---|
| ![Selected text in a picture](docs/text.png) | ![The settings window](docs/settings.png) |

## Shortcuts

The same as Spectacle's. If another program has them, yescap leaves them alone until you press *Use them for yescap* in
the settings.

| Keys | |
|---|---|
| `Print`, `Meta+Shift+S` | Take a screenshot |
| `Meta+Shift+Print` | Capture an area |
| `Meta+Ctrl+Print` | Pick a window |
| `Meta+Print` | Capture the active window |
| `Shift+Print` | Capture all screens |
| `Meta+R`, `Meta+Shift+R` | Record an area, or stop |
| `Meta+Alt+R` / `Meta+Ctrl+R` | Record a screen / a window, or stop |

## Build

Needs Qt 6.8, KDE Frameworks 6, Plasma 6 (libtaskmanager, layer-shell-qt), GStreamer, Tesseract and CMake. On Arch:

```sh
sudo pacman -S --needed base-devel cmake ninja plasma-workspace layer-shell-qt tesseract libnotify libpulse libva \
  gst-plugin-pipewire gst-plugin-va gst-plugins-base gst-plugins-good gst-plugins-bad gst-plugins-ugly gst-libav
cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build && cmake --install build
systemctl --user daemon-reload && systemctl --user enable --now yescap
```

Or as an Arch package: `cd packaging && makepkg -si`.

KWin only lets a program see the screen if its installed `.desktop` file says so, so yescap has to be installed; running
it from the build folder does not work.

## Command line

`yescap picture.png` opens a picture. `--area`, `--window` and `--screen` start a capture, `--record area|window|screen`
starts or stops a recording, `--stop` stops one, `--settings` opens the settings, and `--full file.png` saves all screens
without asking. `yescap --help` lists them all.

`YESCAP_ENCODERS=x264enc` limits which GStreamer encoders are used, and `YESCAP_NO_VA=1` keeps frames off the VA-API
converter. Both are for finding problems. A build with `-DYESCAP_TEST=ON` can be driven by scripts; don't use it daily.

## If it closes by itself

It is not restarted silently. You get a notification, and the reason is in `~/.local/state/yescap/closed.log`. That file
is the most useful thing to add to an issue; read through it first, it can contain file names. `systemctl --user start
yescap` starts it again.

## License

GPL-3.0-or-later, see `LICENSE`. You may use, change and share yescap; if you share a changed version, share its source
under the same license.

## Third party

`fonts/icons.ttf` holds icons from [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache 2.0, see
`fonts/LICENSE-icons.txt`), cut down to the ones yescap uses.
`protocol/zkde-screencast-unstable-v1.xml` is from KDE's plasma-wayland-protocols; its license is in the file.
