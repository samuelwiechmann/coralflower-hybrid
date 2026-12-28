#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Builds the static web page for CoralFlower Hybrid:
python site/build.py OUT files/coralflower-hybrid-8.fwsc [SOURCE.zip]
Creates OUT/index.html, OUT/guide/, OUT/install/, OUT/de/..., OUT/files/, OUT/images/."""
import hashlib, html, re, shutil, sys
from pathlib import Path

R = Path(__file__).resolve().parent.parent
OUT = Path(sys.argv[1])
PKG = Path(sys.argv[2])
SRC = Path(sys.argv[3]) if len(sys.argv) > 3 else None

m_ver = re.search(r"coralflower-hybrid-([\d.]+)\.fwsc", PKG.name)
if not m_ver:
    raise SystemExit(f"Cannot read version from package name: {PKG.name}")
VER = m_ver[1]

PAGES = {
    "PLAY": ("guide", {"en": "How to play", "de": "So spielst du"}),
    "INSTALL": ("install", {"en": "Install", "de": "Installieren"}),
}

LANG_META = {
    "en": {
        "home_title": "CoralFlower Hybrid: free firmware for the M-VAVE FM-1",
        "desc": "Free firmware for the M-VAVE FM-1, forked from CoralFlower. One finger plays a chord, a flower grows on the screen, with piano, Rhodes, cat, dog and RemoteFM1.",
        "skip": "Skip to the content",
        "nav_label": "Pages",
        "toc_label": "On this page",
        "other_name": "Deutsch",
        "src_label": "Complete source code",
        "guide_btn": "How to play",
        "install_btn": "Read the installation guide",
        "install_ref": "install guide",
    },
    "de": {
        "home_title": "CoralFlower Hybrid: freie Firmware für das M-VAVE FM-1",
        "desc": "Freie Firmware für das M-VAVE FM-1, abgeleitet von CoralFlower. Ein Finger spielt einen Akkord, eine Blume wächst auf dem Bildschirm, mit Klavier, Rhodes, Katze, Hund und RemoteFM1.",
        "skip": "Zum Inhalt springen",
        "nav_label": "Seiten",
        "toc_label": "Auf dieser Seite",
        "other_name": "English",
        "src_label": "Vollständiger Quellcode",
        "guide_btn": "So spielst du",
        "install_btn": "Installationsanleitung lesen",
        "install_ref": "Installationsanleitung",
    },
}


def footer_html(lang, up, has_licensing):
    lic = ""
    if has_licensing:
        label = "All parts, recordings and licences" if lang == "en" else "Alle Teile, Aufnahmen und Lizenzen"
        lic = f' <a href="{up}files/LICENSING.txt">{label}</a>.'
    if lang == "de":
        return (
            '<p>CoralFlower Hybrid ist freie Software unter der GNU General Public License, '
            'Version 3 (GPL-3.0-only), ohne jede Gewährleistung. Es baut auf '
            '<a href="https://github.com/hugelton/Felucca">Felucca</a> von Leo Kuroshita (Hügelton Instruments), '
            '<a href="https://github.com/Quixotic7/ChoralRootFM1">ChoralRoot FM-1</a> und '
            '<a href="https://github.com/Quixotic7/RemoteFM1">RemoteFM1</a> von Quixotic7, '
            '<a href="https://github.com/FicusFicusov/CoralFlower">CoralFlower</a> von Danil Tokarev, '
            '<a href="https://github.com/keremimo/melodee">Melodee</a> von Kerem Kilic sowie dem SMK-37-Port '
            f'von Andrew Rasta (andrii.tsyhanok) auf.{lic}</p>\n'
            '<p><a href="https://github.com/samuelwiechmann/coralflower-hybrid">Quellcode auf GitHub</a> · '
            '<a href="https://github.com/samuelwiechmann/coralflower-hybrid/issues">Probleme melden (Issues)</a> · '
            'Schwesterprojekt für das SMK-37: <a href="https://coral37.pages.dev">Coral37</a>.</p>\n'
            '<p>CoralFlower Hybrid ist ein Hobbyprojekt. Es wird nicht von M-VAVE hergestellt, '
            'geprüft oder unterstützt. „M-VAVE“ und „FM-1“ sind Marken ihrer jeweiligen Eigentümer.</p>'
        )
    return (
        '<p>CoralFlower Hybrid is free software under the GNU General Public License, '
        'version 3 only (GPL-3.0-only), without any warranty. It builds on '
        '<a href="https://github.com/hugelton/Felucca">Felucca</a> by Leo Kuroshita (Hügelton Instruments), '
        '<a href="https://github.com/Quixotic7/ChoralRootFM1">ChoralRoot FM-1</a> and '
        '<a href="https://github.com/Quixotic7/RemoteFM1">RemoteFM1</a> by Quixotic7, '
        '<a href="https://github.com/FicusFicusov/CoralFlower">CoralFlower</a> by Danil Tokarev, '
        '<a href="https://github.com/keremimo/melodee">Melodee</a> by Kerem Kilic, and the SMK-37 port '
        f'by Andrew Rasta (andrii.tsyhanok).{lic}</p>\n'
        '<p><a href="https://github.com/samuelwiechmann/coralflower-hybrid">Source code on GitHub</a> · '
        '<a href="https://github.com/samuelwiechmann/coralflower-hybrid/issues">Report a problem (Issues)</a> · '
        'Sister project for the SMK-37: <a href="https://coral37.pages.dev">Coral37</a>.</p>\n'
        '<p>CoralFlower Hybrid is a hobby project. It is not made, checked or supported by M-VAVE. '
        '"M-VAVE" and "FM-1" are trademarks of their owners.</p>'
    )


def inline(s, up, avail_lang):
    keep = []

    def hold(x):
        keep.append(x)
        return "\0%d\0" % (len(keep) - 1)

    s = re.sub(r"`([^`]+)`", lambda m: hold("<code>%s</code>" % html.escape(m[1])), s)
    s = re.sub(
        r"<(https://[^>\s]+)>",
        lambda m: hold('<a href="%s">%s</a>' % (html.escape(m[1], quote=True), html.escape(m[1]))),
        s,
    )
    s = re.sub(
        r"<img [^>]*>",
        lambda m: hold(re.sub(r'src="(\.\./)?images/', f'loading="lazy" src="{up}images/', m[0])),
        s,
    )
    s = html.escape(s, quote=False)
    s = re.sub(
        r"!\[([^\]]*)\]\((?:\.\./)?images/([^)]+)\)",
        lambda m: hold(f'<img loading="lazy" width="480" height="480" src="{up}images/{m[2]}" alt="{m[1]}">'),
        s,
    )

    def link(m):
        to = m[2]
        f = re.fullmatch(r"([A-Z]+)\.md(#.*)?", to)
        if f and f[1] in PAGES:
            target_dir = PAGES[f[1]][0]
            if target_dir not in avail_lang:
                return m[1]
            to = "../%s/%s" % (target_dir, f[2] or "")
        return hold('<a href="%s">%s</a>' % (to, m[1]))

    s = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", link, s)
    s = re.sub(
        r"(?<![\"=>])\bhttps://[^\s<)]+",
        lambda m: hold('<a href="%s">%s</a>' % (m[0], m[0])),
        s,
    )
    s = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", s)
    return re.sub(r"\0(\d+)\0", lambda m: keep[int(m[1])], s)


def slug(s):
    s = re.sub(r"[`*]", "", s).lower()
    for a, b in (("ä", "ae"), ("ö", "oe"), ("ü", "ue"), ("ß", "ss")):
        s = s.replace(a, b)
    return re.sub(r"[^a-z0-9]+", "-", s).strip("-")


def render(md, up, avail_lang):
    """Renders the Markdown subset used by the guides: headings, lists, tables, images, code, notes."""
    L, out, toc, seen, i = md.splitlines(), [], [], set(), 0
    while i < len(L):
        s = L[i]
        if not s.strip():
            i += 1
            continue
        if s.startswith("```"):
            j = i + 1
            while j < len(L) and not L[j].startswith("```"):
                j += 1
            out.append('<pre tabindex="0">%s</pre>' % html.escape("\n".join(L[i + 1:j])))
            i = j + 1
            continue
        if m := re.match(r"(#+) (.*)", s):
            n = len(m[1])
            base = slug(m[2]) or "section"
            sid = base
            k = 2
            while sid in seen:
                sid = f"{base}-{k}"
                k += 1
            seen.add(sid)
            if n == 2:
                toc.append((sid, m[2]))
            out.append('<h%d id="%s">%s</h%d>' % (n, sid, inline(m[2], up, avail_lang), n))
            i += 1
            continue
        if s.startswith("|"):
            rows = []
            while i < len(L) and L[i].startswith("|"):
                rows.append([c.strip() for c in L[i].strip().strip("|").split("|")])
                i += 1
            head = "".join("<th>%s</th>" % inline(c, up, avail_lang) for c in rows[0])
            body = "".join(
                "<tr>%s</tr>" % "".join("<td>%s</td>" % inline(c, up, avail_lang) for c in r)
                for r in rows[2:]
            )
            out.append('<div class="wide" tabindex="0"><table><thead><tr>%s</tr></thead><tbody>%s</tbody></table></div>' % (head, body))
            continue
        if m := re.match(r"(\d+)\. |- ", s):
            tag, pat, items, first = ("ol", r"\d+\. ", [], m[1]) if m[1] else ("ul", r"- ", [], "1")
            while i < len(L) and re.match(pat, L[i]):
                items.append(re.sub("^" + pat, "", L[i]))
                i += 1
            start_attr = ' start="%s"' % first if tag == "ol" and first != "1" else ""
            out.append("<%s%s>%s</%s>" % (tag, start_attr, "".join("<li>%s</li>" % inline(x, up, avail_lang) for x in items), tag))
            continue
        j = i
        while j < len(L) and L[j].strip() and not re.match(r"[#|`]|- |\d+\. ", L[j]):
            j += 1
        t = " ".join(L[i:j])
        if t.startswith(("**Caution:**", "**Achtung:**")):
            kind = "caution"
        elif t.startswith(("**Note:**", "**Hinweis:**")):
            kind = "note"
        else:
            kind = ""
        cls = ' class="%s"' % kind if kind else ""
        out.append("<p%s>%s</p>" % (cls, inline(t, up, avail_lang)))
        i = j
    return "\n".join(out), toc


def page(lang, name, title, body, up, avail, has_licensing):
    meta = LANG_META[lang]
    home = "./" if name == "" else "../"
    prefix = "" if name == "" else "../"
    nav_parts = []
    for doc in ("PLAY", "INSTALL"):
        d, titles = PAGES[doc]
        if d in avail[lang]:
            cur = ' aria-current="page"' if d == name else ""
            nav_parts.append(f'<a href="{prefix}{d}/"{cur}>{titles[lang]}</a>')
    other = "de" if lang == "en" else "en"
    if name in avail[other]:
        other_prefix = "" if other == "en" else "de/"
        other_page = "" if name == "" else f"{name}/"
        other_href = f"{up}{other_prefix}{other_page}" or "./"
        nav_parts.append(
            f'<a class="lang" href="{other_href}" lang="{other}" hreflang="{other}">{meta["other_name"]}</a>'
        )
    tpl = (R / "site/page.html").read_text(encoding="utf-8")
    replacements = {
        "{{lang}}": lang,
        "{{title}}": title,
        "{{desc}}": meta["desc"],
        "{{up}}": up,
        "{{home}}": home,
        "{{skip}}": meta["skip"],
        "{{nav_label}}": meta["nav_label"],
        "{{nav}}": "".join(nav_parts),
        "{{body}}": body,
        "{{footer}}": footer_html(lang, up, has_licensing),
    }
    for k, v in replacements.items():
        tpl = tpl.replace(k, v)
    return tpl


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    shutil.copy(R / "site/style.css", OUT)
    shutil.copytree(R / "docs/images", OUT / "images")

    files_dir = OUT / "files"
    files_dir.mkdir()
    data = PKG.read_bytes()
    (files_dir / PKG.name).write_bytes(data)
    sums = [(hashlib.sha256(data).hexdigest(), PKG.name)]
    if SRC:
        shutil.copy(SRC, files_dir)
        sums.append((hashlib.sha256(SRC.read_bytes()).hexdigest(), SRC.name))
    for extra in sorted(PKG.parent.glob("*.txt")):
        if extra.name not in ("LICENSE.txt", "LICENSING.txt"):
            shutil.copy(extra, files_dir / extra.name)
            sums.append((hashlib.sha256(extra.read_bytes()).hexdigest(), extra.name))
    (files_dir / "SHA256SUMS").write_text("".join("%s  %s\n" % x for x in sums), encoding="utf-8")

    if (R / "LICENSE").is_file():
        shutil.copy(R / "LICENSE", files_dir / "LICENSE.txt")
    has_licensing = (R / "LICENSING.md").is_file()
    if has_licensing:
        shutil.copy(R / "LICENSING.md", files_dir / "LICENSING.txt")
    if (R / "LICENSES").is_dir():
        shutil.copytree(R / "LICENSES", files_dir / "LICENSES")

    avail = {"en": set(), "de": set()}
    home_src = {"en": R / "site/home.html", "de": R / "site/home.de.html"}
    for lang, p in home_src.items():
        if p.is_file():
            avail[lang].add("")
    for lang, doc_root in (("en", R / "docs"), ("de", R / "docs/de")):
        for doc, (d, _) in PAGES.items():
            if (doc_root / f"{doc}.md").is_file():
                avail[lang].add(d)

    for lang, out_base, up in (("en", OUT, ""), ("de", OUT / "de", "../")):
        if "" not in avail[lang]:
            continue
        out_base.mkdir(parents=True, exist_ok=True)
        meta = LANG_META[lang]
        body = home_src[lang].read_text(encoding="utf-8")
        src_link = f' <a href="{up}files/{SRC.name}">{meta["src_label"]}</a>.' if SRC else ""
        guide_btn = f'<a class="go second" href="guide/">{meta["guide_btn"]}</a>' if "guide" in avail[lang] else ""
        install_btn = (
            f'<p class="acts"><a class="go second" href="install/">{meta["install_btn"]}</a></p>'
            if "install" in avail[lang]
            else ""
        )
        install_ref = (
            f'<a href="install/">{meta["install_ref"]}</a>'
            if "install" in avail[lang]
            else meta["install_ref"]
        )
        subs = {
            "{{up}}": up,
            "{{ver}}": VER,
            "{{pkg}}": PKG.name,
            "{{sum}}": sums[0][0],
            "{{kb}}": str(round(len(data) / 1000)),
            "{{src}}": SRC.name if SRC else "",
            "{{src_link}}": src_link,
            "{{guide_btn}}": guide_btn,
            "{{install_btn}}": install_btn,
            "{{install_ref}}": install_ref,
        }
        for k, v in subs.items():
            body = body.replace(k, v)
        (out_base / "index.html").write_text(
            page(lang, "", meta["home_title"], body, up, avail, has_licensing),
            encoding="utf-8",
        )

    for lang, doc_root, out_base, up in (
        ("en", R / "docs", OUT, "../"),
        ("de", R / "docs/de", OUT / "de", "../../"),
    ):
        meta = LANG_META[lang]
        for doc, (d, titles) in PAGES.items():
            md_path = doc_root / f"{doc}.md"
            if not md_path.is_file():
                continue
            b, toc = render(md_path.read_text(encoding="utf-8"), up, avail[lang])
            (out_base / d).mkdir(parents=True, exist_ok=True)
            toc_items = "".join(
                '<li><a href="#%s">%s</a></li>' % (s, html.escape(x.replace("`", "").replace("**", "")))
                for s, x in toc
            )
            side = f'<nav class="toc" aria-label="{meta["toc_label"]}"><ul>{toc_items}</ul></nav>'
            (out_base / d / "index.html").write_text(
                page(lang, d, f'{titles[lang]} · CoralFlower Hybrid', f'<div class="doc">{side}<article>{b}</article></div>', up, avail, has_licensing),
                encoding="utf-8",
            )

    (OUT / ".nojekyll").write_text("", encoding="utf-8")

    # Verify every internal link and check that no template placeholder remains.
    for f in sorted(OUT.rglob("*.html")):
        txt = f.read_text(encoding="utf-8")
        leftover = re.findall(r"\{\{[^{}]+\}\}", txt)
        assert not leftover, (f, leftover)
        ids = set(re.findall(r'\bid="([^"]+)"', txt))
        for raw in re.findall(r'(?:href|src)="([^"]+)"', txt):
            if raw.startswith(("http://", "https://", "data:", "mailto:")):
                continue
            if raw.startswith("#"):
                assert raw[1:] in ids, (f, raw)
                continue
            u = raw.split("#", 1)[0]
            p = (f.parent / u).resolve()
            assert p.is_file() or (p / "index.html").is_file(), (f, raw)

    print(OUT, sum(1 for _ in OUT.rglob("*")), "files")


if __name__ == "__main__":
    main()
