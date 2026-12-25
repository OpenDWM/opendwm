"""Compares two dcompsuite runs cell by cell (README.md): an HTML report and a summary on stdout.

    python report.py <run A> <run B> [-o report.html] [--labels A,B]

A run is a folder of page-NN.png (the screen) and page-NN.json (the layout: each cell's canvas on the screen, build
result and notes), as vm_suite.ps1 or dcompsuite --capture-all writes it (BMPs are read too). Each cell's canvas, with
16 pixels around it, is cut from both screens and compared:
    same      at most 0.2% of the pixels differ by more than 24 (of 255) in a channel, and the mean is under 2
    close     at most 3% differ: edges, antialiasing, rounding
    differs   more than that
    dynamic   the cell moves while shown (T_DYNAMIC): shown, not compared
    build     the cell failed to build in one run and not in the other
The report is one self-contained HTML file (images inline). Needs Pillow and numpy.
"""

import argparse
import base64
import glob
import html
import io
import json
import os
import sys

import numpy as np
from PIL import Image

MARGIN = 16
LEVEL = 24


def load_run(folder):
    pages = {}
    for path in sorted(glob.glob(os.path.join(folder, 'page-*.json'))):
        with open(path, encoding='utf-8') as f:
            layout = json.load(f)
        base = path[:-5]
        image = base + '.png' if os.path.exists(base + '.png') else base + '.bmp'
        if not os.path.exists(image):
            continue
        pages[layout['page']] = (layout, np.asarray(Image.open(image).convert('RGB')).astype(np.int16))
    return pages


def crop(screen, canvas):
    x, y, w, h = canvas
    x0, y0 = max(0, x - MARGIN), max(0, y - MARGIN)
    return screen[y0:y + h + MARGIN, x0:x + w + MARGIN]


def png(a):
    buf = io.BytesIO()
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(buf, 'PNG', optimize=True)
    return 'data:image/png;base64,' + base64.b64encode(buf.getvalue()).decode('ascii')


