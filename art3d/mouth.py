"""The mouth: glossy lips, teeth and tongue on a dark velvet stage, modelled from formulas (Blender 5.x, Cycles).

    blender -b -P art3d/mouth.py -- --set live|bent [--draft] [--only N]

live: twelve pictures, shut .. wide open (382 x 400), work/live_00.png ...    bent: two wide ones (556 x 504), stock and bent.
All geometry is original. art3d/finish.py makes the strips the skin uses.
"""
import math, sys
from pathlib import Path
import bmesh, bpy
from mathutils import Vector

A = sys.argv[sys.argv.index("--") + 1:]
SET = A[A.index("--set") + 1]; DRAFT = "--draft" in A; ONLY = [int(k) for k in A[A.index("--only") + 1].split(",")] if "--only" in A else None
OUT = Path(__file__).resolve().parent / "work"; OUT.mkdir(exist_ok=True)
W, H = (382, 400) if SET == "live" else (556, 504)
FRAMES = 12


def lin(c): return tuple((v / 255 / 12.92) if v / 255 <= 0.04045 else ((v / 255 + 0.055) / 1.055) ** 2.4 for v in c)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene; s.render.engine = "CYCLES"; s.cycles.samples = 48 if DRAFT else 220; s.cycles.use_denoising = True
    pr = bpy.context.preferences.addons["cycles"].preferences
    for be in ("OPTIX", "CUDA", "HIP", "METAL"):
        try:
            pr.compute_device_type = be; pr.refresh_devices()
            if any(d.type == be for d in pr.devices):
                for d in pr.devices: d.use = d.type == be
                s.cycles.device = "GPU"; break
        except (TypeError, RuntimeError): continue
    s.render.resolution_x, s.render.resolution_y = W * 2, H * 2
    s.render.image_settings.color_mode = "RGB"; s.view_settings.view_transform = "Standard"; s.view_settings.exposure = 0.0
    s.world = bpy.data.worlds.new("w"); s.world.use_nodes = True
    s.world.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.03, 0.035, 1); s.world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    return s


def mat(name, col, rough=0.3, metal=0.0, coat=0.0, sss=0.0, emit=None, spec=0.5):
    m = bpy.data.materials.new(name); m.use_nodes = True; p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*lin(col), 1); p.inputs["Roughness"].default_value = rough; p.inputs["Metallic"].default_value = metal
    p.inputs["Coat Weight"].default_value = coat; p.inputs["Coat Roughness"].default_value = 0.06; p.inputs["Specular IOR Level"].default_value = spec
    if sss: p.inputs["Subsurface Weight"].default_value = sss; p.inputs["Subsurface Radius"].default_value = (0.12, 0.03, 0.02)
    if emit: p.inputs["Emission Color"].default_value = (*lin(emit[0]), 1); p.inputs["Emission Strength"].default_value = emit[1]
    return m


def mesh(name, verts, faces, m, sub=0):
    me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); me.update()
    for f in me.polygons: f.use_smooth = True
    o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o); me.materials.append(m)
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    if sub: q = o.modifiers.new("s", "SUBSURF"); q.levels = q.render_levels = sub
    return o


def bumpy(m):
    """Fine creases across the lips: attribute-free, a noise stretched along the lip's own direction is close enough from here."""
    nt = m.node_tree; geo = nt.nodes.new("ShaderNodeNewGeometry"); mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (13, 1.6, 1.6)
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 1.0; n.inputs["Detail"].default_value = 3.0
    b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = 0.34; b.inputs["Distance"].default_value = 0.05
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"]); nt.links.new(mp.outputs["Vector"], n.inputs["Vector"]); nt.links.new(n.outputs["Fac"], b.inputs["Height"])
    nt.links.new(b.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])


