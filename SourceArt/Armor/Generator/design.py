"""Form hard-surface panels directly against the captured neutral-pose body.

Sign convention of the original FBXs: +X left, -Y towards the face, +Z up.
The old joint weights, clothing and attachment seams stay intact. Added rigid
parts use the same local space and skeleton. No textures or extra materials.
"""
from pathlib import Path
import argparse
import numpy as np

D=Path(__file__).parent

def read(path):
    v=[];f=[];rgb=[];weights=[]
    for row in path.read_text().splitlines():
        bits=row.split()
        if bits[0]=='v': v.append([float(s) for s in bits[1:4]])
        elif bits[0]=='f':
            f.append([int(s) for s in bits[1:4]])
            rgb.append([float(s) for s in bits[4:7]])
        elif bits[0]=='w': weights.append((bits[1],int(bits[2]),float(bits[3])))
    return np.array(v),np.array(f),np.array(rgb),weights

def linear(hexcolor):
    rgb=np.array([int(hexcolor[k:k+2],16)/255 for k in (0,2,4)])
    return np.where(rgb<.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)

# Normal axis, direction toward the observer, axes in the drawing plane.
VIEWS={'front':(1,-1,0,2),'back':(1,1,0,2),'top':(2,1,0,1),
       'left':(0,1,1,2),'right':(0,-1,1,2)}

class Design:
    def __init__(self,path):
        self.v,self.f,self.rgb,self.w=read(path)
        self.nv=[];self.nf=[];self.nc=[];self.bones=[]
        self.weights=[{} for v in self.v]
        for name,idx,val in self.w: self.weights[idx][name]=val
    def surface(self,i,j,view):
        axis,sign,a,b=VIEWS[view]
        t=self.v[self.f];u=t[:,1]-t[:,0];v=t[:,2]-t[:,0]
        x=i-t[:,0,a];y=j-t[:,0,b]
        det=u[:,a]*v[:,b]-v[:,a]*u[:,b]
        det=np.where(abs(det)<1e-10,np.nan,det)
        alpha=(x*v[:,b]-v[:,a]*y)/det;beta=(u[:,a]*y-x*u[:,b])/det
        mask=(alpha>=-1e-6)&(beta>=-1e-6)&(alpha+beta<=1.000001)
        depth=t[:,0,axis]+alpha*u[:,axis]+beta*v[:,axis]
        if mask.any():
            candidates=np.where(mask)[0]; k=candidates[np.argmax(sign*depth[candidates])]; mix={}
            for vert,strength in zip(self.f[k],(1-alpha[k]-beta[k],alpha[k],beta[k])):
                for bone,w in self.weights[vert].items(): mix[bone]=mix.get(bone,0)+w*max(strength,0)
            return depth[k],mix
        coords=self.v[:,[a,b]]; idx=np.argmin(np.sum((coords-[i,j])**2,axis=1));return self.v[idx,axis],self.weights[idx]
    def shell(self,view,points,color,bone,thickness=.011,bevel=.13):
        axis,sign,a,b=VIEWS[view]
        outline=np.array(points);center=outline.mean(axis=0)
        origin=len(self.nv);N=len(points)
        for q,h in [(outline,-.003),(outline,.001),(center+(outline-center)*(1-bevel),thickness)]:
            for i,j in q:
                p=np.zeros(3);p[a]=i;p[b]=j;depth,weights=self.surface(i,j,view);p[axis]=depth+sign*h
                self.nv.append(p);self.bones.append(weights if weights else {bone:1.0})
        rgb=linear(color)
        def face(ids,scale):
            self.nf.append([origin+k for k in ids]);self.nc.append(rgb*scale)
        for k in range(N):
            j=(k+1)%N
            for row,shade in ((0,.46),(1,.81)):
                o=N*row
                face((o+k,o+j,o+N+j),shade);face((o+k,o+N+j,o+N+k),shade)
        i,j=center; depth,weights=self.surface(i,j,view)
        p=np.zeros(3);p[a]=i;p[b]=j;p[axis]=depth+sign*(thickness+.001)
        self.nv.append(p);self.bones.append(weights if weights else {bone:1.0})
        for k in range(N):face((3*N,2*N+k,2*N+(k+1)%N),1)
        # All outlines use a common orientation in their 2D plane. Flip
        # the section as a whole if the front normal points into the body.
        fcount=5*N
        ids=self.nf[-1];p,q,s=(self.nv[x] for x in ids)
        if np.cross(q-p,s-p)[axis]*sign<0:
            for tri in self.nf[-fcount:]:tri.reverse()
    def panel(self,view,x,y,w,h,clr,bone,depth=.012,tilt=0,cham=.18):
        # Clipped corners are readable on screen at the game's camera angle.
        outline=[(-1,-1+cham),(-1+cham,-1),(1-cham,-1),(1,-1+cham),
                 (1,1-cham),(1-cham,1),(-1+cham,1),(-1,1-cham)]
        self.shell(view,[(x+i*w/2+j*tilt,y+j*h/2) for i,j in outline],clr,bone,depth)
    def write(self,path):
        with path.open('w') as stream:
            for p,weights in zip(self.nv,self.bones):
                pairs=sorted(((b,w) for b,w in weights.items() if w>0.0001), key=lambda p:-p[1])[:4]
                total=sum(w for b,w in pairs)
                print('v',*p,len(pairs),*(value for b,w in pairs for value in (b,w/total)),file=stream)
            for tri,c in zip(self.nf,self.nc):print('f',*tri,*c,file=stream)

