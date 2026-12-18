# Python script to convert camera register settings to and from a file
#### File: scan_cis_settings.md
#### Author: CGP 23/2/26, updated for the RP3 camera and `camreg` by Claude (Opus 5.5), 15 December 2026 (#162)

This document describes the `scan_cis_settings.py` script and how it is used.

## Why a register file

The camera sensors (HM0360 and the RP3's IMX708) have many registers which determine how they work. The firmware
writes most of them from fixed tables at sensor init. It is useful to change some of them afterwards, to try settings
during development or to tune a deployed camera, without building new firmware.

So each firmware variant reads an extra register file from the SD card at every sensor init (so the settings survive
DPD and reboots), after the fixed tables, so its entries override them. The file name depends on the variant
(`CAMERA_EXTRA_FILE` in `ww500_md/image_task.h`):

| Variant | File |
|---|---|
| HM0360 (`cis_hm0360`) | `0:/HM0360EX.BIN` |
| RP3 (`cis_imx708`) | `0:/RPV3_EX.BIN` |

The file is in the root of the SD card. It is read by `cis_file_process()` in `ww500_md/cis_file.c`.

## Two ways to write the file

1. **On the device, with `camreg`.** `camreg <addr> <val>` writes a register, adds it to the staged table and saves
   the table to the file (`camreg list` and `camreg clear` too, see `_Documentation/ble_commands.md`). This is the
   usual way now. Only the first 24 entries (`CIS_FILE_MAX_STAGED`) can be edited and re-saved.
2. **On a PC, with this script.** Write a text file and convert it to the binary file.

Either way the file on the card is binary and keeps no comments, so register names, the reason for each value and the
date are lost. To get the settings back as text, for example from a card taken out of a deployed camera, use the
script's `--decode` mode, then add the comments again and keep the text file with the deployment notes.

Two things change when `camreg` re-saves a file that was made with the script:

- Entries past the first 24 are dropped.
- `camreg` finds an entry by its address field only, and stores the entry it changes as a register write
  (`HX_CIS_I2C_Action_W`). So a delay record (`HX_CIS_I2C_Action_S`, whose address field holds the time in ms) with the
  same number as the register written becomes a write. Other entries keep their action.

## The text format

The same syntax as the firmware's own register tables, one entry per line, with comments (which the script ignores):
```
// Strobe Control Registers - 0x3080-0x3089
		{HX_CIS_I2C_Action_W, 0x3080, 0x0B},	// STROBE_CFG enable
		{HX_CIS_I2C_Action_W, 0x3081, 0x00},	// STROBE_SEL
		{HX_CIS_I2C_Action_S, 0x0001, 0x00},	// wait 1 ms
```

The action names are `HX_CIS_I2C_Action_W` (write), `_R` (read), `_S` (delay; the second field is the time in ms),
`_W_1Byte_Reg` and `_R_1Byte_Reg`.

## The binary format

Each entry is 4 bytes, the packed `HX_CIS_SensorSetting_t`: the action (1 byte), the register address (2 bytes,
little-endian) and the value (1 byte). A file whose size is not a multiple of 4 is refused, by the firmware and by
`--decode`.

## Usage

Text to binary:
```sh
python scan_cis_settings.py rpv3_tuning.txt RPV3_EX.BIN
```

Binary to text (`--decode`):
```sh
python scan_cis_settings.py --decode RPV3_EX.BIN               # prints to the console
python scan_cis_settings.py --decode RPV3_EX.BIN rpv3_ex.txt   # writes a file
```

The decoded text converts back to the same bytes.
