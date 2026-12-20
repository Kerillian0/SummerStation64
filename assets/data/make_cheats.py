#!/usr/bin/env python3
"""Pick each N64 game's essential cheats from libretro-database's lists.

    python3 assets/data/make_cheats.py <folder of .cht files> --bin assets/data/cheats.bin

(--json FILE writes the same lists to look through; --check names the hand
picks a list hasn't got.)

The lists (cht/Nintendo - Nintendo 64, CC-BY-SA 4.0) hold up to 30,000 cheats
a game. A list with 50 cheats or fewer is kept whole. Of a longer one this
keeps at most 50: infinite lives, health and ammo, everything unlocked, moon
jumps, and the fun ones (by hand for the well-known games, cheat_picks.txt).
A list belongs to one version of a game (its No-Intro name), since codes
differ between versions.

Left out: what the menu's cheat engine (src/boot/cheats.c) can't run (codes
for a GameShark's own button; two conditions in a row, which it would take as
"always"), and what isn't a cheat: values to fill in ("modifiers"), button
tests, volumes, and codes whose own name says they crash or freeze the game.
"""
import html, json, os, re, struct, sys, zlib
from collections import Counter

MOST = 50                   # cheats a game
ENOUGH = 12                 # hand picks a game: fewer, and the rules add theirs
LINES_MOST = 24             # code lines a cheat: the menu runs 64 at once
LINES_SMALL = 48            # the same in a list that is kept whole
NAME_MOST = 46
HERE = os.path.dirname(os.path.abspath(__file__))
DAT = os.path.join(HERE, "..", "..", "build", "no-intro-n64.dat")
NOT_RETAIL = re.compile(r"\((Beta|Proto|Demo|Kiosk|Sample|Debug|iQue|Aftermarket|Unl|Pirate)|GameCube|Virtual Console|Lodgenet", re.I)

WRITE, COND, BOOT = {0x80, 0x81, 0xA0, 0xA1}, {0xD0, 0xD1, 0xD2, 0xD3}, {0xF0, 0xF1, 0xEE, 0xFF}


def read_dat():
    games = {}
    for m in re.finditer(r"^\s*rom \( (.*) \)\s*$", open(DAT, encoding="utf-8").read(), re.M):
        name, code = re.search(r'name "([^"]*)"', m[1]), re.search(r'serial "([A-Z0-9]{4})"', m[1])
        if name and code and name[1].lower().endswith(".z64"):
            games[name[1][:-4]] = code[1]
    return games


def read_cht(path):
    text = open(path, encoding="utf-8", errors="replace").read()
    keys = dict(re.findall(r'^\s*(\w+)\s*=\s*"?(.*?)"?\s*$', text, re.M))
    for i in range(int(keys.get("cheats") or 0)):
        codes = []
        for part in re.split(r"[+,;]", keys.get("cheat%d_code" % i, "")):
            if not part.strip():
                continue
            m = re.fullmatch(r"([0-9A-Fa-f]{8})[\s:\-]*([0-9A-Fa-f]{4})", part.strip())
            if not m:
                codes = []          # a value to fill in ("????")
                break
            codes.append((int(m[1], 16), int(m[2], 16)))
        if codes:
            yield keys.get("cheat%d_desc" % i, "").strip(), codes


def runs(codes):
    """The menu's engine does what the list means."""
    i, writes = 0, 0
    while i < len(codes):
        kind = codes[i][0] >> 24
        if kind in COND or kind == 0x50:
            if i + 1 >= len(codes) or codes[i + 1][0] >> 24 not in WRITE:
                return False
            i += 1
        elif kind not in WRITE and kind not in BOOT:
            return False
        writes += 1
        i += 1
    return writes > 0


# ---- names ----
BUTTONS = [(0x8000, "A"), (0x4000, "B"), (0x2000, "Z"), (0x1000, "START"), (0x0800, "D-Up"), (0x0400, "D-Down"), (0x0200, "D-Left"),
           (0x0100, "D-Right"), (0x0020, "L"), (0x0010, "R"), (0x0008, "C-Up"), (0x0004, "C-Down"), (0x0002, "C-Left"), (0x0001, "C-Right")]


