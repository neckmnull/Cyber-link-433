"""Page kit of the Cyber Link documentation: every page borrows its parts from the radio itself."""
import html
import pathlib

HERE = pathlib.Path(__file__).parent
CSS = r'''
@font-face{font-family:Unb;src:url(fonts/Unbounded_var.ttf);font-weight:200 900}
@font-face{font-family:Gol;src:url(fonts/GolosText_var.ttf);font-weight:400 900}
@font-face{font-family:JB;src:url(fonts/JetBrainsMono_var.ttf);font-weight:100 800}
@page{size:210mm 297mm;margin:0}
*{box-sizing:border-box;margin:0;padding:0}
:root{--ink:#111215;--paper:#EFECE6;--card:#F8F6F1;--sand:#E2DDD3;--line:#C8C2B6;--mut:#5A5751;--red:#CF3414;--grn:#1B7A43;--amb:#A85F0C;--olive:#57533F;--olive2:#403D2E}
html{-webkit-print-color-adjust:exact;print-color-adjust:exact}
body{font:400 10.9pt/1.5 Gol;color:var(--ink);background:#777}
.page{position:relative;width:210mm;height:297mm;background:var(--paper);overflow:hidden;break-after:page}
.page:last-child{break-after:auto}
.dark{--card:#1A1C21;--sand:#23262D;--line:#3A3E48;--mut:#A3A7B0;--red:#F4623F;--grn:#4ADE80;--amb:#F5A623;background:#111215;color:#F2EFE9}
.lcdbar{position:absolute;left:0;right:0;top:0;height:9.5mm;background:#0B0C0E;color:#8C96A0;font:500 7.2pt/9.5mm JB;padding:0 17mm 0 16mm;display:flex;justify-content:space-between}
.lcdbar b{color:#50C8FF;font-weight:600}.lcdbar i{font-style:normal;color:#FFC83C}
.foot{position:absolute;left:16mm;right:17mm;bottom:7mm;display:flex;justify-content:space-between;font:500 7.4pt/1 JB;color:var(--mut);border-top:.3mm solid var(--line);padding-top:2.6mm}
.foot b{color:var(--red);font-weight:700}
.knob{position:absolute;right:0;top:9.5mm;bottom:0;width:8mm;display:flex;flex-direction:column;justify-content:center;gap:1.7mm;align-items:flex-end}
.knob a{display:block;height:3mm;width:7mm;position:relative}
.knob a:after{content:"";position:absolute;right:0;top:1.25mm;height:.5mm;width:3mm;background:var(--line)}
.knob a.on:after{width:6.4mm;height:1.3mm;top:.85mm;background:var(--red)}
.body{position:absolute;left:16mm;right:17mm;top:19mm;bottom:17mm}
.sec{font:600 7.6pt/1 JB;color:var(--red);letter-spacing:.06em;text-transform:uppercase;margin-bottom:3.4mm}
h1{font:700 20.5pt/1.18 Unb;letter-spacing:-.01em;margin-bottom:4.5mm;text-wrap:balance}
h2{font:600 12.4pt/1.3 Unb;margin:6.5mm 0 2.6mm}
h3{font:700 11pt/1.35 Gol;margin:0 0 1mm}
p{margin-bottom:2.6mm;max-width:158mm}.lead{font-size:12.8pt;line-height:1.5;margin-bottom:4.5mm}
.mut{color:var(--mut)}.small{font-size:9.5pt;line-height:1.45}.red{color:var(--red)}.grn{color:var(--grn)}.amb{color:var(--amb)}
code,.mono{font-family:JB;font-size:.88em}
a{color:inherit;text-decoration:none}
ul,ol{margin:0 0 2.6mm 5mm}li{margin-bottom:1.1mm}
table{width:100%;border-collapse:collapse;font-size:9.8pt;line-height:1.4;margin:1.5mm 0 4mm}
th{font:600 7.8pt/1.3 JB;color:var(--mut);text-align:left;padding:0 2.4mm 1.6mm 0;border-bottom:.5mm solid currentColor;vertical-align:bottom}
td{padding:2mm 2.4mm 1.75mm 0;border-bottom:.25mm solid var(--line);vertical-align:top}
td:first-child{font-weight:600}
pre{font:500 8.4pt/1.55 JB;background:#0B0C0E;color:#EBEBEB;padding:3mm 4mm;margin:1.5mm 0 3.2mm;white-space:pre-wrap;word-break:break-word;clip-path:polygon(2.4mm 0,100% 0,100% calc(100% - 2.4mm),calc(100% - 2.4mm) 100%,0 100%,0 2.4mm)}
pre u{text-decoration:none;color:#50C8FF}pre s{text-decoration:none;color:#8C96A0}
.grid{display:grid;gap:4mm;margin-bottom:3.5mm}.g2{grid-template-columns:1fr 1fr}.g3{grid-template-columns:1fr 1fr 1fr}
.card{background:var(--card);padding:3.6mm 4.2mm;clip-path:polygon(3mm 0,100% 0,100% calc(100% - 3mm),calc(100% - 3mm) 100%,0 100%,0 3mm)}
.card p:last-child,.note p:last-child{margin-bottom:0}.card .k{font:600 7.6pt/1 JB;color:var(--red);margin-bottom:2.2mm;display:block}
.note{background:var(--sand);padding:3.4mm 4.2mm;margin:2.5mm 0 3.5mm;clip-path:polygon(3mm 0,100% 0,100% calc(100% - 3mm),calc(100% - 3mm) 100%,0 100%,0 3mm)}
.note.stop{background:#C93212;color:#fff}
.note>b:first-child{display:block;font:600 9.8pt/1.35 Unb;margin-bottom:1.1mm}
.row{display:flex;gap:7mm;align-items:flex-start;margin-bottom:3.5mm}.row>.t{flex:1;min-width:0}
.bez{flex:none;width:58mm;background:linear-gradient(150deg,#6A654D,var(--olive) 40%,var(--olive2));padding:4.6mm 4.2mm 5.4mm;clip-path:polygon(4mm 0,calc(100% - 4mm) 0,100% 4mm,100% calc(100% - 4mm),calc(100% - 4mm) 100%,4mm 100%,0 calc(100% - 4mm),0 4mm)}
.lcd{background:#000;height:88mm;padding:2.2mm 1.9mm;font:500 7.1pt/1.52 JB;color:#EBEBEB;overflow:hidden;white-space:pre-wrap;word-break:break-word}
.lcd p{margin:0;max-width:none}.lcd .a{color:#50C8FF}.lcd .g{color:#5ADC6E}.lcd .r{color:#FF5A50}.lcd .w{color:#FFC83C}.lcd .d{color:#8C96A0}
.lcd hr{border:0;border-top:.2mm solid #333;margin:1mm 0}
.shots{display:flex;gap:5mm;margin:1mm 0 3.5mm}.shots>div{flex:none}.shots .bez{padding:2.4mm 2.2mm 2.8mm;width:auto}.shots img{display:block;width:100%}
.cap{font:500 7.6pt/1.4 JB;color:var(--mut);margin-top:2mm;width:58mm}
.trust{display:grid;grid-template-columns:39mm 1fr 47mm;font-size:9.8pt;line-height:1.42;margin:1mm 0 3mm}
.trust>*{padding:2.1mm 3mm 2.1mm 0;border-bottom:.25mm solid var(--line)}
.trust .h{font:600 7.8pt/1.3 JB;color:var(--mut);border-bottom:.5mm solid currentColor;padding-top:0}
.trust .n{font-weight:700}.trust .x{color:var(--red)}
.big{font:700 21pt/1.05 Unb}.stat span{display:block;font:500 7.8pt/1.45 JB;color:var(--mut);margin-top:1.4mm}
.toc{columns:2;column-gap:9mm;font-size:10.6pt;margin-bottom:5mm}
.toc a{display:flex;justify-content:space-between;padding:1.55mm 0;border-bottom:.25mm solid var(--line);break-inside:avoid}.toc b{font:600 8pt/1.5 JB;color:var(--red)}
svg text{font-family:JB;fill:currentColor}svg .t{font-family:Gol;font-weight:600}svg{display:block;margin:2mm 0 3.5mm;width:100%}
.tag{font:600 6.8pt/1 JB;padding:.9mm 1.6mm;border:.3mm solid currentColor;white-space:nowrap;display:inline-block}
.cover .body{top:0;bottom:0;left:16mm;right:0}
.tight table{font-size:9.2pt;line-height:1.32}.tight td{padding:1.35mm 2.4mm 1.15mm 0}
.box{display:inline-block;width:3.4mm;height:3.4mm;border:.35mm solid currentColor;vertical-align:-.5mm}
'''


