"""Desk Companion — body for 3D printing (Blender 5.x)

Run: Blender > Scripting > Open this file > Run Script.
All sizes are in millimetres. Change the numbers in the PARAMETERS section and run again;
the script clears the scene first.

Axes: X = width (+X is on your right when you look at the face), Y = depth (the face is at -Y),
Z = up. The bottom of the head is at Z = 0.

Printed parts (collection "Parts"):
  Head_Shell   hollow head; open at the front, back of the head curved; pockets for the two
               TTP223 pads and the coin motor on the inside of the curve; LDR hole on top
  Face_Plate   black front: OLED window, camera hole (right), mic hole (left) with a short tube
               on the back that reaches the mic board; glued in from the front
  Neck         tube + flange (flange glued under the body's top wall); wires go through it
  Neck_Ring    pressed on the neck inside the head; its tab and two blocks in the head stop the
               head at about ±45°
  Body_Shell   pear-shaped hollow body; speaker grille and ring at the front, short shoulder
               bosses (hidden inside the arms), small round hip tab underneath for the leg axle,
               open at the back with a lip (print it lying on its front)
  Body_Back    the whole back of the body as a cap that slides over the lip (the battery goes in
               this way); USB-C opening at the bottom and the slide-switch slot
  Leg_L/Leg_R  legs on an M3 bolt with a spring click: a tongue in each leg's inner face pushes a
               small dome into cone holes in the hip tab, so the legs lock standing and sitting
               (90° forward). Print the legs standing on their soles (no supports). Each sole
               has a hole for ballast: 3 M6 nuts or a 18 mm piece of M10 bolt, glued in
  Arm_L/Arm_R  arms with a ball socket; they hang close to the body, swing all the way round,
               lift out to the side a little and twist a little
  Shoulder_L/R ball studs: print standing on their flat base; a 3 mm pin through the base goes
               into the body's shoulder hole (add a drop of glue), then snap the arm on

Electronics (collection "Electronics", coloured, not exported): both perfboards with every part,
socket, solder joint and wire from the perfboard plan, the ESP32-S3-CAM, the camera on its ribbon,
OLED, INMP441 mic, DS3231, the two TTP223 pads, coin motor, LDR, speaker, battery, MT3608 booster
and the USB-C charger. At the end the script lists every place where a module touches the shell or
another module (System Console / terminal). Move a module with the ELECTRONICS parameters.

Hardware: leg axle = one M3 x 45 bolt + M3 nylon lock nut + two flat washers (in the recesses on
the legs' outer faces). Tighten the nut until the legs sit snug on the hip tab with no side play but
still turn by hand (the clamping adds to the lock). Two 3 mm pins ~12 mm for the shoulder studs.
The arm joints print a little tight on purpose so they hold a pose. If the arm ball is too tight, sand it a little; too loose, a drop of
nail varnish on the ball and let it dry.
Seats and holders: low walls round the two TTP pads and the motor, a groove on the left wall of
the head for the DS3231's back edge, a cup for the mic and a holder for the OLED on the back of the
face plate, shelves for the battery and rails for the charger in the body. Glue modules in place.
"""
import math
import os

import bmesh
import bpy
import mathutils
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

# ============================================================== PARAMETERS ==
WALL = 2.0            # shell wall
TOL = 0.15            # clearance per side for parts that fit into an opening

HEAD_W, HEAD_H, HEAD_D = 70.0, 58.0, 62.0
HEAD_ROUND = 9.0      # rounding of the edges around the face
HEAD_PUFF = 14.0      # rounding of all the other head edges (bigger = puffier)
BACK_R = 20.0         # radius of the curve from the top of the head to its back
FACE_RIM = 4.0        # frame around the face opening (small = big face)
FACE_CORNER = 7.0     # corner radius of the face opening / face plate
BEZEL_W, BEZEL_PROUD = 0.0, 1.2   # optional raised frame round the face (0 = none, the face is flush)
LEDGE = 4.0           # ledge behind the face plate (the plate rests on it)

OLED_WIN_W, OLED_WIN_H = 31.0, 17.0   # window for the 1.3" OLED (active area 29.4 x 14.7)
EYE_Z = 29.0          # height of the OLED window / camera / mic centre
CAM_X, CAM_D = 22.5, 8.5              # camera hole: x position and diameter (just right of the OLED)
MIC_X, MIC_D = -22.5, 1.8             # mic hole; a short tube on the back of the plate leads to the mic
MIC_TUBE_D = 4.0      # outside diameter of that tube
LDR_Y, LDR_D = -18.0, 5.4             # LDR hole in the top of the head

TTP_W, TTP_L = 16.0, 12.0             # pocket for a TTP223 board (15 x 11)
POCKET = 0.8          # pockets thin the wall to WALL - POCKET
SEAT_H, SEAT_T = 2.0, 1.0   # low walls around the module seats (height, thickness)
PAD_X = -6.0          # TTP pads and motor sit a little to the left (the ESP stack is on the right)
MOTOR_D = 10.5

NECK_OD, NECK_ID, NECK_GAP = 16.0, 11.0, 1.2   # NECK_GAP: gap between head and body (neck hidden)
FLANGE_D = 24.0
STOP_ANGLE = 55.0     # stop blocks; the head turns about ±45°

BODY_W_TOP, BODY_W, BODY_D, BODY_H = 59.0, 67.0, 36.0, 51.0   # pear: narrow top, wide bottom
BODY_ROUND = 11.0     # rounding of the body's sides and top
BODY_ROUND_BOTTOM = 5.0   # bottom edges (the charger lies on the floor at the back)
BACK_DEPTH = 8.5      # the body splits into front + back cap; depth of the back cap (keep > BODY_ROUND + 2.5)
LIP = 1.5             # lip on the front part that the back cap slides over
SPK_D, SPK_DZ = 30.0, 26.0           # speaker diameter; centre height above the body bottom
GRILLE_R = 13.0       # speaker grille: horizontal slots inside this radius
SLOT_COUNT, SLOT_H, SLOT_PITCH = 5, 2.0, 4.5   # number of slots, slot height, spacing
USB_X, USB_W, USB_H = -10.0, 12.5, 7.0  # USB-C opening, big enough for the plug's rubber end
CHARGER_Z = 1.0      # charger PCB lies this high above the floor (glue/foam pad); port faces back
SW_X, SW_DZ, SW_W, SW_H = 12.0, 16.0, 8.5, 4.2  # slide switch slot in the back cap (DZ above the body bottom)
SHOULDER_DZ = 33.0   # shoulder pin height above the body bottom

HIP_TAB, HIP_H = 4.0, 14.0   # round hip tab between the legs: holds the axle and the lock holes
HIP_TAB_R = 6.5       # its radius around the axle
# leg lock (spring click): a printed tongue in each leg's inner face carries a small dome that presses
# on the hip tab. Standing and sitting (90 deg forward) the dome drops into a shallow cone hole in the
# tab and the leg locks; push the leg harder and the tongue bends, the dome rides out and slides to
# the other hole. Positions are relative to the axle with the leg standing (Y forward-, Z up).
LOCK_Y, LOCK_Z = 0.6, -4.9    # dome centre (straight under the axle; sitting it comes to the front)
LOCK_R = 1.4                  # dome = part of a 2.8 mm ball
LOCK_PROUD = 0.6              # how far the free dome reaches past the tab face (the tongue's travel)
LOCK_HOLE_R = 1.0             # cone holes in the tab (90 deg cone): the dome sits 0.42 deep on the rim
TONGUE_LEN = 13.0             # dome centre to the tongue's root (longer = softer, lasts longer)
TONGUE_W_TIP, TONGUE_W_ROOT = 4.0, 6.0
TONGUE_T = 1.2                # tongue thickness (3 walls with a 0.4 nozzle)
TONGUE_RECESS = 0.6           # tongue face sits this far inside the leg's inner face
TONGUE_GAP = 1.0              # free space behind the tongue (must be more than LOCK_PROUD)
TONGUE_SLOT = 0.6             # cut around the tongue
NUT_D, NUT_DEPTH = 7.6, 4.0      # recess in each leg's outer face for the bolt head / nut + washer
LEG_W, LEG_LEN = 22.5, 27.0
LEG_ROUND, FOOT_H, FOOT_ROUND = 6.0, 8.0, 3.9   # chubby, rounded legs and bean feet
# Sitting = legs swing 90 deg forward. Everything in front of the axle must stay inside the
# leg's round top (HIP_H / 2 - 0.5), or it hits the body bottom while swinging.
THIGH_FRONT, THIGH_BACK = 6.0, 9.0   # leg depth in front of / behind the axle
FOOT_FRONT = 9.5                     # toe sticks out this much in front of the leg (longer = steadier)
FOOT_HEEL = 1.9                      # heel sticks out this much behind the leg
WEIGHT_D, WEIGHT_DEPTH = 10.2, 18.0  # hole up from each sole for ballast: 3 M6 nuts or a piece of M10 bolt
AXLE_D = 3.0          # holes in the moving parts (legs, arms): snug; clean with a 3 mm drill after printing
FIXED_D = 2.85        # holes where the rod must not turn (hip tab, shoulder bosses): press fit
ARM_W, ARM_D, ARM_L = 13.0, 16.0, 27.0
ARM_TILT = 4.8       # arms lean out a little (must be more than the body's side slope)
# shoulder ball joints: a printed ball stud (pinned and glued to the body) snaps into a socket in
# the arm. Arms swing all the way round, lift out to the side ~30° and twist a little.
BALL_D, BALL_NECK_D = 7.5, 4.4
BALL_OFFSET = 8.0     # ball centre this far out from the body side (deep inside the arm)
ARM_GAP = 0.4         # arm inner face to body side
SNAP = 0.2            # the socket's mouth is this much smaller than the ball (snap fit)

