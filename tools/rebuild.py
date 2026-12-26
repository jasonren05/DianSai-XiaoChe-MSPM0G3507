"""R1 silkscreen generator. Python 3.10+, Pillow and Shapely.
Edit layout() below. Input must be the original 0703 PCB2 archive pair.
Run from any directory. Generated files are written to rebuild/.
"""
import os, io
from pathlib import Path
root=Path(__file__).resolve().parent
orig=root.parent/'Hardware'/'source'
raw=orig/'PCB2_0703_163033.epro2'
hw=root/'rebuild'
hw.mkdir(exist_ok=True)
os.chdir(hw)
with __import__('zipfile').ZipFile(raw) as archive:
 Path('21.txt').write_bytes(archive.read(next(n for n in archive.namelist() if n.endswith('.epru'))))
import json,collections,datetime,sys
def docs(i):
 x=[]
 for l in open(str(i)+'.txt',encoding='utf8'):
  if '||' not in l:continue
  if l.rstrip().endswith("|||"):continue
  a,b=map(json.loads,l.rstrip().removesuffix('|').split('||',1))
  if a['type']=='DOCHEAD':
   x.append((b,collections.defaultdict(dict)))
  else:x[-1][1][a['type']][str(a.get('id'))]=b
 return x
def board(i):
 ds=docs(i); names={a['uuid']:d['META']['META'].get('title') for a,d in ds if 'META' in d['META']}
 d=next(d for a,d in ds if a['docType']=='PCB' and d['META']['META']['title']=='PCB2')
 for k,c in d['COMPONENT'].items():
  at={b['key']:b['value'] for b in d['ATTR'].values() if b['parentId']==k}
  nets={json.loads(t)[2]:b['padNet'] for t,b in d['PAD_NET'].items() if json.loads(t)[1]==k}
  yield at.get('Designator'),names.get(at.get('Device')),names.get(at.get('Footprint')),c['layerId'],nets
from pathlib import Path
import zipfile,glob,re,math
z=zipfile.ZipFile(orig/'PCB2_20260703_122427.zip');j=json.loads(z.read('FlyingProbeTesting.json'))
gtracks=[]
for l,f in enumerate(['Gerber_TopLayer.GTL','Gerber_BottomLayer.GBL'],1):
 g=z.read(f).decode();ap={int(i):float(w) for i,w in re.findall(r'%ADD(\d+)C,([.\d]+)',g)}
 width=ap[int(re.findall(r"G54D(\d+)",g.split("G04 Track Start")[0])[-1])]
 for line in g.split('G04 Track Start*')[1].split('G04 Track End*')[0].splitlines():
  if line.startswith('G54'):width=ap[int(line[4:-1])]
  elif line:
   m=re.fullmatch(r'G01X(-?\d+)Y(-?\d+)D0([12])\*',line)
   if not m:print('?',line[:45]);continue
   x,y,op=map(int,m.groups())
   if op==1:gtracks.append((l,width,px,py,x,y))
   px,py=x,y
def compare(i):
 d=next(d for a,d in docs(i) if a['docType']=='PCB' and d['META']['META']['title']=='PCB2')
 p={n+'_'+k:v for n,m,_,l,nets in board(i) for k,v in nets.items() if v}
 r={v[1]:v[6] for v in j['pins']['rows'] if not v[6].startswith('NET_') and v[1] in p}
 print('pins',len(p),len(r),[(k,v,r.get(k)) for k,v in p.items() if r.get(k)!=v][:12])
 a=gtracks.copy();miss=[]
 for b in d['LINE'].values():
  l=b['layerId'];w=b['width']*.0254
  x,y,u,v=[round(b[k]*2540) for k in ('startX','startY','endX','endY')]
  found=next((t for t in a if t[0]==l and abs(t[1]-w)<.00002 and min(max(abs(e-f) for e,f in zip(t[2:],z)) for z in [(x,y,u,v),(u,v,x,y)])<=1),None)
  if found:a.remove(found)
  else:miss.append(b['netName'])
 print('tracks',len(gtracks),len(d['LINE']),len(a),len(miss),collections.Counter(miss).most_common(12),a[:2])
