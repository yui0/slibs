# JPEG XL decoder oracle tests

Compare the cats_jxl.h decoder with the system libjxl 0.11 (ctypes, no headers needed).

- `gen.py`  encode test images with libjxl (`make_image`, `encode`)
- `genanim.py` animated test files
- `orc.py`  decode with libjxl to RGBA8 (`python3 orc.py in.jxl out.ref`)
- `cmpf.c`  decode with cats_jxl.h and compare against a `.ref` file
  (`gcc -O2 -DCJD_VD_DEBUG -I../../include cmpf.c -o cmpf -lm`)
- `runall.sh` run `cmpf` over many files (`LIM=n` prints files whose max error exceeds n)

Expected: mean error about 0.2 (rounding), max error a few levels.