TYPOS = {"invincibilty": "Invincibility", "invincibillity": "Invincibility", "missilies": "Missiles", "accelleration": "Acceleration", "recipies": "Recipes", "rocker launcher": "Rocket Launcher",
         "automaticly": "Automatically", "bananna": "Banana", "sentury": "Sentry", "indestructable": "Indestructible", "charactors": "Characters", "weopons": "Weapons", "amunition": "Ammo", "ammunition": "Ammo",
         "infnite": "Infinite", "infintie": "Infinite", "recieving": "Receiving", "recieve": "Receive", "feally": "Really", "invisable": "Invisible", "verticol": "Vertical",
         "aliice": "Alice", "radiers": "Raiders", "moustach mode": "Moustache Mode", "noone": "No One", "fransisco": "Francisco", "tie-die": "Tie-Dye", "rynolds": "Reynolds", "doesn't effect": "Doesn't Affect"}


def tidy(name):
    n = re.sub(r"<[^>]*>", "", html.unescape(name)).replace("_", " ").replace("\u2019", "'")
    n = re.sub(r"\[[^\]]*\]", "", n)
    n = re.sub(r"\b(Inf|Infin|Unlimited|Infinte|Infinate|Infinit)\b\.?", "Infinite", n, flags=re.I)
    n = re.sub(r"\((?:by|found by|credits?|thanks|\d+ ?mb|.*?(?:above|below|note|cheat device|gameshark|gs ?pro|\d\.\d).*?)[^)]*\)", "", n, flags=re.I)
    n = re.sub("|".join(TYPOS), lambda m: TYPOS[m[0].lower()], n, flags=re.I)
    n = re.sub(r"\bPlayer ([1-4])\b", r"P\1", n, flags=re.I)
    n = re.sub(r"\s+", " ", n).strip(" *-:;,.~!")
    n = re.sub(r",\s*Gold Medals & Goals Completed$", "", n)
    n = re.sub(r"^(.*?) (All Levels Open|Have All 5 Of 5 Stat Points & All Decks)$", lambda m: m[1] + (": All Levels and Goals" if m[2][0] == "A" else ": Best Stats, All Decks"), n)
    if len(n) > NAME_MOST:
        n = re.sub(r"\s*\((?![^)]*(?:press|hold|button|[ABLRZ]\b))[^)]*\)", "", n).strip(" *-:;,.")
    if n and (n.isupper() or n.islower()) and len(n) > 4:
        n = n.title().replace("'S", "'s").replace("'T", "'t")
    return n


SAME = {"health": "energy", "invincibility": "invincible", "invulnerable": "invincible", "invulnerability": "invincible", "bullets": "ammo", "thru": "through", "1st": "first",
        "cash": "money", "shields": "shield", "cannot": "can't", "maximum": "max", "full": "max", "guns": "weapons", "gun": "weapon", "time": "timer", "opened": "unlocked",
        "open": "unlocked", "unlock": "unlocked", "tracks": "track", "levels": "level", "winner": "first", "win": "first", "race": "", "untouchable": "invincible", "never": "don't", "moonjump": "moon jump"}


def key(name):
    """Two names for the same thing give the same key: the words that matter, in any order."""
    n = re.sub(r"[\(\[].*?[\)\]]", " ", name.lower())
    words = " ".join(SAME.get(w, w) for w in re.findall(r"[a-z0-9']+", n)).split()
    few = [w for w in words if w not in ("have", "has", "get", "the", "a", "an", "always", "code", "codes", "press", "for", "p1", "1p", "button", "mode", "improved", "better",
                                         "revised", "you", "your", "of", "in", "to", "on", "and", "is", "cheat", "cheats", "with", "super", "when", "at", "alternate",
                                         "place", "finish", "be", "all", "player", "players", "1")]
    k = " ".join(sorted(set(few or words)))
    return {"stop timer": "infinite timer", "freeze timer": "infinite timer", "frozen timer": "infinite timer", "stopped timer": "infinite timer", "damage don't take": "invincible", "damage no": "invincible"}.get(k, k)


def pads(cheats):
    """Where this version keeps player 1's buttons, from its Activator codes."""
    at = {}
    for name, codes in cheats:
        m = re.match(r"(Dual Activator|Activator 1|Activator 2)( P1)?( #\d+)?$", name.strip(), re.I)
        if m and len(codes) == 1:
            what = m[1].lower()
            at[codes[0][0] & 0xFFFFFF] = 8 if what.endswith("1") else 0 if what.endswith("2") else -1
    return at


