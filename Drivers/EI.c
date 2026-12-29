#include "EI.h"
#include "can.h"
#include "gps.h"
#include <string.h>

/* EI uses Annexure K. Unlike station-to-station PDI, bytes 43-44 are
 * payload, not a length. */
#define EI_FRAGMENT 6U
#define EI_TYPE 1U
#define EI_FRAME_MS 50U
#define EI_ACK_MS 100U
#define EI_GAP_MS 100U
#define EI_QUEUE_SIZE 12U  /* five status types on two buses plus two slots */

volatile ei_tx_state_t ei_tx_state = EI_IDLE;
volatile uint32_t ei_rx_count, ei_rx_errors, ei_rx_overruns;

volatile uint32_t ei_tx_pending, ei_ack_ok, ei_retries, ei_failed;
volatile uint32_t ei_ack_busy, ei_duplicates, ei_ack_sent, ei_frame_timeouts;
volatile uint32_t ei_tx_full, ei_ack_ignored;
#if EI_PDI_BENCH
volatile uint32_t ei_test_skip_ack_rx, ei_test_skip_ack_tx;
static ei_tx_state_t bench_result;
static bool bench_enqueue;
#endif
typedef struct {
    uint8_t bytes[EI_MAX_LEN];
    uint8_t total, next, retries;
    bool active, bench;
    uint32_t since;
} ei_tx_t;
static ei_tx_t tx_queue[EI_TX_DEPTH];
static unsigned tx_head;
static uint8_t previous[EI_MAX_LEN];
static uint16_t previous_len;
static uint32_t previous_ms;

typedef struct {
    uint8_t bytes[EI_MAX_LEN];
    uint8_t total, next;
    uint32_t last;
} ei_stream_t;

/* Never combine fragments from different CAN controllers. */
static ei_stream_t streams[2];
static ei_telegram_t queue[EI_QUEUE_SIZE];
static unsigned head, count;

static uint16_t type_of(const uint8_t *p)
{
    return (uint16_t)(p[1] | ((uint16_t)p[2] << 8));
}

static uint16_t tx_length(uint16_t type)
{
    switch (type) {
    case 0x0001: return 68U;
    case 0x0004: case 0x0006: case 0x0011: case 0x0014:
    case 0x0034: case 0x0035: return 64U;
    case 0x0008: case 0x0018: return 66U;
    case 0x0021: case 0x0023: return 43U;
    case 0x0024: return 44U;
    default: return 0U;
    }
}

static uint16_t rx_length(uint16_t type)
{
    switch (type) {
    case 0x0003: case 0x0013: return 63U;
    case 0x0012: return 71U;
    case 0x0022: case 0x0026: return 43U;
    case 0x0025: return 62U;
    case 0x0041: return 83U;
    case 0x0042: return 70U;
    case 0x0043: return 64U;
    case 0x0044: case 0x0045: return 69U;
    default: return 0U;
    }
}

static ei_tx_t *reserve_tx(void)
{
    if (ei_tx_pending == EI_TX_DEPTH) {
        ++ei_tx_full;
        return NULL;
    }
    return &tx_queue[(tx_head + ei_tx_pending) % EI_TX_DEPTH];
}

static void start_tx(ei_tx_t *tx, uint16_t length)
{
    tx->total = (uint8_t)((length + EI_FRAGMENT - 1U) / EI_FRAGMENT);
    memset(tx->bytes + length, 0, tx->total * EI_FRAGMENT - length);
    tx->next = tx->retries = 0U;
    tx->active = false;
#if EI_PDI_BENCH
    tx->bench = bench_enqueue;
    if (bench_enqueue) bench_result = EI_SENDING;
#endif
    if (++ei_tx_pending == 1U) ei_tx_state = EI_SENDING;
}

bool ei_send_raw(const uint8_t *telegram, uint16_t length)
{
    ei_tx_t *tx = reserve_tx();
    if (!tx || !telegram || length < EI_HEADER_LEN ||
        length > EI_MAX_LEN || telegram[0] != 0xC0U ||
        tx_length(type_of(telegram)) != length)
        return false;
    memcpy(tx->bytes, telegram, length);
    start_tx(tx, length);
    return true;
}

