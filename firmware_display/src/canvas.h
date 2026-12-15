#ifndef PLANT_CANVAS_H
#define PLANT_CANVAS_H
#include <stddef.h>
#include <stdint.h>
#include "epaper_driver/ssd1619.h"
#include "digit_font.h"
namespace plant {
struct Glyph { uint32_t codepoint; uint8_t advance; uint16_t rows[16]; };
struct Glyph24 { uint32_t codepoint; uint8_t advance; uint32_t rows[24]; };
extern const Glyph24 kFont24[];
extern const size_t kFont24Count;
struct Glyph32 { uint32_t codepoint; uint8_t advance; uint32_t rows[32]; };
extern const Glyph kFont[];
extern const size_t kFontCount;
extern const Glyph32 kFont32[];
extern const size_t kFont32Count;
class Canvas {
 public:
  explicit Canvas(uint8_t *bytes, size_t size = kFrameBytes, bool rotate180 = false)
    : bytes_(bytes), size_(size), rotate_(rotate180) {}
  void clear();
  bool pixel(int x, int y, bool black = true);
  bool pixelAt(int x, int y) const;
  void rect(int x, int y, int width, int height, bool fill = false, bool black = true);
  // Scale 2 uses native 32 px glyphs when available. black=false draws white.
  void text(int x, int y, const char *utf8, int scale = 1, bool black = true);
  void text24(int x, int y, const char *utf8, bool black = true);
  static int width24(const char *utf8);
  // 16 rows of 16 characters; '#' marks a drawn pixel.
  void icon(int x, int y, const char *const rows[16], bool black = true, int scale = 1);
  static int textWidth(const char *utf8, int scale = 1);
  // Smooth large digits (0-9 . : -); other characters advance by a quarter
  // of the font height. Returns the drawn width.
  int bigText(int x, int y, const char *s, const BigFont &font, bool black = true);
  static int bigTextWidth(const char *s, const BigFont &font);
  static const Glyph *glyph(uint32_t codepoint);
  static uint32_t nextUtf8(const char *&p);
 private:
  uint8_t *bytes_;
  size_t size_;
  bool rotate_;
};
} // namespace plant
#endif
