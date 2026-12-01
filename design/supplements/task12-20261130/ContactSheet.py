from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont
root=Path(__file__).resolve().parent
items=json.loads((root/'screens.json').read_text(encoding='utf-8'))
font=ImageFont.truetype('C:/Windows/Fonts/consola.ttf',16)
cols=4
sheet=Image.new('RGB',(cols*420,((len(items)+cols-1)//cols)*295),'#243342')
d=ImageDraw.Draw(sheet)
for i,s in enumerate(items):
    im=Image.open(root/s['group']/(s['file']+'.png')).convert('RGB')
    assert im.size==(s['width'],s['height'])
    im.thumbnail((400,250))
    x=(i%cols)*420+10;y=(i//cols)*295+32
    sheet.paste(im,(x,y))
    d.text((x,y-25),f"{s['file']}  {s['width']} x {s['height']}",font=font,fill='#E6EDF2')
sheet.save(root/'overview.png')
print(f'{len(items)} screens -> overview.png')