def lips(o, m, inside):
    """o: how far open. One closed band: u runs round the mouth, v across the lip from inside to the outer edge."""
    NU, NV = 180, 26
    wide = 1.50 - 0.20 * o; up, down = 0.02 + 0.50 * o, 0.025 + 0.74 * o
    V, F, R = [], [], []
    for i in range(NU):
        a = 2 * math.pi * i / NU; ca, sa = math.cos(a), math.sin(a)
        side = 1 - abs(ca) ** 5                                             # 0 at the corners
        ix = wide * math.copysign(abs(ca) ** 0.92, ca)
        smile = 0.10 * (ix / wide) ** 2
        lineY = 0.05 * math.cos(ix * 2.1) * (1 - o)                         # the closed lips meet in a gentle wave
        iy = (up if sa >= 0 else down) * math.copysign(abs(sa) ** 0.86, sa) + smile + lineY - 0.06
        if sa >= 0:                                                         # upper lip: the bow
            t = (0.56 - 0.06 * o) * (1 - 0.42 * abs(ix / wide) ** 1.7) - 0.13 * math.exp(-(ix / 0.17) ** 2) + 0.05 * math.exp(-((abs(ix) - 0.36) / 0.2) ** 2)
        else:                                                               # lower lip: fuller
            t = (0.72 - 0.08 * o) * (1 - 0.50 * abs(ix / wide) ** 2.2)
        t *= 0.16 + 0.84 * side ** 0.62
        dirx, diry = 0.20 * ca, math.copysign(1.0, sa) * (0.25 + 0.75 * side)
        n = math.hypot(dirx, diry); dirx, diry = dirx / n, diry / n
        fat = (0.36 if sa >= 0 else 0.46) * (0.30 + 0.70 * side)
        R.append((ix + dirx * t * 0.30, iy + diry * t * 0.30))
        for j in range(NV):
            v = j / (NV - 1)
            c = -0.12 + 1.12 * v                                            # starts a little inside the mouth
            z = fat * math.sin(math.pi * min(1, max(0, 0.16 + 0.84 * v))) ** 0.72 - (0.55 * (1 - v / 0.14) if v < 0.14 else 0) * 0.5
            z -= 0.16 * (ix / wide) ** 2                                    # the face is round
            V.append((ix + dirx * t * c, iy + diry * t * c, z))
    for i in range(NU):
        k = (i + 1) % NU
        for j in range(NV - 1): F.append((i * NV + j, k * NV + j, k * NV + j + 1, i * NV + j + 1))
    mesh("Lips", V, F, m, 1)
    C = [(x, y, -0.16 - 0.16 * (x / wide) ** 2) for x, y in R] + [(x * 0.86, y * 0.86 - 0.02, -1.25) for x, y in R] + [(0, -0.05 - 0.1 * o, -1.55)]      # the cavity
    F = [(i, (i + 1) % NU, NU + (i + 1) % NU, NU + i) for i in range(NU)] + [(NU + i, NU + (i + 1) % NU, 2 * NU) for i in range(NU)]
    mesh("Throat", C, F, inside)


def tooth(x, y, z, w, h, m, rot, flip):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z)); t = bpy.context.object; t.scale = (w, h, 0.20); t.rotation_euler = (0, rot, 0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    b = t.modifiers.new("b", "BEVEL"); b.width = min(w, h) * 0.30; b.segments = 6
    for f in t.data.polygons: f.use_smooth = True
    t.data.materials.append(m)


def teeth(o, m):
    ws = [0.250, 0.205, 0.215, 0.20, 0.19]
    x = 0.0
    for k, w in enumerate(ws):                                              # upper row stays with the head
        cx = x + w / 2; x += w + 0.006
        for s in (-1, 1): tooth(s * cx, 0.12 + 0.30 * o + 0.05 * (cx / 1.0) ** 2 - (0.02 if k == 1 else 0), -0.30 - 0.36 * cx * cx, w, 0.46 - 0.04 * k, m, s * 0.62 * cx, 1)
    x = 0.0
    for k, w in enumerate([0.165, 0.17, 0.185, 0.19, 0.19]):                # lower row goes down with the jaw
        cx = x + w / 2; x += w + 0.006
        for s in (-1, 1): tooth(s * cx, -0.22 - 0.56 * o + 0.04 * cx * cx, -0.38 - 0.40 * cx * cx, w, 0.34, m, s * 0.66 * cx, -1)


def ball(name, loc, sc, m):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, location=loc); b = bpy.context.object; b.scale = sc; b.data.materials.append(m)
    for f in b.data.polygons: f.use_smooth = True
    return b


