"""Measure actual rasterized specimens, excluding their borders and labels.
These are regression proxies, not a score of artistic merit."""
import json, pathlib, sys
from PIL import Image
root=pathlib.Path(sys.argv[1])
manifest=json.loads((root/"manifest.json").read_text())
result={}
for page in manifest:
    im=Image.open(root/(page["stem"]+".png")).convert("RGB")
    sx,sy=im.width/page["width"],im.height/page["height"]
    for c in page["labels"]:
        x,y=c["x"],c["y"]
        crop=im.crop((round((x+4)*sx),round((y+28)*sy),round((x+281)*sx),round((y+126)*sy)))
        marks=[1-(r*.2126+g*.7152+b*.0722)/255 for r,g,b in crop.getdata()]
        result[page["stem"]+"/"+c["label"]]={"ink_mass":round(sum(marks),2),"marked_pixels":sum(v>0.025 for v in marks),"dark_pixels":sum(v>0.30 for v in marks),"peak_darkness":round(max(marks),4)}
(root/"metrics.json").write_text(json.dumps(result,indent=2))
for key,v in result.items():
    if any(s in key for s in ("Full pressure","Light pressure","Opacity 25%","Flow 25%","Single dot")):
        print(key,json.dumps(v))
# A real mark must exist, full-pressure graphite must clearly exceed light
# pressure, and lower-opacity graphite must reduce optical ink mass.
def mass(name,label): return result[name+"/"+label]["ink_mass"]
assert all(v["ink_mass"]>0 for k,v in result.items() if not any(s in k for s in ("Smooth base 0%","Edge pigment 100%")))
assert mass("graphite-1","Full pressure / 1.0")>3*mass("graphite-1","Light pressure / 0.15")
assert mass("graphite-1","Opacity 25%")<mass("graphite-1","Default / pressure ramp")
