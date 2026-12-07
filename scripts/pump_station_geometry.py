"""Editable geometry for the pump station in UE 5.5. Dimensions are centimetres."""
import math
import unreal as u


metal=(0.10,0.15,0.13)
olive=(0.17,0.22,0.15)
rust=(0.31,0.115,0.046)
dark=(0.049,0.056,0.051)
stone=(0.23,0.215,0.175)
brass=(0.58,0.34,0.085)
ivory=(0.65,0.61,0.48)
red=(0.53,0.088,0.028)
def add(a,b): return tuple(x+y for x,y in zip(a,b))
def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def mul(a,s): return tuple(x*s for x in a)
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def unit(a): return mul(a,1/math.sqrt(dot(a,a)))

class Parts:
    def __init__(self):
        self.v=[]; self.n=[]; self.uv=[]; self.tint=[]; self.tris=[]
    def face(self,ps,desired,color):
        origin=len(self.v)
        if dot(cross(sub(ps[2],ps[0]),sub(ps[1],ps[0])),desired)<0: ps=list(reversed(ps))
        n=unit(cross(sub(ps[2],ps[0]),sub(ps[1],ps[0])))
        tangent=unit(sub(ps[1],ps[0]))
        bitangent=cross(n,tangent)
        for p in ps:
            self.v.append(u.Vector(*p))
            self.n.append(u.Vector(*n))
            self.uv.append(u.Vector2D(dot(sub(p,ps[0]),tangent)/100,dot(sub(p,ps[0]),bitangent)/100))
            self.tint.append(u.LinearColor(*color,1.0))
        self.tris.extend(u.IntVector(origin,origin+i,origin+i+1) for i in range(1,len(ps)-1))
    def box(self,mid,ext,color):
        for axis in range(3):
            b,c=(axis+1)%3,(axis+2)%3
            for sign in (-1,1):
                normal=[0,0,0];normal[axis]=sign
                ps=[]
                for sb,sc in [(-1,-1),(1,-1),(1,1),(-1,1)]:
                    p=list(mid);p[axis]+=sign*ext[axis];p[b]+=sb*ext[b];p[c]+=sc*ext[c];ps.append(p)
                self.face(ps,normal,color)
    def tube(self,a,b,r,color,sides=8):
        d=unit(sub(b,a))
        i=unit(cross(d,(0,0,1) if abs(d[2])<0.9 else (0,1,0)))
        j=cross(d,i)
        ring=[add(mul(i,math.cos(2*math.pi*k/sides)*r),mul(j,math.sin(2*math.pi*k/sides)*r)) for k in range(sides)]
        for k,r1 in enumerate(ring):
            r2=ring[(k+1)%sides]
            self.face([add(a,r1),add(a,r2),add(b,r2),add(b,r1)],add(r1,r2),color)
        self.face([add(a,v) for v in ring],mul(d,-1),color)
        self.face([add(b,v) for v in ring],d,color)
    def mesh(self,name,folder='/Game/Environment/Props/PumpStation',material='/Game/Materials/M_VColor',collision=True):

        asset_path=f'{folder}/{name}'
        if u.EditorAssetLibrary.does_asset_exist(asset_path):
            raise RuntimeError(f'Asset already exists: {asset_path}')
        u.EditorAssetLibrary.make_directory(folder)
        buffers=u.GeometryScriptSimpleMeshBuffers()
        for prop,val in [('vertices',self.v),('triangles',self.tris),('normals',self.n),('uv0',self.uv),('vertex_colors',self.tint)]: buffers.set_editor_property(prop,val)
        dm=u.DynamicMesh()
        u.GeometryScript_MeshEdits.append_buffers_to_mesh(dm,buffers)
        opts=u.GeometryScriptCreateNewStaticMeshAssetOptions()
        opts.enable_collision=False
        sm,outcome=u.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm,asset_path,opts)
        assert sm and sm.get_num_triangles(0)==len(self.tris),(sm,outcome)
        sm.set_material(0,u.load_asset(material))
        sms=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
        if collision: sms.add_simple_collisions(sm,u.ScriptingCollisionShapeType.BOX)
        # Unique generated UVs for the baked-lighting path.
        bs=sms.get_lod_build_settings(sm,0);bs.generate_lightmap_u_vs=True
        sms.set_lod_build_settings(sm,0,bs)
        sm.set_editor_property('light_map_coordinate_index',1)
        assert u.EditorAssetLibrary.save_loaded_asset(sm,False)
        return sm

