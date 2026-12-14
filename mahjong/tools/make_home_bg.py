#!/usr/bin/env python3
"""ホームの背景 img/home_bg.webp を作る。 背景の絵(ロゴなし)= tools/home_src/bg_new.webp。
  金の龍のロゴ(「AI本格麻雀」)は、 いまの img/home_bg.webp から 切りとって、 新しい背景の上に 重ねる。
  使い方: python3 tools/make_home_bg.py [ロゴを取る もとの home_bg.webp(ふつうは 省く)]
  ※ 2回目からは「ロゴを取るもと」も 新しい背景に なっているので、 ロゴの 取りなおしが いるときは git の古い home_bg.webp を 渡す"""
import os, sys
import numpy as np, cv2
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, '..')
OUTP = os.path.join(ROOT, 'img', 'home_bg.webp')
old = np.array(Image.open(sys.argv[1] if len(sys.argv) > 1 else OUTP).convert('RGB'))
new = np.array(Image.open(os.path.join(HERE, 'home_src', 'bg_new.webp')).convert('RGB').resize((1408, 792), Image.LANCZOS))
new = np.array(new)
H,W,_ = old.shape
x0,y0,x1,y1 = 10,0,800,360
roi = old[y0:y1,x0:x1]
hsv = cv2.cvtColor(roi, cv2.COLOR_RGB2HSV)
r,g,b = [roi[...,i].astype(int) for i in range(3)]
h,s,v = [hsv[...,i].astype(int) for i in range(3)]
K = lambda n: cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(n,n))
navy=(v<120)&(b>r+8); gold=(s>90)&(h>=8)&(h<=36)&(v>100)
white=(v>195)&(s<70); white[:, :max(0,125-x0)]=False
red=(s>110)&((h<10)|(h>165))&(v>80)
cand=((navy|gold|white|red).astype(np.uint8))*255
c=cv2.morphologyEx(cand,cv2.MORPH_CLOSE,K(25)); o=cv2.morphologyEx(c,cv2.MORPH_OPEN,K(41))
n,lab,st,_=cv2.connectedComponentsWithStats(o)
big=1+int(np.argmax(st[1:,cv2.CC_STAT_AREA])); hull=(lab==big).astype(np.uint8)*255
hull[:,max(0,652-x0):]=0; hull[max(0,322-y0):,:]=0
ff=hull.copy(); m2=np.zeros((hull.shape[0]+2,hull.shape[1]+2),np.uint8)
cv2.floodFill(ff,m2,(0,0),255); hull=cv2.bitwise_or(hull,cv2.bitwise_not(ff))
hull=cv2.dilate(hull,K(9))
M=cv2.GaussianBlur(hull.astype(np.float32)/255,(0,0),5.0)[...,None]
xs=(np.arange(roi.shape[1])+x0).astype(np.float32); ramp=np.clip((645-xs)/50.0,0,1)[None,:,None]; M=M*ramp
out=new.astype(np.float32).copy()
out[y0:y1,x0:x1]=roi*M+out[y0:y1,x0:x1]*(1-M)
Image.fromarray(np.clip(out,0,255).astype(np.uint8)).save(OUTP, quality=86, method=6)
print(hull.sum()//255, 'mask px bbox', cv2.boundingRect(hull))