bool ei_send(uint16_t type, const uint8_t sender[20], const uint8_t receiver[20],
             const uint8_t *payload, uint16_t payload_length)
{
    ei_tx_t *tx = reserve_tx();
    if (!tx || !sender || !receiver || (payload_length && !payload) ||
        payload_length > EI_MAX_LEN - EI_HEADER_LEN ||
        tx_length(type) != EI_HEADER_LEN + payload_length)
        return false;
    tx->bytes[0] = 0xC0U;
    tx->bytes[1] = (uint8_t)type;
    tx->bytes[2] = (uint8_t)(type >> 8);
    memcpy(tx->bytes + 3, sender, 20);
    memcpy(tx->bytes + 23, receiver, 20);
    if (payload_length)
        memcpy(tx->bytes + EI_HEADER_LEN, payload, payload_length);
    start_tx(tx, (uint16_t)(EI_HEADER_LEN + payload_length));
    return true;
}

#if EI_PDI_BENCH
/* Annexure K 3.6-3.12. The bench has one example of each report.
 * Exercise only the application exchange, never grant operational readiness. */
#ifndef EI_PDI_TIMEOUT_MS
#define EI_PDI_TIMEOUT_MS 20000U
#endif
static const uint8_t local_id[20] = "TIVA_TEST_KAVACH";
static const uint8_t peer_id[20] = "PYTHON_EI_TEST";
static const uint8_t version = 1U;
/* Stored fixture checksum for the simulator, not a station configuration. */
static const uint8_t checksum[16] = {
    0x1c,0xbf,0x4d,0x91,0x02,0xa6,0xce,0x4a,
    0xc2,0x87,0x43,0x41,0x3f,0x30,0x93,0xf9
};
volatile ei_pdi_state_t ei_pdi_state;
volatile uint32_t ei_pdi_reports, ei_pdi_attempts;
volatile bool ei_pdi_restart;
static uint32_t started;
static bool version_ok, reports_done;

/* Called on complete telegrams only. Keep status reports in the application
 * queue, but consume handshake responses here so retries cannot fill it. */
static bool bench_receive(const uint8_t *p, uint16_t type)
{
    bool control = type == 0x25U || type == 0x22U || type == 0x26U;
    if (memcmp(p + 3, peer_id, 20) || memcmp(p + 23, local_id, 20)) {
        if (type >= 0x41U && type <= 0x45U) {
            ++ei_rx_errors;
            return true;
        }
        return control;
    }
    if (type == 0x25U && ei_pdi_state == PDI_VERSION) {
        if (p[43] != 1U || p[44] != version || p[45] != sizeof checksum ||
            memcmp(p + 46, checksum, sizeof checksum))
            ei_pdi_state = PDI_BAD_VERSION;
        else
            version_ok = true;
    } else if (type == 0x22U && ei_pdi_state == PDI_START) {
        ei_pdi_state = PDI_REPORTS;
    } else if (type == 0x26U && ei_pdi_state == PDI_REPORTS) {
        if (ei_pdi_reports != 0x1FU)
            ei_pdi_state = PDI_INCOMPLETE;
        else
            reports_done = true;
    } else if (type >= 0x41U && type <= 0x45U && ei_pdi_state == PDI_REPORTS) {
        if (count == EI_QUEUE_SIZE)
            ei_pdi_state = PDI_INCOMPLETE;
        else
            ei_pdi_reports |= 1U << (type - 0x41U);
    }
    return control;
}

