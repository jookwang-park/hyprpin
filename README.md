# hyprpin

Dynamic workspace pinning for Hyprland 0.55+.

`hyprpin` remembers a match rule for the active window and sends future matching windows back to the workspace where the rule was created. This is **not** Hyprland's sticky `pin`: windows are not shown on every workspace.

## Features

- Pin windows by `initialClass`, `class`, `initialTitle`, `title`, or combined fields
- `auto` mode for stable default matching
- `window` mode for targeting one window within the same app
- Persistent rules stored in `hyprpin.tsv`
- `hyprctl`, legacy dispatcher, and Lua config APIs
- Optional visual styling through the internal `hyprpin` window tag

## Requirements

- Hyprland `0.55.0` or newer
- Hyprland headers matching the running Hyprland version
- C++23 compiler, `make`, and `pkg-config`

> Hyprland plugins must be built against matching headers. If the plugin fails to load after a Hyprland update, run `hyprpm update` or rebuild with current headers.

## Installation

### hyprpm

```sh
hyprpm add https://github.com/jookwang-park/hyprpin.git 
hyprpm enable hyprpin
hyprpm reload
```

### Manual build

```sh
make
hyprctl plugin load "$(realpath ./hyprpin.so)"
```

For development:

```sh
make test
make reload
```

## Usage

```sh
hyprctl hyprpin pin      # pin active window to current workspace
hyprctl hyprpin toggle   # pin or unpin active window
hyprctl hyprpin unpin    # remove pin for active window
hyprctl hyprpin list     # list saved pins
hyprctl -j hyprpin list  # list saved pins as JSON
hyprctl hyprpin clear    # remove all pins
```

### Match modes

`pin`, `toggle`, and `unpin` accept an optional match mode:

```sh
hyprctl hyprpin toggle [auto|window|initialClass|class|initialTitle|title|field+field]
```

Default mode is `auto`, which tries:

1. `initialClass`
2. `class`
3. `initialTitle`
4. `title`

Use `window` to distinguish windows from the same app. It is equivalent to `initialClass+initialTitle`.

```sh
hyprctl hyprpin toggle window
hyprctl hyprpin toggle initialClass+initialTitle
```

## Lua config

```lua
hl.bind("SUPER+SHIFT+P", hl.plugin.hyprpin.toggle())
hl.bind("SUPER+SHIFT+W", hl.plugin.hyprpin.toggle("window"))
hl.bind("SUPER+SHIFT+C", hl.plugin.hyprpin.toggle("initialClass+initialTitle"))
```

Available helpers:

```lua
hl.plugin.hyprpin.toggle([match])
hl.plugin.hyprpin.pin([match])
hl.plugin.hyprpin.unpin([match])
hl.plugin.hyprpin.clear()
hl.plugin.hyprpin.list()
```

`toggle()`, `pin()`, `unpin()`, and `clear()` return Lua functions suitable for `hl.bind` / `hl.dispatch`.

## Legacy dispatcher

```ini
bind = SUPER SHIFT, P, hyprpin, toggle
bind = SUPER SHIFT, W, hyprpin, toggle window
```

In Lua config mode, prefer the Lua helpers for binds and `hyprctl hyprpin ...` for CLI usage.

## Styling

Pinned windows are tagged internally as `hyprpin`.

By default, `hyprpin` applies this border style:

```ini
border_color rgb(33ccff) rgb(33ccff)
```

Configure or disable it:

```lua
hl.config({
  plugin = {
    hyprpin = {
      default_border = true,
      border_color = "rgb(33ccff) rgb(33ccff)",
    },
  },
})
```

You can also add your own rules using the same tag:

```ini
windowrule = opacity 0.92 0.86, tag:hyprpin
windowrule = no_blur 0, tag:hyprpin
```

## State file

Rules are saved next to your Hyprland config as `hyprpin.tsv`:

- `$XDG_CONFIG_HOME/hypr/hyprpin.tsv`
- `$HOME/.config/hypr/hyprpin.tsv`

For tests or temporary profiles, override the path:

```sh
HYPRPIN_STATE_PATH=./hyprpin.tsv hyprctl plugin load "$(realpath ./hyprpin.so)"
```
