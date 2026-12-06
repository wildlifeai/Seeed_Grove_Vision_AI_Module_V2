# SD card stops responding in the field

#### File: `CLAUDE_sd_card_fault.md`
#### Path: `_Documentation/development reports/2026-12-03_fileTransferFix/CLAUDE_sd_card_fault.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 5 December 2026

## In short

- **The fault.** A deployed WW500 started reporting "SD card missing" (selftest bit 11) between 17:41 and 17:49 NZ
  time on 3 Dec 2026 and kept reporting it on every LoRaWAN uplink until it was collected. The last photo,
  04:48 UTC (17:48 NZ), is a 0-byte file on the card.
- **The card is fine.** It reads on a laptop, and in a second WW500 it worked on every wake but the first.
- **To the AI processor, the failure looks the same as an empty slot.** Same messages, same ~700 ms, same
  `selfTest 0800`. The card was not answering at all. It was not answering with an error.
- **Leading suspect: the first WW500's supply to the card, or its socket.** The card is powered off in every DPD, so
  the field unit power-cycled it dozens of times and it never came back. Heat in full sun may be a trigger.
- **Update, 5 Dec: flat battery is now the main hypothesis** ([section 5](#5-update-5-dec-low-battery)). Back in the
  first WW500 the card failed again at once, and the BLE processor's `battery` command gave 2.6 V, 0 %. SD cards
  need at least 2.7 V. Not yet confirmed with a meter.
- **Cause found, 5 Dec: one cell was fitted backwards** ([section 6](#6-update-5-dec-a-cell-fitted-backwards)). It had been charged to 1.8 V. With one cell reversed the pack gives about 3 V instead of about 6 V, which matches the LoRaWAN battery reading. As the pack ran down, the SD card was the first part to drop out.
- **Write protect on low battery** ([section 7](#7-write-protect-on-low-battery)): the BLE processor adds the battery voltage to `selftest`, and the AI processor refuses SD writes below a threshold. Tracked separately from the diagnostics and bit 0, but coded together.
- **The low-battery selftest bit (bit 0) is never set.** The bit is defined but no code in the BLE processor sets
  it, on any ww-hardware branch.
- **Proposed firmware changes (not coded):** say why the card failed to start, keep an SD fault record in flash
  that a console command can read, log write failures in detail, and retry once. Retrying would probably not have
  saved the field unit. The diagnostics would have told us why it failed.

**Issues:** [#316](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/316) Improve SD card error reporting (section 4), [ww-hardware#101](https://github.com/wildlifeai/ww-hardware/issues/101) Low battery is never reported (sections 5, 6), [#315](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/315) and [ww-hardware#102](https://github.com/wildlifeai/ww-hardware/issues/102) write protect on low battery (section 7). Coded together.

## 1. Evidence

Bench board: a second WW500, AI processor build `WW500_C02 19:35:20 Dec  3 2026` (`261203_fileTransferFix`
734e8e5f-dirty), HM0360 image. The firmware on the field unit is not recorded here.

| Log | Wake | SD card | Result |
|---|---|---|---|
| [sd_fault.txt](logs/sd_fault.txt) | First wake after cold boot (motion) | Field card fitted | Failed to start: `Card Ready`, `Put the card SPI/Idle state fail`, `Failed error = 3`, `FatFs setup took 712ms`, 3 photos error 13, `selfTest 0800` |
| [sd_fault.txt](logs/sd_fault.txt) | Next wake (BLE), about 1 min later | Field card fitted | Worked in 90 ms. CONFIG.TXT read, `IMAGES.059` with 12 images, next image #6086, state saved |
| [sd_fault2.txt](logs/sd_fault2.txt) | 10:41 (BLE) | Field card fitted | Worked in 84 ms |
| [sd_fault2.txt](logs/sd_fault2.txt) | 11:46:21 (BLE), `ver` sent | **Slot empty** | Same as the first row: `Card Ready`, `Failed error = 3`, 691 ms, `selfTest 0800`. The 11:46:01 wake shows the same (707 ms) |
| [sd_fault2.txt](logs/sd_fault2.txt) | 11:46:35 (BLE), `ver` sent | Field card refitted | Worked in 90 ms |

Facts about the hardware (Charles, 5 Dec):

- The card's supply, 3V3_WE, is off in DPD and comes back on as the AI processor leaves DPD. The card was also off
  while it moved to the laptop and back.
- The HX6538 SPI pins (PB2 to PB5) go to the SD card and nowhere else.
- The field unit was in full sun, so if heat matters it is "too hot", perhaps 40 to 50 °C outside the case.
- The supply voltage on the field unit may have been low. This is not yet confirmed.

## 2. What the logs mean

**`Card Ready` does not mean the card replied.** The card driver
(`EPII_CM55M_APP_S/middleware/fatfs/port/mmc_spi/mmc_we2_spi.c`) starts the card like this:

1. `SD_powerUpSeq()` waits 10 ms and sends 80 clocks.
2. `SD_goIdleState()` sends CMD0 up to 21 times, 5 ms apart, expecting the reply 0x01. `SD_readRes1()` takes the
   first byte that is not 0xFF as the reply. With nothing driving MISO (PB3), the pad reads low, so that byte is
   0x00, and `SD_printR1()` prints `Card Ready`.
3. `send_cmd(CMD0)` then waits up to 500 ms for MISO to go high (`wait_ready(500)`), gives up, and prints
   `Put the card SPI/Idle state fail`.

10 ms + 21 tries + 500 ms comes to about 700 ms, which matches all the failed logs. So the failure means MISO stayed
low throughout. Nothing on the board but the card can drive PB3. Either no card was driving it, or the card was
holding it low.

**Why the field unit never recovered.** The firmware tries again on every wake, with the card freshly powered. A
card stuck in a bad state would be reset by that. A fault that persists across dozens of power cycles points to the
card not getting power, or not making contact:

| Cause | Fits the field fault | Fits the one failure on the second board |
|---|---|---|
| Low or sagging 3V3_WE on the first WW500 (battery, or heat). Would also explain the write cut off at 17:48, as cards draw the most current while writing and starting | Yes | Only if the bench supply sagged on the first wake |
| Socket contact on the first WW500, possibly opened by heat | Yes | No |
| The card fails to start now and then from cold | No, it never recovered | Yes |

The single failure on the second board may be a separate, smaller effect, such as how the card was seated.

## 3. Tests to tell the causes apart

1. Look up the first WW500's battery voltage in the LoRaWAN uplinks around 17:41 to 17:49 and afterwards.
2. Put this card back in the first WW500 on its own batteries. If it fails, try a known-good card in the same board.
   This separates board or supply from card.
3. Cold-boot the second WW500 with this card several times. If the first wake fails again, the card is unreliable
   from cold.
4. From the schematic: are DAT0 (MISO), DAT1 and DAT2 pulled up on the PCB? The SD specification asks for 10 to
   100 kΩ pull-ups on the data lines. Floating DAT1 and DAT2 are a known cause of cards misbehaving at power-up.

## 4. Proposed firmware changes

Not coded. All on the AI processor.

1. **Say why the card failed to start.** Today the driver's error 3 covers four different failures:
   - no reply, MISO low (what we saw);
   - no reply, MISO high;
   - a real reply with error bits set;
   - a reply to CMD0, then a timeout in CMD8 or ACMD41. This is the usual sign of a sagging supply, because the
     card's current rises in ACMD41.

   Replace `Card Ready` with something like `SD: no response, MISO low`. When MISO stays low, also turn on PB3's pad
   pull-up (`SCU_PAD_PULL_EN_E`) for a moment and read the pin, then restore it. Reading high means no card or no
   contact. Reading low means a card that is fitted but unpowered (clamping DO through its protection diodes), or
   one holding DO low. How an unpowered card behaves needs checking on the bench before we rely on it.
2. **Keep an SD fault record in the flash board record.** It would hold the time of the first failed start, the
   number of failed starts since, the failure type from item 1, and the last write error (the FatFS code and the
   driver step that failed). An `sdstat` command, from the console or the BLE processor, reads it and clears it. A
   unit brought in from the field can then say what happened, even if its card was lost or swapped.
3. **Log write failures in detail when they happen.** The 17:48 write failed between creating the file and closing
   it. At the moment the only trace is error 13 on the wakes after.
4. **Retry the start once:** close the SPI driver, wait 100 to 250 ms, start again at the slow clock. To avoid adding
   700 ms to every wake when the slot really is empty, retry only if the card worked on the last wake, which needs a
   "last seen" flag in flash. The AI processor cannot switch 3V3_WE, so this helps with a one-off like the second
   board's first wake, but would not have saved the field unit.
5. **Minor:** do not report an average write time when no file was written. This log shows
   `Average file write time 49952ms` after three failed writes.

Not proposed: a new selftest bit for "card failed in use" as opposed to "no card at boot", or pairing the BLE
processor's battery reading with SD failures. Both are cross-repo contracts and are worth doing only if the
diagnostics above are not enough.

**Recommended order:** 1, 2 and 3 first. They cost little at wake time and turn the next field failure into
evidence. Then 4 with the "last seen" condition, and 5 alongside.

## 5. Update, 5 Dec: low battery

**What happened.** Charles put the card back in the first WW500, on its own batteries. The SD card selftest bit was
set again straight away. The BLE processor's `battery` command reported 2.6 V, 0 %. `selftest` did not set the
low-battery bit.

**Hypothesis: the battery was too flat for the SD card.** The SD specification asks for 2.7 to 3.6 V (the driver's
ACMD41 asks the card for that window). The BLE processor and the AI processor keep working at lower voltages, so the
card is the first part to drop out. This explains the evidence so far:

- the field unit failed late in the day and never recovered;
- the write at 17:48 was cut off, as a card draws the most current while writing;
- the card works in the second WW500 and on a laptop;
- it failed again as soon as it went back in the first WW500.

Before relying on it, confirm with a meter:

1. Measure the battery voltage, to check the `battery` reading. The command's own comment (ww-hardware
   `ble_commands.c`, `processBattery()`) says the value "does not seem to be" right. It is measured through a
   divider that halves VBATT, with 1 ms settling (`VBATTSETTLETIME` in `ww500_c02.h`).
2. Measure 3V3_WE at the card socket during a wake. This is what the card actually sees.
3. Fit fresh batteries in the first WW500 with the same card. If the card then works, the hypothesis holds.

The LoRaWAN uplink already carries the battery level (0 to 254 between 3.0 and 6.4 V, `wwPayload.c`, `addPart1()`).
The uplinks from 3 Dec should show it falling before 17:48.

**Why the low-battery bit is not set.** `SELF_TEST_LOW_BATTERY` (bit 0, BLE processor's half) is defined in both
repos' `selfTest.h`, but the only code that sets it is the BLE processor's `selfTest_test()`. Nothing compares the
battery voltage with a threshold. This is true of every ww-hardware branch (`dev`, `main`, `261129_stuckLEDs`,
`freertosdev`, `261023_devCheck`, 5 Dec). The `battery` command's 0 % is only a scale: `VDD_MIN` is 3000 mV in
`ww500_c02.h`, and 2.6 V is below it.

**Stopping file writes when the battery is low.** The AI processor cannot measure the battery, so the BLE processor
has to decide. Options, simplest first:

| Option | Where | Notes |
|---|---|---|
| A. Set bit 0 below a threshold, with hysteresis | BLE processor | Needed anyway, so the field reports the cause. Bit 0 already exists, so the selftest contract does not change. The threshold must leave margin for the drop under load: the BLE processor measures at rest, the card draws current while writing |
| B. Below the threshold, the BLE processor stops waking the AI processor for photos, and keeps LoRaWAN uplinks going | BLE processor | Protects the card's existing photos and file system, and saves the battery for uplinks. The AI processor needs no change. Needs to check how motion wakes reach the AI processor: if the HM0360 can wake it directly, B alone is not enough |
| C. The BLE processor tells the AI processor (for example a flag beside `setutc`), and the AI processor takes photos but does not write | Both | Adds a cross-repo contract and BLE processor logic, against the "transparent conduit" preference |
| D. AI processor only: after one failed SD write, make no more writes this wake | AI processor | Does not need the voltage. Limits damage once a write has failed, but does not stop the first bad write |

Recommendation: A for reporting and B for protection, with D as a cheap backstop on the AI processor. A and B
need a threshold measured on the bench: the battery voltage at which 3V3_WE falls below 2.7 V during an SD write,
plus a margin.

## 6. Update, 5 Dec: a cell fitted backwards

**Finding (Charles).** Of the first WW500's four cells, three measured about 1.5 V and one 1.8 V, far too high for
a used alkaline cell. That cell had been fitted the wrong way round, so the other three drove current through it
backwards and charged it.

**Check.** Charles fitted one cell backwards on purpose and measured about 3.2 V across the pack. That is consistent
with the voltage the field unit reported over LoRaWAN. With one cell reversed, the pack gives roughly two cells' worth
(three cells less one) instead of four.

**Conclusion.** This is taken as the original cause. The pack started near 3 V and fell as the cells ran down, until
the card's supply dropped below what the card needs. The card failed first because it has the highest minimum supply
on the board (section 5).

**What follows:**

- A reversed or dead cell would be obvious from the battery voltage at deployment: about 3 V instead of about 6 V.
  Option A in section 5 (set bit 0 below a threshold) would have flagged it on the first uplink. The app could also
  warn at deployment if the battery reads well below a fresh pack.
- The firmware changes in section 4 still stand as diagnostics. They would have shown "no response" on every wake,
  which together with bit 0 would have pointed straight at the supply.
- A reverse-charged alkaline cell can leak. Discard that cell and check the holder's contacts.

**Still to confirm:** that the card works in the first WW500 with four good cells fitted the right way round.

## 7. Write protect on low battery

Proposed 5 Dec, not coded. Tracked as its own issue in each repo, separate from the diagnostics (section 4) and
bit 0 (section 5), but to be coded and released together with them. Section 5's options B and C are replaced by this.

**Aim.** At low battery the AI processor still reads the SD card but does not write to it, so a sagging supply
cannot cut a write off and damage the card's file system. The AI processor makes the decision. Neither state machine
changes.

**BLE processor (ww-hardware).** On every wake it already sends `selftest` first
(`aiStateMachine.c`, `handleEventsForWoken()`). It becomes `selftest <mV>`, for example `selftest 3150`, the battery
voltage just measured. The reading takes about 1 ms and is taken while the AI processor is awake, the load that
matters. The check that a reply answers `selftest` compares only the first 8 characters, so it is unaffected.

`selftest` is the carrier, not `setutc`, because:
- it arrives before the AI processor has finished mounting the card (every log so far);
- it is sent on every wake, while `setutc` is skipped if the BLE processor has no time;
- the AI processor already runs it at once, before the card is ready (`runAtOnce` in `CLI-commands.c`).

**AI processor.**
- `selftest` accepts an optional parameter (today it takes none). A plain `selftest`, as the app sends, leaves the
  setting unchanged. No number means "unknown": writes stay on.
- Below a threshold, the SD driver's write function returns "write protected" and its status reports the card as
  write-protected. FatFS then refuses every write (`FR_WRITE_PROTECTED`): photos, new folders, CONFIG.TXT and the
  state save. Reads still work. The tasks already handle a failed write, so they do not change.
- One console line when writes are off, such as `SD writes off: battery 3150 mV, below 4200 mV`. No new selftest
  bit: the BLE processor already knows the voltage and sets bit 0, and bit 11 stays clear as the card is there.
- The threshold starts as a `#define`. Make it an op parameter only if the field needs it, as ops are an app
  contract. No hysteresis: near the threshold, writes switching on and off between wakes is harmless.

**Release order.** The AI processor first, as today's AI firmware rejects `selftest` with a parameter, then the BLE
processor. Both `cross-repo-contracts.md` files gain a line.

**To check when coding:**
1. Every caller's reaction to `FR_WRITE_PROTECTED`. A refused CONFIG.TXT save must not set bit 12 (CONFIG.TXT
   damaged) or restart the counters.
2. Writes that can start before `selftest` arrives. The only known one is creating a new image folder at mount. If
   needed, hold it until `selftest`, as `sdused` already waits for the settings.
3. Whether the HX6538's SPI flash (Winbond) shares the card's rail. If it does, gate the flash writes at sleep
   (fast-start record, board record, RTC calibration) with the same flag.
4. The threshold, measured on the bench: the pack voltage at which 3V3_WE falls below 2.7 V during an SD write,
   plus a margin.
5. What is lost while writes are off: photos, and counters saved in CONFIG.TXT.
