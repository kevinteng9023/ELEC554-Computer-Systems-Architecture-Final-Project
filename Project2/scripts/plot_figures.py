"""Generate the GIM schedule comparison table and three figures from a compiler run."""

import csv
from decimal import Decimal as D, ROUND_HALF_UP
from pathlib import Path

from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.colors import HexColor
from reportlab.pdfbase import pdfmetrics as fonts
from reportlab.lib.utils import simpleSplit
import pymupdf as fitz

root = Path(__file__).resolve().parents[1]
data = root / 'compiler/results'
fig = root / 'results/figures'
summary = fig / 'GIM_Experimental_Figures.pdf'
if not __debug__:
    raise SystemExit('Run Python without -O so all data checks remain active.')
for name in ('traffic.csv', 'outputs.csv'):
    if not (data / name).is_file():
        raise SystemExit('Run make -C compiler check before generating figures.')
fig.mkdir(parents=True, exist_ok=True)

names=['01_Instruction_Count','02_Weight_Traffic','03_Total_Traffic_Reduction']
titles=['Instruction count vs. batch size','Weight traffic vs. batch size',
        'Total memory traffic reduction vs. batch size']

def read(path):
    with path.open(newline='',encoding='utf-8-sig') as fh:
        return list(csv.DictReader(fh))
rows=read(data/'traffic.csv')
vectors=read(data/'outputs.csv')
ks=[1,2,4,8]
R,T='reload','retention'
assert len(rows)==8 and len(vectors)==30
assert all(r['reference_match']=='PASS' for r in rows+vectors)
stats={(int(r['K']),r['schedule']):{k:int(v) for k,v in r.items() if k not in ('schedule','reference_match')} for r in rows}
outputs={(int(r['K']),r['schedule'],int(r['index'])):tuple(int(r[k]) for k in ('y0','y1','y2')) for r in vectors}
for k in ks:
    for i in range(k):
        assert outputs[k,R,i]==outputs[k,T,i]
    for mode in [R,T]:
        row=stats[k,mode]
        loads=k if mode==R else 1
        assert row['instructions']==3*k+loads and row['weight_elements']==9*loads
        assert row['total_bytes']==row['weight_bytes']+row['input_bytes']+row['output_bytes']==30*k+18*loads
def saved(k,key):
    base=stats[k,R][key]
    return D(100)*(base-stats[k,T][key])/base
def percent(amount):
    return str(amount.quantize(D('0.01'),rounding=ROUND_HALF_UP)).rstrip('0').rstrip('.')+'%'
with (fig/'schedule_comparison.csv').open('w',newline='') as fh:
    wr=csv.writer(fh)
    wr.writerow(['K','reload_instructions','retention_instructions','instruction_reduction_pct',
                 'reload_weight_elements','retention_weight_elements','weight_reduction_pct',
                 'reload_total_bytes','retention_total_bytes','total_reduction_pct','bytes_saved','matched_vector_pairs'])
    for k in ks:
        l=[k]
        for key in ('instructions','weight_elements','total_bytes'):
            l.extend((stats[k,R][key],stats[k,T][key],saved(k,key)))
        wr.writerow(l+[stats[k,R]['total_bytes']-stats[k,T]['total_bytes'],k])

# Use the standard PDF fonts to keep this script portable.
ink='#132B42'
navy='#385981'
green='#00796B'
accent='#006458'
slate='#485E73'
lines='#D8E1E8'
axis='#8092A4'
white='#FFFFFF'
def start(filename, size, title):
    c=Canvas(str(filename),pagesize=size,pageCompression=1,invariant=1)
    c.setTitle(title)
    c.setAuthor('ELEC 554 | Compiler for GIM')
    c.setSubject('Reload and retention schedules for batched 3 x 3 matrix-vector multiplication')
    c.setFillColor(HexColor(white))
    c.rect(0,0,*size,stroke=0,fill=1)
    return c
def txt(c,x,y,s,sz,face='Helvetica',col=ink,at='left'):
    c.setFillColor(HexColor(col))
    c.setFont(face,sz)
    width=fonts.stringWidth(str(s),face,sz)
    a=x-(width if at=='right' else width*.5 if at=='mid' else 0)
    assert a>=-0.5 and a+width<c._pagesize[0]+0.5 and y>0, (a,y,s)
    c.drawString(a,y,str(s))
    return width
def line(c,x1,y1,x2,y2,col=lines,width=.6):
    c.setStrokeColor(HexColor(col));c.setLineWidth(width)
    c.line(x1,y1,x2,y2)
def rect(c,x,y,w,h,col):
    c.setFillColor(HexColor(col));c.rect(x,y,w,h,stroke=0,fill=1)
def para(c,x,y,w,s,sz=10.5,ld=14.3,color=slate):
    for part in simpleSplit(s,'Helvetica',sz,w):
        txt(c,x,y,part,sz,'Helvetica',color)
        y-=ld
    return y
def legend(c,right,y,sz):
    x=right
    for label,color in [('Retention',green),('Reload',navy)]:
        w=txt(c,x,y,label,sz,'Helvetica',ink,'right')
        x-=w+sz*1.35
        rect(c,x,y+.02*sz,sz*.85,sz*.85,color)
        x-=sz*1.6

