# Run inside qrenderdoc. RD_IN, RD_OUT, RD_FROM: for every draw event >= RD_FROM, its output resources,
# pixel shader resource id and the textures it reads (by numeric id), so a pass chain can be read off.
import os
import renderdoc as rd
def _replay_opts():
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; a0 = int(os.environ.get('RD_FROM', '0'))
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n'); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None: raise RuntimeError('OpenCapture: %s' % st)
    texs = {int(t.resourceId): t for t in ctl.GetTextures()}
    acts = []
    def walk(l):
        for a in l:
            acts.append(a)
            if a.children: walk(a.children)
    walk(ctl.GetRootActions())
    for a in acts:
        if a.eventId < a0: continue
        if not a.children:
            pass
        ctl.SetFrameEvent(a.eventId, True)
        ps = ctl.GetPipelineState()
        refl = ps.GetShaderReflection(rd.ShaderStage.Pixel)
        if refl is None: continue
        outs = [int(o) for o in a.outputs if int(o)]
        used = ps.GetReadOnlyResources(rd.ShaderStage.Pixel, True)
        rd_ = []
        for u in used:
            d = u.descriptor
            rid = int(d.resource)
            if rid == 0: continue
            t = texs.get(rid)
            nm = '%d' % rid
            if t: nm += '(%dx%d %s)' % (t.width, t.height, t.format.Name())
            rd_.append(nm)
        w(a.eventId, 'ps', int(refl.resourceId), 'out', ','.join(str(x) for x in outs), 'in', ' '.join(rd_))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
