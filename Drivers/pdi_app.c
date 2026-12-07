/* ============================================================
 *  PDI application layer - when each Annexure-P telegram is sent.
 *  Send conditions: see pdi_app.h.
 * ============================================================ */
#include "pdi_app.h"
#include "pdi_can.h"
#include "gps.h"
#include <string.h>

extern uint32_t frame_num;          /* radio.c, KAVACH frame number (3 bytes on air) */

/* ---------------- configuration ---------------- */
/* TODO: take both IDs from the station config (ADJACENT_STATIONS) */
uint8_t  pdi_cfg_own_id[PDI_SENDER_ID_LEN]         = "IN486__STCAS37##0005";
uint8_t  pdi_cfg_neighbour_id[PDI_RECEIVER_ID_LEN] = "IN497__STCAS18##0008";
volatile uint8_t  pdi_cfg_primary            = 1U;
volatile uint16_t pdi_cfg_hb_period_ms       = 1000U;  /* config table: cycle time health 1 s */
volatile uint16_t pdi_cfg_handover_period_ms = 1000U;
volatile uint8_t  pdi_cfg_fe_req_enable      = 0U;     /* only when enabled in configuration */
volatile uint16_t pdi_cfg_fe_req_period_ms   = 1000U;
volatile uint16_t pdi_cfg_link_timeout_ms    = 3000U;  /* 3 heart beats missed */
volatile uint8_t  pdi_cfg_check_ids          = 1U;

/* ---------------- status ---------------- */
volatile pdi_link_state_t pdi_link_state = PDI_LINK_DOWN;
volatile uint16_t pdi_app_last_tx_type           = 0U;
volatile uint16_t pdi_app_last_rx_type           = 0U;
volatile uint32_t pdi_app_tx_count               = 0U;
volatile uint32_t pdi_app_rx_count               = 0U;
volatile uint32_t pdi_app_rx_ignored_count       = 0U;
volatile uint32_t pdi_app_link_lost_count        = 0U;
volatile uint32_t pdi_app_version_mismatch_count = 0U;

/* MAC-CODE: AES-128 not implemented yet, fixed test value */
static const uint8_t pdi_app_mac[PDI_MAC_CODE_LEN] = { '1', '2', '3', '4' };

static pdi_app_callbacks_t pdi_cb;
static uint16_t pdi_tx_seq;          /* incremented for every telegram sent */
static uint32_t pdi_last_rx_ms;      /* last valid telegram from the neighbour */
static uint32_t pdi_version_tx_ms;
static uint32_t pdi_hb_tx_ms;
static uint32_t pdi_fe_req_tx_ms;

/* A telegram that is repeated every PDI_APP_REPLY_RETRY_MS until answered */
typedef struct
{
    uint8_t  active;
    uint8_t  tries;
    uint32_t last_tx_ms;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
} pdi_pending_t;

/* Handing over */
static uint8_t            ho_tx_active;
static uint32_t           ho_tx_last_ms;
static pdi_handover_req_t ho_tx;

static pdi_pending_t cancel_tx;
static pdi_pending_t length_tx;
static uint8_t       length_tx_status;
static uint32_t      length_tx_frame;
static uint8_t       length_tx_offset;
static pdi_pending_t tsl_tx;
static uint16_t      tsl_tx_route;

/* Accepting */
static uint8_t  ho_rx_active;
static uint32_t ho_rx_last_ms;
static uint16_t ho_rx_border;
static uint32_t ho_rx_onboard;

/* ============================================================
 *  Helpers
 * ============================================================ */
static bool pdi_elapsed(uint32_t since_ms, uint32_t period_ms)
{
    return ((uint32_t)(system_ms - since_ms) >= period_ms);
}

static void pdi_header(PDI_Header_t *hdr, PDI_MessageType_t type)
{
    hdr->specificProtocol = 0xF0U;
    hdr->messageType      = (uint16_t)type;
    memcpy(hdr->senderId,   pdi_cfg_own_id,       PDI_SENDER_ID_LEN);
    memcpy(hdr->receiverId, pdi_cfg_neighbour_id, PDI_RECEIVER_ID_LEN);
    hdr->messageLength    = 0U;      /* pdi_can_send() writes the real length */
}

static uint32_t pdi_frame(void)
{
    return frame_num & 0x00FFFFFFUL;
}

