import ctypes as C,sys,numpy as np
from gen import L,BI,PF
L.JxlDecoderCreate.restype=C.c_void_p
def decode_f(path):
    data=open(path,'rb').read()
    d=C.c_void_p(L.JxlDecoderCreate(None))
    L.JxlDecoderSubscribeEvents(d,0x40|0x1000)
    buf=C.create_string_buffer(data,len(data)); L.JxlDecoderSetInput(d,buf,len(data)); L.JxlDecoderCloseInput(d)
    bi=BI(); pf=PF(4,0,0,0); out=None
    while True:
        st=L.JxlDecoderProcessInput(d)
        if st==0x40: L.JxlDecoderGetBasicInfo(d,C.byref(bi))
        elif st==5:
            sz=C.c_size_t(); L.JxlDecoderImageOutBufferSize(d,C.byref(pf),C.byref(sz)); out=C.create_string_buffer(sz.value); L.JxlDecoderSetImageOutBuffer(d,C.byref(pf),out,sz.value)
        elif st==0x1000: pass
        elif st==0: break
        else: raise Exception('status %d'%st)
    return np.frombuffer(out.raw,dtype=np.float32).reshape(bi.ysize,bi.xsize,4).copy()
INV=np.array([[11.031566901960783,-9.866943921568629,-0.16462299647058826],[-3.254147380392157,4.418770392156863,-0.16462299647058826],[-3.6588512862745097,2.7129230470588235,1.9459282392156863]])
FWD=np.linalg.inv(INV)
bias=0.0037930732552754493
def srgb2lin(v):
    v=np.asarray(v,dtype=np.float64)
    return np.where(v<=0.04045,v/12.92,((v+0.055)/1.055)**2.4)
def to_xyb(rgbf):
    lin=srgb2lin(rgbf[...,:3])
    lms=lin@FWD.T
    cb=np.cbrt(bias)
    l=np.cbrt(lms[...,0]+bias)-cb; m=np.cbrt(lms[...,1]+bias)-cb; s=np.cbrt(lms[...,2]+bias)-cb
    return np.stack([(l-m)/2,(l+m)/2,s],-1)
