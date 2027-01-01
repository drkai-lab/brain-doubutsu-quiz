import requests, re, json, html, time
d = json.load(open("photos/ueno_list_raw.json"))
out = []
s = requests.Session(); s.headers["User-Agent"] = "Mozilla/5.0 (brain-doubutsu-quiz research)"
for it in d["items"]:
    name = it["heading"]
    if "現在は飼育していません" in name:
        print("skip", name); continue
    url = "https://www.tokyo-zoo.net" + it["href"]
    for attempt in range(6):
        try:
            t = s.get(url, timeout=30).content.decode("utf-8", "replace"); break
        except Exception as e:
            print("retry", name, attempt, e); time.sleep(3 + attempt * 3)
    else:
        t = ""
    text = html.unescape(re.sub(r"<[^>]+>", " ", t))
    text = re.sub(r"\s+", " ", text)
    sci = None
    m = re.search(re.escape(name.split("（")[0]) + r"\s+([A-Z][a-z]+ [a-z][a-z\-]+(?: [a-z][a-z\-]+)?)", text)
    if m: sci = m.group(1)
    eng = None
    m = re.search(r"英名\s+([A-Za-z][A-Za-z '\-]+?)\s+(?:分布|すみか|大きさ)", text)
    if m: eng = m.group(1).strip()
    slug = it["href"].split("/")[-2]
    out.append({"name": name, "species": it["species"], "slug": slug,
                "scientific": sci, "english": eng, "url": url})
    print(name, "|", sci, "|", eng)
    time.sleep(0.5)
json.dump(out, open("photos/ueno_species.json", "w"), ensure_ascii=False, indent=1)
print(len(out), "species;", sum(1 for x in out if not x["scientific"]), "without scientific")