SHELL_COLOUR = (0.055, 0.057, 0.062, 1.0)   # charcoal grey (about #424346), only for looking in Blender
EXPORT_DIR = ""       # e.g. r"C:\robot\stl" — writes one STL per printed part when set

# ------------------------------------------------------------ ELECTRONICS --
# Only for looking and checking; nothing here is printed.
SHOW_ELECTRONICS = True
# Perfboard stack in the head: boards upright and lying on their long side, parts side (and the
# ESP) facing the face, lower board at the back. The camera stays folded on the ESP; the stack is
# placed so the camera sits right behind its hole and the OLED lies just in front of the ESP.
OLED_PCB_W, OLED_PCB_H = 35.4, 33.5   # 1.3" OLED module board
OLED_T = 3.1              # glass 1.5 + board 1.6
MIC_PCB_D = 14.0          # INMP441 board (round)
DS3231_D, DS3231_H, DS3231_T = 22.0, 38.0, 9.5   # ZS-042 board with its coin cell: depth, height, thickness
DS3231_Y, DS3231_Z = -5.0, 9.0                    # its front edge and bottom edge; it stands on the left wall

# ======================================================== derived values ====
BODY_TOP = -NECK_GAP
BODY_BOT = BODY_TOP - BODY_H
SPK_Z = BODY_BOT + SPK_DZ
SW_Z = BODY_BOT + SW_DZ
SHOULDER_Z = BODY_BOT + SHOULDER_DZ
BODY_SLOPE = (BODY_W - BODY_W_TOP) / 2 / BODY_H     # outward per mm downwards


def mic_front_y():
    """front face of the mic board: 1 mm behind the OLED module"""
    return -HEAD_D / 2 + WALL + 1.5 + OLED_T + 1.0


def body_half_w(z):
    return BODY_W_TOP / 2 + BODY_SLOPE * (BODY_TOP - z)


HIP_TOP, HIP_BOT = BODY_BOT, BODY_BOT - HIP_H
AXLE_Z = (HIP_TOP + HIP_BOT) / 2
LEG_X = HIP_TAB / 2 + 0.1 + LEG_W / 2
BACK_YC, BACK_ZC = HEAD_D / 2 - BACK_R, HEAD_H - BACK_R   # centre of the back curve


# =============================================================== helpers ====
def clear_scene():
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    for coll in list(bpy.data.collections):
        bpy.data.collections.remove(coll)
    for me in list(bpy.data.meshes):
        bpy.data.meshes.remove(me)
    for mat in list(bpy.data.materials):
        bpy.data.materials.remove(mat)


def setup_units():
    us = bpy.context.scene.unit_settings
    us.system = 'METRIC'
    us.scale_length = 0.001
    us.length_unit = 'MILLIMETERS'
    for area in getattr(bpy.context.screen, "areas", []):
        if area.type == 'VIEW_3D':
            for space in area.spaces:
                if space.type == 'VIEW_3D':
                    space.clip_end = 10000
                    space.overlay.grid_scale = 0.001


def collection(name):
    c = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(c)
    return c


def material(name, rgba, roughness=0.5):
    m = bpy.data.materials.new(name)
    m.diffuse_color = rgba
    m.roughness = roughness
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = roughness
    return m


def to_object(name, bm, coll):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


def apply_mods(ob):
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), depsgraph=dg)
    old = ob.data
    ob.modifiers.clear()
    ob.data = me
    me.name = ob.name
    bpy.data.meshes.remove(old)


def bevel(ob, width, segments=5, angle=30.0):
    if width <= 0:
        return ob
    m = ob.modifiers.new("bevel", 'BEVEL')
    m.width = width
    m.segments = segments
    m.limit_method = 'ANGLE'
    m.angle_limit = math.radians(angle)
    m.use_clamp_overlap = True
    apply_mods(ob)
    return ob


