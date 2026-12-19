# RenderDoc: dump how the Xbox draws the RIVER (Xenia-derived D3D12 capture of Deadly Premonition, the river in view).
# Run in qrenderdoc with the capture open: Window -> Python Shell -> Run Script (this file).
# A river draw = a mesh (not a 2-triangle quad) whose pixel shader reads a 128x128 texture that is not block-compressed
# (the animated wave map the Xbox renders per water object) together with at least two more textures.
# Writes dp_water_dump\ next to the capture:
#   all_draws.txt                 every draw of the frame: EID, indices, VS, PS, textures (to find the river by hand if needed)
#   found.txt                     the draws taken for the river, and the draws that WRITE the 128x128 wave maps
#   <EID>_ps.txt / <EID>_vs.txt   the shaders disassembled
#   <EID>_<stage>_cb<N>.txt       every constant buffer (hex and float per vec4)
#   <EID>_textures.txt            textures read: id, slot, size, format, a few pixels
#   <EID>_vsout.txt               vertex shader outputs of the first vertices (the UVs really used)
#   tex\<id>.png (.exr for float) the textures
import os
import struct
import renderdoc as rd

ctx = pyrenderdoc
OUT = os.path.join(os.path.dirname(ctx.GetCaptureFilename()), 'dp_water_dump')
MAX_HITS = 10
MAX_VERTS = 600
MAX_SAVE_SIDE = 2560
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


def targets_of(pipe):
    out = []
    try:
        for t in pipe.GetOutputTargets():
            try:
                rid = t.resource
            except Exception:
                rid = t.resourceId
            if int(rid) != 0:
                out.append(rid)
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
        decl = min(size if size else 4096, 4096)
    return controller.GetBufferData(rid, off, decl), rid, off


