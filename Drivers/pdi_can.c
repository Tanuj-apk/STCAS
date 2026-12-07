#include "pdi_can.h"
#include "pdi_app.h"
#include "can.h"
#include "can_if.h"
#include "gps.h"
#include <string.h>

/* Telegram templates filled by the application before pdi_can_send() */
PDI_Message_t PDI_Message;

volatile uint32_t pdi_can_queued_count      = 0U;
volatile uint32_t pdi_can_ack_ok_count      = 0U;
volatile uint32_t pdi_can_ack_invalid_count = 0U;
volatile uint32_t pdi_can_ack_busy_count    = 0U;

/* Every CAN frame of the telegram being sent / last sent (debugger view) */
uint8_t  pdi_dbg_frames[PDI_CAN_MAX_FRAGMENTS][8];
uint16_t pdi_dbg_frame_count = 0U;
volatile uint32_t pdi_can_retry_count       = 0U;
volatile uint32_t pdi_can_fail_count        = 0U;
volatile uint32_t pdi_can_reject_count      = 0U;
volatile uint32_t pdi_can_frame_timeout_count = 0U;

/* ---------------- RX (TIVA -> CPU, 0x244) ---------------- */
PDI_Message_t     pdi_rx_message;
volatile uint8_t  pdi_rx_new       = 0U;
uint8_t           pdi_rx_telegram[PDI_CAN_MAX_TELEGRAM_LEN];
uint16_t          pdi_rx_len       = 0U;
volatile uint16_t pdi_rx_last_type = 0U;

/* Every CAN frame received on 0x244 (debugger view) */
uint8_t  pdi_dbg_rx_frames[PDI_CAN_MAX_FRAGMENTS][8];
uint16_t pdi_dbg_rx_frame_count = 0U;
uint8_t  pdi_dbg_rx_last[8];
uint8_t  pdi_dbg_ack_last[8];
volatile uint32_t pdi_dbg_rx_raw_count  = 0U;
volatile uint32_t pdi_dbg_ack_raw_count = 0U;

volatile uint32_t pdi_rx_ok_count         = 0U;
volatile uint32_t pdi_rx_duplicate_count  = 0U;
volatile uint32_t pdi_rx_invalid_count    = 0U;
volatile uint32_t pdi_rx_frag_error_count = 0U;

typedef struct
{
    uint8_t  active;
    uint8_t  seq_total;
    uint64_t received_mask;
    uint32_t last_frame_ms;
    uint8_t  data[PDI_CAN_MAX_TELEGRAM_LEN];
} pdi_can_rx_t;

static pdi_can_rx_t pdi_can_rx;

static pdi_can_transaction_t pdi_can_queue[PDI_CAN_QUEUE_SIZE];

static uint8_t pdi_can_queue_head  = 0U;
static uint8_t pdi_can_queue_tail  = 0U;
static uint8_t pdi_can_queue_count = 0U;

/* Byte offsets in the Annex-P telegram */
#define PDI_TG_PROTOCOL       0U
#define PDI_TG_MSG_TYPE       1U
#define PDI_TG_LENGTH         43U

static pdi_can_transaction_t *pdi_can_current(void)
{
    if (pdi_can_queue_count == 0U)
    {
        return NULL;
    }

    return &pdi_can_queue[pdi_can_queue_head];
}

static void pdi_can_pop(void)
{
    if (pdi_can_queue_count == 0U)
    {
        return;
    }

    pdi_can_queue_head++;

    if (pdi_can_queue_head >= PDI_CAN_QUEUE_SIZE)
    {
        pdi_can_queue_head = 0U;
    }

    pdi_can_queue_count--;
}

