"""Convert the default-orientation host test's PBMs into the panel deliverables."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

display = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("prefix", type=Path, help="PreviewPath passed to test_host.ps1")
args = parser.parse_args()
dest = display / "previews"
names = "idle watering attention approval user-mode admin-menu history cards add-card delete-card schedule paused offline boot history-category card-history force-watering parameters".split()
captions = "待機 澆水中 需要注意 等待管理卡 選擇模式 管理選單 澆水紀錄 卡片清單 新增卡片 刪除卡片 排程與秒數 排程暫停 連線中斷 開機 查看紀錄選類別 卡片紀錄 強制澆水 參數設定".split()
sheet = Image.new("RGB", (4*270+12,((len(names)+3)//4)*234+12), "#ececea")
draw = ImageDraw.Draw(sheet)
font = ImageFont.truetype(str(display/"font_source/NotoSansTC-wght.ttf"),17)
font.set_variation_by_axes([600])
for i,(name,caption) in enumerate(zip(names,captions),1):
    with Image.open(f"{args.prefix}-page-{i}.pbm") as page:
        assert page.mode == "1" and page.size == (400,300)
        page.save(dest/f"page-{i:02d}-{name}.png")
        if i==1:
            page.resize((1200,900),Image.Resampling.NEAREST).save(dest/"page-01-idle-3x.png")
        x,y = 12+(i-1)%4*270,12+(i-1)//4*234
        sheet.paste(page.convert("L").resize((256,192),Image.Resampling.LANCZOS),(x,y))
        draw.text((x+1,y+195),f"{i:02d}　{caption}",font=font,fill="#20201f")
sheet.save(dest/"pages-sheet.png")

