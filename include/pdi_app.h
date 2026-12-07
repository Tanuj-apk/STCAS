#ifndef PDI_APP_H_
#define PDI_APP_H_

#include <stdint.h>
#include <stdbool.h>
#include "pdi_messages.h"

/* ============================================================
 *  PDI application layer (Annexure-P, S-KAVACH <-> S-KAVACH)
 *
 *  Decides WHEN each PDI telegram is sent; pdi_can.c only moves the
 *  bytes to the Ethernet TIVA. Everything runs in the main loop:
 *  pdi_app_process() from v_5msTasks, pdi_app_on_rx() from pdi_can.c
 *  when a complete telegram has been received and accepted.
 *
 *  Send conditions (Annex-P clause in brackets):
 *
 *  Session
 *   0x0101 Cmd PDI-Version check  Primary only, while the link is down:
 *                                 every PDI_APP_VERSION_RETRY_MS until a
 *                                 0x0102 with result OK arrives  (3.4.2)
 *   0x0102 PDI-Version check      Reply to every 0x0101 received; link is
 *                                 up when the versions match     (3.4.3)
 *   0x0103 Heart Beat             Both sides, every pdi_cfg_hb_period_ms
 *                                 (0.1..2 s, default 1 s) while the link
 *                                 is up                          (3.4.5, 3.10)
 *   Link down when nothing valid is received from the neighbour for
 *   pdi_cfg_link_timeout_ms -> primary restarts with 0x0101  (3.4.6)
 *   All other telegrams are sent only while the link is up    (3.4.9)
 *
 *  Handing over station (train leaving towards the neighbour)
 *   0x0104 Train Handover Request Every pdi_cfg_handover_period_ms (1 s)
 *                                 from pdi_app_handover_request() until
 *                                 0x0106 Train Taken Over for that train
 *                                 or pdi_app_handover_cancel()   (2.2.2)
 *   0x0107 Handover Cancellation  pdi_app_handover_cancel() (route cancelled
 *                                 / train diverted); repeated every 1 s
 *                                 until 0x010E arrives           (2.2.6)
 *   0x0108 Train Length Info      pdi_app_train_length_info() (length not
 *                                 given to the loco before handover);
 *                                 repeated every 1 s until 0x0109 with the
 *                                 same status arrives            (2.2.5)
 *   0x010A TSL Request            pdi_app_tsl_request() (SM asks for TSL);
 *                                 repeated every 1 s until 0x010B (3.17)
 *
 *  Accepting station (train coming from the neighbour)
 *   0x0105 Train RRI              Reply to every 0x0104 received, when the
 *                                 application gives the MA / profile
 *                                 (fill_rri callback)            (2.3.1)
 *   0x0106 Train Taken Over       pdi_app_train_taken_over() (first position
 *                                 report after the border tag)   (2.3.2)
 *   0x0109 Train Length Ack       Reply to every 0x0108 received (3.16)
 *   0x010B TSL Authority          Reply to every 0x010A received; answer
 *                                 from tsl_decide callback, default 0x00
 *                                 "not authorised"               (3.18)
 *   0x010E Handover Cancel Ack    Reply to every 0x0107 received (2.2.6)
 *   No 0x0104 for PDI_APP_HANDOVER_RX_TIMEOUT_MS (10 s) -> extended MA is
 *   withdrawn (handover_withdrawn callback)                       (2.3.3)
 *
 *  Field elements (either station)
 *   0x010C FE Status Request      Every pdi_cfg_fe_req_period_ms (1 s), only
 *                                 when pdi_cfg_fe_req_enable = 1  (3.19)
 *   0x010D FE Status              Reply to every 0x010C received; the
 *                                 neighbour requests every 1 s, so this
 *                                 goes out every 1 s              (3.20)
 * ============================================================ */

#define PDI_APP_PDI_VERSION              0x01U

#define PDI_APP_VERSION_RETRY_MS         1000U
#define PDI_APP_REPLY_RETRY_MS           1000U   /* 0x0107 / 0x0108 / 0x010A resend */
#define PDI_APP_REPLY_MAX_TRIES          10U     /* then given up (callback with ok = false) */
#define PDI_APP_HANDOVER_RX_TIMEOUT_MS   10000U  /* 2.3.3, "10 seconds (Configurable)" */

#define PDI_RESULT_VERSION_NOT_OK        0x01U   /* 0x0102 byte 45 */
#define PDI_RESULT_VERSION_OK            0x02U

#define PDI_TRAIN_LENGTH_NO_INFO         0x00U   /* 0x0108 / 0x0109 */
#define PDI_TRAIN_LENGTH_START_FRAME     0x01U
#define PDI_TRAIN_LENGTH_END_FRAME       0x02U

#define PDI_TSL_NOT_AUTHORISED           0x00U   /* 0x010B */
#define PDI_TSL_AUTHORISED               0x01U

typedef enum
{
    PDI_LINK_DOWN = 0U,     /* no session; primary sends 0x0101 */
    PDI_LINK_UP   = 1U      /* versions matched, heart beat running */
} pdi_link_state_t;

