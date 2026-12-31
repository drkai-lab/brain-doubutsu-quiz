#!/usr/bin/env python3
import json, os, time, urllib.parse, urllib.request
ANIMALS = {
 "inu":["dog portrait","puppy","dog head"], "neko":["cat portrait","kitten","cat head"],
 "zou":["elephant","african elephant"], "lion":["lion","male lion"],
 "panda":["giant panda","panda"], "usagi":["rabbit","bunny"],
 "buta":["pig","piglet"], "kaeru":["frog","tree frog"],
 "kuma":["bear","brown bear"], "penguin":["penguin","emperor penguin"],
 "kirin":["giraffe"], "saru":["monkey","macaque"],
}
UA={"User-Agent":"brain-doubutsu-quiz/1.0 (github drkai-lab)"}
def api(params):
    url="https://commons.wikimedia.org/w/api.php?"+urllib.parse.urlencode(params)
    for attempt in range(3):
        try:
            return json.load(urllib.request.urlopen(urllib.request.Request(url,headers=UA),timeout=30))
        except Exception as e:
            print(" retry",e); time.sleep(3*(attempt+1))
    return {}
out={}
for key,queries in ANIMALS.items():
    seen={}; 
    for q in queries:
        data=api({"action":"query","format":"json","generator":"search",
          "gsrsearch":q+" filetype:bitmap","gsrnamespace":6,"gsrlimit":50,
          "prop":"imageinfo","iiprop":"url|size|mime|extmetadata","iiurlwidth":320})
        for page in (data.get("query",{}).get("pages",{}) or {}).values():
            ii=(page.get("imageinfo") or [{}])[0]; em=ii.get("extmetadata",{})
            lic=(em.get("LicenseShortName",{}) or {}).get("value","")
            if lic not in ("CC0","Public domain"): continue
            if ii.get("mime")!="image/jpeg": continue
            if min(ii.get("width",0),ii.get("height",0))<600: continue
            seen[page["title"]]={"title":page["title"],"license":lic,
              "artist":(em.get("Artist",{}) or {}).get("value",""),
              "page":ii.get("descriptionurl",""),"thumb":ii.get("thumburl",""),
              "url":ii.get("url",""),"w":ii.get("width"),"h":ii.get("height")}
        time.sleep(1)
    out[key]=list(seen.values())[:10]
    print(key,len(out[key]))
json.dump(out,open(os.path.expanduser("~/workspace/brain-animal-quiz/photos/candidates.json"),"w"),ensure_ascii=False,indent=1)
