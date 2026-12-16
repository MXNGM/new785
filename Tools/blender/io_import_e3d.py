bl_info = {
    "name": "MaSzyna E3D import",
    "author": "785",
    "version": (1, 0, 0),
    "blender": (4, 2, 0),
    "location": "File > Import > MaSzyna E3D (.e3d)",
    "description": "Imports MaSzyna binary models (.e3d) with hierarchy, UVs, normals and textures",
    "category": "Import-Export",
}

import math
import os
import struct

IDENTITY = (1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0)
TEXTURE_EXTS = (".dds", ".tga", ".png", ".bmp", ".jpg")


class E3DError(Exception):
    pass


class SubModel:
    __slots__ = ("index", "next", "child", "type", "name", "anim", "flags", "matrix", "vertex_count",
                 "first_vertex", "material", "self_illum", "diffuse", "max_dist", "min_dist",
                 "index_count", "first_index", "parent")


def _sext10(v):
    return v - 1024 if v & 512 else v


def _snorm1010102(u):
    return tuple(max(-1.0, _sext10((u >> s) & 1023) / 511.0) for s in (0, 10, 20))


def _names(blob):
    out = [n.decode("cp1250", "replace") for n in blob.split(b"\0")]
    return out[:-1] if out and out[-1] == "" else out


