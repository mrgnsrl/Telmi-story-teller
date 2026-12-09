#!/usr/bin/env python3
"""Builds the small status icons drawn left of the battery (src/storyTeller/res/status*.png, 20 px high).

Line style of the battery icon: light grey (189, 186, 193), 2 px strokes; dimmed parts in (110, 95, 130).
Run: python3 tools/menu-cards/make_status_icons.py
"""
import os, math
from PIL import Image, ImageDraw

HERE=os.path.dirname(os.path.abspath(__file__))
RES=os.path.normpath(os.path.join(HERE,'..','..','src','storyTeller','res'))
K=8                       # drawn 8x bigger, then reduced
GREY=(189,186,193,255); DIM=(110,95,130,255); ORANGE=(255,181,0,255)

def icon(w, h, draw):
    im=Image.new('RGBA',(w*K,h*K),(0,0,0,0)); d=ImageDraw.Draw(im)
    draw(d, lambda v: v*K)
    return im.resize((w,h),Image.LANCZOS)

def wifi(arcs_color, dot_color, slash=False):
    def draw(d, u):
        cx, cy = u(11), u(17)
        for i, r in enumerate((15, 10.5, 6)):
            d.arc([cx-u(r),cy-u(r),cx+u(r),cy+u(r)],225,315,fill=arcs_color,width=int(u(2.2)))
        d.ellipse([cx-u(1.9),cy-u(1.9),cx+u(1.9),cy+u(1.9)],fill=dot_color)
        if slash:
            d.line([u(3),u(3),u(19),u(19)],fill=GREY,width=int(u(2.2)))
    return icon(22,20,draw)

def volume(level):
    def draw(d, u):
        d.polygon([(u(2),u(7)),(u(6),u(7)),(u(11),u(2.5)),(u(11),u(17.5)),(u(6),u(13)),(u(2),u(13))],fill=GREY)
        if level == 0:
            d.line([u(14),u(6.5),u(20),u(13.5)],fill=GREY,width=int(u(2.2)))
            d.line([u(20),u(6.5),u(14),u(13.5)],fill=GREY,width=int(u(2.2)))
            return
        for i in range(3):
            r=5.5+i*3.5
            d.arc([u(8)-u(r),u(10)-u(r),u(8)+u(r),u(10)+u(r)],-48,48,fill=GREY if i < level else DIM,width=int(u(2)))
    return icon(22,20,draw)

def charging():
    def draw(d, u):
        d.polygon([(u(8),u(1)),(u(2),u(11)),(u(6.5),u(11)),(u(4.5),u(19)),(u(11),u(8)),(u(6.5),u(8))],fill=ORANGE)
    return icon(13,20,draw)

def console():
    def draw(d, u):
        d.rounded_rectangle([u(1.5),u(1.5),u(12.5),u(18.5)],radius=u(2.5),outline=GREY,width=int(u(2)))
        d.rectangle([u(4.5),u(4.5),u(9.5),u(9)],fill=GREY)
        d.rectangle([u(4),u(12.5),u(6),u(14.5)],fill=GREY); d.ellipse([u(8.2),u(12.3),u(10.2),u(14.3)],fill=GREY)
    return icon(14,20,draw)

def receiving():
    """Arrow coming down into a tray: files arriving from Telmi Sync."""
    def draw(d, u):
        d.line([u(11),u(1.5),u(11),u(11)],fill=ORANGE,width=int(u(2.4)))
        d.polygon([(u(6.5),u(8)),(u(15.5),u(8)),(u(11),u(13.5))],fill=ORANGE)
        d.line([(u(3),u(12)),(u(3),u(17.5)),(u(19),u(17.5)),(u(19),u(12))],fill=GREY,width=int(u(2.2)),joint='curve')
    return icon(22,20,draw)

def sleep():
    """Crescent moon with a small z: sleep timer."""
    def draw(d, u):
        d.ellipse([u(1),u(4),u(15),u(18)],fill=GREY)
        d.ellipse([u(5),u(1.5),u(18),u(14.5)],fill=(0,0,0,0))
        d.line([(u(12.5),u(2)),(u(17),u(2)),(u(12.5),u(7)),(u(17),u(7))],fill=GREY,width=int(u(1.6)))
    return icon(18,20,draw)

def limit():
    """Hourglass: listening time left today."""
    def draw(d, u):
        d.line([u(2),u(2),u(14),u(2)],fill=GREY,width=int(u(2.2)))
        d.line([u(2),u(18),u(14),u(18)],fill=GREY,width=int(u(2.2)))
        d.line([(u(3.5),u(2.5)),(u(8),u(10)),(u(3.5),u(17.5))],fill=GREY,width=int(u(2)))
        d.line([(u(12.5),u(2.5)),(u(8),u(10)),(u(12.5),u(17.5))],fill=GREY,width=int(u(2)))
        d.polygon([(u(5.5),u(16.5)),(u(10.5),u(16.5)),(u(8),u(13))],fill=GREY)
    return icon(16,20,draw)

def headphones(on):
    def draw(d, u):
        col = GREY if on else DIM
        d.arc([u(3),u(2),u(19),u(18)],180,360,fill=col,width=int(u(2.2)))
        d.rounded_rectangle([u(2),u(10),u(7),u(18)],radius=u(1.5),fill=col)
        d.rounded_rectangle([u(15),u(10),u(20),u(18)],radius=u(1.5),fill=col)
        if not on:
            d.line([u(3),u(3),u(19),u(19)],fill=GREY,width=int(u(2.2)))
    return icon(22,20,draw)

def main():
    out={
        'statusWifiOn.png': wifi(GREY, GREY),
        'statusWifiSearch.png': wifi(DIM, GREY),
        'statusWifiOff.png': wifi(DIM, DIM, slash=True),
        'statusVolume0.png': volume(0), 'statusVolume1.png': volume(1),
        'statusVolume2.png': volume(2), 'statusVolume3.png': volume(3),
        'statusCharging.png': charging(),
        'statusConsole.png': console(),
        'statusReceiving.png': receiving(),
        'statusSleep.png': sleep(),
        'statusLimit.png': limit(),
        'statusHeadphones0.png': headphones(False),
        'statusHeadphones1.png': headphones(True),
    }
    for name, im in out.items():
        im.save(os.path.join(RES,name)); print('written', name)

if __name__=='__main__':
    main()
