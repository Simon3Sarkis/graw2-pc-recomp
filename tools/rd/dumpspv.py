# Dump the pixel shader's SPIR-V binary (or whatever bytes RenderDoc holds for the shader resource) at RD_EVENT.
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
log = open(out + '.txt', 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    ctl.SetFrameEvent(int(os.environ.get('RD_EVENT', '11687')), True)
    ps = ctl.GetPipelineState()
    refl = ps.GetShaderReflection(rd.ShaderStage.Pixel)
    rid = refl.resourceId
    log.write('rid %s\n' % rid)
    for r in ctl.GetResources():
        if r.resourceId == rid:
            log.write('res %s\n' % (r.name,))
    try:
        data = ctl.GetBufferData(rid, 0, 400000)
        log.write('got %d bytes\n' % len(data))
        open(out, 'wb').write(bytes(data))
    except Exception as e:
        log.write('GetBufferData failed %r\n' % (e,))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
