#ifndef PDI_CAN_H_
#define PDI_CAN_H_

#include <stdint.h>
#include <stdbool.h>
#include "pdi_messages.h"

/* ============================================================
 *  PDI (Annexure-P) telegrams: CPU -> Ethernet TIVA over CAN
 *  Format: docs/PDI_CAN_Message_Format.xlsx
 *
 *  The whole telegram (bytes 00..N, as built by BuildPdiMessage())
 *  is sent in 6-byte fragments, same header as radio ARP / NMS:
 *    Byte 0 : SEQ_TOTAL[3:0] << 4 | PKT_TYPE[3:0]
 *    Byte 1 : SEQ_INDEX[5:0] << 2 | SEQ_TOTAL[5:4]
 *    Byte 2-7 : telegram bytes (last frame padded with 0x00)
 *  PKT_TYPE = PDI_CAN_PKT_TYPE (0x1) for every PDI telegram; the TIVA
 *  reads the message type from telegram bytes 1..2.
 *  6-bit SEQ_TOTAL -> max 63 frames = 378 bytes per telegram.
 *
 *  The TIVA ACKs each complete telegram on PDI_CAN_ACK_CAN_ID
 *  (universal ACK: bytes 0-1 = acked CAN ID, byte 2 = PKT_TYPE,
 *  byte 3 = status). No ACK -> whole telegram is resent.
 * ============================================================ */

#define PDI_CAN_TX_CAN_ID          0x0240U   /* + CPU offset: 0x240..0x243, MB26 */
#define PDI_CAN_ACK_CAN_ID         0x0244U   /* Ethernet TIVA -> CPU, MB27 */

/* Reverse direction: telegrams received by the TIVA from the neighbour
 * station come on the same ID as the TIVA's ACKs, same framing as above.
 * Told apart by byte 0: ACK = 0x02 (acked ID MSB, low nibble 2),
 * PDI fragment = low nibble PDI_CAN_PKT_TYPE (1).
 * The CPU ACKs each complete telegram with the universal ACK
 * (0x160 + CPU offset, MB9): bytes 0-1 = 0x0244, byte 2 = PDI_CAN_PKT_TYPE,
 * byte 3 = ACK_STATUS. */
#define PDI_CAN_RX_CAN_ID          PDI_CAN_ACK_CAN_ID   /* 0x244, MB27 */
#define PDI_CAN_RX_FRAME_GAP_MS    100U      /* max gap between two fragments */

/* Peripheral_ACK byte 3 (ACK_STATUS), CAN Message Matrix */
#define PDI_ACK_STATUS_OK          0x00U     /* telegram accepted -> next one */
#define PDI_ACK_STATUS_REJECTED    0x01U     /* refused -> dropped, not resent */
#define PDI_ACK_STATUS_INVALID     0x02U     /* bad telegram -> dropped, not resent */
#define PDI_ACK_STATUS_BUSY        0x03U     /* TIVA busy -> resent after the ACK timeout */

#define PDI_CAN_PKT_TYPE           0x01U     /* byte 0 [3:0] of every frame, ACK ACTION_TYPE */

#define PDI_CAN_HEADER_BYTES       2U
#define PDI_CAN_PAYLOAD_BYTES      6U
#define PDI_CAN_MAX_FRAGMENTS      63U       /* 6-bit SEQ_TOTAL */
#define PDI_CAN_MAX_TELEGRAM_LEN   (PDI_CAN_MAX_FRAGMENTS * PDI_CAN_PAYLOAD_BYTES)   /* 378 */

#define PDI_CAN_ACK_TIMEOUT_MS     100U
#define PDI_CAN_FRAME_TIMEOUT_MS   50U       /* one fragment not accepted by MB26 for this long -> retry */
#define PDI_CAN_ACK_MAX_RETRIES    3U
#define PDI_CAN_QUEUE_SIZE         8U

