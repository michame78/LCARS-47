# Parametric stand for Waveshare ESP32-S3-Touch-LCD-2.1 (round, 480x480). Units: mm.
# Usage: python -I make_stand.py <path-to-trimesh+manifold3d-dir> <out-dir>
import sys, json, math
sys.path.insert(0, sys.argv[1])
import numpy as np, trimesh
from trimesh.transformations import rotation_matrix, translation_matrix
OUT = sys.argv[2]

# ---- parameters ------------------------------------------------------------
P = dict(
    lens_d=75.00,        # VERIFIED: Waveshare wiki "Dimensions 75.00+-0.1 (R) mm"
    lens_clear=0.60,     # my printing clearance (pocket = lens_d + clear)
    lens_stack=5.50,     # UNVERIFIED (read from 2D drawing image): front face -> rear of LCD/TP module
    depth_clear=0.30,    # my clearance
    pcb_d=66.00,         # semi-verified (drawing image, 2 readings agree)
    pcb_depth=4.00,      # UNVERIFIED: 9.5 total - 5.5 module (drawing image)
    lip=2.0, view_d=60.0,  # front lip; opening >> active area (~53.3-53.9, readings differ)
    ring_od=90.0,
    tab_angles=[45, 135, 270], tab_r_in=36.2, tab_r_out=45.0, tab_w=9.0, tab_t=2.0,
    screw_r=41.4, pilot_d=1.8, pilot_depth=4.5, tab_hole_d=2.4,   # M2x6 self-tapping/thread-forming
    tilt=22.0, slot_clear=0.4, slot_w=10.4, wall=3.0, saddle_half_w=44.0, bay_half_w=26.0,
    plate_h=4.0, plate_w=110.0, plate_rear=45.0, plate_front=8.0, embed=2.0, view_open_d=72.0,
)
EN = 'manifold'
def cyl(r, h, z0, sec=240):
    c = trimesh.creation.cylinder(radius=r, height=h, sections=sec)
    c.apply_translation([0, 0, z0 + h / 2]); return c
