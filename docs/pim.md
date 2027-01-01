# Calendars and contacts

**Calendar** (`calendar`) and **Contacts** (`contacts`) are packs; `pimd`,
started with every session (`/etc/session`), shows the reminders. Below them
is `libpim.so`, for programs of your own (from "libpim" on).

## Calendar

A month, a week, a day, or a list of the next three months (Ctrl+1 to
Ctrl+4). A double click on a day or an hour makes an event there, on an event
it opens it; the arrows go from day to day, Enter opens or makes one, Del
deletes. Ctrl+Left and Ctrl+Right turn the page, Ctrl+T is today, Ctrl+F
searches titles, places and notes, a year back and two ahead.

- **Days and hours** are typed as the language writes them; `2026-12-30`,
  `9`, `0930` and `9 pm` are understood everywhere.
- **Events that repeat**: every day, week or other week, Monday to Friday,
  every month on the same day or the same weekday, every year, with or
  without a last day. A rule Calendar has no name for ("every third Friday
  of March") is kept as it is. A change or a deletion asks: only this one,
  this one and all later ones, or all.
- **Reminders** are notifications. `pimd` shows them, so Calendar need not
  run; those that came due while the computer was off are shown at the next
  login, if the event is not over and they are not older than a day.
- **Calendars** are listed on the left: a click hides or shows one, a right
  click changes its name and colour. View, New Calendar makes one that is
  only on this computer.
- **Files**: `calendar FILE.ics` (Files and Mail open them so) shows what is
  in it and adds it to a calendar. An event that is there already, by its
  UID, is replaced: so an invitation that was changed changes the event.
  Calendar sends no answers to invitations.

Tasks (`VTODO`) are kept, but not shown.

## Contacts

A list with a search over everything on the cards, and the chosen one's
details beside it. Ctrl+N makes one, Ctrl+E or Enter changes it, Ctrl+M
begins a message to it in Mail. The dialog has a name, company, e-mail
addresses, phone numbers, one postal address, a birthday, a web address and
notes; whatever else a card has (a picture, a second postal address) is kept
and written again. `contacts FILE.vcf` adds what is in the file. Groups are
kept, but not shown.

Mail offers the contacts' addresses while one is typed (Down and Up choose,
Enter takes), and Message, Add the Writer to the Contacts puts the writer
among them.

## Accounts

File, Accounts, in either program: an account is for both. It takes the
server's address, a name and a password; the calendars and address books it
has are found and appear among one's own. For Fastmail, iCloud, mailbox.org
and Posteo the addresses are known; for a Nextcloud, Radicale or another
server its first part (`https://cloud.example.org`) is often enough.

- Fastmail and iCloud want an *app password*, made on their web pages.
- **Google does not work**: its calendars can only be reached with a sign-in
  on its own web pages (OAuth), which LeptOS does not have.
- Only `https://` addresses are taken, except for a server on this computer.
- The accounts are in `~/.config/pim/accounts`, **with their passwords, not
  encrypted**; only their user may read the file. The calendars are in
  `~/.local/share/pim`.

Changes are sent a few seconds after they are made, and `pimd` asks the
servers every quarter of an hour. Without a connection everything can be
read and changed; it is sent later. **If the same event was changed here and
on the server, the server's stays and ours is kept beside it as a second
one**, without its guests (or the server might invite them all again). `pimd --once` in a terminal synchronises now and says what went wrong.

## The programs' sources

`src/user/apps/calendar`: `calendar.c` (the window), `views.c`, `edit.c` (the
dialog, and changing one of a series). `src/user/apps/contacts`:
`contacts.c`, `edit.c`. What they share, the calendars and accounts, is
`src/user/lib/pimui`. `src/user/apps/pimd`: the reminders. `calendar --test`,
`contacts --test` and `pimd --test` are among the boot tests: they make
events and cards in a home of their own, without a server.

# libpim