/* PDI_Message is filled by the caller (header, fields), then queued */
static bool pdi_send(PDI_MessageType_t type)
{
    PDI_Message.msgType = type;

    if (!pdi_can_send(&PDI_Message))
    {
        return false;
    }

    pdi_tx_seq++;
    pdi_app_tx_count++;
    pdi_app_last_tx_type = (uint16_t)type;
    return true;
}

static void pdi_set_link(pdi_link_state_t state)
{
    if (pdi_link_state == state)
    {
        return;
    }

    pdi_link_state = state;
    if (state == PDI_LINK_DOWN)
    {
        pdi_app_link_lost_count++;
        pdi_version_tx_ms = system_ms - PDI_APP_VERSION_RETRY_MS;   /* 0x0101 right away */
    }
    else
    {
        pdi_hb_tx_ms     = system_ms - pdi_cfg_hb_period_ms;        /* first HB right away */
        pdi_fe_req_tx_ms = system_ms - pdi_cfg_fe_req_period_ms;
    }

    if (pdi_cb.link_changed != NULL)
    {
        pdi_cb.link_changed(state);
    }
}

/* ============================================================
 *  Senders, one per telegram
 * ============================================================ */
static void pdi_send_version_cmd(void)                                  /* 0x0101 */
{
    PDI_VersionCheckCmd_t *m = &PDI_Message.versionCheckCmd;

    pdi_header(&m->hdr, MSG_CMD_PDI_VERSION_CHECK);
    m->pdiVersionPrimary     = PDI_APP_PDI_VERSION;
    m->primaryRandomNumberRp = 0U;       /* closed transmission system: zeros */
    (void)pdi_send(MSG_CMD_PDI_VERSION_CHECK);
}

static void pdi_send_version_reply(uint8_t result)                      /* 0x0102 */
{
    PDI_VersionCheck_t *m = &PDI_Message.versionCheck;

    pdi_header(&m->hdr, MSG_PDI_VERSION_CHECK);
    m->resultPdiVersionCheck   = result;
    m->pdiVersionSecondary     = PDI_APP_PDI_VERSION;
    m->secondaryRandomNumberRs = 0U;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_PDI_VERSION_CHECK);
}

static void pdi_send_heart_beat(void)                                   /* 0x0103 */
{
    PDI_HeartBeat_t *m = &PDI_Message.heartBeat;

    pdi_header(&m->hdr, MSG_HEART_BEAT);
    m->frameNumber = pdi_frame();
    m->seqNumber   = pdi_tx_seq;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_HEART_BEAT);
}

static void pdi_send_handover_req(void)                                 /* 0x0104 */
{
    PDI_TrainHandoverReq_t *m = &PDI_Message.trainHandoverReq;

    pdi_header(&m->hdr, MSG_TRAIN_HANDOVER_REQUEST);
    m->frameNumber             = pdi_frame();
    m->seqNumber               = pdi_tx_seq;
    m->borderRfidTag           = ho_tx.borderRfidTag;
    m->maFromBorderTagSections = ho_tx.maFromBorderTagSections;
    m->distToBorderTag         = ho_tx.distToBorderTag;
    memcpy(m->locoToStationPacket, ho_tx.locoToStationPacket, PDI_LOCO_TO_STN_PKT_LEN);
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_TRAIN_HANDOVER_REQUEST);
}

static void pdi_send_rri(const PDI_TrainHandoverReq_t *req)             /* 0x0105 */
{
    PDI_TrainRRI_t *m = &PDI_Message.trainRRI;

    if (pdi_cb.fill_rri == NULL)
    {
        return;
    }

    memset(m, 0, sizeof(*m));
    m->borderRfid = req->borderRfidTag;
    if (!pdi_cb.fill_rri(req, m))
    {
        return;
    }

    pdi_header(&m->hdr, MSG_TRAIN_RRI);
    m->frameNumber = pdi_frame();
    m->seqNumber   = pdi_tx_seq;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_TRAIN_RRI);

    ho_rx_onboard = m->onboardKavachId;
}

/* 0x0106 / 0x0107 / 0x010E share one layout: border tag + onboard ID */
static void pdi_send_tag_onboard(PDI_MessageType_t type, uint16_t border, uint32_t onboard)
{
    PDI_TrainTakenOver_t *m;

    switch (type)
    {
    case MSG_TRAIN_TAKEN_OVER:            m = &PDI_Message.trainTakenOver; break;
    case MSG_TRAIN_HANDOVER_CANCELLATION: m = (PDI_TrainTakenOver_t *)&PDI_Message.trainHandoverCancel; break;
    default:                              m = (PDI_TrainTakenOver_t *)&PDI_Message.trainHandoverCancelAck; break;
    }

    pdi_header(&m->hdr, type);
    m->frameNumber     = pdi_frame();
    m->seqNumber       = pdi_tx_seq;
    m->borderRfidTag   = border;
    m->onboardKavachId = onboard;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(type);
}

