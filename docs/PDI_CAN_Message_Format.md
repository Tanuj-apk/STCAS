# PDI (Annexure-P) telegrams on CAN: CPU (Hercules) <-> Ethernet TIVA

Markdown copy of `PDI_CAN_Message_Format.xlsx` (same content, one section per sheet).

## CAN Messages

### STCAS - PDI (Annexure-P) telegrams on CAN: CPU (Hercules) <-> Ethernet TIVA

Source of telegram layout: RDSO/SPN/196/2020 Annexure-P Amdt-4; builders in STCAS/Drivers/pdi_messages.c

| S.No | Message | Message Box | CAN ID (base) | ID per CPU | Direction | Type | Notes |
|---|---|---|---|---|---|---|---|
| 1 | PDI telegram CPU TO ETHERNET TIVA (STCAS) | Message Box 26 (CAN1 + CAN2) | 0x240 | 240,241,242,243 - CPU1..CPU4 | CPU -> ETH_TIVA | Event-driven (burst) | Extended 29-bit ID, DLC 8. Whole Annex-P telegram, 6 bytes per frame. |
| 2 | PDI ACK ETHERNET TIVA TO CPU | Message Box 27 (CAN1 + CAN2) | 0x244 | 244 (single ID) | ETH_TIVA -> CPU | Once per complete telegram | Universal ACK format. No ACK in 100 ms -> CPU resends the whole telegram (max 3 retries). |
| 3 | PDI telegram ETHERNET TIVA TO CPU (received from neighbour) | - | 0x248 (proposed) | - | ETH_TIVA -> CPU | Event-driven (burst) | RESERVED, not implemented yet. Same framing as row 1. |

### Fragment header (every frame, ID 0x240..0x243)

| Byte | Bits | Signal Name | No of Bits | Type | Description | Notes |
|---|---|---|---|---|---|---|
| 0 | 3:0 | PKT_TYPE | 4 | uint8 | Packet type | 0x1 for every PDI telegram (message type is in telegram bytes 01..02) |
| 0 | 7:4 | SEQ_TOTAL (LSB) | 6 | uint8 | Total Sequence/Frames | ceil(telegram length / 6) |
| 1 | 1:0 | SEQ_TOTAL (MSB) |  | uint8 |  | Dynamic, 1..63 |
| 1 | 7:2 | SEQ_INDEX | 6 | uint8 | Index/Frame No | 0...(N-1) |
| 2-7 | 7:0 | PAYLOAD_FRAGMENT | 48 | bytes | Sequential telegram data | 6 bytes / frame; last frame padded with 0x00 |

### FRAME - 0

| Byte | Bits | Signal Name | PDI byte | Type | Description | Notes |
|---|---|---|---|---|---|---|
| 2 | 7:0 | SPECIFIC_PROTOCOL | 00 | uint8 | Specific protocol | 0xF0 |
| 3 | 7:0 | MSG_TYPE (LSB) | 01 | uint8 | Message type | e.g. 0x03 for 0x0103 |
| 4 | 7:0 | MSG_TYPE (MSB) | 02 | uint8 | Message type | 0x01 |
| 5 | 7:0 | SENDER_ID[0] | 03 | char | Sender identifier | 'I' |
| 6 | 7:0 | SENDER_ID[1] | 04 | char | Sender identifier | 'N' |
| 7 | 7:0 | SENDER_ID[2] | 05 | char | Sender identifier | Frame n carries PDI bytes 6n..6n+5 (sheet 'PDI Frame Map') |

### PKT_TYPE values and sizes

