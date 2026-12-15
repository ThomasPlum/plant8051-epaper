#include "pages.h"
#include <protocol.h>
#include <assert.h>
#include <stdio.h>
#include <stdarg.h>

namespace plant {
namespace {
struct PageGlyph { uint16_t codepoint, offset; uint8_t advance; };
static_assert(sizeof(PageGlyph)==6, "Update asset size accounting");
#include "page_assets.h"

struct Field {
  char value[112];
  operator const char*() const { return value; }
};
Field fmt(const char *format, ...) {
  Field f{};
  va_list ap;
  va_start(ap,format);
  vsnprintf(f.value,sizeof(f.value),format,ap);
  va_end(ap);
  return f;
}
Field hm(unsigned minutes) { return minutes<1440 ? fmt("%02u:%02u",minutes/60,minutes%60) : fmt("--:--"); }
Field md(Date date) { return date.month && date.day ? fmt("%02u/%02u",date.month,date.day) : fmt("--/--"); }

struct Face { const PageGlyph *glyphs; size_t count; const uint8_t *bits; };
#define FACE(n) {glyphs##n,sizeof(glyphs##n)/sizeof(PageGlyph),bits##n}
Face face(int size) {
  switch(size) {
    case 15: return FACE(15);
    case 24: return FACE(24);
    case 28: return FACE(28);
    case 32: return FACE(32);
    default: return FACE(18);
  }
}
#undef FACE
const PageGlyph *lookup(const Face &f,uint32_t cp) {
  size_t lo=0,hi=f.count;
  while (lo<hi) {
    const size_t mid=(lo+hi)/2;
    if (f.glyphs[mid].codepoint<cp) lo=mid+1; else hi=mid;
  }
  return lo<f.count && f.glyphs[lo].codepoint==cp ? f.glyphs+lo : nullptr;
}
void bitmap(Canvas &c,int x,int y,int w,int h,const uint8_t *p,bool ink) {
  int stride=(w+7)/8;
  for (int j=0;j<h;++j) for (int i=0;i<w;++i)
    if (p[j*stride+i/8] & (128u>>(i%8))) c.pixel(x+i,y+j,ink);
}
int lettering(Canvas *c,int x,int y,const char *s,int size,bool ink=true) {
  const Face f=face(size);
  int width=0;
  while (*s) {
    const PageGlyph *g=lookup(f,Canvas::nextUtf8(s));
#ifndef ARDUINO
    assert(g && "Missing UI glyph");
#endif
    if (!g) g=lookup(f,'?');
    if (c) bitmap(*c,x+width,y,g->advance,size,f.bits+g->offset,ink);
    width+=g->advance;
  }
  return width;
}
int width(const char *s,int size=18) { return lettering(nullptr,0,0,s,size); }
void label(Canvas &c,int x,int y,const char *s,int size=18,bool ink=true) {
#ifndef ARDUINO
  assert(x>=0 && x+width(s,size)<=kPanelWidth && y>=0 && y+size<=kPanelHeight);
#endif
  lettering(&c,x,y,s,size,ink);
}
void center(Canvas &c,int cx,int y,const char *s,int size=18,bool ink=true) {
  label(c,cx-width(s,size)/2,y,s,size,ink);
}
void rounded(Canvas &c,int x,int y,int w,int h,int radius,bool ink) {
  // Filled horizontal spans; distance is measured from the nearest corner centre.
  for (int row=0;row<h;++row) {
    int dy=2*radius-1-2*(row<h/2 ? row : h-1-row);
    int inset=0;
    if (dy>0) {
      int dx=2*radius-1;
      while (dx*dx+dy*dy>4*radius*radius) { ++inset; dx-=2; }
    }
    c.rect(x+inset,y+row,w-2*inset,1,true,ink);
  }
}
void box(Canvas &c,int x,int y,int w,int h,bool dark=false,int stroke=1) {
  rounded(c,x,y,w,h,9,true);
  if (!dark) rounded(c,x+stroke,y+stroke,w-2*stroke,h-2*stroke,9-stroke,false);
}
void icon(Canvas &c,int x,int y,Icon id,bool ink=true,int size=18) {
  const uint8_t *bits=size==36 ? icons36 : icons18;
  bitmap(c,x,y,size,size,bits+static_cast<int>(id)*((size+7)/8)*size,ink);
}
void medallion(Canvas &c,int x,int y,Icon id,bool dark=false) {
  rounded(c,x,y,24,24,12,!dark);
  icon(c,x+3,y+3,id,dark);
}
const char *roleName(Role role) {
  switch (role) {
    case Role::User: return "使用者";
    case Role::Large: return "大水量";
    case Role::Pause: return "暫停";
    case Role::Admin: return "管理員";
    default: return "小水量";
  }
}
Icon roleIcon(Role role) {
  switch (role) {
    case Role::User: return Icon::User;
    case Role::Large: return Icon::Drops;
    case Role::Pause: return Icon::Pause;
    case Role::Admin: return Icon::ShieldLock;
    default: return Icon::Drop;
  }
}
void header(Canvas &c,const PageModel &m,Icon id,const char *title,const char *pill,bool clock=false) {
  box(c,8,8,384,50,true);
  int pillW=width(pill)+20+(clock?23:0);
  int left=384-pillW;
  rounded(c,left,18,pillW,30,15,false);
  if (clock) {
    static const char *const days[]={"週日","週一","週二","週三","週四","週五","週六"};
    label(c,kPageClock.x0+3,17,hm(m.minute),32,false);
    label(c,127,12,md(m.date),18,false);
    label(c,127,34,m.date.month ? days[m.weekday%7] : "--",18,false);
    icon(c,left+9,24,id);
    label(c,left+32,23,pill);
  } else {
    icon(c,20,24,id,false);
    label(c,46,20,title,24,false);
    label(c,left+10,23,pill);
  }
}
void bar(Canvas &c,int x,int y,int w,int h,uint32_t used,uint32_t quota,bool ink=true) {
  c.rect(x,y,w,h,false,ink);
  const uint32_t clamped=used<quota ? used : quota;
  const int fill=quota ? (w-2)*clamped/quota : (used ? w-2 : 0);
  c.rect(x+1,y+1,fill,h-2,true,ink);
}
void tile(Canvas &c,int col,int y,int h,Icon id,const char *name,const char *value,
          int percent=-1,bool dark=false,const char *detail=nullptr,bool warning=false) {
  const int x=8+130*col;
  box(c,x,y,124,h,dark);
  const int contentHeight=detail ? 69 : (percent>=0 ? 52 : 44);
  int top=y+(h-contentHeight)/2;
  const bool wide=width(value,24)>84;
  medallion(c,x+6,wide ? top-2 : top+9,id,dark);
  label(c,x+35,top,name,18,!dark);
  label(c,wide ? x+(124-width(value,24))/2 : x+35,top+21,value,24,!dark);
  if (detail) label(c,x+35,top+45,detail,24,!dark);
  if (percent>=0) bar(c,x+35,top+47,warning ? 62 : 81,5,percent,100,!dark);
  if (warning) icon(c,x+99,top+40,Icon::Warning,!dark);
}
void usage(Canvas &c,const PageModel &m,bool remaining=false) {
  box(c,8,199,384,47);
  medallion(c,18,211,Icon::Chart);
  label(c,52,203,"今日用水");
  bool exceeded=m.used>m.quota;
  Field value=fmt("%u / %u 秒",m.used,m.quota);
  if (exceeded) value=fmt("%u/%u 秒　超額 +%u 秒",m.used,m.quota,m.used-m.quota);
  else if (remaining) value=fmt("%u/%u 秒　可澆 %u 秒",m.used,m.quota,m.quota-m.used);
  int barEnd=378;
  if (width(value)>252) {
    Field detail=exceeded ? fmt("超額 +%u 秒",m.used-m.quota) : fmt("可澆 %u 秒",m.quota-m.used);
    int detailX=384-width(detail);
    label(c,detailX,225,detail);
    barEnd=detailX-6;
    value=fmt("%u / %u 秒",m.used,m.quota);
  }
  label(c,384-width(value),203,value);
  const bool warn=exceeded || (m.quota>0 && m.used*5u>=m.quota*4u);
  bar(c,52,231,barEnd-52-(warn ? 23 : 0),7,m.used,m.quota);
  if (warn) icon(c,barEnd-16,223,Icon::Warning);
}
void banner(Canvas &c,int y,int h,Icon id,const char *title,const char *sub,bool dark=false) {
  box(c,8,y,384,h,dark,2);
  const int block=width(title,28)>width(sub) ? width(title,28) : width(sub);
  const int x=8+(384-block-50)/2;
  icon(c,x,y+(h-36)/2,id,!dark,36);
  label(c,x+50,y+(h-51)/2,title,28,!dark);
  label(c,x+50,y+(h-51)/2+32,sub,18,!dark);
}
void footer(Canvas &c,Icon id,const char *msg) {
  box(c,kPageSwipe.x0,kPageSwipe.y0,kPageSwipe.x1-kPageSwipe.x0,kPageSwipe.y1-kPageSwipe.y0);
  icon(c,19,263,id);
  label(c,47,262,msg);
}
struct Key { const char *button,*action; };
// Key hints use a smaller 15 px face so they read as secondary to the 18 px+ information above.
constexpr int kKeyText=15;
void keys(Canvas &c,const Key *items,int count,const char *note=nullptr) {
  int y=note ? 245 : 258;
  box(c,8,y,384,292-y);
  int x=19,top=y+(note ? 4 : 7);
  for (int i=0;i<count;++i) {
    const int w=width(items[i].button,kKeyText)+8;
    rounded(c,x,top,w,19,4,true);
    rounded(c,x+1,top+1,w-2,17,3,false);
    label(c,x+4,top+2,items[i].button,kKeyText);
    x+=w+4;
    label(c,x,top+2,items[i].action,kKeyText);
    x+=width(items[i].action,kKeyText)+10;
  }
  if (note) label(c,20,y+26,note,kKeyText);
}
void swipeFooter(Canvas &c,const PageModel &m) {
  if (m.swipe==Swipe::Ready) {
    footer(c,Icon::Badge,"請刷卡");
    icon(c,132,263,Icon::History);
    Field last=m.lastCard ? fmt("卡 #%u",m.lastCard) :
      fmt("%s",m.lastSource==ORIGIN_TOUCH ? "觸摸" : m.lastSource==ORIGIN_CLOCK ? "排程" : "");
    label(c,155,262,fmt("上次 %s %s",hm(m.lastMinute).value,last.value));
  } else if (m.swipe==Swipe::Accepted) {
    footer(c,Icon::Check,fmt("刷卡成功　卡 #%u　%s",m.card,roleName(m.role)));
  } else footer(c,Icon::Cross,"刷卡失敗　未知卡片");
}
Field pct(uint8_t value) { return value<=100 ? fmt("%u%%",value) : fmt("--"); }
Field seconds(unsigned value) { return fmt("%u 秒",value); }
Field temperature(int value) {
  if (value==INT16_MIN) return fmt("--");
  unsigned mag=value<0 ? -value : value;
  return fmt("%s%u.%u°",value<0?"-":"",mag/10,mag%10);
}
void dashboard(Canvas &c,const PageModel &m) {
  const bool paused=m.page==Page::Paused;
  header(c,m,paused ? Icon::Pause : Icon::Smile,"",paused ? "今日暫停" : "狀態良好",true);
  tile(c,0,64,62,Icon::Plant,"土壤",pct(m.soil),m.soil<=100 ? m.soil : -1);
  tile(c,1,64,62,Icon::Drop,"水箱",pct(m.tank),m.tank<=100 ? m.tank : -1);
  tile(c,2,64,62,Icon::Thermometer,"溫度",temperature(m.temp10));
  tile(c,0,132,62,Icon::Rain,"濕度",pct(m.humidity));
  tile(c,1,132,62,Icon::Sun,"光線",!m.lightKnown ? "--" : m.bright ? "明亮" : "暗");
  tile(c,2,132,62,Icon::Alarm,paused ? "明日澆水" : "下次澆水",hm(m.nextMinute));
  usage(c,m);
  if (paused) footer(c,Icon::Pause,m.pauseCard ? fmt("#%u %s 暫停・%s",m.pauseCard,hm(m.pauseMinute).value,m.touchEnabled?"刷卡／觸摸可用":"刷卡可用") :
    fmt("暫停時間未知・%s",m.touchEnabled?"刷卡／觸摸可用":"刷卡可用"));
  else swipeFooter(c,m);
}
void statusPage(Canvas &c,const PageModel &m) {
  const int y=135,h=58;
  if (m.page==Page::Watering) {
    header(c,m,Icon::Drop,"","澆水中",true);
    const char *title=m.state==PLANT_STATE_RESERVE ? "準備澆水" : m.state==PLANT_STATE_SETTLE ? "澆水結算" : "正在澆水";
    const char *const modes[]={"澆水","排程","小水量","大水量","觸摸","自訂","智慧","強制"};
    Field subject=m.card ? fmt("卡 #%u・",m.card) : fmt("");
    banner(c,64,65,Icon::Drops,title,fmt("%s%s・進度看 LCD",subject.value,m.mode<=MODE_FORCE ? modes[m.mode] : "澆水"),true);
    tile(c,0,y,h,Icon::Plant,"土壤",pct(m.soil),m.soil<=100 ? m.soil : -1);
    tile(c,1,y,h,Icon::Drop,"水箱",pct(m.tank),m.tank<=100 ? m.tank : -1);
    tile(c,2,y,h,Icon::Clock,"本次",seconds(m.requestSeconds));
    swipeFooter(c,m);
  } else if (m.page==Page::Attention) {
    bool low=m.alert==Alert::LowTank;
    header(c,m,Icon::Warning,"",low ? "需要加水" : m.alert==Alert::Other ? "需要注意" : "感測器故障",true);
    Field title=low ? fmt("水箱快沒水了 %s",pct(m.tank).value) :
      m.alert==Alert::Other ? fmt("控制器警示") : fmt("%s感測器故障",m.alert==Alert::SoilSensor ? "土壤" : "水箱");
    banner(c,64,65,low ? Icon::DropOff : Icon::Warning,title,
           low ? "請補充水箱用水" : m.alert==Alert::Other ? "詳情請看 LCD" : "請檢查感測器連接");
    tile(c,0,y,h,Icon::Plant,"土壤",m.alert==Alert::SoilSensor ? "--" : pct(m.soil).value,
         m.alert==Alert::SoilSensor || m.soil>100 ? -1 : m.soil);
    tile(c,1,y,h,Icon::Thermometer,"溫度",temperature(m.temp10));
    tile(c,2,y,h,Icon::Rain,"濕度",pct(m.humidity));
    footer(c,Icon::Info,low ? (m.lowForce ? "加水前自動澆水暫停・刷管理卡可強制" : "加水前暫停澆水") : "詳情請看 LCD");
  } else {
    header(c,m,Icon::Hourglass,"","等待確認",true);
    Field reason=m.reason==PLANT_REASON_LOW_WATER ? (m.tank<=100 ? fmt("水箱只剩 %s",pct(m.tank).value) : fmt("水位未知")) :
      m.reason==PLANT_REASON_SOIL_WET ? fmt("土壤偏濕 %s",pct(m.soil).value) : m.reason==PLANT_REASON_DAY_LIMIT ? fmt("今日額度用盡") : fmt("等待管理卡");
    banner(c,64,65,Icon::ShieldCheck,reason,m.state==PLANT_STATE_WAIT_TOUCH ? "已核准・請放開後再觸摸" : "要繼續澆水，請刷管理卡");
    tile(c,0,y,h,Icon::Badge,"請求者",m.card ? fmt("#%u",m.card) : fmt("觸摸"));
    tile(c,1,y,h,Icon::Drop,"想澆",seconds(m.requestSeconds));
    tile(c,2,y,h,Icon::Hourglass,"剩餘",seconds(m.remaining));
    const Key k[]={{"*","取消這次請求"}}; keys(c,k,1);
  }
  usage(c,m);
}

void userMode(Canvas &c,const PageModel &m) {
  header(c,m,Icon::User,fmt("你好，卡 #%u",m.card),"使用者卡");
  const unsigned left=m.allowance;
  if (m.subpage==8) {
    banner(c,66,123,Icon::Clock,fmt("%u 秒",m.input),fmt("輸入 1–%u 秒・今日可用 %u 秒",m.customMax,left));
    usage(c,m,true);
    const Key k[]={{"#","確認"},{"C","刪碼"},{"*","取消"}}; keys(c,k,3); return;
  }
  for (int col=0;col<2;++col) {
    const int x=8+196*col, cx=x+94;
    box(c,x,64,188,129);
    rounded(c,cx-13,73,26,26,13,true);
    center(c,cx,76,col ? "B" : "A",18,false);
    center(c,cx,102,col ? "智慧判斷" : "自訂秒數",24);
    center(c,cx,134,col ? fmt("土壤 %s",pct(m.soil).value) : fmt("輸入 1–%u 秒",m.customMax));
    center(c,cx,158,col ? fmt("約 %u 秒",m.smartSeconds) : fmt("今日可用 %u 秒",left));
  }
  usage(c,m,true);
  Field cancel=fmt("取消　%u 秒未選自動取消",m.choiceTimeout);
  const Key k[]={{"A/B","選擇"},{"*",cancel}}; keys(c,k,2);
}
constexpr Role roles[]={Role::User,Role::Small,Role::Large,Role::Pause,Role::Admin};
void menuItem(Canvas &c,const PageModel &m,int index) {
  static const char *const names[]={"新增卡片","刪除卡片","查看紀錄","強制澆水","卡片清單","設定"};
  static const Icon icons[]={Icon::UserPlus,Icon::UserMinus,Icon::List,Icon::Drops,Icon::Badge,Icon::Adjust};
  Window w=selectionWindow(Page::Menu,index);
  int x=w.x0+3,y=w.y0+2;
  bool sel=index==m.selection;
  rounded(c,x,y,w.x1-w.x0-6,w.y1-w.y0-4,5,sel);
  icon(c,x+7,y+7,icons[index],!sel);
  label(c,x+32,y+7,names[index],18,!sel);
}
void menu(Canvas &c,const PageModel &m) {
  header(c,m,Icon::ShieldLock,"管理選單",fmt("卡 #%u",m.card));
  tile(c,0,64,63,Icon::Badge,"卡片",fmt("%u/%u",m.cardCount,m.cardCapacity));
  tile(c,1,64,63,Icon::List,"紀錄",fmt("%u/%u",m.logCount,m.logCapacity));
  const int percent=m.quota ? (100u*m.used/m.quota) : (m.used ? 100 : 0);
  const Field ratio=fmt("%u/%u",m.used,m.quota);
  tile(c,2,64,63,Icon::Chart,"今日用水",width(ratio,24)<=116 ? ratio.value : seconds(m.used).value,
       percent,false,nullptr,percent>=80);
  box(c,8,134,384,112);
  for (int i=0;i<6;++i) menuItem(c,m,i);
  const Key k[]={{"A/B","上下"},{"C/D","切換"},{"#","進入"},{"*","離開"}}; keys(c,k,4);

}
void tableFrame(Canvas &c) {
  box(c,8,65,384,181);
  for (int y=94;y<230;y+=30) c.rect(15,y,370,1,true);
}
void paging(Canvas &c) {
  const Key k[]={{"A/B","移動"},{"C","上一頁"},{"D","下一頁"},{"*","返回"}}; keys(c,k,4);
}
void history(Canvas &c,const PageModel &m) {
  const bool cardPage=m.page==Page::CardHistory;
  const bool mixed=!cardPage && m.category==0;
  header(c,m,Icon::List,cardPage ? "卡片紀錄" : mixed ? "全部紀錄" : "澆水紀錄",
         fmt("第 %u / %u 頁",m.pageNumber,m.pageCount));
  tableFrame(c);
  label(c,34,70,"時間"); label(c,144,70,cardPage ? "管理者" : "對象");
  label(c,204,70,cardPage || mixed ? "動作" : "方式");
  const char *column=cardPage ? "目標" : mixed ? "秒/目標" : "秒";
  label(c,383-width(column),70,column);
  for (int i=0;i<m.rowCount && i<5;++i) {
    const auto &r=m.logs[i];
    int y=100+i*30;
    bool ink=i!=m.selection;
    if (!ink) rounded(c,13,y-3,374,26,4,true);
    Field subject=r.card ? fmt("#%u",r.card) : fmt("—");
    if (r.actor==Actor::Schedule) subject=fmt("排程");
    if (r.actor==Actor::Touch) subject=fmt("觸摸");
    Icon id=Icon::Drop;
    const char *action="";
    Field value=fmt("%u",r.seconds);
    switch (r.action) {
      case Action::Small: action="小水量"; break;
      case Action::Large: action="大水量"; break;
      case Action::Scheduled: action="排程"; id=Icon::Calendar; break;
      case Action::Custom: action="自訂"; break;
      case Action::Touch: action="觸摸"; break;
      case Action::Smart: action="智慧"; id=Icon::Bulb; break;
      case Action::Forced: action="強制"; id=Icon::ShieldLock; break;
      case Action::Water: action="澆水"; break;
      case Action::Stopped: action="停止"; id=Icon::Pause; break;
      case Action::Denied: action="拒絕"; id=Icon::Cross; if (!r.seconds) value=fmt("—"); break;
      case Action::Paused: action="暫停排程"; id=Icon::Pause; value=fmt("—"); break;
      case Action::UnknownCard:
        action="拒絕未知卡"; id=Icon::Cross; value=r.hasUid ? fmt("…%06X",unsigned(r.uid)) : fmt("—"); break;
      case Action::Added: case Action::Deleted: case Action::Changed:
        action=r.action==Action::Added ? "新增" : r.action==Action::Deleted ? "刪除" : "改角色";
        id=r.action==Action::Added ? Icon::UserPlus : r.action==Action::Deleted ? Icon::UserMinus : Icon::Badge;
        value=r.target ? fmt("#%u",r.target) : fmt("—"); break;
      case Action::Parameter:
        action="參數";id=Icon::Adjust;value=fmt("P%02u=%u",r.target>>10,r.target&1023u);break;
      case Action::None: action="—"; value=fmt("—"); break;
    }
    icon(c,14,y,id,ink);
    label(c,34,y,fmt("%s %s",md(r.date).value,hm(r.minute).value),18,ink);
    label(c,144,y,subject,18,ink); label(c,204,y,action,18,ink);
    label(c,383-width(value),y,value,18,ink);
  }
  paging(c);
}
void cards(Canvas &c,const PageModel &m) {
  header(c,m,Icon::Badge,"卡片清單",fmt("%u / %u・第 %u 頁",m.cardCount,m.cardCapacity,m.pageNumber));
  tableFrame(c);
  label(c,20,70,"#"); label(c,83,70,"UID 末碼"); label(c,180,70,"角色"); label(c,318,70,"新增");
  for (int i=0;i<m.rowCount && i<5;++i) {
    const auto &r=m.cards[i];
    int y=100+30*i;
    bool ink=i!=m.selection;
    if (!ink) rounded(c,13,y-3,374,26,4,true);
    label(c,20,y,fmt("%u",r.number),18,ink); label(c,83,y,fmt("…%04X",r.uidSuffix),18,ink);
    icon(c,180,y,roleIcon(r.role),ink); label(c,207,y,roleName(r.role),18,ink);
    label(c,318,y,md(r.added),18,ink);
  }
  paging(c);
}
void roleRow(Canvas &c,const PageModel &m,int i) {
  Window w=selectionWindow(Page::AddCard,i);
  bool sel=i==m.selection;
  rounded(c,w.x0+2,w.y0+1,w.x1-w.x0-4,w.y1-w.y0-2,5,sel);
  label(c,217,w.y0+8,fmt("%u",i+1),18,!sel);
  icon(c,251,w.y0+8,roleIcon(roles[i]),!sel);
  label(c,280,w.y0+8,roleName(roles[i]),18,!sel);
}
void addCard(Canvas &c,const PageModel &m) {
  if (m.subpage==2) {
    header(c,m,Icon::UserPlus,"新增卡片","步驟 1 / 3");
    banner(c,74,150,Icon::Badge,"請刷卡片","讀卡後可選角色");
    const Key k[]={{"*","取消"}}; keys(c,k,1); return;
  }
  header(c,m,Icon::UserPlus,"新增卡片","步驟 2 / 3");
  box(c,8,65,188,181);
  icon(c,84,94,Icon::Badge,true,36);
  center(c,102,144,m.card ? fmt("卡 #%u",m.card) : fmt("已讀到新卡"),24);
  center(c,102,179,fmt("UID …%04X",m.uidSuffix));
  box(c,202,65,190,181);
  for (int i=0;i<5;++i) roleRow(c,m,i);
  const Key k[]={{"1-5","選角色"},{"#","儲存"},{"*","取消"}}; keys(c,k,3);
}
void deleteCard(Canvas &c,const PageModel &m) {
  if (m.subpage==4) {
    header(c,m,Icon::UserMinus,"刪除卡片","選擇卡片");
    banner(c,74,150,Icon::Badge,fmt("#%u",m.input),"請刷卡或輸入卡號");
    const Key k[]={{"#","確認"},{"*","取消"}}; keys(c,k,2); return;
  }
  header(c,m,Icon::UserMinus,"刪除卡片","確認");
  banner(c,64,83,Icon::Warning,fmt("確定刪除卡 #%u？",m.card),
         fmt("角色：%s・UID …%04X",roleName(m.role),m.uidSuffix));
  tile(c,0,154,77,Icon::Badge,"刪除後",fmt("%u/%u",m.cardCount ? m.cardCount-1 : 0,m.cardCapacity));
  tile(c,1,154,77,Icon::History,"舊紀錄","保留");
  tile(c,2,154,77,Icon::ShieldLock,"管理卡",fmt("%u 張",m.adminRemaining));
  const Key k[]={{"#","確定刪除"},{"*","取消"}}; keys(c,k,2,"最後一張管理卡不能刪");
}
// Settings: all 25 items of the 8051 editor, in its A/B order, as four tile pages.
enum : uint8_t { SI_COUNT=0, SI_SMALL=7, SI_DRY=9, SI_FULL=12, SI_YEAR=13, SI_USAGE=19, SI_FAULT,
                 SI_SAVE, SI_TARGET, SI_TENTHS, SI_PARAMS, SI_ITEMS };
constexpr uint8_t kSettingStart[]={0,7,13,19,SI_ITEMS};
const char *faultName(uint8_t reason) {
  static const char *const names[]={"無","土壤偏濕","額度用完","缺水","土壤感測","水箱感測","時鐘故障",
    "記憶體","未知卡","逾時","停止","暫停","未校正","硬體","輸入無效","間隔未到"};
  return reason<sizeof(names)/sizeof(names[0]) ? names[reason] : nullptr;
}
Field settingValue(const PageModel &m,unsigned item) {
  const Settings &s=m.settings;
  if (m.editing && item==m.item) return fmt("%u_",m.input);
  if (item>SI_COUNT && item<SI_SMALL) {
    const unsigned slot=(item-1)/2;
    if (item%2==0) return seconds(m.slots[slot].seconds);
    return slot<m.slotCount ? hm(m.slots[slot].minute) : fmt("停用");
  }
  const uint8_t clock[]={s.month,s.day,s.hour,s.minute,s.second};
  switch (item) {
    case SI_COUNT: return fmt("%u 組",m.slotCount);
    case SI_SMALL: return seconds(m.smallSeconds);
    case SI_SMALL+1: return seconds(m.largeSeconds);
    case SI_DRY: return fmt("%u",s.dry);
    case SI_DRY+1: return fmt("%u",s.wet);
    case SI_DRY+2: return fmt("%u mm",s.empty);
    case SI_FULL: return fmt("%u mm",s.full);
    case SI_YEAR: return fmt("%u",s.year);
    case SI_USAGE: return seconds(m.used);
    case SI_FAULT: return faultName(s.fault) ? fmt("%s",faultName(s.fault)) : fmt("代碼 %u",s.fault);
    case SI_SAVE: case SI_PARAMS: return fmt("按 #");
    case SI_TARGET: return fmt("%u%%",s.target);
    case SI_TENTHS: return fmt("%u.%u 秒",s.tenths/10,s.tenths%10);
    default: return item<SI_USAGE ? fmt("%02u",clock[item-SI_YEAR-1]) : fmt("--");
  }
}
void settingTile(Canvas &c,const PageModel &m,unsigned item,int col,int y,int h) {
  static const char *const names[]={"時段數","時段一","秒數","時段二","秒數","時段三","秒數",
    "小水量卡","大水量卡","土壤乾值","土壤濕值","空水箱","滿水箱","年","月","日","時","分","秒",
    "今日用量","故障","儲存設定","智慧目標","每1%秒數","參數設定"};
  static const Icon icons[]={Icon::Calendar,Icon::Sunrise,Icon::Hourglass,Icon::Sun,Icon::Hourglass,
    Icon::Sunset,Icon::Hourglass,Icon::Drop,Icon::Drops,Icon::Sun,Icon::Rain,Icon::DropOff,Icon::Drop,
    Icon::Calendar,Icon::Calendar,Icon::Calendar,Icon::Clock,Icon::Clock,Icon::Clock,
    Icon::Chart,Icon::Warning,Icon::Check,Icon::Bulb,Icon::Adjust,Icon::List};
  tile(c,col,y,h,icons[item],names[item],settingValue(m,item),-1,item==m.item);
}
void schedule(Canvas &c,const PageModel &m) {
  static const char *const titles[]={"排程時段","水量與校正","時鐘","其他與儲存"};
  static const Icon titleIcons[]={Icon::Calendar,Icon::Drops,Icon::Clock,Icon::Adjust};
  const unsigned item=m.item<SI_ITEMS ? m.item : 0;
  unsigned group=0;
  while (group<3 && item>=kSettingStart[group+1]) ++group;
  Field pill=m.editing ? fmt("輸入中") : fmt("第 %u / 4 頁",group+1);
  if (m.reason==PLANT_REASON_INVALID_INPUT) pill=fmt("輸入無效");
  if (m.reason==PLANT_REASON_EEPROM_FAIL) pill=fmt("儲存錯誤");
  header(c,m,titleIcons[group],titles[group],pill);
  if (group==0) {
    const bool sel=item==SI_COUNT;
    box(c,8,64,384,36,sel);
    medallion(c,16,70,Icon::Calendar,sel);
    label(c,48,73,"時段數",18,!sel);
    label(c,112,75,"每天自動澆水幾次（0–3）",15,!sel);
    const Field count=settingValue(m,SI_COUNT);
    label(c,380-width(count,24),70,count,24,!sel);
    for (unsigned i=1;i<SI_SMALL;++i) settingTile(c,m,i,(i-1)/2,i%2 ? 104 : 174,66);
  } else {
    for (unsigned i=kSettingStart[group];i<kSettingStart[group+1];++i) {
      const unsigned at=i-kSettingStart[group];
      settingTile(c,m,i,at%3,at<3 ? 64 : 154,86);
    }
  }
  if (m.editing) {
    const char *note=item>SI_COUNT && item<SI_SMALL && item%2 ? "時間打 4 位數，例 0730 = 07:30" :
         item>=SI_DRY && item<=SI_FULL ? "已帶入目前感測值，可直接 # 確定" : "數字鍵輸入，# 確定";
    const Key k[]={{"0-9","輸入"},{"C","刪碼"},{"#","確定"},{"*","取消"}}; keys(c,k,4,note);
    return;
  }
  const bool readOnly=item==SI_USAGE || item==SI_FAULT;
  const char *action=item==SI_SAVE ? "儲存" : item==SI_PARAMS ? "進入" :
                     item>=SI_DRY && item<=SI_FULL ? "帶入感測值" : "編輯";
  const char *note=readOnly ? "此項只能查看" : item==SI_SAVE ? "# 寫入全部設定（含時鐘）" :
                   item==SI_PARAMS ? "# 進入 13 項參數設定" : "數字鍵直接輸入・改完到「儲存設定」按 # 生效";
  const Key k[]={{"A/B","移動"},{"C/D","換頁"},{"#",action},{"*","離開"}};
  if (readOnly) { const Key r[]={k[0],k[1],k[3]}; keys(c,r,3,note); }
  else keys(c,k,4,note);
}
void offline(Canvas &c,const PageModel &m) {
  header(c,m,Icon::Plug,"連線中斷",fmt("最後 %s",hm(m.minute).value));
  banner(c,65,90,Icon::Plug,"沒有收到 8051 資料","已超過 1 分鐘，請檢查 P13 與 GND");
  tile(c,0,162,84,Icon::Plant,"舊土壤",pct(m.soil));
  tile(c,1,162,84,Icon::Drop,"舊水箱",pct(m.tank));
  tile(c,2,162,84,Icon::Chart,"今日舊值",seconds(m.used));
  footer(c,Icon::Info,"電子紙正常・等待資料中");
}
void categoryItem(Canvas &c,const PageModel &m,int i) {
  const char *const names[]={"1  澆水紀錄","2  卡片紀錄","3  全部"};
  const Icon icons[]={Icon::Drop,Icon::Badge,Icon::List};
  Window w=selectionWindow(Page::Category,i);
  bool selected=i==m.selection;
  rounded(c,16,w.y0+3,368,46,6,selected);
  icon(c,33,w.y0+17,icons[i],!selected);
  label(c,66,w.y0+12,names[i],24,!selected);
}
void category(Canvas &c,const PageModel &m) {
  header(c,m,Icon::List,"查看紀錄","選類別");
  box(c,8,65,384,177);
  for (int i=0;i<3;++i) categoryItem(c,m,i);
  const Key k[]={{"A/B","移動"},{"#","進入"},{"*","返回"}}; keys(c,k,3);
}
void force(Canvas &c,const PageModel &m) {
  header(c,m,Icon::Drops,"強制澆水","管理員");
  box(c,8,66,224,129); box(c,240,66,152,129);
  center(c,120,82,"輸入秒數"); center(c,120,121,fmt("%u 秒",m.input),28);
  center(c,316,82,"目前水箱"); center(c,316,121,pct(m.tank),24);
  center(c,200,212,fmt("%s・最多 %u 秒",m.lowForce?"略過缺水與每日額度":"略過每日額度",m.customMax));
  const Key k[]={{"#","開始"},{"D","停止"},{"*","返回"}}; keys(c,k,3);
}
void parameterPage(Canvas &c,const PageModel &m) {
  static const char *const names[]={"每日用水額度","單次最多秒數","智慧最少秒數","刷卡／觸摸偏濕門檻",
    "排程偏濕門檻","缺水門檻","缺水解除門檻","缺水可強制","管理卡核准等待","使用者卡選擇逾時",
    "管理選單閒置退出","觸摸澆水","最短澆水間隔"};
  const unsigned first=m.item/5*5;
  Field status=fmt("第 %u / 3 頁",first/5+1);
  if(m.reason==PLANT_REASON_INVALID_INPUT)status=fmt("輸入無效");
  if(m.reason==PLANT_REASON_EEPROM_FAIL)status=fmt("儲存錯誤");
  header(c,m,Icon::Adjust,"參數設定",status);
  tableFrame(c);
  label(c,20,70,"代號");label(c,84,70,"參數名稱");label(c,328,70,"設定值");
  for(unsigned i=first;i<first+5 && i<PAR_COUNT;++i){
    const bool selected=i==m.item;
    const int y=100+30*(i-first);
    if(selected)rounded(c,13,y-3,374,26,4,true);
    label(c,20,y,fmt("P%02u",i+1),18,!selected);label(c,84,y,names[i],18,!selected);
    unsigned n=selected && m.editing?m.input:m.parameters[i];
    Field value=i==PAR_FORCE || i==PAR_TOUCH ? fmt("%s",n?"開":"關") :
      fmt("%u %s",n,i>=PAR_WET && i<=PAR_RECOVER?"%":i==PAR_GAP?"分":"秒");
    label(c,378-width(value),y,value,18,!selected);
  }
  if (m.editing) { const Key k[]={{"0-9","輸入"},{"C","刪碼"},{"#","儲存"},{"*","取消"}}; keys(c,k,4); return; }
  const bool toggle=m.item==PAR_FORCE || m.item==PAR_TOUCH;
  const Key k[]={{"A/B","移動"},{"C/D","換頁"},{toggle ? "#" : "0-9",toggle ? "切換" : "輸入"},{"*","返回"}};
  keys(c,k,4);
}
void resultPage(Canvas &c,const PageModel &m) {
  const char *const results[]={"操作成功","儲存錯誤","卡片重複","卡片已滿","最後管理卡","找不到卡","輸入無效","土壤已達目標"};
  header(c,m,Icon::Info,"操作結果","管理");
  banner(c,75,150,m.detail ? Icon::Warning : Icon::Check,m.detail<8 ? results[m.detail] : "未知結果",
    m.card ? fmt("卡 #%u・%s・UID …%04X",m.card,roleName(m.role),m.uidSuffix) : fmt("請看 LCD"));
  const Key k[]={{"#","確認"}}; keys(c,k,1);
}
} // namespace

void drawPage(Canvas &c,const PageModel &m) {
  c.clear();
  switch (m.page) {
    case Page::Idle: case Page::Paused: dashboard(c,m); break;
    case Page::Watering: case Page::Attention: case Page::Approval: statusPage(c,m); break;
    case Page::UserMode: userMode(c,m); break;
    case Page::Menu: menu(c,m); break;
    case Page::Category: category(c,m); break;
    case Page::Force: force(c,m); break;
    case Page::Parameters: parameterPage(c,m); break;
    case Page::Result: resultPage(c,m); break;
    case Page::CardHistory: case Page::History: history(c,m); break;
    case Page::Cards: cards(c,m); break;
    case Page::AddCard: addCard(c,m); break;
    case Page::DeleteCard: deleteCard(c,m); break;
    case Page::Schedule: schedule(c,m); break;
    case Page::Offline: offline(c,m); break;
    case Page::Boot:
      icon(c,182,65,Icon::Plant,true,36);
      center(c,200,121,"智慧植栽照護站",28);
      center(c,200,164,"啟動中・等待 8051 資料");
      footer(c,Icon::Chip,"8051 控制・ESP32 顯示　 v1.0"); break;
  }
  if (m.waiting) { c.rect(8,239,384,53,true,false); footer(c,Icon::Hourglass,"等待完整列表"); }
}
uint8_t selectionCount(Page page) {
  if (page==Page::Category) return 3;
  if (page==Page::AddCard) return 5;
  if (page==Page::Menu) return 6;
  return 0;
}
Window selectionWindow(Page page,uint8_t index) {
  if (index>=selectionCount(page)) return {0,0,0,0};
  if (page==Page::Category) return {16,70+54*index,384,124+54*index};
  if (page==Page::Menu) {
    int x=8+192*(index/3),y=137+35*(index%3);
    return {x,y,x+192,y+35};
  }
  int y=68+35*index;
  return {208,y,384,y+35};
}
void drawSelection(Canvas &c,const PageModel &m,uint8_t previous) {
  if (previous==m.selection || previous>=selectionCount(m.page) || m.selection>=selectionCount(m.page)) return;
  const uint8_t indices[]={previous,m.selection};
  for (uint8_t index : indices) {
    if (m.page==Page::Menu) menuItem(c,m,index);
    else if (m.page==Page::Category) categoryItem(c,m,index);
    else roleRow(c,m,index);
  }
}
bool changedWindow(const uint8_t *now,const uint8_t *before,Window &out) {
  constexpr int stride=kPanelWidth/8;
  int top=-1,bottom=-1,left=stride,right=-1;
  for (int y=0;y<kPanelHeight;++y) {
    const uint8_t *a=now+y*stride,*b=before+y*stride;
    for (int x=0;x<stride;++x) {
      if (a[x]==b[x]) continue;
      if (top<0) top=y;
      bottom=y;
      if (x<left) left=x;
      if (x>right) right=x;
    }
  }
  if (top<0) return false;
  out={left*8,top,(right+1)*8,bottom+1};
  return true;
}
} // namespace plant

