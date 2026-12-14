"""Make an offline HTML walkthrough from the results of the actual PE calls."""

from gim import N


STYLE = """
*{box-sizing:border-box}body{margin:0;background:#f4f7f9;color:#172e41;font:16px/1.5 system-ui,sans-serif}
main{max-width:1020px;margin:auto;padding:28px 22px 64px}
header{display:flex;justify-content:space-between;gap:10px;border-bottom:1px solid #c5d5dd;padding-bottom:12px;
font-size:13px;letter-spacing:.08em;font-weight:650;text-transform:uppercase}
h1{font-size:clamp(25px,4vw,36px);line-height:1.16;margin:22px 0 8px;letter-spacing:-.025em}
h2{font-size:21px;line-height:1.3;margin:28px 0 8px}p{margin:6px 0 14px;color:#405969}
figure,section{margin:0;background:white;border:1px solid #d4dfe5;border-radius:12px;padding:16px 18px}
figure{display:flex;flex-wrap:wrap;align-items:center;gap:18px 32px}
figure>div{flex:1;min-width:min(270px,100%)}figure p{font-size:14px;margin:5px 0}
code,td{font:15px/1.55 ui-monospace,Consolas,monospace;font-variant-numeric:tabular-nums}
code{overflow-wrap:anywhere}b{color:#006859}.scroll{max-width:100%;overflow:auto}
table{border-collapse:separate;border-spacing:3px;text-align:right}
td{background:#e5eef4;min-width:46px;padding:6px 11px;border-radius:4px}
.a{background:#d7efe9;color:#014c47}.b{background:#ffe9c6;color:#77470e}
.c{background:#e5e4f6;color:#483582}.d{background:#ddebfc;color:#234d7f}
.pad{background:#f2f3f5;color:#707b85;border:1px dashed #bdc7cf}
details{border-top:1px solid #dae4e9;padding:6px 0}details:first-child{border-top:0}
summary{padding:6px 0;cursor:pointer;font-weight:600}summary span{display:inline-block;margin-right:6px;padding:3px 9px;border-radius:4px}
details p{margin:5px 0}.work{display:flex;flex-wrap:wrap;gap:10px 22px;align-items:center;margin-bottom:10px}
.work>div{max-width:100%}.output{padding:12px;background:#f0f5f8;border-radius:6px;margin-top:10px}
footer{margin-top:20px;font-size:14px;color:#516a78}
@media(max-width:600px){main{padding:16px 10px}section,figure{padding:11px}td{min-width:35px;padding:4px 8px}summary{font-size:14px}header{font-size:11px}}
"""


def num(v):
    return format(v, ".8g")


def vec(values):
    return "[" + ", ".join(num(v) for v in values) + "]"


def tint(r, c):
    return "abcd"[2 * ((r // N) % 2) + ((c // N) % 2)]


def matrix(rows, label, valid=None, color=None):
    cells = []
    for i, row in enumerate(rows):
        line = []
        for j, value in enumerate(row):
            shade = color or tint(i, j)
            if valid and (i >= valid[0] or j >= valid[1]):
                shade = "pad"
            line.append(f'<td class="{shade}">{num(value)}</td>')
        cells.append("<tr>" + "".join(line) + "</tr>")
    return (f'<div class="scroll"><table aria-label="{label}"><tbody>'
            + "".join(cells) + "</tbody></table></div>")


def event_html(event, k, index):
    r, c = event["origin"]
    h, w = event["shape"]
    label = f"Block ({r // N}, {c // N})"
    target = f"rows {r} to {r+h-1}, columns {c} to {c+w-1}"
    shade = tint(r, c)
    grid = matrix(event["block"], label, [h, w], shade)
    if k == 2:
        body = (f'<p>TV = <code>{vec(event["top"])}</code></p>'
                f'<p>LV = <code>{vec(event["left"])}</code></p>'
                f'<p>Copy the valid cells into G, {target}.</p>')
        summary = f"Write {h} × {w} valid products"
    else:
        edge, dst = ("TV", "y") if k == 0 else ("LV", "g")
        start = event["start"]
        stop = start + len(event["partial"])
        name = f"{dst}[{start}:{stop}]"
        summary = f'{name} becomes {vec(event["after"])}'
        body = (f'<p>{edge} = <code>{vec(event["source"])}</code></p>'
                f'<p>Before + valid partial sums</p>'
                f'<code>{vec(event["before"])} + {vec(event["partial"])}'
                f' = <b>{vec(event["after"])}</b></code>')
    expanded = " open" if index < 2 and k == 0 else ""
    return (f'<details{expanded}><summary><span class="{shade}">{label}</span> {summary}</summary>'
            f'<div class="work">{grid}<div>{body}</div></div></details>')


def write_trace(path, W, x, delta, outputs, traces):
    # Only validated numeric data enter this page. No JS, fonts or network are needed.
    m, n = len(W), len(W[0])
    across, down = (n + N - 1) // N, (m + N - 1) // N
    parts = [f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>GIM | Tiled execution trace</title><style>{STYLE}</style></head>
<body><main><header>ELEC 554 <span>GIM / Step 2</span></header>
<h1>One 3 × 3 array, {m} × {n} weights</h1>
<p>Each operation visits {down} block rows and {across} block columns.
The same nine weight PEs process all {down*across} blocks in sequence.</p>
<figure>{matrix(W, "Weight matrix W")}
<div><strong>W, grouped by block</strong>
<p>Top input x = <code>{vec(x)}</code></p>
<p>Left input δ = <code>{vec(delta)}</code></p>
<p>Expand a block below to inspect its calculation. Dashed cells are padding.
Indices start at zero. A slice [a:b] includes a and excludes b.</p></div></figure>"""]
    headings = ["1. Forward product · y = W x", "2. Backward projection · g = Wᵀ δ",
                "3. Weight gradient · G = δ xᵀ"]
    captions = ["Add contributions from blocks in the same block row.",
                "Add contributions from blocks in the same block column. The weights stay in their original orientation.",
                "Each block owns a separate output region. Discard padding and copy the valid entries."]
    for k, events in enumerate(traces):
        parts.append(f"<h2>{headings[k]}</h2><p>{captions[k]}</p><section>")
        parts.extend(event_html(e, k, index) for index, e in enumerate(events))
        result = (matrix(outputs[k], "Gradient G") if k == 2
                  else f"<code>{vec(outputs[k])}</code>")
        parts.append(f'<div class="output"><b>Verified result</b> {result}</div></section>')
    parts.append("<footer>Compared with an independent numerical reference. "
                 "Values show up to eight significant digits. The trace records functional operations. "
                 "It does not predict cycles or energy.</footer></main></body></html>")
    path.write_text("\n".join(parts), encoding="utf-8")
