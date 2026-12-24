#!/usr/bin/env python3
"""Inspect and import FC 27 club/player datasets into League-Soccer SQLite DB."""

import argparse
import csv
import hashlib
import io
import json
import re
import sqlite3
import zipfile
from datetime import date
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
RAW_DIR = REPO_ROOT / "data" / "raw_fc27"
BRASIL_ZIP = RAW_DIR / "fc27_elencos_brasil.zip"
GLOBAL_ZIP = RAW_DIR / "fc27_elencos.zip"
DB_PATH = REPO_ROOT / "data" / "databases" / "default" / "database.sqlite"
REPORT_PATH = REPO_ROOT / "scripts" / "import_report.txt"

REFERENCE_YEAR = 2026

DEFAULT_FORMATION_XML = (
    "<p1><position>-1.0,  0.0</position><role>GK</role></p1>"
    "<p2><position>-0.7,  0.75</position><role>LB</role></p2>"
    "<p3><position>-1.0,  0.25</position><role>CB</role></p3>"
    "<p4><position>-1.0, -0.25</position><role>CB</role></p4>"
    "<p5><position>-0.7, -0.75</position><role>RB</role></p5>"
    "<p6><position>-0.2,  0.3</position><role>CM</role></p6>"
    "<p7><position>-0.2, -0.3</position><role>CM</role></p7>"
    "<p8><position> 0.7,  0.9</position><role>LM</role></p8>"
    "<p9><position> 0.2,  0.0</position><role>AM</role></p9>"
    "<p10><position>0.7, -0.9</position><role>RM</role></p10>"
    "<p11><position>1.0,  0.0</position><role>CF</role></p11>"
)

DEFAULT_TACTICS_XML = (
    "<dribble_centermagnet>0.500000</dribble_centermagnet>\n"
    "<dribble_offensiveness>0.650000</dribble_offensiveness>\n"
    "<position_defense_depth_factor>0.500000</position_defense_depth_factor>\n"
    "<position_defense_microfocus_strength>0.400000</position_defense_microfocus_strength>\n"
    "<position_defense_midfieldfocus>0.600000</position_defense_midfieldfocus>\n"
    "<position_defense_sidefocus_strength>0.600000</position_defense_sidefocus_strength>\n"
    "<position_defense_width_factor>0.600000</position_defense_width_factor>\n"
    "<position_offense_depth_factor>0.550000</position_offense_depth_factor>\n"
    "<position_offense_microfocus_strength>0.750000</position_offense_microfocus_strength>\n"
    "<position_offense_midfieldfocus>0.600000</position_offense_midfieldfocus>\n"
    "<position_offense_sidefocus_strength>0.450000</position_offense_sidefocus_strength>\n"
    "<position_offense_width_factor>0.650000</position_offense_width_factor>\n"
)

