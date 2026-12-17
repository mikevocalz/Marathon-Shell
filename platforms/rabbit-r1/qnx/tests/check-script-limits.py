"""Bounded worker tests including blocked I/O, cancellation and script failures."""
import json
import subprocess
import sys

def render(body):
    records = [
        {"url": "https://example.test/", "html": "<html><body>" + body + "</body></html>"},
        {"sources":[]},
    ]
    request="".join(json.dumps(record)+"\n" for record in records)
    result=subprocess.run([sys.argv[1]],input=request,text=True,capture_output=True,timeout=8)
    return result.returncode,[json.loads(row) for row in result.stdout.splitlines()]

status, rows=render("""<p id="result">unavailable</p>
<script>document.querySelector('p').textContent =
[typeof process,typeof require,typeof std,typeof os,typeof fetch,typeof Qt,typeof board].join(',')</script>""")
assert status == 0 and ','.join(['undefined']*7) in rows[-1]['markup']
status, rows=render('<script>for (;;) {}</script>')
assert status != 0 and len(rows)==1, (status,rows)
status, rows=render('<script>const a=[]; for (;;) a.push(new ArrayBuffer(1024*1024))</script>')
assert status != 0 or rows[-1]['partial']
status, rows=render("""<meta http-equiv="Content-Security-Policy" content="script-src 'none'">
<script>document.title='ran'</script>""")
assert status==0 and rows[-1]['title']!='ran' and rows[-1]['partial']
status, rows=render("""<script type="application/json">{"never":"shown"}</script>
<script>document.title='isolated'</script>""")
assert status==0 and rows[-1]['title']=='isolated' and 'never' not in rows[-1]['markup']
status, rows=render("""<p>Before</p><script>
document.write('<div class="row">')
document.writeln('Value ' + (6*7))
document.write('</div>')
</script><p>After</p>""")
html=rows[-1]['markup']
assert status==0 and not rows[-1]['partial'] and html.index('Before') < html.index('Value 42') < html.index('After')
status, rows=render("""<script>document.write('<scr'+'ipt>document.title="unsafe"</scr'+'ipt>')</script>""")
assert status==0 and rows[-1]['partial'] and rows[-1]['title']!='unsafe'
print("PASS script deadlines, heap limit, blocked OS bindings, document policy and independent contexts")
