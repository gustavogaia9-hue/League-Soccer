#!/usr/bin/env python3
"""Download/normalize club crests, competition logos, and generate UV kits for League-Soccer."""

import io
import json
import os
import re
import sqlite3
import unicodedata
import urllib.request
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parent.parent
DB_PATH = REPO_ROOT / "data" / "databases" / "default" / "database.sqlite"
IMAGES_TEAMS_DIR = REPO_ROOT / "data" / "databases" / "default" / "images_teams"
IMAGES_COMP_DIR = REPO_ROOT / "data" / "databases" / "default" / "images_competitions"
TEMPLATE_KIT = REPO_ROOT / "data" / "databases" / "default" / "template_kit.png"
REPORT_PATH = REPO_ROOT / "scripts" / "graphics_report.txt"

LUUK_DIR = Path("/tmp/luuk-logos/logos")
MSI_DIR = Path("/tmp/team-logos/MSI2026")

TARGET_LEAGUES = {
    "Brasileirão Série A": ("brasileirao", "brazil"),
    "Premier League": ("premierleague", "England - Premier League"),
    "LALIGA EA SPORTS": ("laliga", "Spain - LaLiga"),
    "Serie A Enilive": ("seriea", "Italy - Serie A"),
    "Bundesliga": ("bundesliga", "Germany - Bundesliga"),
    "Ligue 1 McDonald's": ("ligue1", "France - Ligue 1"),
}

# Competition logos to fetch into images_competitions/
COMPETITION_URLS = {
    "brasileirao_serie_a": ("https://assets.football-logos.cc/logos/brazil/256x256/brazilian-serie-a.f6ec92f8.png", "https://football-logos.cc/brazil/"),
    "premier_league": ("", "https://football-logos.cc/england/"),
    "laliga": ("", "https://football-logos.cc/spain/"),
    "serie_a": ("", "https://football-logos.cc/italy/"),
    "bundesliga": ("", "https://football-logos.cc/germany/"),
    "ligue_1": ("", "https://football-logos.cc/france/"),
    "champions_league": ("", "https://football-logos.cc/international/"),
    "libertadores": ("", "https://football-logos.cc/international/"),
    "club_world_cup": ("", "https://football-logos.cc/international/"),
    "copa_do_brasil": ("", "https://football-logos.cc/brazil/"),
    "fa_cup": ("", "https://football-logos.cc/england/"),
    "efl_cup": ("", "https://football-logos.cc/england/"),
    "copa_del_rey": ("", "https://football-logos.cc/spain/"),
    "coppa_italia": ("", "https://football-logos.cc/italy/"),
    "dfb_pokal": ("", "https://football-logos.cc/germany/"),
    "coupe_de_france": ("", "https://football-logos.cc/france/"),
}

COMPETITION_PATTERNS = {
    "brasileirao_serie_a": ["brazilian-serie-a"],
    "premier_league": ["premier-league"],
    "laliga": ["la-liga", "laliga"],
    "serie_a": ["serie-a"],
    "bundesliga": ["bundesliga"],
    "ligue_1": ["ligue-1"],
    "champions_league": ["uefa-champions-league", "champions-league"],
    "libertadores": ["copa-libertadores", "conmebol-libertadores", "libertadores"],
    "club_world_cup": ["fifa-club-world-cup", "club-world-cup", "intercontinental"],
    "copa_do_brasil": ["copa-do-brasil"],
    "fa_cup": ["fa-cup", "emirates-fa-cup"],
    "efl_cup": ["efl-cup", "carabao-cup"],
    "copa_del_rey": ["copa-del-rey"],
    "coppa_italia": ["coppa-italia"],
    "dfb_pokal": ["dfb-pokal"],
    "coupe_de_france": ["coupe-de-france"],
}