# Curated RGB colors for Brazilian clubs (color1, color2)
BRAZIL_CLUB_COLORS = {
    "Flamengo": ("215, 25, 32", "20, 20, 20"),
    "Palmeiras": ("0, 100, 55", "255, 255, 255"),
    "Atlético-MG": ("20, 20, 20", "255, 255, 255"),
    "Corinthians": ("255, 255, 255", "20, 20, 20"),
    "São Paulo": ("215, 25, 32", "255, 255, 255"),
    "Santos": ("255, 255, 255", "20, 20, 20"),
    "Grêmio": ("0, 130, 200", "20, 20, 20"),
    "Internacional": ("215, 25, 32", "255, 255, 255"),
    "Cruzeiro": ("0, 82, 165", "255, 255, 255"),
    "Botafogo": ("20, 20, 20", "255, 255, 255"),
    "Vasco": ("255, 255, 255", "20, 20, 20"),
    "Fluminense": ("128, 25, 45", "0, 110, 60"),
    "Bahia": ("0, 82, 165", "215, 25, 32"),
    "Athletico-PR": ("215, 25, 32", "20, 20, 20"),
    "Red Bull Bragantino": ("255, 255, 255", "215, 25, 32"),
    "Vitória": ("215, 25, 32", "20, 20, 20"),
    "Coritiba": ("0, 110, 60", "255, 255, 255"),
    "Chapecoense": ("0, 130, 65", "255, 255, 255"),
    "Mirassol": ("245, 200, 0", "0, 100, 55"),
    "Remo": ("20, 40, 90", "255, 255, 255"),
    "Fortaleza Esporte Clube": ("0, 75, 160", "215, 25, 32"),
    "Ceará Sporting Club": ("20, 20, 20", "255, 255, 255"),
    "Sport Club do Recife": ("215, 25, 32", "20, 20, 20"),
    "Goiás EC": ("0, 115, 60", "255, 255, 255"),
    "Atlético Clube Goianiense": ("215, 25, 32", "20, 20, 20"),
    "Criciúma EC": ("245, 200, 0", "20, 20, 20"),
    "Avaí FC": ("0, 105, 180", "255, 255, 255"),
    "América Futebol Clube (MG)": ("0, 115, 60", "20, 20, 20"),
    "Esporte Clube Juventude": ("0, 125, 60", "255, 255, 255"),
    "Cuiabá Esporte Clube (MT)": ("245, 200, 0", "0, 105, 55"),
    "Vila Nova Futebol Clube (GO)": ("215, 25, 32", "255, 255, 255"),
    "CRB": ("215, 25, 32", "255, 255, 255"),
    "Associação Atlética Ponte Preta": ("255, 255, 255", "20, 20, 20"),
    "Clube Náutico Capibaribe": ("215, 25, 32", "255, 255, 255"),
    "Grêmio Novorizontino": ("245, 200, 0", "20, 20, 20"),
    "Botafogo-SP": ("215, 25, 32", "20, 20, 20"),
    "Londrina Esporte Clube (PR)": ("0, 130, 200", "255, 255, 255"),
    "Operário Ferroviário Esporte Clube (PR)": ("20, 20, 20", "255, 255, 255"),
    "São Bernardo FC": ("245, 200, 0", "20, 20, 20"),
    "Athletic Club": ("20, 20, 20", "255, 255, 255"),
}

LEAGUE_COUNTRY_MAP = {
    "Brasileirão Série A": ("Brazil", "South America"),
    "Brasileirão Série B": ("Brazil", "South America"),
    "Liga Profesional de Fútbol": ("Argentina", "South America"),
    "CONMEBOL Libertadores": ("South America", "South America"),
    "CONMEBOL Sudamericana": ("South America", "South America"),
    "Premier League": ("England", "Europe"),
    "EFL Championship": ("England", "Europe"),
    "EFL League One": ("England", "Europe"),
    "EFL League Two": ("England", "Europe"),
    "LALIGA EA SPORTS": ("Spain", "Europe"),
    "LALIGA HYPERMOTION": ("Spain", "Europe"),
    "Bundesliga": ("Germany", "Europe"),
    "Bundesliga 2": ("Germany", "Europe"),
    "3. Liga": ("Germany", "Europe"),
    "Serie A Enilive": ("Italy", "Europe"),
    "Serie BKT": ("Italy", "Europe"),
    "Ligue 1 McDonald's": ("France", "Europe"),
    "Ligue 2 BKT": ("France", "Europe"),
    "Liga Portugal": ("Portugal", "Europe"),
    "Eredivisie": ("Netherlands", "Europe"),
    "1A Pro League": ("Belgium", "Europe"),
    "Scottish Premiership": ("Scotland", "Europe"),
    "Trendyol Süper Lig": ("Turkey", "Europe"),
    "MLS": ("United States", "North & Central America"),
    "ROSHN Saudi League": ("Saudi Arabia", "Asia"),
}

ROLE_MAP = {
    "GK": "GK",
    "CB": "CB",
    "LB": "LB",
    "RB": "RB",
    "LWB": "LB",
    "RWB": "RB",
    "CDM": "DM",
    "CM": "CM",
    "CAM": "AM",
    "LM": "LM",
    "RM": "RM",
    "LW": "LM",
    "RW": "RM",
    "CF": "CF",
    "ST": "CF",
}

FORMATION_SLOTS = ["GK", "LB", "CB", "CB", "RB", "CM", "CM", "LM", "AM", "RM", "CF"]


