#!/usr/bin/env python3
"""One-time roster authoring helper for RETRO DIAMOND 9.

Generates assets/teams/teams.txt (eight fictional teams, 9 batters + 3 pitchers
each) from name lists and team "styles". The output is plain text so it can be
edited by hand afterwards; tools/asset_converter.py turns it into C data.
All names are invented combinations; no real player likenesses are used.
"""
import os
import random

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FIRST = ["Ace", "Buck", "Cal", "Dex", "Eli", "Finn", "Gus", "Hank", "Ike", "Jax", "Kip", "Lou", "Moe", "Ned",
         "Oz", "Pip", "Quin", "Rex", "Sid", "Tad", "Uly", "Vic", "Walt", "Zeke", "Arlo", "Bo", "Cy", "Duke",
         "Emmet", "Flint", "Gabe", "Hal", "Jojo", "Kit", "Lefty", "Mack", "Nico", "Otis", "Percy", "Rudy",
         "Sal", "Teddy", "Vance", "Wes", "Abe", "Benji", "Chet", "Dutch", "Ezra", "Floyd", "Gil", "Hoss"]
LAST = ["Halloway", "Brickfield", "Cranewell", "Dashmore", "Embers", "Fairbanks", "Gallowmere", "Hightower",
        "Ironsides", "Jumpwell", "Kettleby", "Longshore", "Moondale", "Nettlefield", "Oakhurst", "Pebbleton",
        "Quickstep", "Rivermill", "Stonebrook", "Thistlewood", "Underhill", "Valemont", "Whitlock", "Yarrow",
        "Ashgrove", "Bramblett", "Coppersmith", "Duskwood", "Eastlake", "Foxworth", "Goldhammer", "Hollins",
        "Inkwell", "Juniper", "Kingsley", "Larkspur", "Marrow", "Northam", "Orchard", "Pemberton", "Ravenhill",
        "Saltmarsh", "Tumbleweed", "Upton", "Vickery", "Wildgoose", "Zephyr", "Barnstorm", "Clearwater",
        "Driftwood", "Fernsby", "Gravelle", "Hatcher", "Lockhart", "Mayfield", "Quarry", "Redfern", "Sparrow"]

TEAMS = [
    # abbr, city, name, motto, style, jersey, pants, cap, accent, strength
    ("COP", "Copperton", "Comets", "Light up the sky", "power", "F08020", "F4F4F4", "1A2A5A", "1A2A5A", 4),
    ("BAY", "Bayport", "Gulls", "Rule the harbor", "pitching", "00969F", "D8DCE0", "123C50", "F0C83C", 2),
    ("RED", "Redwood", "Lumberjacks", "Timber!", "slugging", "1E6E3C", "E6DCB8", "6E4628", "6E4628", 1),
    ("NEO", "Neon Valley", "Volts", "Fast and bright", "speed", "FADC28", "5A288C", "5A288C", "202020", 0),
    ("GRA", "Granite Peak", "Goats", "Climb every pitch", "defense", "A0A0AA", "3C3C46", "821E32", "821E32", -1),
    ("SUN", "Sunset Coast", "Surfers", "Ride the wave", "contact", "5AB4F0", "FAFAFA", "FA6E5A", "FA6E5A", 3),
    ("IRN", "Iron Bay", "Anchors", "Hold the line", "balanced", "1E285A", "B4B4BE", "C82828", "C8A040", 2),
    ("PRA", "Prairie City", "Twisters", "Spin them around", "speed_pitch", "6E3CAA", "F8F8F8", "1E1E1E", "C8C8D2", -2),
]

ORDER = ["CF", "2B", "RF", "1B", "3B", "LF", "C", "SS", "DH"]


def clamp(v):
    return max(20, min(99, int(round(v))))


