"""Heights around Sirius and Krasnaya Polyana for the terrain profile of the app.

Source: SRTM 1 arc second (NASA/USGS, public domain), tiles N43E039 and N43E040 in the skadi format:
https://s3.amazonaws.com/elevation-tiles-prod/skadi/N43/N43E039.hgt.gz

    python tools/make_terrain.py <folder with the two tiles>
"""
import gzip
import pathlib
import statistics
import struct
import sys

OUT = pathlib.Path(__file__).resolve().parents[1] / "cyber_link_app/assets/terrain/sirius_srtm.bin"
STEP = 6  # arc seconds: 185 m to the north, 134 m to the east
SOUTH, WEST, ROWS, COLUMNS = 43 * 3600 + 1080, 39 * 3600 + 2520, 301, 481  # 43.30-43.80 N, 39.70-40.50 E
SIDE = 3601


def main(folder):
    tiles = {lon: gzip.open(pathlib.Path(folder) / f"N43E0{lon}.hgt.gz").read() for lon in (39, 40)}

    def raw(lat, lon):  # arc seconds
        degree = min(lon // 3600, 40)
        at = 2 * ((44 * 3600 - lat) * SIDE + lon - degree * 3600)
        return struct.unpack_from(">h", tiles[degree], at)[0]

    heights = []
    for row in range(ROWS):
        for column in range(COLUMNS):
            lat, lon = SOUTH + row * STEP, WEST + column * STEP
            # The median drops single wrong pixels, of which the sea has many.
            around = statistics.median(raw(lat + y, lon + x) for y in (-2, 0, 2) for x in (-2, 0, 2))
            heights.append(max(0, min(5000, int(around))))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(struct.pack(f"<{len(heights)}h", *heights))
    print(OUT, OUT.stat().st_size, "bytes, highest", max(heights), "m")


if __name__ == "__main__":
    main(sys.argv[1])
