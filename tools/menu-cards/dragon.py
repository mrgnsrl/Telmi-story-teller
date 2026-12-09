"""A vector dragon drawn from scratch, in the style of the Telmi artwork, posable part by part."""
import math, subprocess, io
from PIL import Image

O='#FFB500'; OD='#E39C00'; OF='#D18E00'; WING='#C99413'; WINGL='#DDA21B'; L='#25103A'
LILAC='#D0C0EE'; LILACD='#9680C4'; SCREEN='#25103A'; CREAM='#FFE7AA'

def f(v): return f'{v:.1f}'
def pts(p): return ' '.join(f'{f(x)},{f(y)}' for x,y in p)

def bez(p0,p1,p2,p3,n=24):
    out=[]
    for i in range(n+1):
        t=i/n; a=(1-t)**3; b=3*(1-t)**2*t; c=3*(1-t)*t*t; d=t**3
        out.append((a*p0[0]+b*p1[0]+c*p2[0]+d*p3[0], a*p0[1]+b*p1[1]+c*p2[1]+d*p3[1]))
    return out

def taper(path, w0, w1):
    """Polygon of a stroke along `path` whose width goes from w0 to w1."""
    left=[]; right=[]; n=len(path)
    for i,(x,y) in enumerate(path):
        a=path[max(0,i-1)]; b=path[min(n-1,i+1)]
        dx,dy=b[0]-a[0],b[1]-a[1]; l=math.hypot(dx,dy) or 1
        nx,ny=-dy/l,dx/l; w=(w0+(w1-w0)*i/(n-1))/2
        left.append((x+nx*w,y+ny*w)); right.append((x-nx*w,y-ny*w))
    return left, right

def rot(p, c, deg):
    a=math.radians(deg); x,y=p[0]-c[0],p[1]-c[1]
    return (c[0]+x*math.cos(a)-y*math.sin(a), c[1]+x*math.sin(a)+y*math.cos(a))

def limb(x,y,a1,l1,a2,l2,w1,w2,color,outline=True,paw=True,paw_rot=None):
    """Two-segment limb from (x,y): angles in degrees (0 = right, 90 = down)."""
    ex=x+l1*math.cos(math.radians(a1)); ey=y+l1*math.sin(math.radians(a1))
    hx=ex+l2*math.cos(math.radians(a2)); hy=ey+l2*math.sin(math.radians(a2))
    s=''
    if outline:
        s+=f'<path d="M{f(x)},{f(y)} L{f(ex)},{f(ey)} L{f(hx)},{f(hy)}" stroke="{L}" stroke-width="{f(w1+6)}" stroke-linecap="round" stroke-linejoin="round" fill="none"/>'
    s+=f'<path d="M{f(x)},{f(y)} L{f(ex)},{f(ey)}" stroke="{color}" stroke-width="{f(w1)}" stroke-linecap="round" fill="none"/>'
    s+=f'<path d="M{f(ex)},{f(ey)} L{f(hx)},{f(hy)}" stroke="{color}" stroke-width="{f(w2)}" stroke-linecap="round" fill="none"/>'
    if paw:
        pr=paw_rot if paw_rot is not None else a2
        r=w2*0.78
        s+=f'<g transform="translate({f(hx)},{f(hy)}) rotate({f(pr)})">'
        s+=f'<ellipse cx="{f(r*0.35)}" cy="0" rx="{f(r*1.25)}" ry="{f(r)}" fill="{color}" stroke="{L}" stroke-width="3"/>'
        for k in (-0.38,0.38):
            s+=f'<path d="M{f(r*1.5)},{f(r*k*1.6)} L{f(r*0.55)},{f(r*k*1.1)}" stroke="{L}" stroke-width="2.6" stroke-linecap="round"/>'
        s+='</g>'
    return s,(hx,hy)