def pick(controller, rid, x, y):
    try:
        v = controller.PickPixel(rid, x, y, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
    except Exception:
        try:
            v = controller.PickPixel(rid, x, y, 0, 0, 0)
        except Exception as e:
            return 'pick failed: %s' % e
    return ' '.join('%.5g' % f for f in list(v.floatValue)[:4])


def is_block(fmt):
    return 'BC' in fmt or 'DXT' in fmt


def run(controller):
    os.makedirs(os.path.join(OUT, 'tex'), exist_ok=True)
    texinfo = {int(t.resourceId): t for t in controller.GetTextures()}
    dis_targets = controller.GetDisassemblyTargets(True)
    dis_target = dis_targets[0] if dis_targets else ''
    saved = set()
    hits = []
    writers = []
    all_lines = []

    def describe(res):
        names = []
        for r, el in res:
            t = texinfo.get(int(r))
            names.append('#%d[%d] %s' % (int(r), el, ('%dx%d %s' % (t.width, t.height, t.format.Name())) if t else 'buffer'))
        return ', '.join(names)

    def walk(actions):
        for a in actions:
            if a.children:
                walk(a.children)
            if not (a.flags & rd.ActionFlags.Drawcall):
                continue
            controller.SetFrameEvent(a.eventId, True)
            pipe = controller.GetPipelineState()
            vs = int(pipe.GetShader(rd.ShaderStage.Vertex))
            ps = int(pipe.GetShader(rd.ShaderStage.Pixel))
            res = used_resources(pipe, rd.ShaderStage.Pixel)
            rts = []
            for rid in targets_of(pipe):
                t = texinfo.get(int(rid))
                if t:
                    rts.append('#%d %dx%d %s' % (int(rid), t.width, t.height, t.format.Name()))
                    if t.width == 128 and t.height == 128:
                        writers.append((a.eventId, a.numIndices, vs, ps, res))
            all_lines.append('%d\tidx %d\tVS %d\tPS %d\trt %s\t%s' % (a.eventId, a.numIndices, vs, ps, '; '.join(rts), describe(res)))
            waves = 0
            for r, el in res:
                t = texinfo.get(int(r))
                if t and t.width == 128 and t.height == 128 and not is_block(t.format.Name()):
                    waves += 1
            if waves and len(res) >= 3 and a.numIndices >= 60:
                hits.append((a.eventId, a.numIndices, vs, ps, res))

    walk(controller.GetRootActions())

    with open(os.path.join(OUT, 'all_draws.txt'), 'w') as f:
        f.write('\n'.join(all_lines))
    # the largest meshes first: the river is hundreds of triangles, a puddle a few
    hits.sort(key=lambda h: -h[1])
    hits = hits[:MAX_HITS]
    writers = writers[:8]
    with open(os.path.join(OUT, 'found.txt'), 'w') as f:
        for eid, n, vs, ps, res in hits:
            f.write('river?\t%d\tidx %d\tVS %d\tPS %d\t%s\n' % (eid, n, vs, ps, describe(res)))
        for eid, n, vs, ps, res in writers:
            f.write('writes a 128x128 target\t%d\tidx %d\tVS %d\tPS %d\t%s\n' % (eid, n, vs, ps, describe(res)))

    def dump(eid, res, with_vsout):
        controller.SetFrameEvent(eid, True)
        pipe = controller.GetPipelineState()
        for stage, sname in ((rd.ShaderStage.Vertex, 'vs'), (rd.ShaderStage.Pixel, 'ps')):
            refl = pipe.GetShaderReflection(stage)
            if refl is None:
                continue
            try:
                text = controller.DisassembleShader(pipe.GetGraphicsPipelineObject(), refl, dis_target)
            except Exception as e:
                text = 'disassembly failed: %s' % e
            with open(os.path.join(OUT, '%d_%s.txt' % (eid, sname)), 'w') as f:
                f.write(text)
            for i, block in enumerate(refl.constantBlocks):
                try:
                    data, rid, off = cb_bytes(controller, pipe, stage, i, block)
                except Exception as e:
                    data = None
                if data is None:
                    continue
                with open(os.path.join(OUT, '%d_%s_cb%d.txt' % (eid, sname, i)), 'w') as f:
                    f.write('%s (buffer %d, offset %d, %d bytes)\n' % (block.name, int(rid), off, len(data)))
                    for r in range(len(data) // 16):
                        w = struct.unpack_from('<4I', data, r * 16)
                        fl = struct.unpack_from('<4f', data, r * 16)
                        if any(w):
                            f.write('%d\t%08X %08X %08X %08X\t%g %g %g %g\n' % ((r,) + w + fl))
        lines = []
        for r, el in res:
            key = int(r)
            t = texinfo.get(key)
            if t is None:
                lines.append('%d\t[%d]\tbuffer' % (key, el))
                continue
            fmt = t.format.Name()
            lines.append('%d\t[%d]\t%dx%d %s mips %d\tcentre %s | (w/4,h/4) %s' % (
                key, el, t.width, t.height, fmt, t.mips, pick(controller, r, t.width // 2, t.height // 2),
                pick(controller, r, t.width // 4, t.height // 4)))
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
        if not with_vsout:
            return
        vl = []
        try:
            refl = pipe.GetShaderReflection(rd.ShaderStage.Vertex)
            try:
                postvs = controller.GetPostVSData(0, 0, rd.MeshDataStage.VSOut)
            except TypeError:
                postvs = controller.GetPostVSData(0, rd.MeshDataStage.VSOut)
            stride = postvs.vertexByteStride
            vl.append('stride %d, indices %d' % (stride, postvs.numIndices))
            if refl is not None:
                for s in refl.outputSignature:
                    vl.append('out %s%d reg %d comps %d' % (s.semanticName, s.semanticIndex, s.regIndex, s.compCount))
            if int(postvs.vertexResourceId) != 0 and stride:
                data = controller.GetBufferData(postvs.vertexResourceId, postvs.vertexByteOffset, stride * MAX_VERTS)
                for v in range(len(data) // stride):
                    vals = struct.unpack_from('<%df' % (stride // 4), data, v * stride)
                    vl.append('%d\t%s' % (v, ' '.join('%.4f' % x for x in vals)))
        except Exception as e:
            vl.append('post-VS failed: %s' % e)
        with open(os.path.join(OUT, '%d_vsout.txt' % eid), 'w') as f:
            f.write('\n'.join(vl))

    for eid, n, vs, ps, res in hits:
        dump(eid, res, True)
    for eid, n, vs, ps, res in writers:
        dump(eid, res, False)
    print('done: %d river candidates, %d wave-map writers, %d draws in all, written to %s' % (len(hits), len(writers), len(all_lines), OUT))


ctx.Replay().BlockInvoke(run)