def role_line(role: str) -> int:
    if role == "GK":
        return 0
    if role in ("CB", "LB", "RB"):
        return 1
    if role == "CF":
        return 3
    return 2

HAIRSTYLES = ["short01", "short02", "medium01", "medium02"]
HAIRCOLORS = ["black", "darkblonde", "blonde", "brown"]


def truncate_sample(obj, max_list=2, max_str=100):
    if isinstance(obj, dict):
        return {k: truncate_sample(v, max_list, max_str) for k, v in list(obj.items())[:25]}
    if isinstance(obj, list):
        out = [truncate_sample(x, max_list, max_str) for x in obj[:max_list]]
        if len(obj) > max_list:
            out.append(f"... (+{len(obj) - max_list} more)")
        return out
    if isinstance(obj, str) and len(obj) > max_str:
        return obj[:max_str] + "..."
    return obj


def inspect_zip(zip_path: Path, label: str) -> None:
    print("=" * 72)
    print(f"[{label}] {zip_path}")
    if not zip_path.exists():
        print("  ERROR: File not found!")
        return

    with zipfile.ZipFile(zip_path, "r") as zf:
        for info in zf.infolist():
            print(f"  - {info.filename} ({info.file_size / (1024 * 1024):.2f} MB uncompressed)")

        for info in zf.infolist():
            name = info.filename
            if name.endswith(".json"):
                print(f"\n  >> JSON Schema: {name}")
                with zf.open(name, "r") as f:
                    data = json.load(io.TextIOWrapper(f, encoding="utf-8-sig"))
                if isinstance(data, dict):
                    top_keys = list(data.keys())
                    print(f"     Top-level: dict (leagues={len(top_keys)}, sample={top_keys[:10]})")
                    first_val = data[top_keys[0]] if top_keys else {}
                    if isinstance(first_val, dict):
                        club_keys = list(first_val.keys())
                        print(f"     Clubs in '{top_keys[0]}': {len(club_keys)} (sample={club_keys[:5]})")
                        first_players = first_val[club_keys[0]] if club_keys else []
                        if first_players:
                            print(f"     Player keys ({len(first_players[0])}): {list(first_players[0].keys())}")
            elif name.endswith(".csv"):
                print(f"\n  >> CSV Schema: {name}")
                with zf.open(name, "r") as f:
                    ts = io.TextIOWrapper(f, encoding="utf-8-sig", errors="replace")
                    sample_lines = [ts.readline() for _ in range(6)]
                    sample_lines = [l for l in sample_lines if l]
                    row_count = max(0, len(sample_lines) - 1) + sum(1 for _ in ts)
                if sample_lines:
                    reader = csv.reader(sample_lines)
                    rows = list(reader)
                    header = rows[0] if rows else []
                    print(f"     Total data rows: {row_count} | Columns ({len(header)}): {header}")
                    for idx, row in enumerate(rows[1:6], start=1):
                        paired = {h: (row[i] if i < len(row) else "") for i, h in enumerate(header[:10])}
                        print(f"     Row {idx} (first 10 cols): {json.dumps(paired, ensure_ascii=False)}")


def make_shortname(name: str, used: set) -> str:
    clean = re.sub(r"[^A-Za-z0-9 ]+", "", name).upper().split()
    skip = {"FC", "EC", "SC", "AC", "CF", "CD", "CA", "SD", "UD", "CLUBE", "ESPORTE", "FUTEBOL", "SPORT", "ASSOCIACAO", "GREMIO"}
    words = [w for w in clean if w not in skip] or clean
    if len(words) >= 3:
        base = words[0][0] + words[1][0] + words[2][0]
    elif len(words) == 2:
        base = (words[0][:2] + words[1][0]) if len(words[0]) >= 2 else (words[0][0] + words[1][:2])
    else:
        base = (words[0][:3] if words else "CLB").ljust(3, "X")
    base = base[:3].ljust(3, "X")
    if base not in used:
        used.add(base)
        return base
    for ch in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789":
        cand = base[:2] + ch
        if cand not in used:
            used.add(cand)
            return cand
    used.add(base)
    return base