def main():
    rng = random.Random(9)
    used = set()

    def name():
        while True:
            n = "%s %s" % (rng.choice(FIRST), rng.choice(LAST))
            if n not in used:
                used.add(n)
                return n

    out = ["# RETRO DIAMOND 9 - teams and rosters (fictional).",
           "# Edit freely, then run: python3 tools/asset_converter.py",
           "#",
           "# batter  POS \"Name\" B=R|L|S T=R|L con pow spd eye fld arm skin (1..99, skin 0..3)",
           "# pitcher SP|RP \"Name\" T=R|L vel ctl mov sta fld arm skin",
           ""]
    for abbr, city, nm, motto, style, jer, pan, cap, acc, strength in TEAMS:
        out.append("team %s" % abbr)
        out.append("name %s" % nm)
        out.append("city %s" % city)
        out.append("motto %s" % motto)
        out.append("style %s" % style)
        out.append("colors jersey=#%s pants=#%s cap=#%s accent=#%s" % (jer, pan, cap, acc))
        positions = ["CF", "2B", "RF", "1B", "3B", "LF", "C", "SS", "RF"]
        positions = ["CF", "2B", "SS", "1B", "3B", "LF", "RF", "C"]
        lineup = list(positions)
        rng.shuffle(lineup)
        # leadoff speed, middle power: reorder by role
        lineup = ["CF", "SS", "2B", "1B", "3B", "LF", "RF", "C"]
        for slot in range(9):
            pos = lineup[slot] if slot < 8 else "P"
            b = 50 + strength
            con = b + rng.gauss(4, 9)
            pw = b + rng.gauss(0, 11)
            spd = b + rng.gauss(0, 12)
            eye = b + rng.gauss(0, 9)
            fld = b + rng.gauss(4, 9)
            arm = b + rng.gauss(2, 10)
            if slot in (0, 1):
                spd += 14; con += 6; pw -= 10
            if slot in (2, 3, 4):
                pw += 14; con += 3; spd -= 6
            if slot >= 7:
                con -= 8; pw -= 6
            if pos in ("SS", "2B", "CF"):
                fld += 8; spd += 4
            if pos in ("C", "RF", "3B"):
                arm += 10
            if pos == "C":
                spd -= 15
            if pos == "P":
                # pitcher batting in the 9th spot
                con -= 18; pw -= 18; spd -= 8
            if style in ("power", "slugging"):
                pw += 9; con -= 3
            if style == "contact":
                con += 9; eye += 6; pw -= 4
            if style in ("speed", "speed_pitch"):
                spd += 10; con += 2; pw -= 5
            if style == "defense":
                fld += 10; arm += 6; pw -= 3
            if style == "balanced":
                con += 2; pw += 2; fld += 2
            bats = rng.choices(["R", "L", "S"], [62, 32, 6])[0]
            thr = "R" if pos in ("SS", "2B", "3B", "C") else rng.choices(["R", "L"], [78, 22])[0]
            if pos == "P":
                out.append('batter P "%s" B=%s T=%s con=%d pow=%d spd=%d eye=%d fld=%d arm=%d skin=%d   # pitcher bats' % (
                    "(pitcher)", "R", "R", clamp(con), clamp(pw), clamp(spd), clamp(eye), clamp(fld), clamp(arm), 0))
            else:
                out.append('batter %s "%s" B=%s T=%s con=%d pow=%d spd=%d eye=%d fld=%d arm=%d skin=%d' % (
                    pos, name(), bats, thr, clamp(con), clamp(pw), clamp(spd), clamp(eye), clamp(fld), clamp(arm),
                    rng.randrange(4)))
        for k, role in enumerate(["SP", "RP", "RP"]):
            b = 52 + strength
            vel = b + rng.gauss(4, 8)
            ctl = b + rng.gauss(2, 9)
            mov = b + rng.gauss(2, 9)
            sta = (78 if role == "SP" else 40) + rng.gauss(0, 8)
            if role == "RP":
                vel += 6
            if style in ("pitching", "speed_pitch"):
                vel += 7; ctl += 7; mov += 6
            if style == "power":
                vel += 2
            thr = rng.choices(["R", "L"], [70, 30])[0]
            out.append('pitcher %s "%s" T=%s vel=%d ctl=%d mov=%d sta=%d fld=%d arm=%d skin=%d' % (
                role, name(), thr, clamp(vel), clamp(ctl), clamp(mov), clamp(sta), clamp(55 + strength),
                clamp(70 + strength), rng.randrange(4)))
        out.append("")
    path = os.path.join(ROOT, "assets", "teams", "teams.txt")
    with open(path, "w") as f:
        f.write("\n".join(out))
    print("wrote", path)


if __name__ == "__main__":
    main()
