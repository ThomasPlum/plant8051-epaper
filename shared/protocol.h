#ifndef PLANT_PROTOCOL_H
#define PLANT_PROTOCOL_H
#include <stdint.h>
#if defined(__SDCC) && defined(PLANT_TX_ONLY)
#define PROTO_MEM __xdata
#else
#define PROTO_MEM
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define PLANT_PAYLOAD_SIZE 52u
#define PLANT_FRAME_SIZE 61u
#define PLANT_PROTOCOL_VERSION 1u
#define PLANT_PACKET_SNAPSHOT 1u
#define PLANT_PACKET_EVENT 2u
#define PLANT_PACKET_PAGE 3u
#define PLANT_PACKET_ROW 4u
enum { SCREEN_IDLE=1, SCREEN_RUNNING, SCREEN_ALERT, SCREEN_APPROVE, SCREEN_USER,
 SCREEN_MENU, SCREEN_HISTORY, SCREEN_CARDS, SCREEN_ADD, SCREEN_DELETE,
 SCREEN_SETTINGS, SCREEN_PAUSED, SCREEN_OFFLINE, SCREEN_BOOT, SCREEN_CLASS,
 SCREEN_CARD_HISTORY, SCREEN_FORCE, SCREEN_LOW_APPROVE, SCREEN_RESULT, SCREEN_PARAMS, SCREEN_COUNT };
/* Public parameter numbers are these zero-based indices plus one. On the wire
 * quota is in 10 s units, flags share byte 7, idle is LE at bytes 10..11. */
enum { PAR_QUOTA, PAR_MAX, PAR_MIN, PAR_WET, PAR_SCHED, PAR_LOW, PAR_RECOVER,
       PAR_FORCE, PAR_APPROVAL, PAR_CHOICE, PAR_IDLE, PAR_TOUCH, PAR_GAP, PAR_COUNT };
#define PAR_DEFAULTS {12,30,3,65,40,20,25,3,15,30,60,0,0}
#define PAR_FORCE_BIT 1u
#define PAR_TOUCH_BIT 2u
uint16_t protocol_param_value(const uint8_t PROTO_MEM *raw,uint8_t index);
/* Non-UID events use the last spare UID byte for elapsed bit 16. */
#define PE_MS_HIGH (PE_UID+9)
uint32_t protocol_event_ms(const uint8_t PROTO_MEM *event);
/* Page header payload offsets. Rows share screen/part, then index and row data. */
enum { PG_SCREEN, PG_PART, PG_SELECTION, PG_DETAIL, PG_ITEM, PG_EDIT, PG_VALUE,
 PG_ACTOR=8, PG_ROLE=10, PG_MODE, PG_REASON, PG_SECONDS, PG_WAIT, PG_SMART,
 PG_USED=16, PG_LIMIT=20, PG_CARDS=22, PG_CARD_MAX, PG_LOGS, PG_LOG_MAX=26,
 PG_DATA=28 };
/* SCREEN_SETTINGS replaces bytes 16..45 with the whole draft: clock (year LE,
 * month, day, hour, minute, second), count, small, large, three slots (minute
 * LE, seconds), soil dry/wet raw and tank empty/full mm (LE), smart target %,
 * smart seconds-per-% x10, and the fault reason saved when the menu opened. */
enum { SET_CLOCK=16, SET_COUNT=23, SET_SMALL, SET_LARGE, SET_SLOTS, SET_DRY=35,
 SET_WET=37, SET_EMPTY=39, SET_FULL=41, SET_TARGET=43, SET_TENTHS, SET_FAULT };
enum { LIST_CLASS=28, LIST_PAGE, LIST_PAGES=31, LIST_FOCUS=33, LIST_ROWS };
enum { ROW_DATA=2, CARD_ROW_ID=0, CARD_ROW_ROLE=2, CARD_ROW_UID=3,
       CARD_ROW_MONTH=5, CARD_ROW_DAY=6, CARD_ROW_BYTES=7 };
void protocol_list_header(uint8_t PROTO_MEM *payload,uint8_t category,uint16_t count,uint16_t focus);
void protocol_page_build(uint8_t PROTO_MEM *frame,uint16_t seq,const uint8_t PROTO_MEM *payload);
const uint8_t PROTO_MEM *protocol_page_parse(const uint8_t PROTO_MEM *frame);
#define EVENT_BYTES 29u
/* Receiver workspace. Consume/publish only when protocol_page_receive returns 1.
 * Zero-initialize on connection or reset. The caller owns the last published view. */
typedef struct {
 uint8_t header[PLANT_PAYLOAD_SIZE], rows[5][EVENT_BYTES], received, expected;
 uint16_t sequence;
} protocol_page_set_t;
uint8_t protocol_page_receive(protocol_page_set_t *set,const uint8_t *frame);
#define TIME_UNKNOWN 0xffffffffUL
/* First 29 bytes form the expanded event summary. */
enum { PE_SEQ=0, PE_RTC=4, PE_ACTOR=8, PE_TARGET=10, PE_ROLE=12,
       PE_CODE=13, PE_REASON=14, PE_MODE=15, PE_MS=16, PE_UID_LEN=18,
       PE_UID=19, PE_LAST_RTC=29, PE_LAST_CARD=33, PE_LAST_SOURCE=35,
       PE_LAST_MODE=36, PE_SOURCE=37 };
