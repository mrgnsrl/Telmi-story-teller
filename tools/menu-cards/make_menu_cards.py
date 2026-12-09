#!/usr/bin/env python3
"""Builds the start menu cards (src/storyTeller/res/menu*.png).

Run: python3 tools/menu-cards/make_menu_cards.py [--preview DIR]
Needs Python 3 with Pillow and numpy, and rsvg-convert (librsvg) for the dragon.
See README.md for how to add a new card.
"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scene import *
from dragon import render

CARDS=[]   # (scene name, badge pictogram, output file)
def card(name, kind, out):
    def deco(fn): CARDS.append((name, kind, out, fn)); return fn
    return deco

def savep(c, name):
    return c.resize((W,H),Image.LANCZOS)

def place_dragon(c, pose, ox, oy, s, flip=False, extra=''):
    im,(px,py)=render(pose, s*S, flip=flip, extra=extra)
    c.alpha_composite(im,(int(ox*S-px),int(oy*S-py)))



# ---------- Reprendre: sitting, the console in both paws, back where it stopped
@card('resume','play','menuResume.png')
def scene_resume():
    c=canvas(); d=ImageDraw.Draw(c)
    for i,(x,y) in enumerate([(30,450),(64,460),(98,446),(132,456)]):
        a=(255,181,0,90+i*35)
        d.ellipse(P([x-9,y-6,x+9,y+8]),fill=a)
        for (tx,ty) in [(-9,-12),(0,-16),(9,-12)]: d.ellipse(P([x+tx-4,y+ty-4,x+tx+4,y+ty+4]),fill=a)
    L_=layer(); ImageDraw.Draw(L_).ellipse(P([220,410,470,440]),fill=(15,6,26,150)); c.alpha_composite(L_.filter(ImageFilter.GaussianBlur(6*S)))
    sc=0.78; ox,oy=330,425
    softglow(c,ox+112*sc,oy-148*sc,52,strength=150)
    pose=dict(eyes='open',head_rot=10,near=(62,-48,-30),far=(60,-30),console=(112,-152,96,-6,'play'),far_paw=(146,-166,-70))
    place_dragon(c,pose,ox,oy,sc)
    stars(c,[(330,70,10),(430,110,7),(600,80,9),(250,110,7),(590,330,6),(520,60,6)])
    return savep(c,'resume')



# ---------- Histoires: sitting on the couch (side view), feet dangling, reading on the console
@card('stories','book','menuStories.png')
def scene_stories():
    c=canvas(); d=ImageDraw.Draw(c)
    softglow(c,565,170,40,strength=120); d=ImageDraw.Draw(c)
    d.rectangle(P([561,190,567,400]),fill=frameD); d.ellipse(P([541,396,587,408]),fill=frameD)
    d.polygon(P([535,190,593,190,579,140,549,140]),fill=(255,226,140,255))
    # couch seen from the side: backrest on the left, armrest behind, seat facing right
    d.rounded_rectangle(P([120,250,320,330]),radius=26*S,fill=violetD)          # far armrest / back of the seat
    d.rounded_rectangle(P([96,170,176,400]),radius=34*S,fill=violet)            # backrest
    d.rounded_rectangle(P([150,330,326,384]),radius=18*S,fill=violetL)          # seat cushion
    d.rounded_rectangle(P([150,372,326,404]),radius=10*S,fill=violet)           # base
    d.rectangle(P([164,404,176,428]),fill=frameD); d.rectangle(P([302,404,314,428]),fill=frameD)
    sc=0.70; ox,oy=262,336
    pose=dict(eyes='open',legs='couch',tail='none',head_rot=12,near=(64,-50,-30),far=(60,-30),console=(112,-152,96,-4,'book'),far_paw=(146,-166,-70))
    place_dragon(c,pose,ox,oy,sc)
    stars(c,[(330,60,9),(430,90,7),(250,110,6),(610,60,8)])
    return savep(c,'stories')



# ---------- Musique: dancing on its hind legs, the console held high
@card('music','note','menuMusic.png')
def scene_music():
    c=canvas(); d=ImageDraw.Draw(c)
    for (x0,col) in [(150,(255,181,0,40)),(490,(190,120,255,40))]:
        L_=layer(); ImageDraw.Draw(L_).polygon(P([x0-8,0,x0+8,0,320+(x0-320)*0.2+90,430,320+(x0-320)*0.2-90,430]),fill=col)
        c.alpha_composite(L_.filter(ImageFilter.GaussianBlur(6*S)))
    d=ImageDraw.Draw(c)
    rows=4; cols=7; top=360; bot=480; xl0,xr0=170,470; xl1,xr1=-40,680
    for i in range(rows):
        t0=i/rows; t1=(i+1)/rows; y0=top+(bot-top)*t0; y1=top+(bot-top)*t1
        for j in range(cols):
            def X(t,jj): l=xl0+(xl1-xl0)*t; r_=xr0+(xr1-xr0)*t; return l+(r_-l)*jj/cols
            q=[X(t0,j),y0,X(t0,j+1),y0,X(t1,j+1),y1,X(t1,j),y1]; lit=(i+j)%2==0
            col=(255,181,0,255) if lit and (i*3+j)%4==0 else ((150,90,210,255) if lit else (60,28,92,255))
            d.polygon(P(q),fill=col,outline=dark)
    d.line(P([320,0,320,40]),fill=(200,190,220,255),width=2*S)
    softglow(c,320,72,30,color=(230,220,255),strength=90); d=ImageDraw.Draw(c)
    d.ellipse(P([290,42,350,102]),fill=(200,190,225,255))
    for k in range(-3,4):
        hw=math.sqrt(max(0,900-(k*8)**2)); d.line(P([320-hw,72+k*8,320+hw,72+k*8]),fill=(140,125,175,255),width=S)
    for k in range(-3,4):
        d.arc(P([320-abs(k)*9.5,42,320+abs(k)*9.5,102]),90 if k<0 else 270,270 if k<0 else 450,fill=(140,125,175,255),width=S)
    d.ellipse(P([300,52,312,62]),fill=(255,255,255,255))
    L_=layer(); ImageDraw.Draw(L_).ellipse(P([230,398,420,420]),fill=(15,6,26,150)); c.alpha_composite(L_.filter(ImageFilter.GaussianBlur(5*S)))
    sc=0.70; ox,oy=300,372
    pose=dict(eyes='happy',mouth='sing',legs='stand',tail='swing',body_rot=-6,head_rot=-6,
              near=(-12,-14,-60),console=(10,-26,74,10,'note'),hold=True)
    place_dragon(c,pose,ox,oy,sc)
    d=ImageDraw.Draw(c)
    for (cx,cy,r0,a0,a1) in [(300,250,96,150,210),(300,250,110,155,205)]:
        d.arc(P([cx-r0,cy-r0,cx+r0,cy+r0]),a0,a1,fill=(255,214,110,255),width=4*S)
    for (x,y,s_) in [(560,210,36),(585,300,26),(150,170,32),(470,90,24),(420,60,20)]: note(d,x,y,s_)
    stars(c,[(600,60,8),(240,60,6),(620,360,6)])
    return savep(c,'music')



# ---------- Mode nuit: sitting up in bed with headphones, the console on its lap
@card('night','headphones','menuNightMode.png')
def scene_night():
    c=canvas(); d=ImageDraw.Draw(c)
    d.rounded_rectangle(P([430,40,606,196]),radius=10*S,fill=frame)
    d.rectangle(P([442,52,594,184]),fill=(22,10,40,255))
    d.ellipse(P([520,66,566,112]),fill=(255,214,110,255)); d.ellipse(P([534,58,576,100]),fill=(22,10,40,255))
    for (x,y,r_) in [(470,80,5),(478,150,4),(560,160,5),(500,120,3)]: star(d,x*S,y*S,r_*S,orange)
    d.rectangle(P([515,52,521,184]),fill=frame); d.rectangle(P([442,115,594,121]),fill=frame)
    d.rounded_rectangle(P([50,190,94,420]),radius=20*S,fill=frame)
    d.rounded_rectangle(P([60,206,84,320]),radius=10*S,fill=frameD)
    d.rectangle(P([84,334,540,374]),fill=cream)
    d.rectangle(P([84,374,560,394]),fill=frame)
    d.rectangle(P([96,394,106,420]),fill=frameD); d.rectangle(P([530,394,540,420]),fill=frameD)
    d.rounded_rectangle(P([88,204,170,346]),radius=26*S,fill=pale)
    sc=0.66; ox,oy=215,372
    pose=dict(eyes='happy',headphones=True,near=(66,-30,-20),far=(60,-30),console=(106,-112,74,-14,'moon'),far_paw=(128,-124,-70))
    back=dict(pose,parts=['wing','tail','legs','torso','head','far'])
    front=dict(pose,parts=['console','near','far_paw'])
    cable='<path d="M100,-150 C96,-180 70,-190 40,-200 C20,-206 14,-226 30,-248" stroke="#FFE7AA" stroke-width="3" fill="none" stroke-linecap="round"/>'
    place_dragon(c,back,ox,oy,sc)
    L_=layer(); bd=ImageDraw.Draw(L_)
    poly=[(132,338),(140,306),(190,300),(260,294),(330,284),(400,284),(452,300),(510,314),(540,332),(540,398),(130,398)]
    bd.polygon(P(sum(map(list,poly),[])),fill=violet)
    bd.line(P(sum(map(list,poly[1:9]),[])),fill=pale,width=6*S,joint='curve')
    for (x,y,r_) in [(200,346,11),(300,372,9),(380,330,12),(470,362,9),(440,306,7),(250,318,7)]: star(bd,x*S,y*S,r_*S,orange)
    c.alpha_composite(L_)
    place_dragon(c,front,ox,oy,sc,extra=cable)
    d=ImageDraw.Draw(c); d.rounded_rectangle(P([536,300,568,420]),radius=14*S,fill=frame)
    stars(c,[(250,80,8),(340,60,6),(380,140,6)])
    return savep(c,'night')



# ---------- Veilleuse: falling asleep in bed, hugging the console
@card('nightlight','lamp','menuNightLight.png')
def scene_nightlight():
    c=canvas(); d=ImageDraw.Draw(c)
    softglow(c,565,250,40,strength=150); d=ImageDraw.Draw(c)
    d.rounded_rectangle(P([520,318,612,332]),radius=4*S,fill=frame)
    d.rectangle(P([530,332,602,410]),fill=frameD)
    d.rectangle(P([536,345,596,375]),outline=frame,width=3*S); d.ellipse(P([562,356,570,364]),fill=frame)
    d.rectangle(P([532,410,540,422]),fill=frameD); d.rectangle(P([592,410,600,422]),fill=frameD)
    d.rounded_rectangle(P([556,286,574,318]),radius=5*S,fill=frame)
    d.polygon(P([540,288,590,288,578,240,552,240]),fill=(255,226,140,255))
    d.line(P([545,276,585,276]),fill=(255,200,90,255),width=3*S)
    d.rounded_rectangle(P([40,205,82,420]),radius=18*S,fill=frame)
    d.rounded_rectangle(P([50,220,72,330]),radius=10*S,fill=frameD)
    d.rounded_rectangle(P([470,290,502,420]),radius=14*S,fill=frame)
    d.rectangle(P([70,330,490,372]),fill=cream)
    d.rectangle(P([70,372,490,392]),fill=frame)
    d.rectangle(P([82,392,92,420]),fill=frameD); d.rectangle(P([460,392,470,420]),fill=frameD)
    d.ellipse(P([78,286,214,350]),fill=pale)
    sc=0.62
    # wing poking out of the blanket, then the head on the pillow (both face left)
    place_dragon(c,dict(parts=['wing'],wing=62),330,362,sc,flip=True)
    place_dragon(c,dict(parts=['head'],eyes='sleep',head_rot=14),196,440,sc,flip=True)
    L_=layer(); bd=ImageDraw.Draw(L_)
    top=[(196,316),(236,282),(290,256),(350,248),(400,262),(444,292),(470,318)]
    poly=[(186,334)]+top+[(484,330),(488,396),(184,396)]
    bd.polygon(P(sum(map(list,poly),[])),fill=violet)
    bd.line(P(sum(map(list,top),[])),fill=pale,width=6*S,joint='curve')
    bd.polygon(P([184,334,196,316,214,318,204,396,184,396]),fill=pale)
    for (x,y,r_) in [(265,330,12),(330,365,10),(400,320,13),(450,372,9),(320,288,8),(370,272,7),(250,378,8)]: star(bd,x*S,y*S,r_*S,orange)
    c.alpha_composite(L_)
    # its paw coming out of the blanket over the console
    pose=dict(parts=['console','near'],near=(24,8,0),console=(2,-4,62,-80,'moon'),hold=True)
    place_dragon(c,pose,262,412,sc,flip=True)
    d=ImageDraw.Draw(c)
    f1=ImageFont.truetype(FONT,22); f2=ImageFont.truetype(FONT,30)
    d.text((150*S,170*S),'z',font=ImageFont.truetype(FONT,22*S),fill=orange); d.text((172*S,136*S),'z',font=ImageFont.truetype(FONT,30*S),fill=orange)
    stars(c,[(330,70,9),(420,110,7),(600,90,10),(250,150,6),(470,190,6)])
    return savep(c,'nightlight')



def main():
    preview=None
    if '--preview' in sys.argv: preview=sys.argv[sys.argv.index('--preview')+1]; os.makedirs(preview,exist_ok=True)
    made=[]
    for name,kind,out,fn in CARDS:
        scene=fn()
        c=scene.convert('RGBA').resize((480,360),Image.LANCZOS)
        c.alpha_composite(badge(kind),(12,12))
        c.convert('RGB').save(os.path.join(RES,out)); made.append(c)
        if preview: scene.convert('RGB').save(os.path.join(preview,name+'.png'))
        print('written', out)
    if preview:
        sheet=Image.new('RGB',(490*len(made)-10,360),(20,10,30))
        for i,c in enumerate(made): sheet.paste(c.convert('RGB'),(i*490,0))
        sheet.save(os.path.join(preview,'cards.png'))

if __name__=='__main__':
    main()
