import numpy as np
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

OUT=Path('measured_frequency_response.png')
# measured values; 70/80/90 kHz shown as three points at 415mVpp
meas=[(20e3,415),(30e3,415),(50e3,415),(70e3,415),(80e3,415),(90e3,415),(100e3,415),(150e3,422),(200e3,422),(250e3,422),(300e3,422),(350e3,422),(400e3,422),(430e3,415),(450e3,415),(500e3,409),(550e3,384),(570e3,365),(620e3,297),(660e3,224),(700e3,159.4),(800e3,62.4),(1e6,15),(5e6,9.4)]
ref=415.0
f=np.array([p[0] for p in meas]); v=np.array([p[1] for p in meas]); db=20*np.log10(v/ref)
W,H=2400,1320; L,R,T,B=150,95,80,145; PW,PH=W-L-R,H-T-B
font_path=r'C:\Windows\Fonts\msyh.ttc'
def F(s,b=False): return ImageFont.truetype(font_path,s,index=1 if b else 0)
f10,f11,f12,f14,f16=[F(x) for x in (20,22,24,28,32)]; ft=F(44,True)
black=(12,12,12); red=(203,61,61); blue=(49,105,166); grid=(207,207,207); axis=(144,149,154); teal=(169,223,231)
img=Image.new('RGB',(W,H),'white');d=ImageDraw.Draw(img);d.rectangle((L,T,W-R,H-B),fill=(251,251,251))
FMIN,FMAX=1e4,5e6;YMIN,YMAX=-40,5;lo,hi=np.log10(FMIN),np.log10(FMAX)
def X(x):return L+(np.log10(x)-lo)/(hi-lo)*PW
def Y(y):return T+(YMAX-y)/(YMAX-YMIN)*PH
def center(x,y,s,font):d.text((x-d.textlength(s,font=font)/2,y),s,font=font,fill=black)
# shaded regions
d.rectangle((X(1e4),T,X(5e5),H-B),fill=teal)
d.rectangle((X(1e6),Y(-40),X(5e6),H-B),fill=teal)
# grids
for yy in range(-40,6,5):
 d.line((L,Y(yy),W-R,Y(yy)),fill=grid,width=2 if yy%10==0 else 1)
 if yy%10==0: d.text((L-25-d.textlength(str(yy),font=f14),Y(yy)-14),str(yy),font=f14,fill=black)
maj=[1e4,2e4,5e4,1e5,2e5,5e5,1e6,2e6,5e6]
for fx in [z*i for z in [1e4,1e5,1e6] for i in range(1,10) if FMIN<=z*i<=FMAX]:d.line((X(fx),T,X(fx),H-B),fill=(224,224,224),width=1)
for fx in maj:d.line((X(fx),T,X(fx),H-B),fill=grid,width=2)
def flab(x): return f'{x/1e6:g}M' if x>=1e6 else f'{x/1e3:g}k'
for fx in maj:center(X(fx),H-B+14,flab(fx),f14)
for seg in [(L,T,W-R,T),(L,H-B,W-R,H-B),(L,T,L,H-B),(W-R,T,W-R,H-B)]:d.line(seg,fill=axis,width=3)
d.line((L,Y(0),W-R,Y(0)),fill=black,width=2);d.line((L,Y(-3),W-R,Y(-3)),fill=(100,100,100),width=1)
# trace: monotone cubic Hermite interpolation in log-frequency space.
# It creates a smooth display curve without overshoot; measurement markers remain the raw data.
def pchip_slopes(x, y):
    h = np.diff(x); delta = np.diff(y) / h
    m = np.zeros_like(y)
    m[0] = delta[0]; m[-1] = delta[-1]
    for i in range(1, len(y)-1):
        if delta[i-1] * delta[i] <= 0:
            m[i] = 0.0
        else:
            w1 = 2*h[i] + h[i-1]; w2 = h[i] + 2*h[i-1]
            m[i] = (w1+w2) / (w1/delta[i-1] + w2/delta[i])
    return m
