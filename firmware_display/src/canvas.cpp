#include "canvas.h"
#include <string.h>
namespace plant {
void Canvas::clear() { if (bytes_ && size_ >= kFrameBytes) memset(bytes_,0xff,kFrameBytes); }
bool Canvas::pixel(int x, int y, bool black) {
  if (!bytes_ || size_ < kFrameBytes || x < 0 || y < 0 || x >= kPanelWidth || y >= kPanelHeight)
    return false;
  if (rotate_) { x = kPanelWidth - 1 - x; y = kPanelHeight - 1 - y; }
  const size_t index = static_cast<size_t>(y) * (kPanelWidth/8) + x/8;
  const uint8_t mask = static_cast<uint8_t>(0x80u >> (x & 7));
  if (black) bytes_[index] &= static_cast<uint8_t>(~mask); else bytes_[index] |= mask;
  return true;
}
bool Canvas::pixelAt(int x, int y) const {
  if (!bytes_ || size_ < kFrameBytes || x < 0 || y < 0 || x >= kPanelWidth || y >= kPanelHeight)
    return false;
  if (rotate_) { x = kPanelWidth - 1 - x; y = kPanelHeight - 1 - y; }
  return !(bytes_[static_cast<size_t>(y)*(kPanelWidth/8)+x/8] & (0x80u >> (x&7)));
}
void Canvas::rect(int x, int y, int width, int height, bool fill, bool black) {
  if (width <= 0 || height <= 0 || width > kPanelWidth || height > kPanelHeight) return;
  for (int yy = 0; yy < height; ++yy)
    for (int xx = 0; xx < width; ++xx)
      if (fill || yy == 0 || xx == 0 || yy == height-1 || xx == width-1) pixel(x+xx,y+yy,black);
}
void Canvas::icon(int x, int y, const char *const rows[16], bool black, int scale) {
  if (!rows || scale < 1) return;
  for (int yy = 0; yy < 16; ++yy) {
    const char *row = rows[yy];
    for (int xx = 0; row && xx < 16 && row[xx]; ++xx)
      if (row[xx] == '#')
        for (int sy = 0; sy < scale; ++sy)
          for (int sx = 0; sx < scale; ++sx) pixel(x+xx*scale+sx,y+yy*scale+sy,black);
  }
}
static const BigGlyph *bigGlyph(const BigFont &font, char ch) {
  for (uint8_t i = 0; i < font.count; ++i)
    if (font.glyphs[i].ch == ch) return &font.glyphs[i];
  return nullptr;
}
int Canvas::bigTextWidth(const char *s, const BigFont &font) {
  int width = 0;
  for (; s && *s; ++s) {
    const BigGlyph *g = bigGlyph(font, *s);
    width += g ? g->width : font.height/4;
  }
  return width;
}
int Canvas::bigText(int x, int y, const char *s, const BigFont &font, bool black) {
  const int start = x;
  for (; s && *s; ++s) {
    const BigGlyph *g = bigGlyph(font, *s);
    if (!g) { x += font.height/4; continue; }
    const int rowBytes = (g->width + 7) / 8;
    const uint8_t *bits = font.bits + g->offset;
    for (int yy = 0; yy < font.height; ++yy)
      for (int xx = 0; xx < g->width; ++xx)
        if (bits[yy*rowBytes + xx/8] & (0x80u >> (xx & 7))) pixel(x+xx,y+yy,black);
    x += g->width;
  }
  return x - start;
}
int Canvas::textWidth(const char *p, int scale) {
  if (!p || scale < 1) return 0;
  int width = 0;
  while (*p) {
    const Glyph *g = glyph(nextUtf8(p));
    if (!g) g = glyph('?');
    if (!g) break;
    width += g->advance * scale;
  }
  return width;
}
template<class T>
static const T *findGlyph(const T *font, size_t count, uint32_t cp) {
  size_t lo = 0, hi = count;
  while (lo < hi) {
    const size_t mid = lo + (hi-lo)/2;
    if (font[mid].codepoint < cp) lo = mid+1; else hi = mid;
  }
  return lo < count && font[lo].codepoint == cp ? &font[lo] : nullptr;
}
const Glyph *Canvas::glyph(uint32_t cp) {
  return findGlyph(kFont,kFontCount,cp);
}
static const Glyph24 &glyph24(uint32_t cp) {
  const Glyph24 *g=findGlyph(kFont24,kFont24Count,cp);
  return g ? *g : *findGlyph(kFont24,kFont24Count,'?');
}
int Canvas::width24(const char *p) {
  int width=0;
  while (*p) width+=glyph24(nextUtf8(p)).advance;
  return width;
}
void Canvas::text24(int x,int y,const char *p,bool black) {
  while (*p) {
    const Glyph24 &g=glyph24(nextUtf8(p));
    for (int row=0;row<24;++row)
      for (int col=0;col<g.advance;++col)
        if (g.rows[row] & (0x800000u>>col)) pixel(x+col,y+row,black);
    x+=g.advance;
  }
}
uint32_t Canvas::nextUtf8(const char *&p) {
  const uint8_t first = static_cast<uint8_t>(*p++);
  if (first < 0x80) return first;
  int continuation;
  uint32_t cp, minimum;
  if (first >= 0xc2 && first <= 0xdf) { continuation=1; cp=first&0x1f; minimum=0x80; }
  else if (first >= 0xe0 && first <= 0xef) { continuation=2; cp=first&0x0f; minimum=0x800; }
  else if (first >= 0xf0 && first <= 0xf4) { continuation=3; cp=first&7; minimum=0x10000; }
  else return '?';
  for (int i=0; i<continuation; ++i) {
    const uint8_t ch=static_cast<uint8_t>(*p);
    if ((ch&0xc0) != 0x80) return '?';
    ++p; cp=(cp<<6)|(ch&0x3f);
  }
  if (cp<minimum || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff)) return '?';
  return cp;
}
void Canvas::text(int x, int y, const char *p, int scale, bool black) {
  if (!p || scale < 1) return;
  while (*p && x < kPanelWidth) {
    const uint32_t cp=nextUtf8(p);
    if (scale==2) {
      const Glyph32 *large=findGlyph(kFont32,kFont32Count,cp);
      if (large) {
        for (int yy=0; yy<32; ++yy)
          for (int xx=0; xx<large->advance; ++xx)
            if (large->rows[yy] & (0x80000000u>>xx)) pixel(x+xx,y+yy,black);
        x+=large->advance;
        continue;
      }
    }
    const Glyph *g=glyph(cp);
    if (!g) g=glyph('?');
    if (!g) return;
    for (int yy=0; yy<16; ++yy)
      for (int xx=0; xx<g->advance; ++xx)
        if (g->rows[yy] & (0x8000u>>xx))
          for (int sy=0; sy<scale; ++sy)
            for (int sx=0; sx<scale; ++sx) pixel(x+xx*scale+sx,y+yy*scale+sy,black);
    x += g->advance*scale;
  }
}
} // namespace plant
