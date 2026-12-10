"""Blender 5.1 background authoring and export of the field recorder station."""
import bpy, math, sys, json
from pathlib import Path
from mathutils import Vector, Matrix

root = Path(__file__).parent
review = Path(sys.argv[sys.argv.index('--')+1]) if '--' in sys.argv else root
review.mkdir(exist_ok=True,parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
mat=bpy.data.materials.new('FieldRadio'); mat.use_nodes=True
shader=mat.node_tree.nodes.get('Principled BSDF')
shader.inputs['Roughness'].default_value=.73
image=bpy.data.images.load(str(root/'T_FieldRadio_Color.png'))
tex=mat.node_tree.nodes.new('ShaderNodeTexImage'); tex.image=image
mat.node_tree.links.new(tex.outputs['Color'],shader.inputs['Base Color'])
image.pack()
parts=[]

def pixel(x,y):
    return (x/512,1-y/512)

def plain(ob, swatch):
    ob.data.materials.append(mat)
    uv=ob.data.uv_layers.active or ob.data.uv_layers.new(name='UVMap')
    coords=[tuple(v.co) for v in ob.data.vertices]
    ext=[max(max(v[i] for v in coords)-min(v[i] for v in coords),.00001) for i in range(3)]
    mn=[min(v[i] for v in coords) for i in range(3)]
    for poly in ob.data.polygons:
        axis=max(range(3),key=lambda i:abs(poly.normal[i]))
        ax,ay=[i for i in range(3) if i!=axis]
        for loop in poly.loop_indices:
            p=coords[ob.data.loops[loop].vertex_index]
            uv.data[loop].uv=pixel(swatch*64+4+55*(p[ax]-mn[ax])/ext[ax],393+108*(p[ay]-mn[ay])/ext[ay])
    parts.append(ob)
    return ob

def box(name,loc,dimensions,color,bevel=0, angle=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=loc)
    ob=bpy.context.object; ob.name=name; ob.dimensions=dimensions
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    if bevel:
        m=ob.modifiers.new('Stamped edges','BEVEL'); m.width=bevel; m.segments=1
        bpy.ops.object.modifier_apply(modifier=m.name)
    ob.rotation_euler.z=angle
    return plain(ob,color)

def axis_cyl(name,loc,radius,depth,color,front=False,n=12):
    bpy.ops.mesh.primitive_cylinder_add(vertices=n,radius=radius,depth=depth,location=loc)
    ob=bpy.context.object;ob.name=name
    if front: ob.rotation_euler.x=math.pi/2
    return plain(ob,color)

def decal(name,points,region):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(points,[],[list(range(len(points)))])
    mesh.update()
    ob=bpy.data.objects.new(name,mesh); scene.collection.objects.link(ob)
    mesh.materials.append(mat)
    uv=mesh.uv_layers.new(name='UVMap')
    for loop,xy in zip(mesh.polygons[0].loop_indices,region):
        uv.data[loop].uv=pixel(*xy)
    parts.append(ob)
    return ob

def plate(name,x0,x1,y,z0,z1,rect):
    l,t,r,b=rect
    return decal(name,[(x0,y,z0),(x1,y,z0),(x1,y,z1),(x0,y,z1)],[(l,b),(r,b),(r,t),(l,t)])

def lid(name,x0,x1,y0,y1,z,rect):
    l,t,r,b=rect
    return decal(name,[(x0,y0,z),(x1,y0,z),(x1,y1,z),(x0,y1,z)],[(l,b),(r,b),(r,t),(l,t)])

def cable(name,points,r,color,segments=7):
    # Tubular polygonal cable with transported cross sections.
    vertices=[]; faces=[]; last=None
    for k,p in enumerate(points):
        center=Vector(p)
        axis=(Vector(points[min(k+1,len(points)-1)])-Vector(points[max(k-1,0)])).normalized()
        if last is None: last=axis.cross(Vector((0,0,1)) if abs(axis.z)<.8 else Vector((0,1,0))).normalized()
        first=(last-axis*last.dot(axis)).normalized()
        other=axis.cross(first)
        for i in range(segments):
            a=i*math.tau/segments
            vertices.append(tuple(center+r*(first*math.cos(a)+other*math.sin(a))))
        if k:
            for i in range(segments):
                j=(i+1)%segments
                s=(k-1)*segments
                faces.append((s+i,s+j,s+j+segments,s+i+segments))
        last=first
    faces.append(tuple(reversed(range(segments))))
    faces.append(tuple(range(len(vertices)-segments,len(vertices))))
    mesh=bpy.data.meshes.new(name); mesh.from_pydata(vertices,[],faces);mesh.update()
    ob=bpy.data.objects.new(name,mesh);scene.collection.objects.link(ob); return plain(ob,color)

# Both instruments sit on the same shallow rack, with the pivot at the crate surface.
box('Mounting sled',(0,0,.009),(.405,.202,.018),2,.004)
box('Receiver shell',(-.066,.006,.094),(.266,.185,.165),0,.009)
box('Raised facia',(-.066,-.090,.096),(.258,.009,.154),2,.004)
plate('Printed receiver facia',-.191,.059,-.0946,.024,.169,(3,3,378,210))
lid('Louvered top',-.189,.058,-.079,.089,.1766,(4,225,377,370))
for x in (-.194,.062):
    for y in (-.066,.071):
        box('Corner shoe',(x,y,.028),(.014,.032,.029),4)
    cable('Front rack handle',[(x,-.090,.040),(x,-.114,.042),(x,-.116,.049),(x,-.116,.142),(x,-.113,.151),(x,-.090,.152)],.004,5,7)
for x in (-.157,-.025):
    box('Top reinforcing strip',(x,.015,.1778),(.004,.158,.0025),1)

def rfxy(x,y):
    return (-.191+(x-3)/375*.250,.169-(y-3)/207*.145)
for x,y,rad in ((202,135,.0205),(304,140,.0145),(112,144,.007)):
    xx,zz=rfxy(x,y)
    axis_cyl('Knob collar',(xx,-.097,zz),rad*1.12,.004,5,True)
    knob=axis_cyl('Fluted knob',(xx,-.106,zz),rad,.015,3,True,24)
    for v in knob.data.vertices:
        a=math.atan2(v.co.y,v.co.x)
        if round(a/math.tau*24)%2: v.co.x*=.91;v.co.y*=.91
    box('Index inlay',(xx+.002,-.114,zz+rad*.49),(.0017,.001,rad*.66),6)
xx,zz=rfxy(48,148)
axis_cyl('Mic socket',(xx,-.100,zz),.010,.012,5,True)

# Hand-held push-to-talk handset clipped to the top left. The coiled lead hangs on the front.
box('Mic cradle',(-.138,-.012,.183),(.066,.082,.010),4,.003)
box('Hand microphone',(-.138,-.012,.196),(.064,.080,.027),3,.009)
lid('Slotted microphone face',-.166,-.110,-.046,.021,.2096,(393,221,507,309))
box('Thumb switch',(-.173,-.012,.196),(.009,.049,.015),5,.003)
cord=[(-.138,-.052,.197),(-.143,-.071,.193),(-.152,-.089,.179),(-.168,-.108,.158),(-.178,-.125,.133)]
for i in range(25):
    a=i*math.tau/7
    cord.append((-.178+.007*math.cos(a),-.125+.006*math.sin(a),.131-.00255*i))
cord.extend([(-.173,-.128,.062),(-.167,-.130,.051),(-.161,-.126,.049),(xx,-.117,.054),(xx,-.105,zz)])
cable('Coiled transmitter cable',cord,.0029,3,5)

# Strap handle and short folding rod create a legible silhouette from gameplay distance.
cable('Carry handle',[(.005,.046,.177),(.005,.046,.199),(.009,.046,.205),(.043,.046,.205),(.047,.046,.199),(.047,.046,.177)],.0048,3,8)
axis_cyl('Aerial base',(-.167,.073,.182),.010,.015,4)
cable('Rod antenna',[(-.167,.073,.185),(-.171,.076,.218),(-.182,.081,.278)],.0019,5,6)

# Field recorder. Recessed plate and separate spools on the upper face signal recorded speech.
box('Recorder shell',(.136,.008,.062),(.123,.180,.106),1,.006)
lid('Recorder transport deck',.079,.193,-.075,.090,.1152,(391,2,509,210))
for n,cx in enumerate((.105,.168)):
    cy=.023
    axis_cyl('Tape wound spool',(cx,cy,.119),.024,.007,3,False,14)
    axis_cyl('Spool flange',(cx,cy,.124),.025,.004,5,False,16)
    points=[];uv=[]; left=390 if n==0 else 452
    for i in range(16):
        a=i*math.tau/16
        points.append((cx+.0249*math.cos(a),cy+.0249*math.sin(a),.1261))
        uv.append((left+29+28*math.cos(a),346-28*math.sin(a)))
    decal('Three-hole spool cap',points,uv)
    axis_cyl('Spindle pin',(cx,cy,.127),.003,.003,6,False,8)
for x,color in ((.093,7),(.119,3),(.143,3),(.169,3)):
    box('Transport key',(x,-.061,.1167),(.018,.012,.003),color)
for x in (.094,.119,.144,.169):
    box('Recorder grille',(x,-.0825,.066),(.013,.0013,.036),2)
for x in (-.178,.178):
    box('Skid',(x,0,.003),(.019,.190,.006),3)

# Keep all editable components in the Blend, export a single joined mesh and one atlas.
bpy.ops.object.select_all(action='DESELECT')
for o in parts:o.select_set(True)
scene.render.engine='CYCLES'; scene.cycles.samples=14
scene.render.resolution_x=960;scene.render.resolution_y=720;scene.render.resolution_percentage=100
scene.world=bpy.data.worlds.new('Dusk studio');scene.world.use_nodes=True
scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.235,.248,.232,1)
scene.world.node_tree.nodes['Background'].inputs[1].default_value=.42
def light(name,position,power,size,color):
    data=bpy.data.lights.new(name,'AREA');data.energy=power;data.shape='DISK';data.size=size;data.color=color
    ob=bpy.data.objects.new(name,data);scene.collection.objects.link(ob);ob.location=position
    ob.rotation_euler=(Vector((0,0,.09))-ob.location).to_track_quat('-Z','Y').to_euler()