def lcd(lines, cap=''):
    """Lines of the real 172x320 screen; the prefixes a g r w d are the colours of display.cpp."""
    out = []
    for line in lines:
        if line == '-':
            out.append('<hr>')
            continue
        c, t = (line[0], line[2:]) if line[1:2] == '|' else ('', line)
        out.append(f'<p class="{c}">{html.escape(t) or "&nbsp;"}</p>')
    cap = f'<div class="cap">{cap}</div>' if cap else ''
    return f'<div><div class="bez"><div class="lcd">{"".join(out)}</div></div>{cap}</div>'


def shots(views, width=36):
    """Pictures of tools/check_screen.py --views: what the firmware really draws. views: (name, caption)."""
    return '<div class="shots">' + ''.join(
        f'<div style="width:{width}mm"><div class="bez"><img src="assets/screen/{name}.png"></div><div class="cap" style="width:auto">{cap}</div></div>'
        for name, cap in views) + '</div>'


def table(head, rows, widths=None):
    col = ''.join(f'<col style="width:{w}">' for w in widths or [])
    return (f'<table><colgroup>{col}</colgroup><tr>' + ''.join(f'<th>{h}</th>' for h in head) + '</tr>' +
            ''.join('<tr>' + ''.join(f'<td>{c}</td>' for c in r) + '</tr>' for r in rows) + '</table>')