xlog = np.log10(f); slopes = pchip_slopes(xlog, db)
xq = np.linspace(xlog.min(), xlog.max(), 1500)
yq = np.empty_like(xq)
for j, xx in enumerate(xq):
    i = min(np.searchsorted(xlog, xx)-1, len(xlog)-2)
    i = max(i, 0)
    h = xlog[i+1]-xlog[i]; t=(xx-xlog[i])/h
    h00=2*t**3-3*t**2+1; h10=t**3-2*t**2+t; h01=-2*t**3+3*t**2; h11=t**3-t**2
    yq[j] = h00*db[i] + h10*h*slopes[i] + h01*db[i+1] + h11*h*slopes[i+1]
d.line([(X(10**xx),Y(yy)) for xx,yy in zip(xq,yq)],fill=blue,width=4,joint='curve')
pts=[(X(x),Y(y)) for x,y in zip(f,db)]
for x,y in pts:
 d.ellipse((x-6,y-6,x+6,y+6),fill='white',outline=red,width=3)
# labels
center((L+W-R)/2,18,'调理电路实测频幅特性',ft)
center(X(1.4e5),T+12,'有效通带：≤ 500 kHz',f14)
center(X(2.2e6),Y(-38)+35,'高频测量地板区域',f14)
center(X(2.2e6),Y(-38)+72,'（1 MHz 以后，Vpp 读数受底噪/串扰影响）',f11)
d.text((L+28,Y(0)-34),'低频基准 = 415 mVpp（0 dB）',font=f12,fill=black)
d.text((X(2.2e5),Y(-3)+10),'−3 dB',font=f12,fill=black)
# key points labels
for fx, label, dx, dy in [(500e3,'500 kHz\n409 mVpp / −0.13 dB',-210,45),(620e3,'620 kHz\n297 mVpp / −2.91 dB',-120,85),(700e3,'700 kHz\n159.4 mVpp / −8.31 dB',35,50),(1e6,'1 MHz\n15.0 mVpp / −28.84 dB',45,-78),(5e6,'5 MHz\n9.4 mVpp / −32.90 dB',-380,-72)]:
 y=20*np.log10(dict(meas)[fx]/ref);px,py=X(fx),Y(y);tx,ty=px+dx,py+dy;lines=label.split('\n');bw=max(d.textlength(z,font=f11) for z in lines)+24;bh=65
 d.line((px,py,tx+(0 if dx>0 else bw),ty+bh/2),fill=(75,75,75),width=2)
 d.rounded_rectangle((tx,ty,tx+bw,ty+bh),radius=8,fill='white',outline=(165,165,165),width=2)
 for i,line in enumerate(lines):d.text((tx+12,ty+8+28*i),line,font=f11,fill=black)
# axis labels
center((L+W-R)/2,H-68,'频率（Hz，对数坐标）',f16)
tmp=Image.new('RGBA',(300,60),(255,255,255,0));ImageDraw.Draw(tmp).text((0,8),'相对幅度（dB）',font=f16,fill=black);tmp=tmp.rotate(90,expand=True);img.paste(tmp,(25,(H-tmp.height)//2),tmp)
# legend and footer
d=ImageDraw.Draw(img);d.line((L+28,H-B-53,L+95,H-B-53),fill=blue,width=4);d.ellipse((L+55,H-B-59,L+67,H-B-47),fill='white',outline=red,width=3);d.text((L+110,H-B-68),'实测点（平滑曲线仅用于展示）',font=f11,fill=black)
footer='注：5 MHz 理论滤波输出应远低于实测 9.4 mVpp，因此该点用于估计测试链路底噪/串扰地板，而非真实通带响应。'
d.text((W-R-d.textlength(footer,font=f10),H-B-28),footer,font=f10,fill=(65,65,65))
img.save(OUT);print(OUT.resolve())