def area(loc, power, col, size, sy, aim=(0, 0, 0)):
    bpy.ops.object.light_add(type="AREA", location=loc); l = bpy.context.object
    l.rotation_euler = (Vector(aim) - l.location).to_track_quat("-Z", "Y").to_euler(); l.data.energy = power; l.data.color = col; l.data.shape = "RECTANGLE"; l.data.size = size; l.data.size_y = sy


def velvet(col):
    """Hanging folds behind the lips."""
    NX, V, F = 400, [], []
    for i in range(NX + 1):
        x = -5 + 10 * i / NX; z = -2.6 + 0.20 * math.sin(x * 5.1 + 0.6 * math.sin(x * 1.7)) + 0.09 * math.sin(x * 11.3 + 1)
        V += [(x, 4, z), (x, -4, z)]
    for i in range(NX): F.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    m = mat("Velvet", col, 0.9, spec=0.1); p = m.node_tree.nodes["Principled BSDF"]; p.inputs["Sheen Weight"].default_value = 0.6; p.inputs["Sheen Tint"].default_value = (*lin((190, 90, 110)), 1)
    mesh("Velvet", V, F, m)


def scene(o, bent, path):
    s = reset()
    if bent:
        lip = mat("Lip", (58, 26, 74), 0.24, coat=1.0, sss=0.05); enamel = mat("Gold", (226, 168, 62), 0.20, metal=1.0); flesh = mat("Tongue", (64, 128, 52), 0.35, coat=0.6, emit=((90, 220, 60), 0.10))
        velvet((20, 26, 24)); inside = mat("Throat", (40, 90, 24), 0.55, emit=((110, 240, 60), 0.10))
    else:
        lip = mat("Lip", (186, 14, 30), 0.24, coat=1.0, sss=0.12); enamel = mat("Enamel", (244, 236, 220), 0.16, coat=0.7, sss=0.08); flesh = mat("Tongue", (206, 88, 92), 0.34, coat=0.6, sss=0.2)
        velvet((58, 14, 26)); inside = mat("Throat", (112, 18, 28), 0.6, emit=((120, 10, 20), 0.035))
    bumpy(lip); lips(o, lip, inside); teeth(o, enamel)
    ball("Tongue", (0, -0.34 - 0.46 * o, -0.72), (0.74, 0.16 + 0.26 * o, 0.46), flesh)
    if o > 0.3: ball("Uvula", (0, 0.02 + 0.20 * o, -1.05), (0.075, 0.20, 0.08), flesh)
    area((-3.2, 4.2, 4.6), 330, (1, .96, .92), 2.6, 1.6); area((3.4, 1.0, 4.0), 90, (.86, .90, 1) if not bent else (.6, 1, .6), 1.0, 3.6); area((0, -4.4, 3.6), 85, (1, .82, .80), 4.0, 0.8); area((0, 3.5, -1.4), 60, (1, .5, .55) if not bent else (.4, 1, .4), 5, 0.7, (0, 0, -2.6))
    bpy.ops.object.camera_add(location=(0, -0.08, 9.0)); c = bpy.context.object; c.rotation_euler = (0, 0, 0); c.data.lens = 85; c.data.sensor_width = 36
    c.data.sensor_fit = "HORIZONTAL"; c.data.lens = 36 * 9.0 / (3.75 if SET == "live" else 4.7); s.camera = c
    s.render.filepath = str(path); bpy.ops.render.render(write_still=True)


if SET == "live":
    for k in range(FRAMES):
        if ONLY is None or k in ONLY: scene((k / (FRAMES - 1)) ** 1.05, False, OUT / ("live_%02d.png" % k))
else:
    for k, (o, b) in enumerate(((0.0, False), (0.92, True))):
        if ONLY is None or k in ONLY: scene(o, b, OUT / ("bent_%d.png" % k))