def outfit(d,t,slot):
    P=d.panel;S=d.shell
    if slot=='Head' and t==2:
        # Split visor surround and protective chin fairing. Three unequal surfaces
        # distinguish a repaired motorcycle shell from the open military helmet.
        for sign in (-1,1):
            S('front',[(sign*x,z) for x,z in [(0.007,1.705),(.103,1.699),(.115,1.680),(.033,1.687)]],
              '83918E','C_Head',.011)
            S('front',[(sign*x,z) for x,z in [(.084,1.675),(.126,1.694),(.126,1.634),(.077,1.601),(.048,1.615)]],
              '6A6460','C_Head',.015)
        S('front',[(-.083,1.619),(0,1.627),(.083,1.619),(.06,1.583),(0,1.571),(-.06,1.583)],'66574C','C_Head',.018)
        P('top',-.043,-.004,.037,.139,'987A57','C_Head',.005,.014)
        P('left',-.024,1.683,.068,.054,'745640','C_Head',.011)
    if slot=='Head' and t==3:
        for x in (-.078,.078):
            P('top',x,.006,.029,.166,'70664F','C_Head',.007,tilt=-x*.22)
        S('front',[(-.111,1.75),(-.073,1.779),(.074,1.779),(.111,1.75),(.063,1.734),(-.07,1.735)],'5E644E','C_Head',.013)
        for side in ('left','right'):
            P(side,.002,1.681,.081,.071,'585A48','C_Head',.009,-.008)
        P('back',0,1.692,.137,.063,'635A44','C_Head',.009)
    if slot=='Torso' and t==2:
        for x,z,w,h,shift in [(.282,-.006,.116,.176,-.022),(.342,.009,.101,.153,-.014)]:
            P('top',x,z,w,h,'827F73' if x<.3 else '676B6B','L_UpperArm',.020,shift)
        P('top',-.292,.005,.112,.14,'766347','R_UpperArm',.014,.018)
        S('back',[(-.161,1.384),(-.076,1.43),(.105,1.354),(.13,1.303),(.072,1.292),(-.12,1.345)],'78654C','C_Spine02',.014)
        S('front',[(-.138,1.326),(-.05,1.354),(-.017,1.316),(-.035,1.243),(-.132,1.228)],'705845','C_Spine02',.018)
        P('front',.113,1.214,.062,.088,'726F60','C_Spine02',.018,.006)
        P('back',.114,1.02,.108,.090,'76563D','C_Spine01',.022,-.005)
    if slot=='Torso' and t==3:
        S('back',[(-.150,1.389),(-.094,1.438),(.098,1.438),(.151,1.389),(.117,1.21),
                  (.074,1.163),(-.074,1.163),(-.117,1.21)],'61654F','C_Spine02',.025)
        for sign in (-1,1):
            P('top',sign*.204,-.005,.064,.148,'736E56','L_Shoulder' if sign>0 else 'R_UpperArm',.014,tilt=sign*.008)
            P('front',sign*.135,1.362,.045,.112,'7D765E','C_Spine02',.010,tilt=sign*.007)
        for x in (-.115,0,.115):
            P('front',x,1.275,.057,.032,'85846B','C_Spine02',.005)
        P('back',0,1.093,.218,.088,'736D55','C_Spine01',.027)
    if slot=='Legs':
        for sign in (-1,1):
            side='left' if sign>0 else 'right';leg='L_' if sign>0 else 'R_'
            x=sign*.157
            if t==2:
                S('front',[(sign*a,z) for a,z in [(.111,.50),(.163,.528),(.205,.489),(.197,.435),(.151,.411),(.116,.431)]],'82827B',leg+'Claf',.017)
                P(side,-.023,.666,.119,.052,'73674C',leg+'Thigh',.012,-.005)
                P('front',x,.246,.080,.067,'634F41',leg+'Claf',.010,sign*.008)
            else:
                S('front',[(sign*a,z) for a,z in [(.119,.511),(.191,.511),(.209,.487),(.192,.428),(.155,.401),(.12,.43)]],'656D56',leg+'Claf',.018)
                P(side,-.011,.662,.117,.119,'645F4C',leg+'Thigh',.015,-.009)
                P('front',x,.222,.09,.04,'696044',leg+'Claf',.012,sign*.008)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('workdir',type=Path)
    args=parser.parse_args()
    for file in sorted(args.workdir.glob('SK_Armor_T[23]_*.base')):
        _,_,tier,slot=file.stem.split('_')
        d=Design(file);outfit(d,int(tier[1]),slot)
        d.write(file.with_suffix('.add'))
        print(file.stem,len(d.f),'+',len(d.nf),'=',len(d.f)+len(d.nf))
