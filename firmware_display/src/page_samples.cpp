#include "pages.h"
#include <protocol.h>
namespace plant {
PageModel samplePage(Page page) {
  PageModel m{};
  const uint8_t raw[]=PAR_DEFAULTS;
  for(unsigned i=0;i<PAR_COUNT;++i)m.parameters[i]=protocol_param_value(raw,i);
  m.lowForce=m.touchEnabled=true;
  m.page=page;
  m.date={12,2}; m.weekday=2;
  m.minute=624; m.lastMinute=621; m.nextMinute=page==Page::Paused ? 450 : 750;
  m.pauseMinute=495; m.pauseCard=2;
  m.soil=page==Page::Approval ? 68 : 42;
  m.tank=page==Page::Attention ? 8 : 65;
  m.temp10=256; m.humidity=67; m.bright=true;
  m.lightKnown=true; m.lastSource=2; m.allowance=85; m.slotCount=3;
  m.mode=2; m.reason=page==Page::Approval ? 1 : 3;
  m.subpage=page==Page::AddCard ? 3 : (page==Page::DeleteCard ? 5 : 0);
  m.input=12; m.category=page==Page::CardHistory ? 2 : 1;
  m.used=page==Page::Watering ? 45 : 35; m.quota=120;
  m.card=page==Page::UserMode ? 4 : (page==Page::Menu ? 1 : 3);
  if (page==Page::AddCard) m.card=0;
  if (page==Page::Schedule) { m.item=3; m.editing=true; m.input=1230; }
  m.lastCard=3; m.requestSeconds=10; m.remaining=12; m.timeout=15;
  m.smallSeconds=10; m.largeSeconds=20; m.smartSeconds=7; m.customMax=30; m.choiceTimeout=30;
  m.role=Role::Small; m.alert=Alert::LowTank;
  m.swipe=page==Page::Watering ? Swipe::Accepted : Swipe::Ready;
  m.cardCount=5; m.cardCapacity=31; m.adminRemaining=1; m.logCount=27; m.logCapacity=90;
  m.pageNumber=1; m.pageCount=6; m.rowCount=5;
  m.selection=(page==Page::AddCard || page==Page::Schedule) ? 1 : 0;
  m.uidSuffix=page==Page::AddCard ? 0x4f7a : 0x7e44;
  m.slots[0]={450,10}; m.slots[1]={750,20}; m.slots[2]={1050,30};
  m.settings={2026,12,2,10,24,30,812,455,300,40,60,15,PLANT_REASON_LOW_WATER};
  m.logs[0]={{12,2},621,Actor::Card,3,Action::Small,0,10};
  m.logs[1]={{12,2},540,Actor::Schedule,0,Action::Scheduled,0,20};
  m.logs[2]={{12,1},1420,Actor::Card,4,Action::Smart,0,7};
  m.logs[3]={{12,1},1330,Actor::Unknown,0,Action::Denied,0,0};
  m.logs[4]={{12,1},1120,Actor::Card,1,Action::Added,5,0};
  m.logs[3].actor=Actor::Touch; m.logs[3].action=Action::Touch; m.logs[3].seconds=6;
  m.logs[4].action=Action::Forced; m.logs[4].seconds=12;
  if (page==Page::CardHistory) {
    const Action actions[]={Action::Added,Action::Deleted,Action::Changed,Action::UnknownCard,Action::Added};
    for (int i=0;i<5;++i) {
      auto &r=m.logs[i]; r.action=actions[i]; r.actor=Actor::Card; r.card=1; r.target=5+i;
    }
    m.logs[3].card=0; m.logs[3].hasUid=true; m.logs[3].uid=0x9a7e44;
  }
  m.cards[0]={1,0xa3f2,Role::Admin,{11,20}};
  m.cards[1]={2,0x09c1,Role::Pause,{11,20}};
  m.cards[2]={3,0x7e44,Role::Small,{11,21}};
  m.cards[3]={4,0x1b90,Role::User,{12,1}};
  m.cards[4]={5,0xc2d8,Role::Large,{12,1}};
  return m;
}
} // namespace plant
