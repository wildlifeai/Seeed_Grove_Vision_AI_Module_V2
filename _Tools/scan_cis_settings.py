"""
Python script to parse a text file containing entries of type HX_CIS_SensorSetting_t, like this:
		{HX_CIS_I2C_Action_W, 0x0103, 0x00},
		{HX_CIS_I2C_Action_S, 0x0001, 0x00},

The output is a file containing binary data.
Thanks to ChatGPT!

This script reads an input text file containing I2C action commands, parses each line, 
and writes the corresponding binary data to an output file.

### How It Works:
1. **Parsing the input file**: Reads each line and extracts three elements using a regex.
2. **Mapping the action type**: Converts the action string into its corresponding byte value using a dictionary.
3. **Converting to binary format**: The 16-bit register is stored in little-endian format, and all values are packed into a binary structure.
4. **Writing to a binary file**: The parsed data is written to an output `.bin` file.

### Usage:
- Run the script from the command line with specified input and output file names:
  ```sh
  python scan_cis_settings.py hm0360_strobe_1.txt hm0360_extra.bin
  ```
- Decode a binary file (for example `RPV3_EX.BIN` copied off a device's SD card) back to text (#162):
  ```sh
  python scan_cis_settings.py --decode RPV3_EX.BIN               # prints to the console
  python scan_cis_settings.py --decode RPV3_EX.BIN rpv3_ex.txt   # writes a file
  ```
  The decoded text uses the same syntax as the input above, so it converts straight back to the same bytes.
  The binary keeps no comments, so register names and reasons have to be added again by hand.

"""

import struct
import re
import sys

i2c_action_map = {
    "HX_CIS_I2C_Action_W": 0,
    "HX_CIS_I2C_Action_R": 1,
    "HX_CIS_I2C_Action_S": 2,
    "HX_CIS_I2C_Action_W_1Byte_Reg": 3,
    "HX_CIS_I2C_Action_R_1Byte_Reg": 4,
}

def parse_line(line):
    pattern = re.compile(r"\{(.*?),\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+)\}")
    match = pattern.match(line.strip())
    
    if match:
        action_str, reg_hex, val_hex = match.groups()
        action = i2c_action_map.get(action_str.strip())
        reg = int(reg_hex, 16)
        val = int(val_hex, 16)
        
        if action is None:
            raise ValueError(f"Unknown action type: {action_str}")
        
        return struct.pack("<BHB", action, reg, val)
    
    return None

# 1 byte action, 2 byte register (little-endian), 1 byte value: the packed HX_CIS_SensorSetting_t
ENTRY_FORMAT = "<BHB"
ENTRY_SIZE = struct.calcsize(ENTRY_FORMAT)
i2c_action_names = {v: k for k, v in i2c_action_map.items()}

def decode_bytes(data):
    """Return the text lines for the binary register table in data."""
    if len(data) % ENTRY_SIZE != 0:
        raise ValueError(f"size {len(data)} is not a multiple of {ENTRY_SIZE} bytes, so this is not a register file")
    lines = []
    for offset in range(0, len(data), ENTRY_SIZE):
        action, reg, val = struct.unpack_from(ENTRY_FORMAT, data, offset)
        name = i2c_action_names.get(action)
        if name is None:
            raise ValueError(f"unknown action type {action} at byte {offset}")
        lines.append(f"\t\t{{{name}, 0x{reg:04X}, 0x{val:02X}}},")
    return lines

def decode_file(input_filename, output_filename=None):
    try:
        with open(input_filename, "rb") as infile:
            data = infile.read()
    except FileNotFoundError:
        print(f"Error: File '{input_filename}' not found!")
        sys.exit(1)
    try:
        lines = decode_bytes(data)
    except ValueError as err:
        print(f"Error: '{input_filename}': {err}")
        sys.exit(1)
    text = f"// Decoded from {input_filename}: {len(lines)} entries\n" + "\n".join(lines) + "\n"
    if output_filename is None:
        print(text, end="")
    else:
        with open(output_filename, "w") as outfile:
            outfile.write(text)
        print(f"Text written to {output_filename} ({len(lines)} entries)")

def convert_file(input_filename, output_filename):
    try:
        with open(input_filename, "r") as infile, open(output_filename, "wb") as outfile:
            for line in infile:
                binary_data = parse_line(line)
                if binary_data:
                    outfile.write(binary_data)
        print(f"Binary data written to {output_filename}")
    except FileNotFoundError:
        print(f"Error: File '{input_filename}' not found!")

if __name__ == "__main__":
    if len(sys.argv) in (3, 4) and sys.argv[1] == "--decode":
        decode_file(sys.argv[2], sys.argv[3] if len(sys.argv) == 4 else None)
        sys.exit(0)

    if len(sys.argv) != 3:
        print("Usage: python scan_cis_settings.py <input_file.txt> <output_file.bin>")
        print("       python scan_cis_settings.py --decode <input_file.bin> [output_file.txt]")
        sys.exit(1)
    
    input_file = sys.argv[1]
    output_file = sys.argv[2]
    
    convert_file(input_file, output_file)
