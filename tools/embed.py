"""Pack the complete offline UI into read-only firmware data."""
import gzip
import base64
from pathlib import Path
import sys

def embed(target):
    root = Path(__file__).resolve().parent.parent / "web"
    page = (root / "index.html").read_text(encoding="utf-8")
    for tag, file in [("style", "style.css"), ("script", "app.js")]:
        marker = "<!-- " + file + " -->"
        assert page.count(marker) == 1
        page = page.replace(marker, "<" + tag + ">" +
                            (root / file).read_text(encoding="utf-8") + "</" + tag + ">")
    page = page.replace("@inter@", base64.b64encode((root / "inter.woff2").read_bytes()).decode("ascii"))
    page = page.replace("<!-- font-license -->", "<!--" + (root / "Inter-OFL.txt").read_text() + "-->")
    data = gzip.compress(page.encode("utf-8"), mtime=0)
    rows = [", ".join(map(str, data[i:i+24])) for i in range(0, len(data), 24)]
    header = "#pragma once\nstatic const unsigned char webAsset[] = {\n" + ",\n".join(rows) + "\n};\n"
    path = Path(target)
    path.parent.mkdir(exist_ok=True, parents=True)
    if not path.exists() or path.read_text() != header:
        path.write_text(header)

if __name__ == "__main__":
    embed(sys.argv[1])