ds=docs(21);a,d=next((a,d) for a,d in ds if a['docType']=='PCB')
ats={k:{b['key']:b for b in d['ATTR'].values() if b['parentId']==k} for k in d['COMPONENT']}
pos={ats[k]['Designator']['value']:c for k,c in d['COMPONENT'].items()}
from PIL import Image,ImageDraw
from shapely.geometry import box,LineString,Point
from shapely.ops import unary_union
import shutil,hashlib
W,H=3937.0079,2952.7559
def ger(layer):return z.read(['Gerber_TopSilkscreenLayer.GTO','Gerber_BottomSilkscreenLayer.GBO'][layer-3]).decode()
def stripCore(g):
 pre,post=g.split('G04 Text End*')
 ls=post.splitlines()
 assert ls[465].startswith('G01X4714240Y-6445479') and ls[500].startswith('G03X2664325')
 return pre+'G04 Text End*'+'\n'.join(ls[:465]+ls[501:])+'\n'
def outline():
 g=stripCore(ger(3));ap={int(i):float(w)/.0254 for i,w in re.findall(r'%ADD(\d+)C,([.\d]+)',g)}
 for l in g.split('G04 Text End*')[1].splitlines():
  if l.startswith('G54'):width=ap[int(l[4:-1])]
  m=re.fullmatch(r'G0([123])X(-?\d+)Y(-?\d+)(?:I(-?\d+)J(-?\d+))?D0([12])\*',l)
  if not m:continue
  op,x,y,i,k,move=[int(q or 0) for q in m.groups()];x/=2540;y/=-2540
  if move==1:
   pts=[(px,py),(x,y)]
   if op!=1:
    cx,cy=px+i/2540,py-k/2540;r=math.hypot(px-cx,py-cy)
    a=math.atan2(py-cy,px-cx);da=(math.atan2(y-cy,x-cx)-a)%(2*math.pi)
    if op==3:da-=2*math.pi
    pts=[(cx+r*math.cos(a+da*j/48),cy+r*math.sin(a+da*j/48)) for j in range(49)]
   yield pts,width
  px,py=x,y
edges=list(outline())
pads={}
for r in j['pins']['rows']:
 if r[1].rsplit('_',1)[0] not in pos:continue
 x,y=r[2],-r[3];w,h=r[9:11]
 if r[13]%180==90:w,h=h,w
 pads[x,y]=(w,h,r[8],r[11],r[5],r[1])
for v in d['VIA'].values():
 x,y=v['centerX'],-v['centerY'];pads[x,y]=(v['viaDiameter'],v['viaDiameter'],'C',v['holeDiameter'],'DIP','via')
def padgeom(x,y,w,h,s):return Point(x,y).buffer(w/2) if s=='C' and w==h else box(x-w/2,y-h/2,x+w/2,y+h/2)
font={
'A':'0602404646 0343','B':'06003041423303 3344453606','C':'4101100005063645','D':'06002041452606','E':'40000646 0333','F':'400006 0333','G':'411000050636454323','H':'0006 4046 0343','I':'0040 2026 0646','J':'4045361605','K':'0006 400446','L':'000646','M':'0600234046','N':'06004640','O':'103041453616050110','P':'06003041423303','Q':'103041453616050110 2446','R':'06003041423303 2346','S':'4110000213334445360645','T':'0040 2026','U':'000516364540','V':'0003264340','W':'0006234640','X':'0046 4006','Y':'002340 2326','Z':'00400646',
'0':'103041453616050110','1':'112026 1636','2':'0110304142030646','3':'003041423323 3344453606','4':'3530 3630 300444','5':'4000033344453606','6':'30100105163645443303','7':'004016','8':'103041423313020110 1304051636454433','9':'453616 454110100102133343',
'+':'0343 2125','-':'0343','/':'4006','.':'2526',':':'2122 2425','>':'004306','<':'400346',' ':'','|':'2026'}
font.update({'A':'060210304246 0343','C':'4130100105163645','G':'41301001051636454323','S':'413010010213334445361605','2':'0110304142040646','4':'3630 300444','9':'4333130201103041453616','K':'0006 4004 1346','B':'06003041423303 3344453606','3':'003041423313 3344453606','6':'3010010516364544331304','0':'103041453616050110 0531'})
font.update({'2':'0110304142050646','4':'3630 300444','0':'103041453616050110 0531','A':'060210304246 0343','S':'413010010213334445361605','7':'004016','9':'4333130201103041453616','R':'06003041423303 2346','K':'0006 4004 1346'})
font['=']='0242 0444'
art=[];labels=[];layer=3
def line(pts,w=6,tag='-'):
 art.append((layer,pts,w,tag))
