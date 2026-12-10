"""yuv_rec - decode the goggles' raw YUV picture record 'CTY1' (tools/canvas_tx/odji_canvas_tx.c, option -y) to BGR.
Payload = planar Y (w*h), U (w/cx x h/cy), V (same); cx = record bytes 64..67, cy = bytes 68..71 (canvas-header words 12/13).
BT.601 full range, same as OpenCV's YCrCb conversion (Cr = V, Cb = U). Chroma is upsampled bilinearly."""
import struct
import numpy as np, cv2
M_CTY = 0x31595443  # 'CTY1'

def chroma_factors(rec_head):
    """rec_head = the 84-byte record head (or more) -> (cx, cy); raises OSError for factors the sender never sends."""
    cx, cy = struct.unpack_from('<2I', rec_head, 64)
    if cx != 4 or cy not in (1, 2, 4): raise OSError('bad CTY1 chroma factors %d,%d' % (cx, cy))
    return cx, cy

def yuv_len(w, h, cx, cy):
    return w * h + 2 * (w // cx) * (h // cy)

def yuv_to_bgr(payload, w, h, cx, cy):
    """payload (bytes-like) -> h x w x 3 uint8 BGR; raises OSError if the length does not match the sizes."""
    if w % cx or h % cy or len(payload) != yuv_len(w, h, cx, cy): raise OSError('bad CTY1 payload length %d for %dx%d chroma /%d,/%d' % (len(payload), w, h, cx, cy))
    cw, ch = w // cx, h // cy
    a = np.frombuffer(payload, np.uint8)
    y = a[:w * h].reshape(h, w)
    u = a[w * h:w * h + cw * ch].reshape(ch, cw)
    v = a[w * h + cw * ch:].reshape(ch, cw)
    ycc = np.empty((h, w, 3), np.uint8)
    ycc[:, :, 0] = y
    ycc[:, :, 1] = cv2.resize(v, (w, h), interpolation=cv2.INTER_LINEAR)  # Cr = V
    ycc[:, :, 2] = cv2.resize(u, (w, h), interpolation=cv2.INTER_LINEAR)  # Cb = U
    return cv2.cvtColor(ycc, cv2.COLOR_YCrCb2BGR)
