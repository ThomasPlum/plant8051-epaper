#include "pattern_parser.h"
#include <protocol.h>
#include <string.h>
namespace plant {
static int hex(char ch) {
  if(ch>='0' && ch<='9') return ch-'0';
  if(ch>='A' && ch<='F') return ch-'A'+10;
  return -1;
}
bool PatternParser::feed(uint8_t byte,uint32_t now,uint16_t &sequence) {
  if(used_ && static_cast<uint32_t>(now-started_)>250u) { used_=0; ++rejected_; }
  if(!used_) started_=now;
  bytes_[used_++]=static_cast<char>(byte);
  const char prefix[]="PLANT-RX,";
  while(used_) {
    bool invalid=false;
    for(size_t i=0;i<used_ && i<9;++i) if(bytes_[i]!=prefix[i]) invalid=true;
    if(!invalid && used_>13 && bytes_[13]!='*') invalid=true;
    if(!invalid && used_>18 && bytes_[18]!='\r') invalid=true;
    if(!invalid && used_==20 && bytes_[19]!='\n') invalid=true;
    if(!invalid && used_<20) return false;
    if(!invalid) {
      uint16_t seq=0,crc=0;
      for(size_t i=0;i<4;++i) {
        const int s=hex(bytes_[9+i]),c=hex(bytes_[14+i]);
        if(s<0 || c<0) { invalid=true; break; }
        seq=static_cast<uint16_t>((seq<<4)|s);
        crc=static_cast<uint16_t>((crc<<4)|c);
      }
      if(!invalid && crc==protocol_crc16(reinterpret_cast<const uint8_t *>(bytes_),13)) {
        sequence=seq; used_=0; return true;
      }
      invalid=true;
    }
    if(invalid) {
      if(used_>=9) ++rejected_;
      --used_; memmove(bytes_,bytes_+1,used_); started_=now;
    }
  }
  return false;
}
} // namespace plant
