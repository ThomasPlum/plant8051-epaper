#include "display_view.h"
#include <stdio.h>
namespace plant {
const char *stateLabel(uint8_t v) {
  static const char *const names[]={"啟動","待機","設定","檢查","等待管理卡",
    "等待重新觸摸","保存額度","運轉","結算","故障"};
  return v <= PLANT_STATE_FAULT ? names[v] : "未知";
}
const char *reasonLabel(uint8_t v) {
  static const char *const names[]={"無警告","土壤偏濕","超過日額度","水位不足",
    "土壤感測失效","水位感測失效","時鐘失效","儲存失效","未知卡片",
    "管理確認逾時","使用者停止","排程已暫停","尚未校正","硬體待確認","輸入無效"};
  return v <= PLANT_REASON_INVALID_INPUT ? names[v] : "未知";
}
const char *sourceLabel(uint8_t v) {
  static const char *const names[]={"無","排程","小量卡","大量卡","觸摸"};
  return v <= PLANT_SOURCE_TOUCH ? names[v] : "未知";
}
const char *settingLabel(uint8_t step) {
  // Same order as the 8051 menu (core/app.h UI_COUNT..UI_SAVE).
  static const char *const names[]={"排程數","排程1 時間","排程1 秒數","排程2 時間",
    "排程2 秒數","排程3 時間","排程3 秒數","小量卡秒數","大量卡秒數",
    "土壤校正 DRY","土壤校正 WET","水箱校正 EMPTY","水箱校正 FULL",
    "時鐘 YEAR","時鐘 MONTH","時鐘 DAY","時鐘 HOUR","時鐘 MIN","時鐘 SEC",
    "當日用量","上次故障","保存設定"};
  return step < sizeof(names)/sizeof(names[0]) ? names[step] : "未知";
}
void rtcDate(uint32_t seconds,unsigned &year,unsigned &month,unsigned &day) {
  uint32_t days=seconds/86400u;
  year=2000; month=1;
  for (;;) {
    const unsigned len=(year%4 == 0) ? 366 : 365;
    if (days<len) break;
    days-=len; ++year;
  }
  static const uint8_t lens[]={31,28,31,30,31,30,31,31,30,31,30,31};
  while (month<=12) {
    const unsigned len=lens[month-1]+((month==2 && year%4==0) ? 1 : 0);
    if (days<len) break;
    days-=len; ++month;
  }
  day=days+1;
}
void formatRtc(uint32_t seconds,char *out,size_t size) {
  if (seconds >= 3155760000UL) { snprintf(out,size,"----/--/-- --:--:--"); return; }
  unsigned year,month,day;
  rtcDate(seconds,year,month,day);
  const uint32_t daySeconds=seconds%86400u;
  snprintf(out,size,"%04u/%02u/%02u %02lu:%02lu:%02lu",year,month,
    day,static_cast<unsigned long>(daySeconds/3600),
    static_cast<unsigned long>((daySeconds/60)%60),static_cast<unsigned long>(daySeconds%60));
}

namespace {
// 16x16 icons; '#' = black pixel. Canvas::icon can draw them 2x or 3x.
const char *const kThermo[16]={
  "      ####      ","     ##  ##     ","     ##  ##     ","     ##  ##     ",
  "     ## ###     ","     ##  ##     ","     ## ###     ","     ######     ",
  "     ######     ","    ########    ","   ##########   ","   ##########   ",
  "   ##########   ","   ##########   ","    ########    ","      ####      "};
const char *const kDrop[16]={
  "       ##       ","       ##       ","      ####      ","      ####      ",
  "     ######     ","     ######     ","    ########    ","   ##########   ",
  "   ##########   ","  ############  ","  ############  ","  ############  ",
  "  ############  ","   ##########   ","    ########    ","      ####      "};
const char *const kSun[16]={
  "       ##       "," #     ##     # ","  #          #  ","   #  ####  #   ",
  "     ######     ","    ########    ","    ########    ","### ######## ###",
  "### ######## ###","    ########    ","    ########    ","     ######     ",
  "   #  ####  #   ","  #          #  "," #     ##     # ","       ##       "};
const char *const kMoon[16]={
  "      #####     ","    ####        ","   ####         ","  ####          ",
  " #####          "," ####           ","#####           ","#####           ",
  "#####           ","#####           "," #####          "," ######        #",
  "  ######     ## ","   ##########   ","    ########    ","      ####      "};
const char *const kClock[16]={
  "     ######     ","   ###    ###   ","  ##        ##  "," ##    ##    ## ",
  " #     ##     # ","##     ##     ##","#      ##      #","#      #####   #",
  "#      #####   #","#              #","##            ##"," #            # ",
  " ##          ## ","  ##        ##  ","   ###    ###   ","     ######     "};
const char *const kCard[16]={
  "                ","                "," ############## ","##            ##",
  "## ####       ##","## ####       ##","## ####       ##","##            ##",
  "##  ########  ##","##            ##","##  ######    ##","##            ##",
  " ############## ","                ","                ","                "};
} // namespace

// The transmitter retains both last_card and source after an operation. Only
// report acceptance when a matching transaction is actually active.
const char *cardResult(const uint8_t *p) {
  const unsigned card=p[PP_CARD], reason=p[PP_REASON], state=p[PP_STATE];
  if (card==PLANT_CARD_UNKNOWN && reason==PLANT_REASON_UNKNOWN_CARD) return "未知卡片";
  const bool waterCard=card==PLANT_CARD_SMALL || card==PLANT_CARD_LARGE;
  const bool waiting=state==PLANT_STATE_WAIT_ADMIN || state==PLANT_STATE_WAIT_TOUCH;
  if (waiting && waterCard && reason==PLANT_REASON_INVALID_INPUT) return "權限不足";
  if (card==PLANT_CARD_ADMIN && ((p[PP_FLAGS]&PLANT_FLAG_AUTHORIZED) || state==PLANT_STATE_CONFIG))
    return "管理卡已授權";
  if (card==PLANT_CARD_PAUSE && (p[PP_FLAGS]&PLANT_FLAG_PAUSED)) return "排程已暫停";
  if (waterCard && (state==PLANT_STATE_RESERVE || state==PLANT_STATE_RUNNING) && reason==PLANT_REASON_NONE) {
    if (card==PLANT_CARD_SMALL && p[PP_SOURCE]==PLANT_SOURCE_SMALL) return "刷卡成功（小水量）";
    if (card==PLANT_CARD_LARGE && p[PP_SOURCE]==PLANT_SOURCE_LARGE) return "刷卡成功（大水量）";
  }
  if (state==PLANT_STATE_WAIT_ADMIN) return "請用管理卡確認";
  return "等待刷卡";
}

namespace {
constexpr int kLeft=8, kRight=392;
void centerText(Canvas &c,int cx,int y,const char *s,int scale=1) {
  c.text(cx-Canvas::textWidth(s,scale)/2,y,s,scale);
}
void right24(Canvas &c,int right,int y,const char *s) {
  c.text24(right-Canvas::width24(s),y,s);
}
void header(Canvas &c,const uint8_t *p) {
  char stamp[32]="----/--/-- --:--:--";
  if (p && (p[PP_VALIDITY]&PLANT_VALID_RTC))
    formatRtc(protocol_get_u32(p+PP_RTC),stamp,sizeof(stamp));
  stamp[10]=0;
  stamp[16]=0;
  c.text24(kLeft,11,"智慧植栽照護站");
  right24(c,278,11,stamp+5);
  c.text(kTimeRegion.x+(kTimeRegion.width-Canvas::textWidth(stamp+11,2))/2,
         kTimeRegion.y,stamp+11,2);
  c.rect(kLeft,41,kRight-kLeft,1,true);
}
void cardBand(Canvas &c,const char *message) {
  const DisplayRegion &r=kCardRegion;
  c.rect(r.x,r.y,r.width,r.height);
  c.rect(r.x,r.y,48,r.height,true);
  c.icon(r.x+8,r.y+6,kCard,false,2);
  c.text24(r.x+60,r.y+10,message);
}

void percentCell(Canvas &c,int x,const char *label,uint8_t value,bool valid) {
  char amount[12]="--";
  if (valid && value<=100) snprintf(amount,sizeof(amount),"%u%%",value);
  c.text24(x,81,label);
  right24(c,x+176,81,amount);
  c.rect(x,109,176,5);
  if (valid && value<=100) c.rect(x+1,110,174*value/100,3,true);
}
void environment(Canvas &c,const uint8_t *p) {
  const uint8_t valid=p[PP_VALIDITY];
  char temp[20]="--", humidity[12]="--";
  if (valid&PLANT_VALID_DHT) {
    const int t=static_cast<int16_t>(protocol_get_u16(p+PP_TEMP10));
    const int magnitude=t<0 ? -t : t;
    snprintf(temp,sizeof(temp),"%s%d.%d°C",t<0?"-":"",magnitude/10,magnitude%10);
    snprintf(humidity,sizeof(humidity),"%u%%",p[PP_HUMIDITY]);
  }
  c.icon(8,125,kThermo); c.text24(32,121,temp);
  c.icon(161,125,kDrop); c.text24(185,121,humidity);
  const bool bright=p[PP_LIGHT]==PLANT_LIGHT_BRIGHT;
  c.icon(312,125,(valid&PLANT_VALID_LIGHT) && !bright ? kMoon : kSun);
  c.text24(338,121,!(valid&PLANT_VALID_LIGHT) ? "--" : bright ? "亮" : "暗");
}
void usage(Canvas &c,const uint8_t *p) {
  const uint32_t ms=protocol_get_u32(p+PP_DAY_MS);
  char text[48];
  // The snapshot has usage only. The live page header carries its current quota.
  snprintf(text,sizeof(text),"%lu.%lu s",static_cast<unsigned long>(ms/1000),
           static_cast<unsigned long>((ms/100)%10));
  c.text24(kLeft,150,"今日用水");
  right24(c,kRight,150,text);
}
bool nextSlot(const uint8_t *p,unsigned &best) {
  if (!(p[PP_VALIDITY]&PLANT_VALID_RTC) || (p[PP_FLAGS]&PLANT_FLAG_PAUSED)) return false;
  const unsigned now=(protocol_get_u32(p+PP_RTC)%86400u)/60u;
  best=1440;
  for (unsigned i=0;i<p[PP_SCHEDULE_COUNT];++i) {
    const unsigned minutes=protocol_get_u16(p+PP_SCHEDULES+3*i);
    if (!(p[PP_HANDLED]&(1u<<i)) && minutes>=now && minutes<best) best=minutes;
  }
  return best<1440;
}
void schedules(Canvas &c,const uint8_t *p) {
  c.icon(8,187,kClock);
  if (!p[PP_SCHEDULE_COUNT]) { c.text24(35,183,"無每日排程"); return; }
  for (unsigned i=0;i<p[PP_SCHEDULE_COUNT];++i) {
    const unsigned m=protocol_get_u16(p+PP_SCHEDULES+3*i);
    char slot[20];
    snprintf(slot,sizeof(slot),"%02u:%02u %us",m/60,m%60,p[PP_SCHEDULES+3*i+2]);
    const int x=32+static_cast<int>(i)*121;
    const bool handled=(p[PP_HANDLED]&(1u<<i))!=0;
    c.rect(x,180,117,30,handled);
    c.text24(x+(117-Canvas::width24(slot))/2,183,slot,!handled);
  }
}
void lastWater(Canvas &c,const uint8_t *p) {
  char stamp[32];
  const uint32_t last=protocol_get_u32(p+PP_LAST_WATER);
  const char *value=last ? "有紀錄" : "無紀錄";
  if (last && (p[PP_VALIDITY]&PLANT_VALID_RTC)) {
    formatRtc(last,stamp,sizeof(stamp)); stamp[16]=0; value=stamp+5;
  }
  c.text24(kLeft,216,"上次澆水");
  c.text24(116,216,value);
}
void status(Canvas &c,const uint8_t *p,bool stale) {
  const unsigned state=p[PP_STATE], flags=p[PP_FLAGS];
  const char *mode=stateLabel(state), *detail="";
  char info[64];
  if (stale) { mode="資料中斷"; detail="上次資料 請看 LCD"; }
  else if (flags&PLANT_FLAG_PUMP) {
    const char *msg="正在澆水，詳情請看 LCD";
    c.rect(kLeft,44,kRight-kLeft,34,true);
    c.text((kPanelWidth-Canvas::textWidth(msg,2))/2,45,msg,2,false);
    return;
  } else if (state==PLANT_STATE_CONFIG) {
    const unsigned step=p[PP_UI_STEP], value=protocol_get_u16(p+PP_UI_VALUE);
    char val[16];
    if ((step==1 || step==3 || step==5) && value/100<24 && value%100<60)
      snprintf(val,sizeof(val),"%02u:%02u",value/100,value%100);
    else snprintf(val,sizeof(val),"%u",value);
    snprintf(info,sizeof(info),"%s %s",settingLabel(step),step==21 ? "#確認" : val);
    detail=info;
    snprintf(val,sizeof(val),"%u/22",step+1);
    c.text24(kLeft,48,val); right24(c,kRight,48,detail); return;
  } else if (state==PLANT_STATE_FAULT || state==PLANT_STATE_WAIT_ADMIN) {
    detail=reasonLabel(p[PP_REASON]);
  } else if (state==PLANT_STATE_IDLE && (flags&PLANT_FLAG_PAUSED)) {
    mode="排程暫停"; detail="卡/觸摸可用";
  } else if (state==PLANT_STATE_IDLE) {
    unsigned next;
    if (nextSlot(p,next)) {
      snprintf(info,sizeof(info),"下次 %02u:%02u",next/60,next%60); detail=info;
    }
  } else if (p[PP_SOURCE]!=PLANT_SOURCE_NONE) detail=sourceLabel(p[PP_SOURCE]);
  const int width=Canvas::width24(mode)+16;
  c.rect(kLeft,45,width,30,true); c.text24(kLeft+8,48,mode,false);
  right24(c,kRight,48,detail);
}
} // namespace

void drawSnapshot(Canvas &c,const Snapshot *s,bool stale,bool configured) {
  c.clear();
  const uint8_t *p=s ? s->payload : nullptr;
  header(c,p);
  if (!p) {
    centerText(c,200,87,"等待主控資料",2);
    const char *why=configured ? "無有效資料" : "通訊接腳尚未確認";
    c.text24((400-Canvas::width24(why))/2,143,why);
    c.text24(92,182,"即時操作請看 LCD");
    cardBand(c,"等待主控資料"); return;
  }
  status(c,p,stale);
  percentCell(c,8,"土壤",p[PP_SOIL],p[PP_VALIDITY]&PLANT_VALID_SOIL);
  percentCell(c,216,"水箱",p[PP_TANK],p[PP_VALIDITY]&PLANT_VALID_TANK);
  environment(c,p);
  usage(c,p);
  schedules(c,p);
  lastWater(c,p);
  if (!stale && ((p[PP_FLAGS]&PLANT_FLAG_PUMP) || p[PP_STATE]==PLANT_STATE_WAIT_ADMIN)) {
    char src[40];
    snprintf(src,sizeof(src),"%s%s",p[PP_FLAGS]&PLANT_FLAG_AUTHORIZED ? "授權" : "",sourceLabel(p[PP_SOURCE]));
    right24(c,kRight,216,src);
  } else if (!stale && p[PP_STATE]==PLANT_STATE_FAULT) right24(c,kRight,216,"請看 LCD");
  else if (p[PP_HANDLED] && p[PP_SCHEDULE_COUNT]) {
    c.rect(330,224,9,9,true); right24(c,kRight,216,"已過");
  }
  cardBand(c,stale ? "資料中斷" : cardResult(p));
}
void drawFontTest(Canvas &c, const char *comparisonLabel) {
  c.clear();
  c.text(8,6,comparisonLabel ? comparisonLabel : "B");
  const char *clock="12:34";
  c.bigText((kPanelWidth-Canvas::bigTextWidth(clock,kDigits48))/2,26,clock,kDigits48);
  centerText(c,kPanelWidth/2,100,"刷卡成功",2);
  centerText(c,kPanelWidth/2,168,"權限不足",2);
  centerText(c,kPanelWidth/2,236,"正在澆水，詳情請看 LCD",2);
  centerText(c,kPanelWidth/2,277,"智慧植栽照護站 當日用水 土壤 水箱");
}
void drawSelfTest(Canvas &c) {
  c.clear(); c.rect(0,0,kPanelWidth,kPanelHeight);
  c.text(4,4,"左上 0,0"); c.text(296,4,"右上 399,0");
  c.text(4,279,"左下 0,299"); c.text(280,279,"右下 399,299");
  c.text(64,100,"電子紙四角及繁中文字型測試");
  c.text(112,124,"400 x 300 / SSD1619");
  c.text(72,148,"僅畫面測試; 不代表通訊通過");
  c.rect(8,32,64,48,true); c.rect(88,32,64,48);
}
void drawCoverageTest(Canvas &c) {
  c.clear();
  // Black and white squares cover every region, including both left corners.
  for (int y=0; y<kPanelHeight; ++y)
    for (int x=0; x<kPanelWidth; ++x)
      if (((x/10)+(y/10))%2==0) c.pixel(x,y);
  static const char *const labels[]={"01 左上","02 右上","03 左中",
    "04 右中","05 左下","06 右下"};
  for (int region=0; region<6; ++region) {
    const int cx=(region%2)*200+100, cy=(region/2)*100+50;
    for (int y=cy-14; y<cy+14; ++y)
      for (int x=cx-44; x<cx+44; ++x) c.pixel(x,y,false);
    c.rect(cx-44,cy-14,88,28);
    c.text(cx-28,cy-8,labels[region]);
  }
  c.rect(0,0,kPanelWidth,kPanelHeight);
  c.rect(1,1,kPanelWidth-2,kPanelHeight-2);
}
} // namespace plant