static void pdi_send_train_length_info(void)                            /* 0x0108 */
{
    PDI_TrainLengthInfo_t *m = &PDI_Message.trainLengthInfo;

    pdi_header(&m->hdr, MSG_TRAIN_LENGTH_INFORMATION);
    m->frameNumber                       = pdi_frame();
    m->seqNumber                         = pdi_tx_seq;
    m->borderRfidTag                     = length_tx.borderRfidTag;
    m->onboardKavachId                   = length_tx.onboardKavachId;
    m->trainLengthInfoStatus             = length_tx_status;
    m->trainLengthMeasurementFrame       = length_tx_frame;
    m->trainLengthMeasurementFrameOffset = length_tx_offset;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_TRAIN_LENGTH_INFORMATION);
}

static void pdi_send_train_length_ack(const PDI_TrainLengthInfo_t *info) /* 0x0109 */
{
    PDI_TrainLengthAck_t *m = &PDI_Message.trainLengthAck;

    pdi_header(&m->hdr, MSG_TRAIN_LENGTH_ACK);
    m->frameNumber            = pdi_frame();
    m->seqNumber              = pdi_tx_seq;
    m->borderRfidTag          = info->borderRfidTag;
    m->onboardKavachId        = info->onboardKavachId;
    m->trainLengthInformation = info->trainLengthInfoStatus;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_TRAIN_LENGTH_ACK);
}

static void pdi_send_tsl_request(void)                                  /* 0x010A */
{
    PDI_TslRouteReq_t *m = &PDI_Message.tslRouteReq;

    pdi_header(&m->hdr, MSG_TSL_ROUTE_REQUEST);
    m->frameNumber     = pdi_frame();
    m->seqNumber       = pdi_tx_seq;
    m->borderRfidTag   = tsl_tx.borderRfidTag;
    m->onboardKavachId = tsl_tx.onboardKavachId;
    m->tslRouteId      = tsl_tx_route;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_TSL_ROUTE_REQUEST);
}

static void pdi_send_tsl_info(const PDI_TslRouteReq_t *req)             /* 0x010B */
{
    PDI_TslInfo_t *m = &PDI_Message.tslInfo;
    uint8_t reply = PDI_TSL_NOT_AUTHORISED;

    if (pdi_cb.tsl_decide != NULL)
    {
        reply = pdi_cb.tsl_decide(req);
    }

    pdi_header(&m->hdr, MSG_TSL_INFORMATION);
    m->frameNumber          = pdi_frame();
    m->seqNumber            = pdi_tx_seq;
    m->borderRfidTag        = req->borderRfidTag;
    m->onboardKavachId      = req->onboardKavachId;
    m->tslRouteRequestReply = reply;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_TSL_INFORMATION);
}

static void pdi_send_fe_request(void)                                   /* 0x010C */
{
    PDI_FieldElemStatusReq_t *m = &PDI_Message.fieldElemStatusReq;

    pdi_header(&m->hdr, MSG_FIELD_ELEMENTS_STATUS_REQ);
    m->frameNumber = pdi_frame();
    m->seqNumber   = pdi_tx_seq;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_FIELD_ELEMENTS_STATUS_REQ);
}

static void pdi_send_fe_status(void)                                    /* 0x010D */
{
    PDI_FieldElemStatus_t *m = &PDI_Message.fieldElemStatus;

    memset(m, 0, sizeof(*m));
    if (pdi_cb.fill_field_elements != NULL)
    {
        pdi_cb.fill_field_elements(m);
    }

    pdi_header(&m->hdr, MSG_FIELD_ELEMENTS_STATUS);
    m->frameNumber = pdi_frame();
    m->seqNumber   = pdi_tx_seq;
    memcpy(m->macCode, pdi_app_mac, PDI_MAC_CODE_LEN);
    (void)pdi_send(MSG_FIELD_ELEMENTS_STATUS);
}

