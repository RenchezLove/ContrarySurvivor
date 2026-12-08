"""Attribute-aware LOD0 reduction. Keep rig weights and lock modular connection loops."""
import ctypes as C
from pathlib import Path
import numpy as np
from collections import defaultdict

def coarse(mesh,limit,binary):
    func=C.CDLL(str(binary)).reduce_gear
    func.argtypes=[C.c_void_p,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_void_p,C.c_size_t];func.restype=C.c_size_t
    verts=[];attrs=[];indices=[];locks=[];remap=[];by_key={}
    for ids,uv,ns in mesh.faces:
        for i,st,n in zip(ids,uv,ns):
            pos=mesh.v[i];st=np.asarray(st)
            # Padded 128px gear swatches are almost constant: use planar UVs within their
            # original island to avoid artificial topology boundaries at every bevel.
            if st[0]>.50001 and st[1]<.5:
                tile=np.floor(st*8)
                st=(tile+.48+.12*np.sin(np.array([pos[0]*12+pos[1]*9,pos[2]*12])))/8
            key=(i,*np.round(st,5))
            if key not in by_key:
                by_key[key]=len(verts);verts.append(pos);attrs.append(list(st)+list(n));remap.append(i)
                seam=(mesh.slot=='Head' and abs(pos[2]-1.532)<.0025) or (mesh.slot=='Legs' and abs(pos[2]-.910)<.003) or (mesh.slot=='Torso' and (abs(pos[2]-.900)<.003 or abs(pos[2]-1.549)<.003))
                locked=seam and i<len(mesh.base)
                if mesh.slot=='Head':
                    angle=np.arctan2(pos[0],-(pos[1]+.012))
                    # Preserve a symmetric set of angular stations on the crown.
                    # Retain the eyes and the nose on the small visible central face.
                    if i>=len(mesh.base) and pos[2]>1.742 and abs(angle/(np.pi/4)-round(angle/(np.pi/4)))<.03:locked=True
                    if i<len(mesh.base) and pos[1]<-.105 and abs(pos[0])<.061 and 1.582<pos[2]<1.689:locked=True
                locks.append(int(locked))
            indices.append(by_key[key])
    xyz=np.ascontiguousarray(verts,dtype='f4');attr=np.ascontiguousarray(attrs,dtype='f4');lk=np.array(locks,dtype='u1')
    ind=np.array(indices,dtype='u4');dest=np.empty_like(ind)
    # Protect any UV discontinuity. A collapse across atlas islands interpolates
    # unrelated parts of the texture, e.g. cheeks into the black atlas background.
    positions=defaultdict(list)
    for k,p in enumerate(xyz):positions[tuple(np.round(p,5))].append(k)
    for group in positions.values():
        uvs=attr[group,:2]
        if len(group)>1 and np.max(np.ptp(uvs,axis=0))>.0005:
            for k in group:lk[k]|=2
    size=func(dest.ctypes.data,ind.ctypes.data,len(ind),xyz.ctypes.data,len(xyz),attr.ctypes.data,lk.ctypes.data,limit*3)
    assert size%3==0 and 0<size<=limit*3,(mesh.slot,size//3,limit)
    mesh.faces=[]
    for tri in dest[:size].reshape(-1,3):
        mesh.faces.append((tuple(remap[k] for k in tri),attr[tri,:2],attr[tri,2:]))
