#!/usr/bin/env python3
# Collect PD/CC0 photos per Ueno species from Wikimedia Commons.
import requests, json, os, re, time, hashlib
API = "https://commons.wikimedia.org/w/api.php"
HDR = {"User-Agent": "brain-doubutsu-quiz/2.0 (AppWizz Kai; PD/CC0 photo collection)"}
TEMPLATES = ["CC0", "PD-self", "PD-USGov", "PD-USGov-FWS", "PD-old", "PD-author"]
BAD = re.compile(r"(map|range|distribution|skeleton|skull|stamp|coin|logo|diagram|illustration|drawing|painting|engraving|lithograph|poster|sign|label|museum|specimen|taxidermy|egg|nest|track|footprint|droppings|feces)", re.I)
CAP = 45

def api(params):
    for a in range(6):
        try:
            r = requests.get(API, params=params, headers=HDR, timeout=40)
            if r.status_code == 429:
                time.sleep(10 + a * 10); continue
            return r.json()
        except Exception as e:
            print("api retry", a, e); time.sleep(3 + a * 3)
    return {}

def search(q, offset=0):
    d = api({"action": "query", "format": "json", "generator": "search",
             "gsrsearch": q, "gsrnamespace": 6, "gsrlimit": 50, "gsroffset": offset,
             "prop": "imageinfo", "iiprop": "url|size|mime|extmetadata",
             "iiurlwidth": 640})
    pages = (d.get("query") or {}).get("pages") or {}
    return list(pages.values())

def license_ok(ii):
    em = ii.get("extmetadata") or {}
    lic = ((em.get("LicenseShortName") or {}).get("value") or "").strip()
    u = lic.upper()
    return (lic.lower().startswith("public domain") or u.startswith("CC0")
            or u.startswith("CC BY")), lic

def collect(sp):
    terms = []
    if sp["scientific"]: terms.append(sp["scientific"])
    if sp["english"]: terms.append(sp["english"])
    found, seen = [], set()
    for term in terms:
        for offset in (0, 50, 100, 150, 200, 250):
            if len(found) >= CAP: break
            for p in search(f'"{term}" filetype:bitmap', offset):
                title = p.get("title", "")
                if title in seen or BAD.search(title): continue
                ii = (p.get("imageinfo") or [{}])[0]
                if ii.get("mime") not in ("image/jpeg", "image/png"): continue
                w, h = ii.get("width", 0), ii.get("height", 0)
                if w < 500 or h < 400 or not (0.45 < w / max(h, 1) < 2.2): continue
                ok, lic = license_ok(ii)
                if not ok: continue
                seen.add(title)
                em = ii.get("extmetadata") or {}
                artist = re.sub(r"<[^>]+>", "", (em.get("Artist") or {}).get("value") or "").strip()
                found.append({"title": title, "license": lic, "artist": artist[:120],
                              "page": ii.get("descriptionurl"), "thumb": ii.get("thumburl"),
                              "width": w, "height": h})
                if len(found) >= CAP: break
            time.sleep(0.2)
    return found

os.makedirs("photos/ueno", exist_ok=True)
species = json.load(open("photos/ueno_species.json"))
def work(pair):
        i, sp = pair
        path = f"photos/ueno/{i:03d}_{sp['slug']}.json"
        if os.path.exists(path):
            print(i, sp["name"], "cached"); return
        found = collect(sp)
        # download thumbs
        ddir = f"photos/ueno/{i:03d}_{sp['slug']}"
        os.makedirs(ddir, exist_ok=True)
        kept = []
        for j, f in enumerate(found):
            ext = ".png" if f["thumb"].lower().endswith(".png") else ".jpg"
            fp = f"{ddir}/{j:02d}{ext}"
            for a in range(4):
                try:
                    r = requests.get(f["thumb"], headers=HDR, timeout=40)
                    if r.status_code == 200 and len(r.content) > 8000:
                        open(fp, "wb").write(r.content)
                        f["file"] = fp; f["sha"] = hashlib.sha1(r.content).hexdigest()
                        kept.append(f); break
                except Exception:
                    time.sleep(2 + a * 2)
            time.sleep(0.15)
        json.dump({"species": sp, "photos": kept}, open(path, "w"), ensure_ascii=False, indent=1)
        print(i, sp["name"], len(kept), flush=True)
from concurrent.futures import ThreadPoolExecutor
with ThreadPoolExecutor(6) as ex: list(ex.map(work, enumerate(species)))
print("done")