# Official Home (color1, color2) and Away (away1, away2) RGB palettes
CLUB_KITS = {
    # Brasileirão Série A
    "Flamengo": ((215, 25, 32), (20, 20, 20), (245, 245, 245), (215, 25, 32)),
    "Palmeiras": ((0, 105, 55), (245, 245, 245), (245, 245, 245), (0, 105, 55)),
    "Atlético-MG": ((20, 20, 20), (245, 245, 245), (245, 245, 245), (20, 20, 20)),
    "Corinthians": ((245, 245, 245), (20, 20, 20), (20, 20, 20), (245, 245, 245)),
    "São Paulo": ((215, 25, 32), (245, 245, 245), (20, 20, 20), (215, 25, 32)),
    "Santos": ((245, 245, 245), (245, 245, 245), (20, 20, 20), (245, 245, 245)),
    "Grêmio": ((0, 130, 205), (20, 20, 20), (245, 245, 245), (0, 130, 205)),
    "Internacional": ((215, 25, 32), (245, 245, 245), (245, 245, 245), (215, 25, 32)),
    "Cruzeiro": ((0, 75, 165), (245, 245, 245), (245, 245, 245), (0, 75, 165)),
    "Botafogo": ((20, 20, 20), (20, 20, 20), (245, 245, 245), (20, 20, 20)),
    "Vasco": ((245, 245, 245), (20, 20, 20), (20, 20, 20), (245, 245, 245)),
    "Fluminense": ((125, 22, 42), (245, 245, 245), (245, 245, 245), (0, 105, 55)),
    "Bahia": ((0, 80, 170), (215, 25, 32), (245, 245, 245), (0, 80, 170)),
    "Athletico-PR": ((210, 25, 32), (20, 20, 20), (245, 245, 245), (210, 25, 32)),
    "Red Bull Bragantino": ((245, 245, 245), (215, 25, 32), (20, 35, 75), (215, 25, 32)),
    "Vitória": ((210, 25, 32), (20, 20, 20), (245, 245, 245), (210, 25, 32)),
    "Coritiba": ((0, 110, 58), (245, 245, 245), (245, 245, 245), (0, 110, 58)),
    "Chapecoense": ((0, 130, 60), (245, 245, 245), (245, 245, 245), (0, 130, 60)),
    "Mirassol": ((245, 200, 20), (0, 105, 50), (245, 245, 245), (245, 200, 20)),
    "Remo": ((20, 40, 95), (245, 245, 245), (245, 245, 245), (20, 40, 95)),
    # Premier League
    "Arsenal": ((215, 25, 32), (245, 245, 245), (20, 20, 30), (215, 25, 32)),
    "Aston Villa": ((105, 20, 55), (245, 245, 245), (245, 245, 245), (105, 20, 55)),
    "Bournemouth": ((205, 25, 32), (20, 20, 20), (245, 245, 245), (20, 20, 20)),
    "Brentford": ((215, 25, 32), (20, 20, 20), (245, 245, 245), (215, 25, 32)),
    "Brighton": ((0, 87, 184), (245, 245, 245), (25, 30, 45), (0, 180, 200)),
    "Chelsea": ((3, 70, 148), (3, 70, 148), (245, 245, 245), (3, 70, 148)),
    "Crystal Palace": ((27, 69, 143), (196, 18, 46), (245, 245, 245), (27, 69, 143)),
    "Everton": ((0, 51, 153), (245, 245, 245), (245, 225, 50), (20, 30, 60)),
    "Fulham": ((245, 245, 245), (20, 20, 20), (20, 20, 20), (245, 245, 245)),
    "Liverpool": ((200, 16, 46), (200, 16, 46), (245, 245, 245), (20, 20, 20)),
    "Manchester City": ((108, 171, 221), (245, 245, 245), (25, 30, 55), (108, 171, 221)),
    "Manchester Utd": ((218, 41, 28), (245, 245, 245), (20, 25, 45), (245, 245, 245)),
    "Newcastle Utd": ((20, 20, 20), (20, 20, 20), (245, 245, 245), (0, 120, 190)),
    "Nott'm Forest": ((221, 0, 0), (245, 245, 245), (245, 245, 245), (221, 0, 0)),
    "Spurs": ((245, 245, 245), (19, 34, 87), (19, 34, 87), (245, 245, 245)),
    "West Ham": ((122, 38, 58), (245, 245, 245), (245, 245, 245), (122, 38, 58)),
    "Wolves": ((253, 185, 19), (20, 20, 20), (20, 20, 20), (253, 185, 19)),
    "Leeds United": ((245, 245, 245), (245, 245, 245), (20, 55, 130), (245, 205, 20)),
    "Burnley": ((108, 29, 69), (245, 245, 245), (245, 245, 245), (108, 29, 69)),
    "Sunderland": ((215, 25, 32), (20, 20, 20), (245, 245, 245), (215, 25, 32)),
    # LaLiga
    "Real Madrid": ((245, 245, 245), (245, 245, 245), (25, 35, 70), (245, 245, 245)),
    "FC Barcelona": ((0, 77, 152), (165, 0, 68), (245, 210, 40), (0, 77, 152)),
    "Atlético de Madrid": ((203, 53, 36), (39, 46, 97), (20, 30, 60), (245, 245, 245)),
    "Athletic Club": ((215, 25, 32), (20, 20, 20), (245, 245, 245), (20, 20, 20)),
    "Real Sociedad": ((0, 103, 177), (245, 245, 245), (20, 25, 40), (0, 103, 177)),
    "Real Betis": ((0, 149, 76), (245, 245, 245), (20, 60, 40), (245, 245, 245)),
    "Villarreal CF": ((255, 225, 20), (255, 225, 20), (15, 50, 120), (255, 225, 20)),
    "Sevilla FC": ((245, 245, 245), (245, 245, 245), (210, 25, 32), (245, 245, 245)),
    "Valencia CF": ((245, 245, 245), (20, 20, 20), (235, 110, 20), (20, 20, 20)),
    # Bundesliga
    "FC Bayern München": ((220, 5, 45), (220, 5, 45), (245, 245, 245), (20, 20, 20)),
    "Borussia Dortmund": ((253, 225, 0), (20, 20, 20), (20, 20, 20), (253, 225, 0)),
    "Bayer 04 Leverkusen": ((20, 20, 20), (227, 34, 33), (245, 245, 245), (227, 34, 33)),
    "RB Leipzig": ((245, 245, 245), (221, 7, 65), (15, 35, 85), (221, 7, 65)),
    "Eintracht Frankfurt": ((20, 20, 20), (225, 0, 15), (245, 245, 245), (20, 20, 20)),
    "VfB Stuttgart": ((245, 245, 245), (245, 245, 245), (215, 25, 32), (245, 245, 245)),
    # Serie A
    "Inter": ((0, 102, 178), (20, 20, 20), (245, 245, 245), (0, 102, 178)),
    "AC Milan": ((215, 25, 32), (20, 20, 20), (245, 245, 245), (215, 25, 32)),
    "Juventus": ((20, 20, 20), (245, 245, 245), (245, 210, 40), (20, 20, 20)),
    "Napoli": ((0, 140, 210), (245, 245, 245), (20, 30, 55), (0, 140, 210)),
    "AS Roma": ((142, 31, 47), (240, 188, 66), (245, 245, 245), (142, 31, 47)),
    "Lazio": ((135, 206, 250), (245, 245, 245), (20, 35, 70), (135, 206, 250)),
    "Atalanta": ((30, 113, 184), (20, 20, 20), (245, 245, 245), (30, 113, 184)),
    "ACF Fiorentina": ((72, 46, 146), (245, 245, 245), (245, 245, 245), (72, 46, 146)),
    # Ligue 1
    "Paris SG": ((0, 65, 112), (218, 41, 28), (245, 245, 245), (0, 65, 112)),
    "Olympique de Marseille": ((245, 245, 245), (245, 245, 245), (0, 155, 220), (245, 245, 245)),
    "AS Monaco": ((225, 25, 32), (245, 245, 245), (20, 20, 25), (225, 25, 32)),
    "Olympique Lyonnais": ((245, 245, 245), (245, 245, 245), (20, 45, 115), (225, 25, 32)),
    "LOSC Lille": ((220, 25, 45), (20, 35, 80), (245, 245, 245), (220, 25, 45)),
}


