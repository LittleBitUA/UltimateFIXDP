# RenderDoc: dump the Xbox post-processing passes of one frame (Xenia-derived D3D12 capture of Deadly Premonition).
# Run in qrenderdoc with the capture open: Window -> Python Shell -> Run Script (this file).
# Finds the passes by the hash of their translated shader (printed as "Shader hash ..." by RenderDoc's DXBC disassembler),
# with a structural fallback for the composite (a pixel shader reading 6 textures, one of them 256x32 = the DoF curve).
# Writes dp_post_dump\ next to the capture:
#   found.txt                      every matched event: EID, role, VS/PS/CS ids, textures
#   <EID>_<stage>_cb<N>.txt/.bin    every constant buffer, cut to the size the shader declares (+ the raw 4 KB after it in _raw.bin)
#   <EID>_decoded.txt              xe_float_cbuffer as K0..Kn (packed, see the note), fetch constants tf0..tf7 decoded,
#                                  the system constants that matter (texture signs, RT format, exponent bias), descriptor slots
#   <EID>_textures.txt             textures read: id, size, format, descriptor array element, a few float pixels
#   <EID>_vsout.txt                post-VS data (colour of the full-screen quads)
#   gamma_ramp.txt                 the guest gamma ramp that Xenia's presenter applies (CS "apply gamma table")
#   tex\<id>.png / tex\<id>.exr    textures (EXR for float formats, so the HDR values survive)
#   lut_<id>.txt                   the 256-entry DoF curve, all four channels of row 0
# NOTE: Xenia packs the float constants of a shader that does not index them dynamically: CB[n] is the n-th USED Xbox
# constant in ascending register order, not c<n>. A shader with CB[256] (dynamic indexing) is unpacked: CB[n] = c<n>.
import os
import struct
import renderdoc as rd

ctx = pyrenderdoc
OUT = os.path.join(os.path.dirname(ctx.GetCaptureFilename()), 'dp_post_dump')
RAW_EXTRA = 4096
MAX_SAVE_SIDE = 2560

# role by translated-shader hash (dp1.rdc ids in brackets; ids change between captures, hashes do not)
ROLES = {
    '04973265-d5cd8e40-dc5f6ef3-09bf5c6f': 'composite',          # PS 1776: DoF mix, exposure, bloom, contrast, desat, offset
    '0a4d1851-affaa7c5-0f244337-14069f87': 'lum_dot',            # PS 1795: luminance = dot(rgb, K0)
    'b222c2d7-7b0b1abc-dc732b64-ec8f858e': 'lum_copy',           # PS 1729
    '4d7c44bd-95f80944-88f9d012-d5b5d83f': 'lum_down4',          # PS 1791: 4 taps at uv +- K0.xy, * K0.z
    '51dc9f97-0463f9f0-a3f7eb4b-6a1aba2f': 'lum_adapt',          # PS 1782: lerp(clamp(prev, K0.x, K0.y), cur, K0.z)
    '28b38728-3503ec24-b529c759-4905e4d6': 'blur',               # PS 1788: sum tex(uv +- c0.xy * i) * c[1 + i]
    '8e825ad2-c8792637-dd27f66f-abc5715c': 'bright_or_down',     # PS 582: weighted taps, c0/c1../c255
    'b343c904-962a3442-94b34a8d-c6f7f838': 'final_scale',        # PS 563: rgb * K0.x on the finished 2D frame
    '2ed09688-317bb076-860ac891-d56744ab': 'tex_x_color',        # PS 559: tex * vertex colour (copies, overlays, UI)
    '1042a280-e18853ae-91a0363e-4d950ff9': 'xenia_gamma_table',  # CS 479: Xenia presenter, guest gamma ramp
    'd3712da6-c72414ff-15ec9c0b-20f63c51': 'xenia_fxaa',         # CS 486
}
# only these roles are dumped in full; tex_x_color only between the scene's HDR resolve and the gamma pass (overlays)
FULL = ('composite', 'lum_dot', 'lum_copy', 'lum_down4', 'lum_adapt', 'blur', 'bright_or_down', 'final_scale',
        'tex_x_color', 'xenia_gamma_table')