| PKT_TYPE | PDI message type | Message | Annex-P clause | Telegram length (bytes) | CAN frames (SEQ_TOTAL) | Byte 0 of every frame | Length |
|---|---|---|---|---|---|---|---|
| 0x1 | 0x0101 | Command PDI-Version check | 3.8 | 48 | 8 | 0x81 | Fixed |
| 0x1 | 0x0102 | Message PDI-Version check | 3.9 | 53 | 9 | 0x91 | Fixed |
| 0x1 | 0x0103 | Heart Beat | 3.10 | 54 | 9 | 0x91 | Fixed |
| 0x1 | 0x0104 | Train Handover Request | 3.11 | 80 | 14 | 0xE1 | Fixed |
| 0x1 | 0x0105 | Train RRI Information | 3.12 | 81 (21-byte data) .. 378 max | 14 .. 63 | 0xE1 with 21-byte data (high nibble = SEQ_TOTAL[3:0]) | Variable |
| 0x1 | 0x0106 | Train Taken Over | 3.13 | 59 | 10 | 0xA1 | Fixed |
| 0x1 | 0x0107 | Train Hand Over Cancellation | 3.14 | 59 | 10 | 0xA1 | Fixed |
| 0x1 | 0x0108 | Train Length Information | 3.15 | 64 | 11 | 0xB1 | Fixed |
| 0x1 | 0x0109 | Train Length Acknowledgement | 3.16 | 60 | 10 | 0xA1 | Fixed |
| 0x1 | 0x010A | TSL Request | 3.17 | 61 | 11 | 0xB1 | Fixed |
| 0x1 | 0x010B | TSL Authority | 3.18 | 60 | 10 | 0xA1 | Fixed |
| 0x1 | 0x010C | Field Elements Status Request | 3.19 | 54 | 9 | 0x91 | Fixed |
| 0x1 | 0x010D | Field Elements Status | 3.20 | 77 (21-byte data) .. 184 max | 13 .. 31 | 0xD1 with 21-byte data (high nibble = SEQ_TOTAL[3:0]) | Variable |
| 0x1 | 0x010E | Train Hand Over Cancellation Ack | 3.21 | 59 | 10 | 0xA1 | Fixed |

### PDI ACK  (ETH TIVA -> CPU, ID 0x244)

| Byte | Bits | Signal Name | No of Bits | Type | Description | Notes |
|---|---|---|---|---|---|---|
| 0 | 7:0 | ACK_CAN_ID (MSB) | 8 | uint8 | CAN ID being acknowledged | 0x02 |
| 1 | 7:0 | ACK_CAN_ID (LSB) | 8 | uint8 | CAN ID being acknowledged | 0x40..0x43 = the sending CPU's 0x240 + offset |
| 2 | 7:0 | ACTION_TYPE | 8 | uint8 | PKT_TYPE of the telegram | 0x1 (PDI) |
| 3 | 7:0 | ACK_STATUS | 8 | uint8 | Result | 0x00 = ACK_OK (next telegram), 0x01 = ACK_REJECTED (dropped), 0x02 = ACK_INVALID (dropped), 0x03 = ACK_BUSY (resent) |
| 4-7 |  | RESERVED | 32 |  |  | 0x00 |

### Timing / retry

| Item | Value | Notes |
|---|---|---|
| Frame spacing | 1 frame per 5 ms task | Same as SMOCIP / NMS / radio senders. Max telegram (63 frames) takes ~315 ms |
| ACK timeout | 100 ms | Measured from the last frame of the telegram |
| Max retries | 3 | Whole telegram resent; then dropped and counted |
| Max telegram on this link | 378 bytes | 63 frames x 6 bytes (6-bit SEQ_TOTAL). Longer telegrams are rejected by pdi_can_send() |
| Duplicates | TIVA must drop | A resend is byte-identical; TIVA should not forward it twice |

## PDI Frame Map

### Frame-by-frame map: CAN byte -> PDI telegram byte (each cell: PDI byte no., field)

Byte 0/1 columns show the exact header values. Last frame is zero-padded.

### 0x0101  Command PDI-Version check   (Annex-P 3.8) - 48 bytes, 8 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0x81 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0x81 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0x81 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0x81 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0x81 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0x81 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0x81 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0x81 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: PDI version of primary | 46: Primary random number Rp (LSB) | 47: Primary random number Rp (MSB) |

### 0x0102  Message PDI-Version check   (Annex-P 3.9) - 53 bytes, 9 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0x91 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0x91 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0x91 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0x91 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0x91 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0x91 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0x91 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0x91 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Result PDI version check | 46: PDI version of secondary | 47: Secondary random number Rs (LSB) |
| 8 | 0x91 | 0x20 | 48: Secondary random number Rs (MSB) | 49: MAC-CODE (byte 1/4) | 50: MAC-CODE (byte 2/4) | 51: MAC-CODE (byte 3/4) | 52: MAC-CODE (byte 4/4) | padding 0x00 |

