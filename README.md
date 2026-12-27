<p align="center">
  <img
    width="100"
    src="extra/durios.png"
    alt="Durios text logo"
  />
</p>

**Durios** is a high-performance, native launcher for your desktop. It is a fork of [Vicinae](https://github.com/vicinaehq/vicinae) that only connects to the internet when you use an extension store.

It comes with a rich set of built-in modules and can be easily extended using the [Typescript SDK](https://docs.vicinae.com/extensions/introduction).

Drawing inspiration from the [Raycast launcher](https://www.raycast.com/), Durios provides a mostly compatible extension API, allowing reuse of many existing Raycast extensions with minimal modification.

Durios is designed for developers and power users who want fast, keyboard-first access to common system actions.

## Features
- Launch apps
- File search
- Emoji picker
- Calculator with history (multiple backends available)
- Clipboard history
- Quickly open links using any app (can be used to set up web search)
- Focus open windows
- script commands
- Bluetooth management (scan, pair, connect, make discoverable)
- Wi-Fi management (through `nmcli` or `iwctl`)
- Nerd Font icon search
- `dmenu` compatibility mode
- Theming system
- Fallback commands
- React/Typescript extension SDK, allowing to build complex search-focused UIs
- Global [extension store](https://github.com/vicinaehq/extensions) (since v0.16.0)
- Raycast compatibility support
  → Includes access to the official Raycast extension store, with one-click installs directly from within the launcher
  → Many extensions may not work yet due to missing APIs or general Linux incompatibilities

## Credits
The following built-in features are ports of MIT licensed extensions:
- Bluetooth: `bluetooth` by Gelei
- Wi-Fi Commander: `wifi-commander` by dagimg-dot and Gareck-OG
- NerdFonts: `nerdfont-search` by fbosch, using the glyph list of [nerd-fonts](https://github.com/ryanoasis/nerd-fonts) (Copyright (c) 2014 Ryan L McIntyre)
- WayRunner: `wayrunner`