def bevel_edges(ob, width_of, segments=6, angle=30.0):
    """bevel with a different width per edge: width_of(midpoint, edge_vector) -> mm (0 = sharp).
    Only edges sharper than `angle` are rounded."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    widths = []
    for e in bm.edges:
        a, b = e.verts[0].co, e.verts[1].co
        sharp = len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle)
        widths.append(width_of((a + b) / 2, b - a) if sharp else 0.0)
    bm.free()
    top = max(widths) if widths else 0.0
    if top <= 0:
        return ob
    att = ob.data.attributes.get("bevel_weight_edge") or ob.data.attributes.new("bevel_weight_edge", 'FLOAT', 'EDGE')
    att.data.foreach_set("value", [w / top for w in widths])
    m = ob.modifiers.new("bevel", 'BEVEL')
    m.width = top
    m.segments = segments
    m.limit_method = 'WEIGHT'
    m.use_clamp_overlap = True
    apply_mods(ob)
    return ob


def solidify(ob, thickness):
    m = ob.modifiers.new("shell", 'SOLIDIFY')
    m.thickness = thickness
    m.offset = -1.0
    m.use_even_offset = True
    m.use_quality_normals = True
    apply_mods(ob)
    return ob


def boolean(target, tool, op='DIFFERENCE'):
    m = target.modifiers.new("bool", 'BOOLEAN')
    m.operation = op
    m.object = tool
    m.solver = 'EXACT'
    apply_mods(target)
    bpy.data.objects.remove(tool, do_unlink=True)
    return target


def cut(target, *tools):
    for t in tools:
        boolean(target, t, 'DIFFERENCE')
    return target


def add(target, *tools):
    for t in tools:
        boolean(target, t, 'UNION')
    return target


def bm_box(bm, x0, x1, y0, y1, z0, z1, matrix=None):
    geom = bmesh.ops.create_cube(bm, size=1.0)
    for v in geom["verts"]:
        v.co = Vector(((v.co.x + 0.5) * (x1 - x0) + x0,
                       (v.co.y + 0.5) * (y1 - y0) + y0,
                       (v.co.z + 0.5) * (z1 - z0) + z0))
        if matrix is not None:
            v.co = matrix @ v.co


def bm_cyl(bm, r, length, center, axis='Z', segments=48, matrix=None):
    """cylinder along an axis ('X', 'Y', 'Z'), centred on center"""
    geom = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segments,
                                 radius1=r, radius2=r, depth=length)
    rot = {'X': Matrix.Rotation(math.radians(90), 4, 'Y'),
           'Y': Matrix.Rotation(math.radians(90), 4, 'X'),
           'Z': Matrix.Identity(4)}[axis]
    m = Matrix.Translation(Vector(center)) @ rot
    if matrix is not None:
        m = matrix @ m
    for v in geom["verts"]:
        v.co = m @ v.co


def box(name, coll, x0, x1, y0, y1, z0, z1, round_=0.0, segments=4, matrix=None):
    bm = bmesh.new()
    bm_box(bm, x0, x1, y0, y1, z0, z1, matrix)
    return bevel(to_object(name, bm, coll), round_, segments)


def cyl(name, coll, r, length, center, axis='Z', segments=48, matrix=None):
    bm = bmesh.new()
    bm_cyl(bm, r, length, center, axis, segments, matrix)
    return to_object(name, bm, coll)


def rounded_rect(name, coll, x0, x1, y0, y1, z0, z1, r, n=8):
    """prism along Y whose X-Z outline is a rectangle with rounded corners"""
    r = max(0.01, min(r, (x1 - x0) / 2 - 0.01, (z1 - z0) / 2 - 0.01))
    pts = []
    for cx, cz, a0 in ((x1 - r, z1 - r, 0), (x0 + r, z1 - r, 90), (x0 + r, z0 + r, 180), (x1 - r, z0 + r, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90.0 * i / n)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((x, y0, z)) for x, z in pts])
    ext = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=(0, y1 - y0, 0),
                        verts=[g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)])
    return to_object(name, bm, coll)


def stepped_hole(name, coll, x_start, direction, steps, center_yz, segments=32):
    """one solid made of coaxial cylinders along X (a counterbored hole as a single cutter).
    steps: [(length, radius), ...] starting at x_start and going in direction (+1 / -1)"""
    bm = bmesh.new()
    rings = []
    a = 0.0
    for length, r in steps:
        for pos in (a, a + length):
            x = x_start + direction * pos
            rings.append([bm.verts.new((x, center_yz[0] + r * math.cos(2 * math.pi * i / segments),
                                        center_yz[1] + r * math.sin(2 * math.pi * i / segments)))
                          for i in range(segments)])
        a += length
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(segments):
            j = (i + 1) % segments
            bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
    bm.faces.new(rings[0])
    bm.faces.new(list(reversed(rings[-1])))
    return to_object(name, bm, coll)


def ring(name, coll, r_out, r_in, length, center, axis='Z'):
    ob = cyl(name, coll, r_out, length, center, axis)
    return cut(ob, cyl(name + "_hole", coll, r_in, length + 2, center, axis))


def on_curve(theta_deg, radius):
    """point and orientation on the back curve of the head; theta 0 = top, 90 = back"""
    t = math.radians(theta_deg)
    y = BACK_YC + radius * math.sin(t)
    z = BACK_ZC + radius * math.cos(t)
    return y, z, Matrix.Rotation(-t, 4, 'X')


# ================================================================= parts ====
def head_solid(name, parts):
    """outer shape of the head: side profile with the curved top-back corner, rounded edges"""
    pts = [(-HEAD_D / 2, 0.0), (HEAD_D / 2, 0.0)]
    n = 24
    for i in range(n + 1):
        a = math.radians(90.0 * i / n)
        pts.append((BACK_YC + BACK_R * math.cos(a), BACK_ZC + BACK_R * math.sin(a)))
    pts.append((-HEAD_D / 2, HEAD_H))
    bm = bmesh.new()
    verts = [bm.verts.new((-HEAD_W / 2, y, z)) for y, z in pts]
    face = bm.faces.new(verts)
    ext = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=(HEAD_W, 0, 0),
                        verts=[g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)])
    ob = to_object(name, bm, parts)
    # the face keeps HEAD_ROUND; the sides, top and back get the softer HEAD_PUFF
    return bevel_edges(ob, lambda mid, d: HEAD_ROUND if mid.y < -HEAD_D / 2 + 0.01 else HEAD_PUFF, 8)


def head(parts):
    shell = solidify(head_solid("Head_Shell", parts), WALL)

    y_front = -HEAD_D / 2
    ox, oz0, oz1 = HEAD_W / 2 - FACE_RIM, FACE_RIM, HEAD_H - FACE_RIM
    # ledge behind the face plate (clipped to the inside of the head)
    frame = rounded_rect("ledge", parts, -ox - 3, ox + 3, y_front + WALL - 0.01, y_front + WALL + 1.5,
                         oz0 - 3, oz1 + 3, FACE_CORNER + 3)
    cut(frame, rounded_rect("ledge_in", parts, -ox + LEDGE, ox - LEDGE, y_front, y_front + 5,
                            oz0 + LEDGE, oz1 - LEDGE, max(FACE_CORNER - LEDGE, 1.0)))
    clip = head_solid("clip", parts)          # 0.5 mm smaller than the head: ends inside the wall
    clip.data.transform(Matrix.Translation((0, 0, HEAD_H / 2)) @
                        Matrix.Diagonal(((HEAD_W - 1) / HEAD_W, (HEAD_D - 1) / HEAD_D, (HEAD_H - 1) / HEAD_H, 1)) @
                        Matrix.Translation((0, 0, -HEAD_H / 2)))
    boolean(frame, clip, 'INTERSECT')
    add(shell, frame)
    # raised bezel round the face (the face glass sits a little deeper, like a screen in a frame)
    if BEZEL_W > 0:
        bz = rounded_rect("bezel", parts, -ox - BEZEL_W, ox + BEZEL_W, y_front - BEZEL_PROUD, y_front + 6.0,
                          oz0 - BEZEL_W, oz1 + BEZEL_W, FACE_CORNER + BEZEL_W)
        bevel_edges(bz, lambda mid, d: 0.9 if mid.y < y_front - BEZEL_PROUD + 0.01 else 0.0, 4)
        cut(bz, rounded_rect("bezel_in", parts, -ox - 0.01, ox + 0.01, y_front - BEZEL_PROUD - 2, y_front + 8.0,
                             oz0 - 0.01, oz1 + 0.01, FACE_CORNER))
        add(shell, bz)
    # face opening
    cut(shell, rounded_rect("face_open", parts, -ox, ox, y_front - BEZEL_PROUD - 1, y_front + WALL + 0.01, oz0, oz1,
                            FACE_CORNER))
    # LDR hole
    cut(shell, cyl("ldr_hole", parts, LDR_D / 2, WALL * 4, (0, LDR_Y, HEAD_H - WALL / 2)))
    # neck hole and the rotation stops on the floor
    cut(shell, cyl("neck_hole", parts, NECK_OD / 2 + 0.3, WALL * 4, (0, 0, WALL / 2)))
    for s in (-1, 1):
        a = math.radians(STOP_ANGLE) * s
        rc = FLANGE_D / 2 + 2.0
        m = Matrix.Translation((rc * math.sin(a), rc * math.cos(a), 0)) @ Matrix.Rotation(-a, 4, 'Z')
        add(shell, box("stop", parts, -1.5, 1.5, -1.5, 1.5, WALL - 0.01, WALL + 5, matrix=m))
    zt = HEAD_H - WALL
    yb = HEAD_D / 2 - WALL
    r_in = BACK_R - WALL
    # seats: low walls round the two pads and the motor, so they drop into place (glue them in).
    # Each seat is added as a solid block, then one cut makes both the seat and the pocket.
    w, l, t = TTP_W / 2, TTP_L / 2, SEAT_T
    yc, zc = BACK_YC - 9, BACK_ZC - 9
    y, z, rot = on_curve(45, r_in - (SEAT_H - 0.5) / 2)
    m_cup = Matrix.Translation((PAD_X, y, z)) @ rot
    add(shell,
        box("seat_top", parts, PAD_X - w - t, PAD_X + w + t, yc - l - t, yc + l + t, zt - SEAT_H, zt + 0.5),
        box("seat_back", parts, PAD_X - w - t, PAD_X + w + t, yb - SEAT_H, yb + 0.5, zc - l - t, zc + l + t),
        cyl("seat_motor", parts, MOTOR_D / 2 + t, SEAT_H + 0.5, (0, 0, 0), 'Z', matrix=m_cup))
    cut(shell,
        box("pad_top", parts, PAD_X - w, PAD_X + w, yc - l, yc + l, zt - SEAT_H - 1, zt + POCKET),
        box("pad_back", parts, PAD_X - w, PAD_X + w, yb - SEAT_H - 1, yb + POCKET, zc - l, zc + l))
    y, z, rot = on_curve(45, r_in + (POCKET - SEAT_H - 1) / 2)
    cut(shell, cyl("motor_pocket", parts, MOTOR_D / 2, SEAT_H + 1 + POCKET, (0, 0, 0), 'Z',
                   matrix=Matrix.Translation((PAD_X, y, z)) @ rot))

    # DS3231: a groove on the left wall holds the board's back edge (slide it in from the front)
    xw = -HEAD_W / 2 + WALL + 0.3
    px0 = xw + DS3231_T - 3.6
    yb_ds = DS3231_Y + DS3231_D
    rail = box("ds_rail", parts, -HEAD_W / 2 + 1.37, px0 + 1.6 + 1.2, yb_ds - 0.9, yb_ds + 1.43,
               DS3231_Z + 4, DS3231_Z + DS3231_H - 4)
    cut(rail, box("ds_groove", parts, px0 - 0.2, px0 + 1.8, yb_ds - 2, yb_ds + 0.3,
                  DS3231_Z, DS3231_Z + DS3231_H))
    add(shell, rail)
    return shell


def face_plate(parts):
    ox, oz0, oz1 = HEAD_W / 2 - FACE_RIM - TOL, FACE_RIM + TOL, HEAD_H - FACE_RIM - TOL
    y0 = -HEAD_D / 2
    plate = rounded_rect("Face_Plate", parts, -ox, ox, y0, y0 + WALL, oz0, oz1, FACE_CORNER - TOL)
    # tube from the mic hole back to the mic board (the mic sits behind the OLED's plane)
    mic_y = mic_front_y()
    add(plate, cyl("mic_tube", parts, MIC_TUBE_D / 2, mic_y - 0.3 - (y0 + WALL - 0.5),
                   (MIC_X, (mic_y - 0.3 + y0 + WALL - 0.5) / 2, EYE_Z), 'Y', 32))
    # cup on the end of the tube: the mic board sits in it
    cup = cyl("mic_cup", parts, MIC_PCB_D / 2 + 1.0, mic_y + 1.0 - (mic_y - 0.9), (MIC_X, (mic_y + 1.0 + mic_y - 0.9) / 2, EYE_Z), 'Y', 48)
    cut(cup, cyl("mic_cup_in", parts, MIC_PCB_D / 2 + 0.2, 4.0, (MIC_X, mic_y + 2.0 - 0.3 + 0.0, EYE_Z), 'Y', 48))
    add(plate, cup)
    # OLED holder: pads that the OLED board rests on and short walls above and below it
    yb = y0 + WALL - 0.01
    y_pcb = -HEAD_D / 2 + WALL + 1.5 + 1.5          # front of the OLED board (behind its glass)
    hh = OLED_PCB_H / 2
    for sz in (-1, 1):
        zin, zout = EYE_Z + sz * (hh + 0.2), EYE_Z + sz * (hh + 1.2)
        add(plate, box("oled_wall", parts, -10, 10, yb, y_pcb + 1.0, min(zin, zout), max(zin, zout)))
        for sx in (-1, 1):
            add(plate, box("oled_pad", parts, sx * 8, sx * 13, yb, y_pcb - 0.05, EYE_Z + sz * 12.6, EYE_Z + sz * (hh - 0.3)))
    cut(plate,
        box("oled_win", parts, -OLED_WIN_W / 2, OLED_WIN_W / 2, y0 - 1, y0 + WALL + 1,
            EYE_Z - OLED_WIN_H / 2, EYE_Z + OLED_WIN_H / 2, 1.5, 3),
        cyl("cam_hole", parts, CAM_D / 2, WALL * 3, (CAM_X, y0 + WALL / 2, EYE_Z), 'Y'),
        cyl("mic_hole", parts, MIC_D / 2, 40.0, (MIC_X, y0, EYE_Z), 'Y', 24))
    return plate


def neck(parts):
    z_bot = BODY_TOP - WALL - 2.0       # flange under the body's top wall
    z_top = WALL + 2.0                  # top of the tube = top of the ring inside the head
    tube = ring("Neck", parts, NECK_OD / 2, NECK_ID / 2, z_top - z_bot, (0, 0, (z_top + z_bot) / 2))
    flange = ring("flange", parts, FLANGE_D / 2, NECK_ID / 2, 2.0, (0, 0, z_bot + 1.0))
    add(tube, flange)
    # tab ring: pressed on the tube inside the head; its tab hits the stop blocks
    r = ring("Neck_Ring", parts, FLANGE_D / 2, NECK_OD / 2 + 0.05, 2.0, (0, 0, WALL + 1.0))
    add(r, box("tab", parts, -2, 2, FLANGE_D / 2 - 1, FLANGE_D / 2 + 3.5, WALL, WALL + 2.0))
    return tube, r


def body_solid(name, parts, inset=0.0):
    """pear-shaped body block (narrow top, wide bottom), shrunk by inset on every side"""
    bm = bmesh.new()
    bm_box(bm, -1, 1, -BODY_D / 2 + inset, BODY_D / 2 - inset, BODY_BOT + inset, BODY_TOP - inset)
    for v in bm.verts:
        v.co.x *= body_half_w(v.co.z) - inset
    ob = to_object(name, bm, parts)
    bottom = BODY_BOT + inset + 0.01
    return bevel_edges(ob, lambda mid, d: max((BODY_ROUND_BOTTOM if mid.z < bottom else BODY_ROUND) - inset, 0.5), 8)


def body_shell(name, parts):
    shell = body_solid(name, parts)
    return cut(shell, body_solid(name + "_in", parts, WALL))


def body(parts):
    zc = (BODY_TOP + BODY_BOT) / 2
    yb = BODY_D / 2
    ys = yb - BACK_DEPTH                       # split plane between front part and back cap
    big = BODY_W + 20
    front = body_shell("Body_Shell", parts)
    cut(front, box("split_f", parts, -big, big, ys, yb + 5, BODY_BOT - 5, BODY_TOP + 5))
    back = body_shell("Body_Back", parts)
    cut(back, box("split_b", parts, -big, big, -yb - 5, ys, BODY_BOT - 5, BODY_TOP + 5))

    # lip on the front part; the back cap slides over it (not at the bottom: charger and USB there)
    lip_in = WALL + TOL + LIP
    lip = body_solid("lip", parts, WALL - 0.6)              # reaches into the front walls
    boolean(lip, box("lip_s", parts, -big, big, ys - 2.13, ys + 2.0, BODY_BOT - 5, BODY_TOP + 5), 'INTERSECT')
    # behind the split the lip is TOL smaller than the inside of the back cap
    trim = box("lip_trim", parts, -big, big, ys, ys + 5, BODY_BOT - 5, BODY_TOP + 5)
    cut(trim, body_solid("lip_trim_in", parts, WALL + TOL))
    cut(lip, trim, body_solid("lip_hole", parts, lip_in),
        box("lip_bottom", parts, -big, big, -yb, yb, BODY_BOT - 5, BODY_BOT + WALL + 8))
    lip_a = lip
    add(front, lip_a)

    # USB-C hole at the bottom of the back: charger PCB on the floor, port facing back
    usb_z = BODY_BOT + WALL + CHARGER_Z + 1.6 + 1.6     # PCB + half the receptacle
    for part in (back,):                    # the opening lies wholly in the back cap
        cut(part, box("usb", parts, USB_X - USB_W / 2, USB_X + USB_W / 2, yb - WALL - 3, yb + 1,
                      usb_z - USB_H / 2, usb_z + USB_H / 2, 2.5, 4))
    # slide switch in the back cap
    cut(back, box("switch", parts, SW_X - SW_W / 2, SW_X + SW_W / 2, yb - 8, yb + 1,
                  SW_Z - SW_H / 2, SW_Z + SW_H / 2))

    # speaker: grille holes in the front wall, ring behind it
    yf = -BODY_D / 2
    slots = []
    for j in range(SLOT_COUNT):
        dz = (j - (SLOT_COUNT - 1) / 2) * SLOT_PITCH
        half = math.sqrt(max(GRILLE_R ** 2 - dz ** 2, 0.0))
        slots.append(rounded_rect("slot", parts, -half, half, yf - 1, yf + WALL * 2,
                                  SPK_Z + dz - SLOT_H / 2, SPK_Z + dz + SLOT_H / 2, SLOT_H / 2 - 0.01))
    cut(front, *slots)
    add(front, ring("spk_ring", parts, SPK_D / 2 + 1.8, SPK_D / 2 + 0.3, 2.0, (0, yf + WALL + 1.0 - 0.01, SPK_Z), 'Y'))
    # neck hole in the top
    cut(front, cyl("neck_hole_b", parts, NECK_OD / 2 + 0.3, WALL * 4, (0, 0, BODY_TOP - WALL / 2)))
    # shoulders: a pad inside the wall and a pin hole for each ball stud
    xw = body_half_w(SHOULDER_Z)
    for s in (-1, 1):
        add(front, cyl("shoulder_pad", parts, 3.5, 2.5, (s * (xw - WALL - 1.0), 0, SHOULDER_Z), 'X'))
        cut(front, cyl("shoulder_hole", parts, FIXED_D / 2, 9.0, (s * xw, 0, SHOULDER_Z), 'X', 24))

    # battery shelves on both side walls
    yfi = -BODY_D / 2 + WALL
    zb = BODY_BOT + WALL + CHARGER_Z + 5.5
    for s in (-1, 1):
        x_out = body_half_w(zb) - 1.0
        add(front, box("bat_shelf", parts, s * 21.0, s * x_out, yfi + 7.0, yfi + 18.0, zb - 2.2, zb - 0.2))
    # charger: two rails on the floor that line it up with the USB-C opening, and two pads under it
    zf = BODY_BOT + WALL
    cy0, cy1 = BODY_D / 2 - WALL - 26.7, ys - 0.3
    for s in (-1, 1):
        x_in = USB_X + s * (8.5 + 0.25)
        add(front, box("chg_rail", parts, x_in, x_in + s * 1.2, cy0, cy1, zf - 0.5, zf + CHARGER_Z + 1.6 + 0.8))
    for yy in (cy0 + 2.0, cy1 - 4.0):
        add(front, box("chg_pad", parts, USB_X - 8.0, USB_X + 8.0, yy, yy + 2.0, zf - 0.5, zf + CHARGER_Z - 0.05))
    return front, back, zc


def prism_x(name, parts, outline, x0, x1):
    """prism along X between x0 and x1; outline = [(y, z), ...] (convex or simple polygon)"""
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((x0, y, z)) for y, z in outline])
    ext = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=(x1 - x0, 0, 0), verts=[g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)])
    return to_object(name, bm, parts)


def lock_points():
    """dome centre (y, z) in the world for standing and for sitting (leg turned 90 deg forward)"""
    stand = (LOCK_Y, AXLE_Z + LOCK_Z)
    sit = (LOCK_Z, AXLE_Z - LOCK_Y)        # rotation by -90 deg about X: (y, z) -> (z, -y)
    return stand, sit


def tongue(grow=0.0, below=0.0):
    """tongue outline (y, z) in the leg's inner face, leg standing: narrow tip at the top with the
    dome, wide root below. grow widens it on the sides and the top (the cut around it); below runs
    the root further down into the solid leg"""
    zc = AXLE_Z + LOCK_Z
    z0, z1 = zc - TONGUE_LEN, zc + LOCK_R + 0.3            # root, tip

    def half_w(z):
        return (TONGUE_W_ROOT + (TONGUE_W_TIP - TONGUE_W_ROOT) * (z - z0) / (z1 - z0)) / 2 + grow
    zb, zt = z0 - below, z1 + grow
    return [(LOCK_Y - half_w(zb), zb), (LOCK_Y + half_w(zb), zb), (LOCK_Y + half_w(zt), zt), (LOCK_Y - half_w(zt), zt)]


def sphere(name, parts, r, center):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=32, v_segments=16, radius=r)
    bmesh.ops.translate(bm, vec=center, verts=bm.verts)
    return to_object(name, bm, parts)


def hip_and_legs(parts):
    # hip: one small tab glued under the body, between the legs; round at the bottom
    rh = HIP_TAB_R
    pts = [(rh * math.cos(math.pi * (1 + i / 24)), AXLE_Z + rh * math.sin(math.pi * (1 + i / 24))) for i in range(25)]
    pts += [(rh, HIP_TOP - 0.01), (-rh, HIP_TOP - 0.01)]
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((-HIP_TAB / 2, y, z)) for y, z in pts])
    ext = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=(HIP_TAB, 0, 0), verts=[g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)])
    hip = bevel_edges(to_object("Hip", bm, parts),
                      lambda mid, d: 0.5 if mid.z < HIP_TOP - 0.5 else 0.0, 4)
    cut(hip, cyl("axle_hip", parts, 3.2 / 2, HIP_TAB + 4, (0, 0, AXLE_Z), 'X', 24))
    # lock holes: 90 deg cones on both faces, one for standing and one for sitting
    for y, z in lock_points():
        for s in (-1, 1):
            bm = bmesh.new()
            geom = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=32,
                                         radius1=LOCK_HOLE_R + 0.3, radius2=0.0, depth=LOCK_HOLE_R + 0.3)
            # cone along X: wide end 0.3 outside the face, tip LOCK_HOLE_R deep inside the tab
            m = (Matrix.Translation((s * (HIP_TAB / 2 + 0.3 - (LOCK_HOLE_R + 0.3) / 2), y, z)) @
                 Matrix.Rotation(math.radians(-90 * s), 4, 'Y'))
            for v in geom["verts"]:
                v.co = m @ v.co
            cut(hip, to_object("lock_hole", bm, parts))
    legs = []
    for s, name in ((-1, "Leg_L"), (1, "Leg_R")):
        x0, x1 = s * LEG_X - LEG_W / 2, s * LEG_X + LEG_W / 2
        r = HIP_TOP - AXLE_Z - 0.5          # rounded top: turns under the body without touching it
        z_bot = AXLE_Z - LEG_LEN
        # one smooth piece from the round top down to the ankle (no step at the knee):
        # side profile = convex hull of the top circle and the shin rectangle
        pts = [(r * math.cos(2 * math.pi * i / 48), AXLE_Z + r * math.sin(2 * math.pi * i / 48)) for i in range(48)]
        # the back of the leg goes straight up to just under the round top (it swings down, away from
        # the body, when sitting); only the front has to stay inside the round top
        back_top = AXLE_Z + r - 1.5
        pts += [(-THIGH_FRONT, z_bot + 2.3), (THIGH_BACK, z_bot + 2.3), (-THIGH_FRONT, AXLE_Z), (THIGH_BACK, back_top)]
        hull = [pts[i] for i in mathutils.geometry.convex_hull_2d(pts)]
        bm = bmesh.new()
        face = bm.faces.new([bm.verts.new((x0, y, z)) for y, z in hull])
        ext = bmesh.ops.extrude_face_region(bm, geom=[face])
        bmesh.ops.translate(bm, vec=(LEG_W, 0, 0),
                            verts=[g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)])
        leg = bevel_edges(to_object(name, bm, parts), lambda mid, d: LEG_ROUND, 6)
        add(leg,
            box("foot", parts, x0 - 0.4, x1 + 0.4, -THIGH_FRONT - FOOT_FRONT, THIGH_BACK + FOOT_HEEL,
                z_bot, z_bot + FOOT_H, FOOT_ROUND, 6))
        # spring lock: cut a pocket round the tongue (and space behind it), then put the tongue back
        xi = HIP_TAB / 2 + 0.1                       # leg inner face
        x_face = xi + TONGUE_RECESS
        x_back = x_face + TONGUE_T
        cut(leg, prism_x("tongue_pocket", parts, tongue(TONGUE_SLOT),
                         s * (xi - 1.5), s * (x_back + TONGUE_GAP)))
        add(leg, prism_x("tongue", parts, tongue(0.0, 1.5), s * x_face, s * x_back))
        # ramp in front of the tongue's root, so the face that stretches most has no sharp corner
        z0 = AXLE_Z + LOCK_Z - TONGUE_LEN
        bm = bmesh.new()
        tri = [bm.verts.new((s * x, LOCK_Y - TONGUE_W_ROOT / 2 + 0.05, z)) for x, z in
               ((xi + 0.05, z0 - 0.05), (x_face + 0.05, z0 - 0.05), (x_face + 0.05, z0 + 0.9))]
        face = bm.faces.new(tri)
        ext = bmesh.ops.extrude_face_region(bm, geom=[face])
        bmesh.ops.translate(bm, vec=(0, TONGUE_W_ROOT - 0.1, 0),
                            verts=[g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)])
        add(leg, to_object("tongue_root", bm, parts))
        apex = HIP_TAB / 2 - LOCK_PROUD
        add(leg, sphere("lock_dome", parts, LOCK_R, (s * (apex + LOCK_R), LOCK_Y, AXLE_Z + LOCK_Z)))
        cut(leg, cyl("nut_recess", parts, NUT_D / 2, 2 * NUT_DEPTH, (s * (LEG_X + LEG_W / 2), 0, AXLE_Z), 'X', 32))
        cut(leg,
            cyl("axle_leg", parts, 3.2 / 2, LEG_W + 2, (s * LEG_X, 0, AXLE_Z), 'X', 24),
            cyl("weight_hole", parts, WEIGHT_D / 2, 2 * WEIGHT_DEPTH,
                (s * LEG_X, (THIGH_BACK - THIGH_FRONT) / 2, z_bot), 'Z', 32))
        legs.append(leg)
    return hip, legs


def socket(parts, s, xb):
    r = BALL_D / 2
    rc = r + 0.05                                # snug: the joint holds a pose
    r_mouth = r - SNAP
    d = math.sqrt(rc * rc - r_mouth * r_mouth)   # mouth plane, from the ball centre towards the body
    xc = xb + BALL_OFFSET
    sphere = bmesh.new()
    bmesh.ops.create_uvsphere(sphere, u_segments=48, v_segments=24, radius=rc,
                              matrix=Matrix.Translation((s * xc, 0, SHOULDER_Z)))
    cone_len = BALL_OFFSET - d + 1.0             # from the mouth to 1 mm inside the gap
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=48, radius1=r_mouth + 0.4 * cone_len, radius2=r_mouth,
                          depth=cone_len,
                          matrix=Matrix.Translation((s * (xc - d - cone_len / 2 + 0.01), 0, SHOULDER_Z)) @
                          Matrix.Rotation(math.radians(90 * s), 4, 'Y'))
    return [to_object("socket", sphere, parts), to_object("socket_cone", bm, parts)]


def ball_studs(parts):
    """printed ball studs: base on the body side, neck, ball; a 3 mm pin goes through into the body"""
    out = []
    xb = body_half_w(SHOULDER_Z)
    for s, name in ((-1, "Shoulder_L"), (1, "Shoulder_R")):
        stud = cyl(name, parts, BALL_NECK_D / 2, BALL_OFFSET - 0.2, (s * (xb + 0.2 + (BALL_OFFSET - 0.2) / 2), 0, SHOULDER_Z), 'X')
        bm = bmesh.new()
        bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=24, radius=BALL_D / 2,
                                  matrix=Matrix.Translation((s * (xb + BALL_OFFSET), 0, SHOULDER_Z)))
        add(stud, to_object("ball", bm, parts))
        cut(stud, cyl("stud_pin", parts, FIXED_D / 2, BALL_OFFSET * 2 + 2, (s * xb, 0, SHOULDER_Z), 'X', 24))
        out.append(stud)
    return out


def arms(parts):
    """mitten arms that hang close to the body and lean out a little"""
    out = []
    xb = body_half_w(SHOULDER_Z)                 # body side at the shoulder
    xw = xb + ARM_GAP                            # arm inner face
    t = math.radians(ARM_TILT)
    for s, name in ((-1, "Arm_L"), (1, "Arm_R")):
        xin = s * (xw + 6.0 * math.sin(t))      # so the top of the leaning arm clears the body too
        piv = Vector((xin, 0, SHOULDER_Z))
        m = Matrix.Translation(piv) @ Matrix.Rotation(-s * t, 4, 'Y') @ Matrix.Translation(-piv)
        x0, x1 = sorted((xin, xin + s * ARM_W))
        bm = bmesh.new()
        bm_box(bm, x0, x1, -ARM_D / 2, ARM_D / 2, SHOULDER_Z - ARM_L + 6, SHOULDER_Z + 6, m)
        arm = bevel(to_object(name, bm, parts), min(ARM_W, ARM_D) / 2 - 0.3, 6)
        # ball socket: a snug sphere with a slightly smaller mouth, then a cone out to the inner face
        # so the arm can lift and twist around the ball's neck
        # hand: a little ball at the bottom
        hand_c = m @ Vector((xin + s * ARM_W / 2, 0, SHOULDER_Z - ARM_L + 6 + ARM_D / 2))
        bmh = bmesh.new()
        sc = Matrix.Diagonal((ARM_W / 2 + 0.5, ARM_D / 2 + 1.0, ARM_D / 2 + 1.0, 1.0))
        bmesh.ops.create_uvsphere(bmh, u_segments=32, v_segments=16, radius=1.0,
                                  matrix=Matrix.Translation(hand_c) @ sc)
        add(arm, to_object("hand", bmh, parts))
        cut(arm, *socket(parts, s, xb))
        out.append(arm)
    return out


# ---- perfboard data (exported from the perfboard planner: board.json) ----
# bodies: (lvl, side, shape, x0, y0, x1, y1, z0, z1, colour, label)  x/y in holes, z in mm
PCB_BODIES = [
    (0, 'A', 'box', 1.5, 7.5, 2.5, 15.5, 0, 8.5, '#222', 'socket 1x8'),
    (0, 'A', 'box', 8.5, 7.5, 9.5, 15.5, 0, 8.5, '#222', 'socket 1x8'),
    (0, 'A', 'box', 0.5, -0.5, 10.5, 0.5, 0, 8.5, '#222', 'socket 1x10'),
    (0, 'A', 'box', 0.5, -0.5, 10.5, 0.5, 8.5, 11.0, '#333', 'module pins'),
    (0, 'A', 'box', -0.07, -0.51, 11.07, 6.57, 11.0, 12.6, '#1f5fbf', 'ADS1115'),
    (0, 'A', 'box', 4.91, 2.44, 6.09, 3.62, 12.6, 13.8, '#111', 'ADS1115 chip'),
    (0, 'B', 'cylz', 1.03, 2.03, 4.97, 5.97, 0.3, 13.3, '#1b4f9c', '470uF'),
    (0, 'A', 'to220f', 3.95, 0.84, 8.05, 7.1, 0.2, 4.7, '#151515', 'IRLZ44N'),
    (0, 'A', 'box', 7.5, 7.5, 8.5, 14.5, 0.0, 2.5, '#333', 'module pins'),
    (0, 'A', 'box', 3.35, 7.46, 8.47, 14.54, 2.5, 4.1, '#6b2fa0', 'BMI160'),
    (0, 'A', 'box', 5.68, 10.76, 6.15, 11.24, 4.1, 5.3, '#111', 'BMI160 chip'),
    (0, 'B', 'box', 3.32, 11.82, 5.68, 14.18, 0, 3.5, '#2a2a2a', 'BOOT'),
    (0, 'B', 'cylz', 3.9, 12.4, 5.1, 13.6, 3.5, 6.0, '#d24', 'SW1'),
    (0, 'B', 'box', 3.32, 8.82, 5.68, 11.18, 0, 3.5, '#2a2a2a', 'RESET'),
    (0, 'B', 'cylz', 3.9, 9.4, 5.1, 10.6, 3.5, 6.0, '#d24', 'SW2'),
    (0, 'B', 'cylz', 9.0, 1.5, 11.0, 3.5, 4.0, 6.2, '#c9772e', 'LDR'),
    (0, 'A', 'cylz', 5.47, 15.47, 6.53, 16.53, 0.5, 5.7, '#202020', '1N5819'),
    (0, 'A', 'to92', 9.09, 5.27, 10.91, 6.73, 2.0, 6.6, '#111', '2N3904'),
    (0, 'A', 'cyly', 9.63, 13.21, 10.37, 14.79, 0, 1.9, '#c0392b', '1N4148'),
    (0, 'A', 'box', 0.49, 13.02, 1.51, 14.98, 0.5, 6.0, '#d98c2b', '10nF'),
    (0, 'A', 'cylz', 3.55, 15.55, 4.45, 16.45, 0.5, 9.0, '#d9c9a3', '100R'),
    (0, 'A', 'cylz', 1.55, 6.55, 2.45, 7.45, 0.5, 9.0, '#d9c9a3', '10k'),
    (0, 'A', 'cyly', 9.55, 8.65, 10.45, 11.35, 0, 2.3, '#d9c9a3', '1k'),
    (0, 'A', 'cylz', 8.55, 2.55, 9.45, 3.45, 0.5, 9.0, '#d9c9a3', '10k'),
    (0, 'A', 'cylz', 1.55, 0.55, 2.45, 1.45, 0.5, 9.0, '#d9c9a3', '100k'),
    (0, 'A', 'cylz', 9.55, 3.55, 10.45, 4.45, 0.5, 9.0, '#d9c9a3', '100k'),
    (0, 'A', 'cylz', -0.45, 14.55, 0.45, 15.45, 0.5, 9.0, '#d9c9a3', '10k'),
    (1, 'A', 'box', 0.5, 7.5, 1.5, 15.5, 0, 8.5, '#222', 'socket 1x8'),
    (1, 'A', 'box', 9.5, 7.5, 10.5, 15.5, 0, 8.5, '#222', 'socket 1x8'),
    (1, 'A', 'box', 0.19, 0.43, 10.81, 16.38, 8.5, 10.1, '#1e3a5f', 'ESP32-S3-CAM'),
    (1, 'A', 'box', 1.96, 4.77, 9.04, 14.81, 10.1, 13.2, '#8a8f98', 'ESP32-S3 module'),
    (1, 'A', 'box', 1.5, 7.5, 2.5, 15.5, 0, 2.5, '#222', 'header spacer'),
    (1, 'A', 'box', 8.5, 7.5, 9.5, 15.5, 0, 2.5, '#222', 'header spacer'),
]
PCB_PINS = [(0, 0, 1), (0, 0, 2), (0, 0, 3), (0, 0, 4), (0, 0, 5), (0, 0, 6), (0, 0, 7), (0, 0, 8), (0, 0, 9), (0, 0, 10), (0, 0, 11), (0, 0, 12), (0, 0, 13), (0, 0, 14), (0, 0, 15), (0, 0, 16), (0, 1, 0), (0, 1, 13), (0, 1, 15), (0, 1, 16), (0, 2, 0), (0, 2, 1), (0, 2, 7), (0, 2, 8), (0, 2, 9), (0, 2, 10), (0, 2, 11), (0, 2, 12), (0, 2, 13), (0, 2, 14), (0, 2, 15), (0, 2, 16), (0, 3, 0), (0, 3, 1), (0, 3, 3), (0, 3, 5), (0, 3, 7), (0, 3, 9), (0, 3, 11), (0, 3, 12), (0, 3, 14), (0, 3, 16), (0, 4, 0), (0, 4, 16), (0, 5, 0), (0, 5, 8), (0, 5, 16), (0, 6, 0), (0, 6, 8), (0, 6, 9), (0, 6, 11), (0, 6, 12), (0, 6, 14), (0, 6, 16), (0, 7, 0), (0, 7, 8), (0, 7, 16), (0, 8, 0), (0, 8, 8), (0, 8, 9), (0, 8, 10), (0, 8, 11), (0, 8, 12), (0, 8, 13), (0, 8, 14), (0, 8, 16), (0, 9, 0), (0, 9, 3), (0, 9, 4), (0, 9, 6), (0, 9, 8), (0, 9, 9), (0, 9, 10), (0, 9, 11), (0, 9, 12), (0, 9, 13), (0, 9, 14), (0, 9, 15), (0, 9, 16), (0, 10, 0), (0, 10, 2), (0, 10, 3), (0, 10, 4), (0, 10, 5), (0, 10, 6), (0, 10, 8), (0, 10, 12), (0, 10, 13), (0, 10, 15), (0, 10, 16), (0, 11, 0), (0, 11, 1), (0, 11, 3), (0, 11, 4), (0, 11, 5), (0, 11, 6), (0, 11, 7), (0, 11, 8), (0, 11, 9), (0, 11, 10), (0, 11, 11), (0, 11, 13), (0, 11, 14), (0, 11, 16), (1, 1, 8), (1, 1, 9), (1, 1, 10), (1, 1, 11), (1, 1, 12), (1, 1, 13), (1, 1, 14), (1, 1, 15), (1, 2, 8), (1, 2, 9), (1, 2, 10), (1, 2, 11), (1, 2, 12), (1, 2, 13), (1, 2, 14), (1, 2, 15), (1, 9, 8), (1, 9, 9), (1, 9, 10), (1, 9, 11), (1, 9, 12), (1, 9, 13), (1, 9, 14), (1, 9, 15), (1, 10, 8), (1, 10, 9), (1, 10, 10), (1, 10, 11), (1, 10, 12), (1, 10, 13), (1, 10, 14), (1, 10, 15)]  # (lvl, x, y) holes with a solder joint
# wires / solder trails: (lvl, side, kind, colour, [(x, y), ...])
PCB_CONNS = [
    (0, 'B', 'bridge', '#b8bcc2', [(2, 14), (3, 14)]),
    (0, 'B', 'bridge', '#b8bcc2', [(1, 15), (1, 16)]),
    (0, 'B', 'bridge', '#b8bcc2', [(0, 7), (0, 6)]),
    (0, 'B', 'bridge', '#b8bcc2', [(0, 7), (0, 8)]),
    (0, 'B', 'bridge', '#b8bcc2', [(10, 5), (11, 5)]),
    (0, 'B', 'bridge', '#b8bcc2', [(11, 5), (11, 4)]),
    (0, 'B', 'bridge', '#b8bcc2', [(10, 16), (10, 15)]),
    (0, 'B', 'bridge', '#b8bcc2', [(8, 9), (8, 8)]),
    (0, 'B', 'bridge', '#b8bcc2', [(9, 12), (10, 12)]),
    (0, 'B', 'bridge', '#b8bcc2', [(9, 15), (9, 16)]),
    (0, 'B', 'bridge', '#b8bcc2', [(3, 0), (3, 1)]),
    (0, 'B', 'bridge', '#b8bcc2', [(9, 3), (10, 3)]),
    (0, 'B', 'bridge', '#b8bcc2', [(7, 16), (8, 16)]),
    (0, 'B', 'bridge', '#b8bcc2', [(0, 3), (0, 4)]),
    (0, 'B', 'bridge', '#b8bcc2', [(0, 1), (0, 2)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 14), (1, 14), (1, 15)]),
    (0, 'B', 'trail', '#b8bcc2', [(1, 14), (0, 14)]),
    (0, 'B', 'trail', '#b8bcc2', [(9, 14), (10, 14), (11, 14)]),
    (0, 'A', 'trail', '#b8bcc2', [(3, 7), (3, 6), (3, 5)]),
    (0, 'A', 'trail', '#b8bcc2', [(9, 6), (9, 5), (9, 4)]),
    (0, 'A', 'trail', '#b8bcc2', [(9, 5), (10, 5)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 8), (3, 8), (3, 9)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 9), (1, 9), (0, 9)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 10), (1, 10), (0, 10)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 11), (1, 11), (0, 11)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 12), (1, 12), (0, 12)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 15), (3, 15), (3, 16)]),
    (0, 'A', 'trail', '#b8bcc2', [(11, 3), (11, 2), (10, 2)]),
    (0, 'B', 'trail', '#b8bcc2', [(10, 2), (10, 1), (10, 0)]),
    (0, 'B', 'trail', '#b8bcc2', [(9, 9), (10, 9), (11, 9)]),
    (0, 'B', 'trail', '#b8bcc2', [(9, 10), (10, 10), (11, 10)]),
    (0, 'A', 'trail', '#b8bcc2', [(10, 6), (10, 7), (10, 8)]),
    (0, 'B', 'trail', '#b8bcc2', [(6, 14), (7, 14), (7, 13), (7, 12), (8, 12)]),
    (0, 'A', 'trail', '#b8bcc2', [(7, 12), (7, 11), (6, 11)]),
    (0, 'A', 'trail', '#b8bcc2', [(3, 6), (2, 6), (1, 6), (0, 6)]),
    (0, 'B', 'trail', '#b8bcc2', [(9, 0), (9, 1), (8, 1), (7, 1), (6, 1), (6, 0)]),
    (0, 'B', 'trail', '#b8bcc2', [(9, 15), (8, 15), (7, 15), (6, 15), (6, 16)]),
    (0, 'A', 'trail', '#b8bcc2', [(7, 11), (7, 10), (7, 9), (7, 8)]),
    (0, 'B', 'trail', '#b8bcc2', [(7, 8), (7, 7), (6, 7), (5, 7), (4, 7), (3, 7)]),
    (0, 'B', 'trail', '#b8bcc2', [(7, 7), (8, 7), (9, 7), (9, 6)]),
    (0, 'B', 'trail', '#b8bcc2', [(9, 4), (8, 4), (8, 3), (8, 2), (8, 1)]),
    (0, 'B', 'trail', '#b8bcc2', [(2, 1), (1, 1)]),
    (0, 'A', 'trail', '#b8bcc2', [(1, 1), (1, 2), (1, 3), (0, 3)]),
    (0, 'A', 'trail', '#b8bcc2', [(0, 5), (1, 5), (2, 5), (2, 4), (3, 4), (3, 3)]),
    (0, 'A', 'trail', '#b8bcc2', [(5, 8), (5, 9), (5, 10), (5, 11), (5, 12), (5, 13), (5, 14), (5, 15), (5, 16)]),
    (0, 'B', 'wire', '#a0a0a0', [(2, 13), (3, 12)]),
    (0, 'B', 'wire', '#3d7be0', [(9, 8), (11, 8)]),
    (0, 'B', 'wire', '#e06fb0', [(9, 13), (11, 13)]),
    (0, 'B', 'wire', '#e8a33c', [(2, 15), (0, 16)]),
    (0, 'B', 'wire', '#e8a33c', [(0, 16), (0, 13)]),
    (0, 'B', 'wire', '#3d7be0', [(9, 8), (8, 10)]),
    (0, 'B', 'wire', '#26b6c9', [(9, 9), (8, 11)]),
    (0, 'B', 'wire', '#e8a33c', [(10, 15), (8, 13)]),
    (0, 'B', 'wire', '#e8a33c', [(8, 13), (8, 9)]),
    (0, 'B', 'wire', '#e8a33c', [(8, 8), (11, 7)]),
    (0, 'B', 'wire', '#e8a33c', [(11, 7), (11, 3)]),
    (0, 'B', 'wire', '#e8a33c', [(11, 7), (11, 11)]),
    (0, 'B', 'wire', '#3d7be0', [(11, 0), (7, 0)]),
    (0, 'B', 'wire', '#26b6c9', [(11, 1), (8, 0)]),
    (0, 'B', 'wire', '#b48ae6', [(5, 8), (2, 7)]),
    (0, 'B', 'wire', '#1d7a4d', [(10, 13), (11, 16)]),
    (0, 'B', 'wire', '#5c5f66', [(6, 0), (1, 0)]),
    (0, 'B', 'wire', '#7fb0c8', [(0, 10), (0, 15)]),
    (0, 'B', 'wire', '#e8a33c', [(3, 16), (10, 16)]),
    (0, 'B', 'wire', '#3d7be0', [(11, 8), (11, 0)]),
    (0, 'B', 'wire', '#26b6c9', [(11, 9), (11, 1)]),
    (0, 'B', 'wire', '#d83b3b', [(6, 15), (1, 13)]),
    (0, 'B', 'wire', '#f2d64b', [(4, 0), (9, 3)]),
    (0, 'B', 'wire', '#1d7a4d', [(11, 6), (10, 13)]),
    (0, 'A', 'wire', '#d83b3b', [(1, 13), (1, 5)]),
    (0, 'B', 'wire', '#7a3fb0', [(6, 8), (7, 16)]),
    (0, 'B', 'wire', '#9b59d0', [(9, 11), (4, 16)]),
    (0, 'B', 'wire', '#ff9f8a', [(3, 1), (10, 4)]),
    (0, 'B', 'wire', '#d6d63a', [(2, 0), (2, 16)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 8), (2, 8)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 8), (9, 8)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 9), (2, 9)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 9), (9, 9)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 10), (2, 10)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 10), (9, 10)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 11), (2, 11)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 11), (9, 11)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 12), (2, 12)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 12), (9, 12)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 13), (2, 13)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 13), (9, 13)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 14), (2, 14)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 14), (9, 14)]),
    (1, 'B', 'bridge', '#b8bcc2', [(1, 15), (2, 15)]),
    (1, 'B', 'bridge', '#b8bcc2', [(10, 15), (9, 15)]),
]


# ============================================================= electronics ==
# Not printed. Coloured stand-ins so you can see where everything goes and the script can check
# that nothing touches. All sizes are typical module sizes: measure yours and fix the numbers.

PITCH = 2.54
BOARD_T = 1.6
L_COLS, L_ROWS = 12, 17                   # lower board, holes
U_X0, U_Y0, U_COLS, U_ROWS = 1, 8, 10, 8  # upper board on the lower board's grid
U_GAP = 8.5                               # lower board top -> upper board bottom (female socket height)
U_TOP = U_GAP + BOARD_T

_mats = {}


def colour(hexcode):
    if hexcode not in _mats:
        h = hexcode.lstrip("#")
        if len(h) == 3:
            h = "".join(c * 2 for c in h)
        rgb = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
        _mats[hexcode] = material("E " + hexcode, (*[c ** 2.2 for c in rgb], 1.0))
    return _mats[hexcode]


def part(name, coll, bm, hexcode, group):
    ob = to_object(name, bm, coll)
    ob.data.materials.append(colour(hexcode))
    ob["group"] = group
    return ob


def e_box(name, coll, x0, x1, y0, y1, z0, z1, hexcode, group):
    bm = bmesh.new()
    bm_box(bm, min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), min(z0, z1), max(z0, z1))
    return part(name, coll, bm, hexcode, group)


def e_cyl(name, coll, r, length, center, axis, hexcode, group, matrix=None):
    bm = bmesh.new()
    bm_cyl(bm, r, length, center, axis, 32, matrix)
    return part(name, coll, bm, hexcode, group)


# camera on the ESP (perfboard grid, holes; heights in mm above the ESP board's top face)
CAM_GRID_X, CAM_GRID_Y = 5.5, 2.705
CAM_BOX = (3.83, 1.03, 7.17, 4.38, 0.0, 4.9)


def esp_module_front():
    """height of the ESP module's top above the lower board's top face"""
    return max(z1 + (U_TOP if lvl else 0) for lvl, side, _, _, _, _, _, _, z1, _, _ in PCB_BODIES if side == 'A')


def to_head(x, y, z):
    """perfboard grid (holes) + height above the lower board's top face (mm) -> head coordinates.
    The camera lands on (CAM_X, EYE_Z); the ESP module's front is 0.3 mm behind the OLED."""
    y_mod = -HEAD_D / 2 + WALL + 1.5 + OLED_T + 0.3
    return Vector((CAM_X - (y - CAM_GRID_Y) * PITCH,
                   y_mod - (z - esp_module_front()),
                   EYE_Z + (x - CAM_GRID_X) * PITCH))