def box(x0, x1, y0, y1, z0, z1):
    b = trimesh.creation.box(extents=[x1 - x0, y1 - y0, z1 - z0])
    b.apply_translation([(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2]); return b
def diff(a, *cuts):
    for c in cuts: a = trimesh.boolean.difference([a, c], engine=EN)
    return a
def uni(*ms): return trimesh.boolean.union(list(ms), engine=EN)
def inter(a, b): return trimesh.boolean.intersection([a, b], engine=EN)

pocket_r = (P['lens_d'] + P['lens_clear']) / 2
T = P['lip'] + P['lens_stack'] + P['depth_clear']          # ring thickness
# ---- 1. frame (print FRONT FACE DOWN) -------------------------------------
frame = cyl(P['ring_od'] / 2, T, 0)
cuts = [cyl(pocket_r, T - P['lip'] + 1, P['lip']), cyl(P['view_d'] / 2, P['lip'] + 2, -1)]
for a in P['tab_angles']:
    x, y = P['screw_r'] * math.cos(math.radians(a)), P['screw_r'] * math.sin(math.radians(a))
    c = cyl(P['pilot_d'] / 2, P['pilot_depth'] + 1, T - P['pilot_depth'], 48); c.apply_translation([x, y, 0]); cuts.append(c)
frame = diff(frame, *cuts)
# ---- 2. retaining tabs (flat) ---------------------------------------------
def tab():
    L = P['tab_r_out'] - P['tab_r_in']
    t = box(P['tab_r_in'], P['tab_r_out'], -P['tab_w'] / 2, P['tab_w'] / 2, 0, P['tab_t'])
    h = cyl(P['tab_hole_d'] / 2, P['tab_t'] + 2, -1, 48); h.apply_translation([P['screw_r'], 0, 0])
    toe = box(P['tab_r_in'],37.4,-3.5,3.5,-3.35,0.2)
    return diff(uni(t,toe),h)
tab0 = tab()
tabs_print = uni(*[tab0.copy().apply_translation([0, i * 16.0, 0]) for i in range(len(P['tab_angles']))])
tabs_print.apply_transform(rotation_matrix(math.pi,[1,0,0]));tabs_print.apply_translation([0,0,P["tab_t"]])
tabs_asm = []
for a in P['tab_angles']:
    t = tab0.copy(); t.apply_transform(translation_matrix([0, 0, T]) @ rotation_matrix(math.radians(a), [0, 0, 1])) \
        if False else None
    t = tab0.copy(); t.apply_transform(rotation_matrix(math.radians(a), [0, 0, 1])); t.apply_translation([0, 0, T]); tabs_asm.append(t)
# ---- 3. fit-test ring (print first!) ---------------------------------------
fit = diff(cyl(pocket_r + 3.5, 3.0, 0), cyl(pocket_r, 5, -1))
# ---- 4. base with tilted saddle -------------------------------------------
ring_z0 = P['wall'] + (P['slot_w'] - (T + P['tab_t'])) / 2        # ring front face in saddle coords
slot_r = P['ring_od'] / 2 + P['slot_clear']
blk = box(-P['saddle_half_w'], P['saddle_half_w'], -54.0, -30.0, 0, 2 * P['wall'] + P['slot_w'])
D_ = 2 * P['wall'] + P['slot_w']
blk = diff(blk, cyl(slot_r, P['slot_w'], P['wall']),                    # slot for ring (drop in from top)
           cyl(P['pcb_d'] / 2 + 1.0, D_ + 2, -1),                         # rear window r34: PCB/connectors free
           cyl(P['ring_od'] / 2 - 5.0, P['wall'] + 2, -1),                # front window r40: glass not covered
           box(-P['bay_half_w'], P['bay_half_w'], -70, 0, -1, D_ + 1))   # central bay: bottom-edge ports stay free
M0 = np.array([[-1, 0, 0, 0], [0, 0, 1, 0], [0, 1, 0, 0], [0, 0, 0, 1.0]])   # (u,v,w)->(-u, w, v): det=+1
Rx = rotation_matrix(-math.radians(P['tilt']), [1, 0, 0])
M = Rx @ M0
blk.apply_transform(M)
dz = (P['plate_h'] - P['embed']) - blk.bounds[0][2]
shift = np.array([0, 0, dz]); blk.apply_translation(shift)
y0, y1 = blk.bounds[0][1] - P['plate_front'], blk.bounds[1][1] + P['plate_rear']
plate = box(-P['plate_w'] / 2, P['plate_w'] / 2, y0, y1, 0, P['plate_h'])
by0, by1 = blk.bounds[0][1], blk.bounds[1][1]
plate = diff(plate, box(-24, 24, y0 - 1, by1, -1, P['plate_h'] + 1))   # cable channel under the bay, open to the front
base = uni(plate, blk)
# ---- 5. assembly (check only) ----------------------------------------------
def place(m):
    m = m.copy(); m.apply_translation([0, 0, ring_z0]); m.apply_transform(M); m.apply_translation(shift); return m
ring_asm = uni(frame, *tabs_asm)
lens_env = cyl(P['lens_d'] / 2, 2.2, P['lip'])
pcb_env = cyl(35.55,7.3,P['lip']+2.2)
module_env = uni(lens_env, pcb_env)
ring_w, module_w = place(ring_asm), place(module_env)
asm = uni(base, ring_w)
# ---- 6. tests ---------------------------------------------------------------
ERR = []
def components(mesh):
    parent = list(range(len(mesh.vertices)))
    def root(i):
        while i != parent[i]:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    for a,b in mesh.edges:
        parent[root(int(a))] = root(int(b))
    return len({root(int(i)) for i in mesh.faces.flat})
def test(k, f):
    try: rep['tests'][k] = f()
    except Exception as e: ERR.append(k + ': ' + repr(e)); rep['tests'][k] = 'ERROR'
rep = {'params': P, 'ring_thickness': T, 'pocket_d': 2 * pocket_r, 'parts': {}, 'tests': {}}
for name, m in [('frame', frame), ('tabs', tabs_print), ('base', base), ('fit_ring', fit), ('assembly_check', asm)]:
    m.export(f'{OUT}/{name}.stl')
    rep['parts'][name] = dict(watertight=bool(m.is_watertight), winding_ok=bool(m.is_winding_consistent),
        volume_mm3=round(float(m.volume), 1), bbox_mm=[round(float(v), 2) for v in m.extents], faces=int(len(m.faces)))
vol = lambda m: float(m.volume) if len(m.faces) else 0.0
test('ring_vs_base_interference_mm3', lambda: round(vol(inter(ring_w, base)), 3))
test('module_vs_base_interference_mm3', lambda: round(vol(inter(module_w, base)), 3))
test('module_vs_ring_interference_mm3', lambda: round(vol(inter(module_env, ring_asm)), 3))
test('module_vs_tabs_interference_mm3', lambda: round(sum(vol(inter(module_env, t)) for t in tabs_asm), 3))
test('tabs_vs_base_interference_mm3', lambda: round(sum(vol(inter(place(t), base)) for t in tabs_asm), 3))
test('ring_lowest_z_above_plate_top_mm', lambda: round(float(ring_w.bounds[0][2] - P['plate_h']), 2))
test('base_connected_components', lambda: components(base))
test('pocket_minus_lens_radial_mm', lambda: round(pocket_r - P['lens_d'] / 2, 3))
test('tab_overlap_on_module_mm(lens r - tab_r_in)', lambda: round(P['lens_d'] / 2 - P['tab_r_in'], 2))
test('simplified_PCB_gap_mm', lambda: round(P['tab_r_in'] - 35.55, 2))
test('viewing_circle_margin_mm(opening r - 53.88/2)', lambda: round(P['view_d'] / 2 - 53.88 / 2, 2))
# tipping: CoM of frame+tabs+base (PLA 1.24 g/cm3) + module assumed 45 g (UNVERIFIED) at its centroid
rho = 1.24e-3
parts = [(ring_w, vol(ring_w) * rho), (base, vol(base) * rho), (module_w, 45.0)]
tot = sum(w for _, w in parts); com = sum(m.center_mass * w for m, w in parts) / tot
test('com_xyz_mm', lambda: [round(float(v), 1) for v in com])
test('plate_y_range', lambda: [round(float(y0), 1), round(float(y1), 1)])
test('com_inside_plate_footprint', lambda: bool(y0 < com[1] < y1 and abs(com[0]) < P['plate_w'] / 2))
test('front_tilt_deg_from_vertical', lambda: P['tilt'])
test('screen_centre_height_mm', lambda: round(float(place(trimesh.creation.icosphere(subdivisions=1, radius=0.01)).centroid[2]), 1))
rep['errors'] = ERR
json.dump(rep, open(f'{OUT}/report.json', 'w'), indent=1)
print(json.dumps(rep, indent=1))