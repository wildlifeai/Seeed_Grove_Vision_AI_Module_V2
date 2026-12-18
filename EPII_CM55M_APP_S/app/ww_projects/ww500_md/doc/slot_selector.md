# Firmware Image Slot Selector
#### CGP - 17 April 2026

## Top-level design

Himax writes:

When performing a firmware upgrade using XMODEM, it is necessary to consider the
possibility of an update failure. In such a case, the system must still be able to boot and
operate normally using the previous firmware version.

The implementation approach is to divide the flash memory into two partitions:
Slot A and Slot B . 

The bootloader determines whether to execute the Slot A or Slot B
application at boot time based on a pointer stored in the last sector of the flash memory

## Contents of the selector sector

A new CLI command `write-sel` reads the final sector and writes it as a binary file to the SD card.
This has allowed me to check what is in it, and how it changes as different images are written.

Most of the sector contains 0xFF (the erased state). Only the first 20 bytes contain data.

The bootloader gives an indication of which slot is in use. The following contains the bootloader 
text and the selector sector data.

The `write-sel` command and the function it called has been replaced by `dump-sel` and the function has been modified, 
to simply print the first 32 bytes to the console.

I programmed the firmware images into the XIP memory using the existing XMODEM mechanism, 
then recorded the bootloader output and the contents of the slot selector sector. The results are shown below.

#### Slot A

```
1st BL Modem Build DATE=Jan 17 2025, Version: 2.12
Please input any key to enter X-Modem mode in 30 ms
waiting input key...
slot flash_offset 0x00000000
New MemDesp himax_sec_SB_image_process PASS
set_memory_s_ns
HX_DSP_FLAG 1
jump_addr=0x10000000
Compiler Version: ARM GNU, 14.3.1 20250623
```

Hex dump of slot selector sector

```
Slot selector (0x00fff000, first 32 bytes):
000: 48 49 4d 41 58 57 45 32  00 00 00 00 02 00 00 00 HIMAXWE2........
010: 01 00 04 4d ff ff ff ff  ff ff ff ff ff ff ff ff ...M............
```

The first 8 bytes are ASCII `HIMAXWE2`

Subsequent values are possibly (in LE format):
* slot flash_offset 0x00000000
* some value 0x00000002
* HX_DSP_FLAG 1 (0x0001)
* Checksum 0x4d04

#### Slot B

```
1st BL Modem Build DATE=Jan 17 2025, Version: 2.12
Please input any key to enter X-Modem mode in 30 ms
waiting input key...
slot flash_offset 0x00100000
New MemDesp himax_sec_SB_image_process PASS
set_memory_s_ns
HX_DSP_FLAG 1
jump_addr=0x10000000
Compiler Version: ARM GNU, 14.3.1 20250623
```

Hex dump of slot selector sector

```
Slot selector (0x00fff000, first 32 bytes):
000: 48 49 4d 41 58 57 45 32  00 00 10 00 02 00 00 00 HIMAXWE2........
010: 01 00 7c 16 ff ff ff ff  ff ff ff ff ff ff ff ff ..|.............
```

The first 8 bytes are ASCII `HIMAXWE2`

Subsequent values are possibly (in LE format):
* slot flash_offset 0x00100000
* some value 0x00000002
* HX_DSP_FLAG 1 (0x0001)
* Checksum 0x167C

## Wildlife Watcher slot metadata record (added with camera switching)

The dual-image camera switching feature (`camera_switch.c`, `xip_manager.c`) stores a small
metadata record in the spare (0xFF) bytes of this same sector, at byte offset 32 - after the
bootloader's 20-byte header, which the bootloader ignores:

```
offset 32:  'W' 'W' 'S' 'M'   magic
offset 36:  variant of Slot A (1 byte)
offset 37:  variant of Slot B (1 byte)
offset 38:  reserved (2 bytes, 0xFF)
```

Variant values: 0 = unknown / just rewritten, 1 = HM0360 (night/IR image), 2 = RP3 (day/colour
image). Each firmware image labels its own slot at boot (`cameraSwitch_labelBootSlot()`), and
`write_slot_selector()` preserves the record across sector rewrites. The `slots` CLI command
reports it; the automatic switching logic will only flip to a slot whose recorded variant
matches what is wanted.

Note: a bootloader X-Modem burn rewrites the whole selector sector and so RESETS the labels -
`slots` reporting `'unknown'` after a recovery burn is normal, and self-heals the first time
each slot boots. For the update paths and the recovery procedure see
`_Documentation/firmware_update_and_recovery.md`.

A label write can also be lost silently: seen once in the field, the brief mid-update boot
between the two flashes of a dual-image update failed to record its label, leaving the app's
camera switching stuck on 'unknown' until that image booted again. `cameraSwitch_labelBootSlot()`
now logs every failure path to the console and retries the flash write once
(`labelBootSlot: ...` messages), and the mobile app allows an explicit-confirm switch into an
unlabelled slot (safe: `xip_switch_slot()` refuses slots without a valid secure-boot image, and
the switch itself re-labels the slot at boot).

## Single-camera deployments

A WW500 can run with one camera image only, HM0360-only or RP3-only (#184). This is a
supported configuration, not a fault:

- Leave op 26 (`OP_PARAMETER_SLOT_SWITCH`) at 0, its default, so there is no automatic
  switching. The other slot can be empty, unlabelled or hold the same variant.
- `slots` then reports the other slot as `'unknown'` if it holds no labelled image. That is
  expected here.
- With op 26 = 1 and no image of the other variant, switching cannot happen, so the device
  takes no light checks for it and does not wake every op 24 minutes
  (`cameraSwitch_isPossible()`, 18 December 2026). It logs `Auto camera switch is on, but the
  other slot holds ...` once a wake. Leave op 26 at 0 anyway: it says what the device does.

## The rest of the flash

| Physical address | Contents |
|---|---|
| 0x00000000 to 0x000FFFFF | Firmware slot A |
| 0x00100000 to 0x001FFFFF | Firmware slot B |
| 0x00200000 to 0x00EFFFFF | NN model area |
| 0x00F00000 to 0x00F02FFF | Saved state: see [WW500_XIP_saved_state.md](WW500_XIP_saved_state.md) |
| 0x00F03000 to 0x00FFEFFF | Unused |
| 0x00FFF000 to 0x00FFFFFF | This selector sector |

The authoritative map is in `xip_manager.h`. An X-Modem burn rewrites the selector sector but
leaves the saved-state area alone.