def z_real(lvl, side, z):
    if lvl == 0:
        return z if side == 'A' else -BOARD_T - z
    return U_TOP + z if side == 'A' else U_GAP - z


def perfboards(coll):
    out = []
    # the two boards
    for name, x0, y0, x1, y1, z0 in (("Perfboard_lower", -0.5, -0.5, L_COLS - 0.5, L_ROWS - 0.5, -BOARD_T),
                                      ("Perfboard_upper", U_X0 - 0.5, U_Y0 - 0.5, U_X0 + U_COLS - 0.5,
                                       U_Y0 + U_ROWS - 0.5, U_GAP)):
        a, b = to_head(x0, y0, z0), to_head(x1, y1, z0 + BOARD_T)
        out.append(e_box(name, coll, a.x, b.x, a.y, b.y, a.z, b.z, "#c9a46b", "stack"))
    # parts
    for i, (lvl, side, shape, x0, y0, x1, y1, z0, z1, hexcode, label) in enumerate(PCB_BODIES):
        za, zb = z_real(lvl, side, z0), z_real(lvl, side, z1)
        a, b = to_head(x0, y0, za), to_head(x1, y1, zb)
        name = "PCB %s" % label
        if shape == 'cylz':
            c = (a + b) / 2
            out.append(e_cyl(name, coll, (x1 - x0) * PITCH / 2, abs(b.y - a.y), c, 'Y', hexcode, "stack"))
        elif shape == 'cyly':
            c = (a + b) / 2
            r = min((x1 - x0) * PITCH, abs(zb - za)) / 2
            out.append(e_cyl(name, coll, r, abs(b.z - a.z), c, 'Z', hexcode, "stack"))
        else:
            out.append(e_box(name, coll, a.x, b.x, a.y, b.y, a.z, b.z, hexcode, "stack"))
    # solder joints (back of the lower board, underside of the upper board)
    bm = bmesh.new()
    for lvl, x, y in PCB_PINS:
        zr = -BOARD_T - 0.35 if lvl == 0 else U_GAP - 0.35
        bm_cyl(bm, 0.8, 0.7, to_head(x, y, zr), 'Y', 8)
    out.append(part("PCB solder joints", coll, bm, "#c8ccd2", "stack"))
    # wires and solder trails
    by_colour = {}
    for lvl, side, kind, hexcode, path in PCB_CONNS:
        zr = z_real(lvl, side, 0.45)
        w = 0.9 if kind in ("bridge", "trail") else 0.7
        bm = by_colour.setdefault(hexcode, bmesh.new())
        for (xa, ya), (xb, yb) in zip(path, path[1:]):
            a, b = to_head(xa, ya, zr), to_head(xb, yb, zr)
            bm_box(bm, min(a.x, b.x) - w / 2, max(a.x, b.x) + w / 2, a.y - w / 2, a.y + w / 2,
                   min(a.z, b.z) - w / 2, max(a.z, b.z) + w / 2)
    for i, (hexcode, bm) in enumerate(by_colour.items()):
        out.append(part("PCB wires %d" % (i + 1), coll, bm, hexcode, "stack"))
    return out


