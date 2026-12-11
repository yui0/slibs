import ctypes as C,sys
from gen import L,BI,PF
L.JxlDecoderCreate.restype=C.c_void_p
def decode(path,fmt=2):
    data=open(path,'rb').read()
    d=C.c_void_p(L.JxlDecoderCreate(None))
    L.JxlDecoderSubscribeEvents(d,0x40|0x1000)
    buf=C.create_string_buffer(data,len(data)); L.JxlDecoderSetInput(d,buf,len(data)); L.JxlDecoderCloseInput(d)
    bi=BI(); pf=PF(4,fmt,0,0); out=None
    while True:
        st=L.JxlDecoderProcessInput(d)
        if st==0x40: L.JxlDecoderGetBasicInfo(d,C.byref(bi))
        elif st==5:
            sz=C.c_size_t(); L.JxlDecoderImageOutBufferSize(d,C.byref(pf),C.byref(sz)); out=C.create_string_buffer(sz.value); L.JxlDecoderSetImageOutBuffer(d,C.byref(pf),out,sz.value)
        elif st in (0x1000,): pass
        elif st==0: break
        else: raise Exception('status %d'%st)
    return bi.xsize,bi.ysize,bytes(out)
if __name__=="__main__":
    w,h,o=decode(sys.argv[1]); open(sys.argv[2],'wb').write(o); print(w,h)