def draw_chart(c,idx,x,b,width,height,compact):
    # b denotes the zero baseline. The scale on the reduction plot is numeric.
    fs=9.3 if compact else 13.1
    val=9.8 if compact else 14.5
    axfs=9.6 if compact else 13.5
    label=['Instructions per batch','16-bit weight elements per batch','Reduction relative to reload'][idx]
    txt(c,x,b+height+fs*1.40,label,axfs,'Helvetica',slate)
    if idx<2:
        legend(c,x+width,b+height+fs*1.40,fs)
    ticksets=[[0,8,16,24,32],[0,18,36,54,72],[0,10,20,30,40]]
    ticks=ticksets[idx]
    high=[37,83,40][idx]
    x0=x+(fs*2 if idx<2 else fs*3.1)
    w=width-(x0-x)
    y=lambda n:b+float(n)/high*height
    for t in ticks:
        yy=y(t)
        txt(c,x0-.72*fs,yy-.33*fs,str(t)+('%' if idx==2 else ''),fs,'Helvetica',slate,'right')
        line(c,x0,yy,x+width,yy,axis if t==0 else lines,.85 if t==0 else .55)
    if idx<2:
        key=['instructions','weight_elements'][idx]
        group=w/4
        bar=group*.258
        gap=group*.045
        for i,k in enumerate(ks):
            center=x0+(i+.5)*group
            txt(c,center,b-1.60*fs,k,fs,'Helvetica-Bold',ink,'mid')
            for s,xx,color in [(R,center-gap/2-bar,navy),(T,center+gap/2,green)]:
                v=stats[k,s][key]
                rect(c,xx,b,bar,y(v)-b,color)
                txt(c,xx+bar/2,y(v)+.35*fs,v,val,'Helvetica-Bold',color,'mid')
    else:
        dx=fs*.85
        points=[(x0+dx+(w-2*dx)*(k-1)/7,y(saved(k,'total_bytes'))) for k in ks]
        for p1,p2 in zip(points,points[1:]):
            line(c,*p1,*p2,green,2.1 if compact else 3.0)
        for k,(xx,yy) in zip(ks,points):
            c.setFillColor(HexColor(green));c.setStrokeColor(HexColor(white))
            c.setLineWidth(1.1 if compact else 1.6)
            c.circle(xx,yy,.44*fs,stroke=1,fill=1)
            a='right' if k==8 else 'mid'
            offset=(.45 if k==8 else (-.23 if k==1 else 0))*fs
            txt(c,xx+offset,yy+(1.38 if k==1 else .90)*fs,percent(saved(k,'total_bytes')),val,'Helvetica-Bold',accent,a)
            txt(c,xx,b-1.60*fs,k,fs,'Helvetica-Bold',ink,'mid')
    txt(c,x0+w*.5,b-3.43*fs,'Batch size (K)',axfs,'Helvetica',ink,'mid')

for idx,name in enumerate(names):
    target=fig/(name+'.pdf')
    c=start(target,(576,338),titles[idx])
    txt(c,22,305,titles[idx],20,'Helvetica-Bold')
    draw_chart(c,idx,22,60,532,201,False)
    c.showPage();c.save()
    with fitz.open(target) as d:
        page=d[0]
        svg=page.get_svg_image(text_as_path=True)
        (fig/(name+'.svg')).write_text(svg,encoding='utf-8')
        page.get_pixmap(dpi=360,alpha=False).save(str(fig/(name+'.png')))

c=start(summary,A4,'Weight reuse in the GIM compiler')
W,H=A4
L=34
right=W-L
txt(c,L,H-32,'ELEC 554  /  COMPUTER SYSTEMS ARCHITECTURE',8.6,'Helvetica-Bold',accent)
txt(c,right,H-32,'matvec W X Y K',9.1,'Courier',slate,'right')
line(c,L,H-41,right,H-41,green,1.25)
txt(c,L,H-74,'Weight reuse in the GIM compiler',25.8,'Helvetica-Bold')
para(c,L,H-94,right-L,
     'Each batch applies one 3 × 3 matrix to K input vectors. Reload reads the matrix for every vector. Retention loads it once and reuses the weights stored in the nine processing elements.',11,14.6,slate)
sideX=404
side=[
    ('7 fewer instructions','At K = 8, retention cuts the instruction count from 32 to 25. It removes seven matrix loads and keeps all eight matrix-vector products.'),
    ('87.5% less weight traffic','At K = 8, the array reads 9 weights with retention and 72 with reload. At 2 bytes per weight, this saves 126 bytes.'),
    ('32.81% less total traffic','At K = 8, both schedules transfer 48 input bytes and 192 output bytes. Adding the weights brings the totals to 384 bytes for reload and 258 for retention.')]
for i,top in enumerate([H-127,H-328,H-529]):
    line(c,L,top,right,top,lines,.8)
    txt(c,L,top-21,'0'+str(i+1),11,'Courier',accent)
    txt(c,L+24,top-21,titles[i],14.3,'Helvetica-Bold')
    draw_chart(c,i,L,top-152,343,99,True)
    txt(c,sideX,top-59,side[i][0],12.1,'Helvetica-Bold',accent)
    end=para(c,sideX,top-77,right-sideX,side[i][1],10.2,13.2,ink)
    assert end>top-188,(i,end,top-188)
line(c,L,105,right,105,green,.95)
txt(c,L,88,'Verification and measurement',10.2,'Helvetica-Bold')
para(c,L,73,right-L,
     'All 30 output vectors matched the independent integer reference. Reductions use reload as the baseline. The C++ model counts data bytes between shared buffers and the array. It excludes instruction fetch and internal forwarding. These measurements do not estimate execution time or energy.',9.4,12.2,slate)
txt(c,L,23,'GIM experiment files',8.4,'Helvetica-Bold',accent)
txt(c,L+88,23,'traffic.csv  /  outputs.csv',8.2,'Courier',slate)
txt(c,right,23,'Batch sizes 1, 2, 4 and 8',8.5,'Helvetica',slate,'right')
c.showPage();c.save()
print('PASS: checked 30 output vectors and all eight schedule rows')
print(f'Figures and comparison table saved in {fig}')