def held(codes, at):
    """"hold L", when every condition looks at player 1's buttons; None if it looks at something else."""
    got = set()
    for a, v in codes:
        if a >> 24 in COND:
            where = at.get(a & 0xFFFFFF)
            if where is None:
                return None
            got.add("+".join(n for bit, n in BUTTONS if (v << 8 if where == 8 else v) & bit))
    got.discard("")
    return "/".join(sorted(got)) if 0 < len(got) <= 2 else None


def with_buttons(name, codes, at):
    if any(a >> 24 in COND for a, _ in codes) and not re.search(r"press|hold|button|\b[ABLRZ]\b|\bd-?pad|\bc-?(up|down|left|right)|start\b", name, re.I):
        how = held(codes, at)
        if how and len(name) + len(how) + 8 <= NAME_MOST:
            name += " (hold %s)" % how
    return name


# ---- what a cheat is worth ----
JUNK = re.compile(r"\boff\b|\balternate\b|\bfake\b|\b[34]p\b|\bp[34]\b|players? [34]\b|reversal|attack (to|from)|\bfront\b|\bdon'?t get\b|no max|screwed|"
    r"\bless\b|\bweak|\bworse|\bslower|\bnever (get|have|display|cheat|special|blurry)|multiplayer|multi player|\bvs\b|natalya|semi\b|\bnear\b|break max|epileptic|fart|"
    r"gain ammo|props|collision|untouch|everyone|all players|both (players|teams)|home team|team (one|two|[12])|\bugly|\bweird|\bcrazy|\bstuck|\btwitch|"
    r"topless|crotch|assbackwards|f!@#|retard|shitty|sh\*t|\bgay\b|naked|nude|always place ([2-9]|last)|(place|be|finish) ?(in )?(2nd|3rd|[4-9]th|last)|no turbo|quick/no|never use this|oeffnet|\boffen|kontinuierlich|\bextra runden|verf.gbar|\bund\b|\bzeit\b|"
    r"auto lose|takes? (double|twice)|never 'rumble'|half ass|throbbing|reset game|fourth down|4th down|in (2nd|8th)|keycode|open menu to|charakter|twice as fast$|% energy|messed up|kind of\)|never play|set gold|^always play$|bosses$|"
    r"boss (has|with)|boss('s)? (health|energy)|\bbald\b|beard|tattoo|\bhead \d|\btorso|\blegs?\b|"
    r"not take|random|sometimes|mostly|except|\bpart [2-9]|activator|modifier|digit|\bslot \d|regional|lock ?out|bypass|master code|enabl|must be on|\bdefault\b|see (above|note)|note\b|freez|crash|glitch|"
    r"\bcrowd|announcer|volume|\bsfx|\bsounds?\b|\bmusic\b|brightness|\bname \d|^\W*\d+\W*$|^door|\btest\b|unknown|beta\b|\?|period length|\bcpu\b|computer|com\d|"
    r"opponents? (has|have|get|start|infinite|always|score|max)|no (health|energy|lives|ammo|time ?outs|money|weapons|armou?r|shield|points|fuel)|"
    r"never wins|always loses?|can'?t (use|move|jump|win|pause|select|pick|see|walk|shoot|attack|get|talk|run|access|turn|buy)|disable|away team|"
    r"unendlich|unbesiegbar|unsichtbar|benutze|immer|keine|\balle\b|leben|toujours|illimit|infinit[oa]s?\b|vidas|\btodos\b|"
    r"1.hit death|instant death|dead\b|one hit (and|&) (you|die)|always die|start(s)? with (0|no)\b|quick (death|lose)|blank|untitled|\bhud\b|transparent|texture|polygon|"
    r"\bno name\b|\bfog\b|\bcolou?r|\bhair\b|\bshirt\b|\bpants\b|shadow|palette|skybox|\bsky\b|\bcamera\b|\bzoom|size\b|height\b|width\b|coordinate|position\b|\bangle|pointer|timer speed", re.I)