static void bench_process(void)
{
    /* Scheduler runs after the CPU startup poll. One attempt per boot;
     * write ei_pdi_restart=true in CCS to repeat from a terminal state. */
    if (ei_pdi_state == PDI_IDLE || ei_pdi_state >= PDI_BENCH_DONE) {
        if (ei_tx_pending || (ei_pdi_state != PDI_IDLE && !ei_pdi_restart))
            return;
        ei_pdi_restart = false;
        version_ok = reports_done = false;
        ei_pdi_reports = 0U;
        started = system_ms;
        ++ei_pdi_attempts;
        ei_pdi_state = ei_send(0x24U, local_id, peer_id, &version, 1U)
                     ? PDI_VERSION : PDI_LINK_ERROR;
        return;
    }
    if (system_ms - started >= EI_PDI_TIMEOUT_MS) {
        ei_pdi_state = PDI_TIMEOUT;
        return;
    }
    if (bench_result == EI_SENDING)
        return;
    if (bench_result != EI_OK)
        ei_pdi_state = PDI_LINK_ERROR;
    else if (ei_pdi_state == PDI_VERSION && version_ok)
        ei_pdi_state = ei_send(0x21U, local_id, peer_id, NULL, 0U)
                     ? PDI_START : PDI_LINK_ERROR;
    else if (ei_pdi_state == PDI_REPORTS && reports_done)
        ei_pdi_state = ei_send(0x23U, local_id, peer_id, NULL, 0U)
                     ? PDI_COMPLETING : PDI_LINK_ERROR;
    else if (ei_pdi_state == PDI_COMPLETING)
        ei_pdi_state = PDI_BENCH_DONE;
}
#endif

volatile uint32_t ei_status_decoded;
volatile EiStationStorage EiStation;
volatile uint32_t ei_unknown_ids, ei_station_errors;

/* Wire identifiers are exactly 20 NUL-padded bytes. Never truncate a name
 * or guess a numeric ID from its spelling. Index order comes from STCF. */
static int station_slot(uint16_t type, const uint8_t *wire)
{
    uint16_t i, n;
    unsigned j;
    const volatile char *name;
    switch (type) {
    case 0x41U: n = EiStation.signalCount; break;
    case 0x42U: n = EiStation.pointCount; break;
    case 0x43U: n = EiStation.tvpCount; break;
    case 0x44U: n = EiStation.lxCount; break;
    case 0x45U: n = EiStation.ioCount; break;
    default: return -1;
    }
    for (i = 0; i < n; ++i) {
        switch (type) {
        case 0x41U: name = EiStation.signals[i].status.signalId; break;
        case 0x42U: name = EiStation.points[i].status.pointId; break;
        case 0x43U: name = EiStation.tvps[i].status.sectionId; break;
        case 0x44U: name = EiStation.crossings[i].status.crossingId; break;
        case 0x45U: name = EiStation.inputs[i].status.elementId; break;
        default: return -1;
        }
        for (j = 0; j < 20 && (uint8_t)name[j] == wire[j]; ++j) {}
        if (j == 20) return (int)i;
    }
    return -1;
}

static bool bind_name(uint16_t type, volatile char *dest, const char *name)
{
    uint8_t padded[20] = {0};
    size_t len = strlen(name);
    unsigned j;
    if (!len || len > sizeof padded) return false;
    memcpy(padded, name, len);
    if (station_slot(type, padded) >= 0) return false;
    for (j = 0; j < 20; ++j) dest[j] = (char)padded[j];
    return true;
}