def console_svg(cx,cy,h,deg,kind):
    w=h*0.66; x=-w/2; y=-h/2; u=h/100
    s=f'<g transform="translate({f(cx)},{f(cy)}) rotate({f(deg)})">'
    s+=f'<rect x="{f(x)}" y="{f(y)}" width="{f(w)}" height="{f(h)}" rx="{f(9*u)}" fill="{LILACD}"/>'
    s+=f'<rect x="{f(x+1.5*u)}" y="{f(y+1.5*u)}" width="{f(w-3*u)}" height="{f(h-4.5*u)}" rx="{f(8*u)}" fill="{LILAC}"/>'
    sx,sy,sw,sh=x+6*u,y+6*u,w-12*u,44*u
    s+=f'<rect x="{f(sx)}" y="{f(sy)}" width="{f(sw)}" height="{f(sh)}" rx="{f(4*u)}" fill="{SCREEN}"/>'
    c1,c2=sx+sw/2,sy+sh/2; v=sh/100
    if kind=='play':
        s+=f'<polygon points="{pts([(c1-14*v,c2-20*v),(c1-14*v,c2+20*v),(c1+20*v,c2)])}" fill="{O}"/>'
    elif kind=='book':
        s+=f'<polygon points="{pts([(c1-30*v,c2-16*v),(c1-3*v,c2-10*v),(c1-3*v,c2+22*v),(c1-30*v,c2+16*v)])}" fill="{O}"/>'
        s+=f'<polygon points="{pts([(c1+30*v,c2-16*v),(c1+3*v,c2-10*v),(c1+3*v,c2+22*v),(c1+30*v,c2+16*v)])}" fill="{O}"/>'
    elif kind=='note':
        s+=f'<ellipse cx="{f(c1-10*v)}" cy="{f(c2+13*v)}" rx="{f(8*v)}" ry="{f(7*v)}" fill="{O}"/>'
        s+=f'<rect x="{f(c1-5*v)}" y="{f(c2-22*v)}" width="{f(4*v)}" height="{f(36*v)}" fill="{O}"/>'
        s+=f'<polygon points="{pts([(c1-5*v,c2-22*v),(c1+16*v,c2-12*v),(c1+14*v,c2-6*v),(c1-1*v,c2-14*v)])}" fill="{O}"/>'
    elif kind=='moon':
        s+=f'<circle cx="{f(c1)}" cy="{f(c2)}" r="{f(18*v)}" fill="{O}"/><circle cx="{f(c1+8*v)}" cy="{f(c2-7*v)}" r="{f(16*v)}" fill="{SCREEN}"/>'
    px,py=x+18*u,y+70*u; a,b=4*u,11*u
    s+=f'<rect x="{f(px-b)}" y="{f(py-a)}" width="{f(2*b)}" height="{f(2*a)}" fill="{SCREEN}"/><rect x="{f(px-a)}" y="{f(py-b)}" width="{f(2*a)}" height="{f(2*b)}" fill="{SCREEN}"/>'
    qx,qy=x+w-18*u,y+70*u; o=8*u
    for dx,dy in [(0,-o),(o,0),(0,o),(-o,0)]:
        s+=f'<circle cx="{f(qx+dx)}" cy="{f(qy+dy)}" r="{f(4.2*u)}" fill="{O}"/>'
    s+='</g>'
    return s

