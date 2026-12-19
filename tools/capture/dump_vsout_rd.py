# RenderDoc: find the smoke draws by their textures and dump their vertex shader OUTPUT (the UVs the Xbox really uses).
# Works on any capture of the prologue doorway. Run in qrenderdoc: Window -> Python Shell -> Run Script (or paste and Run).
# A smoke draw = its pixel shader reads a 256x128 BC2 texture and a 128x64 BC2 texture.
# Writes dp_vsout_dump\ next to the capture: found.txt (the draws found), <EID>.txt (outputs per vertex), <EID>_indices.txt.
import os
import struct
import renderdoc as rd

MAX_VERTS = 400
ctx = pyrenderdoc
OUT = os.path.join(os.path.dirname(ctx.GetCaptureFilename()), 'dp_vsout_dump')


def used_textures(pipe, stage):
    out = []
    try:
        for u in pipe.GetReadOnlyResources(stage, True):
            if int(u.descriptor.resource) != 0:
                out.append(u.descriptor.resource)
    except Exception:
        try:
            for arr in pipe.GetReadOnlyResources(stage):
                for b in arr.resources:
                    if int(b.resourceId) != 0:
                        out.append(b.resourceId)
        except Exception:
            pass
    return out


def dump_vsout(controller, eid, found):
    controller.SetFrameEvent(eid, True)
    pipe = controller.GetPipelineState()
    refl = pipe.GetShaderReflection(rd.ShaderStage.Vertex)
    try:
        postvs = controller.GetPostVSData(0, 0, rd.MeshDataStage.VSOut)
    except TypeError:
        postvs = controller.GetPostVSData(0, rd.MeshDataStage.VSOut)
    stride = postvs.vertexByteStride
    lines = ['stride %d, indices %d, index stride %d' % (stride, postvs.numIndices, postvs.indexByteStride)]
    if refl is not None:
        for s in refl.outputSignature:
            lines.append('out %s%d reg %d comps %d' % (s.semanticName, s.semanticIndex, s.regIndex, s.compCount))
    if int(postvs.vertexResourceId) == 0 or stride == 0:
        lines.append('no post-VS data')
    else:
        data = controller.GetBufferData(postvs.vertexResourceId, postvs.vertexByteOffset, stride * MAX_VERTS)
        for v in range(len(data) // stride):
            vals = struct.unpack_from('<%df' % (stride // 4), data, v * stride)
            lines.append('%d\t%s' % (v, ' '.join('%.4f' % x for x in vals)))
    idx = []
    if int(postvs.indexResourceId) != 0 and postvs.indexByteStride:
        ib = controller.GetBufferData(postvs.indexResourceId, postvs.indexByteOffset, postvs.indexByteStride * 300)
        fmt = '<H' if postvs.indexByteStride == 2 else '<I'
        for i in range(len(ib) // postvs.indexByteStride):
            idx.append(str(struct.unpack_from(fmt, ib, i * postvs.indexByteStride)[0]))
    with open(os.path.join(OUT, '%d.txt' % eid), 'w') as f:
        f.write(found + '\n' + '\n'.join(lines))
    with open(os.path.join(OUT, '%d_indices.txt' % eid), 'w') as f:
        f.write(' '.join(idx))


def run(controller):
    os.makedirs(OUT, exist_ok=True)
    tex = {int(t.resourceId): t for t in controller.GetTextures()}
    hits = []

    def walk(actions):
        for a in actions:
            if a.children:
                walk(a.children)
            if not (a.flags & rd.ActionFlags.Drawcall):
                continue
            controller.SetFrameEvent(a.eventId, True)
            pipe = controller.GetPipelineState()
            sizes = []
            for rid in used_textures(pipe, rd.ShaderStage.Pixel):
                t = tex.get(int(rid))
                if t:
                    sizes.append((t.width, t.height, t.format.Name(), int(rid)))
            names = ['%dx%d %s #%d' % s for s in sizes]
            has_sheet = any(w == 256 and h == 128 and 'BC2' in f for w, h, f, r in sizes)
            has_mask = any(w == 128 and h == 64 and 'BC2' in f for w, h, f, r in sizes)
            if has_sheet and has_mask:
                hits.append((a.eventId, int(pipe.GetShader(rd.ShaderStage.Vertex)), int(pipe.GetShader(rd.ShaderStage.Pixel)), names))

    walk(controller.GetRootActions())
    with open(os.path.join(OUT, 'found.txt'), 'w') as f:
        for eid, vs, ps, names in hits:
            f.write('%d\tVS %d\tPS %d\t%s\n' % (eid, vs, ps, ', '.join(names)))
    for eid, vs, ps, names in hits:
        dump_vsout(controller, eid, 'EID %d VS %d PS %d textures %s' % (eid, vs, ps, ', '.join(names)))
    print('done: %d smoke draws found, written to %s' % (len(hits), OUT))


ctx.Replay().BlockInvoke(run)
