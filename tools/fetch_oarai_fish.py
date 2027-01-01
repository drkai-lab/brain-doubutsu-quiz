import requests, json, time, re
fish = "アブラボウズ イロカエルアンコウ エゾメバル オールドワイフ カクレクマノミ カナガシラ キツネメバル キンメダイ クロソイ ケムシカジカ コガネガレイ サメガレイ シマゾイ スケトウダラ ホッケ マイワシ マンボウ ムラソイ ユメカサゴ タイリクバラタナゴ タモロコ ドジョウ ミナミメダカ モツゴ メガネカスベ".split()
s = requests.Session(); s.headers["User-Agent"] = "brain-osakana-quiz research"

def get(url, **kw):
    for a in range(6):
        try:
            return s.get(url, timeout=30, **kw)
        except Exception as e:
            print("retry", a, e); time.sleep(3 + a * 3)
    return None

out = []
for name in fish:
    r = get("https://ja.wikipedia.org/w/api.php",
            params={"action": "query", "format": "json", "titles": name,
                    "prop": "pageprops", "redirects": 1})
    sci = None
    if r:
        p = list(r.json()["query"]["pages"].values())[0]
        qid = (p.get("pageprops") or {}).get("wikibase_item")
        if qid:
            w = get(f"https://www.wikidata.org/wiki/Special:EntityData/{qid}.json")
            if w:
                claims = w.json()["entities"][qid].get("claims", {})
                if "P225" in claims:
                    sci = claims["P225"][0]["mainsnak"]["datavalue"]["value"]
    slug = re.sub(r"[^a-z0-9]+", "-", (sci or name).lower()).strip("-")
    out.append({"name": name, "slug": slug, "scientific": sci,
                "english": None, "group": "fish"})
    print(name, sci, flush=True)
    time.sleep(0.3)

sharks = json.load(open("photos/oarai_sharks.json"))
# fix the one slug that was a percent-encoded Japanese name
for x in sharks:
    if "%" in x["scientific"]:
        x["scientific"] = "Orectolobus maculatus"  # スペックルドカーペットシャーク
    x["name"] = x["name"].replace("(幼魚)", "")
allsp = out + sharks
# dedupe by name
seen, uniq = set(), []
for x in allsp:
    if x["name"] in seen: continue
    seen.add(x["name"]); uniq.append(x)
json.dump(uniq, open("photos/oarai_species.json", "w"), ensure_ascii=False, indent=1)
print(len(uniq), "species total")
