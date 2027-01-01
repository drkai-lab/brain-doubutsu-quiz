#!/usr/bin/env python3
# Build photos/photos.bin (320x320 RGB565), src/species.h, PHOTO_CREDITS.md
# from photos/ueno/*.json collected by collect_ueno_photos.py.
import json, glob, os, struct, hashlib, re, io
BAD = re.compile(r'(plate|book|page|building|entrance|habitat|landscape|BHL|archive|scan|print|illustration|drawing|painting|engraving|map|diagram|skeleton|skull|stamp|coin|logo|museum|specimen|taxidermy|figure|fig\.|preserved|sketch|lithograph|hockey|football|sport|stade)', re.I)
from PIL import Image

SIZE = 384
QUALITY = 93
MAX_BYTES = 965 * 1000 * 1000

def hiragana(name):
    name = name.split("（")[0].strip()
    out = []
    for ch in name:
        o = ord(ch)
        if 0x30A1 <= o <= 0x30F6:
            out.append(chr(o - 0x60))
        else:
            out.append(ch)
    return "".join(out)


TIER0 = set("""asian-elephant alpaca domestic-horse emu domestic-rabbit hippopotamus
giraffe african-penguin oriental-small-clawed-otter striped-skunk snowy-owl
harbor-seal red-crowned-crane japanese-black-bear domestic-guinea-pig
sumatran-tiger western-lowland-gorilla japanese-macaque shoebill
american-flamingo polar-bear pallas-cat goat eurasian-otter styans-red-panda
ring-tailed-lemur saltwater-crocodile galapagos-tortoise american-bison
south-american-tapir black-tailed-prairie-dog eastern-black-rhinoceros
ural-owl japanese-squirrel bewicks-swan""".split())
TIER2 = set("""aye-aye anakatamaimai white-mantled-black-colobus gila-monster
inca-tern emerald-tree-boa bonin-flying-fox black-necked-crane harvest-mouse
japanese-wood-pigeon red-headed-wood-pigeon lady-amhersts-pheasant
ryukyu-flying-fox collared-peccary black-lemur black-and-white-ruffed-lemur
cape-hyrax edwards-pheasant african-white-backed-vulture
chinese-bamboo-partridge lesser-bushbaby greater-slow-loris
tokyo-daruma-pond-frog leschenaults-rousette tokyo-salamander
west-african-dwarf-crocodile palawan-peacock-pheasant
brush-tailed-rat-kangaroo de-brazzas-monkey temmincks-tragopan
northern-bald-ibis wattled-crane false-gharial miyako-grass-lizard
european-glass-lizard lidths-jay lesser-slow-loris cotton-top-tamarin""".split())
FISH_TIER0 = set("カクレクマノミ マンボウ マイワシ ドジョウ ミナミメダカ キンメダイ ホッケ スケトウダラ シロワニ レモンザメ ネコザメ トラフザメ イタチザメ シロシュモクザメ アカシュモクザメ ナースシャーク エポレットシャーク テンジクザメ（シロボシテンジク） ポートジャクソンシャーク ノコギリザメ".split())
FISH_TIER2 = set("アナカタマイマイ バンデッドサンドキャットシャーク ストライプドキャットシャーク ブラウンシャイシャーク スモールスポッテッドキャットシャーク オーストラリアンマーブルキャットシャーク バリキャットシャーク サラワクスウェルシャーク オーストラリアンスウェルシャーク スペックルドカーペットシャーク アラビアンカーペットシャーク タッセルドウォビゴング スポッテッドウォビゴング ノーザンウォビゴング クレステッドブルヘッドシャーク ショートテールナースシャーク サンゴトラザメ ニホンヤモリザメ イモリザメ ブラインドシャーク エイラクブカ タイワンザメ クロヘリメジロザメ スミツキザメ カマストガリザメ コロザメ サメガレイ ケムシカジカ オールドワイフ イロカエルアンコウ".split())
def tier_of(slug, name=""):
    if name in FISH_TIER0: return 0
    if name in FISH_TIER2: return 2
    return 0 if slug in TIER0 else 2 if slug in TIER2 else 1