bool pdi_can_send_raw(const uint8_t *telegram, uint16_t len)
{
    pdi_can_transaction_t *transaction;

    if ((telegram == NULL) ||
        (len < PDI_HEADER_LEN) ||
        (len > PDI_CAN_MAX_TELEGRAM_LEN) ||
        (pdi_can_queue_count >= PDI_CAN_QUEUE_SIZE))
    {
        pdi_can_reject_count++;
        return false;
    }

    transaction = &pdi_can_queue[pdi_can_queue_tail];

    /* Same PKT_TYPE for every PDI telegram; the message type is inside the telegram (bytes 1..2) */
    transaction->pkt_type    = PDI_CAN_PKT_TYPE;
    transaction->len         = len;
    memcpy(transaction->data, telegram, len);

    transaction->seq_total   = (uint8_t)(((uint32_t)len + PDI_CAN_PAYLOAD_BYTES - 1U) / PDI_CAN_PAYLOAD_BYTES);
    transaction->seq_index   = 0U;
    transaction->retry_count = 0U;
    transaction->waiting_ack = 0U;
    transaction->tx_active   = 0U;
    transaction->start_time  = 0U;

    pdi_can_queue_tail++;

    if (pdi_can_queue_tail >= PDI_CAN_QUEUE_SIZE)
    {
        pdi_can_queue_tail = 0U;
    }

    pdi_can_queue_count++;
    pdi_can_queued_count++;

    return true;
}

bool pdi_can_send(const PDI_Message_t *msg)
{
    static uint8_t telegram[PDI_MAX_TELEGRAM_LEN];
    uint32_t len;

    if (msg == NULL)
    {
        pdi_can_reject_count++;
        return false;
    }

    len = BuildPdiMessage(telegram, msg);

    if ((len < PDI_HEADER_LEN) || (len > PDI_CAN_MAX_TELEGRAM_LEN))
    {
        pdi_can_reject_count++;
        return false;
    }

    /* Message length = whole telegram, same byte order as the builder */
    telegram[PDI_TG_LENGTH]      = (uint8_t)(len & 0xFFU);
    telegram[PDI_TG_LENGTH + 1U] = (uint8_t)((len >> 8) & 0xFFU);

    return pdi_can_send_raw(telegram, (uint16_t)len);
}

/* Failed attempt (no ACK or a fragment stuck): resend from frame 0,
 * or drop the telegram after PDI_CAN_ACK_MAX_RETRIES. */
static void pdi_can_retry_or_drop(pdi_can_transaction_t *transaction)
{
    if (transaction->retry_count < PDI_CAN_ACK_MAX_RETRIES)
    {
        transaction->retry_count++;
        transaction->seq_index   = 0U;
        transaction->waiting_ack = 0U;
        transaction->start_time  = system_ms;
        pdi_can_retry_count++;
    }
    else
    {
        pdi_can_fail_count++;
        pdi_can_pop();
    }
}

/* Returns 1 when the fragment was handed to MB26 */
static uint8_t pdi_can_send_next_fragment(pdi_can_transaction_t *transaction)
{
    uint8_t tx_buf[8];
    uint16_t offset;
    uint8_t i;

    tx_buf[0] = (uint8_t)(((transaction->seq_total & 0x0FU) << 4) |
                          (transaction->pkt_type & 0x0FU));
    tx_buf[1] = (uint8_t)(((transaction->seq_index & 0x3FU) << 2) |
                          ((transaction->seq_total >> 4) & 0x03U));

    offset = (uint16_t)transaction->seq_index * PDI_CAN_PAYLOAD_BYTES;

    for (i = 0U; i < PDI_CAN_PAYLOAD_BYTES; i++)
    {
        tx_buf[PDI_CAN_HEADER_BYTES + i] = ((offset + i) < transaction->len) ? transaction->data[offset + i] : 0U;
    }

    /* Mailbox still busy with the previous fragment: try again next call */
    if (can_transmit_redundant(canMESSAGE_BOX26, tx_buf) == 0U)
    {
        return 0U;
    }

    /* Debug copy of the exact 8 bytes sent (header + data) */
    memcpy(pdi_dbg_frames[transaction->seq_index], tx_buf, 8U);
    pdi_dbg_frame_count = (uint16_t)transaction->seq_index + 1U;

    transaction->seq_index++;
    transaction->start_time = system_ms;

    /* Whole telegram sent: wait for the TIVA's ACK */
    if (transaction->seq_index >= transaction->seq_total)
    {
        transaction->waiting_ack = 1U;
    }

    return 1U;
}