def head_svg(eyes='happy', mouth='smile', headphones=False):
    """Head in profile facing right; neck joint at (0,0)."""
    s=''
    # ear (behind)
    s+=f'<path d="M-12,-66 C-16,-92 -20,-112 -18,-132 C-2,-118 16,-98 22,-76 Z" fill="{O}"/>'
    s+=f'<path d="M-6,-80 C-8,-94 -10,-104 -11,-112 C-4,-104 3,-96 6,-86 Z" fill="{L}"/>'
    # mane: tufts along the back of the head and neck
    tufts=[(-26,-62,-58,-74),(-30,-48,-64,-52),(-30,-34,-62,-30),(-28,-20,-56,-8),(-24,-6,-48,14)]
    for (x0,y0,tx,ty) in tufts:
        s+=f'<path d="M{x0+6},{y0-8} Q{(x0+tx)/2},{(y0+ty)/2-6} {tx},{ty} Q{(x0+tx)/2+4},{(y0+ty)/2+6} {x0+8},{y0+8} Z" fill="{O}"/>'
    # skull + snout
    s+=(f'<path d="M-30,-40 C-32,-66 -10,-84 16,-84 C36,-84 46,-76 58,-70 C74,-64 90,-62 96,-52 '
        f'C102,-42 98,-30 90,-26 C80,-20 66,-18 52,-18 C34,-18 18,-12 8,4 C-4,10 -22,6 -28,-6 Z" fill="{O}"/>')
    # horn
    s+=f'<path d="M30,-80 L58,-122 L44,-76 Z" fill="{O}"/>'
    for k in range(1,4):
        t=k/4.2; x1=30+(58-30)*t; y1=-80+(-122+80)*t
        s+=f'<path d="M{f(x1-1)},{f(y1+3)} L{f(x1+11-k*2.5)},{f(y1+6)}" stroke="{L}" stroke-width="2.4" stroke-linecap="round"/>'
    # eye
    if eyes=='open':
        s+=f'<ellipse cx="38" cy="-54" rx="7" ry="8.5" fill="{L}"/><circle cx="40" cy="-57" r="2.4" fill="#FFF3D0"/>'
        s+=f'<path d="M28,-66 Q38,-72 48,-66" stroke="{L}" stroke-width="2.6" fill="none" stroke-linecap="round"/>'
    elif eyes=='sleep':
        s+=f'<path d="M28,-52 Q38,-46 48,-52" stroke="{L}" stroke-width="3.4" fill="none" stroke-linecap="round"/>'
    else:
        s+=f'<path d="M28,-52 Q38,-64 48,-52" stroke="{L}" stroke-width="3.4" fill="none" stroke-linecap="round"/>'
    # nostril
    s+=f'<path d="M88,-50 q4,-3 6,1" stroke="{L}" stroke-width="2.6" fill="none" stroke-linecap="round"/>'
    # mouth
    if mouth=='sing':
        s+=f'<path d="M64,-30 Q80,-28 92,-34 Q86,-20 70,-22 Z" fill="{L}"/>'
        s+=f'<path d="M40,-30 Q52,-26 64,-30" stroke="{L}" stroke-width="3" fill="none" stroke-linecap="round"/>'
    else:
        s+=f'<path d="M36,-30 Q60,-22 84,-32" stroke="{L}" stroke-width="3" fill="none" stroke-linecap="round"/>'
    if headphones:
        s+=f'<path d="M-6,-58 C-4,-92 30,-100 42,-80" stroke="{L}" stroke-width="9" fill="none" stroke-linecap="round"/>'
        s+=f'<path d="M-6,-58 C-4,-92 30,-100 42,-80" stroke="{LILAC}" stroke-width="5" fill="none" stroke-linecap="round"/>'
        s+=f'<ellipse cx="0" cy="-44" rx="13" ry="16" fill="{LILACD}" stroke="{L}" stroke-width="3"/>'
        s+=f'<ellipse cx="2" cy="-44" rx="7" ry="10" fill="{LILAC}"/>'
    return s