def trust(rows, head=('Не доверяем', 'Что проверяет рация', 'Если проверка не прошла')):
    return ('<div class="trust">' + ''.join(f'<div class="h">{h}</div>' for h in head) +
            ''.join(f'<div class="n">{a}</div><div>{b}</div><div class="x">{c}</div>' for a, b, c in rows) + '</div>')


def note(title, body, stop=False):
    return f'<div class="note{" stop" if stop else ""}"><b>{title}</b><p>{body}</p></div>'


def card(key, title, body):
    return f'<div class="card"><span class="k">{key}</span><h3>{title}</h3><p class="small">{body}</p></div>'


class Doc:
    def __init__(self, title, edition, dark):
        self.title, self.edition, self.dark, self.pages = title, edition, dark, []

    def add(self, name, sec, head, body, cover=False, paper=False):
        """paper=True keeps a page light in a dark document: it is meant to be printed and filled in; 'dark' does the opposite."""
        self.pages.append((name, sec, head, body, cover, paper))

    def toc(self):
        return '<div class="toc">' + ''.join(
            f'<a href="#p{i}"><span>{p[0]}</span><b>{i:02d}</b></a>'
            for i, p in enumerate(self.pages, 1) if i > 2) + '</div>'

    def html(self):
        n, out = len(self.pages), []
        for i, (name, sec, head, body, cover, paper) in enumerate(self.pages, 1):
            dark = 'dark' if (self.dark and not paper) or cover or paper == 'dark' else ''
            inner = body.replace('{{TOC}}', self.toc())
            if cover:
                out.append(f'<section class="page cover {dark}" id="p{i}"><div class="body">{inner}</div></section>')
                continue
            knob = ''.join(f'<a href="#p{k}" class="{"on" if k == i else ""}"></a>' for k in range(1, n + 1))
            out.append(
                f'<section class="page {dark}" id="p{i}">'
                f'<div class="lcdbar"><span><b>CL-433</b> &nbsp;{self.edition}</span><span>{sec} &nbsp;<i>&#9632;</i></span></div>'
                f'<div class="knob">{knob}</div>'
                f'<div class="body"><div class="sec">{sec}</div><h1>{head}</h1>{inner}</div>'
                f'<div class="foot"><span>[<b>{i:02d}/{n:02d}</b>] {name} [OK]</span><span>Cyber Link &middot; декабрь 2026</span></div></section>')
        return (f'<!doctype html><html lang="ru"><head><meta charset="utf-8"><title>{self.title}</title>'
                f'<style>{CSS}</style></head><body>{"".join(out)}</body></html>')