def electronics(coll):
    y0 = -HEAD_D / 2 + WALL + 1.5            # just behind the face plate's ledge
    out = perfboards(coll)

    # 1.3" OLED: glass and board (no header pins: the wires are soldered straight on)
    gw = OLED_PCB_W - 1.0
    out += [
        e_box("OLED glass", coll, -gw / 2, gw / 2, y0, y0 + 1.5, EYE_Z - 12, EYE_Z + 12, "#0d0d12", "oled"),
        e_box("OLED board", coll, -OLED_PCB_W / 2, OLED_PCB_W / 2, y0 + 1.5, y0 + OLED_T,
              EYE_Z - OLED_PCB_H / 2, EYE_Z + OLED_PCB_H / 2, "#1d4fa3", "oled"),
    ]

    # camera, folded on the ESP as it comes
    x0, y0c, x1, y1c, za, zb = CAM_BOX
    esp_top = U_TOP + 8.5 + BOARD_T
    a, b = to_head(x0, y0c, esp_top + za), to_head(x1, y1c, esp_top + zb - 1.5)
    out.append(e_box("Camera module", coll, a.x, b.x, a.y, b.y, a.z, b.z, "#2b2b2b", "stack"))
    lens = to_head(CAM_GRID_X, CAM_GRID_Y, esp_top + zb - 0.75)
    out.append(e_cyl("Camera lens", coll, 3.2, 1.5, lens, 'Y', "#111111", "stack"))

    # INMP441 mic behind the mic tube
    my = mic_front_y()
    out += [
        e_cyl("Mic board", coll, MIC_PCB_D / 2, 1.2, (MIC_X, my + 0.6, EYE_Z), 'Y', "#1d4fa3", "mic"),
        e_box("Mic chip", coll, MIC_X - 2.4, MIC_X + 2.4, my + 1.2, my + 2.3, EYE_Z - 1.9, EYE_Z + 1.9, "#b9bec4", "mic"),
        e_box("Mic header", coll, MIC_X - 6.0, MIC_X + 6.0, my + 1.2, my + 3.7,
              EYE_Z + MIC_PCB_D / 2 - 3.6, EYE_Z + MIC_PCB_D / 2 - 1.1, "#111111", "mic"),
    ]

    # DS3231 (ZS-042) upright on the left wall, coin cell towards the wall
    xw = -HEAD_W / 2 + WALL + 0.3
    out += [
        e_box("DS3231 board", coll, xw + DS3231_T - 3.6, xw + DS3231_T - 2.0, DS3231_Y, DS3231_Y + DS3231_D,
              DS3231_Z, DS3231_Z + DS3231_H, "#1d4fa3", "ds3231"),
        e_cyl("DS3231 coin cell", coll, 10.0, DS3231_T - 3.6, (xw + (DS3231_T - 3.6) / 2, DS3231_Y + DS3231_D / 2,
                                                                DS3231_Z + DS3231_H * 0.6), 'X', "#c8ccd2", "ds3231"),
        e_box("DS3231 chips", coll, xw + DS3231_T - 2.0, xw + DS3231_T, DS3231_Y + 4, DS3231_Y + DS3231_D - 4,
              DS3231_Z + 6, DS3231_Z + 20, "#111111", "ds3231"),
    ]

    # TTP223 pads (touch side against the shell), coin motor between them, LDR under its hole
    zt = HEAD_H - WALL + POCKET
    out += [
        e_box("TTP223 top", coll, PAD_X - 7.5, PAD_X + 7.5, BACK_YC - 9 - 5.5, BACK_YC - 9 + 5.5,
              zt - 1.65, zt - 0.05, "#c0392b", "ttp_top"),
        e_box("TTP223 top chip", coll, PAD_X - 2, PAD_X + 2, BACK_YC - 9 - 2, BACK_YC - 9 + 2,
              zt - 2.8, zt - 1.65, "#111111", "ttp_top"),
    ]
    yb = HEAD_D / 2 - WALL + POCKET
    out += [
        e_box("TTP223 back", coll, PAD_X - 7.5, PAD_X + 7.5, yb - 1.65, yb - 0.05,
              BACK_ZC - 9 - 5.5, BACK_ZC - 9 + 5.5, "#c0392b", "ttp_back"),
        e_box("TTP223 back chip", coll, PAD_X - 2, PAD_X + 2, yb - 2.8, yb - 1.65,
              BACK_ZC - 9 - 2, BACK_ZC - 9 + 2, "#111111", "ttp_back"),
    ]
    y, z, rot = on_curve(45, BACK_R - WALL + POCKET - 1.45)
    out.append(e_cyl("Vibration motor", coll, 5.0, 2.7, (0, 0, 0), 'Z', "#c8ccd2", "motor",
                     Matrix.Translation((PAD_X, y, z)) @ rot))
    out.append(e_cyl("LDR (wired from the board)", coll, 2.5, 2.2, (0, LDR_Y, HEAD_H - WALL - 1.2), 'Z',
                     "#c9772e", "ldr"))

    # body: speaker, battery, booster, charger
    yf = -BODY_D / 2 + WALL
    out += [
        e_cyl("Speaker cone", coll, SPK_D / 2, 2.0, (0, yf + 1.1 + 0.1, SPK_Z), 'Y', "#222222", "speaker"),
        e_cyl("Speaker magnet", coll, 8.0, 3.0, (0, yf + 3.6 + 0.1, SPK_Z), 'Y', "#8d939b", "speaker"),
        e_box("Battery 2000mAh", coll, -25, 25, yf + 6.5, yf + 18.5,
              BODY_BOT + WALL + CHARGER_Z + 5.5, BODY_BOT + WALL + CHARGER_Z + 40.5, "#5b7fa6", "battery"),
        e_box("MT3608 booster", coll, -18.5, 18.5, yf + 19.0, yf + 20.6, SPK_Z - 8.5, SPK_Z + 8.5, "#1d4fa3", "booster"),
        e_box("MT3608 parts", coll, -14, 14, yf + 20.6, yf + 27.0, SPK_Z - 6, SPK_Z + 6, "#2a2a2a", "booster"),
        e_box("Charger board", coll, USB_X - 8.5, USB_X + 8.5, BODY_D / 2 - WALL - 26.7, BODY_D / 2 - WALL - 1.7,
              BODY_BOT + WALL + CHARGER_Z, BODY_BOT + WALL + CHARGER_Z + 1.6, "#1d4fa3", "charger"),
        e_box("Charger USB-C", coll, USB_X - 4.5, USB_X + 4.5, BODY_D / 2 - WALL - 9.0, BODY_D / 2 - WALL - 1.7,
              BODY_BOT + WALL + CHARGER_Z + 1.6, BODY_BOT + WALL + CHARGER_Z + 4.8, "#c8ccd2", "charger"),
    ]
    return out