/* ============================================================
 *  Repeated telegrams (0x0107 / 0x0108 / 0x010A)
 *  Returns true when it is time to (re)send; gives up after
 *  PDI_APP_REPLY_MAX_TRIES and returns false.
 * ============================================================ */
static bool pdi_pending_due(pdi_pending_t *p, bool *gave_up)
{
    *gave_up = false;

    if ((p->active == 0U) || !pdi_elapsed(p->last_tx_ms, PDI_APP_REPLY_RETRY_MS))
    {
        return false;
    }

    if (p->tries >= PDI_APP_REPLY_MAX_TRIES)
    {
        p->active = 0U;
        *gave_up  = true;
        return false;
    }

    p->tries++;
    p->last_tx_ms = system_ms;
    return true;
}

static void pdi_pending_start(pdi_pending_t *p, uint16_t border, uint32_t onboard)
{
    p->active          = 1U;
    p->tries           = 0U;
    p->last_tx_ms      = system_ms - PDI_APP_REPLY_RETRY_MS;   /* first one right away */
    p->borderRfidTag   = border;
    p->onboardKavachId = onboard;
}

/* ============================================================
 *  Public API
 * ============================================================ */
void pdi_app_init(const pdi_app_callbacks_t *callbacks)
{
    memset(&pdi_cb, 0, sizeof(pdi_cb));
    if (callbacks != NULL)
    {
        pdi_cb = *callbacks;
    }

    ho_tx_active       = 0U;
    ho_rx_active       = 0U;
    cancel_tx.active   = 0U;
    length_tx.active   = 0U;
    tsl_tx.active      = 0U;
    pdi_link_state     = PDI_LINK_DOWN;
    pdi_version_tx_ms  = system_ms - PDI_APP_VERSION_RETRY_MS;
}

bool pdi_app_link_up(void)
{
    return (pdi_link_state == PDI_LINK_UP);
}

void pdi_app_handover_request(const pdi_handover_req_t *req)
{
    if (req == NULL)
    {
        return;
    }

    if (ho_tx_active == 0U)
    {
        ho_tx_last_ms = system_ms - pdi_cfg_handover_period_ms;   /* first one right away */
    }
    ho_tx        = *req;
    ho_tx_active = 1U;
}

void pdi_app_handover_cancel(uint16_t borderRfidTag, uint32_t onboardKavachId)
{
    ho_tx_active = 0U;
    pdi_pending_start(&cancel_tx, borderRfidTag, onboardKavachId);
}

void pdi_app_train_length_info(uint16_t borderRfidTag, uint32_t onboardKavachId,
                               uint8_t status, uint32_t measurementFrame,
                               uint8_t measurementFrameOffset)
{
    length_tx_status = status;
    length_tx_frame  = measurementFrame;
    length_tx_offset = measurementFrameOffset;
    pdi_pending_start(&length_tx, borderRfidTag, onboardKavachId);
}

void pdi_app_tsl_request(uint16_t borderRfidTag, uint32_t onboardKavachId, uint16_t tslRouteId)
{
    tsl_tx_route = tslRouteId;
    pdi_pending_start(&tsl_tx, borderRfidTag, onboardKavachId);
}

void pdi_app_train_taken_over(uint16_t borderRfidTag, uint32_t onboardKavachId)
{
    ho_rx_active = 0U;

    if (pdi_app_link_up())
    {
        pdi_send_tag_onboard(MSG_TRAIN_TAKEN_OVER, borderRfidTag, onboardKavachId);
    }
}

/* ============================================================
 *  5 ms task: everything that is sent on a timer
 * ============================================================ */
