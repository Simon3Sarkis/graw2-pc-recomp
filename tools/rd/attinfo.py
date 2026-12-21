# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENTS: output target formats of the bound pipeline.
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    for eid in [int(x) for x in os.environ['RD_EVENTS'].split(',')]:
        ctl.SetFrameEvent(eid, True)
        ps = ctl.GetPipelineState()
        log.write('=== ev %d\n' % eid)
        for i, o in enumerate(ps.GetOutputTargets()):
            log.write('  out %d fmt %s res %s\n' % (i, o.format.Name(), o.resource))
        d = ps.GetDepthTarget()
        log.write('  depth fmt %s res %s\n' % (d.format.Name(), d.resource))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