def compare(cell_a, cell_b, screen_a, screen_b):
    a, b = crop(screen_a, cell_a['canvas']), crop(screen_b, cell_b['canvas'])
    h, w = min(a.shape[0], b.shape[0]), min(a.shape[1], b.shape[1])
    a, b = a[:h, :w], b[:h, :w]
    d = np.abs(a - b).max(axis=2)
    stats = {'mean': float(d.mean()), 'max': int(d.max()), 'over': float((d > LEVEL).mean() * 100)}
    failed_a, failed_b = cell_a['hr'] != '0x00000000', cell_b['hr'] != '0x00000000'
    if failed_a != failed_b:
        verdict = 'build'
    elif cell_a['dynamic'] or cell_b['dynamic']:
        verdict = 'dynamic'
    elif stats['over'] <= 0.2 and stats['mean'] < 2:
        verdict = 'same'
    elif stats['over'] <= 3:
        verdict = 'close'
    else:
        verdict = 'differs'
    # The difference: A dimmed to a third, the difference in red (times 4).
    heat = (a // 3).copy()
    heat[..., 0] = np.maximum(heat[..., 0], np.minimum(255, d * 4))
    return verdict, stats, a, b, heat


STYLE = '''
body { background: #1e1f22; color: #ddd; font: 13px "Segoe UI", sans-serif; margin: 20px; }
h1 { font-size: 20px; } h2 { font-size: 17px; margin-top: 32px; border-bottom: 1px solid #444; }
table.sum td, table.sum th { padding: 2px 10px; text-align: right; } table.sum td:first-child { text-align: left; }
.cells { display: flex; flex-wrap: wrap; gap: 10px; }
.cell { background: #2b2d31; padding: 8px; width: 600px; }
.cell img { width: 192px; image-rendering: pixelated; margin-right: 4px; }
.cell .t { font-weight: 600; } .cell .id { color: #888; } .small { color: #aaa; font-size: 12px; }
.v { display: inline-block; padding: 0 6px; border-radius: 3px; margin-left: 6px; font-size: 12px; color: #000; }
.same { background: #6c6; } .close { background: #cc6; } .differs { background: #e66; } .dynamic { background: #79c; }
.build { background: #e6e; }
.sys { color: #aaa; } label { margin-right: 14px; }
'''

SCRIPT = '''
function filter() {
  const show = {};
  document.querySelectorAll('input[data-v]').forEach(i => show[i.dataset.v] = i.checked);
  document.querySelectorAll('.cell').forEach(c => c.style.display = show[c.dataset.v] ? '' : 'none');
}
'''


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('-o', '--out', default='report.html')
    ap.add_argument('--labels', default='')
    args = ap.parse_args()
    labels = args.labels.split(',') if args.labels else [os.path.basename(os.path.normpath(p)) for p in (args.a, args.b)]
    run_a, run_b = load_run(args.a), load_run(args.b)
    pages = sorted(set(run_a) & set(run_b))
    if not pages:
        sys.exit('no page in both runs')

    verdicts = ['same', 'close', 'differs', 'dynamic', 'build']
    summary, sections, systems = [], [], {}
    for n in pages:
        (layout_a, screen_a), (layout_b, screen_b) = run_a[n], run_b[n]
        systems.setdefault(labels[0], layout_a['system'])
        systems.setdefault(labels[1], layout_b['system'])
        cells_b = {c['id']: c for c in layout_b['cells']}
        counts = dict.fromkeys(verdicts, 0)
        cards = []
        for ca in layout_a['cells']:
            cb = cells_b.get(ca['id'])
            if cb is None:
                continue
            verdict, s, a, b, heat = compare(ca, cb, screen_a, screen_b)
            counts[verdict] += 1
            if verdict in ('differs', 'close', 'build'):
                print(f"  page {n} {ca['id']:24} {verdict:8} {s['over']:5.1f}% over {LEVEL}, mean {s['mean']:.1f}")
            notes = ''
            for label, c in zip(labels, (ca, cb)):
                if c['error'] or c['note']:
                    notes += f"<div class=small>{html.escape(label)}: {html.escape(c['error'] or c['note'])}</div>"
            cards.append(
                f"<div class=cell data-v={verdict}><div><span class=t>{html.escape(ca['title'])}</span>"
                f"<span class='v {verdict}'>{verdict}</span> "
                f"<span class=id>{html.escape(ca['id'])}</span></div>"
                f"<div class=small>{html.escape(ca['expect'])}</div>"
                f"<div class=small>{s['over']:.2f}% of pixels over {LEVEL}, mean {s['mean']:.2f}, max {s['max']}</div>"
                f"{notes}<div><img src='{png(a)}' title='{html.escape(labels[0])}'>"
                f"<img src='{png(b)}' title='{html.escape(labels[1])}'><img src='{png(heat)}' title='difference'>"
                f"</div></div>")
        summary.append((n, layout_a['name'], counts))
        sections.append(f"<h2 id=p{n}>{n}. {html.escape(layout_a['name'])}</h2><div class=cells>{''.join(cards)}</div>")
        print(f"page {n:2} {layout_a['name']:16} " + ', '.join(f'{v} {counts[v]}' for v in verdicts if counts[v]))

    rows = ''.join(f"<tr><td><a href=#p{n}>{n}. {html.escape(name)}</a></td>" +
                   ''.join(f'<td>{c[v] or ""}</td>' for v in verdicts) + '</tr>' for n, name, c in summary)
    totals = {v: sum(c[v] for _, _, c in summary) for v in verdicts}
    rows += '<tr><th>all</th>' + ''.join(f'<th>{totals[v]}</th>' for v in verdicts) + '</tr>'
    boxes = ''.join(f"<label><input type=checkbox data-v={v} checked onchange=filter()> {v}</label>" for v in verdicts)
    doc = (f"<!DOCTYPE html><html><head><meta charset=utf-8><title>dcompsuite: {html.escape(labels[0])} vs "
           f"{html.escape(labels[1])}</title><style>{STYLE}</style><script>{SCRIPT}</script></head><body>"
           f"<h1>dcompsuite: {html.escape(labels[0])} (left) vs {html.escape(labels[1])} (middle); difference "
           f"right</h1>" + ''.join(f"<div class=sys><b>{html.escape(k)}</b>: {html.escape(v)}</div>"
                                   for k, v in systems.items()) +
           f"<table class=sum><tr><th>page</th>{''.join(f'<th>{v}</th>' for v in verdicts)}</tr>{rows}</table>"
           f"<p>Show: {boxes}</p>{''.join(sections)}</body></html>")
    with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(doc)
    print('all: ' + ', '.join(f'{v} {totals[v]}' for v in verdicts) + f'\nwrote {args.out}')


if __name__ == '__main__':
    main()