def norm(s: str) -> str:
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode("ascii").lower()
    for tok in ("fc", "cf", "ac", "as", "sc", "ec", "afc", "rc", "ud", "cd", "sd", "sv", "vfb", "vfl", "fsv", "tsg", "ogc", "osc", "losc", "stade", "olympique", "sporting", "clube", "futebol", "esporte", "associacao", "atletico", "de", "do", "da", "el", "la", "los"):
        s = re.sub(rf"\b{tok}\b", " ", s)
    return re.sub(r"[^a-z0-9]+", "", s)


def slugify(s: str) -> str:
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode("ascii").lower()
    return re.sub(r"[^a-z0-9]+", "_", s).strip("_")


def fetch_url_bytes(url: str) -> bytes | None:
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
        with urllib.request.urlopen(req, timeout=15) as resp:
            return resp.read()
    except Exception:
        return None


def scrape_logo_urls(page_url: str) -> list[str]:
    html = fetch_url_bytes(page_url)
    if not html:
        return []
    text = html.decode("utf-8", errors="ignore")
    return sorted(set(re.findall(r'https://assets\.football-logos\.cc/logos/[^"]+\.png', text)))


def save_crest_png(src_bytes_or_path, out_path: Path) -> bool:
    try:
        if isinstance(src_bytes_or_path, Path):
            im = Image.open(src_bytes_or_path).convert("RGBA")
        else:
            im = Image.open(io.BytesIO(src_bytes_or_path)).convert("RGBA")
        im.thumbnail((236, 236), Image.Resampling.LANCZOS)
        canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
        x = (256 - im.width) // 2
        y = (256 - im.height) // 2
        canvas.paste(im, (x, y), im)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        canvas.save(out_path, "PNG", optimize=True)
        return True
    except Exception:
        return False


