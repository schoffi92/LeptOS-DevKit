# Mail

**Mail** (`mail`, a pack) reads and writes electronic mail: accounts over
IMAP and SMTP, folders, conversations, attachments. Below it is
`libmail.so`, for programs of your own (from "The library" on).

## An account

The first start asks for one: name, address, password. For Gmail, Fastmail,
iCloud, Yahoo and GMX the servers are known; for others they are on the
Servers tab. OK tries to log in before it keeps the account.

- Gmail, Fastmail, iCloud and Yahoo want an *app password*, made on their
  web pages, not the usual one.
- **Outlook.com, Hotmail and Microsoft 365 do not work**: Microsoft takes no
  passwords from mail programs any more, and Mail has no OAuth sign-in.

The accounts are in `~/.config/mail/accounts`, **with their passwords, not
encrypted**; only their user may read the file. The folders' copies are in
`~/.local/share/mail`: the newest 5000 messages' heads of each folder opened,
and the messages that were read. Without a connection these can still be read.
What is marked, moved or deleted without one waits (in the account's `%todo`),
also over the program's end, and is done with the next connection.

A password the server refused is not tried again by itself (that locks
accounts): F5 tries it again, and so does a change of the account.

## Reading

| Keys | |
|---|---|
| F5 | check for mail (new mail in the inbox also comes by itself, with a notification, while Mail runs) |
| F8 | on in this message, then the next unread one |
| Ctrl+R, Ctrl+Shift+R, Ctrl+L | reply, reply to all, forward |
| Del, Ctrl+E, Ctrl+J, Ctrl+M | trash, archive, junk, another folder |
| Ctrl+G, Ctrl+Shift+U | flag, unread again |
| Ctrl+F | search: what is here at once, then the server's answer (also inside the messages); Esc ends it |
| Ctrl+Shift+F | find in the message shown |
| Ctrl+U | the message as it came |

Unread messages are bold. The marks before a message: a star (flagged), an
arrow (answered), a clip (it has files). View, Conversations puts messages
that answer each other together. A click on a column's title sorts.

**Pictures on the net are not fetched** unless asked for: fetching them
tells the sender that, when and where the message was read. Nothing in a
message runs. A link shows its real address in the status bar and asks
before the browser opens. Attachments are opened from a copy in a directory
of their own under `/tmp`, which goes when Mail ends. An invitation
(`invitation.ics`) opens in Calendar.

How HTML looks: `docs/office.md`, "HTML". View, Plain Text shows the text
alone.

`mail mailto:ann@example.org` begins a message, `mail FILE.eml` shows one from
a file (Files does it too). The copies belong to one running Mail; a second
one started so only shows or writes, and cannot change the accounts.

## Writing

While an address is typed, those of the contacts are offered (`docs/pim.md`):
Down and Up choose, Enter takes one, Esc puts the list away. Message, Add the
Writer to the Contacts keeps an address for later.

Ctrl+Enter sends, Ctrl+S puts a draft on the server; a double click on it in
Drafts goes on with it. Messages are plain text: a draft that another program
wrote with formatting goes on as text, and its original stays on the server.
The window stays until the server took the message (it may take ten minutes
to say so): if it did not, nothing is lost. A copy, with its Bcc, goes into the
Sent folder, unless the server does that itself (Gmail, Yahoo: the account's
More tab).

## The program's sources

`src/user/apps/mail`: `mail.c` (the window), `view.c` (a message),
`compose.c`, `people.c` (the contacts), `accounts.c`, `worker.c` (the threads). `mail --test` is among
the boot tests: it works on made-up folders, without a server.

# The library

`libmail.so` (`src/user/lib/mail`, header `mail.h`) is electronic mail
without a window: it reads and writes messages, talks to IMAP and SMTP
servers, and keeps a copy of a folder on this computer. In the devkit:
`#include <mail.h>`, `pkg-config --cflags --libs leptos-mail`.

All text it gives and takes is UTF-8. What it allocates for the caller is
freed with `free()`. It has no global state; a connection or a message
belongs to one thread at a time (only `imap_wake` and `imap_abort` may come from another).

| File | What is in it |
|---|---|
| `text.c`, `charsets.h` | base64, quoted-printable, 29 one-byte character sets, UTF-16 and UTF-32, encoded words, dates, HTML as plain text |
| `cjk.c` | the tables of the two-byte sets, made by `tools/mkcjk.py` |
| `mime.c` | a message's headers and parts, addresses, writing a message |
| `net.c` | a TCP connection read by lines, with TLS from the start or later |
| `imap.c` | IMAP4rev1 |
| `smtp.c` | SMTP |
| `store.c` | a folder's copy |

## Reading a message

```c
MailMsg *m = mail_parse(raw, n);
printf("%s: %s\n", mail_header(m, "From"), mail_header(m, "Subject"));
char *text = mail_part_text(m, mail_body(m, 0));   /* the plain text */
```

`mail_parse` takes any bytes, also a message that is cut off. Its parts are
those that hold something (`mail_parts`, `mail_part`): texts, pictures,
files; what only groups others is not among them. `mail_part_text` undoes
the encoding, the character set and `format=flowed`. A part's name never has
a `/` in it.

Older mail from Asia is read too: ISO-2022-JP, Shift-JIS, EUC-JP, GBK (and
the two-byte part of GB 18030), Big5, EUC-KR. LeptOS has no fonts for these
languages, though: the text is right (for an answer, or copied elsewhere), but
is not drawn.

A name in an address may hold a comma. `mail_header` quotes it where needed,
so `From`, `To` and the like are lists for `mail_address`, and for
`mail_address_next`, which walks through a long one.

## Writing one

`mail_write` makes a text message with files. The text goes as
quoted-printable, so no server on the way changes it and a paragraph stays
one line. A line end in a subject or a name cannot become a header. The
`Bcc` list is only written into drafts (`bcc`), never into what is sent.

## Servers

`imap_open` and `smtp_send` take a `MailServer`: `MAIL_TLS` (ports 993, 465)
or `MAIL_STARTTLS` (143, 587). The certificate is checked, as everywhere in
LeptOS. `MAIL_PLAIN` works only with a server on this computer: a password
never goes over the network in the open, and there is no switch for it.

The library has its own IMAP and SMTP rather than libcurl's: curl's IMAP
gives the first part of an answer only and cannot wait for new mail.

- `imap_wait` waits with IDLE until something changes in the folder; without
  IDLE it asks once the time is over. Call it again and again, at most 25
  minutes at a time: servers close a connection that is silent for 30.
- `imap_message` does not mark a message as seen.
- `imap_move` uses MOVE, or copies and deletes where the server lacks it.
- `imap_folders` says which folder is for sent mail, drafts and so on
  (SPECIAL-USE, else by the usual names).
- A message of more than 64 MB is not fetched; the connection goes on.
- `imap_abort`, from another thread, ends whatever a connection does.
- `imap_open` sets `errno` to `EACCES` when the name or the password was
  refused.
- When something fails, `imap_error` has the server's words; `imap_lost`
  tells whether the connection is gone.

Logging in is by name and password (`AUTH PLAIN`, `LOGIN`). OAuth is not
there: Gmail and others need an *app password*, made on their web page;
Outlook.com accounts no longer take passwords from mail programs at all.

## The copy kept here

A `MailStore` is a directory: `index` with a line for each message, and
`UID.eml` for each one that was read. `store_sync` makes it like the server's
folder: what is gone there goes here, flags are taken over, new heads are
fetched. Of a folder with more than 5000 messages the newest 5000 are kept.

## Tests

`emailtest` is among the boot tests: encoded words, character sets, addresses,
messages cut off at every byte, writing and reading again, a folder's copy.
With `emailtest PORT SMTPPORT tls|starttls DIR [HOST]` it also talks to a test
server.

`make mail-check` (on the building machine) runs Mail's threads and the
library against an IMAP and an SMTP server that misbehave
(`tools/mail-check`): refused passwords and folders, folders numbered anew,
messages too big, broken connections, work left over from an earlier start.