void pdi_can_tx_process(void)
{
    pdi_can_transaction_t *transaction = pdi_can_current();

    if ((transaction == NULL) || (transaction->waiting_ack != 0U))
    {
        return;
    }

    /* Telegram just reached the head of the queue: start its frame timer */
    if (transaction->tx_active == 0U)
    {
        transaction->tx_active  = 1U;
        transaction->start_time = system_ms;
    }

    if (pdi_can_send_next_fragment(transaction) != 0U)
    {
        return;
    }

    /* MB26 busy on both buses for too long (bus-off, no node ACKing,
     * bus overloaded): don't block the queue forever */
    if ((uint32_t)(system_ms - transaction->start_time) >= PDI_CAN_FRAME_TIMEOUT_MS)
    {
        pdi_can_frame_timeout_count++;
        pdi_can_retry_or_drop(transaction);
    }
}

void pdi_can_ack_process(void)
{
    pdi_can_transaction_t *transaction = pdi_can_current();

    if ((transaction == NULL) || (transaction->waiting_ack == 0U))
    {
        return;
    }

    if ((uint32_t)(system_ms - transaction->start_time) < PDI_CAN_ACK_TIMEOUT_MS)
    {
        return;
    }

    /* No ACK: resend the complete telegram */
    pdi_can_retry_or_drop(transaction);
}

/* ACK: Byte 0-1 = acked CAN ID (MSB first), Byte 2 = PKT_TYPE, Byte 3 = status */
void pdi_can_ack_rx_handle(uint32_t can_id, const uint8_t *data)
{
    pdi_can_transaction_t *transaction = pdi_can_current();
    uint16_t ack_can_id;

    if (can_id == PDI_CAN_ACK_CAN_ID)
    {
        memcpy(pdi_dbg_ack_last, data, 8U);
        pdi_dbg_ack_raw_count++;
    }

    if ((can_id != PDI_CAN_ACK_CAN_ID) || (transaction == NULL))
    {
        return;
    }

    ack_can_id = (uint16_t)(((uint16_t)data[0] << 8) | (uint16_t)data[1]);

    /* Only for this CPU's telegram that is complete and waiting */
    if ((ack_can_id != (uint16_t)can_get_local_tx_id(PDI_CAN_TX_CAN_ID)) ||
        (data[2] != transaction->pkt_type) ||
        (transaction->waiting_ack == 0U))
    {
        return;
    }

    switch (data[3])
    {
    case PDI_ACK_STATUS_OK:
        pdi_can_ack_ok_count++;
        pdi_can_pop();
        break;

    case PDI_ACK_STATUS_REJECTED:
    case PDI_ACK_STATUS_INVALID:
        /* Resending the same bytes would be refused again: drop it */
        pdi_can_ack_invalid_count++;
        pdi_can_pop();
        break;

    case PDI_ACK_STATUS_BUSY:
    default:
        /* TIVA busy (or unknown status): left to the timeout, telegram is resent */
        pdi_can_ack_busy_count++;
        break;
    }
}

/* ============================================================
 *  RX: PDI telegram from the Ethernet TIVA (0x244, shared with its ACKs)
 *  Same fragment header as TX; the complete telegram is checked,
 *  parsed with ParsePdiMessage() and ACKed on the universal ACK.
 * ============================================================ */
