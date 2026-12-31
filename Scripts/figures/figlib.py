"""Draws the figures of the documentation: SVG, one file for light and one for dark mode.

    from figlib import *
    f = F('elements/mirror', 480, 220, 'alt text')   # docs/res/elements/mirror-{light,dark}.svg
    f.line(...); f.text(...); f.save()

Colors by name: ink (text, outlines), mut (muted), grid, a (blue: rays), b (orange), c (green), bg.
Set FIGOUT to write to another directory than docs/res/.
"""
import math, os
OUT=os.path.join(os.environ.get('FIGOUT') or os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','docs','res'),'')
T={'light':dict(ink='#1f2328',mut='#5c636e',grid='#d5d8de',a='#257de0',b='#f47230',c='#00b894',bg='#ffffff'),
   'dark': dict(ink='#e4e6eb',mut='#a4a9b5',grid='#3d424e',a='#338ced',b='#e76624',c='#00a888',bg='#1e2129')}
class F:
    def __init__(s,name,w,h,alt): s.n,s.w,s.h,s.alt,s.e=name,w,h,alt,[]
    def add(s,x): s.e.append(x)
    def line(s,x1,y1,x2,y2,c='ink',w=1.5,dash=None,arrow=False):
        if arrow:
            L=math.hypot(x2-x1,y2-y1); ux,uy=(x2-x1)/L,(y2-y1)/L; h=8
            s.add(f'<path d="M{x2:.1f} {y2:.1f}L{x2-h*ux-4*uy:.1f} {y2-h*uy+4*ux:.1f}L{x2-h*ux+4*uy:.1f} {y2-h*uy-4*ux:.1f}Z" fill="{{{c}}}"/>'); x2-=5*ux; y2-=5*uy
        s.add(f'<path d="M{x1:.1f} {y1:.1f}L{x2:.1f} {y2:.1f}" stroke="{{{c}}}" stroke-width="{w}" fill="none"'+(f' stroke-dasharray="{dash}"' if dash else '')+'/>')
    def poly(s,p,c,w=2,dash=None,close=False,fill='none'):
        s.add('<path d="M'+'L'.join(f'{x:.1f} {y:.1f}' for x,y in p)+('Z' if close else '')+f'" stroke="{{{c}}}" stroke-width="{w}" stroke-linejoin="round" fill="{fill}"'+(f' stroke-dasharray="{dash}"' if dash else '')+'/>')
    def text(s,x,y,t,c='ink',a='start',sz=15,b=False,i=False):
        t=t.replace('&','&amp;').replace('<','&lt;')
        t=t.replace('E_c','E<tspan dy="4" font-size="11">c</tspan>')
        s.add(f'<text x="{x:.1f}" y="{y:.1f}" fill="{{{c}}}" text-anchor="{a}" font-size="{sz}"'+(' font-weight="600"' if b else '')+(' font-style="italic"' if i else '')+f'>{t}</text>')
    def dot(s,x,y,r,c): s.add(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{{{c}}}"/>')
    def save(s):
        for m,t in T.items():
            b='\n'.join(s.e)
            for k,v in t.items(): b=b.replace('{'+k+'}',v)
            open(_p(f'{OUT}{s.n}-{m}.svg'),'w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {s.w} {s.h}" width="{s.w}" height="{s.h}" role="img" font-family="Roboto, Helvetica, Arial, sans-serif"><title>{s.alt}</title>\n{b}\n</svg>\n')
def box(f,x,y,w,h,c,fill='none'): f.poly([(x,y),(x+w,y),(x+w,y+h),(x,y+h)],c,1.3,close=True,fill=fill)
def arc(cx,cy,r,a0,a1,n=40): return [(cx+r*math.cos(math.radians(a0+(a1-a0)*k/n)),cy-r*math.sin(math.radians(a0+(a1-a0)*k/n))) for k in range(n+1)]

YAW,PIT=math.radians(38),math.radians(24)
def pr(o,p,S=1.0):
    x,y,z=p; cy,sy,cp,sp=math.cos(YAW),math.sin(YAW),math.cos(PIT),math.sin(PIT)
    return (o[0]+S*(x*cy-z*sy), o[1]-S*(-x*sy*sp+y*cp-z*cy*sp))
def dirn(phi,psi): return (math.cos(psi)*math.sin(phi),-math.sin(psi),math.cos(psi)*math.cos(phi))
def mul(v,k): return tuple(k*c for c in v)

def _p(p): os.makedirs(os.path.dirname(p) or '.',exist_ok=True); return p
def axes(f,o,L,names=('x','y','z')):
    """3d axes at screen position o: x to the right, y up, z towards the viewer; L=(lx,ly,lz)"""
    for v,n,l,dx,dy in (((1,0,0),names[0],L[0],8,6),((0,1,0),names[1],L[1],9,4),((0,0,1),names[2],L[2],-14,12)):
        p=pr(o,mul(v,l)); f.line(*o,*p,'ink',1.8,arrow=True); f.text(p[0]+dx,p[1]+dy,n,'ink',b=True)
def sheet(names,png='/tmp/sheet.png',cols=2,scale=1.5):
    """renders figures of OUT, light above dark, to one png to look at"""
    import subprocess
    h=''.join(f'<div style="background:{bg};display:grid;grid-template-columns:repeat({cols},490px);gap:14px;padding:10px;align-items:start">'+''.join(f'<img src="file://{os.path.abspath(OUT)}/{n}-{m}.svg">' for n in names)+'</div>' for m,bg in (('light','#fff'),('dark','#1e2129')))
    p=png.replace('.png','.html'); open(p,'w').write('<body style="margin:0">'+h)
    rows=-(-len(names)//cols); subprocess.run(['google-chrome','--headless=new','--no-sandbox','--disable-gpu','--hide-scrollbars','--allow-file-access-from-files',f'--user-data-dir=/tmp/chrome-{os.getpid()}',f'--force-device-scale-factor={scale}',f'--window-size={cols*504+10},{min(rows*2*340+40,3800)}',f'--screenshot={png}','file://'+p],capture_output=True)
