#!/usr/bin/env python3
"""Render the kurocat.cc homepage and self-hosted download center (zh + en) from templates.

    python3 scripts/homepage/build.py

Inputs (this folder): template.html, download-template.html, zh.json, en.json, release.json,
        fonts/ZCOOLKuaiLe-Regular.ttf, ../../homepage/assets/skins/index.json
Outputs: homepage/index.html, homepage/en/index.html,
         homepage/download/index.html, homepage/en/download/index.html,
         homepage/download/download-manifest.json,
         homepage/assets/fonts/zcool-kuaile-subset.woff2 (only the glyphs the headlines use)

The skin wall comes from homepage/assets/skins/index.json; refresh it (and the images) with
`node scripts/homepage/render-skins.mjs` whenever the workshop gains skins.

Update release.json when a new version ships; the download links, sizes, checksums,
download-manifest.json and JSON-LD version all come from it. The FAQ list in each language
file feeds both the visible FAQ and the FAQPage JSON-LD, so they stay in sync.
"""
import hashlib
import html
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = {"zh": ROOT / "homepage" / "index.html", "en": ROOT / "homepage" / "en" / "index.html"}
DL_OUT = {"zh": ROOT / "homepage" / "download" / "index.html", "en": ROOT / "homepage" / "en" / "download" / "index.html"}
MG_OUT = {"zh": ROOT / "homepage" / "macos-guide" / "index.html", "en": ROOT / "homepage" / "en" / "macos-guide" / "index.html"}
MANIFEST_OUT = ROOT / "homepage" / "download" / "download-manifest.json"

ASSET_KEYS = {
    "mac": "mac", "win": "win",
    "debamd": "linDebAmd", "taramd": "linTarAmd",
    "debarm": "linDebArm", "tararm": "linTarArm",
}
ELECTRON_MAX_KB = 150 * 1024


def strip_tags(s):
    return re.sub(r"<[^>]+>", "", s)


def kb(n_bytes):
    return f"{int(n_bytes / 1024 + 0.5)} KB"  # half-up, so 818.5 KiB reads 819 KB everywhere


def mb(n_bytes):
    return f"{n_bytes / (1024 * 1024):.2f} MB"


def asset_hash():
    """Cache-busting key: changes whenever any shipped script, style or skin bundle changes."""
    h = hashlib.sha1()
    home = ROOT / "homepage"
    for name in ("site.css", "site.js", "download/download.css", "download/download.js",
                 "pet/spec.js", "pet/renderer.js", "pet/web-pet.js", "pet/skins.json",
                 "assets/skins/index.json"):
        p = home / name
        if p.exists():
            h.update(p.read_bytes())
    return h.hexdigest()[:10]


def release_values(rel):
    tag = rel["tag"]
    origin_ready = rel.get("originReady", True)
    v = {
        "version": rel["version"],
        "tag": tag,
        "date": rel["date"],
        "page_modified": rel.get("pageModified", rel["date"]),
        "mirror": rel["downloadPage"],
        "build": asset_hash(),
    }
    for short, key in ASSET_KEYS.items():
        a = rel["assets"][key]
        v[f"{short}_file"] = a["file"]
        v[f"{short}_size"] = kb(a["bytes"])
        v[f"{short}_size_mb"] = mb(a["bytes"])
        v[f"{short}_sha"] = a["sha256"]
        gh_url = rel["github"].format(tag=tag, file=a["file"])
        v[f"{short}_cn"] = rel["originFile"].format(tag=tag, file=a["file"]) if origin_ready else gh_url
        v[f"{short}_gh"] = gh_url
        v[f"{short}_ratio"] = f"{(a['bytes'] / 1024) / ELECTRON_MAX_KB:.5f}"
    return v


def write_download_manifest(rel):
    tag = rel["tag"]
    origin_ready = rel.get("originReady", True)
    manifest = {
        "schemaVersion": 1,
        "version": rel["version"],
        "tag": tag,
        "date": rel["date"],
        "originPathTemplate": rel["originFile"],
        "githubUrlTemplate": rel["github"],
        "releasePageUrl": rel["releasePage"].format(tag=tag),
        "assets": {},
    }
    for key, a in rel["assets"].items():
        gh_url = rel["github"].format(tag=tag, file=a["file"])
        manifest["assets"][key] = {
            "file": a["file"],
            "bytes": a["bytes"],
            "sha256": a["sha256"],
            "originUrl": rel["originFile"].format(tag=tag, file=a["file"]) if origin_ready else gh_url,
            "githubUrl": gh_url,
        }
    MANIFEST_OUT.parent.mkdir(parents=True, exist_ok=True)
    MANIFEST_OUT.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {MANIFEST_OUT.relative_to(ROOT)} ({MANIFEST_OUT.stat().st_size} bytes)")


def faq_html(items):
    out = []
    for i, (q, a) in enumerate(items):
        out.append(
            f'          <details class="qa"{" open" if i == 0 else ""}>\n'
            f'            <summary><span>{html.escape(q)}</span><svg class="i i-xs" aria-hidden="true"><use href="#i-down" /></svg></summary>\n'
            f'            <p>{html.escape(a)}</p>\n'
            f'          </details>'
        )
    return "\n".join(out)


def memorial_letter_html(paragraphs):
    out = []
    last = len(paragraphs) - 1
    for i, para in enumerate(paragraphs):
        cls = ' class="memorial-closing"' if i == last else ""
        out.append(f"        <p{cls}>{para}</p>")
    return "\n".join(out)


