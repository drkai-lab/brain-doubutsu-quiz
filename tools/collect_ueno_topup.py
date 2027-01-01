#!/usr/bin/env python3
# Second pass for species with few photos: Japanese name, genus,
# slug words, and every redistributable license (PD/CC0/CC BY*/GFDL/FAL).
import requests, json, os, re, time, hashlib
from concurrent.futures import ThreadPoolExecutor
API = "https://commons.wikimedia.org/w/api.php"
HDR = {"User-Agent": "brain-doubutsu-quiz/2.0 (AppWizz Kai; free-license photo collection)"}
BAD = re.compile(r"(map|range|distribution|skeleton|skull|stamp|coin|logo|diagram|illustration|drawing|painting|engraving|lithograph|poster|sign|label|museum|specimen|taxidermy|egg|nest|track|footprint)", re.I)
CAP = 55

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
    return list(((d.get("query") or {}).get("pages") or {}).values())

def license_ok(lic):
    u = lic.upper()
    if "ND" in u:  # no-derivatives: cropping not allowed
        return False
    return (lic.lower().startswith("public domain") or u.startswith("CC0")
            or u.startswith("CC BY") or u.startswith("GFDL")
            or u.startswith("FAL") or "no restrictions" in lic.lower())

def work(pair):
    i, sp = pair
    path = f"photos/ueno/{i:03d}_{sp['slug']}.json"
    data = json.load(open(path)) if os.path.exists(path) else {"species": sp, "photos": []}
    have = data["photos"]
    if len(have) >= 55:
        return
    seen = {p["title"] for p in have}
    terms = []
    jp = sp["name"].split("（")[0]
    terms.append(jp)
    if "（" in sp["name"]:
        terms.append(sp["name"].split("（")[1].rstrip("）"))
    if sp["scientific"]:
        terms.append(sp["scientific"])
    if sp["english"]:
        terms.append(sp["english"])
    found = []
    for term in terms:
        for offset in (0, 50, 100, 150, 200, 250, 300, 350, 400):
            if len(have) + len(found) >= CAP: break
            for p in search(f'"{term}" filetype:bitmap', offset):
                title = p.get("title", "")
                if title in seen or BAD.search(title): continue
                ii = (p.get("imageinfo") or [{}])[0]
                if ii.get("mime") not in ("image/jpeg", "image/png"): continue
                w, h = ii.get("width", 0), ii.get("height", 0)
                if w < 500 or h < 400 or not (0.45 < w / max(h, 1) < 2.2): continue
                em = ii.get("extmetadata") or {}
                lic = ((em.get("LicenseShortName") or {}).get("value") or "").strip()
                if not license_ok(lic): continue
                seen.add(title)
                artist = re.sub(r"<[^>]+>", "", (em.get("Artist") or {}).get("value") or "").strip()
                found.append({"title": title, "license": lic, "artist": artist[:120],
                              "page": ii.get("descriptionurl"), "thumb": ii.get("thumburl"),
                              "width": w, "height": h})
                if len(have) + len(found) >= CAP: break
            time.sleep(0.2)
    ddir = f"photos/ueno/{i:03d}_{sp['slug']}"
    os.makedirs(ddir, exist_ok=True)
    j = len(have)
    for f in found:
        ext = ".png" if f["thumb"].lower().endswith(".png") else ".jpg"
        fp = f"{ddir}/x{j:02d}{ext}"; j += 1
        for a in range(4):
            try:
                r = requests.get(f["thumb"], headers=HDR, timeout=40)
                if r.status_code == 200 and len(r.content) > 8000:
                    open(fp, "wb").write(r.content)
                    f["file"] = fp; f["sha"] = hashlib.sha1(r.content).hexdigest()
                    have.append(f); break
            except Exception:
                time.sleep(2 + a * 2)
        time.sleep(0.15)
    data["photos"] = have
    json.dump(data, open(path, "w"), ensure_ascii=False, indent=1)
    print(i, sp["name"], "->", len(have), flush=True)

species = json.load(open("photos/ueno_species.json"))
with ThreadPoolExecutor(6) as ex:
    list(ex.map(work, enumerate(species)))
print("extra done")
