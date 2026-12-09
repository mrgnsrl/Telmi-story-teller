#!/usr/bin/env python3
"""Builds the boot screen picture (src/bootScreen/res/bootScreen.png, 640x480).

The dragon switches on its console, whose screen shows the Telmi logo. The top left corner stays
empty: bootScreen draws the console's name there, and the version at the bottom left.
Run: python3 tools/menu-cards/make_boot_screen.py [--preview FILE]
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
from scene import *
from dragon import render

ASSETS=os.path.join(HERE,'assets')
OUT=os.path.join(ROOT,'src','bootScreen','res','bootScreen.png')

def put(c, im, x, y, scale=1.0):
    im=im.resize((int(im.width*scale*S),int(im.height*scale*S)),Image.LANCZOS)
    c.alpha_composite(im,(int(x*S),int(y*S)))

def main():
    logo=Image.open(os.path.join(ASSETS,'telmiLogo.png'))
    loading=Image.open(os.path.join(ASSETS,'loading.png'))
    c=canvas()
    sc=0.86; ox,oy=170,420
    pose=dict(eyes='open',head_rot=14,near=(62,-48,-30),console=(150,-150,170,-4,'none'),far_paw=(206,-120,-70))
    im,(px,py)=render(pose,sc*S)
    c.alpha_composite(im,(int(ox*S-px),int(oy*S-py)))
    # the Telmi logo on the console screen
    sx=ox+150*sc; sy=oy-150*sc-170*sc*0.22; k=0.35
    put(c,logo,sx-logo.width*k/2,sy-logo.height*k/2-4,k)
    put(c,loading,470,330,0.9)
    stars(c,[(560,70,8),(610,140,6),(330,50,6),(600,400,7),(450,100,9)])
    out=c.resize((W,H),Image.LANCZOS).convert('RGB')
    out.save(OUT); print('written', OUT)
    if '--preview' in sys.argv: out.save(sys.argv[sys.argv.index('--preview')+1])

if __name__=='__main__':
    main()