### 0x0103  Heart Beat   (Annex-P 3.10) - 54 bytes, 9 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0x91 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0x91 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0x91 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0x91 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0x91 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0x91 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0x91 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0x91 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0x91 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: MAC-CODE (byte 1/4) | 51: MAC-CODE (byte 2/4) | 52: MAC-CODE (byte 3/4) | 53: MAC-CODE (byte 4/4) |

### 0x0104  Train Handover Request   (Annex-P 3.11) - 80 bytes, 14 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xE1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xE1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xE1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xE1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xE1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xE1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xE1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xE1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xE1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: MA from border tag (sections) | 53: DIST_TO_Border tag (LSB) |
| 9 | 0xE1 | 0x24 | 54: DIST_TO_Border tag (MSB) | 55: Loco to station regular packet (byte 1/21) | 56: Loco to station regular packet (byte 2/21) | 57: Loco to station regular packet (byte 3/21) | 58: Loco to station regular packet (byte 4/21) | 59: Loco to station regular packet (byte 5/21) |
| 10 | 0xE1 | 0x28 | 60: Loco to station regular packet (byte 6/21) | 61: Loco to station regular packet (byte 7/21) | 62: Loco to station regular packet (byte 8/21) | 63: Loco to station regular packet (byte 9/21) | 64: Loco to station regular packet (byte 10/21) | 65: Loco to station regular packet (byte 11/21) |
| 11 | 0xE1 | 0x2C | 66: Loco to station regular packet (byte 12/21) | 67: Loco to station regular packet (byte 13/21) | 68: Loco to station regular packet (byte 14/21) | 69: Loco to station regular packet (byte 15/21) | 70: Loco to station regular packet (byte 16/21) | 71: Loco to station regular packet (byte 17/21) |
| 12 | 0xE1 | 0x30 | 72: Loco to station regular packet (byte 18/21) | 73: Loco to station regular packet (byte 19/21) | 74: Loco to station regular packet (byte 20/21) | 75: Loco to station regular packet (byte 21/21) | 76: MAC-CODE (byte 1/4) | 77: MAC-CODE (byte 2/4) |
| 13 | 0xE1 | 0x34 | 78: MAC-CODE (byte 3/4) | 79: MAC-CODE (byte 4/4) | padding 0x00 | padding 0x00 | padding 0x00 | padding 0x00 |

### 0x0105  Train RRI Information   (Annex-P 3.12) - 81 bytes, 14 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xE1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xE1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xE1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xE1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xE1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xE1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xE1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xE1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xE1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: REF_PROFILE_ID | 53: Onboard KAVACH ID (LSB) |
| 9 | 0xE1 | 0x24 | 54: Onboard KAVACH ID (MID) | 55: Onboard KAVACH ID (MSB) | 56: MA + track profile packets (byte 1/21) | 57: MA + track profile packets (byte 2/21) | 58: MA + track profile packets (byte 3/21) | 59: MA + track profile packets (byte 4/21) |
| 10 | 0xE1 | 0x28 | 60: MA + track profile packets (byte 5/21) | 61: MA + track profile packets (byte 6/21) | 62: MA + track profile packets (byte 7/21) | 63: MA + track profile packets (byte 8/21) | 64: MA + track profile packets (byte 9/21) | 65: MA + track profile packets (byte 10/21) |
| 11 | 0xE1 | 0x2C | 66: MA + track profile packets (byte 11/21) | 67: MA + track profile packets (byte 12/21) | 68: MA + track profile packets (byte 13/21) | 69: MA + track profile packets (byte 14/21) | 70: MA + track profile packets (byte 15/21) | 71: MA + track profile packets (byte 16/21) |
| 12 | 0xE1 | 0x30 | 72: MA + track profile packets (byte 17/21) | 73: MA + track profile packets (byte 18/21) | 74: MA + track profile packets (byte 19/21) | 75: MA + track profile packets (byte 20/21) | 76: MA + track profile packets (byte 21/21) | 77: MAC-CODE (byte 1/4) |
| 13 | 0xE1 | 0x34 | 78: MAC-CODE (byte 2/4) | 79: MAC-CODE (byte 3/4) | 80: MAC-CODE (byte 4/4) | padding 0x00 | padding 0x00 | padding 0x00 |

Variable data shown with 21 bytes. With more data the MAC moves later and SEQ_TOTAL grows (max 378 bytes = 63 frames); Byte 0 high nibble follows SEQ_TOTAL.

