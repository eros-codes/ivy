"""board.json + viewer_template.html -> perfboard.html (one self-contained page)."""
import json
import sys

COLS = "ABCDEFGHIJKLMNOP"


def hn(x, y):
    return "%s%d" % (COLS[x], y + 1)


def info_html(d):
    W, H, P = d["W"], d["H"], d["pitch"]
    U = d["upper"]
    parts = d["parts"]
    top = {(0, "A"): 0, (0, "B"): 0, (1, "A"): 0}
    for p in parts:
        for b in p["bodies"]:
            k = (p["lvl"], p["side"])
            if not b["label"].startswith("(") and k in top:
                top[k] = max(top[k], b["z1"])
    above = U["gap"] + 1.6 + top[(1, "A")]
    total = top[(0, "B")] + 1.6 + above
    from collections import Counter
    kinds = Counter((x["lvl"], x["kind"]) for x in d["conns"])
    h = []
    h.append("<h3>اندازه</h3>")
    h.append("طبقه‌ی پایین: <span class='ltr'>%d × %d</span> سوراخ = <span class='ltr'>%.1f × %.1f mm</span>؛ "
             "طبقه‌ی بالا: <span class='ltr'>%d × %d</span> سوراخ = <span class='ltr'>%.1f × %.1f mm</span> "
             "(ESP خودش ۲۷ × ۴۰٫۵ است و از دو طرف بیرون می‌زند). طبقه‌ی بالا <span class='ltr'>%.1f mm</span> بالاتر از طبقه‌ی پایین است "
             "(ارتفاع سوکت مادگی). بلندترین چیز بالای طبقه‌ی پایین: لنز دوربین، حدود <span class='ltr'>%.0f mm</span>؛ زیر آن: حدود "
             "<span class='ltr'>%.0f mm</span>. ضخامت کل حدود <span class='ltr'>%.0f mm</span>."
             % (W, H, W * P, H * P, U["W"], U["H"], U["W"] * P, U["H"] * P, U["gap"], above, top[(0, "B")], total))
    h.append("<h3>جهت و نام سوراخ‌ها</h3>")
    h.append("هر برد نام‌گذاری خودش را دارد: ستون‌ها از A و ردیف‌ها از ۱. رو A رویی است که قطعه‌ها رویش می‌نشینند؛ وقتی رو A جلوی توست و سمت "
             "دوربین ESP بالاست، A1 گوشه‌ی بالا‑چپ است. وقتی برد را چپ‑راست برمی‌گردانی (رو B)، A1 بالا‑راست می‌افتد. "
             "A1 طبقه‌ی بالا درست بالای %s طبقه‌ی پایین است." % (COLS[U["x0"]] + str(U["y0"] + 1)))
    h.append("<h3>اتصال‌ها</h3>")
    h.append("طبقه‌ی پایین: %d پل لحیم، %d مسیر لحیم و %d سیم نازک روکش‌دار. طبقه‌ی بالا: %d پل لحیم. "
             "رنگ هر اتصال رنگ شبکه‌اش است؛ روی هر چیزی بزن تا کل شبکه‌اش روشن شود."
             % (kinds[(0, "bridge")], kinds[(0, "trail")], kinds[(0, "wire")], kinds[(1, "bridge")]))
    leg = sorted({c["net"] for c in d["conns"]})
    h.append("<div class='legend'>" + "".join("<span><i style='background:%s'></i>%s</span>" % (d["colors"].get(n, "#999"), n) for n in leg) + "</div>")
    h.append("<h3>قطعه‌ها</h3><table>")
    lv = ["پایین", "بالا"]
    for p in parts:
        if p["kind"] == "pad":
            continue
        h.append("<tr><td class='ltr'>%s</td><td>%s</td><td>%s · رو %s</td><td class='ltr'>%s</td></tr>" % (
            p["ref"], p["title"], lv[p["lvl"]], p["side"], " ".join("%s=%s" % (q["name"], q["hole"]) for q in p["pins"])))
    h.append("</table>")
    h.append("<h3>پدهای سیم بیرونی (طبقه‌ی پایین)</h3><table><tr><th>ماژول</th><th>پایه</th><th>سوراخ</th><th>شبکه</th></tr>")
    for p in parts:
        if p["kind"] != "pad":
            continue
        g, lab = p["note"], p["title"][len(p["note"]) + 1:]
        q = p["pins"][0]
        h.append("<tr><td>%s</td><td class='ltr'>%s</td><td class='ltr'>%s</td><td class='ltr'>%s</td></tr>" % (g, lab, q["hole"], q["net"]))
    h.append("</table>")
    h.append(EXTRA)
    return "\n".join(h)


EXTRA = open("info_extra.html").read() if __name__ == "__main__" else ""

if __name__ == "__main__":
    d = json.load(open(sys.argv[1]))
    t = open("viewer_template.html").read()
    t = t.replace("/*DATA*/null", json.dumps(d, ensure_ascii=False))
    t = t.replace('/*INFO*/""', json.dumps(info_html(d), ensure_ascii=False))
    open(sys.argv[2], "w").write(t)
    print("wrote", sys.argv[2], len(t))
