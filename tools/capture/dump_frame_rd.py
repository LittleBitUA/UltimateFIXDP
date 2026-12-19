# RenderDoc: dump a whole frame for offline reading.
# Run in qrenderdoc with the capture open: Window -> Python Shell -> Run Script (this file).
# Writes into OUT (next to the capture by default):
#   draws.txt        every draw/dispatch/copy in order: EID, name, VS/PS ids, the textures it reads
#   shaders\<id>.txt the disassembly of every shader used, once
#   tex\<id>.png     every texture read by a draw, once (up to MAX_SIDE on a side)
#   textures.txt     id, size, format, name of every texture in the capture
import os
import renderdoc as rd

MAX_SIDE = 2560
MAX_PNG = 600

ctx = pyrenderdoc
OUT = os.path.join(os.path.dirname(ctx.GetCaptureFilename()), 'dp_frame_dump')


def run(controller):
    os.makedirs(os.path.join(OUT, 'shaders'), exist_ok=True)
    os.makedirs(os.path.join(OUT, 'tex'), exist_ok=True)
    texinfo = {}
    with open(os.path.join(OUT, 'textures.txt'), 'w') as f:
        for t in controller.GetTextures():
            name = ctx.GetResourceName(t.resourceId)
            texinfo[int(t.resourceId)] = t
            f.write('%d\t%dx%d\t%s\tmips %d\t%s\n' % (int(t.resourceId), t.width, t.height, t.format.Name(), t.mips, name))

    targets = controller.GetDisassemblyTargets(True)
    target = targets[0] if targets else ''
    seen_shaders = set()
    saved = set()
    png_count = [0]

    def save_tex(rid):
        key = int(rid)
        if key in saved or key not in texinfo or png_count[0] >= MAX_PNG:
            return
        saved.add(key)
        t = texinfo[key]
        if t.width > MAX_SIDE or t.height > MAX_SIDE:
            return
        ts = rd.TextureSave()
        ts.resourceId = rid
        ts.destType = rd.FileType.PNG
        ts.mip = 0
        ts.alpha = rd.AlphaMapping.Preserve
        try:
            controller.SaveTexture(ts, os.path.join(OUT, 'tex', '%d.png' % key))
            png_count[0] += 1
        except Exception as e:
            pass

    def shader_text(pipe, stage):
        sid = pipe.GetShader(stage)
        key = int(sid)
        if key == 0:
            return 0
        if key not in seen_shaders:
            seen_shaders.add(key)
            try:
                refl = pipe.GetShaderReflection(stage)
                obj = pipe.GetGraphicsPipelineObject() if stage != rd.ShaderStage.Compute else pipe.GetComputePipelineObject()
                text = controller.DisassembleShader(obj, refl, target)
            except Exception as e:
                text = 'disassembly failed: %s' % e
            with open(os.path.join(OUT, 'shaders', '%d.txt' % key), 'w') as f:
                f.write(text)
        return key

    def used_textures(pipe, stage):
        out = []
        try:  # RenderDoc 1.30 and later
            for u in pipe.GetReadOnlyResources(stage, True):
                rid = u.descriptor.resource
                if int(rid) != 0:
                    out.append(rid)
        except Exception:
            try:  # older API
                for arr in pipe.GetReadOnlyResources(stage):
                    for b in arr.resources:
                        if int(b.resourceId) != 0:
                            out.append(b.resourceId)
            except Exception:
                pass
        return out

    lines = []

    def walk(actions):
        for a in actions:
            if a.children:
                walk(a.children)
            flags = a.flags
            is_work = (flags & rd.ActionFlags.Drawcall) or (flags & rd.ActionFlags.Dispatch) or (flags & rd.ActionFlags.Copy) or (flags & rd.ActionFlags.Resolve)
            if not is_work:
                continue
            controller.SetFrameEvent(a.eventId, True)
            pipe = controller.GetPipelineState()
            name = a.GetName(controller.GetStructuredFile())
            if flags & rd.ActionFlags.Dispatch:
                cs = shader_text(pipe, rd.ShaderStage.Compute)
                tex = used_textures(pipe, rd.ShaderStage.Compute)
                lines.append('%d\t%s\tCS %d\ttex %s' % (a.eventId, name, cs, ' '.join(str(int(t)) for t in tex)))
            elif flags & rd.ActionFlags.Drawcall:
                vs = shader_text(pipe, rd.ShaderStage.Vertex)
                ps = shader_text(pipe, rd.ShaderStage.Pixel)
                tex = used_textures(pipe, rd.ShaderStage.Pixel)
                lines.append('%d\t%s\tVS %d\tPS %d\ttex %s' % (a.eventId, name, vs, ps, ' '.join(str(int(t)) for t in tex)))
                for t in tex:
                    save_tex(t)
            else:
                lines.append('%d\t%s' % (a.eventId, name))

    walk(controller.GetRootActions())
    with open(os.path.join(OUT, 'draws.txt'), 'w') as f:
        f.write('\n'.join(lines))
    print('done: %d actions, %d shaders, %d textures saved to %s' % (len(lines), len(seen_shaders), png_count[0], OUT))


ctx.Replay().BlockInvoke(run)
