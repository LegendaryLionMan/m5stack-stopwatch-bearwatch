"""Build the Bear Watch README and hotspot banners from the split bear and Chart capture."""

import json
import html
from pathlib import Path
from PIL import Image
import render_branding as branding

ROOT = Path(__file__).resolve().parents[1]


def main():
    cfg = json.loads((ROOT / "tools/branding.json").read_text(encoding="utf8"))
    mark = branding._dial_data_uri({"dial_image": "assets/bear-mark-split.png"}, base_dir=ROOT)
    chart = branding._dial_data_uri(cfg, base_dir=ROOT)
    version = html.escape(cfg["version"])
    page = f"""<!doctype html><meta charset="utf-8"><style>
 *{{box-sizing:border-box}}body{{margin:0;background:#04090d;color:#f7faff;font:22px "Segoe UI",Arial,sans-serif}}
 main{{position:relative;overflow:hidden;width:1120px;height:360px;padding:54px 56px;border-radius:26px;
 border:2px solid transparent;background:linear-gradient(100deg,#0b0c10 15%,#0f171cee 56%,#041119) padding-box,
 linear-gradient(105deg,#ff636a,#61eafb) border-box}}
 .name{{display:flex;gap:22px;align-items:center;margin:10px 0;font:bold italic 76px Arial;letter-spacing:-3px}}
 .name img{{width:98px;height:98px}} .name span{{color:#61edff}}
 .dial{{position:absolute;top:28px;right:60px;border-radius:50%;width:300px;box-shadow:0 0 0 6px #20303a,0 0 0 8px #57717c,0 0 48px #00cbe14d}}
 small{{font:600 17px Arial;letter-spacing:3px;color:#b6c9d3}} .sub{{font-size:32px}}
 svg{{position:absolute;bottom:0;left:0;opacity:.34}} .text{{position:relative}}
 </style><main><svg aria-hidden="true" width="1120" height="300" viewBox="0 0 1120 300">
 <path stroke="#f75f68" stroke-width="3" fill="none" d="M0 286L180 240 240 260 326 225 366 245 482 212 531 220 565 183 610 205 664 145"/>
 <path stroke="#55e6fb" stroke-width="3" fill="none" d="M664 145L704 165 760 66 800 100 928 26 1100 34"/>
 </svg><div class="text"><small>M5STACK STOPWATCH C152 · V{version}</small>
 <div class="name"><img src="{mark}" alt="Split bear">BEAR <span>WATCH</span></div>
 <div class="sub">Market moves at a glance</div></div>
 <img class="dial" src="{chart}" alt="Chart view with sample prices"></main>"""
    output = ROOT / "docs/header-banner-trend.png"
    if not branding._render_with_playwright(page, output):
        branding._render_with_chromium_cli(page, output)
    # Preserve the original URL used in family registries and the companion WebP.
    (output.parent / "header-banner.png").write_bytes(output.read_bytes())
    with Image.open(output) as img:
        img.save(output.with_suffix(".webp"), quality=92, method=6)


if __name__ == "__main__":
    main()
