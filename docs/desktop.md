# The desktop

What a LeptOS user sees after logging in, and the keys that work
everywhere. Each app's own keys are in its page (below).

## The screen

- **The strip** along the top belongs to the display server; no window
  covers it. Its left end says the system's name and version (`PRETTY_NAME`
  of `/etc/os-release`). It turns red only while the
  system password prompt is up, so a program cannot fake that prompt. Its
  right end is the tray: the clock and the volume, where a click opens a
  slider (Up/Down 5%, M mutes, Esc closes). A screenshot's note shows
  there too.
- **The icons** below it come from two folders:
  - `~/Desktop`, the user's own: launchers (`.desktop` files), files and
    folders;
  - `/usr/share/Desktop`, every user's (only root adds to it: Archives,
    Files, Image Viewer, Terminal, ...).

  A minimised window shows as an icon too: a little window with its
  title. Open it to bring the window back.
- **Windows** have a title bar with buttons at the right:
  - close, on every window;
  - maximise, on a window that can change size: Terminal, Links,
    NetSurf, the Image Viewer, ...;
  - minimise.

  Drag a window by its title bar. A dialog has only the close button.
- **Notifications** pop up in the bottom-right corner, above every
  window, for a few seconds: an achievement, a program's news. A click
  puts one away; the pointer resting on it holds it. They never take the
  keyboard from what you are typing in, and none shows while the screen
  is locked. Programs send them with `gfx_notify` (`gfx_api.md`), scripts
  with the `notify` command; `notifyd`, started with the session, shows
  them.

## Keys that work everywhere

| Keys | |
|---|---|
| Alt+Tab, Shift+Alt+Tab | the next / previous window to the front |
| Super+Up | maximise the active window, or bring it back to its size |
| Super+Down | minimise the active window |
| Super+D | show the desktop (all windows away); again: bring them back |
| Super+E | open Files |
| Super+I | open Settings (`settings.md`) |
| Super+G | the game being played: a panel over it (time this session, achievements); with no game, the couch view (`games.md`) |
| Super+L | lock the screen (`screen_lock.md`) |
| PrtSc | a screenshot of the screen to `~/Pictures` (`screenshots.md`) |
| Alt+PrtSc | ... of the active window |
| Shift+PrtSc | ... asking where to save it |
| Ctrl+PrtSc, Ctrl+Alt+PrtSc | the screen, the active window: onto the clipboard (`clipboard.md`) |

These keys go by their place on the keyboard, so they stay the same
whatever the keyboard layout (`input.md`). While the lock screen or the
password prompt is up, none of them works.

## On the desktop itself

| | |
|---|---|
| a click | select an icon; a click on empty space re-reads the folders |
| a double click, or Enter | open it: start the app, open the folder in Files, open the file with its app (`file_types.md`) |
| arrows | move the selection |
| F1 | re-read the folders |
| right click | the menu |

The right-click menu:
- **New desktop file** — make a launcher (`deskedit`).
- **Terminal** — a shell in a window.
- **Settings** — every settings panel in one window: Appearance,
  Display, Keyboard and Mouse, Game Controllers, Sound, Apps (the App Manager), System
  Update, and Network, Date and Time, Users and Disks as they come
  (`settings.md`).
- **Lock** — the lock screen.
- **Logout** — after asking.
- **Restart**, **Shutdown** — after asking.

## Sticks and discs

A USB stick, memory card or disc is mounted when it comes, at
`/mnt/<label>`, and the desktop asks whether to open it in Files. To take
it out safely, right-click its folder in `/mnt` (or the empty space
inside it) in Files and choose **Eject**, or use the Disks panel's
**Eject**. No password is asked: the user at the screen may eject. A
disc's tray opens. Files still open on it keep it in: close them first.
See `usb.md`, `fat.md` and `cdrom.md`.

## The apps and their pages

| App | Page |
|---|---|
| Files, Trash | `file_types.md` (Open With), `commands.md` (the shell's file tools) |
| Terminal, the shell | `shell.md`, `commands.md`. Shift+PgUp/PgDn scroll back; Ctrl+Shift+C/V copy and paste (`clipboard.md`) |
| Text Editor (`edit`) | `edit.md` |
| Markdown Editor (`mdedit`) | its window: a C app on MGF (`mgf.md`) |
| Image Viewer | `imageview.md` |
| Archives | `archives.md` |
| Jukebox, radio | `jukebox.md` |
| Video Player | `video.md` |
| EPUB Reader, Calculator, Clock | their windows; `lua_api.md` for Lua apps |
| Links, NetSurf | `links.md`, `netsurf.md` |
| LeptOS GP | `leptgp.md` |
| Monitor | `README.md` (system monitor) |
| Settings: Display, Input, Appearance | `settings.md`, `display.md`, `input.md`, `language.md`, `theme_format.md` |
| System Update | `patching.md` |
| Install LeptOS | `install.md` |
| Settings: Disks; sticks and discs | `settings.md`, `usb.md`, `fat.md`, `cdrom.md` |
