# Freefall Bar for Linux

![Freefall's compact command bar and mode picker](bar.png)

Ask about a screen, preview steps or try a sample task without a terminal.
The bar runs as a Wayland overlay on Hyprland. It takes keyboard focus on
demand and reserves no space. On X11 it requests a floating, always-on-top
window.

## Install

Use the [Freefall v0.3.0 Linux x86_64 AppImage](https://github.com/walidboulanouar/freefall/releases/tag/v0.3.0).
Check its SHA-256 against that release and install it as an executable named
`~/.local/bin/freefall`. It provides the local Freefall service. The bar
builds this fork’s Linux client as `freefall-bar-client` and installs it
beside `freefall-bar`. Your terminal command stays unchanged.

The build uses a C++17 compiler and make. The client needs Rust and Cargo
(tested with 1.98.1), Clang, pkg-config and the PipeWire development files.
Qt Quick renders the bar, Qt SVG loads the app icon, and LayerShellQt
with Qt Wayland keeps the
window floating without reserving any space. The installer uses
desktop-file-utils to check and register the launcher. Tested with
Qt 6.12.0, LayerShellQt 6.8.1 and desktop-file-utils 0.28. On Omarchy
the package names are `base-devel qt6-base qt6-declarative qt6-svg qt6-wayland
layer-shell-qt desktop-file-utils rust clang pkgconf libpipewire`. The
desktop session needs `~/.local/bin` on PATH. Live screen sharing needs PipeWire and the
desktop's ScreenCast portal.

From `clients/linux/bar`, run `bin/install`. Open **Freefall** in the
application launcher. To try it without installation, run `bin/build`
and then `build/freefall-bar --demo`. To remove the bar, close it and
run `bin/uninstall`. This restores the previous user launcher when present.

## Use

- Click **Dry run → Try offline demo** to run a scripted example with a
  synthetic image. The demo ignores any text in the bar.
- **Dry run** is the default. It lets the model plan actions and shows
  the final summary if the model did not send a separate reply. Select
  **Guide** to ask a question about your screen. Both modes leave the
  mouse and keyboard alone.
- Type a request and press **Enter**. Review who will receive it. Choose
  **Share once** to send the request and screen frames for this task.
  On Wayland, pick the monitor in the system dialog. Hide private content
  first, including any visible background windows. **Cancel** keeps your
  text. Use the square stop button to interrupt a running task.
- The bar uses `chatgpt:` through an existing Codex CLI login by default.
  A provider set in the launch environment takes precedence. For example,
  close the bar and run `FREEFALL_PROVIDER=ollama:qwen3-vl:4b freefall-bar`
  with a local vision model available. The bar uses the local safety
  checker. It has no microphone or Drive mode.
- Drag the dots beside the logo to move the bar. Click the logo to
  collapse or expand it. Click the mode name to see the menu and exit
  control. Open the launcher again to expand the existing bar.

| Key | Action |
| --- | --- |
| Enter | Request a preview of the recipients |
| Ctrl+L | Select the prompt |
| Ctrl+M | Open or close the mode menu |
| Esc | Cancel the task or dismiss the panel, then collapse the bar |
| Ctrl+Q | Quit and stop the bar's processes |

### If screen sharing times out

When **Waiting for screen access** appears, choose a screen in the system
picker. If the picker times out, **Try again** keeps your question and
asks for approval again. On Hyprland, **Restart sharing…** opens a
confirmation before restarting the current user's Hyprland portal. This
ends other active screen shares, so finish those first. After a restart
press **Enter**, review the recipients and choose **Share once**. Freefall
never resends the request automatically.

## How the bar connects

Each request starts an isolated local service on a fresh loopback port.
The v0.3 client's owner proof binds the client to that service. A first
connection with no task reports the recipients without starting a capture.
After approval, the bar starts a second client with the same service and a
temporary consent file. The demo uses the fake provider and fake backends.
Only a verified dry run can use the final note on a completed user task as
its reply. The bar ignores notes from subtasks and stopped tasks.

Only the bar position persists. The temporary home isolates the bar from
the CLI's consent, task history and configuration files. A provider can still
retain data according to its own policies. The normal Codex login is used
via `CODEX_HOME`. Freefall receives the prompt as a process argument, which
may be visible to other local processes. Keep secrets out of the prompt.

## Verify

```sh
bin/lint
bin/test
tests/launcher
tests/install
FREEFALL_TEST_APPIMAGE="$HOME/.local/bin/freefall" bin/test
FREEFALL_TEST_APPIMAGE="$HOME/.local/bin/freefall" bin/test-xvfb
```

The first four checks use isolated fixtures. The last two exercise the
official AppImage and this fork’s client. The Xvfb test needs `xvfb-run`,
`xauth` and `dbus-run-session`. It checks both a spoken reply and a
summary-only reply with scripted models on a private, empty X server.
No test sends a real desktop to a provider.