static void pdi_can_rx_complete(void)
{
    uint16_t total = (uint16_t)pdi_can_rx.seq_total * PDI_CAN_PAYLOAD_BYTES;
    uint16_t len;

    pdi_can_rx.active = 0U;

    /* Message length, LSB first, as written by pdi_messages.c */
    len = (uint16_t)pdi_can_rx.data[PDI_TG_LENGTH] |
          ((uint16_t)pdi_can_rx.data[PDI_TG_LENGTH + 1U] << 8);

    /* Length must match the number of frames (last frame padded) */
    if ((pdi_can_rx.data[PDI_TG_PROTOCOL] != 0xF0U) ||
        (len < PDI_HEADER_LEN) ||
        (len > total) ||
        ((uint16_t)(total - len) >= PDI_CAN_PAYLOAD_BYTES))
    {
        pdi_rx_invalid_count++;
        send_cpu_universal_ack((uint16_t)PDI_CAN_RX_CAN_ID, PDI_CAN_PKT_TYPE, PDI_ACK_STATUS_INVALID);
        return;
    }

    /* TIVA resends when our ACK is lost: ACK again, don't process twice */
    if ((len == pdi_rx_len) && (memcmp(pdi_can_rx.data, pdi_rx_telegram, len) == 0))
    {
        pdi_rx_duplicate_count++;
        send_cpu_universal_ack((uint16_t)PDI_CAN_RX_CAN_ID, PDI_CAN_PKT_TYPE, PDI_ACK_STATUS_OK);
        return;
    }

    if (!ParsePdiMessage((const char *)pdi_can_rx.data, len, &pdi_rx_message))
    {
        pdi_rx_invalid_count++;
        send_cpu_universal_ack((uint16_t)PDI_CAN_RX_CAN_ID, PDI_CAN_PKT_TYPE, PDI_ACK_STATUS_INVALID);
        return;
    }

    memcpy(pdi_rx_telegram, pdi_can_rx.data, len);
    pdi_rx_len       = len;
    pdi_rx_last_type = (uint16_t)pdi_rx_message.msgType;
    pdi_rx_new       = 1U;
    pdi_rx_ok_count++;

    send_cpu_universal_ack((uint16_t)PDI_CAN_RX_CAN_ID, PDI_CAN_PKT_TYPE, PDI_ACK_STATUS_OK);

    pdi_app_on_rx(&pdi_rx_message);     /* replies / state changes, pdi_app.c */
}

void pdi_can_rx_handle(uint32_t can_id, const uint8_t *data)
{
    uint8_t  pkt_type;
    uint8_t  seq_total;
    uint8_t  seq_index;
    uint16_t offset;
    uint64_t complete_mask;

    if (can_id != PDI_CAN_RX_CAN_ID)
    {
        return;
    }

    memcpy(pdi_dbg_rx_last, data, 8U);
    pdi_dbg_rx_raw_count++;

    pkt_type  = (uint8_t)(data[0] & 0x0FU);
    seq_total = (uint8_t)((data[0] >> 4) | ((data[1] & 0x03U) << 4));
    seq_index = (uint8_t)(data[1] >> 2);

    if ((pkt_type != PDI_CAN_PKT_TYPE) || (seq_total == 0U) || (seq_index >= seq_total))
    {
        pdi_rx_frag_error_count++;
        return;
    }

    /* Debug: frame n of the telegram being received, all 8 bytes */
    if (seq_index == 0U)
    {
        memset(pdi_dbg_rx_frames, 0, sizeof(pdi_dbg_rx_frames));
    }
    memcpy(pdi_dbg_rx_frames[seq_index], data, 8U);
    pdi_dbg_rx_frame_count = (uint16_t)seq_index + 1U;

    /* Frame 0 always starts a new telegram (also after a resend) */
    if (seq_index == 0U)
    {
        pdi_can_rx.active        = 1U;
        pdi_can_rx.seq_total     = seq_total;
        pdi_can_rx.received_mask = 0U;
        memset(pdi_can_rx.data, 0, sizeof(pdi_can_rx.data));
    }
    else if ((pdi_can_rx.active == 0U) ||
             (pdi_can_rx.seq_total != seq_total) ||
             ((uint32_t)(system_ms - pdi_can_rx.last_frame_ms) > PDI_CAN_RX_FRAME_GAP_MS))
    {
        /* Missed frame 0, frame from another telegram, or too late */
        pdi_can_rx.active = 0U;
        pdi_rx_frag_error_count++;
        return;
    }

    pdi_can_rx.last_frame_ms = system_ms;

    offset = (uint16_t)seq_index * PDI_CAN_PAYLOAD_BYTES;
    memcpy(&pdi_can_rx.data[offset], &data[PDI_CAN_HEADER_BYTES], PDI_CAN_PAYLOAD_BYTES);
    pdi_can_rx.received_mask |= ((uint64_t)1U << seq_index);

    complete_mask = ((uint64_t)1U << seq_total) - 1U;
    if (pdi_can_rx.received_mask == complete_mask)
    {
        pdi_can_rx_complete();
    }
}
