#ifndef STCAS_EI_H
#define STCAS_EI_H

#include <stdbool.h>
#include <stdint.h>
#include "can_if.h"
#include "ei_status.h"

#define EI_TX_BASE_ID 0x250U  /* add local CPU offset 0..3 */
#define EI_RX_ID      0x254U  /* both ACK and telegram */
#define EI_HEADER_LEN 43U     /* protocol, LE type, sender[20], receiver[20] */
#define EI_MAX_LEN    (63U * 6U)
#define EI_TX_DEPTH   8U
#define EI_MAX_RETRIES 3U

typedef enum {
    EI_IDLE, EI_SENDING, EI_WAIT_ACK, EI_OK, EI_REJECTED,
    EI_INVALID, EI_BUSY, EI_TIMEOUT
} ei_tx_state_t;

typedef struct {
    uint16_t type;
    uint16_t length;       /* bytes including 43-byte PDI header */
    bool length_exact;     /* false for variable 0x0002: includes CAN padding */
    can_source_t source;
    uint16_t station_slot; /* Valid for mapped status reports only. */
    uint8_t bytes[EI_MAX_LEN];
} ei_telegram_t;

extern volatile ei_tx_state_t ei_tx_state;
extern volatile uint32_t ei_tx_pending, ei_ack_ok, ei_retries, ei_failed;
extern volatile uint32_t ei_ack_busy, ei_duplicates, ei_ack_sent, ei_frame_timeouts;
extern volatile uint32_t ei_rx_count, ei_rx_errors, ei_rx_overruns;

/* Isolated Python/UDP bench only. Never a RaSTA or operational ready flag. */
#ifndef EI_PDI_BENCH
#define EI_PDI_BENCH 1
#endif
#if EI_PDI_BENCH
typedef enum {
    PDI_IDLE, PDI_VERSION, PDI_START, PDI_REPORTS, PDI_COMPLETING,
    PDI_BENCH_DONE, PDI_LINK_ERROR, PDI_BAD_VERSION, PDI_INCOMPLETE, PDI_TIMEOUT
} ei_pdi_state_t;
extern volatile ei_pdi_state_t ei_pdi_state;
extern volatile uint32_t ei_pdi_reports, ei_pdi_attempts;
extern volatile bool ei_pdi_restart;
/* CCS bench fault injection: discard N matching incoming/outgoing OK ACKs. */
extern volatile uint32_t ei_test_skip_ack_rx, ei_test_skip_ack_tx;
#endif

/* Foreground only. Supply complete Annexure-K
 * telegrams, or a type, two 20-byte wire identifiers and a payload. */
bool ei_send_raw(const uint8_t *telegram, uint16_t length);
bool ei_send(uint16_t type, const uint8_t sender[20], const uint8_t receiver[20],
             const uint8_t *payload, uint16_t payload_length);
/* Non-status telegrams only. The 5 ms task consumes 0x41 through 0x45. */
bool ei_receive(ei_telegram_t *out);
void ei_can_process(void);
void ei_can_rx(const uint8_t frame[8], can_source_t source);

#endif