RULES = [
    (100, "stay alive", r"invincib|invulnerab|\bgod mode|infinite (health|energy|hearts?|life\b|hp|vitality|stamina|armou?r|shields?|air|oxygen|breath|hit points|damage)|"
                        r"(don'?t|never|no|can'?t) (take|lose|receive|taking|losing|get)\w* (any )?(damage|health|energy|hurt|hit|life|hp)|no damage|never die|always (have )?(full|max) (health|energy|hp|life|shield)|totally invinc|"
                        r"infinite (max )?(health|energy)"),
    (98, "stay alive", r"infinite (lives|continues|credits|retries|tries|chances|lifes)|never lose lives|gain lives|max lives|(99|50|100) lives|infinite boosts? ?lives"),
    (94, "never run out", r"infinite (.{0,24})?(ammo|bullets|missiles|rockets|grenades|bombs|bombchus?|arrows|magic|mana|mp\b|eggs|feathers|seeds|nuts|sticks|fuel|nitros?|turbos?|boosts?|smart bombs|weapons?|items?|lasers?|mines|power|force|special|specials|honeycombs?|jinjos|mushrooms|shells|balloons|super ?moves?|gas|juice|seekers|reloads?)"),
    (92, "money and time", r"infinite (.{0,18})?(money|rupees|cash|coins|gold|gil|points|credits|rings|bananas|creation points|attribute points|notes|gems|stars|crystals|dollars|experience|exp|time|timeouts|time outs|tokens|strikes|turns|crystal|keys)|stop(ped)? timer|timer (stopped|frozen)|freeze timer|freeze time|max(imum)? (money|rupees|cash|coins|gold|rings|exp\w*)|lots of (money|cash)|time (doesn'?t|never|always)"),
    (90, "unlocked", r"unlock|(have|all|every|open|enable|access|activate) .{0,22}(levels?|characters?|tracks?|cars?|courses?|cups?|weapons?|items?|guns|keys?|cheats?|stages?|worlds?|extras|secrets?|missions?|vehicles|bikes?|boats|boards|boarders|riders|racers|fighters|wrestlers|teams|stars|medallions|stones|songs|masks|equipment|maps?|moves|abilities|planets|ships|machines|pok.mon|badges|medals|puzzles|jiggies|notes|cards|modes|bosses|upgrades|costumes|heart containers|bottles|trophies|gold|bananas)|all .{0,16}(open|unlocked|available)$"),
    (84, "power", r"moon ?jump|\bmega jump|super jump|infinite jumps?|jump (higher|really high)|levitat|\bfly|walk (through|thru) walls|no clip|walk on (water|walls)|super.?sprint|super speed|max(imum)? speed|speed boost|(run|move|drive|swim) (faster|fast|quick)|turbo (boost|mode)|fast (run|walk|swim)"),
    (80, "power", r"level select|stage select|debug (mode|menu)|sound ?test$|always (place |finish |in |get |be )?(1st|first|win)|\bwin (the )?(race|match|game|every|always)|instant win|(1|one|single).?hit (kill|ko|k\.o)|quick (kill|win|ko)|easy (kill|ko|win)|enemies (die|dead)|only need (1|one|2)|need only"),
    (76, "power", r"max(imum)? (power|strength|stats?|level|attack|defen[sc]e|hp|mp|health|energy|stamina|magic|skill|all|ammo|abilit\w+|spirit)|rapid fire|auto.?fire|all stats|super strength|\bstrong(er|est)?$|super strong|double damage$|^(player )?invisib"),
    (70, "have it", r"^(have|start with|always have|begin with|get|extra|p1 have|p1 has) |power.?up"),
    (64, "fun", r"wide ?screen|60 ?fps|big.?head|giant|\btiny|mini\b|paper|play as|playable|always night|always day|low gravity|no gravity|gravity|slow.?mo|donkey kong mode|dk mode|fat\b|skinny|upside|mirror|mega\b|huge|small|pimp"),
    (60, "power", r"^infinite |^max |^always |^never |hit anywhere|take objects|press .{1,14} (for|to)|hold .{1,14} (for|to)|\b[LRZ] button|fast\b|quick\b|super\b|turbo"),
]
RULES = [(s, g, re.compile(r, re.I)) for s, g, r in RULES]
THEIRS = re.compile(r"\bP([2-4])\b|\b(opponents?|enem(y|ies)|rivals?|away|team 2|boss)\b", re.I)


def worth(name, codes, anything=False):
    if anything:                # a list kept whole: only the group and the order are asked for
        return next(((s, g) for s, g, rule in RULES if rule.search(name)), (0, "more"))
    if JUNK.search(name) or len(re.sub(r"[^A-Za-z]", "", name)) < 4 or len(name) > NAME_MOST:
        return 0, ""
    for score, group, rule in RULES:
        if rule.search(name):
            who = re.search(r"\bP([2-4])\b|\bplayers? ([2-4])", name)
            if who:
                score -= {"2": 12, "3": 26, "4": 28}[who[1] or who[2]]
            elif THEIRS.search(name) and not re.search(r"hit|die|dead|kill|no ", name, re.I):
                score -= 30
            score -= max(0, len(codes) - 10) // 2 + (3 if re.search(r"#\d|\balt", name) else 0)
            return score, group
    return 0, ""


