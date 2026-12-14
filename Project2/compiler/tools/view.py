"""Render an offline comparison from the C++ runner's measured outputs."""

import csv
from html import escape
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / "results"
SIZES = [1, 2, 4, 8]


def rows(name):
    with (RESULTS / name).open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def load():
    stats = {}
    for row in rows("traffic.csv"):
        if row["reference_match"] != "PASS":
            raise ValueError("A run failed the reference comparison")
        stats[int(row["K"]), row["schedule"]] = {
            key: int(v) for key, v in row.items() if key not in ("schedule", "reference_match")
        }
    outputs = {}
    for row in rows("outputs.csv"):
        if row["reference_match"] != "PASS":
            raise ValueError("Unverified result")
        outputs[int(row["K"]), row["schedule"], int(row["index"])] = [
            int(row[key]) for key in ("y0", "y1", "y2")
        ]
    return stats, outputs


def lines(k, mode, count):
    path = RESULTS / f"k{k}_{mode}.asm"
    code = path.read_text(encoding="utf-8").splitlines()
    if len(code) != count:
        raise ValueError("The assembly length differs from the instruction counter")
    return [f'<span>{pc:02}</span>{escape(text)}' for pc, text in enumerate(code)]


def panel(k, stats, outputs):
    a, b = stats[k, "retention"], stats[k, "reload"]
    keep = lines(k, "retention", a["instructions"])
    reload = lines(k, "reload", b["instructions"])
    saving = 1 - a["weight_elements"] / b["weight_elements"]
    parts = [f"""
    <section class="k{k}">
      <div class="lead"><div><small>COMPILED KERNEL</small>
      <h2><code>matvec W X Y {k}</code></h2></div>
      <div><small>WEIGHT TRAFFIC SAVED</small><h2>{saving:.1%}</h2></div></div>
      <table><thead><tr><th>Measured quantity</th><th>Retention</th><th>Reload</th></tr></thead><tbody>"""]
    for key, label in (("instructions", "Instructions"), ("mld", "Matrix loads"),
                       ("weight_elements", "Weight elements"), ("input_elements", "Input elements"),
                       ("output_elements", "Output elements"), ("total_bytes", "Total bytes")):
        parts.append(f'<tr><td>{label}</td><td>{a[key]}</td><td>{b[key]}</td></tr>')
    parts.append("""</tbody></table>
      <h3>Compare the emitted instructions</h3>
      <p>Numbers show the instruction index in each listing. A shaded row marks a matrix load.
      The reuse annotation occupies no instruction slot.</p>""")
    for i in range(k):
        y = outputs[k, "retention", i]
        if y != outputs[k, "reload", i]:
            raise ValueError("Schedules disagree")
        start = 1 + 3 * i
        lhs = keep[0] if i == 0 else '<em>Reuse w1</em>'
        parts.append(f"""<details{' open' if i < 2 else ''}>
          <summary>Input {i} &nbsp; · &nbsp; Y[{i}] = {y}</summary>
          <div class="pair"><div><strong>Retention</strong>
          <pre class="{'load' if i == 0 else 'reuse'}">{lhs}</pre>""")
        parts.extend(f"<pre>{line}</pre>" for line in keep[start:start+3])
        parts.append('</div><div><strong>Reload</strong>')
        parts.append(f'<pre class="load">{reload[4*i]}</pre>')
        parts.extend(f"<pre>{line}</pre>" for line in reload[4*i+1:4*i+4])
        parts.append("</div></div></details>")
    parts.append("</section>")
    return "".join(parts)


PAGE = """<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>GIM | Compare weight schedules</title>
<style>
*{box-sizing:border-box}body{background:#f1f5f7;color:#16334a;margin:0;font:16px/1.5 system-ui,sans-serif}
main{max-width:880px;margin:auto;padding:36px 22px}header{border-bottom:1px solid #c1d0d9;margin-bottom:22px}
small{font-weight:700;letter-spacing:.08em;font-size:12px}h1{line-height:1.15;margin:12px 0;font-size:clamp(25px,4.4vw,36px)}
h2{font-size:23px;margin:4px 0 0}h3{margin:24px 0 4px}p{margin:6px 0 18px;color:#435f72}
input{position:absolute;opacity:0;width:1px;height:1px}label{display:inline-block;cursor:pointer;padding:8px 20px;
border:1px solid #b6cbd6;border-radius:7px;background:white;margin:0 6px 8px 0;font-weight:600}
input:focus-visible+label{outline:3px solid #da8f17}input:checked+label{background:#153e53;color:white}
section{display:none;background:white;padding:22px;border-radius:12px;border:1px solid #d1dfe5;margin-top:8px}
#b1:checked~.k1,#b2:checked~.k2,#b4:checked~.k4,#b8:checked~.k8{display:block}
.lead{display:flex;justify-content:space-between;flex-wrap:wrap;gap:12px;margin-bottom:18px}
.lead div:last-child{color:#05685c}table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}
th,td{padding:7px 9px;border-bottom:1px solid #e3eaee;text-align:right}
th:first-child,td:first-child{text-align:left}th{background:#edf3f6}td:nth-child(2){color:#05685c;font-weight:700}
details{border-top:1px solid #d3e0e6}summary{padding:12px 0;font-weight:600;cursor:pointer}
.pair{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-bottom:16px}
.pair div{background:#f5f8fa;border:1px solid #d6e3eb;border-radius:8px;padding:9px 0}
strong{padding:0 12px}pre{font:14px/1.8 ui-monospace,Consolas,monospace;padding:1px 12px;margin:0;white-space:pre-wrap}
pre span{color:#52677b;margin-right:14px}.load{background:#ffebc4;color:#764009}.reuse{background:#d9f3ea;color:#085d50}
footer{margin:16px 0;color:#506675;font-size:14px}
@media(max-width:630px){.pair{grid-template-columns:1fr}main,section{padding:12px}label{padding:7px 12px}
td,th{padding:5px;font-size:14px}h2{font-size:20px}}
</style></head><body><main>
<header><small>ELEC 554 &nbsp; / &nbsp; COMPILER FOR GIM</small>
<h1>When can the array keep its weights?</h1>
<p>All K input vectors use one 3 × 3 matrix. Select a batch size and compare the two programs.
Each output was checked against the integer reference.</p></header>
"""


def main():
    stats, outputs = load()
    tabs = "".join(f'<input id="b{k}" type="radio" name="batch"'
                   f'{" checked" if k == 2 else ""}><label for="b{k}">K = {k}</label>'
                   for k in SIZES)
    contents = "".join(panel(k, stats, outputs) for k in SIZES)
    footer = """<footer>The C++ model counts transfers between shared buffers and the PE array.
    Each input or weight uses 2 bytes and each output uses 8 bytes.
    The savings above apply only to weights. No timing or energy model is assumed.</footer>
    </main></body></html>"""
    (RESULTS / "schedules.html").write_text(PAGE + tabs + contents + footer, encoding="utf-8")
    print("Saved results/schedules.html")


if __name__ == "__main__":
    main()
