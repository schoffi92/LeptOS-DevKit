# Network Sound

Sends what a LeptOS computer plays to another computer, or plays what
another one sends: the music of one room in the next, a microphone to the
machine that records, a program on a computer without speakers.

```sh
make lapp                             # on Linux; on LeptOS: make DEVKIT= lapp
sudo pkg install netsound.lapp
```

On the computer that is to be heard, let the sound through the firewall
once, then wait for it. On the other one, send:

```sh
sudo fw add allow in udp port 5004                       # the listener, once
/apps/netsound/bin/netsound receive 192.168.1.20         # ... the sender's address
/apps/netsound/bin/netsound send 192.168.1.30            # the sender: the listener's
```

Both run until Ctrl+C. Their users must be in the group `audio`
(`sudo usermod -s NAME`; the first user is).

| Option | |
|---|---|
| `--port N` | another UDP port than 5004 |
| `--name NAME` | the node's name in the audio graph (`netsend`, `netreceive`), for a second one |
| `--no-links` | make no links; **Sound Links** in the Settings or `soundctl link` does |
| `--seconds N` | stop after that |
| `-v` | tell every 10 seconds how it goes |
| `send --card` | what is heard here, effects and received sound too, not only what programs play |
| `send --mic` | the microphone |
| `receive --delay MS` | how much sound to keep waiting: 20 to 300, 60 if not given. More for a network that stutters (Wi-Fi) |
| `receive --any` | play whoever sends, not one address only. One at a time |

What is sent is also heard here; take the link to the card away in Sound
Links to hear it there only. Two computers may send to each other, but not
both with `--card`: the sound would go round in circles.

**It is not encrypted**, and a sender's address can be forged: anyone on the
way can listen, a microphone too. Use it in a network you trust. (`ssh -L`
does not help: it carries TCP, and this is UDP.)

## With other systems

The packets are RTP (RFC 3550) with 16-bit stereo sound (L16), 48000 Hz,
payload type 96; 44100 Hz as type 10 is understood too. Other programs
speak that. For what LeptOS sends, a player needs a description:

```
v=0
o=- 0 0 IN IP4 0.0.0.0
s=LeptOS
c=IN IP4 0.0.0.0
t=0 0
m=audio 5004 RTP/AVP 96
a=rtpmap:96 L16/48000/2
```

    ffplay -protocol_whitelist file,udp,rtp leptos.sdp
    ffmpeg -re -i song.flac -c:a pcm_s16be -ar 48000 -ac 2 -f rtp rtp://LEPTOS:5004

## How it works

| File | |
|---|---|
| `netsound.c` | the command, the nodes (libsound) and the network |
| `rtp.c` | the packets |
| `stream.c` | the listener's stock of sound: what comes in lumps, late, twice or never goes out evenly |
| `filter.c` | the sound between two samples, to play at another speed or rate |
| `clock.c` | how fast to play |

**Two clocks.** The two sound cards' 48000 frames a second are never quite
the same. A difference of 0.01 % makes the waiting sound grow or shrink by
0.36 s in an hour, until it is late or runs out. So once a second the
listener looks how much waits, and plays up to 0.1 % faster or slower. That
moves the pitch by less than two cents, a fiftieth of a semitone.

**Delay.** What waits (60 ms), 5 ms for a packet, and a few blocks of the two
audio graphs: about 0.1 s. For a film on the other machine that is just
seen; for playing an instrument along it is too much.

`make check` tests the parts on the build machine, with senders whose clocks
are off, uneven and lost packets, and 2 million damaged ones.
