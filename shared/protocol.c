#include "protocol.h"
#ifndef protocol_get_u16
uint16_t protocol_get_u16(const uint8_t PROTO_MEM *p) {
 return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
uint32_t protocol_get_u32(const uint8_t PROTO_MEM *p) {
 return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
        ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
void protocol_put_u16(uint8_t PROTO_MEM *p,uint16_t v) {
 p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
}
void protocol_put_u32(uint8_t PROTO_MEM *p,uint32_t v) {
 p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
 p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
#endif
uint16_t protocol_param_value(const uint8_t PROTO_MEM *p,uint8_t index){
 switch(index){
 case PAR_QUOTA:return p[0]*10u;
 case PAR_FORCE:return p[PAR_FORCE]&PAR_FORCE_BIT;
 case PAR_TOUCH:return (p[PAR_FORCE]&PAR_TOUCH_BIT)!=0;
 case PAR_IDLE:return protocol_get_u16(p+PAR_IDLE);
 default:return p[index];
 }
}
uint32_t protocol_event_ms(const uint8_t PROTO_MEM *e){
 return protocol_get_u16(e+PE_MS)+(!e[PE_UID_LEN] && e[PE_CODE]!=EV_UNKNOWN && e[PE_MS_HIGH]==1?65536UL:0);
}
uint16_t protocol_crc16(const uint8_t PROTO_MEM *data,uint16_t len) {
 uint16_t crc=0xffffu;
 while(len--)crc=protocol_crc_byte(crc,*data++);
 return crc;
}
uint16_t protocol_crc_byte(uint16_t crc,uint8_t byte){
 /* Two table lookups keep a history-page read bounded on the 8051. */
 static const uint16_t nibble[16]={
  0x0000,0x1021,0x2042,0x3063,0x4084,0x50a5,0x60c6,0x70e7,
  0x8108,0x9129,0xa14a,0xb16b,0xc18c,0xd1ad,0xe1ce,0xf1ef
 };
 uint8_t index=(uint8_t)(crc>>12)^(byte>>4);
 crc=(uint16_t)(crc<<4)^nibble[index];
 index=(uint8_t)(crc>>12)^(byte&15u);
 return (uint16_t)(crc<<4)^nibble[index];
}
uint8_t protocol_origin(uint8_t mode){
 if(mode==MODE_NONE)return ORIGIN_NONE;
 if(mode==MODE_TOUCH)return ORIGIN_TOUCH;
 return mode==MODE_SCHEDULE?ORIGIN_CLOCK:ORIGIN_CARD;
}
#ifdef PLANT_CONTROLLER
/* The controller writes the payload directly into its sole UART frame. */
void protocol_finish_frame(uint8_t PROTO_MEM *out,uint16_t seq,uint8_t type) {
#else
static void build(uint8_t PROTO_MEM *out,uint16_t seq,const uint8_t PROTO_MEM *payload,uint8_t type) {
 uint8_t i;
#endif
 out[0]=0xa5; out[1]=0x5a; out[2]=PLANT_PROTOCOL_VERSION;
 out[3]=type; out[4]=PLANT_PAYLOAD_SIZE;
 protocol_put_u16(out+5,seq);
#ifndef PLANT_CONTROLLER
 for(i=0;i<PLANT_PAYLOAD_SIZE;i++) out[7+i]=payload[i];
#endif
 protocol_put_u16(out+59,protocol_crc16(out+2,57));
}
#ifndef PLANT_CONTROLLER
void protocol_build(uint8_t PROTO_MEM *out,uint16_t seq,const uint8_t PROTO_MEM *payload){
 build(out,seq,payload,PLANT_PACKET_SNAPSHOT);
}
void protocol_event_build(uint8_t PROTO_MEM *out,uint16_t seq,const uint8_t PROTO_MEM *payload){
 build(out,seq,payload,PLANT_PACKET_EVENT);
}
#endif
void protocol_list_header(uint8_t PROTO_MEM *p,uint8_t category,uint16_t count,uint16_t focus){
 uint16_t first=focus-focus%5u;
 p[LIST_CLASS]=category;
 protocol_put_u16(p+LIST_PAGE,first/5u+1u);
 protocol_put_u16(p+LIST_PAGES,count?(count+4u)/5u:1);
 p[LIST_FOCUS]=focus%5u;
 p[LIST_ROWS]=first>=count?0:count-first>5?5:count-first;
}
#ifndef PLANT_CONTROLLER
void protocol_page_build(uint8_t PROTO_MEM *f,uint16_t seq,const uint8_t PROTO_MEM *p){
 build(f,seq,p,p[PG_PART]?PLANT_PACKET_ROW:PLANT_PACKET_PAGE);
}
#endif
/* The controller has a transmit-only UART link. Host and receiver builds
 * include both validators. */
#ifndef PLANT_TX_ONLY
const uint8_t PROTO_MEM *protocol_page_parse(const uint8_t PROTO_MEM *f){
 const uint8_t *p=f+7;
 if(f[0]!=0xa5 || f[1]!=0x5a || f[2]!=PLANT_PROTOCOL_VERSION || f[4]!=PLANT_PAYLOAD_SIZE ||
    protocol_get_u16(f+59)!=protocol_crc16(f+2,57) || !p[0] || p[0]>=SCREEN_COUNT)return 0;
 if(p[PG_PART]){
  if(f[3]!=PLANT_PACKET_ROW || p[PG_PART]>5 ||
     (p[0]!=SCREEN_CARDS && p[0]!=SCREEN_HISTORY && p[0]!=SCREEN_CARD_HISTORY))return 0;
  if(p[0]==SCREEN_CARDS){
   if(p[ROW_DATA+CARD_ROW_ROLE]>5 || p[ROW_DATA+CARD_ROW_MONTH]>12 ||
      p[ROW_DATA+CARD_ROW_DAY]>31)return 0;
  }else{
   const uint8_t *e=p+ROW_DATA;
   uint8_t n=e[PE_UID_LEN];
   if(e[PE_CODE]>EV_PARAM || e[PE_ROLE]>5 || e[PE_REASON]>PLANT_REASON_INTERVAL ||
      e[PE_MODE]>MODE_FORCE || protocol_event_ms(e)>120000UL ||
      (n!=0 && n!=4 && n!=7 && n!=10))return 0;
  }
 }else if(f[3]!=PLANT_PACKET_PAGE || (p[0]==SCREEN_PARAMS && p[PG_ITEM]>=PAR_COUNT) ||
    ((p[0]==SCREEN_CARDS || p[0]==SCREEN_HISTORY || p[0]==SCREEN_CARD_HISTORY) &&
     (p[LIST_ROWS]>5 || p[LIST_CLASS]>2 || p[LIST_FOCUS]>=5)))return 0;
 return p;
}
uint8_t protocol_page_receive(protocol_page_set_t *set,const uint8_t *frame){
 const uint8_t *p=protocol_page_parse(frame);
 uint8_t i,part,bit;
 uint16_t seq;
 if(!p)return 0;
 seq=protocol_get_u16(frame+5);part=p[PG_PART];
 if(!part){
  for(i=0;i<PLANT_PAYLOAD_SIZE;i++)set->header[i]=p[i];
  set->sequence=seq;set->received=0;
  set->expected=(p[0]==SCREEN_HISTORY || p[0]==SCREEN_CARD_HISTORY || p[0]==SCREEN_CARDS)?
      (uint8_t)((1u<<p[LIST_ROWS])-1u):0;
  return !set->expected;
 }
 if(set->sequence!=seq || set->header[PG_SCREEN]!=p[PG_SCREEN])return 0;
 bit=(uint8_t)(1u<<(part-1));
 if(!(bit&set->expected) || (bit&set->received))return 0;
 for(i=0;i<EVENT_BYTES;i++)set->rows[part-1][i]=p[ROW_DATA+i];
 set->received|=bit;
 return set->received==set->expected;
}
static uint8_t event_time_valid(const uint8_t PROTO_MEM *p){
 uint32_t t=protocol_get_u32(p);
 return t==TIME_UNKNOWN || t<3155760000UL;
}
const uint8_t PROTO_MEM *protocol_event_parse(const uint8_t PROTO_MEM *f){
 const uint8_t PROTO_MEM *p=f+7;
 uint8_t i;
 if(f[0]!=0xa5 || f[1]!=0x5a || f[2]!=1 || f[3]!=PLANT_PACKET_EVENT ||
    f[4]!=PLANT_PAYLOAD_SIZE || protocol_get_u16(f+59)!=protocol_crc16(f+2,57) ||
    p[PE_CODE]>EV_PARAM || p[PE_ROLE]>5 || p[PE_REASON]>PLANT_REASON_INTERVAL || p[PE_MODE]>MODE_FORCE ||
    p[PE_SOURCE]>ORIGIN_TOUCH || p[PE_LAST_MODE]>MODE_FORCE || p[PE_LAST_SOURCE]>ORIGIN_TOUCH ||
    protocol_event_ms(p)>120000UL ||
    (p[PE_UID_LEN]!=0 && p[PE_UID_LEN]!=4 && p[PE_UID_LEN]!=7 && p[PE_UID_LEN]!=10))return 0;
 if(!event_time_valid(p+PE_RTC) || !event_time_valid(p+PE_LAST_RTC) ||
    p[PE_LAST_SOURCE]!=protocol_origin(p[PE_LAST_MODE]))return 0;
 for(i=38;i<PLANT_PAYLOAD_SIZE;i++)if(p[i])return 0;
 return p;
}
static uint8_t percent_ok(uint8_t v) { return v<=100u || v==255u; }
uint8_t protocol_payload_valid(const uint8_t PROTO_MEM *p) {
 uint8_t i,j,valid=p[PP_VALIDITY];
 uint16_t run=protocol_get_u16(p+PP_RUN_MS),target=protocol_get_u16(p+PP_TARGET_MS);
 uint16_t remaining=protocol_get_u16(p+PP_REMAINING_MS);
 if(p[PP_STATE]>PLANT_STATE_FAULT || p[PP_REASON]>PLANT_REASON_INTERVAL ||
    p[PP_SOURCE]>PLANT_SOURCE_TOUCH || p[PP_CARD]>PLANT_CARD_ADMIN ||
    (p[PP_FLAGS]&0xf0u) || (valid&0xe0u) || (p[PP_HANDLED]&0xf8u) ||
    p[PP_UI_STEP]>21u) return 0; /* v1 menu ends at UI_SAVE=21. */
 if(!percent_ok(p[PP_SOIL]) || !percent_ok(p[PP_TANK]) ||
    !percent_ok(p[PP_HUMIDITY]) || p[PP_LIGHT]>PLANT_LIGHT_BRIGHT) return 0;
 if(((valid&PLANT_VALID_SOIL)&&p[PP_SOIL]>100u) ||
    ((valid&PLANT_VALID_TANK)&&p[PP_TANK]>100u) ||
    ((valid&PLANT_VALID_DHT)&&p[PP_HUMIDITY]>100u) ||
    ((valid&PLANT_VALID_LIGHT)&&p[PP_LIGHT]==PLANT_LIGHT_UNKNOWN)) return 0;
 if((!(valid&PLANT_VALID_SOIL)&&p[PP_SOIL]!=255u) ||
    (!(valid&PLANT_VALID_TANK)&&p[PP_TANK]!=255u) ||
    (!(valid&PLANT_VALID_DHT)&&p[PP_HUMIDITY]!=255u) ||
    (!(valid&PLANT_VALID_LIGHT)&&p[PP_LIGHT]!=PLANT_LIGHT_UNKNOWN)) return 0;
 if(p[PP_SCHEDULE_COUNT]>3u || target>30000u || run>target ||
    remaining!=(uint16_t)(target-run) ||
    protocol_get_u16(p+PP_SOIL_RAW)>1023u) return 0;
 if((valid&PLANT_VALID_RTC) && protocol_get_u32(p+PP_RTC)>=3155760000UL) return 0;
 if(protocol_get_u32(p+PP_LAST_WATER)>=3155760000UL) return 0;
 if((valid&PLANT_VALID_TANK) && (protocol_get_u16(p+PP_DISTANCE_MM)<20u ||
    protocol_get_u16(p+PP_DISTANCE_MM)>4000u)) return 0;
 if((p[PP_FLAGS]&PLANT_FLAG_PUMP) && (p[PP_STATE]!=PLANT_STATE_RUNNING ||
    p[PP_SOURCE]==PLANT_SOURCE_NONE || !target || ((valid&3u)!=3u || (!(valid&PLANT_VALID_TANK) && !(p[PP_FLAGS]&PLANT_FLAG_AUTHORIZED))))) return 0;
 for(i=0;i<p[PP_SCHEDULE_COUNT];i++) {
  if(protocol_get_u16(p+PP_SCHEDULES+3u*i)>=1440u ||
     p[PP_SCHEDULES+3u*i+2u]<1u || p[PP_SCHEDULES+3u*i+2u]>30u) return 0;
  for(j=0;j<i;j++) if(protocol_get_u16(p+PP_SCHEDULES+3u*i)==
     protocol_get_u16(p+PP_SCHEDULES+3u*j)) return 0;
 }
 return 1;
}
uint8_t protocol_validate(const uint8_t PROTO_MEM *f) {
 return f[0]==0xa5u && f[1]==0x5au && f[2]==PLANT_PROTOCOL_VERSION &&
        f[3]==PLANT_PACKET_SNAPSHOT && f[4]==PLANT_PAYLOAD_SIZE &&
        protocol_get_u16(f+59)==protocol_crc16(f+2,57) &&
        protocol_payload_valid(f+7);
}
#endif
