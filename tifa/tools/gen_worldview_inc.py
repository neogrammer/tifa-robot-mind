# Usage: python3 tools/gen_worldview_inc.py .   (from the tifa folder; run after editing worldview.json)
# Writes src/worldview_default.inc from worldview.json: the built-in copy.
import pathlib, sys
root = pathlib.Path(sys.argv[1])
text = (root / "worldview.json").read_text()
assert ')wv"' not in text
out = ("// The built-in copy of worldview.json (generated from it; the tools prefer\n"
       "// the file itself when there is one).\n"
       "const char* const kDefaultWorldviewText = R\"wv(" + text + ")wv\";\n")
(root / "src" / "worldview_default.inc").write_text(out)
print("wrote", len(text), "bytes")
