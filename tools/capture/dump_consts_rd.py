# RenderDoc: dump every constant buffer and texture of chosen draws (the smoke).
# Run in qrenderdoc with the capture open: Window -> Python Shell -> Run Script (this file).
# Writes dp_consts_dump\<EID>_<stage>_cb<N>.bin (raw bytes) and .txt (as floats and hex), plus <EID>_textures.txt and tex\*.png.
import os
import struct
import renderdoc as rd

EIDS = [889, 977, 3053, 3171]  # the smoke: mask draws and the visible draws of dp1.rdc

ctx = pyrenderdoc
OUT = os.path.join(os.path.dirname(ctx.GetCaptureFilename()), 'dp_consts_dump')


def run(controller):
    os.makedirs(os.path.join(OUT, 'tex'), exist_ok=True)
    texinfo = {int(t.resourceId): t for t in controller.GetTextures()}
    report = []
    for eid in EIDS:
        controller.SetFrameEvent(eid, True)
        pipe = controller.GetPipelineState()
        for stage, sname in ((rd.ShaderStage.Vertex, 'vs'), (rd.ShaderStage.Pixel, 'ps')):
            refl = pipe.GetShaderReflection(stage)
            if refl is None:
                continue
            for i, block in enumerate(refl.constantBlocks):
                rid, off, size = None, 0, 0
                try:  # RenderDoc 1.30 and later
                    d = pipe.GetConstantBlock(stage, i, 0).descriptor
                    rid, off, size = d.resource, d.byteOffset, d.byteSize
                except Exception:
                    try:
                        b = pipe.GetConstantBlock(stage, i, 0)
                        rid, off, size = b.resourceId, b.byteOffset, b.byteSize
                    except Exception as e:
                        report.append('%d %s cb%d (%s): %s' % (eid, sname, i, block.name, e))
                        continue
                if rid is None or int(rid) == 0:
                    report.append('%d %s cb%d (%s): no buffer' % (eid, sname, i, block.name))
                    continue
                size = min(size if size else 65536, 65536)
                data = controller.GetBufferData(rid, off, size)
                base = os.path.join(OUT, '%d_%s_cb%d' % (eid, sname, i))
                with open(base + '.bin', 'wb') as f:
                    f.write(data)
                with open(base + '.txt', 'w') as f:
                    f.write('%s (buffer %d, offset %d, %d bytes)\n' % (block.name, int(rid), off, len(data)))
                    for r in range(len(data) // 16):
                        w = struct.unpack_from('<4I', data, r * 16)
                        fl = struct.unpack_from('<4f', data, r * 16)
                        f.write('c%d\t%08X %08X %08X %08X\t%g %g %g %g\n' % ((r,) + w + fl))
                report.append('%d %s cb%d %s: %d bytes' % (eid, sname, i, block.name, len(data)))
        lines = []
        try:
            used = pipe.GetReadOnlyResources(rd.ShaderStage.Pixel, True)
            for u in used:
                rid = u.descriptor.resource
                if int(rid) == 0:
                    continue
                t = texinfo.get(int(rid))
                lines.append('%d\t%s' % (int(rid), '%dx%d %s' % (t.width, t.height, t.format.Name()) if t else '?'))
                if t and t.width <= 2560 and t.height <= 2560:
                    ts = rd.TextureSave()
                    ts.resourceId = rid
                    ts.destType = rd.FileType.PNG
                    ts.alpha = rd.AlphaMapping.Preserve
                    controller.SaveTexture(ts, os.path.join(OUT, 'tex', '%d.png' % int(rid)))
        except Exception as e:
            lines.append('error: %s' % e)
        with open(os.path.join(OUT, '%d_textures.txt' % eid), 'w') as f:
            f.write('\n'.join(lines))
    with open(os.path.join(OUT, 'report.txt'), 'w') as f:
        f.write('\n'.join(report))
    print('done: %s' % OUT)


ctx.Replay().BlockInvoke(run)
