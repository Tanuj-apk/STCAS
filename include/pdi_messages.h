#ifndef PDI_MESSAGES_H
#define PDI_MESSAGES_H

#include <stdint.h>
#include <stdbool.h>

#define PDI_MAX_TELEGRAM_LEN     1024u
#define PDI_HEADER_LEN           45u

#define PDI_SENDER_ID_LEN        20u
#define PDI_RECEIVER_ID_LEN      20u
#define PDI_MAC_CODE_LEN         4u

#define PDI_LOCO_TO_STN_PKT_LEN  21u

#define PDI_RRI_MAX_PAYLOAD      900u
#define PDI_FIELD_ELEM_MAX_BYTES 128u

#define PDI_VERSION_CHECK_CMD_LEN           48u
#define PDI_VERSION_CHECK_LEN               53u
#define PDI_HEART_BEAT_LEN                  54u
#define PDI_TRAIN_HANDOVER_REQ_LEN          80u
#define PDI_TRAIN_RRI_FIXED_LEN             60u
#define PDI_TRAIN_TAKEN_OVER_LEN            59u
#define PDI_TRAIN_HANDOVER_CANCEL_LEN       59u
#define PDI_TRAIN_LENGTH_INFO_LEN           64u
#define PDI_TRAIN_LENGTH_ACK_LEN            60u
#define PDI_TSL_ROUTE_REQ_LEN               60u
#define PDI_TSL_INFO_LEN                    60u
#define PDI_FIELD_ELEM_STATUS_REQ_LEN       54u
#define PDI_FIELD_ELEM_STATUS_FIXED_LEN     56u
#define PDI_TRAIN_HANDOVER_CANCEL_ACK_LEN   59u

#pragma pack(push,1)

// Message type value
typedef enum
{
    MSG_CMD_PDI_VERSION_CHECK        = 0x0101,
    MSG_PDI_VERSION_CHECK            = 0x0102,
    MSG_HEART_BEAT                   = 0x0103,
    MSG_TRAIN_HANDOVER_REQUEST       = 0x0104,
    MSG_TRAIN_RRI                    = 0x0105,
    MSG_TRAIN_TAKEN_OVER             = 0x0106,
    MSG_TRAIN_HANDOVER_CANCELLATION  = 0x0107,
    MSG_TRAIN_LENGTH_INFORMATION     = 0x0108,
    MSG_TRAIN_LENGTH_ACK             = 0x0109,
    MSG_TSL_ROUTE_REQUEST            = 0x010A,
    MSG_TSL_INFORMATION              = 0x010B,
    MSG_FIELD_ELEMENTS_STATUS_REQ    = 0x010C,
    MSG_FIELD_ELEMENTS_STATUS        = 0x010D,
    MSG_TRAIN_HANDOVER_CANCEL_ACK    = 0x010E
} PDI_MessageType_t;

// Common telegram header
typedef struct
{
    uint8_t  specificProtocol;
    uint16_t messageType;
    uint8_t  senderId[PDI_SENDER_ID_LEN];
    uint8_t  receiverId[PDI_RECEIVER_ID_LEN];
    uint16_t messageLength;
} PDI_Header_t;

// Command "PDI-Version check" (Primary -> Secondary), Type 0x0101
typedef struct
{
    PDI_Header_t hdr;
    uint8_t  pdiVersionPrimary;
    uint16_t primaryRandomNumberRp;
} PDI_VersionCheckCmd_t;

// Message "PDI-Version check" (Secondary -> Primary), Type 0x0102
typedef struct
{
    PDI_Header_t hdr;
    uint8_t  resultPdiVersionCheck;
    uint8_t  pdiVersionSecondary;
    uint16_t secondaryRandomNumberRs;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_VersionCheck_t;

// Message "Heart Beat", Type 0x0103
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_HeartBeat_t;


// Message "Train Handover Request", Type 0x0104
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint8_t  maFromBorderTagSections;
    uint16_t distToBorderTag;
    uint8_t  locoToStationPacket[PDI_LOCO_TO_STN_PKT_LEN];
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainHandoverReq_t;

// Message "Train RRI Information", Type 0x0105
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfid;
    uint8_t  refProfileId;
    uint32_t onboardKavachId;
    uint8_t  payload[PDI_RRI_MAX_PAYLOAD];
    uint16_t payloadLen;           /* bytes used in payload[], max PDI_RRI_MAX_PAYLOAD */
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainRRI_t;

// Message "Train Taken Over", Type 0x0106
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainTakenOver_t;

// Message "Train Hand Over Cancellation", Type 0x0107
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainHandoverCancel_t;

// Message "Train Length Information", Type 0x0108
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint8_t  trainLengthInfoStatus;
    uint32_t trainLengthMeasurementFrame;
    uint8_t  trainLengthMeasurementFrameOffset;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainLengthInfo_t;

// Message "Train Length Acknowledgement", Type 0x0109
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint8_t  trainLengthInformation;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainLengthAck_t;

// Message "TSL Request", Type 0x010A
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint16_t  tslRouteId;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TslRouteReq_t;

// Message "TSL Authority", Type 0x010B
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint8_t  tslRouteRequestReply;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TslInfo_t;

// Message "Field Elements Status Request", Type 0x010C
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_FieldElemStatusReq_t;

// Message "Field Elements Status", Type 0x010D
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t totalFieldElements;
    uint8_t  fieldElementsData[PDI_FIELD_ELEM_MAX_BYTES];
    uint16_t fieldElementsLen;     /* bytes used in fieldElementsData[], max PDI_FIELD_ELEM_MAX_BYTES */
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_FieldElemStatus_t;

//Message "Train Hand Over Cancellation Acknowledgement", Type 0x010E
typedef struct
{
    PDI_Header_t hdr;
    uint32_t frameNumber;
    uint16_t seqNumber;
    uint16_t borderRfidTag;
    uint32_t onboardKavachId;
    uint8_t  macCode[PDI_MAC_CODE_LEN];
} PDI_TrainHandoverCancelAck_t;


// Container: one message at a time, tagged union to save RAM
typedef struct
{
    PDI_MessageType_t msgType;

    PDI_VersionCheckCmd_t         versionCheckCmd;          /* 0x0101 */
    PDI_VersionCheck_t            versionCheck;             /* 0x0102 */
    PDI_HeartBeat_t                heartBeat;               /* 0x0103 */
    PDI_TrainHandoverReq_t         trainHandoverReq;        /* 0x0104 */
    PDI_TrainRRI_t                  trainRRI;               /* 0x0105 */
    PDI_TrainTakenOver_t            trainTakenOver;         /* 0x0106 */
    PDI_TrainHandoverCancel_t       trainHandoverCancel;    /* 0x0107 */
    PDI_TrainLengthInfo_t           trainLengthInfo;        /* 0x0108 */
    PDI_TrainLengthAck_t            trainLengthAck;         /* 0x0109 */
    PDI_TslRouteReq_t               tslRouteReq;            /* 0x010A */
    PDI_TslInfo_t                    tslInfo;               /* 0x010B */
    PDI_FieldElemStatusReq_t        fieldElemStatusReq;     /* 0x010C */
    PDI_FieldElemStatus_t           fieldElemStatus;        /* 0x010D */
    PDI_TrainHandoverCancelAck_t    trainHandoverCancelAck; /* 0x010E */

} PDI_Message_t;

extern PDI_Message_t PDI_Message;

#pragma pack(pop)

bool ParsePdiMessage(const char *buf, uint32_t len, PDI_Message_t *out);
uint32_t BuildPdiMessage(uint8_t *tx, const PDI_Message_t *msg);

#endif