def check_fit(printed, elec):
    """print every place where a module touches the shell or another module"""
    def tree(ob):
        mw = ob.matrix_world
        return BVHTree.FromPolygons([mw @ v.co for v in ob.data.vertices], [p.vertices[:] for p in ob.data.polygons])
    pt = [(ob.name, tree(ob)) for ob in printed]
    et = [(ob.name, ob.get("group", ""), tree(ob)) for ob in elec]
    problems = []
    for name, grp, t in et:
        for pname, p in pt:
            if t.overlap(p):
                problems.append("%s touches %s" % (name, pname))
    for i in range(len(et)):
        for j in range(i + 1, len(et)):
            if et[i][1] != et[j][1] and et[i][2].overlap(et[j][2]):
                problems.append("%s touches %s" % (et[i][0], et[j][0]))
    print("\nFit check (electronics):", "everything fits" if not problems else "")
    for line in problems:
        print("  ", line)
    return problems


def export(parts_objs):
    if not EXPORT_DIR:
        return
    os.makedirs(EXPORT_DIR, exist_ok=True)
    for ob in parts_objs:
        bpy.ops.object.select_all(action='DESELECT')
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.wm.stl_export(filepath=os.path.join(EXPORT_DIR, ob.name + ".stl"),
                              export_selected_objects=True, apply_modifiers=True)
    print("STL files written to", EXPORT_DIR)