def generate_fallback_crest(club_name: str, shortname: str, c1: tuple, c2: tuple, out_path: Path) -> None:
    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    draw = ImageDraw.Draw(canvas)
    draw.ellipse((24, 24, 232, 232), fill=(*c1, 255), outline=(*c2, 255), width=10)
    draw.text((128, 128), shortname[:3], fill=(*c2, 255), anchor="mm")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path, "PNG", optimize=True)


def generate_kit_uv(template_im: Image.Image, c1: tuple, c2: tuple, out_path: Path) -> None:
    # Resize template to 512x512 RGBA for crisp in-game UV + compact artifact size
    base = template_im.resize((512, 512), Image.Resampling.BILINEAR).convert("RGB")
    px = base.load()
    out = Image.new("RGBA", (512, 512))
    opx = out.load()
    r1, g1, b1 = c1
    r2, g2, b2 = c2
    for y in range(512):
        for x in range(512):
            r, g, b = px[x, y]
            if g > r + 10 and g > b + 10:
                # Shorts/trim mask
                lum = min(1.0, (g / 128.0) * 0.85 + 0.15)
                opx[x, y] = (int(r2 * lum), int(g2 * lum), int(b2 * lum), 255)
            elif r > 15 or g > 15 or b > 15:
                lum = (r + g + b) / (3.0 * 215.0)
                lum = min(1.15, max(0.25, lum))
                opx[x, y] = (
                    min(255, int(r1 * lum)),
                    min(255, int(g1 * lum)),
                    min(255, int(b1 * lum)),
                    255,
                )
            else:
                opx[x, y] = (0, 0, 0, 255)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out.save(out_path, "PNG", optimize=True)


def parse_rgb_str(s: str) -> tuple[int, int, int]:
    parts = [int(x.strip()) for x in s.split(",") if x.strip()]
    if len(parts) == 3:
        return (parts[0], parts[1], parts[2])
    return (30, 90, 180)


