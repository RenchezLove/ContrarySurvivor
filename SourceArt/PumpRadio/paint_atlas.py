"""Original UI and enamel atlas for the pump station prop. Run with Pillow."""
import math
import random
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

base = Path(__file__).parent
im = Image.new("RGB", (512, 512), (85, 87, 67))
d = ImageDraw.Draw(im)
rng = random.Random(632)
cream = (226, 214, 168)
dark = (35, 40, 35)
olive = (99, 108, 80)

def font(size):
    return ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf", size)

def label(x, y, value, size=11, color=cream, anchor="mm"):
    d.text((x, y), value, font=font(size), fill=color, anchor=anchor)

def surface(rect, color):
    x0, y0, x1, y1 = rect
    d.rectangle(rect, fill=color)
    for _ in range((x1-x0)*(y1-y0)//28):
        x, y = rng.randint(x0, x1), rng.randint(y0, y1)
        delta = rng.choice((-8,-5,4,8))
        d.point((x, y), tuple(max(0, min(255, v+delta)) for v in color))
    for _ in range((x1-x0)//3):
        x = rng.randint(x0+1,x1-1)
        y = rng.choice((y0+rng.randint(0,2), y1-rng.randint(0,2)))
        d.line((x,y,min(x1,x+rng.randint(1,4)),y), fill=(154,145,111))

def screw(x,y):
    d.ellipse((x-3,y-3,x+3,y+3),fill=(43,42,36))
    d.line((x-1,y+1,x+1,y-1),fill=(157,150,122))

# Front panel; meter, illuminated tuning scale, range of the two knobs and sockets.
surface((2,2,380,212), olive)
d.rounded_rectangle((7,6,375,208),radius=6,outline=(139,142,107),width=2)
for x in (13,369):
    for y in (12,201):
        screw(x,y)
label(76,17,"УЗЕЛ СВЯЗИ  /  04",12)
d.rounded_rectangle((22,30,123,97),radius=5,fill=dark)
d.rounded_rectangle((27,35,118,92),radius=3,fill=(202,189,141))
for i in range(13):
    a = math.radians(218+i*8.6)
    cx,cy=73,100
    d.line((cx+50*math.cos(a),cy+50*math.sin(a),cx+44*math.cos(a),cy+44*math.sin(a)),fill=(50,50,43),width=2)
d.line((73,94,92,55),fill=(148,64,43),width=2)
label(73,75,"УРОВЕНЬ",8,dark)
d.rounded_rectangle((139,29,351,80),radius=4,fill=dark)
d.rectangle((145,35,345,73),fill=(200,176,112))
for i in range(49):
    x=149+i*4
    d.line((x,39,x,51 if i%4==0 else 46),fill=(60,62,49),width=1)
for i in range(7):
    label(156+i*29,62,str(2+i),11,dark)
d.line((251,36,251,73),fill=(161,53,39),width=3)
label(243,17,"ПОЛЕВАЯ РАДИОСТАНЦИЯ",12)
for x,y,r,title in ((202,135,37,"НАСТРОЙКА"), (304,140,26,"УСИЛЕНИЕ")):
    for i in range(17):
        a = math.radians(140 + i*16)
        d.line((x+r*math.cos(a),y+r*math.sin(a),x+(r+4)*math.cos(a),y+(r+4)*math.sin(a)),fill=cream,width=2)
    label(x,190,title,10)
label(48,115,"ТАНГЕНТА",8)
label(112,115,"СЕТЬ",8)
d.rectangle((87,169,141,197),fill=(61,64,54),outline=(150,146,122))
label(114,183,"04 · 217",10)

# Radio lid and ventilation perforations, readable from the top-down gameplay camera.
surface((2,223,380,372), (83,92,67))
for row in range(5):
    for col in range(13):
        x,y=129+col*15,245+row*7
        d.rounded_rectangle((x,y,x+10,y+3),radius=2,fill=(42,48,38))
d.rectangle((263,300,360,346),fill=(68,77,57),outline=(124,132,97),width=1)
label(312,312,"РАДИОУЗЕЛ",10,(182,179,134))
label(312,331,"04",22,(191,186,141))
for x in (15,366):
    for y in (234,359):
        screw(x,y)

# Recorder face (the line is a reel-to-reel transport path).
surface((391,2,509,210),(104,110,93))
d.rectangle((396,8,504,204),outline=(144,145,119),width=2)
label(450,22,"ЗАПИСЬ",14)
d.line([(417,80),(419,130),(433,145),(471,145),(487,130),(484,80)],fill=(64,49,39),width=3)
d.rounded_rectangle((428,131,475,151),radius=3,fill=(56,62,56))
d.rectangle((436,138,468,144),fill=(149,141,112))
for i in range(4):
    x=401+i*25
    d.rectangle((x,165,x+18,188),fill=(157,66,48) if i==0 else (46,50,44))
    if i==0:d.ellipse((x+5,171,x+13,179),fill=cream)
    elif i==1:d.polygon([(x+5,171),(x+5,180),(x+13,175)],fill=cream)
    elif i==2:d.rectangle((x+5,171,x+12,178),fill=cream)
    else:
        for xx in (x+5,x+10):d.line((xx,171,xx,179),fill=cream,width=2)
for x in (396,503):
    for y in (7,203):screw(x,y)

# Microphone grille and reel caps.
surface((391,219,509,310),(48,52,47))
for yy in range(236,279,7):
    d.rounded_rectangle((409,yy,491,yy+4),radius=2,fill=(22,25,24))
label(450,295,"ПЕРЕДАЧА",10,(156,154,125))
for left,color in ((390,(157,151,121)),(452,(116,127,117))):
    cx,cy=left+29,346
    d.ellipse((cx-28,cy-28,cx+28,cy+28), fill=color, outline=(58,62,53),width=2)
    for n in range(3):
        a=math.radians(90+n*120)
        x,y=cx+15*math.cos(a),cy+15*math.sin(a)
        d.ellipse((x-5,y-6,x+5,y+6),fill=(51,47,38))
    d.ellipse((cx-4,cy-4,cx+4,cy+4),fill=(207,196,159))

palette=[(76,85,62),(93,102,76),(51,58,47),(43,46,41),(80,83,70),(135,135,109),(180,163,112),(154,65,46)]
for i,c in enumerate(palette):
    surface((i*64+1,388,i*64+62,509),c)
im.save(base/'T_FieldRadio_Color.png',optimize=True)
