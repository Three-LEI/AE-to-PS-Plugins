<p align="center"><img src="docs/assets/social-preview.jpg" alt="AE to PS · 41 native Photoshop filters with a comparison preview" width="1280"></p>

# AE-to-PS-Plugins

**41 free, open-source native Windows x64 Photoshop filters inspired by After Effects.**

[简体中文](README.md)

**[Download 0.42 for Windows](https://github.com/Three-LEI/AE-to-PS-Plugins/releases/download/v0.42/AE-to-PS-Plugins-0.42-Windows-x64.zip)** · [Effect catalog](docs/EFFECTS.md) · [Gallery](docs/GALLERY.md)

## What's new in 0.42

- All 41 filters now have a Compare menu in the preview: Composite, Original, Split vertical, and Split horizontal. In split modes the original is on the left/top and the effected image on the right/bottom; drag the divider.
- Comparison is preview-only. It does not change thumbnail size, zoom/pan, Smart Filter parameters, effect cores, or the parameter protocol.
- The cover uses a real Deep Glow before/after comparison in the existing bright poster style.

[Release notes](docs/RELEASE_0.42.md) · [Preview controls](docs/ADAPTIVE_PREVIEW.md)

## Install

1. Download the Windows x64 plug-in ZIP, quit Photoshop, and back up existing copies.
2. Copy the required `.8bf` files into Photoshop's `Plug-ins` folder and restart Photoshop.
3. Open a `ZaYu-` group in the Filter menu. Convert a layer to a Smart Object first to edit the settings later.

Windows and Photoshop must be 64-bit. Tested in PS2020 and PS2026. Windows 7 with CC2018 still needs a retest. [Validation scope](docs/VALIDATION.md)

## Build and license

Built with C++20, LLVM-MinGW, Win32, Dear ImGui, and D3D11. [Build guide](docs/BUILDING.md) · [Contributing](CONTRIBUTING.md) · [Report an issue](https://github.com/Three-LEI/AE-to-PS-Plugins/issues/new/choose)

Project code is [MIT licensed](LICENSE). Demo photos and captures that contain them follow the [demo asset license](docs/assets/README.md). [Third-party notices](THIRD_PARTY.md)

by: 淚泪泪 / Three-LEI