def txt(x,y,s,h=34,w=6,rot=0):
 # x/y in mil, referenced to top view, mirror glyphs for underside
 step=h*(.84 if layer==4 and y in (614,488) else .92)
 a=math.radians(rot);c=math.cos(a);q=math.sin(a)
 labels.append((layer,x,y,s,h))
 for i,ch in enumerate(s):
  for path in font[ch].split():
   p=[]
   for u,v in zip(path[::2],path[1::2]):
    dx=(i-(len(s)-1)/2)*step+(int(u)-2)*h*.15;dy=(int(v)-3)*h/6
    if layer==4:dx=-dx
    p.append((round(x+c*dx-q*dy,3),round(y+q*dx+c*dy,3)))
   line(p,w,s+'@'+str(x)+','+str(y))
def row(x,y,words,h=32,step=100):
 for i,v in enumerate(words.split()):txt(x+i*step,y,v,h)
def col(x,y,words,h=34,step=100):
 for i,v in enumerate(words.split()):txt(x,y+i*step,v,h)
def rail(x,y,x2,y2,w=6):line([(x,y),(x2,y2)],w,'rail'+str((x,y)))
def panel(x,y,width,height,w=6):
 l=x-width/2;r=x+width/2;t=y-height/2;b=y+height/2
 line([(l+16,t),(r,t),(r,b-16),(r-16,b),(l,b),(l,t+16),(l+16,t)],w,'panel'+str((x,y)))