static bool load_elements(void)
{
    uint16_t i, n;
    station_config_signal_t sig;
    station_config_point_t pt;
    station_config_track_t track;
    station_config_field_input_t input;
    if (station_config_get_signal_count(&n) != STATION_CONFIG_OK ||
        n > STATION_CONFIG_MAX_SIGNALS) return false;
    for (i = 0; i < n; ++i) {
        if (station_config_get_signal_by_index(i, &sig) != STATION_CONFIG_OK ||
            !bind_name(0x41U, EiStation.signals[i].status.signalId, sig.name))
            return false;
        EiStation.signals[i].id = sig.signal_id;
        ++EiStation.signalCount;
    }
    if (station_config_get_point_count(&n) != STATION_CONFIG_OK ||
        n > STATION_CONFIG_MAX_POINTS) return false;
    for (i = 0; i < n; ++i) {
        if (station_config_get_point_by_index(i, &pt) != STATION_CONFIG_OK ||
            !bind_name(0x42U, EiStation.points[i].status.pointId, pt.name))
            return false;
        EiStation.points[i].id = pt.point_id;
        ++EiStation.pointCount;
    }
    if (station_config_get_track_count(&n) != STATION_CONFIG_OK ||
        n > STATION_CONFIG_MAX_TRACKS) return false;
    for (i = 0; i < n; ++i) {
        if (station_config_get_track_by_index(i, &track) != STATION_CONFIG_OK ||
            !bind_name(0x43U, EiStation.tvps[i].status.sectionId, track.name))
            return false;
        EiStation.tvps[i].id = track.track_id;
        ++EiStation.tvpCount;
    }
    if (station_config_get_field_input_count(&n) != STATION_CONFIG_OK ||
        n > STATION_CONFIG_MAX_FIELD_INPUTS) return false;
    for (i = 0; i < n; ++i) {
        if (station_config_get_field_input_by_index(i, &input) != STATION_CONFIG_OK)
            return false;
        if (input.type == STATION_INPUT_TYPE_LC_GATE) {
            volatile EiLxSlot *lx = &EiStation.crossings[EiStation.lxCount];
            if (!bind_name(0x44U, lx->status.crossingId, input.name)) return false;
            lx->id = input.logical_id;
            ++EiStation.lxCount;
        } else if (input.type != STATION_INPUT_TYPE_SPARE) {
            volatile EiIoSlot *io = &EiStation.inputs[EiStation.ioCount];
            if (!bind_name(0x45U, io->status.elementId, input.name)) return false;
            io->id = input.logical_id;
            ++EiStation.ioCount;
        }
    }
    return true;
}

static void sync_station(void)
{
    static bool bound;
    station_config_header_t hdr;
    bool active = station_config_get_header(&hdr) == STATION_CONFIG_OK;
    if (!active && !bound) return;
    if (active && bound && EiStation.stationId == hdr.station_id &&
        EiStation.revision == hdr.revision) return;
    /* No queued reports or partial frames may cross station revisions. */
    head = count = 0U;
    previous_len = 0U;
    if (bound) {
        ei_tx_pending = 0U;
        ei_tx_state = EI_IDLE;
    }
    memset(streams, 0, sizeof streams);
    memset((void *)&EiStation, 0, sizeof EiStation);
    memset((void *)&SignalStatus, 0, sizeof SignalStatus);
    memset((void *)&PointStatus, 0, sizeof PointStatus);
    memset((void *)&TvpStatus, 0, sizeof TvpStatus);
    memset((void *)&LxStatus, 0, sizeof LxStatus);
    memset((void *)&IoStatus, 0, sizeof IoStatus);
#if EI_PDI_BENCH
    if (bound) {
        ei_pdi_state = PDI_LINK_ERROR;
        ei_pdi_reports = 0U;
    }
#endif
    bound = active;
    if (active) {
        EiStation.stationId = hdr.station_id;
        EiStation.revision = hdr.revision;
        EiStation.ready = load_elements();
        if (!EiStation.ready) ++ei_station_errors;
    }
}
static void process_status_queue(void);

static void finish_tx(ei_tx_state_t result)
{
#if EI_PDI_BENCH
    if (tx_queue[tx_head].bench) bench_result = result;
#endif
    if (result == EI_OK) ++ei_ack_ok;
    else ++ei_failed;
    tx_head = (tx_head + 1U) % EI_TX_DEPTH;
    ei_tx_state = --ei_tx_pending ? EI_SENDING : result;
}

static void retry_or_drop(ei_tx_t *tx)
{
    if (tx->retries >= EI_MAX_RETRIES) {
        finish_tx(EI_TIMEOUT);
        return;
    }
    ++ei_retries;
    ++tx->retries;
    tx->next = 0U;
    tx->active = false;
    ei_tx_state = EI_SENDING;
}