FLOAT_FORMATS = ('FLOAT', 'R32', 'R16G16B16A16')


def used_resources(pipe, stage):
    out = []
    try:  # RenderDoc 1.30 and later
        for u in pipe.GetReadOnlyResources(stage, True):
            rid = u.descriptor.resource
            if int(rid) != 0:
                el = -1
                try:
                    el = u.access.arrayElement
                except Exception:
                    pass
                out.append((rid, el))
    except Exception:
        try:
            for arr in pipe.GetReadOnlyResources(stage):
                for i, b in enumerate(arr.resources):
                    if int(b.resourceId) != 0:
                        out.append((b.resourceId, i))
        except Exception:
            pass
    return out


def cb_bytes(controller, pipe, stage, i, block):
    try:
        d = pipe.GetConstantBlock(stage, i, 0).descriptor
        rid, off, size = d.resource, d.byteOffset, d.byteSize
    except Exception:
        b = pipe.GetConstantBlock(stage, i, 0)
        rid, off, size = b.resourceId, b.byteOffset, b.byteSize
    if rid is None or int(rid) == 0:
        return None, None, 0
    decl = 0
    try:
        decl = block.byteSize
    except Exception:
        pass
    if not decl:
        decl = min(size if size else 65536, 65536)
    data = controller.GetBufferData(rid, off, decl + RAW_EXTRA)
    return data, rid, off


def rows(data, n=None):
    out = []
    cnt = len(data) // 16 if n is None else min(n, len(data) // 16)
    for r in range(cnt):
        w = struct.unpack_from('<4I', data, r * 16)
        fl = struct.unpack_from('<4f', data, r * 16)
        out.append((r, w, fl))
    return out


FMT = {2: 'k_8', 6: 'k_8_8_8_8', 7: 'k_2_10_10_10', 10: 'k_8_8', 18: 'DXT1', 19: 'DXT2_3', 20: 'DXT4_5', 22: 'k_24_8',
       23: 'k_24_8_FLOAT', 24: 'k_16', 25: 'k_16_16', 26: 'k_16_16_16_16', 30: 'k_16_FLOAT', 31: 'k_16_16_FLOAT',
       32: 'k_16_16_16_16_FLOAT', 33: 'k_32', 36: 'k_32_FLOAT', 37: 'k_32_32_FLOAT', 38: 'k_32_32_32_32_FLOAT'}
SIGN = {0: 'unsigned', 1: 'signed', 2: 'biased', 3: 'GAMMA'}
SWZ = 'XYZW01??'


