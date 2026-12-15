"""Regenerate 1-bit UI assets offline with Pillow. --font accepts an alternate TTF."""
import argparse
from pathlib import Path
import re
from generate_font import chars as legacy_chars, large as legacy_large
from PIL import Image, ImageDraw, ImageFont
from page_icons import NAMES, bitmap

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--font", type=Path, default=ROOT / "font_source/NotoSansTC-wght.ttf")
parser.add_argument("--weight", type=int, default=600)
parser.add_argument("--pages-only", action="store_true", help="Only update the page renderer assets")
args = parser.parse_args()
src = (ROOT/"src/pages.cpp").read_text(encoding="utf-8")
literals = "".join(re.findall(r'"([^"\n]*)"', src))
numbers = "0123456789 .:/%+-#?°"
subsets = {
    15: literals + numbers + "ABCDEF",  # key-hint footer: deliberately smaller than the 18 px information text
    18: literals + numbers + "ABCDEF",
    24: numbers + "秒張卡明亮暗保留自訂智慧判斷數已讀到新你好，管理選單最近紀錄卡片清單新增刪除排程與秒數連線中斷AB觸摸查看紀錄澆水強制全部操作結果參數設定"
        # settings tiles and titles: values, fault names, group headers
        + "組停用m_按無土壤偏濕額度用完缺水感測箱時鐘故障記憶體未知逾停止暫校正硬輸入效間隔代碼時段量其他儲存",
    28: numbers + "正在澆水箱快沒了土壤偏濕感測器故障確定刪除卡？沒有收到資料智慧植栽照護站準備結算等待管理只剩位未知秒今日額度用盡控制警示請刷片操作成功儲存錯誤重複已滿最後找不到輸入無效達目標",
    32: "0123456789:-?",
}
out = ["// Generated with generate_page_assets.py; font: " + args.font.name + ", weight " + str(args.weight)]
font_bytes = index_bytes = icon_bytes = 0


def data(name, bits):
    out.append(f"static const uint8_t {name}[] = {{")
    for i in range(0,len(bits),24):
        out.append("  " + ",".join(map(str,bits[i:i+24])) + ",")
    out.append("};")


def load_font(size):
    font = ImageFont.truetype(str(args.font), size * 4)
    try:
        axes = font.get_variation_axes()
    except OSError:
        axes = []
    if axes:
        font.set_variation_by_axes([args.weight if a["name"] == b"Weight" else a["default"] for a in axes])
    return font


def raster(font, ch, advance, size):
    # Single baseline for each size, even when Latin and Han share a line.
    im = Image.new("L", (advance*4,size*4))
    ImageDraw.Draw(im).text((0, round(size*.858*4)), ch, font=font, fill=255, anchor="ls")
    return im.resize((advance,size), Image.Resampling.BOX).point(lambda p: 255 if p>=105 else 0, "1")


for size, chars in subsets.items():
    font = load_font(size)
    bits = bytearray()
    metrics = []
    for ch in sorted(set(chars)):
        advance = max(1,round(font.getlength(ch) / 4))
        if ch.isdigit():
            advance = round(font.getlength("0") / 4)
        glyph = raster(font,ch,advance,size)
        metrics.append((ord(ch),len(bits),advance))
        bits.extend(glyph.tobytes())
    assert len(bits) < 65536
    data(f"bits{size}", bits)
    out.append(f"static const PageGlyph glyphs{size}[] = {{")
    out.extend(f"  {{{cp},{offset},{w}}}," for cp,offset,w in metrics)
    out.append("};")
    font_bytes += len(bits)
    index_bytes += len(metrics)*6

out.append("enum class Icon { " + ", ".join(NAMES) + " };")
for size in (18,36):
    bits = b"".join(bitmap(n,size).tobytes() for n in NAMES)
    data(f"icons{size}", bits)
    icon_bytes += len(bits)

(ROOT/"src/page_assets.h").write_text("\n".join(out)+"\n", encoding="utf-8")
print(f"font bitmap {font_bytes} B + glyph index {index_bytes} B; {len(NAMES)} icons at 18/36 px = {icon_bytes} B")

if args.pages_only:
    raise SystemExit(0)

# The existing snapshot and diagnostic renderers use fixed-cell ABI tables.
# Keep their metrics and entry points while applying the same face and weight.
notice = out[0]
out = [notice, '#include "canvas.h"', 'namespace plant {']
for size, chars, suffix in [(16,legacy_chars|{"B"},""),(24,legacy_chars|{"B"},"24"),(32,legacy_large,"32")]:
    font=load_font(size)
    name="kFont"+suffix
    out.append(f"const Glyph{suffix} {name}[] = {{")
    for ch in sorted(chars):
        w=size//2 if ord(ch)<128 or (size==24 and ch=="°") else size
        glyph=raster(font,ch,w,size)
        rows=[sum((1<<(size-1-x)) for x in range(w) if glyph.getpixel((x,y))) for y in range(size)]
        out.append("  {%d,%d,{" % (ord(ch),w) + ",".join(hex(r)+"u" for r in rows)+"}},")
    out.append(f"}};\nconst size_t {name}Count=sizeof({name})/sizeof({name}[0]);")
(ROOT/"src/font_subset.cpp").write_text("\n".join(out+["}",""]),encoding="utf-8")

out=[notice,'#include "digit_font.h"','namespace plant {']
for size, chars in ((32,"0123456789.-"),(48,"0123456789:")):
    font=load_font(size)
    name=f"kDigits{size}"
    bits=bytearray()
    metrics=[]
    for ch in chars:
        w=round(font.getlength(ch)/4)
        metrics.append(f"  {{'{ch}',{w},{len(bits)}}},")
        bits.extend(raster(font,ch,w,size).tobytes())
    data(name+"Bits",bits)
    out.extend([f"static const BigGlyph {name}Glyphs[] = {{",*metrics,"};",
                f"const BigFont {name}={{{size},{round(size*.858)},{len(chars)},{name}Glyphs,{name}Bits}};"])
(ROOT/"src/digit_font.cpp").write_text("\n".join(out+["}",""]),encoding="utf-8")

