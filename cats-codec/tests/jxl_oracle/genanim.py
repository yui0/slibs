import ctypes as C, gen
from gen import L,BI,PF
def enc_anim(frames,w,h,lossless,dist=1.0,opts={}):
    e=C.c_void_p(L.JxlEncoderCreate(None))
    bi=BI(); L.JxlEncoderInitBasicInfo(C.byref(bi))
    bi.xsize=w; bi.ysize=h; bi.bits=8; bi.ncolor=3; bi.nextra=0
    bi.uses_original_profile=1 if lossless else 0
    bi.have_animation=1; bi.tpsn=10; bi.tpsd=1; bi.loops=0
    assert L.JxlEncoderSetBasicInfo(e,C.byref(bi))==0
    ce=(C.c_uint8*256)(); L.JxlColorEncodingSetToSRGB(ce,0)
    assert L.JxlEncoderSetColorEncoding(e,ce)==0
    fs=C.c_void_p(L.JxlEncoderFrameSettingsCreate(e,None))
    if lossless: L.JxlEncoderSetFrameLossless(fs,1)
    else: L.JxlEncoderSetFrameDistance(fs,C.c_float(dist))
    for k,v in opts.items(): L.JxlEncoderFrameSettingsSetOption(fs,k,v)
    pf=PF(3,2,0,0)
    for px in frames:
        assert L.JxlEncoderAddImageFrame(fs,C.byref(pf),px,len(px))==0
    L.JxlEncoderCloseInput(e)
    out=bytearray(); buf=(C.c_uint8*65536)()
    while True:
        p=C.cast(buf,C.POINTER(C.c_uint8)); avail=C.c_size_t(65536)
        st=L.JxlEncoderProcessOutput(e,C.pointer(p),C.byref(avail))
        out+=bytes(buf[:65536-avail.value])
        if st==0: break
        assert st==2,st
    return bytes(out)
if __name__=="__main__":
    w,h=96,64
    fr=[gen.make_image('photo',w,h,3,seed=s) for s in (1,2,3)]
    open('al/an_lossy.jxl','wb').write(enc_anim(fr,w,h,False,1.0))
    open('al/an_lossless.jxl','wb').write(enc_anim(fr,w,h,True))