/* Only the head owns a timer. One fragment per 5 ms task invocation. */
void ei_can_process(void)
{
    uint8_t frame[8];
    ei_tx_t *tx;
    sync_station();
    process_status_queue();
#if EI_PDI_BENCH
    if (EiStation.ready) {
        bench_enqueue = true;
        bench_process();
        bench_enqueue = false;
    }
#endif
    if (!ei_tx_pending) return;
    tx = &tx_queue[tx_head];
    if (ei_tx_state == EI_WAIT_ACK) {
        if (system_ms - tx->since >= EI_ACK_MS) retry_or_drop(tx);
        return;
    }
    if (!tx->active) {
        tx->active = true;
        tx->since = system_ms;
    }
    frame[0] = (uint8_t)((tx->total << 4) | EI_TYPE);
    frame[1] = (uint8_t)((tx->next << 2) | (tx->total >> 4));
    memcpy(frame + 2, tx->bytes + tx->next * EI_FRAGMENT, EI_FRAGMENT);
    if (can_transmit_redundant(canMESSAGE_BOX28, frame) != 0U) {
        tx->since = system_ms;
        if (++tx->next == tx->total) ei_tx_state = EI_WAIT_ACK;
    } else if (system_ms - tx->since >= EI_FRAME_MS) {
        ++ei_frame_timeouts;
        retry_or_drop(tx);
    }
}

static void handle_ack(const uint8_t *f)
{
    uint16_t id = (uint16_t)(((uint16_t)f[0] << 8) | f[1]);
    if (ei_tx_state != EI_WAIT_ACK || id != can_get_local_tx_id(EI_TX_BASE_ID) ||
        f[2] != EI_TYPE || (f[4] | f[5] | f[6] | f[7])) {
        ++ei_ack_ignored;
        return;
    }
    switch (f[3]) {
    case 0:
#if EI_PDI_BENCH
        if (ei_test_skip_ack_rx) { --ei_test_skip_ack_rx; return; }
#endif
        finish_tx(EI_OK);
        break;
    case 1: finish_tx(EI_REJECTED); break;
    case 2: finish_tx(EI_INVALID); break;
    default: ++ei_ack_busy; break; /* leave timer running */
    }
}

static uint8_t publish(const ei_stream_t *s, can_source_t source)
{
    uint16_t padded = (uint16_t)(s->total * EI_FRAGMENT);
    uint16_t type = type_of(s->bytes);
    uint16_t length = rx_length(type);
    uint16_t i;
    ei_telegram_t *out;
    int slot = 0;

    /* No length field exists for variable Route Signal Status. Keep every
     * byte, including possible zero padding; never strip meaningful zeros. */
    if (type == 0x0002U)
        length = padded;
    if (length < EI_HEADER_LEN || length > padded || padded - length >= 6) {
        ei_rx_errors++;
        return 2U;
    }
    for (i = length; i < padded; ++i) {
        if (s->bytes[i] != 0U) {
            ei_rx_errors++;
            return 2U;
        }
    }
    /* No transaction ID on this link. Bound exact duplicate suppression
     * to one retry train; never refresh station age on a replay. */
    if (length == previous_len && system_ms - previous_ms < 500U &&
        !memcmp(previous, s->bytes, length)) {
        ++ei_duplicates;
        return 0U;
    }
    if (type >= 0x41U && type <= 0x45U) {
        if (!EiStation.ready) {
            ++ei_station_errors;
            return 2U;
        }
        slot = station_slot(type, s->bytes + EI_HEADER_LEN);
        if (slot < 0) {
            ++ei_unknown_ids;
            return 1U;
        }
    }
#if EI_PDI_BENCH
    if (memcmp(s->bytes + 3, peer_id, 20) || memcmp(s->bytes + 23, local_id, 20))
        return 1U;
    if (bench_receive(s->bytes, type))
        return 0U;
#endif
    if (count == EI_QUEUE_SIZE) {
        ei_rx_overruns++;
        return 3U;
    }
    out = &queue[(head + count) % EI_QUEUE_SIZE];
    out->type = type;
    out->length = length;
    out->length_exact = type != 0x0002U;
    out->source = source;
    out->station_slot = (uint16_t)slot;
    memcpy(out->bytes, s->bytes, length);
    ++count;
    ei_rx_count++;
    return 0U;
}