def parse_e3d(data):
    if len(data) < 8 or data[:4] != b"E3D0":
        raise E3DError("not an E3D file (missing E3D0 chunk)")
    end = min(len(data), struct.unpack_from("<I", data, 4)[0])
    chunks = {}
    o = 8
    while o + 8 <= end:
        cid = data[o:o + 4].decode("latin1")
        n = struct.unpack_from("<I", data, o + 4)[0]
        if n < 8 or o + n > end:
            raise E3DError(f"bad chunk {cid!r} at {o}")
        chunks.setdefault(cid, data[o + 8:o + n])
        o += n

    sub_id = next((k for k in chunks if k.startswith("SUB")), None)
    if sub_id is None:
        raise E3DError("no SUB chunk")
    rec = 256 + 64 * (ord(sub_id[3]) - ord("0"))
    sub_blob = chunks[sub_id]
    names = _names(chunks.get("NAM0", b""))
    textures = [t.replace("\\", "/") for t in _names(chunks.get("TEX0", b""))]

    matrices = []
    if "TRA0" in chunks:
        b = chunks["TRA0"]
        matrices = [struct.unpack_from("<16f", b, i * 64) for i in range(len(b) // 64)]
    elif "TRA1" in chunks:
        b = chunks["TRA1"]
        matrices = [struct.unpack_from("<16d", b, i * 128) for i in range(len(b) // 128)]

    vnt_id = next((k for k in chunks if k.startswith("VNT")), None)
    positions, normals, uvs = [], [], []
    if vnt_id is not None:
        kind = int(vnt_id[3])
        base = {0: 32, 1: 20, 2: 48}.get(kind % 4)
        if base is None:
            raise E3DError(f"unsupported vertex chunk {vnt_id}")
        extra = 0 if kind < 4 else (8 if kind == 5 else 16)
        stride = base + extra
        b = chunks[vnt_id]
        for i in range(len(b) // stride):
            o = i * stride
            if kind % 4 == 1:
                x, y, z, _ = struct.unpack_from("<4e", b, o)
                nrm = _snorm1010102(struct.unpack_from("<I", b, o + 8)[0])
                u, v = struct.unpack_from("<2e", b, o + 12)
            else:
                x, y, z, nx, ny, nz, u, v = struct.unpack_from("<8f", b, o)
                nrm = (nx, ny, nz)
            positions.append((x, y, z))
            normals.append(nrm)
            uvs.append((u, v))

    idx_id = next((k for k in chunks if k.startswith("IDX")), None)
    indices = []
    if idx_id is not None:
        size = int(idx_id[3])
        fmt = {1: "B", 2: "H", 4: "I"}.get(size)
        if fmt is None:
            raise E3DError(f"unsupported index chunk {idx_id}")
        b = chunks[idx_id]
        indices = list(struct.unpack_from(f"<{len(b) // size}{fmt}", b, 0))

    subs = []
    for i in range(len(sub_blob) // rec):
        o = i * rec
        s = SubModel()
        s.index = i
        (s.next, s.child, s.type, name_i, s.anim, flags, mat_i, s.vertex_count, s.first_vertex,
         s.material) = struct.unpack_from("<10i", sub_blob, o)
        s.flags = flags & 0xFFFFFFFF
        s.name = names[name_i] if 0 <= name_i < len(names) else ""
        s.matrix = matrices[mat_i] if 0 <= mat_i < len(matrices) else IDENTITY
        s.self_illum = struct.unpack_from("<f", sub_blob, o + 44)[0]
        s.diffuse = struct.unpack_from("<4f", sub_blob, o + 64)
        max_sq, min_sq = struct.unpack_from("<2f", sub_blob, o + 116)
        s.max_dist = math.sqrt(max_sq) if 0.0 < max_sq < 1e6 else 0.0
        s.min_dist = math.sqrt(min_sq) if min_sq > 0.0 else 0.0
        s.index_count, s.first_index = struct.unpack_from("<2i", sub_blob, o + 156)
        s.parent = -1
        subs.append(s)

    roots = []
    seen = set()

    def walk(i, parent):
        while 0 <= i < len(subs) and i not in seen:
            seen.add(i)
            subs[i].parent = parent
            if parent < 0:
                roots.append(i)
            walk(subs[i].child, i)
            i = subs[i].next

    if subs:
        walk(0, -1)
    order = []

    def dfs(i):
        order.append(i)
        c = subs[i].child
        while 0 <= c < len(subs) and subs[c].parent == i:
            dfs(c)
            c = subs[c].next

    for r in roots:
        dfs(r)

    return {"subs": subs, "order": order, "textures": textures, "positions": positions,
            "normals": normals, "uvs": uvs, "indices": indices, "vertex_chunk": vnt_id, "index_chunk": idx_id}


def submodel_geometry(model, s):
    """Returns (positions, normals, uvs, triangles) local to the submodel, or None."""
    if s.type not in (0, 4, 258) or s.vertex_count <= 0:
        return None
    pos = model["positions"]
    first, count = s.first_vertex, s.vertex_count
    if first < 0 or first + count > len(pos):
        raise E3DError(f"vertex data of sub-model {s.index} lies past the end of the file")
    p = pos[first:first + count]
    n = model["normals"][first:first + count]
    uv = model["uvs"][first:first + count]
    tris = []
    if s.type == 4:
        if model["index_chunk"] and s.index_count > 0:
            idx = model["indices"]
            if s.first_index < 0 or s.first_index + s.index_count > len(idx):
                raise E3DError(f"index data of sub-model {s.index} lies past the end of the file")
            ix = idx[s.first_index:s.first_index + s.index_count]
            tris = [(ix[k], ix[k + 1], ix[k + 2]) for k in range(0, len(ix) - 2, 3)
                    if max(ix[k], ix[k + 1], ix[k + 2]) < count]
        else:
            tris = [(k, k + 1, k + 2) for k in range(0, count - 2, 3)]
    return p, n, uv, tris


def scan_e3d_header(path):
    """(texture names, uses replaceable textures) without decoding geometry."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"E3D0":
        return [], False
    o, end, tex, sub, rec = 8, len(data), [], b"", 256
    while o + 8 <= end:
        cid = data[o:o + 4]
        n = struct.unpack_from("<I", data, o + 4)[0]
        if n < 8:
            break
        if cid == b"TEX0":
            tex = [t.replace("\\", "/") for t in _names(data[o + 8:o + n])]
        elif cid[:3] == b"SUB":
            sub, rec = data[o + 8:o + n], 256 + 64 * (cid[3] - ord("0"))
        o += n
    replaceable = any(struct.unpack_from("<i", sub, i * rec + 36)[0] < 0 for i in range(len(sub) // rec))
    return tex, replaceable


def list_skins(path):
    """Skin names for replaceable texture 1: .mat files (and skins/*.dds) next to the model, best first."""
    if not path or not os.path.isfile(path) or not path.lower().endswith(".e3d"):
        return []
    try:
        tex, replaceable = scan_e3d_header(path)
    except (OSError, struct.error):
        return []
    if not replaceable:
        return []
    model_dir = os.path.dirname(os.path.abspath(path))
    used = {os.path.basename(t).lower() for t in tex}
    names = set()
    for f in os.listdir(model_dir):
        stem, ext = os.path.splitext(f)
        if ext.lower() == ".mat" and stem.lower() not in used:
            names.add(stem)
    skins_dir = os.path.join(model_dir, "skins")
    if os.path.isdir(skins_dir):
        mats = {n.lower() for n in names}
        for f in os.listdir(skins_dir):
            stem, ext = os.path.splitext(f)
            if ext.lower() in TEXTURE_EXTS and not stem.lower().endswith(("_summer", "_winter", "_autumn", "_spring", "_normal")):
                if stem.lower() not in mats:
                    names.add("skins/" + stem)
    prefix = os.path.splitext(os.path.basename(path))[0].lower() + "-"
    return sorted(names, key=lambda n: (not n.lower().startswith(prefix), n.lower()))


def find_maszyna_root(path):
    d = os.path.dirname(os.path.abspath(path))
    while True:
        if os.path.isdir(os.path.join(d, "textures")) and os.path.isdir(os.path.join(d, "dynamic")):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            return ""
        d = parent


def _try_file(base):
    if os.path.splitext(base)[1].lower() in TEXTURE_EXTS and os.path.isfile(base):
        return base
    for ext in TEXTURE_EXTS:
        if os.path.isfile(base + ext):
            return base + ext
    return ""


def parse_mat(path):
    """{'diffuse': ref, 'normal': ref} from a .mat file (season blocks skipped)."""
    out = {"diffuse": "", "normal": ""}
    try:
        text = open(path, "r", encoding="cp1250", errors="replace").read()
    except OSError:
        return out
    tokens = text.replace("{", " { ").replace("}", " } ").split()
    depth = 0
    for i, t in enumerate(tokens):
        if t == "{":
            depth += 1
        elif t == "}":
            depth = max(0, depth - 1)
        elif depth == 0 and i + 1 < len(tokens):
            k = t.lower()
            if k in ("texture1:", "texture_diffuse:") and not out["diffuse"]:
                out["diffuse"] = tokens[i + 1].replace("\\", "/")
            elif k in ("texture2:", "texture_normalmap:") and not out["normal"]:
                out["normal"] = tokens[i + 1].replace("\\", "/")
    return out


def _stem(name):
    return os.path.splitext(name)[0] if os.path.splitext(name)[1].lower() in TEXTURE_EXTS + (".mat",) else name


def _find_ref(ref, mat_dir, model_dir, root):
    ref = _stem(ref.replace("\\", "/").lstrip("/"))
    for cand in (os.path.join(mat_dir, ref), os.path.join(root, ref) if root else "",
                 os.path.join(root, "textures", ref) if root else "", os.path.join(model_dir, ref)):
        if cand:
            f = _try_file(cand)
            if f:
                return f
    return ""


def resolve_material(name, model_dir, root):
    """Material name from TEX0 (or a skin name) -> (diffuse path, normal map path); '' when missing."""
    name = name.replace("\\", "/").strip().lstrip("/")
    if not name or name.lower() == "colored":
        return "", ""
    stem = _stem(name)
    bases = [os.path.join(model_dir, stem)]
    if root:
        bases += [os.path.join(root, "textures", stem), os.path.join(root, stem)]
    for base in bases:
        mat = base + ".mat"
        if os.path.isfile(mat):
            refs = parse_mat(mat)
            d = _find_ref(refs["diffuse"], os.path.dirname(mat), model_dir, root) if refs["diffuse"] else ""
            if d:
                n = _find_ref(refs["normal"], os.path.dirname(mat), model_dir, root) if refs["normal"] else ""
                return d, n
        f = _try_file(base)
        if f:
            return f, ""
    return "", ""


def resolve_texture(name, model_dir, root):
    return resolve_material(name, model_dir, root)[0]


def skin_label(skin, e3d_path):
    """'6d-1076' -> '1076', 'skins/6da-633' -> '633'."""
    s = os.path.basename(skin)
    prefix = os.path.splitext(os.path.basename(e3d_path))[0].lower() + "-"
    if s.lower().startswith(prefix):
        s = s[len(prefix):]
    return s or skin


def _skin_sort_key(label):
    digits = "".join(c for c in label if c.isdigit())
    return (0 if label[:1].isdigit() else 1, int(digits) if digits else 0, label.lower())


try:
    import bpy
    from bpy.props import BoolProperty, EnumProperty, StringProperty
    from bpy_extras.io_utils import ImportHelper
    from mathutils import Matrix
except ImportError:
    bpy = None


if bpy is not None:
    NONE_SKIN = "__none__"

    def _matrix(m):
        return Matrix(((m[0], m[4], m[8], m[12]), (m[1], m[5], m[9], m[13]),
                       (m[2], m[6], m[10], m[14]), (m[3], m[7], m[11], m[15])))

    def _load_image(path, cache, non_color=False):
        key = (path, non_color)
        img = cache.get(key)
        if img is None:
            img = bpy.data.images.load(path, check_existing=not non_color)
            if non_color:
                img.colorspace_settings.name = "Non-Color"
            cache[key] = img
        return img

    def _normal_group():
        """RG normal map -> tangent normal color, Z rebuilt (MaSzyna maps keep only XY meaningful)."""
        name = "E3D Normal RG"
        g = bpy.data.node_groups.get(name)
        if g is not None:
            return g
        g = bpy.data.node_groups.new(name, "ShaderNodeTree")
        g.interface.new_socket("Color", in_out="INPUT", socket_type="NodeSocketColor")
        g.interface.new_socket("Color", in_out="OUTPUT", socket_type="NodeSocketColor")
        n, l = g.nodes, g.links
        gi, go = n.new("NodeGroupInput"), n.new("NodeGroupOutput")
        sep, comb = n.new("ShaderNodeSeparateColor"), n.new("ShaderNodeCombineColor")
        l.new(gi.outputs[0], sep.inputs[0])

        def math(op, a, b=None, v=None):
            m = n.new("ShaderNodeMath")
            m.operation = op
            for k, x in enumerate((a, b)):
                if x is None:
                    continue
                if isinstance(x, float):
                    m.inputs[k].default_value = x
                else:
                    l.new(x, m.inputs[k])
            return m.outputs[0]

        x = math("MULTIPLY_ADD", sep.outputs[0], 2.0)
        x.node.inputs[2].default_value = -1.0
        y = math("MULTIPLY_ADD", sep.outputs[1], 2.0)
        y.node.inputs[2].default_value = -1.0
        xy = math("ADD", math("MULTIPLY", x, x), math("MULTIPLY", y, y))
        z = math("SQRT", math("MAXIMUM", math("SUBTRACT", 1.0, xy), 0.0))
        zc = math("MULTIPLY_ADD", z, 0.5)
        zc.node.inputs[2].default_value = 0.5
        l.new(sep.outputs[0], comb.inputs[0])
        l.new(sep.outputs[1], comb.inputs[1])
        l.new(zc, comb.inputs[2])
        l.new(comb.outputs[0], go.inputs[0])
        return g

    def _make_material(key, label, diffuse, normal, color, cache):
        mat = bpy.data.materials.new(label)
        if hasattr(mat, "use_nodes") and not mat.use_nodes:
            try:
                mat.use_nodes = True
            except (AttributeError, TypeError):
                pass
        nt = mat.node_tree
        bsdf = next((x for x in nt.nodes if x.type == "BSDF_PRINCIPLED"), None)
        if bsdf is None:
            return mat
        bsdf.inputs["Base Color"].default_value = color
        if "Roughness" in bsdf.inputs:
            bsdf.inputs["Roughness"].default_value = 0.8
        if diffuse:
            tex = nt.nodes.new("ShaderNodeTexImage")
            tex.image = _load_image(diffuse, cache)
            tex.interpolation = "Closest"
            tex.location = (-450, 250)
            nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
            base = os.path.basename(key)
            if base.startswith("@") or base.startswith("#"):
                nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
                if hasattr(mat, "surface_render_method"):
                    mat.surface_render_method = "BLENDED" if base.startswith("@") else "DITHERED"
                elif hasattr(mat, "blend_method"):
                    mat.blend_method = "BLEND" if base.startswith("@") else "CLIP"
        if normal:
            ntex = nt.nodes.new("ShaderNodeTexImage")
            ntex.image = _load_image(normal, cache, non_color=True)
            ntex.location = (-750, -150)
            grp = nt.nodes.new("ShaderNodeGroup")
            grp.node_tree = _normal_group()
            grp.location = (-480, -150)
            nmap = nt.nodes.new("ShaderNodeNormalMap")
            nmap.location = (-250, -150)
            nt.links.new(ntex.outputs["Color"], grp.inputs[0])
            nt.links.new(grp.outputs[0], nmap.inputs["Color"])
            nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
        mat["e3d_diffuse"] = diffuse
        mat["e3d_normal"] = normal
        return mat

    def import_e3d(context, filepath, maszyna_root="", skin="", flip_v=True, hide_lod=True, axis_z_up=True,
                   normals=True):
        data = open(filepath, "rb").read()
        model = parse_e3d(data)
        model_dir = os.path.dirname(os.path.abspath(filepath))
        root = maszyna_root or find_maszyna_root(filepath)
        stem = os.path.splitext(os.path.basename(filepath))[0]

        coll = bpy.data.collections.new(stem)
        context.scene.collection.children.link(coll)
        coll["e3d_path"] = os.path.abspath(filepath)
        coll["e3d_root"] = root
        coll["e3d_skin"] = skin
        coll["e3d_normals"] = normals
        images, materials, missing = {}, {}, []

        def material_for(s):
            m = s.material
            if m > 0:
                key = model["textures"][m] if m < len(model["textures"]) else ""
                if not key:
                    missing.append(f"#{m}")
                if key.lower() == "colored":
                    m = 0
            if m == 0:
                c = tuple(max(0.0, min(1.0, x)) for x in s.diffuse[:3])
                ck = ("colored",) + tuple(round(x, 3) for x in c)
                if ck not in materials:
                    materials[ck] = (_make_material("colored", f"{stem}_colored", "", "", c + (1.0,), images), False)
                return materials[ck]
            if m < 0:
                slot = -m
                ck = ("skin", slot)
                if ck not in materials:
                    d, nm = resolve_material(skin if slot == 1 else f"{skin},{slot}", model_dir, root) if skin else ("", "")
                    mat = _make_material(f"skin{slot}", f"{stem}_skin{slot}", d, nm if normals else "",
                                         (0.8, 0.8, 0.8, 1.0), images)
                    mat["e3d_skin_slot"] = slot
                    materials[ck] = (mat, True)
                return materials[ck]
            key = model["textures"][m] if m < len(model["textures"]) else ""
            ck = ("tex", key)
            if ck not in materials:
                d, nm = resolve_material(key, model_dir, root)
                if not d:
                    missing.append(key)
                materials[ck] = (_make_material(key, os.path.basename(key) or f"mat{m}", d, nm if normals else "",
                                                (0.8, 0.8, 0.8, 1.0), images), d.lower().endswith(".dds"))
            return materials[ck]

        objects = {}
        for i in model["order"]:
            s = model["subs"][i]
            label = s.name or f"sub_{i}"
            geo = submodel_geometry(model, s)
            obj_data = None
            if geo is not None:
                p, n, uv, tris = geo
                me = bpy.data.meshes.new(label)
                me.from_pydata(p, [], tris)
                me.validate(clean_customdata=False)
                me.update()
                if len(me.polygons):
                    mat, is_dds = material_for(s)
                    flip = flip_v and is_dds
                    uv_layer = me.uv_layers.new(name="UVMap")
                    loop_vi = [0] * len(me.loops)
                    me.loops.foreach_get("vertex_index", loop_vi)
                    flat = []
                    for vi in loop_vi:
                        u, v = uv[vi]
                        flat += (u, 1.0 - v) if flip else (u, v)
                    uv_layer.data.foreach_set("uv", flat)
                    me.materials.append(mat)
                    safe = []
                    for v in n[:len(me.vertices)]:
                        ln = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
                        safe.append((v[0] / ln, v[1] / ln, v[2] / ln) if ln > 1e-6 and ln == ln else (0.0, 0.0, 1.0))
                    me.normals_split_custom_set_from_vertices(safe)
                    me.update()
                obj_data = me
            elif s.type == 257:
                obj_data = bpy.data.lights.new(label, "SPOT")
                obj_data.color = tuple(max(0.0, min(1.0, x)) for x in s.diffuse[:3])
                obj_data.energy = 50.0
            ob = bpy.data.objects.new(label, obj_data)
            if obj_data is None:
                ob.empty_display_type = "PLAIN_AXES"
                ob.empty_display_size = 0.2
            coll.objects.link(ob)
            ob["e3d_type"] = s.type
            ob["e3d_anim"] = s.anim
            ob["e3d_flags"] = hex(s.flags)
            ob["e3d_material"] = s.material
            ob["e3d_max_dist"] = s.max_dist
            ob["e3d_min_dist"] = s.min_dist
            ob["e3d_self_illum"] = s.self_illum
            if s.parent >= 0 and s.parent in objects:
                ob.parent = objects[s.parent]
            ob.matrix_basis = _matrix(s.matrix)
            if hide_lod and s.min_dist > 0.0:
                ob.hide_viewport = True
                ob.hide_render = True
            objects[i] = ob

        if axis_z_up:
            top = bpy.data.objects.new(stem, None)
            top.empty_display_type = "ARROWS"
            coll.objects.link(top)
            for i, ob in objects.items():
                if model["subs"][i].parent < 0:
                    ob.parent = top
            top.matrix_basis = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
        return len(objects), sorted(set(x for x in missing if x))

    def set_skin(coll, skin):
        """Rebuilds the replaceable-texture materials of an imported model for another skin."""
        path, root = coll.get("e3d_path", ""), coll.get("e3d_root", "")
        normals = bool(coll.get("e3d_normals", True))
        model_dir = os.path.dirname(path)
        stem = os.path.splitext(os.path.basename(path))[0]
        cache = {}
        for ob in coll.all_objects:
            if ob.type != "MESH":
                continue
            for k, old in enumerate(ob.data.materials):
                if old is None or "e3d_skin_slot" not in old:
                    continue
                slot = int(old["e3d_skin_slot"])
                new = bpy.data.materials.get(f"__e3d_new_{coll.name}_{slot}")
                if new is None:
                    d, nm = resolve_material(skin if slot == 1 else f"{skin},{slot}", model_dir, root) if skin else ("", "")
                    new = _make_material(f"skin{slot}", f"__e3d_new_{coll.name}_{slot}", d, nm if normals else "",
                                         (0.8, 0.8, 0.8, 1.0), cache)
                    new["e3d_skin_slot"] = slot
                ob.data.materials[k] = new
        for m in list(bpy.data.materials):
            if "e3d_skin_slot" in m and m.users == 0:
                bpy.data.materials.remove(m)
        for m in bpy.data.materials:
            if m.name.startswith(f"__e3d_new_{coll.name}_"):
                m.name = f"{stem}_skin{m['e3d_skin_slot']}"
        coll["e3d_skin"] = skin

    _skin_cache = {"key": None, "items": []}

    def _skin_enum(path):
        if _skin_cache["key"] != path:
            skins = list_skins(path)
            items = sorted(((n, skin_label(n, path), f"{n}") for n in skins), key=lambda t: _skin_sort_key(t[1]))
            items.append((NONE_SKIN, "(brak)" if skins else "(brak skórek)", "Bez tekstury wymiennej"))
            _skin_cache["key"], _skin_cache["items"] = path, items
        return _skin_cache["items"]

    def _skin_items_filepath(self, context):
        return _skin_enum(getattr(self, "filepath", ""))

    def _active_e3d_collection(context):
        ob = context.active_object
        if ob is None:
            return None
        return next((c for c in ob.users_collection if "e3d_path" in c), None)

    def _skin_items_active(self, context):
        coll = _active_e3d_collection(context) if context else None
        return _skin_enum(coll["e3d_path"] if coll else "")

    def _import_and_report(op, context, skin):
        try:
            count, missing = import_e3d(context, op.filepath, bpy.path.abspath(op.maszyna_root),
                                        "" if skin == NONE_SKIN else skin, op.flip_v, op.hide_lod, op.axis_z_up,
                                        op.normals)
        except (E3DError, OSError, struct.error) as e:
            op.report({"ERROR"}, f"E3D: {e}")
            return {"CANCELLED"}
        if missing:
            op.report({"WARNING"}, f"E3D: {count} submodeli, brak tekstur: {', '.join(missing[:8])}")
        else:
            op.report({"INFO"}, f"E3D: {count} submodeli")
        return {"FINISHED"}

    _COMMON = {
        "maszyna_root": StringProperty(name="Folder MaSzyny", description="Puste = wykryj ze ścieżki pliku",
                                       subtype="DIR_PATH", default=""),
        "flip_v": BoolProperty(name="Odwróć V dla DDS", description="MaSzyna zapisuje DDS do góry nogami",
                               default=True),
        "normals": BoolProperty(name="Normalmapy", description="Wczytaj normalmapy z plików .mat", default=True),
        "hide_lod": BoolProperty(name="Ukryj dalekie LOD", description="Ukryj submodele z minimalną odległością",
                                 default=True),
        "axis_z_up": BoolProperty(name="Oś Z w górę", description="Obróć model do osi Blendera", default=True),
    }

    class IMPORT_OT_maszyna_e3d_skin(bpy.types.Operator):
        """Wybór numeru (skórki) dla importowanego modelu"""
        bl_idname = "import_scene.maszyna_e3d_skin"
        bl_label = "Numer pojazdu"
        bl_options = {"REGISTER", "UNDO", "INTERNAL"}
        filepath: StringProperty(options={"HIDDEN"})
        skin: EnumProperty(name="Numer", items=_skin_items_filepath)
        __annotations__.update({k: v for k, v in _COMMON.items()})

        def invoke(self, context, event):
            return context.window_manager.invoke_props_dialog(self, width=320, title=os.path.basename(self.filepath))

        def draw(self, context):
            self.layout.prop(self, "skin")

        def execute(self, context):
            return _import_and_report(self, context, self.skin)

    class IMPORT_OT_maszyna_e3d(bpy.types.Operator, ImportHelper):
        """Import modelu MaSzyny (.e3d)"""
        bl_idname = "import_scene.maszyna_e3d"
        bl_label = "Import MaSzyna E3D"
        bl_options = {"REGISTER", "UNDO", "PRESET"}
        filename_ext = ".e3d"
        filter_glob: StringProperty(default="*.e3d", options={"HIDDEN"})
        skin: StringProperty(name="Skórka", description="Puste = zapytaj po wyborze pliku", default="",
                             options={"HIDDEN"})
        __annotations__.update({k: v for k, v in _COMMON.items()})

        def execute(self, context):
            if not self.skin and list_skins(self.filepath) and not bpy.app.background:
                args = {k: getattr(self, k) for k in _COMMON}
                bpy.ops.import_scene.maszyna_e3d_skin("INVOKE_DEFAULT", filepath=self.filepath, **args)
                return {"FINISHED"}
            skin = self.skin
            if not skin:
                skins = list_skins(self.filepath)
                skin = skins[0] if skins else ""
            return _import_and_report(self, context, skin)

    class OBJECT_OT_maszyna_e3d_set_skin(bpy.types.Operator):
        """Zmień numer (skórkę) zaimportowanego modelu"""
        bl_idname = "object.maszyna_e3d_set_skin"
        bl_label = "Zmień numer"
        bl_options = {"REGISTER", "UNDO"}
        skin: EnumProperty(name="Numer", items=_skin_items_active)

        @classmethod
        def poll(cls, context):
            return _active_e3d_collection(context) is not None

        def execute(self, context):
            coll = _active_e3d_collection(context)
            set_skin(coll, "" if self.skin == NONE_SKIN else self.skin)
            return {"FINISHED"}

    class VIEW3D_PT_maszyna_e3d(bpy.types.Panel):
        bl_label = "MaSzyna"
        bl_space_type = "VIEW_3D"
        bl_region_type = "UI"
        bl_category = "MaSzyna"

        def draw(self, context):
            col = self.layout.column()
            coll = _active_e3d_collection(context)
            if coll is None:
                col.label(text="Zaznacz obiekt z modelu E3D")
                return
            col.label(text=os.path.basename(coll["e3d_path"]))
            skin = coll.get("e3d_skin", "")
            current = skin_label(skin, coll["e3d_path"]) if skin else "(brak)"
            if list_skins(coll["e3d_path"]):
                col.operator_menu_enum(OBJECT_OT_maszyna_e3d_set_skin.bl_idname, "skin", text=f"Numer: {current}")
            else:
                col.label(text="Model bez skórek")

    _classes = (IMPORT_OT_maszyna_e3d_skin, IMPORT_OT_maszyna_e3d, OBJECT_OT_maszyna_e3d_set_skin,
                VIEW3D_PT_maszyna_e3d)

    def _menu(self, context):
        self.layout.operator(IMPORT_OT_maszyna_e3d.bl_idname, text="MaSzyna E3D (.e3d)")

    def register():
        for c in _classes:
            bpy.utils.register_class(c)
        bpy.types.TOPBAR_MT_file_import.append(_menu)

    def unregister():
        bpy.types.TOPBAR_MT_file_import.remove(_menu)
        for c in reversed(_classes):
            bpy.utils.unregister_class(c)