import sys
SP_JSON = sys.argv[1] if len(sys.argv) > 1 else "photos/ueno_species.json"
PH_DIR = sys.argv[2] if len(sys.argv) > 2 else "photos/ueno"
BIN_OUT = sys.argv[3] if len(sys.argv) > 3 else "photos/photos.bin"
HDR_OUT = sys.argv[4] if len(sys.argv) > 4 else "src/species.h"
CRED_OUT = sys.argv[5] if len(sys.argv) > 5 else "PHOTO_CREDITS.md"
species = json.load(open(SP_JSON))
entries = []
for i, sp in enumerate(species):
    path = f"{PH_DIR}/{i:03d}_{sp['slug']}.json"
    photos = []
    if os.path.exists(path):
        photos = json.load(open(path))["photos"]
    # drop ND (no-derivatives: cropping is not allowed) and dupes
    seen, kept = set(), []
    for p in photos:
        if sp["name"] == "ホッケ" and p["title"].startswith("File:"):
            continue  # Commons "ホッケ" hits are field hockey, not the fish
        if "ND" in p["license"].upper() or BAD.search(p["title"]):
            continue
        if p.get("sha") in seen:
            continue
        seen.add(p.get("sha"))
        if os.path.exists(p["file"]):
            kept.append(p)
    entries.append((sp, kept))

total = sum(len(k) for _, k in entries)
per_photo = SIZE * SIZE * 2
print("species", len(entries), "photos", total)
for sp, k in entries:
    if len(k) < 5:
        print("few:", sp["name"], len(k))


os.makedirs("photos", exist_ok=True)
# encode all photos first, then write header + index + JPEG blobs
blobs = []          # per species list of jpeg bytes
for sp, kept in entries:
    lst = []
    for p in kept:
        try:
            img = Image.open(p["file"]).convert("RGB")
        except Exception as e:
            print("bad image", p["file"], e)
            continue
        w, h = img.size
        side = min(w, h)
        img = img.crop(((w - side) // 2, (h - side) // 2,
                        (w + side) // 2, (h + side) // 2))
        img = img.resize((SIZE, SIZE), Image.LANCZOS)
        buf = io.BytesIO()
        img.save(buf, "JPEG", quality=QUALITY, optimize=True)
        lst.append(buf.getvalue())
        p["_included"] = True
    blobs.append(lst)
    print(sp["name"], len(lst))
total = sum(len(x) for x in blobs)
offsets, counts = [], []
idx = 0
for lst in blobs:
    offsets.append(idx)
    counts.append(len(lst))
    idx += len(lst)
header = 16
index_bytes = total * 8
with open(BIN_OUT, "wb") as binf:
    binf.write(b"DBQJ" + struct.pack("<III", len(entries), SIZE, total))
    pos = header + index_bytes
    for lst in blobs:
        for b in lst:
            binf.write(struct.pack("<II", pos, len(b)))
            pos += len(b)
    for lst in blobs:
        for b in lst:
            binf.write(b)
print("bin bytes", os.path.getsize(BIN_OUT))

names = [hiragana(sp["name"]) for sp, _ in entries]
with open(HDR_OUT, "w") as f:
    f.write("/* generated by tools/make_ueno_bin.py - Ueno Zoo species */\n")
    f.write(f"#define NANIMALS {len(entries)}\n")
    f.write("static const char *%s_names[%s_N] = {\n" % (P, P))
    for n in names:
        f.write(f'    "{n}",\n')
    f.write("};\n")
    f.write("static const int %s_count[%s_N] = {" % (P, P))
            + ",".join(str(c) for c in counts) + "};\n")
    f.write("static const int %s_offset[%s_N] = {" % (P, P))
            + ",".join(str(o) for o in offsets) + "};\n")
    f.write("static const int %s_tier[%s_N] = {" % (P, P))
            + ",".join(str(tier_of(sp["slug"], sp["name"])) for sp, _ in entries) + "};\n")

with open(CRED_OUT, "w") as f:
    f.write("# 写真の出典\n\n")
    f.write("写真はすべて Wikimedia Commons の再配布可能なライセンス"
            "（Public domain / CC0 / CC BY / CC BY-SA 等）のものです。"
            "正方形への切り取りと縮小を行っています。\n\n")
    for (sp, kept), c in zip(entries, counts):
        f.write(f"## {sp['name']}（{c}枚）\n\n")
        for p in kept:
            if not p.get("_included"):
                continue
            title = p["title"].replace("File:", "")
            f.write(f"- [{title}]({p['page']}) — {p['license']}"
                    + (f", {p['artist']}" if p.get("artist") else "") + "\n")
        f.write("\n")
print("wrote", HDR_OUT, CRED_OUT)