def deterministic_colors(club_name: str) -> tuple[str, str]:
    if club_name in BRAZIL_CLUB_COLORS:
        return BRAZIL_CLUB_COLORS[club_name]
    h = int(hashlib.md5(club_name.encode("utf-8")).hexdigest()[:8], 16)
    palette = [
        ("200, 30, 30", "255, 255, 255"),
        ("20, 70, 175", "255, 255, 255"),
        ("15, 120, 60", "255, 255, 255"),
        ("230, 180, 20", "20, 20, 20"),
        ("30, 30, 35", "240, 240, 240"),
        ("120, 30, 140", "255, 255, 255"),
        ("220, 100, 20", "20, 20, 20"),
        ("0, 130, 150", "255, 255, 255"),
    ]
    return palette[h % len(palette)]


def parse_name(player: dict) -> tuple[str, str]:
    fn = (player.get("first_name") or "").strip()
    ln = (player.get("last_name") or "").strip()
    if fn or ln:
        return (fn or ln)[:64], (ln or fn)[:64]
    cn = (player.get("common_name") or "").strip()
    if not cn:
        return "Player", "Unknown"
    parts = cn.split()
    if len(parts) == 1:
        return "", parts[0][:64]
    return parts[0][:64], " ".join(parts[1:])[:64]


def parse_age(birthdate: str | None) -> int:
    if not birthdate:
        return 24
    m = re.search(r"(\d{4})", str(birthdate))
    if m:
        year = int(m.group(1))
        age = REFERENCE_YEAR - year
        if 15 <= age <= 45:
            return age
    return 24


def num_val(player: dict, key: str, default: float = 60.0) -> float:
    v = player.get(key)
    if v is None or v == "":
        return default
    try:
        return float(v)
    except (TypeError, ValueError):
        return default


def build_profile_xml(player: dict) -> str:
    ovr = num_val(player, "overall_rating", 65.0)
    raw = {
        "physical_balance": num_val(player, "movement_balance", ovr),
        "physical_reaction": num_val(player, "movement_reactions", ovr),
        "physical_acceleration": num_val(player, "movement_acceleration", num_val(player, "pace", ovr)),
        "physical_velocity": num_val(player, "movement_sprint_speed", num_val(player, "pace", ovr)),
        "physical_stamina": num_val(player, "power_stamina", num_val(player, "physicality", ovr)),
        "physical_agility": num_val(player, "movement_agility", ovr),
        "physical_shotpower": num_val(player, "power_shot_power", num_val(player, "shooting", ovr)),
        "technical_standingtackle": num_val(player, "defending_standing_tackle", num_val(player, "defending", ovr)),
        "technical_slidingtackle": num_val(player, "defending_sliding_tackle", num_val(player, "defending", ovr)),
        "technical_ballcontrol": num_val(player, "skill_ball_control", num_val(player, "dribbling", ovr)),
        "technical_dribble": num_val(player, "skill_dribbling", num_val(player, "dribbling", ovr)),
        "technical_shortpass": num_val(player, "attacking_short_passing", num_val(player, "passing", ovr)),
        "technical_highpass": num_val(player, "skill_long_passing", num_val(player, "passing", ovr)),
        "technical_header": num_val(player, "attacking_heading_accuracy", ovr),
        "technical_shot": num_val(player, "attacking_finishing", num_val(player, "shooting", ovr)),
        "technical_volley": num_val(player, "attacking_volleys", num_val(player, "shooting", ovr)),
        "mental_calmness": num_val(player, "mentality_composure", ovr),
        "mental_workrate": num_val(player, "mentality_aggression", ovr),
        "mental_resilience": num_val(player, "power_strength", ovr),
        "mental_defensivepositioning": num_val(player, "defending_awareness", num_val(player, "defending", ovr)),
        "mental_offensivepositioning": num_val(player, "mentality_positioning", ovr),
        "mental_vision": num_val(player, "mentality_vision", num_val(player, "passing", ovr)),
    }
    mean = sum(raw.values()) / len(raw) if raw else 60.0
    mean = max(mean, 1.0)
    lines = []
    for k, v in raw.items():
        norm = max(0.15, min(0.85, (v / mean) * 0.50))
        lines.append(f"<{k}>{norm:.6f}</{k}>")
    return "\n".join(lines) + "\n"


