"""Drawing helpers shared by the start menu cards: background, stars, glows, notes, pictogram badges."""
import math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE=os.path.dirname(os.path.abspath(__file__))
ROOT=os.path.normpath(os.path.join(HERE,'..','..'))
RES=os.path.join(ROOT,'src','storyTeller','res')
FONT=os.path.join(ROOT,'static','build','.tmp_update','res','Exo2-Bold.ttf')

S=2; W,H=640,480          # scenes are drawn at 2x then reduced to 640x480, cards are 480x360
purple=(37,16,58,255); orange=(255,181,0,255)
frame=(190,120,0,255); frameD=(150,92,0,255); cream=(255,214,110,255); pale=(255,231,170,255)
violet=(104,58,150,255); violetD=(78,40,116,255); violetL=(132,84,182,255); dark=(37,16,58,255)

def background(w=640, h=480):
    # radial gradient like the original screens: (50,21,78) in the middle, (33,14,52) in the corners
    yy, xx = np.mgrid[0:h, 0:w]
    d = np.sqrt(((xx - w / 2) / (w / 2)) ** 2 + ((yy - h / 2) / (h / 2)) ** 2) / math.sqrt(2)
    c0 = np.array([50, 21, 78]); c1 = np.array([33, 14, 52])
    img = (c0[None, None, :] * (1 - d[..., None]) + c1[None, None, :] * d[..., None]).astype(np.uint8)
    return Image.fromarray(img, 'RGB').convert('RGBA')

def star(d, cx, cy, r, fill, rot=-90):
    pts = []
    for k in range(10):
        rr = r if k % 2 == 0 else r * 0.45
        ang = math.radians(rot + k * 36)
        pts.append((cx + rr * math.cos(ang), cy + rr * math.sin(ang)))
    d.polygon(pts, fill=fill)

def glow(canvas, cx, cy, r, color=(255, 214, 120), strength=110):
    g = Image.new('RGBA', canvas.size, (0, 0, 0, 0)); d = ImageDraw.Draw(g)
    for k in range(18, 0, -1):
        rr = r * (1 + k * 0.12); a = int(strength * (1 - k / 19) ** 2)
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=color + (a,))
    canvas.alpha_composite(g.filter(ImageFilter.GaussianBlur(8)))

def P(v): return [v_*S for v_ in v]
def canvas(): return background().resize((W*S,H*S))
def layer(): return Image.new('RGBA',(W*S,H*S),(0,0,0,0))
def stars(c, pts, color=orange):
    d=ImageDraw.Draw(c)
    for (x,y,r) in pts: star(d,x*S,y*S,r*S,color)
def softglow(c, cx, cy, r, color=(255,214,120), strength=130):
    g=Image.new('RGBA',(W,H),(0,0,0,0)); glow(g,cx,cy,r,color,strength); c.alpha_composite(g.resize((W*S,H*S)))
def note(d, x, y, s, color=orange):
    u=s/40
    d.ellipse([ (x-12*u)*S,(y+16*u)*S,(x+4*u)*S,(y+28*u)*S ],fill=color)
    d.rectangle([ (x+1*u)*S,(y-14*u)*S,(x+5*u)*S,(y+22*u)*S ],fill=color)
    d.polygon([ ((x+1*u)*S,(y-14*u)*S),((x+18*u)*S,(y-4*u)*S),((x+16*u)*S,(y+2*u)*S),((x+5*u)*S,(y-6*u)*S) ],fill=color)


# ---- pictogram badge drawn on the top left corner of each card
def badge(kind, D=110):
    S=4; N=D*S; im=Image.new('RGBA',(N,N),(0,0,0,0)); d=ImageDraw.Draw(im)
    d.ellipse([0,0,N-1,N-1],fill=purple); d.ellipse([6*S,6*S,N-6*S,N-6*S],fill=orange)
    c=N/2; u=N/120
    if kind=='play':
        d.polygon([(c-20*u,c-30*u),(c-20*u,c+30*u),(c+32*u,c)],fill=purple)
    elif kind=='book':
        d.polygon([(c-40*u,c-22*u),(c-4*u,c-14*u),(c-4*u,c+30*u),(c-40*u,c+22*u)],fill=purple)
        d.polygon([(c+40*u,c-22*u),(c+4*u,c-14*u),(c+4*u,c+30*u),(c+40*u,c+22*u)],fill=purple)
        for k in range(3):
            y=c-8*u+k*11*u
            d.line([(c-34*u,y-4*u),(c-10*u,y+1*u)],fill=orange,width=int(3*u))
            d.line([(c+34*u,y-4*u),(c+10*u,y+1*u)],fill=orange,width=int(3*u))
    elif kind=='note':
        d.ellipse([c-36*u,c+8*u,c-12*u,c+28*u],fill=purple)
        d.ellipse([c+8*u,c+2*u,c+32*u,c+22*u],fill=purple)
        d.rectangle([c-16*u,c-30*u,c-10*u,c+18*u],fill=purple)
        d.rectangle([c+28*u,c-36*u,c+34*u,c+12*u],fill=purple)
        d.polygon([(c-16*u,c-30*u),(c+34*u,c-36*u),(c+34*u,c-24*u),(c-16*u,c-18*u)],fill=purple)
    elif kind=='headphones':
        r=34*u; d.arc([c-r,c-r-6*u,c+r,c+r-6*u],180,360,fill=purple,width=int(9*u))
        d.rounded_rectangle([c-r-6*u,c-8*u,c-r+14*u,c+30*u],radius=int(6*u),fill=purple)
        d.rounded_rectangle([c+r-14*u,c-8*u,c+r+6*u,c+30*u],radius=int(6*u),fill=purple)
        d.ellipse([c-10*u,c-14*u,c+12*u,c+8*u],fill=purple); d.ellipse([c-3*u,c-18*u,c+17*u,c+2*u],fill=orange)
    elif kind=='lamp':
        d.ellipse([c-22*u,c-30*u,c+22*u,c+14*u],fill=purple)
        d.rounded_rectangle([c-12*u,c+12*u,c+12*u,c+28*u],radius=int(3*u),fill=purple)
        d.rectangle([c-8*u,c+30*u,c+8*u,c+34*u],fill=purple)
        for a in range(-150,-20,26):
            x1=c+math.cos(math.radians(a))*32*u; y1=c-8*u+math.sin(math.radians(a))*32*u
            x2=c+math.cos(math.radians(a))*44*u; y2=c-8*u+math.sin(math.radians(a))*44*u
            d.line([(x1,y1),(x2,y2)],fill=purple,width=int(5*u))
    return im.resize((D,D),Image.LANCZOS)

