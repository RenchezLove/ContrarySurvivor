"""Build the two wearable sets from the shipped character's fitted, rigged clothes."""
from pathlib import Path
import math
import argparse
import numpy as np
import subprocess

FULL = math.tau
PALETTE = {
    'leather':(88,65,48), 'strap':(111,82,57), 'edge':(124,118,98),
    'rubber':(48,47,43),'steel':(91,91,82),'scuff':(136,129,109),
    'bag':(92,88,61),'web':(113,108,76),'green':(91,99,68),
    'khaki':(114,119,82),'green_dark':(66,73,53),'cloth':(71,61,49),
    'metal_dark':(67,69,67),'visor':(82,86,78),'tape':(128,113,84),
    'seam':(78,75,58)}
def normalize(a):
    a=np.asarray(a,float);return a/max(1e-12,np.linalg.norm(a))
def tile(material,st):
    i=list(PALETTE).index(material);u,v=st
    return ((512+(i%4)*128+12+104*u)/1024,1-(512+(i//4)*128+12+104*(1-v))/1024)
class Mesh:
    def __init__(self,path,tier,slot):
        self.v=[];self.weights=[];self.faces=[];self.tier=tier;self.slot=slot
        self.original_faces=[]
        for line in Path(path).read_text().splitlines():
            p=line.split()
            if p[0]=='v':
                self.v.append(np.array(p[1:4],float));self.weights.append({})
            elif p[0]=='w':
                self.weights[int(p[2])][p[1]]=float(p[3])
            elif p[0]=='f':
                ids=list(map(int,p[1:4]));uv=np.array(p[4:10],float).reshape(3,2);norm=np.array(p[10:19],float).reshape(3,3)
                # Same FBX UV convention as both source atlases (V=0 at the bottom).
                uv*=.5
                uv+=((0,.5) if slot=='Head' else ((.5,.5) if tier==2 else (0,0)))
                self.original_faces.append((ids,uv,norm))
        self.base=np.array(self.v);self.btri=np.array([f[0] for f in self.original_faces])
        for f in self.original_faces:
            # Remove only the hair hidden under the shell. Keep ears, face and chin.
            if slot=='Head':
                mid=self.base[f[0]].mean(axis=0)
                if mid[2]>1.735:continue
                if tier==2 and (mid[2]<1.600 or mid[1]>.032):continue
                if tier==2:
                    # The salvaged helmet is worn over an opaque padded liner.
                    f=(f[0],[tile('rubber',(.5+p[0]*2,.5+(p[2]-1.65)*2)) for p in self.base[f[0]]],f[2])
            if slot=='Torso':
                cent=self.base[f[0]].mean(axis=0)
                if abs(cent[0])>.80 or (abs(cent[0])<.115 and cent[2]>1.442):
                    part='rubber' if abs(cent[0])>.80 else 'cloth' if tier==2 else 'green_dark'
                    f=(f[0],[tile(part,uv) for uv in [(0,0),(1,0),(.5,1)]],f[2])
            self.faces.append(f)
    def verts(self,points,bone=None):
        ids=[]
        for p in points:
            p=np.asarray(p);dist=np.sum((self.base-p)**2,axis=1);ix=np.argsort(dist)[:4];mix={}
            if bone:mix={bone:1}
            else:
                coeff=1/(.00003+dist[ix])**1.7;coeff/=coeff.sum()
                for vi,k in zip(ix,coeff):
                    for name,v in self.weights[vi].items():mix[name]=mix.get(name,0)+k*v
            ids.append(len(self.v));self.v.append(p);self.weights.append(mix)
        return ids
    def grid(self,rows,material,out,*,wrap=False,bone=None,smooth=True):
        # Shared ring vertices plus area-weighted normals across ring seams.
        R,C=len(rows),len(rows[0]);points=np.asarray(rows,float).reshape((-1,3));ids=self.verts(points,bone)
        tris=[]
        for j in range(R-1):
            for i in range(C if wrap else C-1):
                k=(i+1)%C
                a,b,c,d=j*C+i,j*C+k,(j+1)*C+k,(j+1)*C+i
                for tr in [(a,b,c),(a,c,d)]:
                    tr=list(tr);pa,pb,pc=points[tr];n=np.cross(pb-pa,pc-pa)
                    if np.linalg.norm(n)<1e-9:continue
                    if n@out((pa+pb+pc)/3)<0:tr.reverse();n=-n
                    tris.append((tr,n,j,i))
        normals=np.zeros(points.shape)
        for tr,n,j,i in tris:
            for index in tr:normals[index]+=n
        for tr,n,j,i in tris:
            selected=material(j,i) if callable(material) else material
            uvs=[tile(selected,((k%C)/(C-1),(k//C)/(R-1))) for k in tr]
            nn=[normalize(normals[k]) if smooth else normalize(n) for k in tr]
            self.faces.append(([ids[k] for k in tr],uvs,nn))
    def ring(self,rings,mat,*,sectors=12,bone=None):
        # Ring callback receives angle measured from the front towards the left ear.
        rows=[[f(i*FULL/sectors) for i in range(sectors)] for f in rings];cx,cy=np.mean(rows[0],axis=0)[:2]
        self.grid(rows,mat,lambda p:np.array([p[0]-cx,p[1]-cy,0]),wrap=True,bone=bone)
    def front(self,x,z,side=-1):
        a,b=self.base[:,0],self.base[:,2];tris=self.btri
        aa=a[tris];bb=b[tris]
        du=aa[:,1]-aa[:,0];dv=aa[:,2]-aa[:,0];wu=bb[:,1]-bb[:,0];wv=bb[:,2]-bb[:,0]
        det=du*wv-dv*wu;ix=np.where(abs(det)>1e-9)[0]
        u=((x-aa[ix,0])*wv[ix]-(z-bb[ix,0])*dv[ix])/det[ix];v=(du[ix]*(z-bb[ix,0])-wu[ix]*(x-aa[ix,0]))/det[ix]
        ok=(u>=0)&(v>=0)&(u+v<=1)
        if not ok.any():
            d=(a-x)**2+(b-z)**2;return self.base[np.argmin(d),1]
        k=ix[ok];verts=self.base[tris[k],1]
        ys=verts[:,0]+u[ok]*(verts[:,1]-verts[:,0])+v[ok]*(verts[:,2]-verts[:,0]);return ys.min() if side<0 else ys.max()
    def panel(self,contour,mat,*,height=.012,side=-1,surface=None,bone=None):
        outline=np.array(contour);ctr=np.mean(outline,axis=0);get=surface or (lambda x,z:self.front(x,z,side))
        layers=[(1,0),(.96,height*.62),(.83,height)]
        rings=[np.array([(x,get(x,z)+side*h,z) for x,z in ctr+(outline-ctr)*scale]) for scale,h in layers]
        # Front panel side walls have their own normals; keep the top face continuous.
        self.grid(rings,mat,lambda p:np.array([p[0]-ctr[0],side*.1,p[2]-ctr[1]]),wrap=True,bone=bone)
        inside=rings[-1];apex=np.array([ctr[0],get(*ctr)+side*(height+.001),ctr[1]])
        self.grid([inside,[apex]*len(inside)],mat,lambda p:np.array([0,side,0]),wrap=True,bone=bone)
    def strip(self,points,material,*,side=-1,height=.017):
        # 2D ribbons wrap around the fitted jacket, with tiny bevels at either edge.
        rows=[]
        for x,z,w in points:
            rows.append([(x+k*w,self.front(x+k*w,z,side)+side*(height-(.003 if abs(k)==1 else 0)),z) for k in (-1,-.77,.77,1)])
        self.grid(rows,material,lambda p:np.array([0,side,0]))
    def save(self,path):
        # Compact unreferenced scalp/degenerate-centre vertices.
        live=sorted({i for tri,uv,n in self.faces for i in tri});mapping={v:i for i,v in enumerate(live)}
        with Path(path).open('w',encoding='ascii') as f:
            for idx in live:
                w=sorted(((b,float(k)) for b,k in self.weights[idx].items() if k>1e-6),key=lambda p:-p[1])[:4]
                total=sum(x[1] for x in w);assert total>0
                print('v',*self.v[idx],len(w),*(item for b,k in w for item in (b,k/total)),file=f)
            for tri,uv,n in self.faces:
                print('f',*(mapping[i] for i in tri),*np.array(uv).flatten(),*np.array(n).flatten(),file=f)

# Build the large forms at their final resolution. A plate can share one UV panel
# across the entire front; preserving those edges matters at gameplay distance.
def facet(m, indices, points, material, outward, uv=None, normals=None):
    p=np.asarray(points); plane=normalize(np.cross(p[1]-p[0],p[2]-p[0]))
    if uv is None:
        dims=[k for k in range(3) if k!=np.argmax(np.abs(plane))]
        proj=p[:,dims];uv=(proj-proj.min(0))/np.maximum(np.ptp(proj,axis=0),.00001)
    if uv is not None:uv=np.array([tile(material,q) for q in uv])
    n=normals if normals is not None else [plane if plane@outward>=0 else -plane]*len(indices)
    for i in range(1,len(indices)-1):
        order=[0,i,i+1]
        if np.cross(p[i]-p[0],p[i+1]-p[0])@outward<0:order.reverse()
        if np.linalg.norm(np.cross(p[i]-p[0],p[i+1]-p[0]))>1e-8:
            m.faces.append(([indices[j] for j in order],uv[order],[n[j] for j in order]))

def hull(m,rings,mats,bone=None,smooth=False,caps=(False,True)):
    rows=[np.asarray(row,float) for row in rings];ids=[m.verts(row,bone) for row in rows]
    center=np.mean(rows,axis=(0,1)); cols=len(rows[0]); top=np.mean(rows[-1],axis=0);bot=np.mean(rows[0],axis=0)
    axis=normalize(top-bot)
    for j in range(len(rows)-1):
        for i in range(cols):
            k=(i+1)%cols
            p=np.array([rows[j][i],rows[j][k],rows[j+1][k],rows[j+1][i]])
            dx=p.mean(0)-center;out=dx-axis*(axis@dx)
            norm=None
            if smooth:
                norm=[]
                for ri,ci in ((j,i),(j,k),(j+1,k),(j+1,i)):
                    h=rows[ri][(ci+1)%cols]-rows[ri][(ci-1)%cols]
                    v=rows[min(len(rows)-1,ri+1)][ci]-rows[max(0,ri-1)][ci]
                    n=normalize(np.cross(h,v));norm.append(n if n@out>=0 else -n)
            mat=mats(j,i) if callable(mats) else mats
            facet(m,[ids[j][i],ids[j][k],ids[j+1][k],ids[j+1][i]],p,mat,out,
                [(i/cols,j/(len(rows)-1)),((i+1)/cols,j/(len(rows)-1)),((i+1)/cols,(j+1)/(len(rows)-1)),(i/cols,(j+1)/(len(rows)-1))],norm)
    for r,sign,cap in ((0,-1,caps[0]),(-1,1,caps[1])):
        if cap:facet(m,ids[r],rows[r],mats(max(0,len(rows)-2) if r else 0,0) if callable(mats) else mats,axis*sign)

def oval(rx,ry,z,n=10,cy=-.012,cx=0):
    return [(cx+rx*math.sin(a),cy-ry*math.cos(a),z(a) if callable(z) else z) for a in [i*FULL/n for i in range(n)]]

def applique(m, contour, f, mat, side=-1, rise=.02, bevel=.84, edge=None,bone=None):
    # A wrapped relief plate with chamfered front corners, open only against cloth.
    q=np.asarray(contour); center=q.mean(0);inner=center+(q-center)*bevel
    rows=[np.array([(x,f(x,z)+side*d,z) for x,z in uv]) for uv,d in ((q,0),(inner,rise))]
    rings=[m.verts(p,bone) for p in rows]; n=len(q)
    for i in range(n):
        j=(i+1)%n;pts=[rows[0][i],rows[0][j],rows[1][j],rows[1][i]]
        d=q[[i,j]].mean(0)-center
        facet(m,[rings[0][i],rings[0][j],rings[1][j],rings[1][i]],pts,edge or mat,np.array([d[0],side*.03,d[1]]))
    # A fan centred on the fitted surface holds the volume on a curved chest.
    pc=np.array([center[0],f(*center)+side*(rise+.002),center[1]]);idx=m.verts([pc],bone)[0]
    st=(inner-q.min(0))/np.maximum(np.ptp(q,axis=0),.0001)
    def front_normal(x,z):
        h=.001
        # Analytic slope of the garment envelope, consistent across adjacent facets.
        return normalize([side*(f(x-h,z)-f(x+h,z))/(2*h),side,side*(f(x,z-h)-f(x,z+h))/(2*h)])
    for i in range(n):
        j=(i+1)%n
        facet(m,[rings[1][i],rings[1][j],idx],[rows[1][i],rows[1][j],pc],mat,np.array([0,side,0]),[st[i],st[j],(.5,.5)],
              [front_normal(*inner[i]),front_normal(*inner[j]),front_normal(*center)])

def rect(x,z,w,h,cut=.14):
    sx=w*.5;sz=h*.5
    return [(x+sx*u,z+sz*v) for u,v in ((-1,-1+cut),(-1+cut,-1),(1-cut,-1),(1,-1+cut),(1,1-cut),(1-cut,1),(-1+cut,1),(-1,1-cut))]

def quad(x,z,w,h):
    return [(x-w/2,z-h/2),(x+w/2,z-h/2),(x+w/2,z+h/2),(x-w/2,z+h/2)]

def ribbon(m, points, widths, material, bone=None):
    pts=np.array(points); wd=np.array(widths);rows=np.stack((pts-wd,pts+wd),axis=1)
    verts=[m.verts(pair,bone) for pair in rows]
    for j in range(len(pts)-1):
        p=[*rows[j],rows[j+1][1],rows[j+1][0]]
        out=np.mean(p,axis=0)-[0,0,1.26]
        out[2]*=.38
        facet(m,[*verts[j],verts[j+1][1],verts[j+1][0]],p,material,out,[(0,0),(1,0),(1,1),(0,1)])

def head(m,t):
    bone='C_Head'
    if t==2:
        # A flared, two-tone salvaged shell with a raised brow and an integrated
        # dark visor. Sculpt the crown separately from the angular lower face.
        n=12
        rim=lambda a:1.666+.055*max(math.cos(a),0)**2-.030*max(-math.cos(a),0)
        hull(m,[oval(.147,.166,rim,n),oval(.151,.171,lambda a:rim(a)+.012,n),
                oval(.142,.157,1.763,n),oval(.105,.119,1.807,n),oval(.044,.064,1.826,n)],
             lambda j,i:'rubber' if j==0 else 'steel' if i in (0,11) and j>=2 else 'metal_dark',bone,True)
        def surface(x,z):return -.021-.156*math.sqrt(max(.05,1-(x/.149)**2))
        # Change the silhouette at the jaw: cheek notches and pointed chin.
        # A front star-shaped chin shell in two convex halves, with neutral seam.
        for s in (-1,1):
            cheek=[(s*x,z) for x,z in ((0,1.531),(.081,1.551),(.119,1.605),(.139,1.680),(.091,1.650),(.04,1.628),(0,1.624))]
            applique(m,cheek,surface,'steel',rise=.014,bevel=.88,edge='metal_dark',bone=bone)
        # Lens bends around the face. Two convex halves hold the nose bridge.
        for s in (-1,1):
            g=[(s*x,z) for x,z in ((.006,1.669),(.033,1.651),(.096,1.659),(.128,1.685),(.107,1.704),(.023,1.700),(.006,1.696))]
            applique(m,[(x,z-.009) for x,z in g],surface,'visor',rise=.020,bevel=.83,edge='rubber',bone=bone)
        # Tapered temples and neck band close the outline from the sides/rear.
        hull(m,[oval(.095,.132,1.533,n),oval(.117,.147,1.563,n),oval(.130,.159,lambda a:1.602+.066*(1-math.cos(a))*.5,n)],'rubber',bone,True,(False,False))
        for s in (-1,1):
            for j in range(2):
                x=s*(.040+.023*j)
                applique(m,[(x-.005,1.564+.005*j),(x+.005,1.568+.005*j),(x+.005,1.599+.005*j),(x-.005,1.595+.005*j)],lambda x,z:surface(x,z)-.016,'rubber',rise=.002,bevel=.97,bone=bone)
    else:
        n=12
        rim=lambda a:1.67+.053*max(math.cos(a),0)**1.5-.032*max(-math.cos(a),0)
        hull(m,[oval(.141,.163,rim,n),oval(.149,.177,lambda a:rim(a)+.007,n),oval(.144,.163,lambda a:rim(a)+.020,n),
                oval(.137,.151,1.769,n),oval(.097,.109,1.813,n),oval(.052,.073,1.830,n)],
             lambda j,i:'green_dark' if j<2 else 'green',bone,True)
        # Helmet brow band passes over the temples; opaque rim under the lip.
        hull(m,[oval(.145,.169,lambda a: max(1.702,rim(a)+.020),n),
                oval(.143,.166,lambda a:max(1.702,rim(a)+.020)+.016,n)],'web',bone,False,(False,False))
        def surf(x,z):return -.018-.158*math.sqrt(max(.05,1-(x/.147)**2))
        for s in (-1,1):
            g=[(s*x,z) for x,z in ((.007,1.735),(.031,1.727),(.091,1.731),(.108,1.751),(.094,1.772),(.024,1.773),(.007,1.761))]
            applique(m,g,surf,'visor',rise=.019,bevel=.68,edge='rubber',bone=bone)
        # A folded neck gaiter wraps the chin, leaving the eyes and nose visible.
        hull(m,[oval(.099,.144,1.518,n),oval(.114,.162,1.561,n),
                oval(.115,.159,lambda a:1.583+.043*max(math.cos(a),0)**2,n)],lambda j,i:'green_dark' if j==0 else 'bag',bone,True,(False,False))

def shoulder(m,s,large):
    # Overlapping angular plates, shaped across the arm on a five-point arch.
    arcs=np.radians([-82,-46,0,46,82])
    def plate(lo,hi,rad,mat):
        rows=[]
        for x,r,z in [(lo,rad*.86,1.367),(lo+.027,rad,1.377),(hi,rad*.91,1.354)]:
            rows.append([(s*x,math.sin(a)*r, z+math.cos(a)*r) for a in arcs])
        m.grid(rows,mat,lambda p:np.array([s*.06,p[1],p[2]-1.350]),smooth=False)
    if large:
        plate(.195,.356,.143,'steel');plate(.331,.408,.126,'metal_dark')
        # One bright keeper picks out the leading shoulder in the overhead view.
        plate(.235,.254,.149,'tape')
    else:plate(.213,.327,.118,'leather')

def torso(m,t):
    # Use a full curved collar; fixed rings avoid loss of the back neckline.
    hull(m,[oval(.147,.147,lambda a:1.43+.018*(1-math.cos(a)),10),oval(.123,.130,1.499,10),oval(.092,.119,1.516,10)],'cloth' if t==2 else 'green_dark',caps=(False,False))
    # A garment envelops the chest; stitching it to every tiny wrinkle of the
    # underlying mesh produces dimples in the carried plates and sags the belt.
    body=lambda x,z:-.178+.050*(x/.205)**2+.035*max(0,(z-1.355)/.095)
    back=lambda x,z:.183-.048*(x/.21)**2-.030*max(0,(z-1.36)/.095)
    def belt(a,z):
        x=.211*math.sin(a);s=-1 if math.cos(a)>=0 else 1
        return (x*1.04,m.front(x,z,s)+s*.014,z)
    hull(m,[[belt(i*FULL/16,z) for i in range(16)] for z in (1.023,1.077)],'strap' if t==2 else 'web',caps=(False,False))
    if t==2:
        shoulder(m,1,True);shoulder(m,-1,False)
        for sign in (-1,1):
            contour=[(sign*x,z) for x,z in ((.010,1.133),(.044,1.096),(.169,1.112),(.202,1.169),(.198,1.289),(.152,1.367),(.067,1.411),(.011,1.350))]
            applique(m,contour,body,'leather',rise=.031,edge='cloth')
        pts=[(.163,1.437),(.129,1.392),(.056,1.317),(-.031,1.234),(-.118,1.152),(-.168,1.071)]
        ribbon(m,[(x,body(x,z)-.047,z) for x,z in pts],[(.024,0,-.016)]*len(pts),'strap')
        ribbon(m,[(x,back(x,z)+.023,z) for x,z in pts],[(.024,0,-.016)]*len(pts),'strap')
        applique(m,quad(-.015,1.252,.054,.047),lambda x,z:body(x,z)-.05,'edge',rise=.005,edge='metal_dark')
        # Crossbody satchel at the opposite hip counterbalances the pauldron.
        applique(m,rect(-.134,1.067,.168,.125,.25),body,'leather',rise=.066,edge='cloth')
        applique(m,[(-.214,1.118),(-.056,1.119),(-.063,1.079),(-.121,1.058),(-.198,1.073)],lambda x,z:body(x,z)-.069,'strap',rise=.006)
    else:
        # Deep single chest carrier, stepped edges leave clearance for the arms.
        c=[(-.158,1.335),(-.119,1.412),(-.065,1.430),(.061,1.430),(.119,1.412),(.158,1.335),(.204,1.302),(.194,1.128),(.154,1.092),(-.154,1.092),(-.194,1.128),(-.204,1.302)]
        applique(m,c,body,'green',rise=.048,bevel=.88,edge='green_dark')
        applique(m,quad(-.051,1.341,.069,.023),lambda x,z:body(x,z)-.051,'tape',rise=.004)
        for s in (-1,1):
            path=[(s*.126,body(s*.126,1.338)-.055,1.338),(s*.133,-.145,1.410),(s*.148,-.045,1.468),(s*.148,.045,1.468),(s*.126,.149,1.399)]
            ribbon(m,path,[(.033,0,0)]*len(path),'khaki')
        for x in (-.127,0,.127):
            z=1.162+(.008 if x==0 else 0)
            pf=lambda a,b:body(a,b)-.047
            applique(m,rect(x,z,.112,.145,.16),pf,'bag',rise=.077,bevel=.94,edge='green_dark')
            applique(m,[(x-.056,z+.073),(x+.056,z+.073),(x+.054,z+.032),(x+.016,z+.014),(x-.038,z+.022)],lambda a,b:pf(a,b)-.077,'khaki',rise=.005,edge='web')
        pack=[(-.147,1.155),(-.162,1.288),(-.144,1.397),(-.096,1.445),(.09,1.445),(.145,1.401),(.162,1.295),(.141,1.155),(.102,1.103),(-.104,1.103)]
        applique(m,pack,back,'bag',side=1,rise=.147,bevel=.77,edge='green_dark')
        applique(m,rect(0,1.333,.236,.127,.20),lambda x,z:back(x,z)+.146,'web',side=1,rise=.013)
        for x in (-.071,.071):
            ribbon(m,[(x,back(x,z)+d,z) for z,d in [(1.397,.127),(1.353,.164),(1.243,.158),(1.174,.138)]],[(.010,0,0)]*4,'green_dark')
    applique(m,rect(0,1.050,.084,.043,.15),lambda x,z:body(x,z)-.017,'edge',rise=.009)

def legs(m,t):
    for s in (-1,1):
        x=s*.133
        k=[(x+u,z) for u,z in ((-.070,.495),(-.048,.529),(.045,.525),(.076,.492),(.06,.434),(.018,.403),(-.039,.416),(-.065,.449))]
        f=lambda a,z:m.front(a,z)
        applique(m,k,f,'metal_dark' if t==2 else 'green_dark',rise=.030,edge='cloth')
        inner=[(x+(a-x)*.8,.465+(z-.465)*.77) for a,z in k]
        applique(m,inner,lambda a,z:f(a,z)-.030,'steel' if t==2 else 'green',rise=.014,edge='rubber')
        if t==3 or s==1:
            shin=[(x-.054,.364),(x-.041,.402),(x+.049,.395),(x+.064,.362),(x+.034,.230),(x-.026,.214)]
            applique(m,shin,f,'leather' if t==2 else 'bag',rise=.020,edge='rubber')
        px=s*.154
        applique(m,rect(px,.715,.115,.141,.23),f,'cloth' if t==2 else 'bag',rise=.031)
        applique(m,[(px-.057,.781),(px+.055,.783),(px+.047,.752),(px,.735),(px-.051,.747)],lambda a,z:f(a,z)-.033,'strap' if t==2 else 'web',rise=.006)

def build(work,root,out):
    from coarse import coarse
    subprocess.run(["node", str(Path(__file__).with_name("surface.cjs")), str(root), str(work), str(out)], check=True)
    for tier in (2,3):
        pending=[]
        for slot,make in (('Head',head),('Torso',torso),('Legs',legs)):
            source='SK_Cloth_T0_Head' if slot=='Head' else 'SK_Armor_T1_'+slot
            m=Mesh(work/(source+'.mesh'),tier,slot)
            base=m.faces
            m.faces=[]
            make(m,tier)
            gear=m.faces
            pending.append((slot,m,base,gear))
        # Geometric panels retain the intended silhouette and physical separation.
        # Only the fitted skin and cloth get simplified within the remaining budget.
        remaining=1498-sum(len(gear) for _,_,_,gear in pending)
        weights=(.17,.48,.35) if tier==2 else (.22,.44,.34)
        print('T',tier, 'gear',[(slot,len(gear)) for slot,_,_,gear in pending],'underlayer budget',remaining,flush=True)
        for (slot,m,base,gear),ratio in zip(pending,weights):
            m.faces=base
            budget=min(int(remaining*ratio),len(base))
            if len(base)>budget:coarse(m,budget,work.parent/'reduce.dll')
            m.faces.extend(gear)
            vertices=np.asarray(m.v,float)
            def nondegenerate(face):
                a,b,c=vertices[list(face[0])]
                return np.linalg.norm(np.cross(b-a,c-a))>1e-10
            m.faces=[face for face in m.faces if nondegenerate(face)]
            name=f'SK_Armor_T{tier}_{slot}'
            m.save(work/(name+'.model'));print(name,len(m.faces),'triangles',flush=True)

if __name__=='__main__':
    cli=argparse.ArgumentParser()
    for arg in ('work','root','out'):cli.add_argument(arg,type=Path)
    a=cli.parse_args();build(a.work,a.root,a.out)


