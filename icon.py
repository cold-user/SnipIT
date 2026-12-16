"""Rebuild src/snipit.ico with Python 3 and Pillow. Not needed for normal builds."""
from PIL import Image,ImageDraw
from pathlib import Path
import math
im=Image.new("RGBA",(512,512))
d=ImageDraw.Draw(im)
d.rounded_rectangle((12,12,500,500),radius=125,fill="#142338")
# A loop of cord extending from a small selection handle.
p=[]
for i in range(330):
    a=math.radians(104+i)
    x,y=166*math.cos(a),116*math.sin(a)
    p.append((250+int(.94*x+.34*y),215+int(.94*y-.34*x)))
d.line(p,fill="#5BEAC9",width=43,joint="curve")
d.line([(255,338),(225,390),(241,414),(316,416),(388,381)],fill="#5BEAC9",width=37,joint="curve")
d.rounded_rectangle((219,294,304,371),radius=25,fill="#F5F8FF")
im=im.resize((256,256),Image.Resampling.LANCZOS)
im.save(Path(__file__).parent/"src/snipit.ico",sizes=[(i,i) for i in [16,20,24,32,40,48,64,128,256]])