void pdi_app_process(void)
{
    bool gave_up;

    /* ---- Session ---- */
    if (pdi_link_state == PDI_LINK_DOWN)
    {
        if ((pdi_cfg_primary != 0U) && pdi_elapsed(pdi_version_tx_ms, PDI_APP_VERSION_RETRY_MS))
        {
            pdi_version_tx_ms = system_ms;
            pdi_send_version_cmd();                                     /* 0x0101 */
        }
        return;          /* nothing else until the link is up (3.4.9) */
    }

    if (pdi_elapsed(pdi_last_rx_ms, pdi_cfg_link_timeout_ms))
    {
        pdi_set_link(PDI_LINK_DOWN);
        return;
    }

    if (pdi_elapsed(pdi_hb_tx_ms, pdi_cfg_hb_period_ms))
    {
        pdi_hb_tx_ms = system_ms;
        pdi_send_heart_beat();                                          /* 0x0103 */
    }

    /* ---- Handing over ---- */
    if ((ho_tx_active != 0U) && pdi_elapsed(ho_tx_last_ms, pdi_cfg_handover_period_ms))
    {
        ho_tx_last_ms = system_ms;
        pdi_send_handover_req();                                        /* 0x0104 */
    }

    if (pdi_pending_due(&cancel_tx, &gave_up))
    {
        pdi_send_tag_onboard(MSG_TRAIN_HANDOVER_CANCELLATION,
                             cancel_tx.borderRfidTag, cancel_tx.onboardKavachId);   /* 0x0107 */
    }
    else if (gave_up && (pdi_cb.cancel_done != NULL))
    {
        pdi_cb.cancel_done(cancel_tx.onboardKavachId, false);
    }

    if (pdi_pending_due(&length_tx, &gave_up))
    {
        pdi_send_train_length_info();                                   /* 0x0108 */
    }
    else if (gave_up && (pdi_cb.train_length_done != NULL))
    {
        pdi_cb.train_length_done(length_tx.onboardKavachId, length_tx_status, false);
    }

    if (pdi_pending_due(&tsl_tx, &gave_up))
    {
        pdi_send_tsl_request();                                         /* 0x010A */
    }
    else if (gave_up && (pdi_cb.tsl_reply != NULL))
    {
        pdi_cb.tsl_reply(tsl_tx.onboardKavachId, PDI_TSL_NOT_AUTHORISED, false);
    }

    /* ---- Accepting: requests stopped -> withdraw the extended MA ---- */
    if ((ho_rx_active != 0U) && pdi_elapsed(ho_rx_last_ms, PDI_APP_HANDOVER_RX_TIMEOUT_MS))
    {
        ho_rx_active = 0U;
        if (pdi_cb.handover_withdrawn != NULL)
        {
            pdi_cb.handover_withdrawn(ho_rx_border, ho_rx_onboard);
        }
    }

    /* ---- Field elements ---- */
    if ((pdi_cfg_fe_req_enable != 0U) && pdi_elapsed(pdi_fe_req_tx_ms, pdi_cfg_fe_req_period_ms))
    {
        pdi_fe_req_tx_ms = system_ms;
        pdi_send_fe_request();                                          /* 0x010C */
    }
}

/* ============================================================
 *  Received telegram (already checked and parsed by pdi_can.c)
 * ============================================================ */
static void pdi_rx_session(const PDI_Message_t *msg)
{
    uint8_t result;

    if (msg->msgType == MSG_CMD_PDI_VERSION_CHECK)                      /* -> 0x0102 */
    {
        result = (msg->versionCheckCmd.pdiVersionPrimary == PDI_APP_PDI_VERSION) ?
                 PDI_RESULT_VERSION_OK : PDI_RESULT_VERSION_NOT_OK;
        pdi_send_version_reply(result);

        if (result == PDI_RESULT_VERSION_OK)
        {
            pdi_set_link(PDI_LINK_UP);
        }
        else
        {
            pdi_app_version_mismatch_count++;
        }
    }
    else    /* MSG_PDI_VERSION_CHECK */
    {
        if ((msg->versionCheck.resultPdiVersionCheck == PDI_RESULT_VERSION_OK) &&
            (msg->versionCheck.pdiVersionSecondary == PDI_APP_PDI_VERSION))
        {
            pdi_set_link(PDI_LINK_UP);
        }
        else
        {
            pdi_app_version_mismatch_count++;
        }
    }
}