enum { EV_NONE, EV_WATER, EV_DENIED, EV_UNKNOWN, EV_ADD, EV_DELETE, EV_PAUSE, EV_STOP, EV_FORCE, EV_ROLE, EV_PARAM };
enum { MODE_NONE, MODE_SCHEDULE, MODE_SMALL, MODE_LARGE, MODE_TOUCH, MODE_CUSTOM, MODE_SMART, MODE_FORCE };
enum { ORIGIN_NONE, ORIGIN_CLOCK, ORIGIN_CARD, ORIGIN_TOUCH };
uint8_t protocol_origin(uint8_t mode);
uint16_t protocol_crc_byte(uint16_t crc,uint8_t byte);
void protocol_event_build(uint8_t PROTO_MEM *out,uint16_t seq,const uint8_t PROTO_MEM *payload);
/* Validates type 2, then exposes its little-endian payload. */
const uint8_t PROTO_MEM *protocol_event_parse(const uint8_t PROTO_MEM *frame);
enum { PLANT_STATE_BOOT=0, PLANT_STATE_IDLE, PLANT_STATE_CONFIG,
 PLANT_STATE_CHECK, PLANT_STATE_WAIT_ADMIN, PLANT_STATE_WAIT_TOUCH,
 PLANT_STATE_RESERVE, PLANT_STATE_RUNNING, PLANT_STATE_SETTLE, PLANT_STATE_FAULT };
enum { PLANT_REASON_NONE=0, PLANT_REASON_SOIL_WET, PLANT_REASON_DAY_LIMIT,
 PLANT_REASON_LOW_WATER, PLANT_REASON_SOIL_FAIL, PLANT_REASON_TANK_FAIL,
 PLANT_REASON_RTC_FAIL, PLANT_REASON_EEPROM_FAIL, PLANT_REASON_UNKNOWN_CARD,
 PLANT_REASON_ADMIN_TIMEOUT, PLANT_REASON_USER_STOP, PLANT_REASON_SCHEDULE_PAUSED,
 PLANT_REASON_NOT_CALIBRATED, PLANT_REASON_HARDWARE, PLANT_REASON_INVALID_INPUT, PLANT_REASON_INTERVAL };
enum { PLANT_SOURCE_NONE=0, PLANT_SOURCE_SCHEDULE, PLANT_SOURCE_SMALL,
 PLANT_SOURCE_LARGE, PLANT_SOURCE_TOUCH };
enum { PLANT_CARD_UNKNOWN=0, PLANT_CARD_SMALL, PLANT_CARD_LARGE,
 PLANT_CARD_PAUSE, PLANT_CARD_ADMIN };
enum { PLANT_FLAG_PUMP=1, PLANT_FLAG_PAUSED=2, PLANT_FLAG_AUTHORIZED=4, PLANT_FLAG_TIME_X4=8 };
enum { PLANT_VALID_RTC=1, PLANT_VALID_SOIL=2, PLANT_VALID_TANK=4,
 PLANT_VALID_DHT=8, PLANT_VALID_LIGHT=16 };
enum { PLANT_LIGHT_UNKNOWN=0, PLANT_LIGHT_DARK=1, PLANT_LIGHT_BRIGHT=2 };
enum { PP_RTC=0, PP_STATE=4, PP_REASON=5, PP_FLAGS=6, PP_SOURCE=7,
 PP_SOIL=8, PP_TANK=9, PP_TEMP10=10, PP_HUMIDITY=12, PP_LIGHT=13,
 PP_DAY_MS=14, PP_RUN_MS=18, PP_TARGET_MS=20, PP_LAST_WATER=22,
 PP_SCHEDULE_COUNT=26, PP_SCHEDULES=27, PP_HANDLED=36, PP_UI_STEP=37,
 PP_UI_VALUE=38, PP_SOIL_RAW=40, PP_DISTANCE_MM=42, PP_VALIDITY=44,
 PP_CARD=45, PP_REMAINING_MS=46, PP_UPTIME_MS=48 };
#if defined(__SDCC_mcs51) && defined(PLANT_TX_ONLY)
/* SDCC/mcs51 has byte alignment and little-endian integers even at odd
 * XRAM addresses. Keep the payload pointer in DPTR across adjacent bytes. */
#define protocol_get_u16(p) (*(const __xdata uint16_t *)(p))
#define protocol_get_u32(p) (*(const __xdata uint32_t *)(p))
#define protocol_put_u16(p,v) ((void)(*(__xdata uint16_t *)(p)=(uint16_t)(v)))
#define protocol_put_u32(p,v) ((void)(*(__xdata uint32_t *)(p)=(uint32_t)(v)))
#else
uint16_t protocol_get_u16(const uint8_t PROTO_MEM *p);
uint32_t protocol_get_u32(const uint8_t PROTO_MEM *p);
void protocol_put_u16(uint8_t PROTO_MEM *p,uint16_t v);
void protocol_put_u32(uint8_t PROTO_MEM *p,uint32_t v);
#endif
uint16_t protocol_crc16(const uint8_t PROTO_MEM *data,uint16_t len);
#ifdef PLANT_CONTROLLER
void protocol_finish_frame(uint8_t PROTO_MEM *out,uint16_t seq,uint8_t type);
#endif
void protocol_build(uint8_t PROTO_MEM *out,uint16_t seq,const uint8_t PROTO_MEM *payload);
uint8_t protocol_payload_valid(const uint8_t PROTO_MEM *payload);
uint8_t protocol_validate(const uint8_t PROTO_MEM *frame);
#ifdef __cplusplus
}
#endif
#endif
