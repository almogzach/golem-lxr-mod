#!/usr/bin/env python3
"""GOLEM 2 screensaver preview: runs ./preview for each scene and writes OLED-looking GIFs to ./out.
SPDX-License-Identifier: GPL-3.0-only"""
import os, subprocess, sys
from PIL import Image, ImageDraw
W, H, S = 100, 16, 6          # screen pixels, scale
GAP = S                       # dark gap between the OLED's 5 x 8 character cells
ON, OFF, BG = (255, 214, 90), (34, 28, 12), (10, 10, 12)   # amber OLED look (colour is a guess)
here = os.path.dirname(os.path.abspath(__file__)); out = os.path.join(here, 'out'); os.makedirs(out, exist_ok=True)
for scene in sys.argv[1:] or ['golem', 'idle', 'meter', 'all']:
    raw = subprocess.run([os.path.join(here, 'preview'), scene], capture_output=True, check=True).stdout
    n = len(raw) // (W*H); frames = []
    pad = 3*S
    for f in range(n):
        im = Image.new('P', (W*S + 19*GAP + 2*pad, H*S + GAP + 2*pad)); im.putpalette(list(BG + OFF + ON) + [0]*(253*3))
        d = ImageDraw.Draw(im); base = f*W*H
        for y in range(H):
            for x in range(W):
                c = 2 if raw[base + y*W + x] else 1
                # the real panel: 5 x 8 pixel cells with a dark gap (about one pixel) between them
                gx = pad + x*S + (x // 5) * GAP; gy = pad + y*S + (y // 8) * GAP
                d.rectangle([gx, gy, gx + S - 2, gy + S - 2], fill=c)
        frames.append(im)
    frames = frames[44:] + frames[:44] if len(frames) > 88 else frames   # start on a frame with the alien (some viewers show only the first)
    frames[0].save(os.path.join(out, f'{scene}.gif'), save_all=True, append_images=frames[1:], duration=40, loop=0, optimize=False)
    print(scene, n, 'frames')
