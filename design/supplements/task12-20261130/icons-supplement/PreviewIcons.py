"""Render the 1:1 specimen from exported assets, never from cropped screenshots."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
root = Path(__file__).resolve().parent
names = ['app','module-scl-analysis','module-model-read','module-ied-sim','module-monitor','module-observe','module-diagnostics','module-settings','module-help']
sizes = [16,20,24,32,64]
canvas = Image.new('RGB', (1050, 1520))
draw = ImageDraw.Draw(canvas)
font = ImageFont.truetype('C:/Windows/Fonts/consola.ttf', 14)
title = ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf', 22)
for ti, theme in enumerate(['dark', 'light']):
    top = ti*760
    bg, fg, accent = ('#0B1219','#E6EDF2','#35C2E8') if theme=='dark' else ('#F2F5F7','#15202A','#0E85A8')
    draw.rectangle((0,top,1050,top+760),fill=bg)
    draw.text((24,top+16),f'Task12 A | {theme} | actual pixel size (view at 100%)',font=title,fill=fg)
    draw.text((24,top+52),'File name                          16     20     24     32      64       Rail 20px',font=font,fill=fg)
    for row,name in enumerate(names):
        y=top+88+row*72
        draw.text((24,y+22),name,font=font,fill=fg)
        for size,x in zip(sizes,[365,435,505,575,655]):
            icon=Image.open(root/theme/'png'/str(size)/(name+'.png')).convert('RGBA')
            assert icon.size == (size,size)
            canvas.paste(icon,(x,y+(64-size)//2),icon)
        for selected,x in [(False,795),(True,855)]:
            if selected:
                draw.rectangle((x,y+12,x+47,y+51),fill=('#102732' if theme=='dark' else '#DDEDF1'),outline=accent,width=1)
                draw.rectangle((x,y+12,x+1,y+51),fill=accent)
            icon=Image.open(root/theme/'png'/'20'/(name+'.png')).convert('RGBA')
            canvas.paste(icon,(x+14,y+22),icon)
    draw.text((24,top+740),'Mechanical export only; Qt small-size, optical and high-DPI review pending. Existing ICO retained.',font=font,fill=fg)
canvas.save(root/'preview-1x.png')
print('preview-1x.png: 1050x1520; all icon images pasted at native pixel size')
