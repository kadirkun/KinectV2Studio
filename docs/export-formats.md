# Export formats

`kvs_export --format tum|open3d IN_DIR OUT_DIR` turns a [recording](recording-format.md) into an RGB-D dataset.
Flags and exit codes: [usage.md](usage.md#kvs_export).

Both formats contain depth-aligned RGB-D pairs: for each frame, the **registered** colour (512x424, the colour
camera mapped onto the depth image) and the **undistorted** depth it is aligned to, both recomputed from
`calibration.json`. One set of intrinsics (the IR camera's) therefore applies to both images. Pixels with no colour
(outside the colour camera's view, or at depth edges) are black; pixels with no depth are 0.

`kvs_export` never overwrites: OUT_DIR must not exist or must be empty.

## TUM RGB-D

The layout of the [TUM RGB-D benchmark](https://cvg.cit.tum.de/data/datasets/rgbd-dataset/file_formats).

```
OUT_DIR/
  rgb/<t>.png        512x424 8-bit colour
  depth/<t>.png      512x424 16-bit depth, mm x 5 (5000 = 1 m), 0 = invalid
  rgb.txt            3 comment lines, then "<t> rgb/<t>.png" per frame
  depth.txt          3 comment lines, then "<t> depth/<t>.png" per frame
  associations.txt   "<t> rgb/<t>.png <t> depth/<t>.png" per frame
  intrinsics.txt     2 comment lines, then "512 424 fx fy cx cy"
```

- `<t>` is the frame's `timestamp_ms / 1000` with 6 decimals, e.g. `5.100000`. It is the sensor clock (arbitrary
  start), not Unix time.
- Colour and depth come from the same frame, so their times are identical and `associations.txt` needs no matching.
- Depth factor 5000, as TUM tools expect. Values saturate beyond 13.1 m, far past the sensor's 4.5 m range.
- The recording's timestamps must strictly increase (files are named by them); otherwise the export fails.
- `intrinsics.txt` is not part of the original benchmark (it uses fixed intrinsics per sensor); it holds this
  sensor's IR intrinsics.

## Open3D and Redwood

The layout Open3D's RGB-D reconstruction pipeline reads (pairs colour and depth by sorted file name).

```
OUT_DIR/
  color/000000.jpg   512x424 8-bit colour, JPEG
  depth/000000.png   512x424 16-bit depth in mm (depth_scale 1000), 0 = invalid
  intrinsic.json     Open3D PinholeCameraIntrinsic
```

`intrinsic.json`:

```json
{"width": 512, "height": 424, "intrinsic_matrix": [fx, 0, 0, 0, fy, 0, cx, cy, 1]}
```

The matrix is column-major, as Open3D stores it. Load it with:

```python
import open3d as o3d
intrinsic = o3d.io.read_pinhole_camera_intrinsic("OUT_DIR/intrinsic.json")
```

Files are named by frame index; no timestamps are written.

## Camera poses

Neither export contains poses or ground truth: there is no tracking. Use a SLAM or reconstruction tool on the
exported data to get them.