void pdi_app_on_rx(const PDI_Message_t *msg)
{
    const PDI_Header_t *hdr = &msg->versionCheckCmd.hdr;   /* header is common to all */

    pdi_app_last_rx_type = (uint16_t)msg->msgType;

    if ((pdi_cfg_check_ids != 0U) &&
        ((memcmp(hdr->senderId,   pdi_cfg_neighbour_id, PDI_SENDER_ID_LEN)   != 0) ||
         (memcmp(hdr->receiverId, pdi_cfg_own_id,       PDI_RECEIVER_ID_LEN) != 0)))
    {
        pdi_app_rx_ignored_count++;
        return;
    }

    pdi_app_rx_count++;
    pdi_last_rx_ms = system_ms;

    if ((msg->msgType == MSG_CMD_PDI_VERSION_CHECK) || (msg->msgType == MSG_PDI_VERSION_CHECK))
    {
        pdi_rx_session(msg);
        return;
    }

    if (pdi_link_state != PDI_LINK_UP)
    {
        pdi_app_rx_ignored_count++;
        return;
    }

    switch (msg->msgType)
    {
    case MSG_HEART_BEAT:                        /* only refreshes pdi_last_rx_ms */
        break;

    /* ---- we are the accepting station ---- */
    case MSG_TRAIN_HANDOVER_REQUEST:            /* -> 0x0105 */
        ho_rx_active  = 1U;
        ho_rx_last_ms = system_ms;
        ho_rx_border  = msg->trainHandoverReq.borderRfidTag;
        pdi_send_rri(&msg->trainHandoverReq);
        break;

    case MSG_TRAIN_HANDOVER_CANCELLATION:       /* -> 0x010E, withdraw MA */
        pdi_send_tag_onboard(MSG_TRAIN_HANDOVER_CANCEL_ACK,
                             msg->trainHandoverCancel.borderRfidTag,
                             msg->trainHandoverCancel.onboardKavachId);
        ho_rx_active = 0U;
        if (pdi_cb.handover_withdrawn != NULL)
        {
            pdi_cb.handover_withdrawn(msg->trainHandoverCancel.borderRfidTag,
                                      msg->trainHandoverCancel.onboardKavachId);
        }
        break;

    case MSG_TRAIN_LENGTH_INFORMATION:          /* -> 0x0109 */
        pdi_send_train_length_ack(&msg->trainLengthInfo);
        if (pdi_cb.train_length_received != NULL)
        {
            pdi_cb.train_length_received(&msg->trainLengthInfo);
        }
        break;

    case MSG_TSL_ROUTE_REQUEST:                 /* -> 0x010B */
        pdi_send_tsl_info(&msg->tslRouteReq);
        break;

    /* ---- we are the handing over station ---- */
    case MSG_TRAIN_RRI:
        if (pdi_cb.rri_received != NULL)
        {
            pdi_cb.rri_received(&msg->trainRRI);
        }
        break;

    case MSG_TRAIN_TAKEN_OVER:                  /* stop 0x0104 for this train */
        if ((ho_tx_active != 0U) && (ho_tx.onboardKavachId == msg->trainTakenOver.onboardKavachId))
        {
            ho_tx_active = 0U;
        }
        if (pdi_cb.taken_over != NULL)
        {
            pdi_cb.taken_over(msg->trainTakenOver.borderRfidTag, msg->trainTakenOver.onboardKavachId);
        }
        break;

    case MSG_TRAIN_HANDOVER_CANCEL_ACK:         /* stop 0x0107 */
        if ((cancel_tx.active != 0U) &&
            (cancel_tx.onboardKavachId == msg->trainHandoverCancelAck.onboardKavachId))
        {
            cancel_tx.active = 0U;
            if (pdi_cb.cancel_done != NULL)
            {
                pdi_cb.cancel_done(cancel_tx.onboardKavachId, true);
            }
        }
        break;

    case MSG_TRAIN_LENGTH_ACK:                  /* stop 0x0108 */
        if ((length_tx.active != 0U) &&
            (length_tx.onboardKavachId == msg->trainLengthAck.onboardKavachId) &&
            (length_tx_status == msg->trainLengthAck.trainLengthInformation))
        {
            length_tx.active = 0U;
            if (pdi_cb.train_length_done != NULL)
            {
                pdi_cb.train_length_done(length_tx.onboardKavachId, length_tx_status, true);
            }
        }
        break;

    case MSG_TSL_INFORMATION:                   /* stop 0x010A */
        if ((tsl_tx.active != 0U) && (tsl_tx.onboardKavachId == msg->tslInfo.onboardKavachId))
        {
            tsl_tx.active = 0U;
            if (pdi_cb.tsl_reply != NULL)
            {
                pdi_cb.tsl_reply(tsl_tx.onboardKavachId, msg->tslInfo.tslRouteRequestReply, true);
            }
        }
        break;

    /* ---- field elements ---- */
    case MSG_FIELD_ELEMENTS_STATUS_REQ:         /* -> 0x010D */
        pdi_send_fe_status();
        break;

    case MSG_FIELD_ELEMENTS_STATUS:
        if (pdi_cb.field_elements_received != NULL)
        {
            pdi_cb.field_elements_received(&msg->fieldElemStatus);
        }
        break;

    default:
        break;
    }
}