/* Data of the Train Handover Request (handing over station) */
typedef struct
{
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;   /* train being handed over, matched against 0x0106 */
    uint8_t  maFromBorderTagSections;
    uint16_t distToBorderTag;
    uint8_t  locoToStationPacket[PDI_LOCO_TO_STN_PKT_LEN];
} pdi_handover_req_t;

/* Application callbacks, any of them may be NULL */
typedef struct
{
    /* Accepting: 0x0104 received. Fill rri (borderRfid, refProfileId,
     * onboardKavachId, payload/payloadLen) and return true to send 0x0105.
     * NULL / false -> no RRI (no MA to extend yet). */
    bool (*fill_rri)(const PDI_TrainHandoverReq_t *req, PDI_TrainRRI_t *rri);

    /* Accepting: no 0x0104 for 10 s or 0x0107 received -> withdraw MA */
    void (*handover_withdrawn)(uint16_t borderRfidTag, uint32_t onboardKavachId);

    /* Accepting: 0x010A received, return PDI_TSL_AUTHORISED / NOT_AUTHORISED.
     * NULL -> PDI_TSL_NOT_AUTHORISED. */
    uint8_t (*tsl_decide)(const PDI_TslRouteReq_t *req);

    /* Either: 0x010C received. Fill totalFieldElements, fieldElementsData,
     * fieldElementsLen. NULL -> 0 elements. */
    void (*fill_field_elements)(PDI_FieldElemStatus_t *fe);

    /* Handing over: messages from the accepting station */
    void (*rri_received)(const PDI_TrainRRI_t *rri);
    void (*taken_over)(uint16_t borderRfidTag, uint32_t onboardKavachId);
    void (*cancel_done)(uint32_t onboardKavachId, bool ok);        /* ok = 0x010E received */
    void (*train_length_done)(uint32_t onboardKavachId, uint8_t status, bool ok);
    void (*tsl_reply)(uint32_t onboardKavachId, uint8_t reply, bool ok);

    /* Either */
    void (*train_length_received)(const PDI_TrainLengthInfo_t *info);
    void (*field_elements_received)(const PDI_FieldElemStatus_t *fe);
    void (*link_changed)(pdi_link_state_t state);
} pdi_app_callbacks_t;

/* ---------- configuration (debugger / station config) ---------- */
extern uint8_t  pdi_cfg_own_id[PDI_SENDER_ID_LEN];
extern uint8_t  pdi_cfg_neighbour_id[PDI_RECEIVER_ID_LEN];
extern volatile uint8_t  pdi_cfg_primary;             /* 1 = primary partner (3.3) */
extern volatile uint16_t pdi_cfg_hb_period_ms;        /* 100..2000 */
extern volatile uint16_t pdi_cfg_handover_period_ms;
extern volatile uint8_t  pdi_cfg_fe_req_enable;
extern volatile uint16_t pdi_cfg_fe_req_period_ms;
extern volatile uint16_t pdi_cfg_link_timeout_ms;
extern volatile uint8_t  pdi_cfg_check_ids;           /* 1 = drop telegrams not from neighbour to us */

/* ---------- status ---------- */
extern volatile pdi_link_state_t pdi_link_state;
extern volatile uint16_t pdi_app_last_tx_type;
extern volatile uint16_t pdi_app_last_rx_type;
extern volatile uint32_t pdi_app_tx_count;
extern volatile uint32_t pdi_app_rx_count;
extern volatile uint32_t pdi_app_rx_ignored_count;    /* wrong sender/receiver or link down */
extern volatile uint32_t pdi_app_link_lost_count;
extern volatile uint32_t pdi_app_version_mismatch_count;

void pdi_app_init(const pdi_app_callbacks_t *callbacks);
void pdi_app_process(void);                           /* v_5msTasks */
void pdi_app_on_rx(const PDI_Message_t *msg);         /* from pdi_can.c */
bool pdi_app_link_up(void);

/* ---------- events from the KAVACH application ---------- */
/* Handing over: start / update the periodic 0x0104 (call again to update) */
void pdi_app_handover_request(const pdi_handover_req_t *req);
/* Handing over: route cancelled / diverted -> stop 0x0104, send 0x0107 */
void pdi_app_handover_cancel(uint16_t borderRfidTag, uint32_t onboardKavachId);
/* Handing over: send 0x0108 until acknowledged */
void pdi_app_train_length_info(uint16_t borderRfidTag, uint32_t onboardKavachId,
                               uint8_t status, uint32_t measurementFrame,
                               uint8_t measurementFrameOffset);
/* Handing over: SM requested TSL, send 0x010A until answered */
void pdi_app_tsl_request(uint16_t borderRfidTag, uint32_t onboardKavachId, uint16_t tslRouteId);
/* Accepting: train reported after the border tag, send 0x0106 */
void pdi_app_train_taken_over(uint16_t borderRfidTag, uint32_t onboardKavachId);

#endif /* PDI_APP_H_ */