CAPS = {"have it": 12, "fun": 10, "never run out": 12, "unlocked": 14, "power": 16, "stay alive": 8, "money and time": 8}

NOT_CHEAT = re.compile(r"\?(?! Boxes|'s)|debug save|activator|modif[eiy]|must be on|^enable code|master code|lock ?out|bypass|regional|volume|\bfake\b|never use|device button|restore defaults|"
    r"(game|which|it) (freezes|crashes|doesn't load)|crash|freezes\b|white after|freeze game|reset game|screwed|screwy|messed|mess-up|glitch|smear|stretched|flash(y|es)\b|strobe|"
    r"unendlich|unbe(siegbar|grenz)|unsichtbar|benutze|immer|keine|\balle\b|leben\b|stopt|frieren|habe\b|mannschaft|gewinnt|schiel|charakter|niedrige|statischer|extra runden|schlechte|fuer|oeffnet|kontinuierlich|"
    r"topless|crotch|assbackwards|f!@#|\?\?\?|spell\?|retard|shitty|sh\*t|\bgay\b|naked|nude|half ass|throbbing|keycode|set gold|data screen|^(name|time|score|letter|slot|team|worm|player type|player size) #?\d+( \w)?$|"
    r"(sound|music|voice|text) (mode|setting|settings|speed)|^(p[1-4]|sfx|bgm|crowd|speech|difficulty|option|penalties|offsides|icing|shots|fouls|corners)$|\(\?|coordinate", re.I)


def bare(name):
    """Only a thing's name ("Greg Ray"): says nothing about what the code does."""
    return not any(rule.search(name) for _, _, rule in RULES) and not re.search(
        r"\b(no|not|don't|doesn't|can't|can|cannot|all|every|any|is|are|has|have|never|always|only|one|more|most|less|low|high|higher|big|bigger|little|small|large|enlarge|shrink|start|stop|turn|"
        r"hit|hits|wins?|score|points|double|half|quad|takes?|takes|mode|play|start|beat|finish|complete|everyone|both|neither|enemies|damage|health|energy|on|off|up|down|press|hold|jump|speed|"
        r"enable|activate|disable|open|unlock|scores|maximum|max|infinite|spell|stadium|strict|bonus|finished|complete|fast|slow|quick|easy|hard|view|skip|auto|found|free|cost|costs|lose|loses|gain|get|remove|see|walk|move|reset|select|menu|debug|invisible|\d+%)\b", name, re.I)


def is_cheat(name, codes):
    if NOT_CHEAT.search(name) or len(re.sub(r"[^A-Za-z0-9]", "", name)) < 4:
        return False
    return not (bare(name) and all(v == 0 for a, v in codes if a >> 24 in WRITE))


def whole(cheats):
    """Every real cheat of a list, once: [(name, codes)]."""
    at, got, names, seen = pads(cheats), [], set(), set()
    for raw, codes in cheats:
        name = tidy(raw)
        if len(codes) > LINES_SMALL or not runs(codes) or not is_cheat(name, codes):
            continue
        if name.lower() in names or tuple(codes) in seen:
            continue
        names.add(name.lower())
        seen.add(tuple(codes))
        got.append((name, codes))
    return got


def read_picks():
    """{game title: [(group, [source names], shown name or None)]} from cheat_picks.txt; "*" is every game, "" a name never shown"""
    games, here, group = {"*": []}, None, ""
    for line in open(os.path.join(HERE, "cheat_picks.txt"), encoding="utf-8"):
        line = line.strip()
        if not line or line[0] == "#":
            continue
        if line[0] == "=":
            here = []
            for title in line[1:].split("|"):
                games[title.strip()] = here
        elif line[0] == "[":
            group = line.strip("[]")
        elif line[0] == "@":        # @ Infinite Ammo: % = Shotgun | Pistol
            label, _, names = line[1:].strip().partition(" = ")
            for n in names.split(" | "):
                here.append((group, [n.strip()], label.replace("%", n.strip())))
        elif line[0] == "-":
            here.append((group, [line[1:].strip()], ""))
        else:
            source, _, shown = line.partition(" > ")
            here.append((group, [n.strip() for n in source.split(" | ")], shown.strip() or None))
    return games


