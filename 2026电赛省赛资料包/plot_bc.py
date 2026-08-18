import numpy as np
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
OUT = Path('bc_cascade_8th_lowpass_simulation.png')
W,H=2400,1320; L,R,T,B=150,95,80,145; PW,PH=W-L-R,H-T-B
bg=(251,251,251); grid=(207,207,207); axis=(144,149,154); black=(12,12,12); teal=(169,223,231); red=(211,64,64)
font_path=r'C:\Windows\Fonts\msyh.ttc'
def F(size,bold=False): return ImageFont.truetype(font_path,size,index=1 if bold else 0)
f10,f12,f14,f16=[F(i) for i in (20,24,28,32)]; fb18=F(44,True)
img=Image.new('RGB',(W,H),'white');d=ImageDraw.Draw(img);d.rectangle((L,T,W-R,H-B),fill=bg)
secs=[(663e3,.50),(650e3,.61),(651e3,.90),(652e3,2.54)]
def rdb(f):
 w=2*np.pi*f;h=1+0j
 for f0,q in secs:
  w0=2*np.pi*f0;h*=w0*w0/((w0*w0-w*w)+1j*w*w0/q)
 return 20*np.log10(abs(h))
FMIN,FMAX=1e5,5e6;YMIN,YMAX=-105,10;lo,hi=np.log10(FMIN),np.log10(FMAX)
def X(f):return L+(np.log10(f)-lo)/(hi-lo)*PW
def Y(a):return T+(YMAX-a)/(YMAX-YMIN)*PH
d.rectangle((X(1e5),T,X(5e5),H-B),fill=teal);d.rectangle((X(1.5e6),Y(-85),X(5e6),H-B),fill=teal)
for yy in range(-100,11,10):
 y=Y(yy);d.line((L,y,W-R,y),fill=grid,width=2);s=str(yy);d.text((L-25-d.textlength(s,font=f14),y-14),s,font=f14,fill=(25,25,25))
maj=[1e5,2e5,5e5,1e6,2e6,5e6]
for fx in [z*i for z in [1e5,1e6] for i in range(1,10) if FMIN<=z*i<=FMAX]:d.line((X(fx),T,X(fx),H-B),fill=(224,224,224),width=1)
for fx in maj:d.line((X(fx),T,X(fx),H-B),fill=grid,width=2)
def lab(f):return f'{f/1e6:g}M' if f>=1e6 else f'{f/1e3:g}k'
for fx in maj:
 s=lab(fx);d.text((X(fx)-d.textlength(s,font=f14)/2,H-B+14),s,font=f14,fill=(25,25,25))
for seg in [(L,T,W-R,T),(L,H-B,W-R,H-B),(L,T,L,H-B),(W-R,T,W-R,H-B)]:d.line(seg,fill=axis,width=3)
for val in [0,-3,-40]:d.line((L,Y(val),W-R,Y(val)),fill=black if val==0 else (110,110,110),width=2 if val==0 else 1)
refs=[(5e5,'500 kHz',4.3),(650e3,'约 650 kHz',-19),(1e6,'1 MHz',-37),(1.5e6,'1.5 MHz',-65)]
for fx,label,ly in refs:
 d.line((X(fx),T,X(fx),H-B),fill=(115,115,115),width=1);tw=d.textlength(label,font=f12);d.rectangle((X(fx)-tw/2-5,Y(ly)-5,X(fx)+tw/2+5,Y(ly)+28),fill='white');d.text((X(fx)-tw/2,Y(ly)),label,font=f12,fill=(20,20,20))
freq=np.logspace(lo,hi,4000)
visible=[]
for ff in freq:
    pt=(X(ff),Y(rdb(ff)))
    if T <= pt[1] <= H-B:
        visible.append(pt)
    elif len(visible) > 1:
        d.line(visible,fill=black,width=5,joint='curve')
        visible=[]
if len(visible) > 1:
    d.line(visible,fill=black,width=5,joint='curve')
def ctext(x,y,s,font,fill=black):d.text((x-d.textlength(s,font=font)/2,y),s,font=font,fill=fill)
ctext((L+W-R)/2,18,'B + C 级联八阶低通滤波器：仿真频幅特性',fb18);ctext(X(2.25e5),T+8,'通带区间',f14);ctext(X(2.5e6),Y(-85)+180,'阻带区间',f16);ctext(X(2.5e6),Y(-85)+225,'（1.5 MHz 以上）',f14)
d.text((L+28,Y(0)-34),'增益 = 0 dB',font=f12,fill=black);d.text((X(2.2e5),Y(-3)+9),'−3 dB 截止附近',font=f12,fill=black);d.text((X(2.1e6),Y(-40)-36),'−40 dB',font=f12,fill=black)
ctext((L+W-R)/2,H-68,'频率（Hz）',f16);tmp=Image.new('RGBA',(300,60),(255,255,255,0));ImageDraw.Draw(tmp).text((0,8),'幅度（dB）',font=f16,fill=black);tmp=tmp.rotate(90,expand=True);img.paste(tmp,(25,(H-tmp.height)//2),tmp);d=ImageDraw.Draw(img)
def callout(fx,text,tx,ty):
 px,py=X(fx),Y(rdb(fx));d.ellipse((px-7,py-7,px+7,py+7),fill=red);lines=text.split('\n');bw=max(d.textlength(x,font=f12) for x in lines)+24;bh=len(lines)*32+18;d.line((px,py,tx,ty+bh/2),fill=(75,75,75),width=2);d.rounded_rectangle((tx,ty,tx+bw,ty+bh),radius=9,fill='white',outline=(165,165,165),width=2)
 for i,line in enumerate(lines):d.text((tx+12,ty+9+i*32),line,font=f12,fill=black)
v=rdb(5e5);callout(5e5,f'{v:.2f} dB\n（约 {100*(1-10**(v/20)):.1f}% 幅度衰减）',X(3.1e5),Y(-16));callout(1e6,f'{rdb(1e6):.1f} dB',X(1.12e6),Y(-28));callout(1.5e6,f'{rdb(1.5e6):.1f} dB',X(1.70e6),Y(-57))
footer='模型：H(s)=∏ ω₀²/[s²+(ω₀/Q)s+ω₀²]；采用 B1/B2/C1/C2 表中实际 f₀ 与 Q 计算';d.text((W-R-d.textlength(footer,font=f10),H-B-30),footer,font=f10,fill=(65,65,65))
img.save(OUT);print(OUT.resolve())

