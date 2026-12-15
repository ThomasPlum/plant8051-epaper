#ifndef PLANT_PATTERN_PARSER_H
#define PLANT_PATTERN_PARSER_H
#include <stddef.h>
#include <stdint.h>
namespace plant {
class PatternParser {
 public:
  bool feed(uint8_t byte,uint32_t now,uint16_t &sequence);
  void reset() { used_=0; }
  uint32_t rejected() const { return rejected_; }
 private:
  char bytes_[20] = {};
  size_t used_=0;
  uint32_t started_=0,rejected_=0;
};
} // namespace plant
#endif
