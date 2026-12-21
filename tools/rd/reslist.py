# Run inside qrenderdoc. RD_IN, RD_OUT: every texture and buffer resource with size/format.
import os
import renderdoc as rd
def _replay_opts():
    o = rd.ReplayOptions()
    v = os.environ.get('RD_GPU', '')
    if v:
        o.forceGPUVendor = getattr(rd.GPUVendor, 'AMD' if v.upper() == 'AMD' else 'nVidia')
    return o
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(_replay_opts(), None)
    if ctl is None: raise RuntimeError('OpenCapture: %s' % st)
    names = {r.resourceId: r.name for r in ctl.GetResources()}
    for t in ctl.GetTextures():
        w('tex', int(t.resourceId), repr(names.get(t.resourceId, '')), '%dx%d' % (t.width, t.height),
          t.format.Name(), 'mips', t.mips, 'arr', t.arraysize, 'ms', t.msSamp, 'depth', t.depth)
    for b in ctl.GetBuffers():
        w('buf', int(b.resourceId), repr(names.get(b.resourceId, '')), b.length)
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