def layout():
 global layer
 layer=3
 for x,y,num,pins in [(515,140,1,'A8 A9 GND 3V3'),(3075,145,3,'A26 A25 GND 3V3')]:
  row(x,y+87,pins);txt(x+150,y-90,'TX RX  UART'+str(num),32)
 row(1155,213,'A0 5V');row(1455,210,'A28 5V GND');row(2275,210,'A31 5V GND')
 txt(1205,36,'AUX',30);txt(1555,36,'SERVO 0',31);txt(2375,36,'SERVO 1',31)
 row(1810,276,'SDA SCL 3V3 GND');txt(1960,58,'TRACK  I2C',36)
 row(1430,650,'B15 B16 A12 B19 B18 B20 B24 A27 GND 3V3 5V')
 txt(1930,440,'H1   TRACK   8CH',38,7)
 row(3090,655,'GND B13 B12 3V3');txt(3240,462,'SONAR',38)
 row(3095,1040,'B25 A24 3V3 GND');txt(3345,856,'H9',34);row(3095,857,'TX RX',32)
 row(3565,2445,'3V3 B17 GND');txt(3665,2650,'H4  BEEP',32)
 row(2990,2275,'B0 GND')
 for x,n,p in [(3024,1,'A2'),(3165,2,'B22'),(3302,3,'A30')]:
  txt(x,2890,p,34);txt(x+68,2770,'R'+str(n+2),30,6,-90)
 for y,n,p in [(440,1,'A14'),(940,2,'B21')]:
  txt(3615,y,'K'+str(n),34);txt(3615,y+58,p,32);txt(3615,y-300 if n==1 else 590,'R'+str(n),31)
 col(3080,1595,'SDA SCL 3V3 GND',32)
 txt(3510,1690,'OLED',80,11);txt(3510,1805,'A16 / A17',40,7)
 txt(1965,1710,'FPC1   14P   3V3',38,7);txt(1710,1795,'14',31);txt(2220,1795,'1',31)
 txt(1970,1000,'MSPM0',126,18);txt(1970,1190,'G3507',140,18);txt(1970,1370,'DUAL MOTOR  /  01',45,7)
 rail(1510,852,2430,852,10);rail(1510,1460,2430,1460,10)
 txt(1970,2240,'U1   CORE',46,7)
 txt(1970,2350,'REV  1.0',38)
 for x,y,name in [(170,595,'M1'),(180,1995,'M2')]:
  txt(x,y-323,name,43,7) if name=='M1' else txt(337,1995,'M2',43,7,-90)
 txt(645,560,'IMU',52,8,-90)
 col(505,328,'NC 3V3 RX TX GND NC',32);col(789,328,'NC NC NC NC GND NC',32)
 col(294,954,'VM 3V3 GND AO1 AO2 M2.6 M2.1 GND',36)
 col(634,954,'PWMA AIN2 AIN1 STBY BIN1 BIN2 PWMB GND',36)
 txt(465,1304,'TB6612',56,9,-90)
 txt(942,1295,'U2   MOTOR',43,7,-90)
 txt(992,1865,'GIMBAL',36,6,-90);txt(992,2160,'DRIVE',36,6,-90)
 txt(835,2440,'GIMBAL 12V',35);row(735,2670,'GND +12',30,200)
 txt(1970,2678,'DC-DC',45,7);txt(1800,2540,'GND',31);txt(2160,2540,'GND',31)
 txt(1790,2820,'IN+',34);txt(2155,2820,'5V+',34)
 txt(450,2770,'GND 12V',32);txt(166,2495,'12V IN',34,6,-90)
 txt(1225,2520,'C4',34);txt(2645,2520,'C3',34)
 txt(1435,2755,'+',46,8);txt(2845,2755,'+',46,8)
 txt(1435,2655,'-',46,8);txt(2845,2655,'-',46,8)
 for x,sig in [(1075,1),(2795,-1)]:
  line([(x,546),(x,406),(x+sig*145,406)],9,'corner'+str(x))
  line([(x,2280),(x,2470),(x+sig*145,2470)],9,'base'+str(x))
 txt(3510,1930,'3V3   I2C',35)
 
 
 layer=4
 for x,y,pins in [(515,140,'TX RX GND 3V3'),(3075,145,'TX RX GND 3V3'),(1155,115,'A0 5V'),(1455,115,'A28 5V GND'),(2275,115,'A31 5V GND'),(1810,180,'SDA SCL 3V3 GND'),(1430,555,'B15 B16 A12 B19 B18 B20 B24 A27 GND 3V3 5V'),(3090,565,'GND B13 B12 3V3'),(3095,950,'B25 A24 3V3 GND'),(3565,2540,'3V3 B17 GND'),(2990,2405,'B0 GND')]:row(x,y+(101 if y==555 else 86),pins,30 if y==555 else 32)
 for x,y,pins in [(170,398,'AO2 GND B6 B7 3V3 AO1'),(180,1798,'U2.6 GND B11 B10 3V3 U2.7')]:col(x+119,y,pins,32,78.74)
 txt(65,595,'M1',43,7,-90);txt(65,1995,'M2',43,7,-90)
 col(515,328,'NC 3V3 A10 A11 GND NC',34);col(777,328,'NC NC NC NC GND NC',34)
 col(322,954,'VM 3V3 GND AO1 AO2 M2.6 M2.1 GND',36)
 col(612,954,'B4 B2 B3 3V3 A7 B14 B5 GND',40)
 col(3080,1595,'SDA SCL 3V3 GND',34)
 for r in {r[1]:r for r in j['pins']['rows'] if r[1].startswith('U1_')}.values():
  x=r[2];y=-r[3];name=r[6]
  if name.startswith('NET_'):name='NC'
  if re.fullmatch('[AB]0[0-9]',name):name=name[0]+name[2]
  xx=x+(-108 if round(x) in (1185,2585) else 108)
  if y<620 and round(x) in (1285,2585):xx=1371 if x<2000 else 2503;y=614 if y>550 else 488
  if name=='A22':xx=2848;y=935
  txt(xx,y,name,30 if y in (614,488) else 31)
 txt(1935,985,'G3507',114,16);txt(1935,1130,'TB6612  /  V1',44,7)
 panel(1935,1040,815,350,9)
 txt(665,47,'UART1',33);txt(3225,47,'UART3',33)
 txt(1960,78,'I2C',34)
 txt(1205,297,'NO SHUNT',33);
 txt(1935,385,'H1   TRACK',42,7)
 txt(1935,1670,'FPC1   PINOUT',43,7)
 for m,s in enumerate(['14 GND   13 3V3','11 B15   09 B16','08 A12   07 B19','06 B18   05 B20','04 B24   02 A27','01 03 10 12  NC']):txt(1935,1775+82*m,s,40,7)
 txt(3430,1570,'3V3 = 3.3V',39,7);txt(3430,1670,'5V = 5.0V',39,7)
 txt(3430,1870,'LOGIC 3V3',40,7)
 panel(3430,1720,495,520,7)
 txt(3240,427,'SONAR',36);txt(3245,810,'H9',36);row(3095,1120,'TX RX',32)
 txt(940,1300,'TB6612',42,7,90)
 txt(680,1760,'GIMBAL',36);txt(680,2060,'DRIVE',36)
 row(400,2760,'GND 12V');row(735,2635,'GND +12',34,200)
 txt(1970,2680,'12V > 5V',45,7);row(1670,2605,'GND GND',34,600);row(1670,2750,'IN+ 5V+',34,600)
