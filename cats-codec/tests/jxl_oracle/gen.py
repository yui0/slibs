import ctypes as C, sys, random, math
L=C.CDLL("libjxl.so.0.11")
class BI(C.Structure):
    _fields_=[("have_container",C.c_int),("xsize",C.c_uint32),("ysize",C.c_uint32),("bits",C.c_uint32),("exp",C.c_uint32),
      ("intensity_target",C.c_float),("min_nits",C.c_float),("rel",C.c_int),("linear_below",C.c_float),
      ("uses_original_profile",C.c_int),("have_preview",C.c_int),("have_animation",C.c_int),("orientation",C.c_int),
      ("ncolor",C.c_uint32),("nextra",C.c_uint32),("alpha_bits",C.c_uint32),("alpha_exp",C.c_uint32),("alpha_premul",C.c_int),
      ("pw",C.c_uint32),("ph",C.c_uint32),("tpsn",C.c_uint32),("tpsd",C.c_uint32),("loops",C.c_uint32),("timecodes",C.c_int),
      ("ixs",C.c_uint32),("iys",C.c_uint32),("pad",C.c_uint8*100)]
class PF(C.Structure): _fields_=[("n",C.c_uint32),("t",C.c_int),("e",C.c_int),("a",C.c_size_t)]
L.JxlEncoderCreate.restype=C.c_void_p
L.JxlEncoderFrameSettingsCreate.restype=C.c_void_p
def make_image(kind,w,h,ch,seed=1):
    r=random.Random(seed); px=bytearray(w*h*ch)
    for y in range(h):
        for x in range(w):
            for c in range(ch):
                if kind=='grad': v=(x*255//max(w-1,1)+c*40+y)&255
                elif kind=='noise': v=r.randrange(256)
                elif kind=='photo':
                    v=int(128+60*math.sin(x/9.0+c)+50*math.cos(y/7.0-c*2)+r.randrange(-6,7)); v=max(0,min(255,v))
                elif kind=='flat': v=[200,10,99,255][c]
                elif kind=='pal': v=((x//7+y//5)%5)*50+c*3
                else: v=0
                if ch==4 and c==3 and kind!='flat': v=(x*3+y*2)&255
                px[(y*w+x)*ch+c]=v
    return bytes(px)
def encode(px,w,h,ch,opts,lossless=True,dist=None):
    e=C.c_void_p(L.JxlEncoderCreate(None))
    bi=BI(); L.JxlEncoderInitBasicInfo(C.byref(bi))
    bi.xsize=w; bi.ysize=h; bi.bits=8; bi.exp=0
    bi.ncolor=1 if ch in(1,2) else 3
    bi.nextra=1 if ch in(2,4) else 0
    bi.alpha_bits=8 if bi.nextra else 0
    bi.uses_original_profile=1 if lossless else 0
    assert L.JxlEncoderSetBasicInfo(e,C.byref(bi))==0
    ce=(C.c_uint8*256)(); L.JxlColorEncodingSetToSRGB(ce,1 if bi.ncolor==1 else 0)
    assert L.JxlEncoderSetColorEncoding(e,ce)==0
    fs=C.c_void_p(L.JxlEncoderFrameSettingsCreate(e,None))
    if lossless: assert L.JxlEncoderSetFrameLossless(fs,1)==0
    else: L.JxlEncoderSetFrameDistance(fs,C.c_float(dist or 1.0))
    for k,v in opts.items(): 
        r=L.JxlEncoderFrameSettingsSetOption(fs,k,v); assert r==0,(k,v,r)
    pf=PF(ch,2,0,0)
    assert L.JxlEncoderAddImageFrame(fs,C.byref(pf),px,len(px))==0
    L.JxlEncoderCloseInput(e)
    out=bytearray(); buf=(C.c_uint8*65536)()
    while True:
        p=C.cast(buf,C.POINTER(C.c_uint8)); avail=C.c_size_t(65536)
        pp=C.pointer(p)
        st=L.JxlEncoderProcessOutput(e,pp,C.byref(avail))
        out+=bytes(buf[:65536-avail.value])
        if st==0: break
        assert st==2,st
    L.JxlEncoderDestroy(e)
    return bytes(out)
if __name__=="__main__":
    kind,w,h,ch=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]); name=sys.argv[5]
    opts={}
    for a in sys.argv[6:]:
        k,v=a.split('='); opts[int(k)]=int(v)
    px=make_image(kind,w,h,ch)
    open(name+'.jxl','wb').write(encode(px,w,h,ch,opts))
    # reference RGBA
    rgba=bytearray()
    for i in range(w*h):
        if ch==1: g=px[i]; rgba+=bytes([g,g,g,255])
        elif ch==2: g=px[i*2]; rgba+=bytes([g,g,g,px[i*2+1]])
        elif ch==3: rgba+=bytes(px[i*3:i*3+3])+b'\xff'
        else: rgba+=px[i*4:i*4+4]
    open(name+'.rgba','wb').write(bytes(rgba))
