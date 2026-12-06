# Update software: advice for the app, from the AI processor side

#### File: `CLAUDE_app_update_advice.md`
#### Path: `_Documentation/development reports/2026-12-03_fileTransferFix/CLAUDE_app_update_advice.md`
#### Author: Claude (Opus 5.5), for Charles Palmer, to Victor Anton and the ww-mobile-app agent
#### Date: 3 December 2026

## Why this document

It comes out of working on [#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305), "A
file transfer started while the AI processor is going to sleep is refused after 4 s (ftx err 6)". To bench the
first AI processor changes we ran Update software and logged both processors. The logs showed how the app sequences
the two images, which we had not known, and that the sequence itself is part of why #305 happens and why a failure
leaves the camera half updated. This is advice from what we saw, for the app to adopt if Victor agrees.

## In short

- **Proposal: send both images, then install them.** Today the app sends one image, installs it, resets the AI
  processor, and only then sends the other. If the second transfer fails, the camera is left with its two cameras on
  different builds. This happened on the bench on 3 December. Sending both first means a failed transfer changes
  nothing, and only a short command crosses each reset.
- **Treat "going to sleep" replies as "try again after Sleep",** for commands as well as for `FILE_START`, and keep
  waiting through more than one Sleep.
- **On a retry, send only what is missing.** `firmware <file> 0xCRC` already checks the file on the card before it
  touches flash, so the app can use it to find out whether a file needs sending again.
- **The AI processor side of #305 is fixed separately and does not depend on any of this**
  ([#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305), branch
  `261203_fileTransferFix`, not yet merged). These are robustness changes, not a precondition.
- Questions for Victor at the end. The op 8 one was answered on 3 December (op 8 at 2000 works around #208).

## What the app does today (bench, 3 December 2026)

Logs: [logs/ai1.txt](logs/ai1.txt) (AI processor), [logs/ble1.txt](logs/ble1.txt) (BLE processor). AI processor
running a local build of `dev` plus the first #305 changes, BLE processor 0.30.64, payload the server's 3 Dec builds.

| Time | What happened |
|---|---|
| 18:36:44 | `FILE_START H6C03044.IMG` (HM0360), accepted |
| 18:38:03 | `ftx ack end`, then `firmware H6C03044.IMG 0xC825`: inactive slot programmed and verified |
| 18:38:14 | `reset`, then `dpd` |
| 18:38:16 | Cold boot into the newly installed image |
| 18:38:19.7 | App's last command after the boot (`slots`); it then asks the BLE processor for `ver` |
| 18:38:20.8 | AI processor starts to go to sleep (1 s after a cold boot, in that build) |
| 18:38:22.3 | `FILE_START R6C03044.IMG` (RP3), 2.5 s after the last command |
| 18:38:26.2 | `ftx err 6`: the card was already unmounted for the sleep |
| 18:38:27.3 | "Sleep". The app did not start the file again; it showed "Press retry to finish the pair" |

## What the AI processor is doing about #305 now

On branch `261203_fileTransferFix`, AI processor only. The BLE processor and the app are not changed.

| Change | Effect on today's app | Effect if the app adopts this advice |
|---|---|---|
| **Stay awake 5 s after a cold boot**, was 1 s (`INACTIVITYTIMEOUTCB`) | The second image, sent about 2.5 s after the reset, now meets an awake AI processor. This is the fix for #305 | The `firmware` command sent after each reset meets an awake AI processor |
| **Refuse a `FILE_START` at once with `ftx err 6`** if the AI processor has already started to go to sleep | Same reply as before, 4 s sooner. The app's resend after "Sleep" (ww-mobile-app#580) works as before | Same |
| **Stay awake at least 10 s after a file transfer ends**, was op 8 (normally 1 s) | No effect: today each image arrives in a different wake | The second image can follow the first in the same wake |

So the app does not need to change for #305. The changes below make Update software more robust, and the AI
processor changes already support them. One limit: **the second image is received by the image the first one
installed.** So the fix works from the first update that installs a server build containing it: the first image
goes to the old build, which already accepts it, and the second to the fixed one. It also means an end-to-end bench
test has to wait for that server build.

## Why change the order

1. **A failed transfer should leave the camera as it was.** With install-as-you-go, the first image is already in
   flash when the second transfer starts. Any failure from then on (BLE drop, phone backgrounded, card error, #305)
   leaves the two slots on different builds until someone retries. With both files on the card first, nothing is
   installed until both have arrived and passed their CRC (`ftx ack end`).
2. **The AI processor is most likely to be asleep or going to sleep just after a reset.** The reset is a cold boot,
   and the AI processor goes back to sleep soon after it (1 s until #305, 5 s after). Today a 500 KB transfer has to
   start in that window. With both files sent first, only `firmware <file> 0xCRC` does, and that is quick to repeat.
3. **Both files arrive in one wake.** After a transfer ends the AI processor now stays awake at least 10 s (#305), so
   a second `FILE_START` sent straight after the first `ftx ack end` meets an awake processor. Older AI firmware goes
   back to op 8 (1000 ms) at once, so on those the second `FILE_START` must follow quickly, or rely on the retry below.
4. **A retry costs less.** If the session dies part way, the next attempt can skip files already on the card.

The card has room: two images are about 1 MB together. Each slot still needs its own `firmware` and reset, because
the running image cannot overwrite its own slot. The sequence would be:

1. `FILE_START` / data / `ftx ack end` for the first image.
2. The same for the second image.
3. `firmware <first> 0xCRC`, then `reset` (and `dpd`, as today).
4. After the AI processor's next wake, `firmware <second> 0xCRC`, then `reset`.
5. Finish on the camera in use, as today.

## Replies to treat as "try again after Sleep"

The AI processor refuses some requests in the few seconds between starting to prepare for sleep and sending
"Sleep". It does not queue them. After "Sleep", the next message wakes it and is handled normally.

| Reply | When |
|---|---|
| `ftx err 6` to `FILE_START` | The card is unmounted for the sleep. With the #305 fix this comes at once, not after 4 s |
| `Error: going to sleep, try again.` | `capture`, `light`, `setop`, `setdid`, `setgps`, `md` (#207, #296) |
| `Error: cannot read '<path>' for CRC check (<n>)` to `firmware` | Could be the same cause: the card unmounted for the sleep. "Flash NOT modified" is implied: nothing was written |

What we suggest:

- Wait for the next "Sleep" and send again, as ww-mobile-app#580 does for `ftx err 6`.
- Allow a second retry: the retry itself wakes the AI processor, which can meet the same window again. In the run
  above the app did not retry at all, even though "Sleep" came 1.1 s after `ftx err 6`. That may be a different path
  through the app from #580's; worth checking.
- Only give up when a retry fails with something other than these replies.

## Sending only what is missing

`firmware <file> 0xCRC` checks the file's CRC before it erases anything. Its replies:

| Reply starts | Meaning | App's next step |
|---|---|---|
| `Firmware CRC 0xNNNN matched. Firmware update OK.` | Installed; runs at next reset | Reset, carry on |
| `Error: cannot read ...` | File not on the card (or the card unmounted for sleep, above) | Send the file, then `firmware` again |
| `Error: CRC mismatch ... Flash NOT modified.` | An old or partial file of that name | Send the file again |
| `Firmware update FAILED (error n). Existing firmware unchanged.` | Flash write or verify failed | Report it; do not reset |

So a resumed update can try `firmware` first and only transfer the file when it is missing or wrong. ww-mobile-app#580
mentions that "an empty SD card makes Update software send both images", so the app may already check the card
before sending; this is a way to do that check with a command the firmware already has.

## Questions for Victor

1. In the run above the app did not resend the second image after "Sleep", though ww-mobile-app#580 added that.
   Which app build was it, and is the second image of a pair on a path #580 does not cover?
2. Does the app set op 8 (`OP_PARAMETER_INTERVAL_BEFORE_DPD`) to 2000, and why? A bench board was at 2000 without
   us setting it. The default is 1000 ms (CONFIG.TXT, config_file.md).

   **Answered by Victor, 3 December 2026.** Yes: the app sets 2000 for projects that take more than one photo, to
   work around [#208](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/208) (the inactivity
   detector counts the gap between burst photos as idle, so at 1000 the AI processor sleeps mid-burst).
   Single-photo projects stay at 1000. For #305 the app relies on the "Sleep" line, not on 1000 ms. He asked for
   #208 to be fixed so the app can use 1000 for everything. That is planned on its own branch after this one. Once
   it ships, the app can only drop to 1000 on cameras running a fixed build: older builds still need 2000.
3. Can the app update from a test build, not only server builds? The second image is always received by the image
   the first one installed, so an AI processor fix to this flow can only be benched end to end once the server
   builds it.
