# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy>=1.24", "pycdlib>=1.14"]
# ///
"""List every picture on the original CD for surfaces.mjs, with how the maps use it.

Writes build/pictures.json. It holds numbers and hashes, but no pictures.
"""

import argparse
import hashlib
import io
import json
from collections import Counter
from pathlib import Path
from struct import unpack_from

import numpy as np
import pycdlib

ROOT = Path(__file__).resolve().parent.parent
PARTS = [('GROUN', 'GROUND'), ('LEFT', 'LEFT'), ('RIGHT', 'RIGHT'), ('FEAT', 'FEATURE')]
# Which slots of RUBBLE.DAT each layer reads.
RUBBLE = {1: slice(5, 10), 2: slice(10, 15), 3: slice(0, 5)}


def read(cd, path):
    out = io.BytesIO()
    cd.get_file_from_iso_fp(out, iso_path=f'/XCOM3/{path};1')
    return out.getvalue()


def pictures(cd, stem):
    """One hash per entry, or None for an entry without a drawn pixel."""
    data = read(cd, stem + '.PCK')
    table = read(cd, stem + '.TAB')
    starts = np.frombuffer(table[:len(table) // 4 * 4], '<u4').astype(int)
    if not len(starts):
        return []
    # Most tables count in words, some in bytes.
    starts = starts * (1 if starts[-1] * 4 >= len(data) else 4)
    cuts = sorted({*starts, len(data)})
    ends = dict(zip(cuts, cuts[1:]))
    out = []
    for start in starts:
        image = pixels(data[start:ends.get(start, start)])
        out.append(hashlib.sha1(image).hexdigest()[:12] if image else None)
    return out


def pixels(raw):
    """The drawn part of a picture. Two sheets can pack the same one in different runs."""
    if len(raw) < 16:
        return b''
    mode, _, _, w, _, h = unpack_from('<6H', raw)
    if mode != 1:
        return raw
    image, pos = np.zeros((h, w), np.uint8), 12
    while pos + 8 <= len(raw) and raw[pos:pos+4] != b'\xff\xff\xff\xff':
        skip, _, count = unpack_from('<IBH', raw, pos)
        y, x = divmod(skip, 640)
        if y < h and x < w:
            run = np.frombuffer(raw[pos+8:pos+8+min(count, w - x)], np.uint8)
            image[y, x:x+len(run)] = run
        pos += 8 + count
    return image.tobytes() if image.any() else b''


def follow(placed, links):
    """The state of every record the placed ones can turn into."""
    states, queue = {i: 'placed' for i in placed}, list(placed)
    while queue:
        for j in links(queue.pop()):
            if j and j not in states:
                states[j] = 'damaged'
                queue.append(j)
    return states


def battle(cd, name, files):
    prefix = f'MAPS/{name}/MAPUNITS/'
    placed = [Counter() for _ in PARTS]
    for file in files:
        if file.startswith(f'MAPS/{name}/') and file.endswith('.SMP'):
            cells = read(cd, file)
            for layer, count in enumerate(placed):
                count.update(cells[layer::4])
    rubble = read(cd, prefix + 'RUBBLE.DAT') if prefix + 'RUBBLE.DAT' in files else b''
    rows, frames = [], {}
    for layer, (table, sheet) in enumerate(PARTS):
        data = read(cd, prefix + table + 'MAP.DAT')
        records = [data[i:i+86] for i in range(0, len(data) // 86 * 86, 86)]

        def links(i):
            # What it breaks into, and its other form, such as an open door.
            return (unpack_from('<H', records[i], at)[0] for at in (60, 76)) if i < len(records) else ()

        states = follow([i for i in placed[layer] if i], links)
        for i in rubble[RUBBLE[layer]] if layer in RUBBLE else ():
            if i:
                states.setdefault(i, 'rubble')
        if layer == 0:
            # The last four floors mark the exits of a mission.
            for i in range(len(records) - 4, len(records)):
                states.setdefault(i, 'exit')
        for i in states:
            first, count = unpack_from('<HB', records[i], 62) if i < len(records) else (0, 0)
            for frame in range(first, first + count) if count > 1 else ():
                frames.setdefault(frame, [layer, i])
        rows += [[layer, i, key, states.get(i, 'unused'), placed[layer][i], None]
                 for i, key in enumerate(pictures(cd, prefix + sheet)) if key]
    if prefix + 'ANIMATE.PCK' in files:
        rows += [[4, i, key, 'animated' if i in frames else 'unused', 0, frames.get(i)]
                 for i, key in enumerate(pictures(cd, prefix + 'ANIMATE')) if key]
    return rows


def city(cd, table, sheet, maps):
    data = read(cd, f'UFODATA/{table}.DAT')
    count = len(data) // 52
    placed = Counter()
    for name in maps:
        placed.update(np.frombuffer(read(cd, f'UFODATA/{name}'), '<u2').tolist())
    # What it breaks into, and what it falls to when its support goes.
    states = follow([i for i in placed if 0 < i < count],
                    lambda i: (j for j in unpack_from('<HH', data, i * 52 + 42) if j < count))
    return [[0, i, key, states.get(i, 'unused'), placed[i], None]
            for i, key in enumerate(pictures(cd, f'UFODATA/{sheet}')) if key]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('iso', type=Path)
    cd = pycdlib.PyCdlib()
    cd.open(str(parser.parse_args().iso))
    files = {'/'.join([*folder.split('/')[2:], name.split(';')[0]])
             for folder, _, names in cd.walk(iso_path='/XCOM3') for name in names}
    sets = sorted({file.split('/')[1] for file in files if file.endswith('/MAPUNITS/GROUNMAP.DAT')})
    sheets = {name: battle(cd, name, files) for name in sets}
    sheets['CITY'] = city(cd, 'CITYMAP', 'CITY', [f'CITYMAP{i}' for i in range(1, 6)])
    sheets['ALIEN'] = city(cd, 'ALIENMAP', 'ALIEN', ['ALIENMAP'])
    listed = {f'MAPS/{name}/MAPUNITS/{sheet}' for name in sets
              for sheet in [*(s for _, s in PARTS), 'ANIMATE']} | {'UFODATA/CITY', 'UFODATA/ALIEN'}
    other, unread = {}, []
    for file in sorted(files):
        if not file.endswith('.PCK') or file[:-4] in listed:
            continue
        if file[:-4] + '.TAB' in files:
            other[file[:-4]] = sum(1 for key in pictures(cd, file[:-4]) if key)
        else:
            unread.append(file)
    out = ROOT / 'build/pictures.json'
    out.parent.mkdir(exist_ok=True)
    out.write_text(json.dumps({'sheets': sheets, 'other': other, 'unread': unread}))
    print(f'{sum(map(len, sheets.values()))} map pictures, {sum(other.values())} others, {len(unread)} unreadable sheets')


if __name__ == '__main__':
    main()
