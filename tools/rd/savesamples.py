# Run inside qrenderdoc. RD_IN, RD_EVENT, RD_TEX (resource id number), RD_OUT png path prefix: saves every MSAA
# sample of the texture at the event as <prefix>_s<n>.png (log in <prefix>.txt).
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
log = open(out + '.txt', 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    want = int(os.environ['RD_TEX'])
    tex = [t for t in ctl.GetTextures() if int(t.resourceId) == want][0]
    ctl.SetFrameEvent(int(os.environ['RD_EVENT']), True)
    for s in range(max(tex.msSamp, 1)):
        ts = rd.TextureSave(); ts.resourceId = tex.resourceId; ts.destType = rd.FileType.PNG
        ts.alpha = rd.AlphaMapping.Discard; ts.sample.sampleIndex = s
        log.write('sample %d %s\n' % (s, ctl.SaveTexture(ts, '%s_s%d.png' % (out, s))))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