def report(objs):
    print("\nDesk Companion body")
    for ob in objs:
        mn = Vector((min(v.co[i] for v in ob.data.vertices) for i in range(3)))
        mx = Vector((max(v.co[i] for v in ob.data.vertices) for i in range(3)))
        d = mx - mn
        print("  %-11s %5.1f x %5.1f x %5.1f mm   %6d faces" % (ob.name, d.x, d.y, d.z, len(ob.data.polygons)))
    top = HEAD_H
    bottom = AXLE_Z - LEG_LEN
    print("  total height %.1f mm" % (top - bottom))


def main():
    clear_scene()
    setup_units()
    parts = collection("Parts")
    shell_mat = material("Shell", SHELL_COLOUR, 0.7)       # matte charcoal grey
    black = material("Face", (0.004, 0.004, 0.005, 1.0), 0.08)   # glossy smoked face

    h = head(parts)
    fp = face_plate(parts)
    nk, nr = neck(parts)
    bs, bc, _ = body(parts)
    hip, legs = hip_and_legs(parts)
    add(bs, hip)                          # the hip tab is printed as part of the body (no weak glue joint)
    ar = arms(parts) + ball_studs(parts)
    printed = [h, fp, nk, nr, bs, bc] + legs + ar
    for ob in printed:
        ob.data.materials.clear()
        ob.data.materials.append(black if ob is fp else shell_mat)
        for p in ob.data.polygons:
            p.material_index = 0
    report(printed)
    if SHOW_ELECTRONICS:
        check_fit(printed, electronics(collection("Electronics")))
    export(printed)


main()