def memorial_actions_html(d):
    tr = d["memorial_tracker"]
    out = [
        f'        <a class="memorial-tracker" href="{html.escape(tr["url"])}" target="_blank" rel="noopener noreferrer">',
        f'          <div class="memorial-tracker-main">',
        f'            <span class="memorial-tracker-badge"><span class="memorial-live-dot" aria-hidden="true"></span>{html.escape(tr["badge"])}</span>',
        f'            <strong class="memorial-tracker-title">{html.escape(tr["title"])}</strong>',
        f'            <span class="memorial-tracker-desc">{html.escape(tr["desc"])}</span>',
        f'          </div>',
        f'          <span class="memorial-tracker-cta"><span>{html.escape(tr["cta"])}</span><svg class="i i-xs" aria-hidden="true"><use href="#i-out" /></svg></span>',
        f'        </a>',
    ]
    if d.get("memorial_quick_links"):
        out.append('        <div class="memorial-quick-links">')
        for ql in d["memorial_quick_links"]:
            out.append(
                f'          <a class="memorial-quick-link" href="{html.escape(ql["url"])}" target="_blank" rel="noopener noreferrer">'
                f'<span class="memorial-link-copy"><strong>{html.escape(ql["title"])}</strong><small>{html.escape(ql["desc"])}</small></span>'
                f'<svg class="i i-xs memorial-link-ico" aria-hidden="true"><use href="#i-out" /></svg></a>'
            )
        out.append('        </div>')
    out.append('        <ol class="memorial-steps">')
    for step in d["memorial_steps"]:
        out.append('          <li class="memorial-step">')
        out.append(
            f'            <div class="memorial-step-head">'
            f'<span class="memorial-step-tag">{html.escape(step["tag"])}</span>'
            f'<h5>{html.escape(step["title"])}</h5>'
            f'</div>'
        )
        if step.get("desc"):
            out.append(f'            <p class="memorial-step-desc">{step["desc"]}</p>')
        if step.get("links"):
            out.append('            <div class="memorial-links">')
            for link in step["links"]:
                ref_cls = " memorial-link-ref" if link.get("ref") else ""
                out.append(
                    f'              <a class="memorial-link{ref_cls}" href="{html.escape(link["url"])}" target="_blank" rel="noopener noreferrer">'
                    f'<span class="memorial-link-copy">'
                    f'<strong>{html.escape(link["title"])}</strong>'
                    f'<small>{html.escape(link["desc"])}</small>'
                    f'</span>'
                    f'<svg class="i i-xs memorial-link-ico" aria-hidden="true"><use href="#i-out" /></svg>'
                    f'</a>'
                )
            out.append('            </div>')
        if step.get("warn"):
            out.append(f'            <p class="memorial-warn">{html.escape(step["warn"])}</p>')
        out.append('          </li>')
    out.append('        </ol>')
    return "\n".join(out)


def disamb_html(d):
    dis = d.get("disamb")
    if not dis:
        return ""
    th = "".join(
        f'<th style="padding:8px 10px;border-bottom:1px solid #efe9e0;">{html.escape(h)}</th>'
        for h in dis["headers"]
    )
    rows = []
    for i, r in enumerate(dis["rows"]):
        border = "border-bottom:1px solid #efe9e0;" if i < len(dis["rows"]) - 1 else ""
        status_style = f'padding:8px 10px;{border}{r.get("status_style", "")}'
        rows.append(
            "              <tr>\n"
            f'                <td style="padding:8px 10px;{border}">{r["site_html"]}</td>\n'
            f'                <td style="padding:8px 10px;{border}">{r["arch_html"]}</td>\n'
            f'                <td style="{status_style}">{html.escape(r["status"])}</td>\n'
            "              </tr>"
        )
    rows_str = "\n".join(rows)
    return (
        '      <div class="wrap" style="margin-top:28px;">\n'
        '        <div style="background:#fff;border:1px solid #e7dfd5;border-radius:16px;padding:18px 20px;overflow-x:auto;">\n'
        f'          <p style="margin:0 0 10px;font-size:14px;font-weight:700;color:#2b2623;">{html.escape(dis["title"])} · '
        f'<a href="{html.escape(d["security_href"])}" style="color:#6e655f;text-decoration:underline;font-weight:500;">{html.escape(dis["link_text"])}</a></p>\n'
        '          <table style="width:100%;border-collapse:collapse;font-size:13px;line-height:1.55;min-width:560px;">\n'
        '            <thead>\n'
        f'              <tr style="background:#f6f1ea;text-align:left;">{th}</tr>\n'
        '            </thead>\n'
        '            <tbody>\n'
        f'{rows_str}\n'
        '            </tbody>\n'
        '          </table>\n'
        '        </div>\n'
        '      </div>'
    )


def dl_faq_html(items):
    out = []
    for i, item in enumerate(items):
        q = html.escape(item["q"])
        a_html = item["a_html"]
        out.append(
            f'          <details class="dl-qa"{" open" if i == 0 else ""}>\n'
            f'            <summary><span>{q}</span><svg class="i i-xs" aria-hidden="true"><use href="#i-down" /></svg></summary>\n'
            f'            <p>{a_html}</p>\n'
            f'          </details>'
        )
    return "\n".join(out)


