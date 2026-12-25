# EdgeLerp

Proportional mouse crossing between side-by-side monitors on X11.

When two monitors have different vertical resolutions, the cursor appears to
jump up or down as it crosses between them, and it hits an invisible wall
wherever the taller one has no neighbour at that height. EdgeLerp fixes both:

- **Proportional height:** leaving one monitor at 50% of its height enters the
  other one at 50% of its height.
- **No dead edges:** pushing against a part of the edge with no monitor beside
  it still crosses, at the matching height.

For example, with a 3440x1440 monitor to the right of a 2560x1080 one,
bottom-aligned:

| Crossing | y before | y after |
|---|---|---|
| Right to left, near the top (was a wall) | 180 | 495 |
| Right to left, middle | 720 | 900 |
| Left to right, middle | 900 | 720 |

Nothing is rescaled: it only moves the cursor.

## Requirements

- An X11 session, with XInput 2 and RandR 1.5
- A C compiler, `make`, and the development files for libX11, libXi and libXrandr

On Fedora:

```sh
sudo dnf install gcc make libX11-devel libXi-devel libXrandr-devel
```

## Install

```sh
make install
```

This builds EdgeLerp and installs it to `~/.local/bin/edgelerp`. It needs no
root access, special groups or configuration.

To start it with i3, add this to `~/.config/i3/config`:

```
exec --no-startup-id ~/.local/bin/edgelerp
```

## Usage

```sh
edgelerp      # run
edgelerp -v   # run and print the monitors and every correction
pkill -x edgelerp   # stop
```

Only one instance runs at a time. Monitor changes are picked up automatically.

## How it works

EdgeLerp listens for raw pointer motion (`XI_RawMotion`), which is reported even
while the cursor is stuck against an edge. When the cursor crosses to an
adjacent monitor, or is pushed against a dead part of a shared edge, it is
warped to the linearly interpolated height on the other side.

It stays out of the way in two cases:

- **Fullscreen:** corrections pause while the focused window is fullscreen
  (`_NET_WM_STATE_FULLSCREEN`), so games keep their normal behaviour.
- **Jumps by other programs:** moves that start or end far from the edge, such
  as a window manager warping the cursor on a focus change, are ignored.

## Limitations

- X11 only. It does not work in a Wayland session.
- Only side-by-side monitors whose edges touch; not stacked ones.
- It uses each monitor's height in pixels, not its physical size, so it feels
  best when the monitors are about equally tall.
- Borderless games that do not report themselves as fullscreen do not pause it.
- A window dragged between monitors may jump vertically as it crosses.

## License

[MIT](LICENSE)