light('Warm softbox',(-.46,-.56,.80),12,.52,(1,.91,.76))
light('Cool fill',(.54,-.27,.52),6,.46,(.78,.86,1))
light('Edge',(.21,.56,.63),12,.40,(1,.91,.72))
cam=bpy.data.cameras.new('Preview'); scene.camera=bpy.data.objects.new('Preview',cam);scene.collection.objects.link(scene.camera)
scene.camera.location=(.39,-.76,.51)
scene.camera.rotation_euler=(Vector((0,0,.113))-scene.camera.location).to_track_quat('-Z','Y').to_euler()
cam.type='ORTHO';cam.ortho_scale=.62;cam.clip_start=.01
scene.render.film_transparent=False
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(root/'FieldRadio.blend'))
bpy.context.view_layer.objects.active=parts[0];bpy.ops.object.join()
joined=bpy.context.object;joined.name='SM_FieldRadioRecorder'
bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
joined.data.calc_loop_triangles()
assert len(joined.data.materials)==1
report={'triangles':len(joined.data.loop_triangles),'dimensions_m':list(joined.dimensions),'materials':len(joined.data.materials),'texture_px':list(image.size),'parts_in_blend':len(parts)}
(review/'blender.json').write_text(json.dumps(report,indent=2))
# Unreal reflects Y on import. Present the controls toward the quest marker south of the crate.
turn=Matrix.Rotation(math.pi,4,'Z')
joined.data.transform(turn)
bpy.ops.export_scene.fbx(filepath=str(root/'SM_FieldRadioRecorder.fbx'),use_selection=True,object_types={'MESH'},bake_anim=False,axis_forward='-Y',axis_up='Z',apply_unit_scale=True,use_mesh_modifiers=True,path_mode='STRIP')
joined.data.transform(turn.inverted())
ground=box('Studio ground',(0,0,-.015),(200,200,.027),2)
floor=bpy.data.materials.new('Backdrop');floor.diffuse_color=(.116,.127,.110,1);ground.data.materials.clear();ground.data.materials.append(floor)
scene.render.filepath=str(review/'FieldRadio-preview.png');bpy.ops.render.render(write_still=True)
print('RADIO',report)