def picks_of(name, hand):
    """The hand picks of the game this version belongs to."""
    return hand.get(name.split(" (")[0])


def by_hand(cheats, wanted):
    """([picked], [wanted names this list hasn't got])"""
    at, have, got, missing = pads(cheats), {}, [], []
    for raw, codes in cheats:
        name = tidy(raw).lower()
        if len(codes) <= LINES_MOST and name not in have and runs(codes):
            have[name] = codes
    for group, names, shown in wanted:
        source = next((tidy(n) for n in names if tidy(n).lower() in have), None)
        if source is None:
            missing.append(names[0])
            continue
        codes, label = have[source.lower()], shown if shown is not None else source
        if any(codes == g[3] for g in got):
            continue
        if any(a >> 24 in COND for a, _ in codes) and not re.search(r"\((press|hold|C-|D-|P1 press)|press ", label):
            how = held(codes, at)
            if how:
                label += " (hold %s)" % how
        got.append((100, group, label, codes, source))
    return got, missing


def pick(cheats):
    """([picked: score, group, name, codes], the code that must be on or None, [left out, worth a look])"""
    at, must, found, have, out = pads(cheats), None, [], {}, []
    pattern = Counter(re.sub(r"\d+", "#", n) for n, _ in cheats)
    for order, (raw, codes) in enumerate(cheats):
        kinds = {a >> 24 for a, _ in codes}
        if re.search(r"must be on|enabl|master", raw, re.I) and kinds & {0xF1, 0xFF, 0xEE, 0xF0} and kinds <= BOOT | WRITE | {0xDE}:
            worse = bool(re.search(r"hi(gh)?.?res|lo(w)?.?res|device|\d\.\d|long version|hack", raw, re.I))
            if must is None or (must[0] and not worse):
                must = (worse, raw, [c for c in codes if c[0] >> 24 != 0xDE])
            continue
        name = tidy(raw)
        if len(codes) > LINES_MOST or not runs(codes):
            continue
        score, group = worth(name, codes)
        if pattern[re.sub(r"\d+", "#", raw)] > 4 and re.search(r"\d\W*$", raw) and not re.search(r"P\d", raw):
            score = 0               # "Soldier #12"
        if score:
            name = with_buttons(name, codes, at)
        if score <= 0:
            if name and len(name) <= NAME_MOST and not JUNK.search(name):
                out.append(name)
            continue
        k = key(name)
        if k in have:
            if score > have[k][0]:
                have[k][:] = [score, group, order, name, codes]
            continue
        have[k] = [score, group, order, name, codes]
        found.append(have[k])
    found.sort(key=lambda f: (-f[0], f[2]))
    got, per, heads, seen = [], Counter(), Counter(), set()
    for again in (0, 1):            # a second look, without the groups' limits
      for f in found:
        if f[5] if len(f) > 5 else False:
            continue
        head = re.split(r" - | \(|: | in | on ", f[3])[0].lower()      # one cheat a level: a few at most
        same = tuple(f[4])
        mine = "max " in f[3].lower() and key(re.sub(r"\bmax(imum)?\b", "Infinite", f[3], flags=re.I)) in have
        if same in seen or mine:
            continue
        if len(got) >= MOST or f[0] < 50 or heads[head] >= (8 if again else 5) or (not again and per[f[1]] >= CAPS.get(f[1], 99)):
            if again:
                out.insert(0, f[3])
            continue
        heads[head] += 1
        seen.add(same)
        per[f[1]] += 1
        f.append(True)
        got.append((f[0], f[1], f[3], f[4], None))
    got.sort(key=lambda g: -g[0])
    return got, must and must[2], out


