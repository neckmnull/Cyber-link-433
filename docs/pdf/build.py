"""Builds a document to PDF with headless Edge. Usage: build.py open_doc out.pdf"""
import importlib
import os
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).parent
EDGE = r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
CHECK = '''<script>document.fonts.ready.then(()=>{const r=[];document.querySelectorAll('.page:not(.cover) .body').forEach(b=>{
const lim=b.getBoundingClientRect().bottom,rt=b.getBoundingClientRect().right;let low=0,over=0;b.querySelectorAll('*').forEach(e=>{if(e.closest('svg')&&e.tagName!=='svg')return;const q=e.getBoundingClientRect();low=Math.max(low,q.bottom);over=Math.max(over,q.right-rt)});
let lcd=0;b.querySelectorAll('.lcd').forEach(l=>lcd=Math.max(lcd,l.scrollHeight-l.clientHeight));
r.push(b.parentElement.id+':'+Math.round((low-lim)/3.78)+'mm'+(over>1?':WIDE'+Math.round(over):'')+(lcd>1?':LCD':''))});document.title='FIT '+r.join(' ')})</script>'''


def edge(*args):
    with tempfile.TemporaryDirectory(dir=HERE) as profile:
        return subprocess.run([EDGE, '--headless=new', '--disable-gpu', '--allow-file-access-from-files', '--no-first-run',
                               f'--user-data-dir={profile}', '--virtual-time-budget=9000', *args],
                              capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=180)


sys.path[:0] = [str(HERE), os.environ.get('CL_EXTRA', str(HERE))]
module = importlib.import_module(sys.argv[1])
page = module.doc.html()
source = HERE / f'_{sys.argv[1]}.html'
source.write_text(page.replace('</body>', CHECK + '</body>'), encoding='utf-8')
fit = re.search(r'<title>(FIT[^<]*)', edge('--dump-dom', source.as_uri()).stdout)
print(fit.group(1) if fit else 'FIT ?')
source.write_text(page, encoding='utf-8')
out = pathlib.Path(sys.argv[2]).resolve()
edge('--no-pdf-header-footer', '--generate-pdf-document-outline', f'--print-to-pdf={out}', source.as_uri())
source.unlink()
print(out, out.stat().st_size // 1024, 'KB')
