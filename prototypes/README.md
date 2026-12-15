# Building method

Replaces the first idea of slanting the front view, which left balconies and arches flat.
`straighten.py` is a Python prototype (numpy, scipy, Pillow) to be ported to C++.

1. Cut out the building, put it on plain grey, stretch it to 1.3x its height.
   Qwen looks down more steeply than 30 degrees, so buildings come out squat otherwise.
2. Turn it with Qwen-Image-Edit 2511 and the Multiple Angles LoRA (0.9) plus the 4-step
   Lightning LoRA:

   > <sks> front-right quarter view elevated shot wide shot. Solid building closed on top by flat dark grey roofs. Isometric orthographic projection seen from above at 30 degrees, all parallel edges stay parallel, vertical lines stay vertical. Plain light grey background, no ground, no street, no trees, no shadow.

3. Straighten: upright edges first, then both wall directions to 2:1.
   `python straighten.py in.png out.png`
   One global correction leaves the ground edges too steep (corner of about 112 degrees),
   so follow it with the local mesh: `python straighten_mesh.py in.png out.png 1` (needs
   OpenCV). Do not run the mesh again after step 4; it made the result worse.
4. Crop tightly, enlarge to about 1.2 megapixels, redraw without the angle LoRA:

   > Convert this picture to clean 16-bit pixel art. Show only the building: remove pavement, street, soil, poles, people and trees. Keep the exact same shape, position, angle, materials and colours. Keep every window, balcony, railing, column, ledge, arch and window frame, clearly three-dimensional, each with a lit top, a shaded side and a dark shadow underneath. Small square pixels, fine detail, flat clusters of colour, thin dark outlines. Roofs are plain and even, flat dark grey. Plain light grey background.

5. Cut out and convert with `isotool sprite`.
6. Check the sprite: `python measure_ground.py sprite.png`. The ground corner must be
   126.9 degrees. Measure the ground lines themselves: averaging all edges hides the error.

Open points: the door must be found again after turning, because scaling relies on it;
building depth is chosen by the model; the result depends on the seed.