layout()
def render(l):
 scale=1.4;im=Image.new('RGB',(round(W*scale),round(H*scale)),'#161d21');dr=ImageDraw.Draw(im)
 def xy(x,y):return round(scale*(x if l==3 else W-x)),round(y*scale)
 def path(p,w,col):dr.line([xy(*q) for q in p],col,max(1,round(scale*w)),joint='curve')
 for ll,w,x,y,u,v in gtracks:
  if ll==l-2:path([(x/2540,-y/2540),(u/2540,-v/2540)],w,'#20292d')
 if l==3:
  for p,w in edges:path(p,w,'#bcc8c7')
 holes=[]
 for (x,y),(w,h,s,r,t,n) in pads.items():
  if t=='SMD' and l==4:continue
  holes.append(padgeom(x,y,w,h,s))
  u,v=xy(x,y);a=w*scale/2;b=h*scale/2
  (dr.ellipse if s=='C' else dr.rectangle)((u-a,v-b,u+a,v+b),'#a9aeb0' if n!='via' else '#405254')
  if r:
   rr=r*scale/2;dr.ellipse((u-rr,v-rr,u+rr,v+rr),'#050709')
 mask=unary_union(holes);orn=unary_union([LineString(p).buffer(w/2) for p,w in edges]) if l==3 else None
 groups=collections.defaultdict(list)
 for ll,p,w,tag in art:
  if l!=ll:continue
  path(p,w,'#f8f8ef');groups[tag].append(LineString(p).buffer(w/2))
 objs={k:unary_union(v) for k,v in groups.items()}
 for tag,o in objs.items():
  if o.distance(mask)<6:print(l,'pad',tag,round(o.distance(mask),1))
  if orn is not None and o.distance(orn)<3:print(l,'edge',tag)
  if min(o.bounds[:2])<10 or o.bounds[2]>W-10 or o.bounds[3]>H-10:print(l,'outside',tag)
  for k,b in objs.items():
   if k>tag and o.distance(b)<4:print(l,'overlap',tag,k)
 im.resize((1181,886),Image.Resampling.LANCZOS).save(str(l)+'.png')
 im.resize((3150,2362),Image.Resampling.LANCZOS).save(hw/('Front.png' if l==3 else 'Back.png'))
import csv
def pack(a,b):return json.dumps(a,separators=(',',':'),ensure_ascii=False)+'||'+json.dumps(b,separators=(',',':'),ensure_ascii=False)+'|\n'
def hashes(p):return hashlib.sha256(p.read_bytes()).hexdigest()
pr=hw/'Car_TB6612_R1.epro2'
gr=hw/'Gerber_Car_TB6612_R1.zip'
uid='';buf=[];done=False
with zipfile.ZipFile(raw) as src,zipfile.ZipFile(pr,'w',zipfile.ZIP_DEFLATED) as dst:
 for n in src.namelist():
  data=src.read(n)
  if n.endswith('.epru'):
   for line0 in __import__('io').StringIO(data.decode()):
    if '||' not in line0 or line0.rstrip().endswith('|||'):buf.append(line0);continue
    aa,bb=map(json.loads,line0.rstrip().removesuffix('|').split('||',1))
    typ=aa['type']
    if typ=='DOCHEAD':
     if uid.startswith('08b27c'):
      for ix,(l,pts,w,tag) in enumerate(art):
       path=[pts[0][0],-pts[0][1],'L']+[a for x,y in pts[1:] for a in (x,-y)]
       buf.append(pack(dict(type='POLY',ticket=20290,id='ca0703b0%08x'%ix),dict(partitionId='',groupId=0,netName='',layerId=l,width=w,path=path,locked=False,zIndex=-1,polyType='NORMAL')))
      done=True
     uid=bb['uuid']
    if uid.startswith('08b27c'):
     if typ=='STRING':continue
     if typ=='ATTR' and bb.get('valueVisible'):
      bb['valueVisible']=False;line0=pack(aa,bb)
    if uid[:8] in ('07e9e413','8f9eabdd','432f53bc','e4891200','03abc343') and typ=='STRING' and bb['layerId'] in [3,4]:continue
    if uid.startswith('dbc68978') and typ=='POLY' and bb['layerId']==3:continue
    buf.append(line0)
   assert done
   data=''.join(buf).encode()
   Path('22.txt').write_bytes(data)
  if n=='project2.json':
   pj=json.loads(data);pj['title']='Car_TB6612_R1';data=json.dumps(pj,ensure_ascii=False,indent=2).encode()
  dst.writestr(n,data)
