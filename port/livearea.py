"""Generate original indexed pixel art for the Vita shell. Run with Python + Pillow."""
from PIL import Image,ImageDraw
from pathlib import Path
import math
base=Path(__file__).parent/'shell'
live=base/'livearea'/'contents'
live.mkdir(parents=True,exist_ok=True)
ink='#112141';dark='#162d54';aqua='#58ffcd';white='#fffbe7';gold='#ffcb48';orange='#ff8241';pink='#ff5068'
letters={
'K':[17,18,20,24,20,18,17],'U':[17,17,17,17,17,17,14],'R':[30,17,17,30,20,18,17],
'I':[31,4,4,4,4,4,31],'N':[17,25,25,21,19,19,17],' ':[0]*7}
def word(s,x,y,t,c):
 for j,l in enumerate(s):
  for row,b in enumerate(letters[l]):
   for i in range(5):
    if b&(16>>i):
     u=x+(j*6+i)*t+(6-row)*t//4
     d.rectangle((u,y+row*t,u+t-1,y+(row+1)*t-1),c)
def disk(x,y,r,c):d.ellipse((x-r,y-r,x+r,y+r),c)
def star(x,y,r,c):
 d.polygon([(x,y-r),(x+1,y-1),(x+r,y),(x+1,y+1),(x,y+r),(x-1,y+1),(x-r,y),(x-1,y-1)],c)
def rotor(x,y):
 for r,c in [(29,ink),(27,'#2871a2'),(25,'#113c66')]:disk(x,y,r,c)
 for a in range(0,360,90):
  d.arc((x-23,y-23,x+23,y+23),a+9,a+64,aqua,2)
  d.arc((x-26,y-26,x+26,y+26),a+18,a+42,white,1)
 for sign in (-1,1):
  def pt(u,v):return (x+sign*round(u*.84+v*.54),y+sign*round(v*.84-u*.54))
  for pad,color in [(2,ink),(0,orange)]:
   d.polygon([pt(1,-5-pad),pt(25+pad,-5-pad),pt(28+pad,-2),pt(28+pad,3+pad),pt(25,5+pad),pt(1,5+pad)],color)
  d.polygon([pt(3,-4),pt(25,-4),pt(27,-2),pt(27,1),pt(3,3)],gold)
  d.line([pt(8,-3),pt(24,-3)],white,2)
  for n in [17,22]:d.polygon([pt(n,-4),pt(n+2,-4),pt(n+4,4),pt(n+2,4)],pink)
 disk(x,y,11,ink);disk(x,y,9,white);disk(x,y,7,'#1394b8');disk(x,y-1,6,aqua)
 disk(x-2,y-3,2,white);disk(x+3,y+1,1,'#1382a1')
def field(w,h):
 global d,im
 im=Image.new('RGB',(w,h),ink);d=ImageDraw.Draw(im)
 for y in range(0,h,6):
  for x in range(y%12,w,12):d.point((x,y), '#244372')
 for n in range(-1,5):
  x=65*n
  d.line([(x-12,h),(x+15,h-27),(x+35,h-27),(x+52,h-44)],dark,6)
  d.line([(x,0),(x+15,15),(x+35,15),(x+52,32)],dark,6)
def output(path,size):
 out=im.resize(size,Image.Resampling.NEAREST).quantize(colors=256)
 out.putpalette((out.getpalette()+[0]*768)[:768])
 out.save(path,bits=8)
field(64,64);rotor(32,32);star(12,21,4,white);star(53,42,3,white)
output(base/'icon0.png',(128,128))
field(140,79)
for x,y,r in [(20,27,5),(117,23,4),(109,54,3),(28,47,3),(124,36,2),(39,18,2)]:star(x,y,r,gold)
rotor(70,39)
output(live/'startup.png',(280,158))
for w,h,name in [(210,125,live/'bg0.png'),(240,136,base/'pic0.png')]:
 field(w,h)
 for i in range(3):
  for a in [-1,1]:
   y=h-30+i*8
   x=0 if a==1 else w
   d.line([(x,y),(x+a*26,y),(x+a*45,y-19),(x+a*51,y-19)],['#3171ab',aqua,gold][i],3)
 for i in [-1,1]:
  x=w//2+80*i
  for u,v,r,c in [(0,33,4,white),(10,59,3,aqua),(-10,47,2,gold),(-8,68,4,gold)]:star(x+u*i,v,r,c)
 if w==210:
  word('KURU KURU',w//2-53,4,2,aqua)
  word('KURURIN',w//2-64,22,3,'#a84152')
  word('KURURIN',w//2-64,20,3,gold)
 else:
  rotor(120,49)
  word('KURU KURU',67,84,2,aqua)
  word('KURURIN',56,104,3,'#a84152')
  word('KURURIN',56,102,3,gold)
 output(name,(w*4,h*4))
(live/'template.xml').write_text('''<?xml version="1.0" encoding="UTF-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
 <livearea-background><image>bg0.png</image></livearea-background>
 <gate><startup-image>startup.png</startup-image></gate>
</livearea>
''')