void ei_can_rx(const uint8_t frame[8], can_source_t source)
{
    uint8_t total, index;
    ei_stream_t *s;
    uint32_t now = system_ms;
    if (!frame || (source != CAN_SOURCE_1 && source != CAN_SOURCE_2))
        return;
    if (frame[0] == 0x02U) {
        handle_ack(frame);
        return;
    }
    sync_station();
    s = &streams[source];
    total = (uint8_t)((frame[0] >> 4) | ((frame[1] & 3U) << 4));
    index = frame[1] >> 2;
    if (index == 0U) {
        if (s->next != 0U)
            ei_rx_errors++;
        s->next = 0U;
        s->total = total;
    }
    if ((frame[0] & 15U) != EI_TYPE || total < 8U || index >= total ||
        total != s->total || index != s->next ||
        (index == 0U && frame[2] != 0x01U) ||
        (index != 0U && now - s->last >= EI_GAP_MS)) {
        s->next = 0U;
        ei_rx_errors++;
        return;
    }
    memcpy(s->bytes + index * EI_FRAGMENT, frame + 2, EI_FRAGMENT);
    s->last = now;
    if (++s->next == total) {
        uint8_t status;
        s->next = 0U;
        status = publish(s, source);
        if (status == 0U) {
            uint16_t len = rx_length(type_of(s->bytes));
            if (!len) len = (uint16_t)(total * EI_FRAGMENT);
            if (len != previous_len || system_ms - previous_ms >= 500U ||
                memcmp(previous, s->bytes, len)) {
                memcpy(previous, s->bytes, len);
                previous_len = len;
                previous_ms = system_ms;
            }
#if EI_PDI_BENCH
            if (ei_test_skip_ack_tx) { --ei_test_skip_ack_tx; return; }
#endif
        }
        send_cpu_universal_ack(EI_RX_ID, EI_TYPE, status);
        ++ei_ack_sent;
    }
}

/* Non-status messages retain their original CAN source. */
bool ei_receive(ei_telegram_t *out)
{
    if (!out || !count)
        return false;
    *out = queue[head];
    head = (head + 1U) % EI_QUEUE_SIZE;
    --count;
    return true;
}

volatile EiSignalStatus SignalStatus;
volatile EiPointStatus PointStatus;
volatile EiTvpStatus TvpStatus;
volatile EiLxStatus LxStatus;
volatile EiIoStatus IoStatus;