def pack(picks, path):
    """The file baked into the menu (src/menu/cheat_lists.h has its layout)."""
    def line(codes):
        return "".join("%08X%04X" % tuple(c) for c in codes)
    index, body = [], b""
    lists = sorted((p for p in picks if p["picks"]), key=lambda p: (p["code"], p["rev"]))
    for p in lists:
        text, groups = "", list(dict.fromkeys(g[1] for g in p["picks"]))
        if p["must"]:
            text += "!" + line(p["must"]) + "\n"
        for group in [g for g in groups if g != "more"] + ["more"] * ("more" in groups):
            text += "[" + group[0].upper() + group[1:] + "\n"
            for g in p["picks"]:
                if g[1] == group:
                    assert "\t" not in g[2] and g[2][0] not in "![", g[2]
                    g[2].encode("latin-1")      # the 4 MB console's font has these letters
                    text += g[2] + "\t" + line(g[3]) + "\n"
        plain = text.encode()
        small = zlib.compress(plain, 9)
        index.append((p["code"].encode(), p["rev"], len(p["picks"]), len(small), len(plain), len(body)))
        body += small
    start = 12 + 16 * len(index)
    with open(path, "wb") as f:
        f.write(b"SS64CHT1" + struct.pack(">I", len(index)))
        for code, rev, count, small, plain, at in index:
            f.write(code + struct.pack(">BBHHHI", rev, count, small, plain, 0, start + at))
        f.write(body)
    print("%s: %d lists, %d KB" % (path, len(index), (start + len(body)) // 1024))


def main():
    games, picks, hand = read_dat(), [], read_picks()
    shorter = {tidy(n).lower(): shown or "" for _, names, shown in hand.pop("*") for n in names}
    for file in sorted(os.listdir(sys.argv[1])):
        name = file[:-4]
        if name not in games or NOT_RETAIL.search(name):
            continue
        cheats = list(read_cht(os.path.join(sys.argv[1], file)))
        got, must, out = pick(cheats)
        wanted = picks_of(name, hand) or []
        mine, missing = by_hand(cheats, wanted)
        if missing and "--check" in sys.argv and "USA" in name and "Rev" not in name:
            print("%s: not in its list: %s" % (name, " | ".join(missing)))
        mine, gone = [m for m in mine if m[2]], {m[4].lower() for m in mine if not m[2]}
        every = [c for c in whole(cheats) if c[0].lower() not in gone and shorter.get(c[0].lower()) != ""]
        chosen, codes = gone | {m[4].lower() for m in mine}, [m[3] for m in mine]
        rest = [g for g in got if g[3] not in codes and key(g[2]) not in {key(m[2]) for m in mine} | {key(m[4]) for m in mine}]
        if len(every) <= MOST:
            names = {m[2].lower() for m in mine}
            rest, run, spare = [], [], []
            for n, c in every + [("", [])]:
                if n and bare(n):
                    run.append(n)
                else:
                    spare += [x for x in run if x.lower() not in chosen] if len(run) > 3 else []
                    run = []
            for n, c in every:
                score, group = worth(n, c, True)
                if n.lower() not in chosen and c not in codes and n.lower() not in names and n not in spare:
                    label = shorter.get(n.lower(), n)
                    if label:
                        rest.append((score, group, with_buttons(label, c, pads(cheats)), c, n if label != n else None))
            rest.sort(key=lambda g: -g[0])
            got = mine + rest
        elif len(mine) >= ENOUGH:
            got = mine
        else:
            got = (mine + rest)[:MOST]
        got = [g for g in got if len(g[2]) <= NAME_MOST]
        taken = {g[2].lower() for g in got} | chosen
        out = list(dict.fromkeys(o for o in [g[2] for g in rest] + out + [n for n, _ in every] if o.lower() not in taken))
        if len(got) > MOST + 4:
            print("%s: %d cheats" % (name, len(got)))
        rev = re.search(r"\(Rev (\w+)\)", name)
        picks.append({"name": name, "code": games[name], "rev": 0 if not rev else int(rev[1]) if rev[1].isdigit() else ord(rev[1]) - 64,
                      "of": len(cheats), "all": len(every) <= MOST, "usable": len(every), "hand": len(mine), "must": must, "picks": got, "out": out[:120]})
    if "--json" in sys.argv:
        json.dump(picks, open(sys.argv[sys.argv.index("--json") + 1], "w"))
    if "--bin" in sys.argv:
        pack(picks, sys.argv[sys.argv.index("--bin") + 1])
    n = [len(p["picks"]) for p in picks]
    print("%d versions, %d with cheats, %d cheats, %d kept whole, at most %d, %d need a code on" % (len(n), sum(x > 0 for x in n), sum(n), sum(p["all"] and bool(p["picks"]) for p in picks), max(n), sum(bool(p["must"]) for p in picks)))


if __name__ == "__main__":
    main()