### 0x0106  Train Taken Over   (Annex-P 3.13) - 59 bytes, 10 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xA1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xA1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xA1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xA1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xA1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xA1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xA1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xA1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xA1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xA1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: MAC-CODE (byte 1/4) | 56: MAC-CODE (byte 2/4) | 57: MAC-CODE (byte 3/4) | 58: MAC-CODE (byte 4/4) | padding 0x00 |

### 0x0107  Train Hand Over Cancellation   (Annex-P 3.14) - 59 bytes, 10 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xA1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xA1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xA1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xA1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xA1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xA1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xA1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xA1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xA1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xA1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: MAC-CODE (byte 1/4) | 56: MAC-CODE (byte 2/4) | 57: MAC-CODE (byte 3/4) | 58: MAC-CODE (byte 4/4) | padding 0x00 |

### 0x0108  Train Length Information   (Annex-P 3.15) - 64 bytes, 11 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xB1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xB1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xB1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xB1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xB1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xB1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xB1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xB1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xB1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xB1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: Train length info status | 56: Train length measurement frame (LSB) | 57: Train length measurement frame (MID) | 58: Train length measurement frame (MSB) | 59: Train length measurement frame offset |
| 10 | 0xB1 | 0x28 | 60: MAC-CODE (byte 1/4) | 61: MAC-CODE (byte 2/4) | 62: MAC-CODE (byte 3/4) | 63: MAC-CODE (byte 4/4) | padding 0x00 | padding 0x00 |

### 0x0109  Train Length Acknowledgement   (Annex-P 3.16) - 60 bytes, 10 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xA1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xA1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xA1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xA1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xA1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xA1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xA1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xA1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xA1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xA1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: Train length information | 56: MAC-CODE (byte 1/4) | 57: MAC-CODE (byte 2/4) | 58: MAC-CODE (byte 3/4) | 59: MAC-CODE (byte 4/4) |

### 0x010A  TSL Request   (Annex-P 3.17) - 61 bytes, 11 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xB1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xB1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xB1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xB1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xB1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xB1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xB1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xB1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xB1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xB1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: TSL route ID (LSB) | 56: TSL route ID (MSB) | 57: MAC-CODE (byte 1/4) | 58: MAC-CODE (byte 2/4) | 59: MAC-CODE (byte 3/4) |
| 10 | 0xB1 | 0x28 | 60: MAC-CODE (byte 4/4) | padding 0x00 | padding 0x00 | padding 0x00 | padding 0x00 | padding 0x00 |

### 0x010B  TSL Authority   (Annex-P 3.18) - 60 bytes, 10 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xA1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xA1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xA1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xA1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xA1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xA1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xA1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xA1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xA1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xA1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: TSL route request reply | 56: MAC-CODE (byte 1/4) | 57: MAC-CODE (byte 2/4) | 58: MAC-CODE (byte 3/4) | 59: MAC-CODE (byte 4/4) |

### 0x010C  Field Elements Status Request   (Annex-P 3.19) - 54 bytes, 9 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0x91 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0x91 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0x91 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0x91 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0x91 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0x91 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0x91 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0x91 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0x91 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: MAC-CODE (byte 1/4) | 51: MAC-CODE (byte 2/4) | 52: MAC-CODE (byte 3/4) | 53: MAC-CODE (byte 4/4) |

### 0x010D  Field Elements Status   (Annex-P 3.20) - 77 bytes, 13 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xD1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xD1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xD1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xD1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xD1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xD1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xD1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xD1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xD1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Total field elements (f) (LSB) | 51: Total field elements (f) (MSB) | 52: All field elements data (byte 1/21) | 53: All field elements data (byte 2/21) |
| 9 | 0xD1 | 0x24 | 54: All field elements data (byte 3/21) | 55: All field elements data (byte 4/21) | 56: All field elements data (byte 5/21) | 57: All field elements data (byte 6/21) | 58: All field elements data (byte 7/21) | 59: All field elements data (byte 8/21) |
| 10 | 0xD1 | 0x28 | 60: All field elements data (byte 9/21) | 61: All field elements data (byte 10/21) | 62: All field elements data (byte 11/21) | 63: All field elements data (byte 12/21) | 64: All field elements data (byte 13/21) | 65: All field elements data (byte 14/21) |
| 11 | 0xD1 | 0x2C | 66: All field elements data (byte 15/21) | 67: All field elements data (byte 16/21) | 68: All field elements data (byte 17/21) | 69: All field elements data (byte 18/21) | 70: All field elements data (byte 19/21) | 71: All field elements data (byte 20/21) |
| 12 | 0xD1 | 0x30 | 72: All field elements data (byte 21/21) | 73: MAC-CODE (byte 1/4) | 74: MAC-CODE (byte 2/4) | 75: MAC-CODE (byte 3/4) | 76: MAC-CODE (byte 4/4) | padding 0x00 |