def pump_model():
    p=Parts()
    p.box((0,0,9),(196,87,9),stone)
    for x in (-98,50): p.box((x,0,32),(47,47,14),dark)
    p.tube((-167,0,83),(-40,0,83),45,olive,10)
    p.box((-114,0,121),(28,21,9),dark)
    for x in (-153,-126,-96,-66):
        p.tube((x,0,83),(x+3,0,83),48,metal,10)
    p.tube((-40,0,83),(0,0,83),21,rust)
    p.tube((28,-47,84),(28,47,84),48,metal,10)
    p.tube((28,-87,84),(28,-47,84),24,rust)
    p.tube((28,-95,84),(28,-85,84),32,brass)
    p.tube((28,0,112),(28,0,170),22,metal)
    p.tube((28,0,166),(174,0,166),21,rust)
    for x in (53,141): p.tube((x,0,166),(x+7,0,166),27,metal)
    p.tube((174,0,169),(174,0,32),21,rust)
    p.tube((174,0,12),(174,0,33),31,metal)
    p.tube((107,0,173),(107,0,201),7,brass,6)
    # Red valve, open-centred profile survives the elevated game camera.
    for k in range(6):
        a,b=2*math.pi*k/6,2*math.pi*(k+1)/6
        s=(107+math.cos(a)*25,math.sin(a)*25,203)
        t=(107+math.cos(b)*25,math.sin(b)*25,203)
        p.tube(s,t,3.8,red,4)
        if k%2==0:p.tube((107,0,203),s,2.4,red,4)
    return p

def panel_model():
    p=Parts()
    p.box((0,0,6),(62,38,6),stone)
    for x in (-33,33):p.box((x,0,36),(5,5,25),rust)
    p.box((0,0,104),(51,25,55),olive)
    p.box((0,0,162),(55,29,4),metal)
    p.box((0,-26,107),(43,2,43),dark)
    p.box((0,-29,107),(39,2,39),olive)
    for x in (-17,16):
        p.tube((x,-30,129),(x,-34,129),12,dark)
        p.tube((x,-34.2,129),(x,-35,129),9,ivory)
    p.box((-13,-33,90),(12,4,4),red)
    p.box((17,-33,90),(4,4,9),brass)
    for x in (-23,-8,7,22): p.box((x,-32,77),(4,1,1.5),dark)
    return p


def grass_candidate(original):
    # One opaque, two-sided material. Seven tapered blades share no invisible card area.
    q=Parts()
    b=original.get_bounding_box()
    w=max(1,(b.max.x-b.min.x+b.max.y-b.min.y)/4.0)
    h=max(1,b.max.z-b.min.z)
    for i,(r,ht,span) in enumerate([(0.65,0.65,0.22),(0.3,1.0,0.26),(0.57,.82,.22),(.40,.63,.24),(.64,.66,.23),(.25,.98,.25),(.4,.55,.19)]):
        a=i*2.3999
        dx,dy=math.cos(a),math.sin(a)
        px,py=-dy,dx
        x,y=r*w*dx,r*w*dy
        width=w*span
        lo=(x-width*px,y-width*py,b.min.z)
        ro=(x+width*px,y+width*py,b.min.z)
        bend=(x+.24*w*dx,y+.24*w*dy,b.min.z+.50*h*ht)
        ml=(bend[0]-width*.58*px,bend[1]-width*.58*py,bend[2])
        mr=(bend[0]+width*.58*px,bend[1]+width*.58*py,bend[2])
        tip=(x+.44*w*dx+width*.2*px,y+.44*w*dy+width*.2*py,b.min.z+h*ht)
        tone=[(.18,.16,.069),(.205,.198,.087),(.156,.174,.075)][i%3]
        q.face([lo,ro,mr,ml],(dx,dy,0),tuple(t*.74 for t in tone))
        q.face([ml,mr,tip],(dx,dy,0),tone)
    return q
