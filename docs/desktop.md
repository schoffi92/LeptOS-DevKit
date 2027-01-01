# The desktop

What a LeptOS user sees after logging in, and the keys that work
everywhere. Each app's own keys are in its page (below).

## The screen

- **The strip** along the top belongs to the display server; no window
  covers it. Its left end says the system's name and version (`PRETTY_NAME`
  of `/etc/os-release`); a click there opens the desktop's menu (below),
  also when windows cover the desktop. It turns red only while the
  system password prompt is up, so a program cannot fake that prompt. Its
  right end is the tray: the clock and the volume, where a click opens a
  slider (Up/Down 5%, M mutes, Esc closes). Beside them, only when there is
  something to say: how many connections the firewall blocked in the last
  five minutes (`firewall.md`), and which program hears the microphone or
  what is played. A screenshot's note shows there too.
- **The icons** below it come from two folders:
  - `~/Desktop`, the user's own: launchers (`.desktop` files), files and
    folders;
  - `/usr/share/Desktop`, every user's (only root adds to it: Archives,
    Files, Image Viewer, Terminal, ...). A launcher of your own with the
    same name takes the place of one there.

  A minimised window shows as an icon too, after the others: a little
  window with its title. Open it to bring the window back. When there are
  more icons than fit, a bar at the right shows it: scroll with the wheel,
  the keys, or a click on the bar.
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
| arrows, Home, End, PgUp, PgDn | move the selection |
| the wheel | scroll, when not all icons fit |
| F1 | re-read the folders and the icons' pictures |
| right click | the menu |

The right-click menu, which a click on the system's name at the top left
opens too:
- **New desktop file** — make a launcher (`deskedit`). It asks before it
  replaces one with the same name.
- **Terminal** — a shell in a window.
- **Settings** — every settings panel in one window: Appearance,
  Display, Keyboard and Mouse, Game Controllers, Sound, Sound Links,
  Network, Date and Time, Printers, Users, Disks, Daemons, Firewall, Apps
  (the App Manager), System Update and Hardware Report (`settings.md`).
- **Lock** — the lock screen.
- **Logout** — after asking. The programs that still have a window open are
  ended, whoever they run as, so that the next person finds none of yours:
  save your work first.
- **Restart**, **Shutdown** — after asking.

The desktop does not wait for an answer: while a question or the menu is
open, the shortcuts work and the screen still locks by itself.

A launcher (`.desktop` file) starts its program in the folder `Path=` names
(`~` is the user's home), else in the user's home. In `Exec=` a word with
spaces in it goes in double quotes: `Exec=open "/home/jack/My notes.txt"`;
a backslash there takes the next character as it is, and `%%` is a percent
sign. `X-LeptOS-DiscOnly=true` hides it on an installed
system: Install LeptOS has it.

## In Files and the file dialogs

Names sort as people expect: folders first, capitals and accented letters
beside the plain ones, `file2` before `file10`. Names that start with a dot
(`.config`: a program's settings, mostly) are left out; **Ctrl+H** shows them
and hides them again, in Files also **Show hidden files** in the menu of a
right click on the empty space.

In a dialog that saves, the name may be a path (`/tmp/a.txt`, `../a.txt`);
a folder's path opens that folder.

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
| Documents (DOCX, ODT; export to PDF) | `office.md` |
| Spreadsheet (XLSX, ODS, CSV) | `spreadsheet.md` |
| Mail | `mail.md` |
| Calendar, Contacts | `pim.md` |
| Archives | `archives.md` |
| Jukebox, radio | `jukebox.md` |
| Video Player | `video.md` |
| EPUB Reader, Calculator, Clock, Paint | their windows; `lua_api.md` for Lua apps |
| Links, NetSurf | `links.md`, `netsurf.md` |
| Games; LeptOS GP, Doom, Gears | `games.md`; `leptgp.md`, `opengl.md` (Gears) |
| Monitor | `README.md` (system monitor) |
| Settings: Display, Keyboard and Mouse, Appearance | `settings.md`, `display.md`, `input.md`, `language.md`, `theme_format.md` |
| System Update | `patching.md` |
| Software Center, DevKit | their windows |
| Install LeptOS | `install.md` |
| Settings: Disks; sticks and discs | `settings.md`, `usb.md`, `fat.md`, `cdrom.md` |