typedef struct
{
    uint8_t  pkt_type;
    uint16_t len;
    uint8_t  data[PDI_CAN_MAX_TELEGRAM_LEN];

    uint8_t  seq_total;
    uint8_t  seq_index;
    uint8_t  retry_count;
    uint8_t  waiting_ack;          /* all fragments sent, ACK timer running */
    uint8_t  tx_active;            /* head of queue, frame timer running */
    uint32_t start_time;           /* system_ms of the last progress (fragment sent / start) */
} pdi_can_transaction_t;

/* Build msg->msgType with BuildPdiMessage() and queue it. Bytes 43..44
 * (message length) are set to the real telegram length. */
bool pdi_can_send(const PDI_Message_t *msg);

/* Queue an already built telegram (bytes 00..N). */
bool pdi_can_send_raw(const uint8_t *telegram, uint16_t len);

void pdi_can_tx_process(void);     /* 5 ms task: one fragment per call */
void pdi_can_ack_process(void);    /* 5 ms task: ACK timeout / retry */
void pdi_can_ack_rx_handle(uint32_t can_id, const uint8_t *data);

/* RX: one PDI fragment from 0x244 (main loop, via can_if_process_rx) */
void pdi_can_rx_handle(uint32_t can_id, const uint8_t *data);

/* Last telegram received and accepted (parsed into pdi_rx_message).
 * pdi_rx_new is set to 1 on each new telegram; the application clears it. */
extern PDI_Message_t     pdi_rx_message;
extern volatile uint8_t  pdi_rx_new;
extern uint8_t           pdi_rx_telegram[PDI_CAN_MAX_TELEGRAM_LEN];   /* raw bytes 00..N */
extern uint16_t          pdi_rx_len;
extern volatile uint16_t pdi_rx_last_type;

/* Diagnostics */
extern volatile uint32_t pdi_can_queued_count;
extern volatile uint32_t pdi_can_ack_ok_count;
extern volatile uint32_t pdi_can_ack_invalid_count; /* REJECTED / INVALID: dropped */
extern volatile uint32_t pdi_can_ack_busy_count;    /* BUSY: resent */

/* pdi_dbg_frames[n] = the 8 bytes of frame n as sent on the bus:
 * [0] SEQ_TOTAL[3:0]<<4 | PKT_TYPE, [1] SEQ_INDEX<<2 | SEQ_TOTAL[5:4],
 * [2..7] telegram bytes.
 * pdi_dbg_frame_count = frames sent so far of the current/last telegram. */
extern uint8_t  pdi_dbg_frames[PDI_CAN_MAX_FRAGMENTS][8];
extern uint16_t pdi_dbg_frame_count;
extern volatile uint32_t pdi_can_retry_count;
extern volatile uint32_t pdi_can_fail_count;       /* dropped after all retries */
extern volatile uint32_t pdi_can_reject_count;     /* queue full / bad telegram */
extern volatile uint32_t pdi_can_frame_timeout_count; /* fragment stuck (bus-off / bus busy) */

extern volatile uint32_t pdi_rx_ok_count;          /* telegrams accepted (ACK OK) */
extern volatile uint32_t pdi_rx_duplicate_count;   /* resend of the last one (ACK OK, not reprocessed) */
extern volatile uint32_t pdi_rx_invalid_count;     /* bad header/length/parse (ACK INVALID) */
extern volatile uint32_t pdi_rx_frag_error_count;  /* lost / out-of-order / late fragment */

/* RX debugger view (0x244):
 * pdi_dbg_rx_frames[n]   = 8 bytes of frame n of the telegram being/last received
 * pdi_dbg_rx_frame_count = highest frame index received + 1
 * pdi_dbg_rx_last        = last PDI fragment received (even if rejected)
 * pdi_dbg_ack_last       = last ACK received from the TIVA (byte0 low nibble != 1) */
extern uint8_t  pdi_dbg_rx_frames[PDI_CAN_MAX_FRAGMENTS][8];
extern uint16_t pdi_dbg_rx_frame_count;
extern uint8_t  pdi_dbg_rx_last[8];
extern uint8_t  pdi_dbg_ack_last[8];
extern volatile uint32_t pdi_dbg_rx_raw_count;
extern volatile uint32_t pdi_dbg_ack_raw_count;

#endif /* PDI_CAN_H_ */
