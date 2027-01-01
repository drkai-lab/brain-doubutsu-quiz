#!/usr/bin/env python3
# PD/CC0-only extra pass via hastemplate searches (NOAA/FWS/old books/iNat).
import requests, json, os, re, time, hashlib
from concurrent.futures import ThreadPoolExecutor
API = "https://commons.wikimedia.org/w/api.php"
HDR = {"User-Agent": "brain-osakana-quiz/1.0 (AppWizz Kai; PD photo collection)"}
BAD = re.compile(r"(map|range|distribution|skeleton|skull|stamp|coin|logo|diagram|poster|sign|label|museum|specimen|taxidermy|egg|nest|track)", re.I)
TEMPLATES = ["CC0", "PD-self", "PD-USGov", "PD-USGov-FWS", "PD-old", "PD-author", "PD-US", "PD-1923"]
CAP = 30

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

def search(q):
    d = api({"action": "query", "format": "json", "generator": "search",
             "gsrsearch": q, "gsrnamespace": 6, "gsrlimit": 50,
             "prop": "imageinfo", "iiprop": "url|size|mime|extmetadata",
             "iiurlwidth": 640})
    return list(((d.get("query") or {}).get("pages") or {}).values())

def work(pair):
    i, sp = pair
    path = f"photos/oarai/{i:03d}_{sp['slug']}.json"
    data = json.load(open(path)) if os.path.exists(path) else {"species": sp, "photos": []}
    have = data["photos"]
    if len(have) >= CAP:
        return
    seen = {p["title"] for p in have}
    terms = [sp["scientific"], sp["name"].split("（")[0]]
    found = []
    for term in terms:
        for tpl in TEMPLATES:
            if len(have) + len(found) >= CAP: break
            for p in search(f'hastemplate:"{tpl}" "{term}" filetype:bitmap'):
                title = p.get("title", "")
                if title in seen or BAD.search(title): continue
                ii = (p.get("imageinfo") or [{}])[0]
                if ii.get("mime") not in ("image/jpeg", "image/png"): continue
                w, h = ii.get("width", 0), ii.get("height", 0)
                if w < 400 or h < 300 or not (0.35 < w / max(h, 1) < 3.0): continue
                em = ii.get("extmetadata") or {}
                lic = ((em.get("LicenseShortName") or {}).get("value") or "").strip()
                u = lic.upper()
                if not (lic.lower().startswith("public domain") or u.startswith("CC0")
                        or "no restrictions" in lic.lower()):
                    continue
                seen.add(title)
                artist = re.sub(r"<[^>]+>", "", (em.get("Artist") or {}).get("value") or "").strip()
                found.append({"title": title, "license": lic, "artist": artist[:120],
                              "page": ii.get("descriptionurl"), "thumb": ii.get("thumburl"),
                              "width": w, "height": h})
                if len(have) + len(found) >= CAP: break
            time.sleep(0.2)
    ddir = f"photos/oarai/{i:03d}_{sp['slug']}"
    os.makedirs(ddir, exist_ok=True)
    j = len(have)
    for f in found:
        ext = ".png" if f["thumb"].lower().endswith(".png") else ".jpg"
        fp = f"{ddir}/p{j:02d}{ext}"; j += 1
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

species = json.load(open("photos/oarai_species.json"))
with ThreadPoolExecutor(6) as ex:
    list(ex.map(work, enumerate(species)))
print("pd extra done")