def map_role(pos: str | None) -> str:
    if not pos:
        return "CM"
    p = pos.strip().upper()
    return ROLE_MAP.get(p, "CM")


def overall_to_base_stat(ovr: float) -> float:
    # Map FC 27 overall (40..99) to League-Soccer base_stat (~0.45..0.85)
    val = 0.45 + ((ovr - 45.0) / 50.0) * 0.35
    return round(max(0.40, min(0.88, val)), 6)


def is_womens_league(league_name: str, clubs: dict) -> bool:
    women_markers = ("WSL", "Arkema", "Frauen", "Liga F", "NWSL", "Damallsvenskan", "A-League Women", "Serie A Femminile", "WE League")
    if any(m.lower() in league_name.lower() for m in women_markers):
        return True
    sample_players = []
    for pl in list(clubs.values())[:3]:
        sample_players.extend(pl[:5])
    if sample_players:
        women_count = sum(1 for p in sample_players if "Women" in str(p.get("gender", "")))
        if women_count > len(sample_players) / 2:
            return True
    return False


def build_database() -> None:
    if not BRASIL_ZIP.exists() or not GLOBAL_ZIP.exists():
        raise FileNotFoundError("Missing FC 27 zip files in data/raw_fc27/")

    with zipfile.ZipFile(BRASIL_ZIP, "r") as zf:
        br_data = json.load(io.TextIOWrapper(zf.open("times_fc27.json"), encoding="utf-8-sig"))
    with zipfile.ZipFile(GLOBAL_ZIP, "r") as zf:
        gl_data = json.load(io.TextIOWrapper(zf.open("times_fc27.json"), encoding="utf-8-sig"))

    # Merge leagues: prioritize BRASIL zip, skip generic "Liga do Brasil" from GLOBAL
    merged_leagues: dict[str, dict[str, list[dict]]] = {}
    priority_order = ["Brasileirão Série A", "Brasileirão Série B"]

    for lg in priority_order:
        if lg in br_data:
            merged_leagues[lg] = br_data[lg]

    for lg, clubs in br_data.items():
        if lg not in merged_leagues:
            merged_leagues[lg] = clubs

    skipped_generic_br = 0
    for lg, clubs in gl_data.items():
        if lg == "Liga do Brasil":
            skipped_generic_br = len(clubs)
            continue
        if lg not in merged_leagues:
            merged_leagues[lg] = clubs
        else:
            # Complement any missing clubs in shared leagues
            for club_name, players in clubs.items():
                if club_name not in merged_leagues[lg]:
                    merged_leagues[lg][club_name] = players

    # Filter out women's leagues & clubs with < 11 players, deduplicate player_id per club
    filtered_leagues: dict[str, dict[str, list[dict]]] = {}
    skipped_women_leagues = 0
    skipped_small_clubs = 0
    for lg, clubs in merged_leagues.items():
        if is_womens_league(lg, clubs):
            skipped_women_leagues += 1
            continue
        kept_clubs = {}
        for club_name, players in clubs.items():
            seen_pids = set()
            deduped = []
            for p in players:
                pid = str(p.get("player_id") or "")
                if pid and pid in seen_pids:
                    continue
                if pid:
                    seen_pids.add(pid)
                deduped.append(p)
            if len(deduped) < 11:
                skipped_small_clubs += 1
                continue
            kept_clubs[club_name] = deduped
        if kept_clubs:
            filtered_leagues[lg] = kept_clubs

    # Write fresh SQLite database with exact League-Soccer schema
    if DB_PATH.exists():
        DB_PATH.unlink()
    DB_PATH.parent.mkdir(parents=True, exist_ok=True)

    conn = sqlite3.connect(DB_PATH)
    cur = conn.cursor()

    cur.executescript(
        """
        CREATE TABLE regions(id INTEGER PRIMARY KEY AUTOINCREMENT, name VARCHAR(64));
        CREATE TABLE countries(id INTEGER PRIMARY KEY AUTOINCREMENT, region_id INTEGER, name VARCHAR(64));
        CREATE TABLE leagues(id INTEGER PRIMARY KEY AUTOINCREMENT, country_id INTEGER, name VARCHAR(64), logo_url VARCHAR(512));
        CREATE TABLE teams(
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            league_id INTEGER,
            name VARCHAR(64),
            logo_url VARCHAR(512),
            kit_url VARCHAR(512),
            formation_xml TEXT,
            formation_factory_xml TEXT,
            tactics_xml TEXT,
            tactics_factory_xml TEXT,
            shortname VARCHAR(3),
            color1 VARCHAR(16),
            color2 VARCHAR(16)
        );
        CREATE TABLE players(
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            team_id INTEGER,
            nationalteam_id INTEGER,
            firstname VARCHAR(64),
            lastname VARCHAR(64),
            role VARCHAR(32),
            age INTEGER,
            base_stat FLOAT,
            profile_xml TEXT,
            skincolor INTEGER,
            hairstyle VARCHAR(64),
            haircolor VARCHAR(64),
            height FLOAT,
            weight FLOAT,
            formationorder INTEGER,
            nationalteamformationorder INTEGER
        );
        CREATE TABLE tournaments(
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name VARCHAR(64),
            location_type INTEGER,
            location_id INTEGER,
            has_knockoutphase INTEGER,
            has_groupphase INTEGER,
            prizemoney INTEGER
        );
        CREATE TABLE tournamentdata(
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            tournament_id INTEGER,
            year INTEGER,
            xmldata TEXT
        );
        """
    )

    region_ids: dict[str, int] = {}
    country_ids: dict[str, int] = {}

    def get_country_id(league_name: str) -> int:
        c_name, r_name = LEAGUE_COUNTRY_MAP.get(league_name, ("International", "International"))
        if r_name not in region_ids:
            cur.execute("INSERT INTO regions (name) VALUES (?)", (r_name,))
            region_ids[r_name] = cur.lastrowid
        if c_name not in country_ids:
            cur.execute("INSERT INTO countries (region_id, name) VALUES (?, ?)", (region_ids[r_name], c_name))
            country_ids[c_name] = cur.lastrowid
        return country_ids[c_name]

    used_shortnames: set[str] = set()
    total_leagues = 0
    total_teams = 0
    br_teams = 0
    total_players = 0
    br_players = 0
    defaulted_hw = 0

    for league_name, clubs in filtered_leagues.items():
        cid = get_country_id(league_name)
        cur.execute(
            "INSERT INTO leagues (country_id, name, logo_url) VALUES (?, ?, ?)",
            (cid, league_name[:64], ""),
        )
        league_id = cur.lastrowid
        total_leagues += 1
        is_br_league = league_name in ("Brasileirão Série A", "Brasileirão Série B")

        for club_name, players in clubs.items():
            short = make_shortname(club_name, used_shortnames)
            c1, c2 = deterministic_colors(club_name)
            cur.execute(
                """
                INSERT INTO teams (
                    league_id, name, logo_url, kit_url,
                    formation_xml, formation_factory_xml,
                    tactics_xml, tactics_factory_xml,
                    shortname, color1, color2
                ) VALUES (?, ?, '', '', ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    league_id,
                    club_name[:64],
                    DEFAULT_FORMATION_XML,
                    DEFAULT_FORMATION_XML,
                    DEFAULT_TACTICS_XML,
                    DEFAULT_TACTICS_XML,
                    short,
                    c1,
                    c2,
                ),
            )
            team_id = cur.lastrowid
            total_teams += 1
            if is_br_league:
                br_teams += 1

            # Assign 11 starters matching FORMATION_SLOTS by highest overall_rating
            by_ovr = sorted(players, key=lambda p: -num_val(p, "overall_rating", 60.0))
            p_roles = [map_role(p.get("position")) for p in by_ovr]
            slot_assigned = [-1] * len(FORMATION_SLOTS)
            used_indices: set[int] = set()

            def fill_slots(pred):
                for s_idx, s_role in enumerate(FORMATION_SLOTS):
                    if slot_assigned[s_idx] != -1:
                        continue
                    for p_idx, p_role in enumerate(p_roles):
                        if p_idx not in used_indices and pred(s_role, p_role):
                            slot_assigned[s_idx] = p_idx
                            used_indices.add(p_idx)
                            break

            fill_slots(lambda sr, pr: sr == pr)
            fill_slots(lambda sr, pr: role_line(sr) == role_line(pr))
            fill_slots(lambda sr, pr: (role_line(sr) == 0) == (role_line(pr) == 0))
            fill_slots(lambda sr, pr: True)

            ordered_players = [by_ovr[idx] for idx in slot_assigned if idx != -1]
            bench_players = [by_ovr[i] for i in range(len(by_ovr)) if i not in used_indices]
            # Put best backup GK first on the bench, then remaining subs by OVR
            bench_players.sort(key=lambda p: (0 if map_role(p.get("position")) == "GK" else 1, -num_val(p, "overall_rating", 60.0)))
            ordered_players.extend(bench_players)
            for idx, p in enumerate(ordered_players):
                fn, ln = parse_name(p)
                role = map_role(p.get("position"))
                age = parse_age(p.get("birthdate"))
                ovr = num_val(p, "overall_rating", 65.0)
                base_stat = overall_to_base_stat(ovr)
                profile_xml = build_profile_xml(p)

                h_cm = p.get("height_cm")
                w_kg = p.get("weight_kg")
                if not h_cm or not w_kg:
                    defaulted_hw += 1
                height = round(float(h_cm) / 100.0, 2) if h_cm else 1.80
                weight = round(float(w_kg), 1) if w_kg else 75.0

                pid_hash = int(hashlib.md5(f"{fn}{ln}{idx}".encode("utf-8")).hexdigest()[:8], 16)
                skin = (pid_hash % 4) + 1
                hairstyle = HAIRSTYLES[pid_hash % len(HAIRSTYLES)]
                haircolor = HAIRCOLORS[(pid_hash >> 4) % len(HAIRCOLORS)]

                cur.execute(
                    """
                    INSERT INTO players (
                        team_id, nationalteam_id, firstname, lastname, role, age,
                        base_stat, profile_xml, skincolor, hairstyle, haircolor,
                        height, weight, formationorder, nationalteamformationorder
                    ) VALUES (?, -1, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, -1)
                    """,
                    (
                        team_id,
                        fn,
                        ln,
                        role,
                        age,
                        base_stat,
                        profile_xml,
                        skin,
                        hairstyle,
                        haircolor,
                        height,
                        weight,
                        idx,
                    ),
                )
                total_players += 1
                if is_br_league:
                    br_players += 1

    conn.commit()
    conn.close()

    report = (
        f"FC 27 -> League-Soccer Import Report\n"
        f"====================================\n"
        f"Output DB: {DB_PATH.relative_to(REPO_ROOT)}\n"
        f"Total leagues imported: {total_leagues}\n"
        f"Total clubs imported: {total_teams} (Brasil Serie A+B: {br_teams}, Rest of World: {total_teams - br_teams})\n"
        f"Total players imported: {total_players} (Brasil Serie A+B: {br_players}, Rest of World: {total_players - br_players})\n"
        f"Skipped generic 'Liga do Brasil' clubs from global zip: {skipped_generic_br}\n"
        f"Skipped women's leagues (to keep men's career transfer market consistent): {skipped_women_leagues}\n"
        f"Skipped clubs with <11 players: {skipped_small_clubs}\n"
        f"Players with defaulted height/weight (1.80m / 75.0kg): {defaulted_hw}\n"
    )
    REPORT_PATH.write_text(report, encoding="utf-8")
    print(report)


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspect and import FC 27 datasets for League-Soccer.")
    parser.add_argument("--inspect", action="store_true", help="Inspect JSON/CSV schemas without modifying DB.")
    parser.add_argument("--build", action="store_true", help="Generate database.sqlite and import_report.txt.")
    args = parser.parse_args()

    if args.inspect:
        inspect_zip(BRASIL_ZIP, "BRASIL")
        inspect_zip(GLOBAL_ZIP, "GLOBAL")
        return 0

    build_database()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
