import sys,zipfile,xml.etree.ElementTree as ET
sys.path.insert(0,sys.argv[1])
import trimesh as t,numpy as np
from pathlib import Path
from PIL import Image,ImageDraw
root=Path(__file__).parent
p=root/'LCARS47-v2-plate'
def load(name):return t.load(root/'stl'/(name+'.stl'))
a,b,c=map(load,['frame','base','tabs'])
parts=[a,b]+[c.submesh([np.flatnonzero(abs(c.triangles_center[:,1]-y)<6)],append=True) for y in [-32,-16,0]]
assert sum(len(i.faces) for i in parts[2:])==len(c.faces)
for m,(x,y) in zip(parts,[(90,49),(90,137),(28,33),(28,49),(28,65)]):
 m.apply_translation([x,y,0]-np.r_[m.bounds.mean(0)[:2],m.bounds[0,2]])
assert all(m.is_volume and m.bounds[0,2]==0 for m in parts)
gap=min(max(np.maximum(i.bounds[0,:2]-j.bounds[1,:2],j.bounds[0,:2]-i.bounds[1,:2])) for n,i in enumerate(parts) for j in parts[:n]);assert gap>4
allm=t.util.concatenate(parts);allm.export(p.with_suffix('.stl'))
u=t.load(p.with_suffix('.stl'));assert u.is_volume and np.isclose(u.volume,allm.volume)
model=ET.Element('model',xmlns='http://schemas.microsoft.com/3dmanufacturing/core/2015/02',unit='millimeter');res=ET.SubElement(model,'resources');build=ET.SubElement(model,'build')
for n,m in enumerate(parts,1):
 obj=ET.SubElement(res,'object',id=str(n),type='model',name=['Frame','Base','Clip A','Clip B','Clip C'][n-1]);mesh=ET.SubElement(obj,'mesh');vs=ET.SubElement(mesh,'vertices');fs=ET.SubElement(mesh,'triangles')
 for xyz in m.vertices:ET.SubElement(vs,'vertex',dict(zip('xyz',map(str,xyz.tolist()))))
 for face in m.faces:ET.SubElement(fs,'triangle',dict(zip(['v1','v2','v3'],map(str,face))))
 ET.SubElement(build,'item',objectid=str(n))
with zipfile.ZipFile(p.with_suffix('.3mf'),'w',8) as z:
 z.writestr('[Content_Types].xml','<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
 z.writestr('_rels/.rels','<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel" Target="/3D/3dmodel.model"/></Relationships>')
 z.writestr('3D/3dmodel.model',ET.tostring(model,encoding='utf-8',xml_declaration=True))
with zipfile.ZipFile(p.with_suffix('.3mf')) as z:
 assert z.testzip() is None
 r=ET.fromstring(z.read('3D/3dmodel.model'));assert len(r[0])==len(r[1])==5
 for obj,item,m in zip(r[0],r[1],parts):
  assert obj.get('id')==item.get('objectid');v,f=obj[0];q=t.Trimesh([[float(a.get(i)) for i in 'xyz'] for a in v],[[int(a.get(i)) for i in ('v1','v2','v3')] for a in f],process=False);assert q.is_volume and np.allclose(q.bounds,m.bounds) and np.isclose(q.volume,m.volume)
print('5 closed solids; gap',gap,'bounds',u.bounds,'size',u.extents)
im=Image.new('RGB',(1440,1440),'#17222f');draw=ImageDraw.Draw(im)
for i in range(0,1441,80):draw.line((i,0,i,1440),'#344455');draw.line((0,i,1440,i),'#344455')
for m,col in zip(parts,['#ffab49','#a5baff']+['#dda2d0']*3):
 for j in np.argsort(m.triangles_center[:,2]):
  if m.face_normals[j,2]>0:draw.polygon([(8*xx,1440-8*yy) for xx,yy,zz in m.triangles[j]],col,outline=None)
 for e in m.face_adjacency_edges[m.face_adjacency_angles>0.3]:
  if m.vertices[e,2].min()>0:draw.line([(8*xx,1440-8*yy) for xx,yy,zz in m.vertices[e]],'#3a3845',width=2)
im.resize((600,600),Image.Resampling.LANCZOS).save(p.with_suffix('.png'))
