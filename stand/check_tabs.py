# Compares the official Waveshare STEP geometry with the LCARS stand parameters (read-only; no model is changed).
# Usage: python -I check_fit.py <pkgs-dir> <file.stp> <make_stand.py> <out-dir>
# Geometry = OpenCASCADE (cadquery-ocp). Points = tessellation vertices (deflection 0.05 mm) of every leaf part, with the
# full assembly placement. STEP frame: origin = screen centre, +Z = out of the front glass, front glass face z = +3.4.
import sys, json, math, re
sys.path.insert(0, sys.argv[1])
import numpy as np
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.XCAFApp import XCAFApp_Application
from OCP.XCAFDoc import XCAFDoc_DocumentTool, XCAFDoc_ShapeTool
from OCP.TDF import TDF_Label
from OCP.collections import Sequence_TDF_Label as Seq
from OCP.TDataStd import TDataStd_Name
from OCP.TopLoc import TopLoc_Location
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.BRep import BRep_Tool
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_FACE
from OCP.TopoDS import TopoDS
STP, MS, OUT = sys.argv[2], sys.argv[3], sys.argv[4]
src = open(MS, encoding='utf-8').read()
P = eval('dict(' + src.split('P = dict(', 1)[1].split('\n)', 1)[0] + ')')
lip, wall, sw = P['lip'], P['wall'], P['slot_w']
T = lip + P['lens_stack'] + P['depth_clear']
Dd = 2 * wall + sw
ring_z0 = wall + (sw - (T + P['tab_t'])) / 2
pocket_r = (P['lens_d'] + P['lens_clear']) / 2
Z_FRONT = 3.4  # measured: front face of cover glass in STEP

app = XCAFApp_Application.GetApplication_s()
doc = TDocStd_Document(TCollection_ExtendedString("MDTV-XCAF")); app.InitDocument(doc)
rd = STEPCAFControl_Reader(); rd.SetNameMode(True); rd.ReadFile(STP); rd.Transfer(doc)
st = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
def nm(l):
    n = TDataStd_Name(); return n.Get().ToExtString() if l.FindAttribute(TDataStd_Name.GetID_s(), n) else ''
shapes=[]
parts = []  # (name, path, Nx3 points)
def pts(shape):
    BRepMesh_IncrementalMesh(shape, 0.05, False, 0.3, True)
    out = []; ex = TopExp_Explorer(shape, TopAbs_FACE)
    while ex.More():
        f = TopoDS.Face(ex.Current()); loc = TopLoc_Location()
        tri = BRep_Tool.Triangulation_s(f, loc)
        if tri is not None:
            tr = loc.Transformation()
            for i in range(1, tri.NbNodes() + 1):
                p = tri.Node(i).Transformed(tr); out.append((p.X(), p.Y(), p.Z()))
        ex.Next()
    return np.array(out) if out else np.zeros((0, 3))
def walk(label, path, loc):
    lab = label; n = nm(label)
    if st.IsReference_s(label):
        r = TDF_Label(); st.GetReferredShape_s(label, r); lab = r; n = n or nm(r)
    if st.IsAssembly_s(lab):
        cs = Seq(); st.GetComponents_s(lab, cs)
        for i in range(1, cs.Length() + 1):
            c = cs.Value(i); walk(c, path + [nm(lab)], loc.Multiplied(st.GetLocation_s(c)))
    else:
        a = pts(XCAFDoc_ShapeTool.GetShape_s(lab).Moved(loc))
        if len(a): shapes.append(XCAFDoc_ShapeTool.GetShape_s(lab).Moved(loc));parts.append((n, '/'.join(path), a))
fs = Seq(); st.GetFreeShapes(fs)
for i in range(1, fs.Length() + 1): walk(fs.Value(i), [], TopLoc_Location())
allp = np.vstack([p for _, _, p in parts])

from OCP.BRepExtrema import BRepExtrema_DistShapeShape
from OCP.BRepPrimAPI import BRepPrimAPI_MakeBox
from OCP.gp import gp_Pnt,gp_Trsf,gp_Ax1,gp_Dir
from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform
report=[]
for ang in P['tab_angles']:
 for typ,lo,hi in [('toe',(36.2,-3.5,-2.6),(37.4,3.5,0.95)),('body',(36.2,-4.5,-4.4),(45,4.5,-2.4))]:
  box=BRepPrimAPI_MakeBox(gp_Pnt(*lo),gp_Pnt(*hi)).Shape()
  rot=gp_Trsf();rot.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),math.radians(180-ang))
  tab=BRepBuilderAPI_Transform(box,rot,True).Shape()
  candidates=[]
  for idx,(name,path,points) in enumerate(parts):
   if np.hypot(points[:,0],points[:,1]).max()<32:continue
   dist=BRepExtrema_DistShapeShape(tab,shapes[idx]);dist.Perform();assert dist.IsDone()
   candidates.append((round(dist.Value(),4),name))
  report.append((ang,typ,sorted(candidates)[:4]))
print(report)
json.dump(report,open('clearance.json','w'),indent=2)
assert all(row[2][0][0]>0.1 for row in report)