WORKSHOP_PLAZA = "https://workshop.kurocat.cc/#plaza"
# Every string the pages set in the display face: headlines, pills, buttons, card titles of the
# plugin market & download center and the footer headings. Body copy stays on the system stack.
DISPLAY_KEYS = (
    "hero_h_a", "hero_h_b", "free", "ribbon", "s1_t", "s2_t", "s3_t", "s4_t", "s5_t",
    "skins_h", "dl_h", "faq_h", "close_h", "nav_download_center", "nav_skins", "nav_workshop", "nav_plugins_pill",
    "nav_reward", "hero_try", "hero_dl", "s5_link", "skins_ws", "skins_plaza", "skins_plugins",
    "pl_h", "pl1_t", "pl2_t", "pl3_t", "pl4_t", "pl5_t", "pl6_t", "pl6_cta",
    "dl_cn", "lin_tar", "close_dl", "close_plugins", "mac_t", "win_t", "lin_t",
    "modes_h", "mode_gamepad", "mode_tablet", "mode_music",
    "foot_c1", "foot_c2", "foot_c3", "foot_c4", "rw_t",
    "dlp_nav_home", "dlp_nav_obs", "dlp_nav_skins_guide", "dlp_nav_changelog",
    "dlp_h", "dlp_rec_fallback_t", "dlp_rec_btn",
    "dlp_origin_btn", "dlp_verify_h", "dlp_next_h", "dlp_next_pl_t", "dlp_next_ws_t", "dlp_next_obs_t",
)


def skins_manifest():
    return json.loads((ROOT / "homepage" / "assets" / "skins" / "index.json").read_text(encoding="utf-8"))["skins"]


def wall_html(lang, d, skins):
    out = []
    for s in skins:
        title = s.get("titleEn") if lang == "en" and s.get("titleEn") else s["title"]
        tag = f'<span class="card-tag">{html.escape(d["wall_official"])}</span>' if s["official"] else ""
        alt = d["wall_alt"].replace("{t}", title)
        out.append(
            f'          <li class="card" style="--body:{html.escape(s["body"])}">'
            f'<a href="{WORKSHOP_PLAZA}" target="_blank" rel="noopener">'
            f'<img src="{d["base"]}assets/skins/{s["id"]}.webp" width="{s["w"]}" height="{s["h"]}" alt="{html.escape(alt)}" loading="lazy" decoding="async" />'
            f'<span class="card-cap"><span class="card-t">{html.escape(title)}</span>'
            f'<span class="card-a">{html.escape(s["author"])}</span>{tag}</span></a></li>'
        )
    return "\n".join(out)


def subset_display_font():
    """Cut ZCOOL KuaiLe down to the glyphs the Chinese headlines use (about 20-35 KB instead of 1.5 MB)."""
    src = HERE / "fonts" / "ZCOOLKuaiLe-Regular.ttf"
    dst = ROOT / "homepage" / "assets" / "fonts" / "zcool-kuaile-subset.woff2"
    text = set("0123456789")
    for lang in ("zh", "en"):
        d = json.loads((HERE / f"{lang}.json").read_text(encoding="utf-8"))
        for k in DISPLAY_KEYS:
            text.update(ch for ch in strip_tags(d[k]) if ord(ch) > 0x2E7F)
        text.update(ch for ch in d["js"]["dl_for"] if ord(ch) > 0x2E7F)
    try:
        from fontTools import subset
    except ImportError:
        if dst.exists():
            print("fontTools missing; keeping the existing display-font subset")
            return
        sys.exit("pip install fonttools brotli  (needed once to subset the Chinese display font)")
    opts = subset.Options()
    opts.flavor = "woff2"
    opts.layout_features = ["*"]
    font = subset.load_font(str(src), opts)
    sub = subset.Subsetter(opts)
    sub.populate(text="".join(sorted(text)))
    sub.subset(font)
    dst.parent.mkdir(parents=True, exist_ok=True)
    subset.save_font(font, str(dst), opts)
    print(f"wrote {dst.relative_to(ROOT)} ({dst.stat().st_size // 1024} KB, {len(text)} glyphs)")


OFFICIAL_SAME_AS = [
    "https://kurocat.cc/",
    "https://workshop.kurocat.cc/",
    "https://github.com/chanke17/KuroCat",
    "https://github.com/chanke17/KuroCat-Workshop",
    "https://github.com/chanke17/homebrew-tap",
    "https://x.com/ChankeDoki",
    "https://chanke17.itch.io/kurocat",
    "https://www.oschina.net/p/kurocat-native",
    "https://zhuanlan.zhihu.com/p/2118849309533852423",
    "https://www.bilibili.com/video/BV1S6UCzyEVk/",
]


