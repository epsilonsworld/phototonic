#!/usr/bin/env python3
"""Makes the EPM self-test drawer (no personal photos): python3 mkselftest.py <outdir> <sample.heic> <ham.iff>"""
import sys, os, shutil, io
import numpy as np
from PIL import Image
import piexif
out, heic, iff = sys.argv[1:4]
os.makedirs(os.path.join(out, 'Sub'), exist_ok=True)
def solid(name, rgb):
    Image.new('RGB', (64, 48), rgb).save(os.path.join(out, name))
solid('red.png', (220, 20, 20)); solid('blue.png', (20, 40, 220)); solid('green.png', (30, 200, 40))
solid('dark.png', (8, 8, 10)); solid('bright.png', (250, 250, 248)); solid('gray.png', (128, 128, 128))
Image.new('RGB', (64, 48), (200, 160, 20)).save(os.path.join(out, 'Sub', 'sub.png'))
# a "photo": smooth gradient with some structure
w, h = 640, 480
x = np.linspace(0, 1, w)[None, :]; y = np.linspace(0, 1, h)[:, None]
img = np.zeros((h, w, 3), np.uint8)
img[..., 0] = (255 * x).astype(np.uint8).repeat(h, 0)
img[..., 1] = (255 * y).astype(np.uint8).repeat(w, 1)
img[..., 2] = (128 + 100 * np.sin(20 * x) * np.cos(15 * y)).astype(np.uint8)
photo = Image.fromarray(img)
thumb = io.BytesIO(); photo.resize((160, 120)).save(thumb, 'JPEG', quality=80)
exif = {'0th': {piexif.ImageIFD.Make: b'EPM', piexif.ImageIFD.Model: b'EPMTestCam', piexif.ImageIFD.Orientation: 1},
        'Exif': {piexif.ExifIFD.DateTimeOriginal: b'2024:05:06 07:08:09'},
        '1st': {piexif.ImageIFD.JPEGInterchangeFormat: 0, piexif.ImageIFD.JPEGInterchangeFormatLength: 0},
        'thumbnail': thumb.getvalue()}
photo.save(os.path.join(out, 'photo.jpg'), 'JPEG', quality=90, exif=piexif.dump(exif))
# duplicates: two identical files of a different picture
dup = Image.fromarray(np.ascontiguousarray(img[::-1, ::-1]))
dup.save(os.path.join(out, 'dupA.jpg'), 'JPEG', quality=85)
shutil.copy(os.path.join(out, 'dupA.jpg'), os.path.join(out, 'dupB.jpg'))
# animated GIF, 3 frames
frames = [Image.new('RGB', (80, 60), c) for c in ((255, 0, 0), (0, 255, 0), (0, 0, 255))]
frames[0].save(os.path.join(out, 'anim.gif'), save_all=True, append_images=frames[1:], duration=300, loop=0)
photo.save(os.path.join(out, 'pic.bmp'))
photo.save(os.path.join(out, 'pic.tif'), compression='tiff_lzw')
photo.save(os.path.join(out, 'pic.webp'), quality=80)
shutil.copy(heic, os.path.join(out, 'sample.heic'))
shutil.copy(iff, os.path.join(out, 'ham.iff'))
print(sorted(os.listdir(out)))
