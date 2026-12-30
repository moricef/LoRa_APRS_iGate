#!/usr/bin/env python3
"""Pack an APRS-PPM model table (LACF) without loss.

usage: pack_tables.py model.c packed.h

The decoder is lib/LacfFrame/src/impl/packed_freq.h. The probabilities, hence the
frames, are those of the unpacked table: test/lacf_host checks every context.

The model is a full trie: context c[0..k-1] exists only if symbol c[k-1] is an
entry of context c[0..k-2], and its symbols are a subset of those of its suffix
c[1..k-1]. A context is therefore found through one "has a child" bit per entry
and its symbols are written as increasing ranks in the suffix context, sorted by
falling count. Lengths, rank steps and counts use canonical Huffman codes.

Bit stream, most significant bit first, contexts in key order, orders 0 to 3:
  length code, then per entry: rank step code, count code, child bit (orders 0-2)
An anchor every STEP contexts gives the bit position and the child number.
"""
import heapq
import re
import sys
from collections import Counter

ORDERS = 4
STEP = (1, 1, 32, 32)       # contexts per anchor, by order
MAXBITS = 15


def load(path):
    text = open(path).read()
    arrays = {m[1]: [int(x) for x in re.findall(r'\d+', m[2])]
              for m in re.finditer(r'const\s+\w+\s+(\w+)\[\]\s*=\s*\{(.*?)\};', text, re.S)}
    version = int(re.search(r'model_version_value\s*=\s*(\d+)', text)[1])
    model = []
    for k in range(ORDERS):
        keys, offs = arrays[f'KEYS{k}'], arrays[f'OFFS{k}']
        contexts = {}
        for i in range(len(offs) - 1):
            key = bytes(keys[3 * i:3 * i + 3])[3 - k:] if k else b''
            span = slice(offs[i], offs[i + 1])
            contexts[key] = dict(zip(arrays['aprs_ppm_symbols'][span], arrays['aprs_ppm_counts'][span]))
        model.append(contexts)
    return model, version


def lengths(freq):
    """Huffman code lengths; one lone symbol gets one bit."""
    if len(freq) == 1:
        return {next(iter(freq)): 1}
    while True:
        heap = [(n, i, (s,)) for i, (s, n) in enumerate(sorted(freq.items()))]
        heapq.heapify(heap)
        depth = Counter()
        tie = len(heap)
        while len(heap) > 1:
            a, b = heapq.heappop(heap), heapq.heappop(heap)
            for s in a[2] + b[2]:
                depth[s] += 1
            heapq.heappush(heap, (a[0] + b[0], tie, a[2] + b[2]))
            tie += 1
        if max(depth.values()) <= MAXBITS:
            return dict(depth)
        freq = {s: (n + 1) // 2 for s, n in freq.items()}


def canonical(freq):
    size = lengths(freq)
    order = sorted(size, key=lambda s: (size[s], s))
    codes, code, last = {}, 0, 0
    for s in order:
        code <<= size[s] - last
        last = size[s]
        codes[s] = (code, last)
        code += 1
    return codes, [sum(v == n for v in size.values()) for n in range(1, MAXBITS + 1)], order


def bucket(n):
    """Class of a context for the count code: 1, 2 or more entries, 9 or more."""
    return 0 if n == 1 else 1 if n < 9 else 2


def pack(model):
    # Number contexts and check the three properties the format relies on.
    rows = []
    for k in range(ORDERS):
        expected = [c + bytes([s]) for c in sorted(model[k - 1]) for s in sorted(model[k - 1][c])] if k else [b'']
        assert sorted(model[k]) == [c for c in expected if c in model[k]], 'not a trie'
        for c in sorted(model[k]):
            own = model[k][c]
            if k:
                up = model[k - 1][c[1:]]
                parent = sorted(up, key=lambda s: (-up[s], s))
            else:
                parent = list(range(256))
            ranks = sorted((parent.index(s), s) for s in own)      # raises when not a subset
            steps, last = [], -1
            for r, s in ranks:
                steps.append((r - last - 1, own[s], s))
                last = r
            rows.append((k, c, steps))
    tables = {}
    for k, c, steps in rows:
        tables.setdefault(('L', k), Counter())[len(steps)] += 1
        for n, (step, count, _) in enumerate(steps):
            tables.setdefault(('R', k), Counter())[step] += 1
            tables.setdefault(('C', max(k, 1), bucket(len(steps))), Counter())[count] += 1
    codes = {name: canonical(freq) for name, freq in tables.items()}
    bits, anchors, starts, position, seen = [], [], [], 0, 0
    order = -1

    def put(value, size):
        nonlocal position
        bits.append(format(value, f'0{size}b'))
        position += size
    for k, c, steps in rows:
        if k != order:
            order, number, seen = k, 0, 0
            starts.append(len(anchors))
        if number % STEP[k] == 0:
            anchors.append((position, seen))
        put(*codes['L', k][0][len(steps)])
        for step, count, s in steps:
            put(*codes['R', k][0][step])
            put(*codes['C', max(k, 1), bucket(len(steps))][0][count])
            if k < ORDERS - 1:
                child = c + bytes([s]) in model[k + 1]
                put(child, 1)
                seen += child
        number += 1
    stream = ''.join(bits)
    stream += '0' * (-len(stream) % 8)
    data = bytes(int(stream[i:i + 8], 2) for i in range(0, len(stream), 8))
    return data, anchors, starts, codes


def array(kind, name, values):
    lines = [f'static const {kind} {name}[{len(values)}] = {{']
    row = ''
    for v in values:
        if len(row) + len(str(v)) + 1 > 150:
            lines.append(row)
            row = ''
        row += f'{v},'
    return '\n'.join(lines + [row, '};\n'])


def main():
    source, target = sys.argv[1:3]
    model, version = load(source)
    data, anchors, starts, codes = pack(model)
    names = [('L', k) for k in range(ORDERS)] + [('R', k) for k in range(ORDERS)] + \
            [('C', k, b) for k in range(1, ORDERS) for b in range(3)]
    offsets, blob = [], []
    for name in names:
        offsets.append(len(blob))
        _, counts, symbols = codes[name]
        blob += counts + symbols
    assert max(blob) < 256
    flat = [x for p, c in anchors for x in (p >> 16, p >> 8 & 255, p & 255, c >> 8, c & 255)]
    longest = [max(map(len, model[k].values())) for k in range(ORDERS)]
    with open(target, 'w') as out:
        out.write('/* Generated by tools/lacf/pack_tables.py - do not edit. */\n'
                  f'const uint8_t aprs_ppm_model_version_value = {version};\n'
                  f'enum {{ PK_MAX0 = {longest[0]}, PK_MAX1 = {longest[1]}, PK_MAX2 = {longest[2]}, PK_MAX3 = {longest[3]} }};\n')
        out.write(array('uint8_t', 'PK_STEP', STEP))
        out.write(array('uint16_t', 'PK_START', starts))
        out.write(array('uint16_t', 'PK_CODE', offsets))
        out.write(array('uint8_t', 'PK_CODES', blob))
        out.write(array('uint8_t', 'PK_ANCHORS', flat))
        out.write(array('uint8_t', 'PK_DATA', list(data)))
    print(f'{target}: {len(data) + len(flat) + len(blob) + 2 * (len(offsets) + ORDERS) + ORDERS} bytes')


if __name__ == '__main__':
    main()