def jsonld(lang, d, v):
    zh = lang == "zh"
    graph = [
        {
            "@type": "Person", "@id": "https://kurocat.cc/#creator", "name": "chanke17",
            "url": "https://github.com/chanke17",
            "sameAs": [
                "https://github.com/chanke17",
                "https://github.com/chanke17/KuroCat",
                "https://x.com/ChankeDoki",
            ],
        },
        {
            "@type": "Organization", "@id": "https://kurocat.cc/#organization", "name": "KuroCat",
            "alternateName": ["KuroCat 官网", "KuroCat Official Website", "kurocat.cc"],
            "url": "https://kurocat.cc/",
            "logo": "https://kurocat.cc/assets/favicon-192.png",
            "founder": {"@id": "https://kurocat.cc/#creator"},
            "sameAs": OFFICIAL_SAME_AS,
        },
        {
            "@type": "WebSite", "@id": "https://kurocat.cc/#website", "name": "KuroCat",
            "alternateName": [
                "KuroCat 官网",
                "KuroCat 官方网站",
                "KuroCat Official Website",
                "kurocat.cc",
                "KuroCat 桌宠",
                "KuroCat Desktop Pet",
                "Kuro Cat",
            ],
            "url": "https://kurocat.cc/", "inLanguage": ["zh-CN", "en"],
            "publisher": {"@id": "https://kurocat.cc/#organization"},
        },
        {
            "@type": "WebPage", "@id": f"{d['canonical']}#webpage", "url": d["canonical"],
            "name": d["meta_title"], "description": d["meta_desc"],
            "inLanguage": d["html_lang"],
            "isPartOf": {"@id": "https://kurocat.cc/#website"},
            "about": {"@id": "https://kurocat.cc/#software"},
            "primaryImageOfPage": {"@type": "ImageObject", "url": d["og_image"], "width": 1200, "height": 630},
            "dateModified": v["page_modified"],
        },
        {
            "@type": "SoftwareApplication", "@id": "https://kurocat.cc/#software", "name": "KuroCat",
            "identifier": "github:chanke17/KuroCat",
            "disambiguatingDescription": d.get("disambiguating_desc", ""),
            "alternateName": [
                "KuroCat 官网",
                "KuroCat 官方网站",
                "KuroCat Official Website",
                "kurocat.cc",
                "Kuro Cat",
                "KuroCat 桌面萌猫",
                "KuroCat Desktop Cat Pet",
            ],
            "applicationCategory": "UtilitiesApplication",
            "operatingSystem": "macOS 11+, Windows 7 SP1, Windows 8, Windows 10, Windows 11, Linux, UnionTech UOS 20, Kylin V10",
            "softwareVersion": v["version"],
            "dateModified": v["page_modified"],
            "fileSize": v["win_size"].replace(" ", ""),
            "license": "https://opensource.org/licenses/MIT",
            "isAccessibleForFree": True,
            "offers": {"@type": "Offer", "price": "0", "priceCurrency": "CNY" if zh else "USD"},
            "url": d["canonical"],
            "downloadUrl": d["dl_page_canonical"],
            "installUrl": "https://github.com/chanke17/KuroCat/releases/latest",
            "codeRepository": "https://github.com/chanke17/KuroCat",
            "sameAs": OFFICIAL_SAME_AS,
            "image": d["og_image"],
            "screenshot": [
                "https://kurocat.cc/assets/preview_siamese.jpg",
                "https://kurocat.cc/assets/preview_black.jpg",
                "https://kurocat.cc/assets/preview_orangeWhite.jpg",
            ],
            "featureList": [strip_tags(d[k]) for k in ("s1_t", "s2_t", "s3_t", "s4_t", "modes_h", "s5_t", "skins_h", "pl_h")],
            "description": d["meta_desc"],
            "inLanguage": d["html_lang"],
            "author": {"@id": "https://kurocat.cc/#creator"},
            "publisher": {"@id": "https://kurocat.cc/#organization"},
        },
        {
            "@type": "FAQPage",
            "inLanguage": d["html_lang"],
            "mainEntity": [
                {"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}}
                for q, a in d["faq"]
            ],
        },
    ]
    text = json.dumps({"@context": "https://schema.org", "@graph": graph}, ensure_ascii=False, indent=2)
    return text.replace("</", "<\\/")


def dl_jsonld(lang, d, v):
    zh = lang == "zh"
    home_url = "https://kurocat.cc/" if zh else "https://kurocat.cc/en/"
    home_name = "KuroCat 官网" if zh else "KuroCat Official"
    dl_name = "国内高速下载中心" if zh else "Download Center"
    graph = [
        {
            "@type": "BreadcrumbList",
            "itemListElement": [
                {"@type": "ListItem", "position": 1, "name": home_name, "item": home_url},
                {"@type": "ListItem", "position": 2, "name": dl_name, "item": d["dl_page_canonical"]},
            ],
        },
        {
            "@type": "WebPage",
            "@id": f"{d['dl_page_canonical']}#webpage",
            "url": d["dl_page_canonical"],
            "name": d["dlp_title"],
            "description": d["dlp_desc"],
            "inLanguage": d["html_lang"],
            "isPartOf": {"@id": "https://kurocat.cc/#website"},
            "dateModified": v["page_modified"],
        },
        {
            "@type": "SoftwareApplication",
            "name": "KuroCat",
            "applicationCategory": "UtilitiesApplication",
            "operatingSystem": "macOS 11+, Windows 7 SP1, Windows 8, Windows 10, Windows 11, Linux, UnionTech UOS 20, Kylin V10",
            "softwareVersion": v["version"],
            "dateModified": v["page_modified"],
            "license": "https://opensource.org/licenses/MIT",
            "isAccessibleForFree": True,
            "offers": {"@type": "Offer", "price": "0", "priceCurrency": "CNY" if zh else "USD"},
            "downloadUrl": d["dl_page_canonical"],
            "codeRepository": "https://github.com/chanke17/KuroCat",
            "sameAs": OFFICIAL_SAME_AS,
        },
    ]
    if d.get("dlp_faq"):
        graph.append({
            "@type": "FAQPage",
            "inLanguage": d["html_lang"],
            "mainEntity": [
                {"@type": "Question", "name": item["q"], "acceptedAnswer": {"@type": "Answer", "text": item["a_plain"]}}
                for item in d["dlp_faq"]
            ],
        })
    text = json.dumps({"@context": "https://schema.org", "@graph": graph}, ensure_ascii=False, indent=2)
    return text.replace("</", "<\\/")


def dl_i18n_js(d):
    return json.dumps({
        "rec_kicker": d["dlp_rec_kicker"],
        "dl_for": d["js"]["dl_for"],
        "os_short_mac": d["js"]["os_mac"],
        "os_short_win": d["js"]["os_win"],
        "os_short_linux": d["js"]["os_linux"],
        "os_title_mac": d["mac_t"],
        "os_title_win": d["win_t"],
        "os_title_linux": d["lin_t"],
        "os_desc_mac": d["mac_req"],
        "os_desc_win": d["win_req"],
        "os_desc_linux": d["lin_req"],
        "copied": d["js"]["copied"],
        "cmd_copied": d["dlp_cmd_copied"],
        "copy_fail": d["js"]["copy_fail"],
        "dl_started": d["dlp_thanks_title"],
    }, ensure_ascii=False).replace("</", "<\\/")


def substitute(tpl_path, values, lang):
    tpl = tpl_path.read_text(encoding="utf-8")
    missing = set()

    def sub(m):
        key = m.group(1)
        if key not in values:
            missing.add(key)
            return m.group(0)
        return values[key]

    page = re.sub(r"\{\{\s*(@?[\w.]+)\s*\}\}", sub, tpl)
    if missing:
        sys.exit(f"[{lang}:{tpl_path.name}] missing keys: {', '.join(sorted(missing))}")
    return page


def memorial_pane_html(pane_lang, d, is_active):
    hidden = "" if is_active else " hidden"
    html_lang = d["html_lang"]
    status_block = ""
    st = d.get("memorial_status")
    if st:
        items_html = "\n".join(f"              <li>{item}</li>" for item in st["items"])
        status_block = (
            f'          <section class="memorial-status" aria-labelledby="memorialStatusTitle-{pane_lang}">\n'
            f'            <div class="memorial-status-head">\n'
            f'              <span class="memorial-status-badge" id="memorialStatusTitle-{pane_lang}"><span class="memorial-live-dot" aria-hidden="true"></span>{html.escape(st["badge"])}</span>\n'
            f'              <span class="memorial-status-state">{html.escape(st["state"])}</span>\n'
            f'            </div>\n'
            f'            <p class="memorial-status-lead">{html.escape(st["lead"])}</p>\n'
            f'            <ul class="memorial-status-list">\n'
            f'{items_html}\n'
            f'            </ul>\n'
            f'          </section>\n'
        )
    letter = memorial_letter_html(d["memorial_paragraphs"])
    actions = memorial_actions_html(d)
    actions_title = html.escape(d["memorial_actions_title"])
    actions_sub = html.escape(d["memorial_actions_sub"])
    return (
        f'        <div class="memorial-pane" data-memorial-pane="{pane_lang}" lang="{html_lang}"{hidden}>\n'
        f'{status_block}'
        f'          <article class="memorial-letter">\n'
        f'{letter}\n'
        f'          </article>\n'
        f'          <section class="memorial-actions" aria-labelledby="memorialActionsTitle-{pane_lang}">\n'
        f'            <div class="memorial-actions-head">\n'
        f'              <h4 id="memorialActionsTitle-{pane_lang}">{actions_title}</h4>\n'
        f'              <p>{actions_sub}</p>\n'
        f'            </div>\n'
        f'{actions}\n'
        f'          </section>\n'
        f'        </div>'
    )


def mg_faq_html(items):
    out = []
    for i, (q, a) in enumerate(items):
        out.append(
            f'      <details class="qa"{" open" if i == 0 else ""}>\n'
            f'        <summary>{html.escape(q)}</summary>\n'
            f'        <p>{html.escape(a)}</p>\n'
            f'      </details>'
        )
    return "\n".join(out)


def mg_jsonld(lang, d, mg, v):
    zh = lang == "zh"
    home_url = "https://kurocat.cc/" if zh else "https://kurocat.cc/en/"
    graph = [
        {
            "@type": "BreadcrumbList",
            "itemListElement": [
                {"@type": "ListItem", "position": 1, "name": mg["mg_crumb_home"], "item": home_url},
                {"@type": "ListItem", "position": 2, "name": mg["mg_crumb_page"], "item": mg["mg_canonical"]},
            ],
        },
        {
            "@type": "Organization",
            "@id": "https://kurocat.cc/#organization",
            "name": "KuroCat",
            "alternateName": ["KuroCat 官网", "KuroCat Official Website", "kurocat.cc"],
            "url": "https://kurocat.cc/",
            "logo": "https://kurocat.cc/assets/favicon-192.png",
            "sameAs": OFFICIAL_SAME_AS,
        },
        {
            "@type": "SoftwareApplication",
            "@id": "https://kurocat.cc/#software",
            "name": "KuroCat",
            "applicationCategory": "UtilitiesApplication",
            "operatingSystem": "macOS 11+ (Apple Silicon arm64 & Intel x86_64)",
            "softwareVersion": v["version"],
            "dateModified": v["page_modified"],
            "fileSize": v["mac_size"].replace(" ", ""),
            "license": "https://opensource.org/licenses/MIT",
            "isAccessibleForFree": True,
            "offers": {"@type": "Offer", "price": "0", "priceCurrency": "CNY" if zh else "USD"},
            "url": home_url,
            "downloadUrl": d["dl_page_canonical"],
            "codeRepository": "https://github.com/chanke17/KuroCat",
            "publisher": {"@id": "https://kurocat.cc/#organization"},
            "sameAs": OFFICIAL_SAME_AS,
        },
        {
            "@type": "HowTo",
            "name": mg["mg_howto_name"],
            "description": mg["mg_howto_desc"],
            "inLanguage": d["html_lang"],
            "totalTime": "PT3M",
            "tool": [
                {"@type": "HowToTool", "name": f"KuroCat {v['tag']} macOS Universal ({v['mac_file']})"},
                {"@type": "HowToTool", "name": "macOS 11+ (Apple Silicon & Intel)"},
            ],
            "step": [
                {
                    "@type": "HowToStep",
                    "position": idx + 1,
                    "name": step["name"],
                    "text": step["text"],
                }
                for idx, step in enumerate(mg["mg_howto_steps"])
            ],
        },
        {
            "@type": "FAQPage",
            "inLanguage": d["html_lang"],
            "mainEntity": [
                {"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}}
                for q, a in mg["mg_faq"]
            ],
        },
    ]
    text = json.dumps({"@context": "https://schema.org", "@graph": graph}, ensure_ascii=False, indent=2)
    return text.replace("</", "<\\/")


def render(lang, rel, all_langs, mg_all):
    d = all_langs[lang]
    v = release_values(rel)
    values = {**v, **{k: val for k, val in d.items() if isinstance(val, str)}}
    if lang == "zh":
        # Headlines keep words whole (word-break: keep-all); let them wrap after each comma.
        for k in DISPLAY_KEYS:
            if k == "ribbon":  # SVG text, no <wbr> there
                continue
            values[k] = values[k].replace("，", "，<wbr>")
    values["@faq_html"] = faq_html(d["faq"])
    values["@disamb_html"] = disamb_html(d)
    values["@dlp_faq_html"] = dl_faq_html(d.get("dlp_faq", []))
    values["@dlp_thanks_body_html"] = d["dlp_thanks_body_html"]
    values["memorial_default_lang"] = lang
    values["memorial_title_zh"] = html.escape(all_langs["zh"]["memorial_title"])
    values["memorial_title_en"] = html.escape(all_langs["en"]["memorial_title"])
    values["memorial_zh_pressed"] = "true" if lang == "zh" else "false"
    values["memorial_en_pressed"] = "true" if lang == "en" else "false"
    values["@memorial_panes_html"] = "\n".join(
        memorial_pane_html(p_lang, all_langs[p_lang], p_lang == lang)
        for p_lang in ("zh", "en")
    )
    values["@font_preload_extra"] = (
        f'\n  <link rel="preload" href="{d["base"]}assets/fonts/zcool-kuaile-subset.woff2" as="font" type="font/woff2" crossorigin />'
        if lang == "zh" else ""
    )
    values["@dlp_font_preload_extra"] = (
        '\n  <link rel="preload" href="/assets/fonts/zcool-kuaile-subset.woff2" as="font" type="font/woff2" crossorigin />'
        if lang == "zh" else ""
    )
    skins = skins_manifest()
    values["@wall_html"] = wall_html(lang, d, skins)
    values["wall_sub"] = d["wall_sub"].replace("{n}", str(len(skins)))
    values["@jsonld"] = jsonld(lang, d, v)
    values["@i18n_js"] = json.dumps(d["js"], ensure_ascii=False).replace("</", "<\\/")
    values["@dlp_jsonld"] = dl_jsonld(lang, d, v)
    values["@dlp_i18n_js"] = dl_i18n_js(d)

    page = substitute(HERE / "template.html", values, lang)
    OUT[lang].parent.mkdir(parents=True, exist_ok=True)
    OUT[lang].write_text(page, encoding="utf-8")
    print(f"wrote {OUT[lang].relative_to(ROOT)} ({len(page) // 1024} KB)")

    dl_page = substitute(HERE / "download-template.html", values, lang)
    DL_OUT[lang].parent.mkdir(parents=True, exist_ok=True)
    DL_OUT[lang].write_text(dl_page, encoding="utf-8")
    print(f"wrote {DL_OUT[lang].relative_to(ROOT)} ({len(dl_page) // 1024} KB)")

    mg = mg_all[lang]
    mg_values = dict(values)
    fmt_ctx = {**v}
    for k, val in mg.items():
        if isinstance(val, str):
            rendered = val.format(**fmt_ctx)
            if k.endswith("_html") or k in ("mg_s1_p", "mg_s1_c1_d", "mg_s1_c2_d", "mg_s2_p", "mg_s2_m1_l1", "mg_s2_m1_l2", "mg_s2_m1_l3", "mg_s2_m2_d", "mg_s2_m2_up", "mg_s3_p", "mg_s3_l1", "mg_s3_l2", "mg_s3_l3", "mg_s3_l4", "mg_s3_note", "mg_s4_p", "mg_s4_c1_d", "mg_s4_c2_d", "mg_s4_c3_d", "mg_s4_c4_d"):
                mg_values[f"@{k}"] = rendered
            else:
                mg_values[k] = html.escape(rendered, quote=True)
    mg_values["@mg_faq_html"] = mg_faq_html(mg["mg_faq"])
    mg_values["@mg_jsonld"] = mg_jsonld(lang, d, mg, v)
    mg_page = substitute(HERE / "macos-guide-template.html", mg_values, lang)
    MG_OUT[lang].parent.mkdir(parents=True, exist_ok=True)
    MG_OUT[lang].write_text(mg_page, encoding="utf-8")
    print(f"wrote {MG_OUT[lang].relative_to(ROOT)} ({len(mg_page) // 1024} KB)")


def render_landing_pages(rel, all_langs):
    lp_path = HERE / "landing-pages.json"
    if not lp_path.exists():
        return
    pages = json.loads(lp_path.read_text(encoding="utf-8"))
    v = release_values(rel)
    for slug, cfg in pages.items():
        lang_d = all_langs[cfg["lang"]]
        fmt = lambda s: s.format(**v) if isinstance(s, str) else s
        home_abs = "https://kurocat.cc/" if cfg["lang"] == "zh" else "https://kurocat.cc/en/"
        hreflang_html = "\n".join(
            f'  <link rel="alternate" hreflang="{html.escape(hl)}" href="{html.escape(url)}" />'
            for hl, url in cfg["hreflang"]
        )
        nav_parts = []
        for item in cfg["nav"]:
            label, href, active = item[0], item[1], item[2]
            ext = item[3] if len(item) > 3 else False
            cls = ' class="active"' if active else ""
            extra = ' target="_blank" rel="noopener"' if ext else ""
            nav_parts.append(f'        <a{cls} href="{html.escape(fmt(href))}"{extra}>{html.escape(fmt(label))}</a>')
        toc_html = "\n".join(
            f'      <a href="{html.escape(href)}">{html.escape(fmt(label))}</a>'
            for label, href in cfg["toc"]
        )
        stats_html = "\n".join(
            f'      <div class="stat"><strong>{html.escape(fmt(val))}</strong><span>{html.escape(fmt(desc))}</span></div>'
            for val, desc in cfg["stats"]
        )
        sec_blocks = []
        for sec in cfg["sections"]:
            lines = [
                f'    <section class="box" id="{html.escape(sec["id"])}">',
                f'      <h2>{html.escape(fmt(sec["h2"]))}</h2>',
                f'      <p>{fmt(sec["p_html"])}</p>',
            ]
            if sec.get("cards"):
                lines.append('      <div class="grid-2">')
                for card in sec["cards"]:
                    lines.append('        <article class="card">')
                    lines.append(f'          <span class="tag">{html.escape(fmt(card["tag"]))}</span>')
                    lines.append(f'          <h3>{html.escape(fmt(card["h3"]))}</h3>')
                    lines.append(f'          <p>{fmt(card["p_html"])}</p>')
                    lines.append('        </article>')
                lines.append('      </div>')
            if sec.get("skins"):
                lines.append('      <div class="skin-grid">')
                for sk in sec["skins"]:
                    lines.append(
                        f'        <a class="skin-card" href="{html.escape(sk["url"])}" target="_blank" rel="noopener">'
                        f'<span class="skin-thumb"><img src="/assets/skins/{html.escape(sk["id"])}.webp" alt="{html.escape(sk["title"])} desktop cat skin preview" width="{sk["w"]}" height="{sk["h"]}" loading="lazy" decoding="async" /></span>'
                        f'<span class="skin-info"><strong>{html.escape(sk["title"])}</strong><span>{html.escape(sk["meta"])}</span></span></a>'
                    )
                lines.append('      </div>')
            if sec.get("table"):
                tbl = sec["table"]
                lines.append('      <div class="table-wrap"><table><thead><tr>' + "".join(
                    f'<th>{html.escape(fmt(h))}</th>' for h in tbl["headers"]
                ) + '</tr></thead><tbody>')
                for row in tbl["rows"]:
                    lines.append('        <tr>' + "".join(f'<td>{fmt(cell)}</td>' for cell in row) + '</tr>')
                lines.append('      </tbody></table></div>')
            if sec.get("items"):
                tag = sec.get("list_type", "ul")
                lines.append(f'      <{tag}>')
                for it in sec["items"]:
                    lines.append(f'        <li>{fmt(it)}</li>')
                lines.append(f'      </{tag}>')
            if sec.get("code"):
                lines.append(f'      <pre><code>{html.escape(fmt(sec["code"]))}</code></pre>')
            if sec.get("ctas"):
                lines.append('      <div class="cta-row">')
                for label, href, style in sec["ctas"]:
                    h_val = fmt(href)
                    cls = "cta" if style == "primary" else ("cta cta-amber" if style == "amber" else "cta cta-alt")
                    ext = ' target="_blank" rel="noopener"' if h_val.startswith("http") else ""
                    dl_attr = " download" if h_val.startswith("/downloads/") else ""
                    lines.append(f'        <a class="{cls}" href="{html.escape(h_val)}"{ext}{dl_attr}>{html.escape(fmt(label))}</a>')
                lines.append('      </div>')
            lines.append('    </section>')
            sec_blocks.append("\n".join(lines))

        faq_items = [(fmt(q), fmt(a)) for q, a in cfg["faq"]]
        footer_parts = []
        for item in cfg["footer_links"]:
            label, href = fmt(item[0]), fmt(item[1])
            ext = item[2] if len(item) > 2 else False
            extra = ' target="_blank" rel="noopener"' if ext else ""
            footer_parts.append(f'<a href="{html.escape(href)}"{extra}>{html.escape(label)}</a>')

        graph = [
            {
                "@type": "BreadcrumbList",
                "itemListElement": [
                    {"@type": "ListItem", "position": 1, "name": cfg["crumb_home"], "item": home_abs},
                    {"@type": "ListItem", "position": 2, "name": cfg["crumb_page"], "item": cfg["canonical"]},
                ],
            },
            {
                "@type": "Article",
                "@id": f"{cfg['canonical']}#article",
                "headline": fmt(cfg["h1"]),
                "description": fmt(cfg["desc"]),
                "inLanguage": cfg["html_lang"],
                "mainEntityOfPage": cfg["canonical"],
                "image": cfg["og_image"],
                "dateModified": v["page_modified"],
                "author": {"@type": "Person", "name": "chanke17", "url": "https://github.com/chanke17"},
                "publisher": {
                    "@type": "Organization",
                    "@id": "https://kurocat.cc/#organization",
                    "name": "KuroCat",
                    "url": "https://kurocat.cc/",
                    "logo": "https://kurocat.cc/assets/favicon-192.png",
                    "sameAs": OFFICIAL_SAME_AS,
                },
            },
        ]
        if cfg.get("howto"):
            ht = cfg["howto"]
            graph.append({
                "@type": "HowTo",
                "name": fmt(ht["name"]),
                "description": fmt(ht["description"]),
                "inLanguage": cfg["html_lang"],
                "totalTime": ht["totalTime"],
                "tool": [{"@type": "HowToTool", "name": fmt(t)} for t in ht["tools"]],
                "step": [
                    {"@type": "HowToStep", "position": idx + 1, "name": fmt(st["name"]), "text": fmt(st["text"])}
                    for idx, st in enumerate(ht["steps"])
                ],
            })
        for sec in cfg["sections"]:
            if sec.get("skins"):
                graph.append({
                    "@type": "ItemList",
                    "name": fmt(sec["h2"]),
                    "numberOfItems": len(sec["skins"]),
                    "itemListElement": [
                        {
                            "@type": "ListItem",
                            "position": idx + 1,
                            "name": sk["title"],
                            "url": sk["url"],
                        }
                        for idx, sk in enumerate(sec["skins"])
                    ],
                })
        graph.append({
            "@type": "FAQPage",
            "inLanguage": cfg["html_lang"],
            "mainEntity": [
                {"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}}
                for q, a in faq_items
            ],
        })
        lp_jsonld = json.dumps({"@context": "https://schema.org", "@graph": graph}, ensure_ascii=False, indent=2).replace("</", "<\\/")

        lp_values = {
            **v,
            "launch_aria": html.escape(lang_d["launch_aria"], quote=True),
            "launch_text": html.escape(lang_d["launch_text"], quote=True),
            "launch_close_aria": html.escape(lang_d["launch_close_aria"], quote=True),
            "html_lang": cfg["html_lang"],
            "og_locale": cfg["og_locale"],
            "og_image": cfg["og_image"],
            "lp_title": html.escape(fmt(cfg["title"]), quote=True),
            "lp_desc": html.escape(fmt(cfg["desc"]), quote=True),
            "lp_keywords": html.escape(fmt(cfg["keywords"]), quote=True),
            "lp_canonical": html.escape(cfg["canonical"], quote=True),
            "@lp_hreflang_html": hreflang_html,
            "lp_site_name": html.escape(cfg["site_name"], quote=True),
            "lp_og_alt": html.escape(fmt(cfg["og_alt"]), quote=True),
            "@lp_jsonld": lp_jsonld,
            "lp_home_href": cfg["home_href"],
            "lp_security_href": cfg["security_href"],
            "lp_brand_aria": html.escape(cfg["brand_aria"], quote=True),
            "lp_brand_alt": html.escape(cfg["brand_alt"], quote=True),
            "lp_brand_label": html.escape(cfg["brand_label"], quote=True),
            "lp_nav_aria": html.escape(cfg["nav_aria"], quote=True),
            "@lp_nav_html": "\n".join(nav_parts),
            "lp_kicker": html.escape(fmt(cfg["kicker"]), quote=True),
            "lp_h1": html.escape(fmt(cfg["h1"]), quote=True),
            "@lp_lead_html": fmt(cfg["lead_html"]),
            "@lp_quick_answer_html": fmt(cfg["quick_answer_html"]),
            "lp_toc_aria": html.escape(cfg["toc_aria"], quote=True),
            "@lp_toc_html": toc_html,
            "lp_stats_aria": html.escape(cfg["stats_aria"], quote=True),
            "@lp_stats_html": stats_html,
            "@lp_sections_html": "\n\n".join(sec_blocks),
            "lp_faq_h": html.escape(fmt(cfg["faq_h"]), quote=True),
            "@lp_faq_html": mg_faq_html(faq_items),
            "@lp_footer_links_html": "        " + " ·\n        ".join(footer_parts),
            "lp_verified_badge": html.escape(cfg["verified_badge"], quote=True),
        }
        out_path = ROOT / cfg["out"]
        out_path.parent.mkdir(parents=True, exist_ok=True)
        rendered = substitute(HERE / "landing-template.html", lp_values, slug)
        out_path.write_text(rendered, encoding="utf-8")
        print(f"wrote {out_path.relative_to(ROOT)} ({len(rendered) // 1024} KB)")


if __name__ == "__main__":
    rel = json.loads((HERE / "release.json").read_text(encoding="utf-8"))
    all_langs = {
        lang: json.loads((HERE / f"{lang}.json").read_text(encoding="utf-8"))
        for lang in ("zh", "en")
    }
    mg_all = json.loads((HERE / "macos-guide.json").read_text(encoding="utf-8"))
    subset_display_font()
    write_download_manifest(rel)
    for lang in ("zh", "en"):
        render(lang, rel, all_langs, mg_all)
    render_landing_pages(rel, all_langs)