`libpim.so` (`src/user/lib/pim`, header `pim.h`) is calendars and contacts
without a window. In the devkit: `#include <pim.h>`,
`pkg-config --cflags --libs leptos-pim`.

| File | What is in it |
|---|---|
| `tree.c` | iCalendar and vCard files as trees; what we do not know is kept and written again |
| `time.c` | days, clocks in a zone, moments |
| `recur.c` | events that repeat, their exceptions, alarms, changing one of a series |
| `store.c` | a calendar or an address book kept here |
| `dav.c` | CalDAV and CardDAV, over `libcurl` and `libexpat` |

## Files

`pim_parse` takes any bytes and leaves out what is no line of the format; it
also reads the vCard 2.1 of old telephones (quoted-printable, `TEL;CELL:`).
`pim_text` gives a value without its backslashes, `pim_field` one of those
between semicolons (`N`, `ADR`).

## Times

A `PimTime` is what a clock shows and which zone it is in; `pim_moment` makes
a moment of it. Zones are the system's (`/usr/share/zoneinfo/zones.txt`):
today's rules, applied to other years, too. Microsoft's names are known; any
other zone is taken from the file's `VTIMEZONE`, from its last rule.
`pim_set_time` describes the zone it uses in the calendar. `pim_clock` knows
the system's zones only; `pim_clock_in` those of a calendar, too.

## Events that repeat

`pim_occurrences` gives everything between two moments: `RRULE` with
`BYMONTH`, `BYWEEKNO`, `BYYEARDAY`, `BYMONTHDAY`, `BYDAY`, `BYHOUR`,
`BYMINUTE`, `BYSETPOS`, `COUNT`, `UNTIL`, `WKST`; `RDATE`, `EXDATE`, and
exceptions (`RECURRENCE-ID`). A rule is followed by the clock of its own zone.
1500 random rules were compared with Python's `dateutil`; they differ only
where `BYWEEKNO` comes without a weekday: we take the start's, as RFC 5545
says.

Not done: `FREQ=SECONDLY`, `BYSECOND`, `RANGE=THISANDFUTURE`, `EXRULE`; tasks
(`VTODO`) and journals are kept in the files, but nothing shows them.

`pim_exception`, `pim_leave_out` and `pim_end_before` change one of a series,
leave one out, end it there. `pim_master` is the series itself; it is NULL
where there are only exceptions: an invitation to a single day of a series.

## The store

A store is a directory with a file `data`. It is written beside the old one
and renamed, under a lock; `pim_store_put` first takes in what other programs
wrote. So the programs, `pimd` and the synchronising may work at once.
The user's are under `~/.local/share/pim/{calendars,contacts}`.

## Servers

`pim_discover` lists what an account has, `pim_sync` brings one store and the
server together: ours is sent, then theirs is fetched (`sync-collection`,
or a comparison of all ETags).

- Changed on both sides: the server's stays, ours is kept as a second item,
  its title ending in "(2)", without `ORGANIZER` and `ATTENDEE`.
- An answer that was lost: the item is found again by its name and UID. The
  newer version (`LAST-MODIFIED`, `REV`, `SEQUENCE`) stays.
- An item the server fails at (5xx) does not keep the others; after three in
  a row nothing more is sent this time.
- Deleted there and changed here: ours goes back to the server.
- The password goes only over https, or to a server on this computer, and
  only to the account's own hosts, those below them, and those beside one
  whose name is a service's (`caldav.`, `dav.`, `contacts.` and so on).
- Google's calendars want OAuth, which is not there. Nextcloud, Fastmail,
  iCloud (with an app password), Radicale and others take a password.

The accounts are in `~/.config/pim/accounts`, **with their passwords, not
encrypted**; only their user may read the file.

## Tests

`pimtest` is among the boot tests. `pimtest URL USER PASSWORD` also works on
a server, with an empty calendar and address book of its own there; Radicale
3.3 was used. `make pim-check` runs the synchronising on the build machine,
against a server that misbehaves (`tools/pim-check`).
