# -*- coding: utf-8 -*-
# 20260925 ZJH A8：重画程序图标 src/10应用/quartz.ico（石英晶体：六棱柱 + 尖顶，左右两色面，主题主色）。
# 用法（仓库根目录）：python scripts/make_icon.py        需要 Pillow
# 为什么留脚本：图标是画出来的而不是拿来的，改配色 / 改形状时照着改几个数重跑即可，不用再去找原图
from PIL import Image, ImageDraw

S = 1024                      # 超采样画布，最后缩到 256（小尺寸由 ICO 保存时逐级缩）
BG = (28, 34, 48, 255)        # 面板色 #1C2230（深色主题 colorPanel）
DARK = (43, 95, 168, 255)     # 主色 #2B5FA8（colorPrimary），左侧柱面
MID = (74, 134, 214, 255)     # 右侧柱面
TOPL = (91, 155, 234, 255)    # 尖顶左面
TOPR = (156, 197, 248, 255)   # 尖顶右面（受光面）
EDGE = (214, 232, 252, 255)   # 中棱高光：小尺寸时让"立体"读得出来

img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.rounded_rectangle([40, 40, S - 40, S - 40], radius=200, fill=BG)

cx = S // 2
apex = (cx, 150)                              # 尖顶
sl, sr = (cx - 170, 360), (cx + 170, 360)     # 肩（柱身顶端左右）
bl, br = (cx - 170, 790), (cx + 170, 790)     # 柱身底端左右
bot = (cx, 875)                               # 底部中点（略收尖）
ridge_top, ridge_bot = (cx, 400), (cx, 830)   # 正面中棱

d.polygon([sl, ridge_top, ridge_bot, bot, bl], fill=DARK)   # 柱身左面
d.polygon([ridge_top, sr, br, bot, ridge_bot], fill=MID)    # 柱身右面
d.polygon([apex, sl, ridge_top], fill=TOPL)                 # 尖顶左面
d.polygon([apex, ridge_top, sr], fill=TOPR)                 # 尖顶右面
d.line([apex, ridge_top, ridge_bot], fill=EDGE, width=18)   # 中棱

img.resize((256, 256), Image.LANCZOS).save(
    "src/10应用/quartz.ico",
    sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
print("src/10应用/quartz.ico 已写出")
