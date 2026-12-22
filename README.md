# yescap

Screenshots, markup, text from pictures and screen recording for **KDE Plasma 6 on Wayland**. It uses KWin's own
interfaces, so it does not work on other desktops.

- **Capture** an area, a window, a screen or everything, on a frozen screen with a magnifier.
- **Mark up** with arrows, lines, pen, highlighter, boxes, ellipses, text, numbered steps, spotlight, pixelate, blur and
  crop. Marks can be moved and changed until you save.
- **Read text** in any picture and select it like on a web page, in over 40 languages, several at once. This happens on your
  PC; only the language files are downloaded, when you pick one.
- **Record** to MP4 with sound: AV1, HEVC or H.264 on the graphics card, or H.264 on the processor.

To hide a password, cover it with a **Solid** box. Pixelated and blurred text can sometimes be recovered.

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
sudo pacman -S --needed base-devel cmake ninja plasma-workspace layer-shell-qt tesseract libpulse libva \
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
without asking.

`YESCAP_ENCODERS=x264enc` limits which GStreamer encoders are used, and `YESCAP_NO_VA=1` keeps frames off the VA-API
converter. Both are for finding problems. A build with `-DYESCAP_TEST=ON` can be driven by scripts; don't use it daily.

## License

GPL-3.0-or-later, see `LICENSE`. You may use, change and share yescap; if you share a changed version, share its source
under the same license.

## Third party

`fonts/icons.ttf` holds icons from [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache 2.0).
`protocol/zkde-screencast-unstable-v1.xml` is from KDE's plasma-wayland-protocols; its license is in the file.
