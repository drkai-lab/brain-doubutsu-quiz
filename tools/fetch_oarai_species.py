import requests, re, html, json, time
s = requests.Session(); s.headers["User-Agent"] = "Mozilla/5.0"
out = []
# official shark list (56) with detail pages for scientific names
urls = []
t = s.get("https://www.aquaworld-oarai.com/shark-list-sitemap.xml", timeout=30).text
urls = re.findall(r"<loc>(https://www\.aquaworld-oarai\.com/shark-list/[^<]+)</loc>", t)
print("shark urls", len(urls))
for u in urls:
    for a in range(4):
        try:
            page = s.get(u, timeout=30).content.decode("utf-8", "replace"); break
        except Exception:
            time.sleep(2 + a * 2)
    text = html.unescape(re.sub(r"<[^>]+>", " ", page))
    text = re.sub(r"\s+", " ", text)
    slug = u.rstrip("/").split("/")[-1]
    sci = slug.replace("-", " ").capitalize()
    # name: title tag before |
    m = re.search(r"<title>([^<|]+)", page)
    name = m.group(1).strip() if m else slug
    name = re.sub(r"\s*展示中\s*$", "", name)
    shown = "展示中" in text[:4000]
    out.append({"name": name, "slug": slug, "scientific": sci,
                "english": None, "group": "shark", "shown": shown, "url": u})
    print(name, sci, shown)
    time.sleep(0.3)
json.dump(out, open("photos/oarai_sharks.json", "w"), ensure_ascii=False, indent=1)
print(len(out), "sharks,", sum(1 for x in out if x["shown"]), "shown")