Variable data shown with 21 bytes. With more data the MAC moves later and SEQ_TOTAL grows (max 184 bytes = 31 frames); Byte 0 high nibble follows SEQ_TOTAL.

### 0x010E  Train Hand Over Cancellation Ack   (Annex-P 3.21) - 59 bytes, 10 frames, PKT_TYPE 0x1

| SEQ_INDEX | Byte 0 | Byte 1 | Byte 2 | Byte 3 | Byte 4 | Byte 5 | Byte 6 | Byte 7 |
|---|---|---|---|---|---|---|---|---|
| 0 | 0xA1 | 0x00 | 00: Specific protocol | 01: Message type (LSB) | 02: Message type (MSB) | 03: Sender identifier (byte 1/20) | 04: Sender identifier (byte 2/20) | 05: Sender identifier (byte 3/20) |
| 1 | 0xA1 | 0x04 | 06: Sender identifier (byte 4/20) | 07: Sender identifier (byte 5/20) | 08: Sender identifier (byte 6/20) | 09: Sender identifier (byte 7/20) | 10: Sender identifier (byte 8/20) | 11: Sender identifier (byte 9/20) |
| 2 | 0xA1 | 0x08 | 12: Sender identifier (byte 10/20) | 13: Sender identifier (byte 11/20) | 14: Sender identifier (byte 12/20) | 15: Sender identifier (byte 13/20) | 16: Sender identifier (byte 14/20) | 17: Sender identifier (byte 15/20) |
| 3 | 0xA1 | 0x0C | 18: Sender identifier (byte 16/20) | 19: Sender identifier (byte 17/20) | 20: Sender identifier (byte 18/20) | 21: Sender identifier (byte 19/20) | 22: Sender identifier (byte 20/20) | 23: Receiver identifier (byte 1/20) |
| 4 | 0xA1 | 0x10 | 24: Receiver identifier (byte 2/20) | 25: Receiver identifier (byte 3/20) | 26: Receiver identifier (byte 4/20) | 27: Receiver identifier (byte 5/20) | 28: Receiver identifier (byte 6/20) | 29: Receiver identifier (byte 7/20) |
| 5 | 0xA1 | 0x14 | 30: Receiver identifier (byte 8/20) | 31: Receiver identifier (byte 9/20) | 32: Receiver identifier (byte 10/20) | 33: Receiver identifier (byte 11/20) | 34: Receiver identifier (byte 12/20) | 35: Receiver identifier (byte 13/20) |
| 6 | 0xA1 | 0x18 | 36: Receiver identifier (byte 14/20) | 37: Receiver identifier (byte 15/20) | 38: Receiver identifier (byte 16/20) | 39: Receiver identifier (byte 17/20) | 40: Receiver identifier (byte 18/20) | 41: Receiver identifier (byte 19/20) |
| 7 | 0xA1 | 0x1C | 42: Receiver identifier (byte 20/20) | 43: Message length (LSB) | 44: Message length (MSB) | 45: Frame number (LSB) | 46: Frame number (MID) | 47: Frame number (MSB) |
| 8 | 0xA1 | 0x20 | 48: Message sequence number (LSB) | 49: Message sequence number (MSB) | 50: Border RFID tag (LSB) | 51: Border RFID tag (MSB) | 52: Onboard KAVACH ID (LSB) | 53: Onboard KAVACH ID (MID) |
| 9 | 0xA1 | 0x24 | 54: Onboard KAVACH ID (MSB) | 55: MAC-CODE (byte 1/4) | 56: MAC-CODE (byte 2/4) | 57: MAC-CODE (byte 3/4) | 58: MAC-CODE (byte 4/4) | padding 0x00 |

