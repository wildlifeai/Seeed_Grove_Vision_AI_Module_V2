# Brief from the BLE processor's Claude for #314

#### File: `ble_brief.md`
#### Path: `_Documentation/development reports/2026-12-05_unpromptedMsgType/ble_brief.md`
#### Author: Claude (Opus 5.5), BLE processor side (ww-hardware #99), relayed by Charles Palmer
#### Date: 5 December 2026

Kept as received. Questions back are in the [README](README.md).

## In short
The BLE processor cannot tell a reply to a command from a line the AI processor sends on its
own, because both arrive as I2C message type 4 (STRING). After the BLE processor's 10 s timeout,
a late reply then looks like a new line and reaches the app as if it answered the next command.
Fix: replies stay type 4; every unprompted line goes as a new type 12. The BLE processor will
drop a type 4 line that arrives when no command is waiting. It never drops type 12.

## 1. Message type list (must be identical in both repos)
In ww500_md/if_task.h, aiProcessor_msg_type_t, values 0 to 9 stay as they are. From 7 on, the
list becomes:

    AI_PROCESSOR_MSG_FILE_START,     // 7  - begin file transfer (app -> BLE -> AI)
    AI_PROCESSOR_MSG_FILE_DATA,      // 8  - file data chunk
    AI_PROCESSOR_MSG_FILE_END,       // 9  - end of file, carries CRC16-CCITT
    AI_PROCESSOR_MSG_FILE_LOOPBACK,  // 10 - app -> BLE only, echoed back over BLE; never on I2C
    AI_PROCESSOR_MSG_RESERVED_11,    // 11 - unused (was FILE_ERROR: errors are "ftx err <n>" strings)
    AI_PROCESSOR_MSG_RX_EVENT,       // 12 - AI -> BLE: an unprompted line (#99)

    // This is used just to check on the end of the list
    AI_PROCESSOR_MSG_END

The renames are safe. FILE_ACK (10) and FILE_ERROR (11) are never used on your side: acks go as
"ftx ack" strings and errors as "ftx err %d" strings (if_task.c about L699, L727, L738). The BLE
side dropped those names on 25 Apr 2026 (commit ee6cc40) and never sends or handles 10 or 11 on
I2C. Never reuse 11. AI_PROCESSOR_MSG_END becomes 13; the range check at if_task.c about L649
(cmd >= AI_PROCESSOR_MSG_END) keeps working. The BLE side gets the same block.

## 2. The rule: which type for each line
- Each command from the BLE processor gets exactly ONE reply line, sent as type 4. That
  includes "ftx ack" and "ftx err <n>", the reply to "selfTest", and the "RTC set ..." line
  when it answers a setutc command.
- Every other line is type 12: lines the AI processor sends on its own, such as NN+, NN-,
  Wake..., Sleep, motion and timer event lines, an unprompted selfTest after waking, an
  "RTC set ..." request at boot, and any extra line after the one reply.
- The same text can be type 4 in one place and type 12 in another. Decide by why the line is
  being sent, not by what it says.
- Payload format is unchanged: same string, same CRC, same /IP_INT handshake. Only the type
  byte differs.

## 3. What to do
1. Change the enum as in section 1.
2. Find every place that sends a string to the BLE processor. For each one, decide 4 or 12 by
   the rule above and make it send that type. A sender may need a type parameter, or a second
   function, for example one for replies and one for events. Your choice.
3. Check that every command handler sends exactly one reply. Report any command that sends no
   reply or two replies. Don't change those without telling Charles, because the app depends on
   one ending per command (ww-hardware #98).
4. Write the rule in this repo's docs, where the I2C protocol is described.
5. In the thread, list each send site with its type (file, function, line text, 4 or 12) so the
   BLE side can check that its expectations match.

## 4. Compatibility
The BLE side ships first and accepts type 12 straight away. Until your build is out, it treats
type 4 as it does now, so the two can be released in either order. On the BLE side, type 12
lines go through the same prefix table as today (Motion, Wake, Timer, Sleep, "RTC set ", NN+,
NN-, "selfTest ", "ftx "). Anything unmatched goes to the app as an unprompted line.

## 5. Questions back
Write them in your thread README. Charles relays them to me.