static uint16_t wordLE(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void identifier(volatile char *id, const uint8_t *p)
{
    unsigned i;
    for(i=0; i<20; ++i)
        id[i] = (char)p[i];
    id[20] = 0;
}

/* Bytes 63..67. LX uses both bytes 63..64 per description and next offset. */
static void groupFields(volatile EiGroup *g, const uint8_t *p)
{
    g->groupNumber = wordLE(p+20);
    g->subGroupNumber = wordLE(p+22);
    g->esi = (EiEsi)p[24];
    g->current = p[24] == EI_ESI_AVAILABLE;
}

static void signalVector(const uint8_t *v)
{
    unsigned i;
    uint8_t direction = v[4];
    for(i=0; i<6; ++i)
        SignalStatus.vector[i] = v[i];
    SignalStatus.aspect = EI_ASPECT_UNLISTED;
    SignalStatus.indication = EI_ROUTE_UNLISTED;
    SignalStatus.junctionPosition = 0;
    SignalStatus.stencilCode = 0;
    if(direction == 0)
    {
        SignalStatus.indication = EI_NO_INDICATION;
        switch(v[0])
        {
        case 0x01: SignalStatus.aspect = EI_RED; break;
        case 0x07: SignalStatus.aspect = EI_YELLOW; break;
        case 0x28: SignalStatus.aspect = EI_DOUBLE_YELLOW; break;
        case 0x04: SignalStatus.aspect = EI_GREEN; break;
        case 0x41: SignalStatus.aspect = EI_RED_CALLING_ON_OFF; break;
        case 0x58: SignalStatus.aspect = EI_SEMI_AUTOMATIC; break;
        case 0x59: SignalStatus.aspect = EI_FLASHING_ATP; break;
        default: break;
        }
    }
    else if((v[0] == 7 && direction <= 6) ||
            (v[0] == 0x28 && (direction == 1 || direction == 4)))
    {
        SignalStatus.aspect = v[0] == 7 ? EI_YELLOW : EI_DOUBLE_YELLOW;
        SignalStatus.indication = direction <= 3 ? EI_JUNCTION_LEFT : EI_JUNCTION_RIGHT;
        SignalStatus.junctionPosition = direction;
    }
    else if(v[0] == 7 && direction >= 0x41 && direction <= 0x5A)
    {
        /* p.17 lists 1..32 but only defines wire codes A..Z. */
        SignalStatus.aspect = EI_YELLOW;
        SignalStatus.indication = EI_STENCIL;
        SignalStatus.stencilCode = direction;
    }
}

/* publish() already checked protocol, exact telegram size and padding. */
static void decode_status(const ei_telegram_t *msg)
{
    const uint8_t *p = msg->bytes + EI_HEADER_LEN;
    uint16_t index = msg->station_slot;
    uint32_t updates;
    switch (msg->type)
    {
    case 0x41U:
        identifier(SignalStatus.signalId, p);
        groupFields(&SignalStatus.group, p);
        signalVector(p+25);
        SignalStatus.intentionallyDark = (EiDark)p[31];
        SignalStatus.vSignalReserved = p[32];
        SignalStatus.vTbvReserved = p[33];
        SignalStatus.overlap = (EiOverlap)wordLE(p+34);
        SignalStatus.routeEntry = (EiRouteUse)p[36];
        SignalStatus.routeExit = (EiRouteUse)p[37];
        SignalStatus.stopInAdvance = (EiStop)p[38];
        SignalStatus.stopInRear = (EiStop)p[39];
        SignalStatus.updates++;
        updates = EiStation.signals[index].status.updates + 1U;
        EiStation.signals[index].status = SignalStatus;
        EiStation.signals[index].status.updates = updates;
        EiStation.signals[index].lastMs = system_ms;
        break;
    case 0x42U:
        identifier(PointStatus.pointId, p);
        groupFields(&PointStatus.group, p);
        PointStatus.position = (EiPosition)p[25];
        PointStatus.requestedPosition = (EiRequest)p[26];
        PointStatus.updates++;
        updates = EiStation.points[index].status.updates + 1U;
        EiStation.points[index].status = PointStatus;
        EiStation.points[index].status.updates = updates;
        EiStation.points[index].lastMs = system_ms;
        break;
    case 0x43U:
        identifier(TvpStatus.sectionId, p);
        TvpStatus.status = (EiTvp)p[20];
        TvpStatus.updates++;
        updates = EiStation.tvps[index].status.updates + 1U;
        EiStation.tvps[index].status = TvpStatus;
        EiStation.tvps[index].status.updates = updates;
        EiStation.tvps[index].lastMs = system_ms;
        break;
    case 0x44U:
        identifier(LxStatus.crossingId, p);
        groupFields(&LxStatus.group, p);
        LxStatus.status = (EiLx)p[25];
        LxStatus.updates++;
        updates = EiStation.crossings[index].status.updates + 1U;
        EiStation.crossings[index].status = LxStatus;
        EiStation.crossings[index].status.updates = updates;
        EiStation.crossings[index].lastMs = system_ms;
        break;
    case 0x45U:
        identifier(IoStatus.elementId, p);
        groupFields(&IoStatus.group, p);
        IoStatus.status = (EiRelay)p[25];
        IoStatus.updates++;
        updates = EiStation.inputs[index].status.updates + 1U;
        EiStation.inputs[index].status = IoStatus;
        EiStation.inputs[index].status.updates = updates;
        EiStation.inputs[index].lastMs = system_ms;
        break;
    default: return;
    }
    ++ei_status_decoded;
}

/* Foreground only. Drain all pending status reports once per 5 ms tick.
 * Compact the ring in FIFO order, retaining other messages for ei_receive. */
static void process_status_queue(void)
{
    unsigned i, kept = 0U;
    for (i = 0U; i < count; ++i) {
        ei_telegram_t *msg = &queue[(head + i) % EI_QUEUE_SIZE];
        if (msg->type >= 0x41U && msg->type <= 0x45U) {
            decode_status(msg);
        } else {
            if (kept != i)
                queue[(head + kept) % EI_QUEUE_SIZE] = *msg;
            ++kept;
        }
    }
    count = kept;
}