## Field Reference

Telegram fields per message (as built by pdi_messages.c)

### 0x0101  Command PDI-Version check  (Annex-P 3.8)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45 | 1 | PDI version of primary | 7 | SOURCE_STN_ILC_IBS_VERSION |  |
| 46..47 | 2 | Primary random number Rp | 7 | LSB first; zeros on closed transmission system |  |

### 0x0102  Message PDI-Version check  (Annex-P 3.9)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45 | 1 | Result PDI version check | 7 | 0x01 = not OK, 0x02 = OK |  |
| 46 | 1 | PDI version of secondary | 7 |  |  |
| 47..48 | 2 | Secondary random number Rs | 7-8 | LSB first |  |
| 49..52 | 4 | MAC-CODE | 8 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0103  Heart Beat  (Annex-P 3.10)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..53 | 4 | MAC-CODE | 8 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0104  Train Handover Request  (Annex-P 3.11)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52 | 1 | MA from border tag (sections) | 8 | 0x01 = 1 section ... |  |
| 53..54 | 2 | DIST_TO_Border tag | 8-9 | LSB first |  |
| 55..75 | 21 | Loco to station regular packet | 9-12 | Annexure-C 5.3 without MAC_CODE and PKT_CRC |  |
| 76..79 | 4 | MAC-CODE | 12-13 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0105  Train RRI Information  (Annex-P 3.12)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52 | 1 | REF_PROFILE_ID | 8 | Changes on every MA update |  |
| 53..55 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 56..76 | 21 | MA + track profile packets | 9-12 | VARIABLE: payloadLen bytes (0..318 on this CAN link). Shown with 21 as an example |  |
| 77..80 | 4 | MAC-CODE | 12-13 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0106  Train Taken Over  (Annex-P 3.13)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55..58 | 4 | MAC-CODE | 9 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0107  Train Hand Over Cancellation  (Annex-P 3.14)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55..58 | 4 | MAC-CODE | 9 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0108  Train Length Information  (Annex-P 3.15)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55 | 1 | Train length info status | 9 | 0x00 none, 0x01 start frame, 0x02 end frame |  |
| 56..58 | 3 | Train length measurement frame | 9 | LSB first |  |
| 59 | 1 | Train length measurement frame offset | 9 | 0..200, 10 ms resolution |  |
| 60..63 | 4 | MAC-CODE | 10 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x0109  Train Length Acknowledgement  (Annex-P 3.16)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55 | 1 | Train length information | 9 | 0x00 none, 0x01 start frame, 0x02 end frame |  |
| 56..59 | 4 | MAC-CODE | 9 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x010A  TSL Request  (Annex-P 3.17)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55..56 | 2 | TSL route ID | 9 | Annex-P says 2 bytes at byte 55 (ambiguous); builder sends 2 |  |
| 57..60 | 4 | MAC-CODE | 9-10 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x010B  TSL Authority  (Annex-P 3.18)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55 | 1 | TSL route request reply | 9 | 0x00 not authorised, 0x01 authorised |  |
| 56..59 | 4 | MAC-CODE | 9 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x010C  Field Elements Status Request  (Annex-P 3.19)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..53 | 4 | MAC-CODE | 8 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x010D  Field Elements Status  (Annex-P 3.20)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Total field elements (f) | 8 | LSB first |  |
| 52..72 | 21 | All field elements data | 8-12 | VARIABLE: fieldElementsLen bytes (ceil(f/8), 0..128). Shown with 21 as an example |  |
| 73..76 | 4 | MAC-CODE | 12 | AES-128 MAC (placeholder until key handling is added) |  |

### 0x010E  Train Hand Over Cancellation Ack  (Annex-P 3.21)