def dragon(pose):
    """pose: dict. Origin = seat (hips on the ground), y down. Returns SVG markup."""
    P=dict(eyes='happy', mouth='smile', headphones=False, head_rot=0, legs='sit', tail='sit',
           near=None, far=None, console=None, wing=26, body_rot=0, parts=None)
    P.update(pose)
    on=lambda k: P['parts'] is None or k in P['parts']
    s=''
    # ---- far arm (behind everything)
    if P['far'] and on('far'):
        a1,a2=P['far']
        part,_=limb(20,-128,a1,44,a2,42,19,16,OF,outline=False)
        s+=part
    # ---- wing
    if on('wing'):
      wr=P['wing']; base=(-22,-140)
      R=lambda p: rot(p,base,wr)
      elbow=R((-46,-226)); tip=R((-150,-196))
      sc=[R(p) for p in [(-122,-158),(-92,-150),(-60,-130)]]
      mem=[base,elbow,tip,R((-138,-170)),sc[0],R((-108,-150)),sc[1],R((-76,-136)),sc[2]]
      s+=f'<path d="M{pts([base,elbow,tip])} Q{f(R((-140,-168))[0])},{f(R((-140,-168))[1])} {f(sc[0][0])},{f(sc[0][1])} Q{f(R((-106,-160))[0])},{f(R((-106,-160))[1])} {f(sc[1][0])},{f(sc[1][1])} Q{f(R((-76,-146))[0])},{f(R((-76,-146))[1])} {f(sc[2][0])},{f(sc[2][1])} Z" fill="{WING}"/>'
      for q in sc:
          s+=f'<path d="M{f(elbow[0])},{f(elbow[1])} L{f(q[0])},{f(q[1])}" stroke="{O}" stroke-width="4" stroke-linecap="round"/>'
      s+=f'<path d="M{pts([base,elbow,tip])}" stroke="{O}" stroke-width="9" fill="none" stroke-linejoin="round" stroke-linecap="round"/>'
    # ---- tail
    if not on('tail') or P['tail']=='none': path=None
    elif P['tail']=='sit':
        path=bez((-54,-14),(-120,-6),(-70,34),(70,26),30)
    elif P['tail']=='swing':
        path=bez((-50,-20),(-130,-10),(-150,-70),(-200,-40),30)
    else:
        path=bez((-54,-14),(-100,-10),(-130,10),(-170,4),30)
    if path:
     lft,rgt=taper(path,40,4)
     # spikes on the outer side
     for i in range(3,len(path)-3,3):
         x,y=lft[i]; a=path[i-1]; b=path[i+1]; dx,dy=b[0]-a[0],b[1]-a[1]; l=math.hypot(dx,dy) or 1
         nx,ny=-dy/l,dx/l; sz=9*(1-i/len(path))+4
         tri=[(x-dx/l*sz*0.6,y-dy/l*sz*0.6),(x+nx*sz*1.2,y+ny*sz*1.2),(x+dx/l*sz*0.6,y+dy/l*sz*0.6)]
         s+=f'<polygon points="{pts(tri)}" fill="{WING}"/>'
     s+=f'<polygon points="{pts(lft+rgt[::-1])}" fill="{O}"/>'
    # ---- legs
    if not on('legs'): pass
    elif P['legs']=='sit':
        s+=f'<path d="M-6,-4 C10,-10 40,-12 58,-6 C70,-2 70,8 58,10 C40,12 10,10 -6,8 Z" fill="{O}" stroke="{L}" stroke-width="3"/>'
        for x in (46,56):
            s+=f'<path d="M{x},10 L{x-4},2" stroke="{L}" stroke-width="2.4" stroke-linecap="round"/>'
    elif P['legs']=='couch':
        # far leg (darker, behind), then the torso is drawn, then the near leg on top (see below)
        s+=f'<path d="M58,-30 L70,52" stroke="{OF}" stroke-width="26" stroke-linecap="round"/>'
        s+=f'<ellipse cx="84" cy="58" rx="22" ry="10" fill="{OF}"/>'
    elif P['legs']=='stand':
        for (hx,ang,col,ft) in [(-22,96,OF,-1),(10,80,O,1)]:
            x2=hx+62*math.cos(math.radians(ang)); y2=-40+62*math.sin(math.radians(ang))
            s+=f'<path d="M{hx},-40 L{f(x2)},{f(y2)}" stroke="{L if col==O else col}" stroke-width="{36 if col==O else 30}" stroke-linecap="round"/>'
            s+=f'<path d="M{hx},-40 L{f(x2)},{f(y2)}" stroke="{col}" stroke-width="30" stroke-linecap="round"/>'
            s+=f'<ellipse cx="{f(x2+14)}" cy="{f(y2+6)}" rx="26" ry="11" fill="{col}" stroke="{L}" stroke-width="3"/>'
    # ---- torso + neck (one shape)
    torso=(f'<path d="M-28,-150 C-52,-132 -78,-104 -78,-62 C-78,-20 -54,3 -10,3 C36,3 64,-24 64,-66 '
           f'C64,-104 50,-126 44,-150 C44,-166 48,-178 52,-190 L0,-200 C-8,-182 -16,-164 -28,-150 Z" fill="{O}"/>')
    if on('torso'): s+=torso
    # belly line + thigh (sitting)
    if not on('torso'): pass
    elif P['legs']=='couch':
        s+=f'<path d="M66,-12 L80,58" stroke="{L}" stroke-width="32" stroke-linecap="round"/>'
        s+=f'<path d="M66,-12 L80,58" stroke="{O}" stroke-width="26" stroke-linecap="round"/>'
        s+=f'<ellipse cx="96" cy="64" rx="25" ry="11" fill="{O}" stroke="{L}" stroke-width="3"/>'
        for x in (108,116): s+=f'<path d="M{x},74 L{x-4},66" stroke="{L}" stroke-width="2.4" stroke-linecap="round"/>'
        s+=f'<path d="M-46,-26 C-46,-58 10,-60 62,-46 C86,-40 92,-22 84,-8 C76,4 50,4 10,4 C-30,4 -46,-6 -46,-26 Z" fill="{O}" stroke="{L}" stroke-width="3.2"/>'
    elif P['legs']=='sit':
        s+=f'<path d="M-66,-36 C-64,-86 -22,-102 8,-88 C38,-74 40,-28 18,-4" stroke="{L}" stroke-width="3.2" fill="none" stroke-linecap="round"/>'
    else:
        s+=f'<path d="M30,-150 C52,-110 50,-60 30,-36" stroke="{L}" stroke-width="3" fill="none" stroke-linecap="round" opacity="0.6"/>'
    # ---- head
    hr=P['head_rot']
    if on('head'): s+=f'<g transform="translate(28,-196) rotate({hr}) scale(1.28)">{head_svg(P["eyes"],P["mouth"],P["headphones"])}</g>'
    # ---- console + arms
    if P['console'] and on('console'):
        cx,cy,h,deg,kind=P['console']
        if P.get('hold') and P['near']:
            a1,a2=P['near'][:2]
            hx=28+46*math.cos(math.radians(a1))+44*math.cos(math.radians(a2))
            hy=-128+46*math.sin(math.radians(a1))+44*math.sin(math.radians(a2))
            cx,cy=hx+cx,hy+cy
        s+=console_svg(cx,cy,h,deg,kind)
    if P['near'] and on('near'):
        a1,a2=P['near'][:2]; pr=P['near'][2] if len(P['near'])>2 else None
        part,_=limb(28,-128,a1,46,a2,44,22,18,O,paw_rot=pr)
        s+=part
    if P.get('far_paw') and on('far_paw'):
        x,y,pr=P['far_paw']
        s+=f'<g transform="translate({f(x)},{f(y)}) rotate({f(pr)})"><ellipse cx="0" cy="0" rx="14" ry="11" fill="{OF}" stroke="{L}" stroke-width="3"/>'
        s+=f'<path d="M10,-5 L3,-3 M10,5 L3,3" stroke="{L}" stroke-width="2.4" stroke-linecap="round"/></g>'
    if P['body_rot']:
        s=f'<g transform="rotate({P["body_rot"]},0,-120)">{s}</g>'
    return s

def render(pose, scale=1.0, flip=False, extra=''):
    """RGBA image of the dragon, and the pixel position of its origin."""
    vb=(-260,-420,520,540)
    g=dragon(pose)+extra
    if flip: g=f'<g transform="scale(-1,1)">{g}</g>'
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{vb[0]} {vb[1]} {vb[2]} {vb[3]}" width="{int(vb[2]*scale)}" height="{int(vb[3]*scale)}">{g}</svg>'
    png=subprocess.run(['rsvg-convert'],input=svg.encode(),capture_output=True,check=True).stdout
    im=Image.open(io.BytesIO(png)).convert('RGBA')
    return im,(int(-vb[0]*scale),int(-vb[1]*scale))