def sext(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


def decode_fetch(dw, n):
    d = dw[6 * n:6 * n + 6]
    if len(d) < 6 or not any(d):
        return 'tf%d: empty' % n
    signs = [SIGN[(d[0] >> (2 + 2 * k)) & 3] for k in range(4)]
    fmt = d[1] & 63
    base = (d[1] >> 12) << 12
    w = (d[2] & 0x1FFF) + 1
    h = ((d[2] >> 13) & 0x1FFF) + 1
    swz = ''.join(SWZ[(d[3] >> (1 + 3 * k)) & 7] for k in range(4))
    exp_adj = sext((d[3] >> 13) & 63, 6)
    return ('tf%d: %s (%d) %dx%d base %08X swizzle %s exp_adjust %d (x%g) signs %s  raw %s'
            % (n, FMT.get(fmt, '?'), fmt, w, h, base, swz, exp_adj, 2.0 ** exp_adj, '/'.join(signs),
               ' '.join('%08X' % x for x in d)))


RTFMT = {0: 'k_8_8_8_8', 1: 'k_8_8_8_8_GAMMA', 2: 'k_2_10_10_10', 3: 'k_2_10_10_10_FLOAT (7e3)', 4: 'k_16_16',
         5: 'k_16_16_16_16', 6: 'k_16_16_FLOAT', 7: 'k_16_16_16_16_FLOAT', 10: 'k_2_10_10_10_AS_10_10_10_10',
         12: 'k_2_10_10_10_FLOAT_AS_16_16_16_16', 14: 'k_32_FLOAT', 15: 'k_32_32_FLOAT'}


def pick(controller, rid, x, y):
    try:
        v = controller.PickPixel(rid, x, y, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
    except Exception:
        try:
            v = controller.PickPixel(rid, x, y, 0, 0, 0)
        except Exception as e:
            return 'pick failed: %s' % e
    return ' '.join('%.6g' % f for f in list(v.floatValue)[:4])


def tex_data(controller, rid):
    try:
        return controller.GetTextureData(rid, rd.Subresource(0, 0, 0))
    except Exception:
        return controller.GetTextureData(rid, 0, 0)


def run(controller):
    os.makedirs(os.path.join(OUT, 'tex'), exist_ok=True)
    texinfo = {int(t.resourceId): t for t in controller.GetTextures()}
    bufinfo = {int(b.resourceId): b for b in controller.GetBuffers()}
    targets = controller.GetDisassemblyTargets(True)
    target = targets[0] if targets else ''
    hashes = {}
    saved = set()
    events = []

    def shader_hash(pipe, stage):
        sid = int(pipe.GetShader(stage))
        if sid == 0:
            return 0, ''
        if sid not in hashes:
            h = ''
            try:
                refl = pipe.GetShaderReflection(stage)
                obj = pipe.GetComputePipelineObject() if stage == rd.ShaderStage.Compute else pipe.GetGraphicsPipelineObject()
                text = controller.DisassembleShader(obj, refl, target)
                first = text.split('\n', 1)[0]
                if first.startswith('Shader hash'):
                    h = first.split()[-1].strip()
            except Exception:
                pass
            hashes[sid] = h
        return sid, hashes[sid]

    def walk(actions):
        for a in actions:
            if a.children:
                walk(a.children)
            is_draw = bool(a.flags & rd.ActionFlags.Drawcall)
            is_cs = bool(a.flags & rd.ActionFlags.Dispatch)
            if not (is_draw or is_cs):
                continue
            controller.SetFrameEvent(a.eventId, True)
            pipe = controller.GetPipelineState()
            if is_cs:
                cs, h = shader_hash(pipe, rd.ShaderStage.Compute)
                role = ROLES.get(h, '')
                if role:
                    events.append((a.eventId, role, 0, 0, cs, used_resources(pipe, rd.ShaderStage.Compute)))
                continue
            vs = int(pipe.GetShader(rd.ShaderStage.Vertex))
            ps, h = shader_hash(pipe, rd.ShaderStage.Pixel)
            res = used_resources(pipe, rd.ShaderStage.Pixel)
            role = ROLES.get(h, '')
            if not role:  # fallback for the composite: 6 textures, one of them the 256x32 DoF curve
                sizes = [(texinfo[int(r)].width, texinfo[int(r)].height) for r, e in res if int(r) in texinfo]
                if len(res) == 6 and (256, 32) in sizes:
                    role = 'composite?'
            if role:
                events.append((a.eventId, role, vs, ps, 0, res))

    walk(controller.GetRootActions())

    # tex_x_color (PS 559) is everywhere (UI, copies): keep only the ones between the first post pass and the gamma pass
    post = [e for e in events if e[1] not in ('tex_x_color',)]
    first_post = min([e[0] for e in post if e[1] in ('lum_dot', 'blur', 'bright_or_down', 'composite', 'composite?')] or [0])
    last = max([e[0] for e in events if e[1] == 'xenia_gamma_table'] or [1 << 30])
    sel = [e for e in events if e[1] != 'tex_x_color' or (first_post - 400 <= e[0] <= last)]

    with open(os.path.join(OUT, 'found.txt'), 'w') as f:
        for eid, role, vs, ps, cs, res in sel:
            names = []
            for r, el in res:
                t = texinfo.get(int(r))
                b = bufinfo.get(int(r))
                names.append('#%d[%d] %s' % (int(r), el, ('%dx%d %s' % (t.width, t.height, t.format.Name())) if t
                                             else ('buffer %d bytes' % b.length if b else '?')))
            f.write('%d\t%s\tVS %d\tPS %d\tCS %d\t%s\n' % (eid, role, vs, ps, cs, ', '.join(names)))

    for eid, role, vs, ps, cs, res in sel:
        if role.rstrip('?') not in FULL and role not in FULL:
            continue
        controller.SetFrameEvent(eid, True)
        pipe = controller.GetPipelineState()
        stages = ((rd.ShaderStage.Compute, 'cs'),) if cs else ((rd.ShaderStage.Vertex, 'vs'), (rd.ShaderStage.Pixel, 'ps'))
        dec = ['EID %d role %s' % (eid, role)]
        for stage, sname in stages:
            refl = pipe.GetShaderReflection(stage)
            if refl is None:
                continue
            for i, block in enumerate(refl.constantBlocks):
                try:
                    data, rid, off = cb_bytes(controller, pipe, stage, i, block)
                except Exception as e:
                    dec.append('%s cb%d (%s): %s' % (sname, i, block.name, e))
                    continue
                if data is None:
                    continue
                decl = getattr(block, 'byteSize', 0) or (len(data) - RAW_EXTRA)
                base = os.path.join(OUT, '%d_%s_cb%d' % (eid, sname, i))
                with open(base + '.bin', 'wb') as f:
                    f.write(data[:decl])
                with open(base + '_raw.bin', 'wb') as f:
                    f.write(data)
                with open(base + '.txt', 'w') as f:
                    f.write('%s (buffer %d, offset %d, declared %d bytes)\n' % (block.name, int(rid), off, decl))
                    for r, w, fl in rows(data, decl // 16):
                        f.write('c%d\t%08X %08X %08X %08X\t%g %g %g %g\n' % ((r,) + w + fl))
                name = block.name
                if 'float' in name and sname != 'vs':
                    packed = decl // 16 != 256
                    dec.append('%s %s: %d vec4 (%s)' % (sname, name, decl // 16,
                                                         'PACKED: K<n> = n-th used Xbox constant, ascending' if packed else 'c<n> = CB[n]'))
                    for r, w, fl in rows(data, decl // 16):
                        if packed or any(w):
                            dec.append('  %s%d = %.7g %.7g %.7g %.7g' % ('K' if packed else 'c', r, fl[0], fl[1], fl[2], fl[3]))
                if 'fetch' in name and sname != 'vs':
                    dw = struct.unpack_from('<%dI' % (min(decl, 768) // 4), data, 0)
                    for n in range(8):
                        dec.append('  ' + decode_fetch(dw, n))
                if 'system' in name:
                    sc = rows(data, decl // 16)
                    get = lambda r: sc[r][1] if r < len(sc) else (0, 0, 0, 0)
                    getf = lambda r: sc[r][2] if r < len(sc) else (0, 0, 0, 0)
                    dec.append('  system c0 flags %08X  c11 texture signs %08X %08X (2 bits/component, 8 bits/binding; 3 = gamma)'
                               % (get(0)[0], get(11)[0], get(11)[1]))
                    dec.append('  c15 colour exp bias (output multiplier) RT0..3: %s' % ' '.join('%g' % x for x in getf(15)))
                    dec.append('  c20 RT formats/flags: %s -> RT0 %s' % (' '.join('%08X' % x for x in get(20)),
                                                                        RTFMT.get(get(20)[0] & 15, '?')))
                    dec.append('  c21 clamp: %s' % ' '.join('%g' % x for x in getf(21)))
                if 'descriptor' in name:
                    dw = struct.unpack_from('<%dI' % (min(decl, 256) // 4), data, 0)
                    dec.append('  descriptor indices (dwords): %s' % ' '.join(str(x) for x in dw))
                    if role.startswith('composite'):
                        # slots as read by PS 1776: tf1 dw2/3, tf5 dw5/6, tf3 dw8/9, tf4 dw11/12, tf2 dw14/15, tf0 dw17/18
                        for tf, k in ((1, 2), (5, 5), (3, 8), (4, 11), (2, 14), (0, 17)):
                            if k + 1 < len(dw):
                                dec.append('  composite tf%d -> T0[%d] (or T0[%d] for the signed view)' % (tf, dw[k], dw[k + 1]))
        lines = []
        for r, el in res:
            key = int(r)
            t = texinfo.get(key)
            if t is None:
                b = bufinfo.get(key)
                lines.append('%d\t[%d]\tbuffer %s' % (key, el, b.length if b else '?'))
                if role == 'xenia_gamma_table' and b is not None:
                    raw = controller.GetBufferData(r, 0, 0)
                    with open(os.path.join(OUT, 'gamma_ramp.bin'), 'wb') as f:
                        f.write(raw)
                    with open(os.path.join(OUT, 'gamma_ramp.txt'), 'w') as f:
                        f.write('# entry: as R10G10B10A2 (CS 479 reads red from .z, green from .y, blue from .x)\n')
                        for i in range(min(len(raw) // 4, 1024)):
                            v = struct.unpack_from('<I', raw, 4 * i)[0]
                            x, y, z = v & 1023, (v >> 10) & 1023, (v >> 20) & 1023
                            f.write('%d\tR %.4f G %.4f B %.4f\traw %08X\n' % (i, z / 1023.0, y / 1023.0, x / 1023.0, v))
                continue
            fmt = t.format.Name()
            px = ''
            if t.width * t.height <= 64 * 64 or t.height <= 2:
                px = 'pixel(0,0) %s | centre %s' % (pick(controller, r, 0, 0), pick(controller, r, t.width // 2, t.height // 2))
            else:
                px = 'centre %s | (w/4,h/4) %s' % (pick(controller, r, t.width // 2, t.height // 2), pick(controller, r, t.width // 4, t.height // 4))
            lines.append('%d\t[%d]\t%dx%d %s\t%s' % (key, el, t.width, t.height, fmt, px))
            if (t.width, t.height) == (256, 32):
                try:
                    d = tex_data(controller, r)
                    with open(os.path.join(OUT, 'lut_%d.txt' % key), 'w') as f:
                        for i in range(256):
                            f.write('%d\t%s\n' % (i, ' '.join(str(d[4 * i + c]) for c in range(4))))
                except Exception as e:
                    lines.append('lut read failed: %s' % e)
            if key not in saved and t.width <= MAX_SAVE_SIDE and t.height <= MAX_SAVE_SIDE:
                saved.add(key)
                isfloat = any(s in fmt for s in FLOAT_FORMATS)
                for ftype, ext in ((rd.FileType.PNG, 'png'),) + (((rd.FileType.EXR, 'exr'),) if isfloat else ()):
                    ts = rd.TextureSave()
                    ts.resourceId = r
                    ts.destType = ftype
                    ts.alpha = rd.AlphaMapping.Preserve
                    try:
                        controller.SaveTexture(ts, os.path.join(OUT, 'tex', '%d.%s' % (key, ext)))
                    except Exception as e:
                        lines.append('save %d.%s failed: %s' % (key, ext, e))
        with open(os.path.join(OUT, '%d_textures.txt' % eid), 'w') as f:
            f.write('\n'.join(lines))
        with open(os.path.join(OUT, '%d_decoded.txt' % eid), 'w') as f:
            f.write('\n'.join(dec))
        if not cs and role in ('tex_x_color', 'final_scale'):
            try:
                try:
                    postvs = controller.GetPostVSData(0, 0, rd.MeshDataStage.VSOut)
                except TypeError:
                    postvs = controller.GetPostVSData(0, rd.MeshDataStage.VSOut)
                stride = postvs.vertexByteStride
                vl = ['stride %d' % stride]
                if int(postvs.vertexResourceId) != 0 and stride:
                    data = controller.GetBufferData(postvs.vertexResourceId, postvs.vertexByteOffset, stride * 8)
                    for v in range(len(data) // stride):
                        vals = struct.unpack_from('<%df' % (stride // 4), data, v * stride)
                        vl.append('%d\t%s' % (v, ' '.join('%.5f' % x for x in vals)))
                with open(os.path.join(OUT, '%d_vsout.txt' % eid), 'w') as f:
                    f.write('\n'.join(vl))
            except Exception as e:
                with open(os.path.join(OUT, '%d_vsout.txt' % eid), 'w') as f:
                    f.write('post-VS failed: %s' % e)
    print('done: %d events, written to %s' % (len(sel), OUT))


ctx.Replay().BlockInvoke(run)