def newger(l):
 g=stripCore(ger(l)) if l==3 else ger(l)
 start,end=g.split('G04 Text Start*')[0],g.split('G04 Text End*')[1]
 seq=['G04 Car TB6612 R1 - silkscreen*'];prev=0
 widths=sorted(set(w for ll,p,w,t in art if l==ll))
 defs=''.join('%%ADD%dC,%.5f*%%\n'%(40+i,w*.0254) for i,w in enumerate(widths))
 for ll,p,w,t in art:
  if ll!=l:continue
  if prev!=w:seq.append('G54D%d*'%(40+widths.index(w)));prev=w
  for i,(x,y) in enumerate(p):seq.append('G01X%dY%dD0%d*'%(round(x*2540),round(-y*2540),1 if i else 2))
 return (start.replace('G75*',defs+'G75*')+'\n'.join(seq)+'\nG04 End of R1 labels*\n'+end).encode()
with zipfile.ZipFile(gr,'w',zipfile.ZIP_DEFLATED) as dst:
 for n in z.namelist():dst.writestr(n,newger(3) if n.endswith('.GTO') else newger(4) if n.endswith('.GBO') else z.read(n))
with zipfile.ZipFile(gr) as f:
 assert not f.testzip()
 assert sorted([n for n in z.namelist() if f.read(n)!=z.read(n)])==['Gerber_BottomSilkscreenLayer.GBO','Gerber_TopSilkscreenLayer.GTO']
 for l in (3,4):
  g=f.read(z.namelist()[l-1]).decode()
  assert g.strip().endswith('M02*') and g.count('G01')>=sum(len(p) for ll,p,w,t in art if ll==l)
with zipfile.ZipFile(pr) as f:assert not f.testzip()
new=docs(22);assert len(ds)==len(new)
for (a1,d1),(a2,d2) in zip(ds,new):
 assert a1==a2
 for k in d1:
  if a1['docType']=='PCB' and k in ['STRING','POLY','ATTR']:continue
  if a1['docType']=='FOOTPRINT' and k in ['STRING','POLY']:continue
  assert d1[k]==d2[k],k
pcb=next(b for a,b in new if a['docType']=='PCB')
assert len(pcb['POLY'])==len(art)+1
assert list(board(21))==list(board(22))
assert all(pcb['POLY'][k]==v for k,v in d['POLY'].items())
assert all((pos[r[1]]['x'],pos[r[1]]['y'],pos[r[1]]['angle'])==tuple(r[3:]) and r[2]=='T' for r in j['components']['rows'][:40])
p={n+'_'+k:v for n,m,_,l,nets in board(21) for k,v in nets.items() if v}
r={v[1]:v[6] for v in j['pins']['rows'] if v[1] in p}
assert len(p)==205 and all(r[k].upper()==v.upper() for k,v in p.items())
vias=[(float(x),float(y)) for x,y in re.findall(r'X([.\d]+)Y([-.\d]+)',z.read('Drill_PTH_Through_Via.DRL').decode())]
assert len(vias)==len(d['VIA'])==13 and all(any(math.dist((b['centerX']*.0254,b['centerY']*.0254),v)<.001 for v in vias) for b in d['VIA'].values())
with (hw/'Pinout.csv').open('w',encoding='utf-8-sig',newline='') as f:
 writer=csv.writer(f);writer.writerow(['位号','器件','焊盘','PCB网络','打样网络','安装面'])
 for n,m,_,l,nets in board(21):
  for k,v in nets.items():
   if v:writer.writerow([n if n!='+' else '云台输出 (+)',m,k,v,r[n+'_'+k],'Top'])
with (hw/'Silk.csv').open('w',encoding='utf-8-sig',newline='') as f:
 writer=csv.writer(f);writer.writerow(['层','中心 X (mil)','中心 Y 向下 (mil)','标记','字高 (mil)']);writer.writerows(labels)
print('verified',len(art),len(labels),hashes(pr),hashes(gr))
compare(22)
render(3)
render(4)
