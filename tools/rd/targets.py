# List the disassembly targets qrenderdoc offers for the pixel shader at RD_EVENT.
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
log = open(out, 'w')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    ctl.SetFrameEvent(int(os.environ.get('RD_EVENT', '11687')), True)
    log.write(repr(ctl.GetDisassemblyTargets(True)) + '\n')
    log.write(repr(ctl.GetDisassemblyTargets(False)) + '\n')
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
