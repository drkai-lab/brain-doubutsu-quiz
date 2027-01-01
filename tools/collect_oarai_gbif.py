#!/usr/bin/env python3
# GBIF CC0 occurrence photos for remaining Oarai fish species.
import requests, json, os, time, hashlib
from concurrent.futures import ThreadPoolExecutor
HDR = {"User-Agent": "brain-osakana-quiz/1.0 (AppWizz Kai; CC0 photo collection)"}
CAP = 30

def get(url, **kw):
    for a in range(5):
        try:
            r = requests.get(url, headers=HDR, timeout=40, **kw)
            if r.status_code == 429:
                time.sleep(10 + a * 10); continue
            return r
        except Exception as e:
            print("retry", a, e); time.sleep(3 + a * 3)
    return None

def work(pair):
    i, sp = pair
    path = f"photos/oarai/{i:03d}_{sp['slug']}.json"
    data = json.load(open(path)) if os.path.exists(path) else {"species": sp, "photos": []}
    have = data["photos"]
    if len(have) >= 10:
        return
    r = get("https://api.gbif.org/v1/species/match", params={"name": sp["scientific"]})
    if not r or not r.ok or not r.json().get("usageKey"):
        print(i, sp["name"], "no gbif match"); return
    key = r.json()["usageKey"]
    found = []
    for offset in (0, 100, 200):
        if len(have) + len(found) >= CAP: break
        r = get("https://api.gbif.org/v1/occurrence/search",
                params={"taxonKey": key, "mediaType": "StillImage",
                        "license": "CC0_1_0", "limit": 100, "offset": offset})
        if not r or not r.ok: break
        for occ in r.json().get("results", []):
            for m in occ.get("media", []):
                if "CC0" not in (m.get("license") or "") and "publicdomain/zero" not in (m.get("license") or ""):
                    continue
                url = m.get("identifier")
                if not url or not url.startswith("http"):
                    continue
                found.append({"title": f"GBIF occurrence {occ.get('key')}",
                              "license": "CC0", "artist": m.get("creator") or "",
                              "page": f"https://www.gbif.org/occurrence/{occ.get('key')}",
                              "thumb": url, "width": 500, "height": 500})
                break
            if len(have) + len(found) >= CAP: break
        time.sleep(0.5)
    ddir = f"photos/oarai/{i:03d}_{sp['slug']}"
    os.makedirs(ddir, exist_ok=True)
    j = len(have)
    seen_sha = {p.get("sha") for p in have}
    for f in found:
        fp = f"{ddir}/g{j:02d}.jpg"; j += 1
        r = get(f["thumb"])
        if r and r.ok and len(r.content) > 8000:
            sha = hashlib.sha1(r.content).hexdigest()
            if sha in seen_sha: continue
            seen_sha.add(sha)
            open(fp, "wb").write(r.content)
            f["file"] = fp; f["sha"] = sha
            have.append(f)
        time.sleep(0.15)
    data["photos"] = have
    json.dump(data, open(path, "w"), ensure_ascii=False, indent=1)
    print(i, sp["name"], "->", len(have), flush=True)

species = json.load(open("photos/oarai_species.json"))
with ThreadPoolExecutor(4) as ex:
    list(ex.map(work, enumerate(species)))
print("gbif done")
