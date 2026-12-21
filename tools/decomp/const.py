"""Constants of the game image: python3 -I tools/decomp/const.py <hex address>... -> its bytes as float, double, int"""
import os
import struct
import sys

img = open(os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'out', 'tu4', 'image.bin'), 'rb').read()
for a in sys.argv[1:]:
    o = int(a, 16) - 0x82000000
    b = img[o:o + 8]
    print('%s f %.9g  d %.17g  i %d' % (a.upper(), struct.unpack('>f', b[:4])[0], struct.unpack('>d', b)[0], struct.unpack('>i', b[:4])[0]))
