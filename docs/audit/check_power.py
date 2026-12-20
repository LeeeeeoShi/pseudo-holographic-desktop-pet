"""Inspect Rev A U9 pins and estimate lengths along B.Cu tracks, not planes."""
from collections import defaultdict
from heapq import heappop, heappush
from math import cos, dist, hypot, radians, sin
from pathlib import Path
import re

PCB = Path(__file__).resolve().parents[2] / 'hardware/rev-a/deskpet-rev-a.kicad_pcb'


def board():
    stack = [[]]
    for token in re.findall(r'"(?:[^"\\]|\\.)*"|[()]|[^\s()"]+', PCB.read_text(encoding='utf-8')):
        if token == '(':
            stack.append([])
        elif token == ')':
            group = stack.pop()
            stack[-1].append(group)
        else:
            stack[-1].append(token.strip('"'))
    if len(stack) != 1 or len(stack[0]) != 1 or stack[0][0][0] != 'kicad_pcb':
        raise ValueError('Unexpected board format')
    return stack[0][0]


def children(node, key):
    return (c for c in node if isinstance(c, list) and c[0] == key)


def field(node, key):
    return next(children(node, key))[1:]


def pose(node):
    x, y, *angles = map(float, field(node, 'at'))
    return x, y, radians(angles[0]) if angles else 0


def inside(point, footprint, pad):
    # KiCad stores pad centers in the footprint frame, pad angles on the board.
    x, y, a = pose(footprint)
    u, v, b = pose(pad)
    dx = point[0] - (x + u * cos(a) + v * sin(a))
    dy = point[1] - (y - u * sin(a) + v * cos(a))
    w, h = map(float, field(pad, 'size'))
    if pad[3] == 'roundrect':
        radius = min(w, h) * float(field(pad, 'roundrect_rratio')[0])
    elif pad[3] == 'rect':
        radius = 0
    elif pad[3] in ('oval', 'circle'):
        radius = min(w, h) / 2
    else:
        raise ValueError('Unsupported pad shape: ' + pad[3])
    return hypot(max(0, abs(dx*cos(b) - dy*sin(b)) - w/2 + radius),
                 max(0, abs(dx*sin(b) + dy*cos(b)) - h/2 + radius)) <= radius + 1e-6


def length(graph, start, end):
    # All edges are non-negative. The serial breaks ties between pad and XY nodes.
    queue = [(0, 0, start)]
    seen = set()
    serial = 0
    while queue:
        cost, _, node = heappop(queue)
        if node == end:
            return cost
        if node in seen:
            continue
        seen.add(node)
        for other, distance in graph[node]:
            serial += 1
            heappush(queue, (cost + distance, serial, other))
    raise ValueError(f'No B.Cu endpoint path from {start} to {end}; inspect manually')


def main():
    pcb = board()
    graphs = defaultdict(lambda: defaultdict(list))
    for segment in children(pcb, 'segment'):
        if field(segment, 'layer') != ['B.Cu']:
            continue
        graph = graphs[field(segment, 'net')[0]]
        a, b = (tuple(map(float, field(segment, name))) for name in ('start', 'end'))
        graph[a].append((b, dist(a, b)))
        graph[b].append((a, dist(a, b)))
    points = {net: list(graph) for net, graph in graphs.items()}
    nets = {}
    for fp in children(pcb, 'footprint'):
        ref = next(p[2] for p in children(fp, 'property') if p[1] == 'Reference')
        for pad in children(fp, 'pad'):
            if not {'B.Cu', '*.Cu'}.intersection(field(pad, 'layers')):
                continue
            net = next(children(pad, 'net'), [None, None])[1]
            pin = ref + '.' + pad[1]
            nets[pin] = net
            if net not in ('/VSYS', '/+3V3', '/GND'):
                continue
            for point in points[net]:
                if inside(point, fp, pad):
                    graphs[net][pin].append((point, 0))
                    graphs[net][point].append((pin, 0))
    for pin in ('U9.1', 'U9.14', 'U9.12', 'U9.13', 'U9.15'):
        print(pin, nets[pin])
    for cap in ('C21', 'C24', 'C25', 'C26'):
        source = 'U9.12' if cap == 'C21' else 'U9.8'
        for a, b in ((source, cap + '.1'), ('U9.10', cap + '.2')):
            print(a, b, f'{length(graphs[nets[a]], a, b):.3f} mm')
    print('U9.8 U1.2', f"{length(graphs['/+3V3'], 'U9.8', 'U1.2'):.3f} mm")


if __name__ == '__main__':
    main()