def main() -> int:
    template_im = Image.open(TEMPLATE_KIT)
    conn = sqlite3.connect(DB_PATH)
    cur = conn.cursor()

    # Build lookup index of available PNG files from local clones + football-logos.cc
    br_urls = scrape_logo_urls("https://football-logos.cc/brazil/")
    page_cache = {
        "brazil": br_urls,
        "england": scrape_logo_urls("https://football-logos.cc/england/"),
        "spain": scrape_logo_urls("https://football-logos.cc/spain/"),
        "italy": scrape_logo_urls("https://football-logos.cc/italy/"),
        "germany": scrape_logo_urls("https://football-logos.cc/germany/"),
        "france": scrape_logo_urls("https://football-logos.cc/france/"),
        "international": scrape_logo_urls("https://football-logos.cc/international/"),
    }

    # 1) Competition logos (exact filename stem match to avoid cross-league swaps)
    IMAGES_COMP_DIR.mkdir(parents=True, exist_ok=True)
    comp_results = {}
    all_page_urls = [u for urls in page_cache.values() for u in urls]
    for comp_key, patterns in COMPETITION_PATTERNS.items():
        out_file = IMAGES_COMP_DIR / f"{comp_key}.png"
        if out_file.is_file() and comp_key in (
            "champions_league", "libertadores", "club_world_cup", "coupe_de_france"
        ):
            comp_results[comp_key] = True
            continue
        matched_url = None
        for size_pref in ("/256x256/", "/512x512/", "/128x128/", "/64x64/"):
            for pat in patterns:
                for u in all_page_urls:
                    if size_pref not in u:
                        continue
                    stem = u.rsplit("/", 1)[-1].split(".")[0].lower()
                    if stem == pat or (comp_key == "serie_a" and "/italy/" in u and stem == "serie-a"):
                        matched_url = u
                        break
                if matched_url:
                    break
            if matched_url:
                break
        ok = False
        if matched_url:
            data = fetch_url_bytes(matched_url)
            if data:
                ok = save_crest_png(data, out_file)
        comp_results[comp_key] = ok or out_file.is_file()

    # Link main league logos in DB
    league_logo_map = {
        "Brasileirão Série A": "images_competitions/brasileirao_serie_a.png",
        "Premier League": "images_competitions/premier_league.png",
        "LALIGA EA SPORTS": "images_competitions/laliga.png",
        "Serie A Enilive": "images_competitions/serie_a.png",
        "Bundesliga": "images_competitions/bundesliga.png",
        "Ligue 1 McDonald's": "images_competitions/ligue_1.png",
        "UEFA Champions League": "images_competitions/champions_league.png",
        "CONMEBOL Libertadores": "images_competitions/libertadores.png",
    }
    for lname, lpath in league_logo_map.items():
        if (REPO_ROOT / "data" / "databases" / "default" / lpath).is_file():
            cur.execute("UPDATE leagues SET logo_url = ? WHERE name = ?", (lpath, lname))

    # 2) Club crests & Home/Away kits for all 120 1st-division clubs
    matched_crests = 0
    fallback_crests = 0
    generated_kits = 0

    for league_name, (league_slug, source_folder) in TARGET_LEAGUES.items():
        cur.execute(
            "SELECT t.id, t.name, t.shortname, t.color1, t.color2 FROM teams t "
            "JOIN leagues l ON t.league_id = l.id WHERE l.name = ? ORDER BY t.name",
            (league_name,),
        )
        teams = cur.fetchall()

        # Index local luuk files for European leagues
        local_candidates: dict[str, Path] = {}
        if source_folder != "brazil":
            folder = LUUK_DIR / source_folder
            if folder.exists():
                for p in folder.glob("*.png"):
                    local_candidates[norm(p.stem)] = p

        # Also index URLs from football-logos.cc for this country
        country_key = "brazil" if source_folder == "brazil" else source_folder.split(" - ")[0].lower()
        url_candidates: dict[str, str] = {}
        for u in page_cache.get(country_key, []):
            if "/256x256/" in u:
                fname = u.rsplit("/", 1)[-1].split(".")[0]
                url_candidates[norm(fname)] = u

        for tid, tname, shortname, c1_str, c2_str in teams:
            cslug = slugify(tname)
            logo_rel = f"images_teams/{league_slug}/{cslug}_logo.png"
            kit_rel = f"images_teams/{league_slug}/{cslug}"
            logo_abs = REPO_ROOT / "data" / "databases" / "default" / logo_rel

            # Resolve kit colors
            if tname in CLUB_KITS:
                c1, c2, a1, a2 = CLUB_KITS[tname]
            else:
                c1 = parse_rgb_str(c1_str)
                c2 = parse_rgb_str(c2_str)
                a1 = (245, 245, 245) if sum(c1) < 380 else (25, 30, 45)
                a2 = c1

            # Match crest: exact normalized match FIRST, then curated aliases, then safe >= 7 char substring
            nkey = norm(tname)
            aliases = {
                "manutd": "manchesterunited",
                "manchesterutd": "manchesterunited",
                "spurs": "tottenhamhotspur",
                "nottmforest": "nottinghamforest",
                "wolves": "wolverhamptonwanderers",
                "newcastleutd": "newcastleunited",
                "westham": "westhamunited",
                "leedsunited": "leedsunited",
                "athleticopr": "athleticoparanaense",
                "atleticomg": "atleticomineiro",
                "remo": "clubedoremo",
                "redbullbragantino": "rbbragantino",
                "parissg": "parissaintgermain",
                "psg": "parissaintgermain",
                "inter": "intermilan",
                "internazionale": "intermilan",
                "lombardiafc": "intermilan",
                "milan": "acmilan",
                "milanofc": "acmilan",
                "latium": "lazio",
                "bergamocalcio": "atalanta",
                "asroma": "roma",
                "sscnapoli": "napoli",
                "hellasverona": "verona",
                "bayer04leverkusen": "bayerleverkusen",
                "bayernmunchen": "bayernmunich",
                "fcbayernmunchen": "bayernmunich",
                "borussiamgladbach": "borussiamonchengladbach",
                "1fsvmainz05": "mainz05",
                "1fckoln": "fckoln",
                "1fcunionberlin": "unionberlin",
                "1fcheidenheim1846": "fcheidenheim",
                "stpauli": "fcstpauli",
                "werderbremen": "svwerderbremen",
                "athleticclub": "athleticbilbao",
                "atleticomadrid": "atleticodemadrid",
                "rcdeespanyol": "espanyol",
                "deportivoalaves": "alaves",
                "rcdmallorca": "mallorca",
                "rccelta": "celtavigo",
                "realbetis": "realbetisbalompie",
                "olympiquelyonnais": "lyon",
                "olympiquedemarseille": "marseille",
                "asmonaco": "monaco",
                "ogcnice": "nice",
                "staderennais": "rennes",
                "rclens": "lens",
                "losclille": "lille",
                "rcstrasbourgalsace": "strasbourg",
                "stadebrestois29": "brest",
                "toulousefc": "toulouse",
                "fcnantes": "nantes",
                "ajauxerre": "auxerre",
                "angerssco": "angers",
                "lehavreac": "lehavre",
                "parisfc": "parisfc",
            }
            lookup_keys = [nkey]
            if nkey in aliases:
                lookup_keys.append(aliases[nkey])

            crest_ok = False
            matched_src = None
            # 1) Exact normalized match in local luuk-logos
            for lk in lookup_keys:
                if lk in local_candidates:
                    crest_ok = save_crest_png(local_candidates[lk], logo_abs)
                    if crest_ok:
                        matched_src = local_candidates[lk].name
                        break
            # 2) Exact normalized match in football-logos.cc 256x256
            if not crest_ok:
                for lk in lookup_keys:
                    if lk in url_candidates:
                        data = fetch_url_bytes(url_candidates[lk])
                        if data:
                            crest_ok = save_crest_png(data, logo_abs)
                        if crest_ok:
                            matched_src = url_candidates[lk].rsplit("/", 1)[-1]
                            break
            # 3) Safe prefix/long-substring fallback only for >= 7 chars
            if not crest_ok:
                for lk in lookup_keys:
                    if len(lk) < 7:
                        continue
                    for cand_key, cand_path in local_candidates.items():
                        if lk in cand_key or cand_key in lk:
                            crest_ok = save_crest_png(cand_path, logo_abs)
                            if crest_ok:
                                matched_src = cand_path.name
                                break
                    if crest_ok:
                        break
            if not crest_ok:
                for lk in lookup_keys:
                    if len(lk) < 7:
                        continue
                    for cand_key, cand_url in url_candidates.items():
                        if lk in cand_key or cand_key in lk:
                            data = fetch_url_bytes(cand_url)
                            if data:
                                crest_ok = save_crest_png(data, logo_abs)
                            if crest_ok:
                                matched_src = cand_url.rsplit("/", 1)[-1]
                                break
                    if crest_ok:
                        break

            if crest_ok:
                matched_crests += 1
            else:
                generate_fallback_crest(tname, shortname or tname[:3].upper(), c1, c2, logo_abs)
                fallback_crests += 1

            # Generate Home (_kit_01.png) and Away (_kit_02.png) UV kits
            kit1_abs = REPO_ROOT / "data" / "databases" / "default" / f"{kit_rel}_kit_01.png"
            kit2_abs = REPO_ROOT / "data" / "databases" / "default" / f"{kit_rel}_kit_02.png"
            generate_kit_uv(template_im, c1, c2, kit1_abs)
            generate_kit_uv(template_im, a1, a2, kit2_abs)
            generated_kits += 2

            c1_db = f"{c1[0]}, {c1[1]}, {c1[2]}"
            c2_db = f"{c2[0]}, {c2[1]}, {c2[2]}"
            cur.execute(
                "UPDATE teams SET logo_url = ?, kit_url = ?, color1 = ?, color2 = ? WHERE id = ?",
                (logo_rel, kit_rel, c1_db, c2_db, tid),
            )

    # 3) Guarantee 2 contrasting kits (_kit_01.png and _kit_02.png) for ALL remaining clubs
    cur.execute(
        "SELECT id, name, color1, color2 FROM teams WHERE kit_url IS NULL OR kit_url = ''"
    )
    extra_teams = cur.fetchall()
    tmpl_256 = template_im.resize((256, 256), Image.Resampling.BILINEAR).convert("RGB")
    tpx = tmpl_256.load()
    for tid, tname, c1_str, c2_str in extra_teams:
        c1 = parse_rgb_str(c1_str or "30, 90, 180")
        c2 = parse_rgb_str(c2_str or "240, 240, 240")
        if sum(c1) < 380:
            a1, a2 = (242, 244, 248), c1
        else:
            a1, a2 = (24, 30, 44), c1
        cslug = f"{slugify(tname)}_{tid}"
        kit_rel = f"images_teams/world/{cslug}"
        for kidx, (kc1, kc2) in enumerate(((c1, c2), (a1, a2)), start=1):
            out_p = REPO_ROOT / "data" / "databases" / "default" / f"{kit_rel}_kit_0{kidx}.png"
            out_p.parent.mkdir(parents=True, exist_ok=True)
            out_im = Image.new("RGBA", (256, 256))
            opx = out_im.load()
            r1, g1, b1 = kc1
            r2, g2, b2 = kc2
            for y in range(256):
                for x in range(256):
                    r, g, b = tpx[x, y]
                    if g > r + 10 and g > b + 10:
                        lum = min(1.0, (g / 128.0) * 0.85 + 0.15)
                        opx[x, y] = (int(r2 * lum), int(g2 * lum), int(b2 * lum), 255)
                    elif r > 15 or g > 15 or b > 15:
                        lum = min(1.15, max(0.25, (r + g + b) / (3.0 * 215.0)))
                        opx[x, y] = (
                            min(255, int(r1 * lum)),
                            min(255, int(g1 * lum)),
                            min(255, int(b1 * lum)),
                            255,
                        )
                    else:
                        opx[x, y] = (0, 0, 0, 255)
            out_im.save(out_p, "PNG", optimize=True)
            generated_kits += 1
        cur.execute("UPDATE teams SET kit_url = ? WHERE id = ?", (kit_rel, tid))

    conn.commit()
    conn.close()

    report_lines = [
        "FC 27 Graphics Import Report",
        "============================",
        f"Club crests matched (official PNG): {matched_crests}",
        f"Club crests fallback generated: {fallback_crests}",
        f"UV kit textures generated (Home + Away): {generated_kits}",
        "Competition logos:",
    ]
    for k, ok in comp_results.items():
        report_lines.append(f"  - {k}: {'OK' if ok else 'MISSING'}")
    report = "\n".join(report_lines) + "\n"
    REPORT_PATH.write_text(report, encoding="utf-8")
    print(report)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
