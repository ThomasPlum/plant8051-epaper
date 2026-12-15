#include "live_pages.h"
#include "display_view.h"
#include "board_config.h"

namespace plant {
namespace {
constexpr uint16_t unknownMinute=0xffff;
uint16_t minuteOf(uint32_t rtc) {
  return rtc<3155760000UL ? rtc%86400u/60u : unknownMinute;
}
Date dateOf(uint32_t rtc) {
  if (minuteOf(rtc)==unknownMinute) return {};
  unsigned y,m,d;
  rtcDate(rtc,y,m,d);
  return {static_cast<uint8_t>(m),static_cast<uint8_t>(d)};
}
Role wireRole(uint8_t r) {
  return r>=1 && r<=4 ? static_cast<Role>(r) : Role::User;
}
uint16_t suffix(const uint8_t *p) { return uint16_t(p[0])<<8 | p[1]; }
Action action(const uint8_t *e) {
  switch (e[PE_CODE]) {
    case EV_ADD: return Action::Added;
    case EV_DELETE: return Action::Deleted;
    case EV_PARAM: return Action::Parameter;
    case EV_ROLE: return Action::Changed;
    case EV_UNKNOWN: return Action::UnknownCard;
    case EV_DENIED: return Action::Denied;
    case EV_STOP: return Action::Stopped;
    case EV_PAUSE: return Action::Paused;
    case EV_FORCE: return Action::Forced;
    case EV_WATER: {
      static const Action modes[]={Action::Water,Action::Scheduled,Action::Small,Action::Large,
        Action::Touch,Action::Custom,Action::Smart,Action::Forced};
      return modes[e[PE_MODE]];
    }
    default: return Action::None;
  }
}
LogRow decodeLog(const uint8_t *e) {
  const uint32_t rtc=protocol_get_u32(e+PE_RTC);
  const uint16_t card=protocol_get_u16(e+PE_ACTOR);
  const uint8_t mode=e[PE_MODE], len=e[PE_UID_LEN];
  Actor actor=card ? Actor::Card : mode==MODE_SCHEDULE ? Actor::Schedule :
              mode==MODE_TOUCH ? Actor::Touch : Actor::Unknown;
  LogRow row{dateOf(rtc),minuteOf(rtc),actor,card,action(e),protocol_get_u16(e+PE_TARGET),
             static_cast<uint8_t>(protocol_event_ms(e)/1000)};
  if (len>=3) {
    const uint8_t *tail=e+PE_UID+len-3;
    row.uid=(uint32_t(tail[0])<<16)|suffix(tail+1);
    row.hasUid=true;
  }
  return row;
}
void snapshot(PageModel &m,const uint8_t *p) {
  const uint8_t valid=p[PP_VALIDITY];
  uint32_t rtc=(valid&PLANT_VALID_RTC) ? protocol_get_u32(p+PP_RTC) : TIME_UNKNOWN;
  m.date=dateOf(rtc); m.minute=minuteOf(rtc); m.weekday=(rtc/86400u+6u)%7u;
  m.temp10=(valid&PLANT_VALID_DHT) ? static_cast<int16_t>(protocol_get_u16(p+PP_TEMP10)) : INT16_MIN;
  m.humidity=p[PP_HUMIDITY]; m.lightKnown=valid&PLANT_VALID_LIGHT; m.bright=p[PP_LIGHT]==PLANT_LIGHT_BRIGHT;
  m.soil=p[PP_SOIL]; m.tank=p[PP_TANK]; m.used=protocol_get_u32(p+PP_DAY_MS)/1000u;
  m.nextMinute=unknownMinute;
  for (unsigned i=0;i<p[PP_SCHEDULE_COUNT];++i) {
    uint16_t minute=protocol_get_u16(p+PP_SCHEDULES+i*3);
    bool tomorrow=p[PP_FLAGS]&PLANT_FLAG_PAUSED;
    if ((tomorrow || (minute>=m.minute && !(p[PP_HANDLED]&(1u<<i)))) && minute<m.nextMinute)
      m.nextMinute=minute;
  }
}
} // namespace
LivePages::LivePages() {
  auto &m=view_.model;
  m.page=Page::Boot; m.minute=m.lastMinute=m.pauseMinute=m.nextMinute=unknownMinute;
  m.soil=m.tank=m.humidity=255; m.temp10=INT16_MIN;
  m.lowForce=m.touchEnabled=true; m.timeout=15; m.customMax=30; m.choiceTimeout=30;
}
PageModel LiveView::at(uint32_t now) const {
  PageModel m=model;
  if (now-lastValid>DISPLAY_STALE_MS) { m.page=Page::Offline; m.waiting=false; }
  // A normal five-row burst should finish before a waiting indicator becomes visible.
  else if (now-pendingSince<1000u) m.waiting=false;
  return m;
}
uint32_t liveRefreshInterval(const PageModel &shown,const PageModel &next) {
  const bool navigation=shown.page!=next.page || shown.subpage!=next.subpage ||
    shown.waiting!=next.waiting || shown.selection!=next.selection || shown.item!=next.item ||
    shown.pageNumber!=next.pageNumber || shown.category!=next.category || shown.editing!=next.editing;
  return navigation ? 3000u : 10000u;
}
void LivePages::inputLoss() {
  parser_.reset();
  group_={};
}
bool LivePages::feed(uint8_t byte,uint32_t now) {
  const uint8_t *frame=parser_.feedFrame(byte,now);
  if (!frame) return false;
  const uint8_t *p=frame+7;
  auto &m=view_.model;
  if (now-view_.lastValid>DISPLAY_STALE_MS) group_={};
  view_.lastValid=now;
  switch (frame[3]) {
    case PLANT_PACKET_SNAPSHOT: snapshot(m,p); break;
    case PLANT_PACKET_EVENT:
      m.lastMinute=minuteOf(protocol_get_u32(p+PE_LAST_RTC));
      m.lastCard=protocol_get_u16(p+PE_LAST_CARD); m.lastSource=p[PE_LAST_SOURCE];
      break;
    default:
      if (protocol_page_receive(&group_,frame)) {
        publishPage(); m.waiting=false;
      } else if (frame[3]==PLANT_PACKET_PAGE ||
                 (frame[3]==PLANT_PACKET_ROW && (group_.received!=group_.expected ||
                  group_.sequence!=protocol_get_u16(frame+5) || group_.header[PG_SCREEN]!=p[PG_SCREEN]))) {
        if (!m.waiting) view_.pendingSince=now;
        m.waiting=true;
      }
  }
  return true;
}
void LivePages::publishPage() {
  const uint8_t *p=group_.header;
  auto &m=view_.model;
  uint8_t screen=p[PG_SCREEN];
  m.page=screen==SCREEN_LOW_APPROVE ? Page::Approval : screen==SCREEN_RESULT ?
         Page::Result : screen==SCREEN_PARAMS ? Page::Parameters : static_cast<Page>(screen);
  m.card=protocol_get_u16(p+PG_ACTOR); m.role=wireRole(p[PG_ROLE]);
  m.mode=p[PG_MODE]; m.reason=p[PG_REASON]; m.state=p[49]; m.subpage=p[48];
  m.soil=p[50]; m.tank=p[51];
  // The settings header carries its draft in bytes 16..45 instead of these fields.
  if (screen!=SCREEN_SETTINGS) {
    // Older headers leave these extension bytes zero.
    m.customMax=p[41]?p[41]:30;m.choiceTimeout=p[42]?p[42]:30;
    m.lowForce=!p[41] || (p[43]&PAR_FORCE_BIT);m.touchEnabled=!p[41] || (p[43]&PAR_TOUCH_BIT);
    m.used=protocol_get_u32(p+PG_USED)/1000u; m.quota=protocol_get_u16(p+PG_LIMIT);
    m.cardCount=p[PG_CARDS]; m.cardCapacity=p[PG_CARD_MAX];
    m.logCount=protocol_get_u16(p+PG_LOGS); m.logCapacity=protocol_get_u16(p+PG_LOG_MAX);
  }
  m.requestSeconds=p[PG_SECONDS]; m.remaining=p[PG_WAIT]; m.smartSeconds=p[PG_SMART];
  m.input=protocol_get_u16(p+PG_VALUE); m.detail=p[PG_DETAIL]; m.item=p[PG_ITEM]; m.editing=p[PG_EDIT]!=0;
  m.selection=p[PG_SELECTION];
  m.alert=m.reason==PLANT_REASON_SOIL_FAIL ? Alert::SoilSensor :
          m.reason==PLANT_REASON_TANK_FAIL ? Alert::TankSensor :
          m.reason==PLANT_REASON_LOW_WATER ? Alert::LowTank : Alert::Other;
  m.swipe=m.reason==PLANT_REASON_UNKNOWN_CARD ? Swipe::Denied :
    m.page==Page::Watering && m.card ? Swipe::Accepted : Swipe::Ready;
  m.rowCount=0;
  switch (m.page) {
    case Page::Parameters:
      for(unsigned i=0;i<PAR_COUNT;++i)m.parameters[i]=protocol_param_value(p+PG_DATA,i);
      break;
    case Page::UserMode: m.allowance=protocol_get_u16(p+28); break;
    case Page::Category: m.selection=m.detail; break;
    case Page::History: case Page::Cards: case Page::CardHistory:
      m.category=p[LIST_CLASS]; m.selection=p[LIST_FOCUS]; m.rowCount=p[LIST_ROWS];
      m.pageNumber=protocol_get_u16(p+LIST_PAGE); m.pageCount=protocol_get_u16(p+LIST_PAGES);
      for (unsigned i=0;i<m.rowCount;++i) {
        const uint8_t *r=group_.rows[i];
        if (m.page==Page::Cards) m.cards[i]={protocol_get_u16(r),suffix(r+CARD_ROW_UID),
          wireRole(r[CARD_ROW_ROLE]),{r[CARD_ROW_MONTH],r[CARD_ROW_DAY]}};
        else m.logs[i]=decodeLog(r);
      }
      break;
    case Page::AddCard: case Page::DeleteCard: case Page::Result:
      m.uidSuffix=suffix(p+28); m.role=wireRole(p[30]); m.adminRemaining=p[33];
      m.card=protocol_get_u16(p+31);
      if (m.page==Page::AddCard) m.selection=static_cast<uint8_t>(wireRole(m.detail));
      break;
    case Page::Schedule:
      for (unsigned i=0;i<3;++i) m.slots[i]={protocol_get_u16(p+SET_SLOTS+3*i),p[SET_SLOTS+2+3*i]};
      m.slotCount=p[SET_COUNT]; m.smallSeconds=p[SET_SMALL]; m.largeSeconds=p[SET_LARGE];
      m.settings={protocol_get_u16(p+SET_CLOCK),p[SET_CLOCK+2],p[SET_CLOCK+3],p[SET_CLOCK+4],
        p[SET_CLOCK+5],p[SET_CLOCK+6],protocol_get_u16(p+SET_DRY),protocol_get_u16(p+SET_WET),
        protocol_get_u16(p+SET_EMPTY),protocol_get_u16(p+SET_FULL),p[SET_TARGET],p[SET_TENTHS],p[SET_FAULT]};
      m.selection=m.item;
      break;
    case Page::Paused:
      m.pauseCard=protocol_get_u16(p+28); m.pauseMinute=minuteOf(protocol_get_u32(p+30));
      if (!m.pauseCard && !protocol_get_u32(p+30)) m.pauseMinute=unknownMinute;
      break;
    default: break;
  }
}
} // namespace plant