| PDI byte | Size | Field | CAN frame | Notes |   |
|---|---|---|---|---|---|
| 00 | 1 | Specific protocol | 0 | 0xF0 = S-KAVACH to S-KAVACH | header |
| 01..02 | 2 | Message type | 0 | 0x0101..0x010E, LSB first | header |
| 03..22 | 20 | Sender identifier | 0-3 | ISO 8859-1, e.g. IN486__STCAS37##0005 | header |
| 23..42 | 20 | Receiver identifier | 3-7 | ISO 8859-1; TIVA routes the telegram by this ID | header |
| 43..44 | 2 | Message length | 7 | Total telegram length in bytes, LSB first (filled by CPU) | header |
| 45..47 | 3 | Frame number | 7 | (hh*3600 + mm*60 + ss) + 1, LSB first |  |
| 48..49 | 2 | Message sequence number | 8 | +1 for every telegram to this receiver, LSB first |  |
| 50..51 | 2 | Border RFID tag | 8 | LSB first |  |
| 52..54 | 3 | Onboard KAVACH ID | 8-9 | LSB first |  |
| 55..58 | 4 | MAC-CODE | 9 | AES-128 MAC (placeholder until key handling is added) |  |

## Example HeartBeat

### Worked example: Heart Beat 0x0103 from CPU1 (CAN ID 0x240)

Sender IN486__STCAS37##0005, receiver IN497__STCAS18##0008, frame no. 0x010203, seq 0x0102, MAC '1234' (TIVA test data)

| SEQ_INDEX | B0 | B1 | B2 | B3 | B4 | B5 | B6 | B7 | Starts with |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 91 | 00 | F0 | 03 | 01 | 49 | 4E | 34 | Specific protocol ... |
| 1 | 91 | 04 | 38 | 36 | 5F | 5F | 53 | 54 | Sender identifier ... |
| 2 | 91 | 08 | 43 | 41 | 53 | 33 | 37 | 23 | Sender identifier ... |
| 3 | 91 | 0C | 23 | 30 | 30 | 30 | 35 | 49 | Sender identifier ... |
| 4 | 91 | 10 | 4E | 34 | 39 | 37 | 5F | 5F | Receiver identifier ... |
| 5 | 91 | 14 | 53 | 54 | 43 | 41 | 53 | 31 | Receiver identifier ... |
| 6 | 91 | 18 | 38 | 23 | 23 | 30 | 30 | 30 | Receiver identifier ... |
| 7 | 91 | 1C | 38 | 36 | 00 | 03 | 02 | 01 | Receiver identifier ... |
| 8 | 91 | 20 | 02 | 01 | 31 | 32 | 33 | 34 | Message sequence number (last) |

### ACK expected from Ethernet TIVA on 0x244:

| B0 | B1 | B2 | B3 | B4 | B5 | B6 | B7 |
|---|---|---|---|---|---|---|---|
| 02 | 40 | 01 | 00 | 00 | 00 | 00 | 00 |

## Open Points

### Open points (need a decision; not changed in code)

| 1 | Byte order: Annex-P 3.6 says Little-Endian, but every Annex-P sample (message type 0x01,0x03; length 0x00,0x36; frame number 0x00,0xA8,0xB8; border tag 0x02,0xC7) is MSB first. pdi_messages.c uses LSB first. Both stations must agree - confirm with RDSO / the other vendor. |
|---|---|
| 2 | Message length: the TIVA test templates set 0x0200. The CPU now writes the real telegram length (e.g. 54 for Heart Beat), matching the Annex-P samples. |
| 3 | Frame format = radio ARP format (2-byte header, 6 bytes per frame, 6-bit SEQ_TOTAL), so one telegram is at most 63 frames = 378 bytes. Train RRI (0x0105) and Field Elements Status (0x010D) send payloadLen / fieldElementsLen bytes: RRI data up to 318 bytes fits, Field Elements (max 128) always fits. Annex-P 3.5 allows telegrams up to 1024 bytes (979 after the header); an RRI longer than 378 bytes is rejected (pdi_can_reject_count) and would need a wider SEQ field or splitting. |
| 4 | TSL Request (0x010A): Annex-P lists the TSL route ID as 2 bytes but numbers it as a single byte (55) with MAC at 56..58. The builder sends 2 bytes (telegram 61 bytes). |
| 5 | MAC-CODE: AES-128 MAC is not computed yet (test value '1234'). Session keys use Rp/Rs from the version check. |
| 6 | RaSTA safety/retransmission layer (Annex-P 2.5.2) is not part of this CAN link; decide whether it runs on the CPU or the TIVA. |
| 7 | Ethernet TIVA is not yet in the CPU's startup / heartbeat device table. |
| 8 | Telegrams received by the TIVA from neighbours need a TIVA -> CPU path (0x248 proposed). |

