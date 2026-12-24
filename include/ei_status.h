#ifndef EI_STATUS_H
#define EI_STATUS_H
#include <stdint.h>
#include <stdbool.h>
#include "station_config.h"

/* Annexure K 4.3-4.5. Debug snapshots, not interlocking decisions.
 * Each type retains the most recent element, not a database of all IDs.
 * Check updates and current before interpreting a status. */
typedef enum { EI_ESI_AVAILABLE=1, EI_ESI_UNAVAILABLE=2 } EiEsi;
typedef enum { EI_POINT_REVERSE=1, EI_POINT_NORMAL=2, EI_POINT_NOT_DETECTED=3,
               EI_POINT_UNKNOWN=254 } EiPosition;
typedef enum { EI_REQUEST_REVERSE=1, EI_REQUEST_NORMAL=2, EI_NO_REQUEST=3,
               EI_REQUEST_NA=255 } EiRequest;
typedef enum { EI_TVP_OCCUPIED=1, EI_TVP_VACANT=2, EI_TVP_FAILED=3, EI_TVP_UNKNOWN=254 } EiTvp;
typedef enum { EI_LX_OPEN=1, EI_LX_CLOSED_LOCKED=2, EI_LX_UNKNOWN=254 } EiLx;
typedef enum { EI_RELAY_DROPPED=1, EI_RELAY_PICKED_UP=2, EI_RELAY_UNKNOWN=254 } EiRelay;
typedef enum { EI_ASPECT_UNLISTED, EI_RED, EI_YELLOW, EI_DOUBLE_YELLOW, EI_GREEN,
               EI_RED_CALLING_ON_OFF, EI_SEMI_AUTOMATIC, EI_FLASHING_ATP } EiAspect;
typedef enum { EI_ROUTE_UNLISTED, EI_NO_INDICATION, EI_JUNCTION_LEFT,
               EI_JUNCTION_RIGHT, EI_STENCIL } EiIndication;
typedef enum { EI_OVERLAP_LT_120M=0x8000, EI_OVERLAP_120M, EI_OVERLAP_180M,
               EI_OVERLAP_400M, EI_OVERLAP_UNDEFINED=0xFFFE } EiOverlap;
typedef enum { EI_DARK_NO=1, EI_DARK_YES=2, EI_DARK_NA=255 } EiDark;
typedef enum { EI_ROUTE_USED=1, EI_ROUTE_UNUSED=2, EI_ROUTE_NA=255 } EiRouteUse;
typedef enum { EI_NO_STOP=1, EI_OPERATOR_STOP, EI_FAULT_LOW, EI_FAULT_MEDIUM, EI_FAULT_HIGH,
               EI_STOP_OTHER=254, EI_STOP_NA=255 } EiStop;

typedef struct {
    uint16_t groupNumber, subGroupNumber;
    EiEsi esi;
    bool current;
} EiGroup;

typedef struct {
    char signalId[21];
    EiGroup group;
    uint8_t vector[6];
    EiAspect aspect;
    EiIndication indication;
    uint8_t junctionPosition, stencilCode;
    EiDark intentionallyDark;
    uint8_t vSignalReserved, vTbvReserved;
    EiOverlap overlap;
    EiRouteUse routeEntry, routeExit;
    EiStop stopInAdvance, stopInRear;
    uint32_t updates;
} EiSignalStatus;

typedef struct {
    char pointId[21];
    EiGroup group;
    EiPosition position;
    EiRequest requestedPosition;
    uint32_t updates;
} EiPointStatus;

typedef struct {
    char sectionId[21];
    EiTvp status;
    uint32_t updates;
} EiTvpStatus;

typedef struct {
    char crossingId[21];
    EiGroup group;
    EiLx status;
    uint32_t updates;
} EiLxStatus;

typedef struct {
    char elementId[21];
    EiGroup group;
    EiRelay status;
    uint32_t updates;
} EiIoStatus;

extern volatile EiSignalStatus SignalStatus;
extern volatile EiPointStatus PointStatus;
extern volatile EiTvpStatus TvpStatus;
extern volatile EiLxStatus LxStatus;
extern volatile EiIoStatus IoStatus;
extern volatile uint32_t ei_status_decoded;

/* Active station configuration order; LX and IO are filtered field inputs.
 * updates == 0 means no report. lastMs is the CPU tick, not a safety timeout. */
typedef struct {
    uint16_t id;
    uint32_t lastMs;
    EiSignalStatus status;
} EiSignalSlot;
typedef struct {
    uint16_t id;
    uint32_t lastMs;
    EiPointStatus status;
} EiPointSlot;
typedef struct {
    uint16_t id;
    uint32_t lastMs;
    EiTvpStatus status;
} EiTvpSlot;
typedef struct {
    uint16_t id;
    uint32_t lastMs;
    EiLxStatus status;
} EiLxSlot;
typedef struct {
    uint16_t id;
    uint32_t lastMs;
    EiIoStatus status;
} EiIoSlot;

typedef struct {
    uint32_t revision;
    uint16_t stationId;
    bool ready;
    uint16_t signalCount, pointCount, tvpCount, lxCount, ioCount;
    EiSignalSlot signals[STATION_CONFIG_MAX_SIGNALS];
    EiPointSlot points[STATION_CONFIG_MAX_POINTS];
    EiTvpSlot tvps[STATION_CONFIG_MAX_TRACKS];
    EiLxSlot crossings[STATION_CONFIG_MAX_FIELD_INPUTS];
    EiIoSlot inputs[STATION_CONFIG_MAX_FIELD_INPUTS];
} EiStationStorage;
extern volatile EiStationStorage EiStation;
extern volatile uint32_t ei_unknown_ids, ei_station_errors;
#endif
