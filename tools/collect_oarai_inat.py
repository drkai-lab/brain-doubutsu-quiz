#!/usr/bin/env python3
# iNaturalist CC0 photos for Oarai fish species with few/no PD photos.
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
    if len(have) >= CAP:
        return
    r = get("https://api.inaturalist.org/v1/taxa", params={"q": sp["scientific"]})
    if not r or not r.ok:
        print(i, sp["name"], "no taxon"); return
    res = [x for x in r.json()["results"] if x["name"].lower() == sp["scientific"].lower()]
    if not res:
        print(i, sp["name"], "taxon mismatch"); return
    tid = res[0]["id"]
    found = []
    for page in (1, 2, 3):
        if len(have) + len(found) >= CAP: break
        r = get("https://api.inaturalist.org/v1/observations",
                params={"taxon_id": tid, "license": "cc0", "photos": "true",
                        "per_page": 50, "page": page, "order_by": "votes"})
        if not r or not r.ok: break
        for obs in r.json()["results"]:
            for ph in obs.get("photos", []):
                if ph.get("license_code") != "cc0":
                    continue
                url = ph["url"].replace("square", "medium")
                found.append({"title": f"iNaturalist observation {obs['id']} photo {ph['id']}",
                              "license": "CC0", "artist": obs.get("user", {}).get("login", ""),
                              "page": f"https://www.inaturalist.org/observations/{obs['id']}",
                              "thumb": url, "width": 500, "height": 500})
                break  # one photo per observation
            if len(have) + len(found) >= CAP: break
        time.sleep(0.5)
    ddir = f"photos/oarai/{i:03d}_{sp['slug']}"
    os.makedirs(ddir, exist_ok=True)
    j = len(have)
    seen_sha = {p.get("sha") for p in have}
    for f in found:
        fp = f"{ddir}/i{j:02d}.jpg"; j += 1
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
print("inat done")
