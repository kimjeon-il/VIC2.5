#!/usr/bin/env python3
"""Exercise the native historical-start path with independent fictional geography."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


FIXTURE = """VIC25-HISTORY-1 FICTIONAL_TEST 1836 1
land 7 WEST AAA
land 12 WEST AAA
land 19 EAST BBB
ocean 30 - -
lake 31 - -
ocean 32 - -
ocean 33 - -
contact 7 12 1
contact 12 30 1
contact 19 30 1
contact 7 31 1
contact 30 32 1
contact 32 31 1
"""


def run(*args, script=""):
    return subprocess.run([sys.argv[1], *map(str, args)], input=script,
                          encoding="utf-8", capture_output=True, timeout=30)


def success(result):
    assert result.returncode == 0 and not result.stderr, result


def rejected(result, message):
    assert result.returncode != 0 and message in result.stderr, result


def base_minting_reaches_the_real_treasury_and_replays(work):
    start = work / "minting.txt"
    save = work / "minting.sav"
    start.write_text("""VIC25-HISTORY-2 FICTIONAL_MINT 1836 1
land 7 WEST AAA
land 19 EAST BBB
food-start 7 1 240 F SAMPLE-CULTURE SAMPLE-FAITH 20 20 2 4
executive-start AAA AAA-HEAD AAA-PM 50 0
executive-start BBB BBB-HEAD BBB-PM 80 0
base-minting AAA 500
""", encoding="ascii")

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        out = list(map(json.loads, result.stdout.splitlines()))[:-1]
        assert all(row["ok"] for row in out), out
        return [row["status"] for row in out]

    _, opening, after, _, peer, selected, uninterrupted = panel(
        f"history-open {start}", "choose-country AAA", "step 7", f"save {save}",
        "choose-country BBB", "choose-country AAA", "step 7")
    assert opening["treasury"] == 50 and "minting_revenue" not in opening
    assert "recent_operating_flow" not in opening
    assert after["recent_operating_flow"] == {"days": 7, "revenue": 500, "expenditure": 0}
    assert uninterrupted["recent_operating_flow"] == after["recent_operating_flow"]
    assert peer["recent_operating_flow"] == {"days": 7, "revenue": 0, "expenditure": 0}
    assert after["treasury"] == 550 and after["revenue"] == after["minting_revenue"] == 500
    assert peer["treasury"] == 80 and peer["revenue"] == 0 and "minting_revenue" not in peer
    assert selected == after
    assert uninterrupted["treasury"] == 1050 and uninterrupted["minting_revenue"] == 1000
    restored, replay = panel(f"history-load {save}", "step 7")
    assert restored == after and replay == uninterrupted
    original = start.read_text(encoding="ascii")
    for new, message in (
        ("base-minting ZZZ 500", "base-minting requires a modeled government"),
        ("base-minting AAA -1", "invalid base-minting weekly amount"),
        ("base-minting AAA 500\nbase-minting AAA 501", "duplicate base-minting country"),
        ("base-minting AAA 500 extra", "malformed base-minting record"),
    ):
        start.write_text(original.replace("base-minting AAA 500", new), encoding="ascii")
        rejected(run("--history", start), message)


def staffed_government_offices_use_one_treasury(work):
    dataset = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-government-offices.txt"
    source = work / "government offices.txt"
    source.write_bytes(dataset.read_bytes())
    before = work / "office-opening.sav"
    after = work / "office-advanced.sav"
    replay = work / "office-replay.sav"

    def panel(*commands):
        game = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(game)
        rows = list(map(json.loads, game.stdout.splitlines()))[:-1]
        assert all(item["ok"] for item in rows), rows
        return [item["status"] for item in rows]

    _, opening, _, dated, _, neighbor = panel(
        f"history-open {source}", "choose-country AAA", f"save {before}",
        "step 4", f"save {after}", "choose-country BBB")
    assert opening["treasury"] == 500 and opening["government_office_output"] == 20
    assert dated["treasury"] == 488 and dated["government_office_output"] == 20
    assert dated["expenditure"] == 12 and dated["revenue"] == 0
    assert dated["history"]["economy"]["household_cash"] == 12
    assert neighbor["treasury"] == 80 and "government_office_output" not in neighbor
    source.unlink()
    restored, repeated, _ = panel(f"history-load {before}", "step 4", f"save {replay}")
    assert restored == opening and repeated == dated
    assert replay.read_bytes() == after.read_bytes()
    original = dataset.read_text(encoding="ascii")
    for new, message in (
        ("government-office 7 3 31", "invalid government-office employment"),
        ("government-office 7 2 31 extra", "malformed government-office record"),
        ("government-office 7 2 31\ngovernment-office 7 1 31", "duplicate government-office province"),
        ("government-office 19 2 31", "government-office requires local food-start"),
    ):
        source.write_text(original.replace("government-office 7 2 31", new), encoding="ascii")
        rejected(run("--history", source), message)


def government_wage_levels_change_payroll_and_survive_save(work):
    fixture = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-government-offices.txt"
    after_change = work / "government-wages-selected.sav"
    direct = work / "government-wages-direct.sav"
    replay = work / "government-wages-replay.sav"

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        return list(map(json.loads, result.stdout.splitlines()))[:-1]

    prefix = (f"history-open {fixture}", "choose-country AAA")
    control = panel(*prefix, "step 31")[-1]["status"]
    _, opening, invalid, changed, duplicate, saved, paid, _, peer, forbidden = panel(
        *prefix, "government-wages nonsense", "government-wages very_high",
        "government-wages very_high", f"save {after_change}", "step 30",
        f"save {direct}", "choose-country BBB", "government-wages low")
    assert opening["status"]["government_wage_level"] == "medium"
    assert opening["status"]["government_wage_available_authority"] == 100
    assert not invalid["ok"] and invalid["status"] == opening["status"]
    assert changed["ok"] and changed["status"]["government_wage_level"] == "very_high"
    assert changed["status"]["government_wage_modifier_ppm"] == 300_000
    assert changed["status"]["government_wage_available_authority"] == 110
    assert not duplicate["ok"] and duplicate["status"] == changed["status"]
    assert saved["ok"] and paid["status"]["date"] == control["date"] == "2000-02-01"
    actual = paid["status"]
    assert (control["treasury"], actual["treasury"]) == (407, 380)
    assert actual["expenditure"] == actual["history"]["economy"]["household_cash"] == 120
    assert actual["government_office_output"] == control["government_office_output"] == 20
    assert peer["status"]["treasury"] == 80 and "government_wage_level" not in peer["status"]
    assert not forbidden["ok"] and forbidden["status"] == peer["status"]
    loaded, advanced, _ = panel(f"history-load {after_change}", "step 30", f"save {replay}")
    assert loaded == changed and advanced == paid
    assert replay.read_bytes() == direct.read_bytes()
    reduced = panel(f"history-load {after_change}", "government-wages very_low")[-1]["status"]
    assert reduced["government_wage_modifier_ppm"] == -300_000
    assert reduced["government_wage_available_authority"] == 100
    high = panel(f"history-load {after_change}", "government-wages high")[-1]["status"]
    assert high["government_wage_available_authority"] == 105
    reset = panel(f"history-load {after_change}", "government-wages medium")[-1]["status"]
    assert reset["government_wage_level"] == "medium" and reset["government_wage_modifier_ppm"] == 0
    assert reset["government_wage_available_authority"] == 100


def recent_public_finances_follow_the_last_seven_completed_days(work):
    fixture = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-government-offices.txt"
    save = work / "recent-fiscal.sav"

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        rows = list(map(json.loads, result.stdout.splitlines()))[:-1]
        assert all(x["ok"] for x in rows), rows
        return [x["status"] for x in rows]

    _, _, small, first, _, after_raise, second = panel(
        f"history-open {fixture}", "choose-country AAA", "step 6", "step 1",
        f"save {save}", "government-wages very_high", "step 6")
    assert "recent_operating_flow" not in small
    assert first["recent_operating_flow"] == {"days": 7, "revenue": 0, "expenditure": 21}
    assert after_raise["recent_operating_flow"]["expenditure"] == after_raise["expenditure"] - 3
    assert second["recent_operating_flow"]["expenditure"] == (
        second["expenditure"] - first["expenditure"])
    assert second["recent_operating_flow"]["expenditure"] > 21
    restored, changed, replayed = panel(f"history-load {save}", "government-wages very_high", "step 6")
    assert (restored, changed, replayed) == (first, after_raise, second)


def effective_bureaucracy_law_changes_actual_public_wages(work):
    dataset = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-government-offices.txt"
    base = dataset.read_text(encoding="ascii").replace(" 31\n", " 100\n")
    source = work / "government-office-wage-law.txt"
    rows = []
    for law in ("appointed_bureaucrats", "communal_administration"):
        source.write_text(base + f"bureaucracy-law AAA {law}\n", encoding="ascii")
        result = run("--panel-stdio", script=(
            f"history-open {source}\nchoose-country AAA\nstep 31\nchoose-country BBB\nquit\n"))
        success(result)
        replies = list(map(json.loads, result.stdout.splitlines()))
        assert all(item["ok"] for item in replies), replies
        dated, neighbor = (item["status"] for item in replies[2:4])
        assert dated["date"] == "2000-02-01" and dated["government_office_output"] == 20
        assert neighbor["treasury"] == 80
        rows.append((dated["treasury"], dated["expenditure"],
                     dated["history"]["economy"]["household_cash"]))
    assert rows == [(200, 300, 300), (245, 255, 255)], rows


def history_panel(start, work, tutorial, legacy):
    start.write_text(FIXTURE.replace("1836 1", "1835 12")
                     .replace("land 19 EAST BBB", "land 19 EAST BBB\nland 23 INLAND CCC"),
                     encoding="ascii")
    save = work / "역사 저장.sav"
    bad = work / "bad.sav"
    bad.write_bytes(b"not a checkpoint")
    result = run("--panel-stdio", script="\n".join((
        "status", f"history-open {start}", "choose-country CCC", "choose-country AAA",
        "choose-country ZZZ", "tariff 10", "step 31", f"save {save}", f"save {save}",
        "new A", f"history-load {bad}", f"history-load {tutorial}", f"history-load {save}",
        f"history-load {legacy}", "quit", "",
    )))
    success(result)
    (initial, opened, inland, selected, unknown, policy, advanced, saved, exists,
     trial, broken, other, resumed, old, quit_reply) = map(json.loads, result.stdout.splitlines())
    assert initial == {"ok": True, "status": None}
    assert opened["ok"], opened
    assert opened["status"]["history"]["countries"] == ["AAA", "BBB", "CCC"]
    assert opened["status"]["country"] is None
    assert inland["status"]["history"]["territory"] == {"land": 1, "administrations": 1, "coastal": 0}
    assert selected["status"]["history"]["territory"] == {"land": 2, "administrations": 1, "coastal": 1}
    for reply in (unknown, policy):
        assert not reply["ok"] and reply["status"] == selected["status"], reply
    assert advanced["ok"] and advanced["status"]["date"] == "1836-01-01"
    assert saved["ok"] and not exists["ok"] and "overwrite" in exists["error"]
    assert trial["ok"] and "history" not in trial["status"]
    for reply in (broken, other):
        assert not reply["ok"] and reply["status"] == trial["status"], reply
    assert resumed == advanced and resumed["status"]["country"] == "AAA"
    assert old["ok"] and old["status"]["country"] is None and quit_reply == old
    # A fresh process restores the same state without reading the start file.
    start.unlink()
    fresh = run("--panel-stdio", script=f"history-load {save}\nquit\n")
    success(fresh)
    assert json.loads(fresh.stdout.splitlines()[0]) == resumed
    # CLI shares the new checkpoint reader; a re-save must retain the selection.
    cli_input = work / "CLI input.sav"
    cli_input.write_bytes(save.read_bytes())
    replay = work / "CLI replay.sav"
    success(run("--resume-history", cli_input, script=f"save {replay}\nquit\n"))
    assert replay.read_bytes() == save.read_bytes()
    damaged = bytearray(save.read_bytes())
    position = damaged.index(b"AAA")
    damaged[position:position + 3] = b"BBB"
    bad.write_bytes(damaged)
    corrupted = run("--panel-stdio", script=f"history-load {bad}\nquit\n")
    success(corrupted)
    assert not json.loads(corrupted.stdout.splitlines()[0])["ok"]


def weekly_job_market_survives_a_fresh_process(work):
    dataset = (Path(__file__).resolve().parents[1] / "data/scenarios/fictional-job-migration.txt")
    original = dataset.read_text(encoding="ascii")
    source = work / "job migration source.txt"
    source.write_text(original, encoding="ascii")
    before, after, replay = (work / name for name in
                             ("before migration.sav", "after migration.sav", "replayed migration.sav"))
    game = run("--panel-stdio", script=(
        f"history-open {source}\nchoose-country BBB\nstep 3\nstep 6\nsave {before}\n"
        f"step 1\nstep 1\nsave {after}\nchoose-country AAA\nquit\n"))
    success(game)
    opened, selected, incomplete, monday, saved, received, employed, final, origin, _ = (
        json.loads(line) for line in game.stdout.splitlines()
    )
    assert all(x["ok"] for x in (opened, selected, incomplete, monday, saved, received, employed, final, origin))
    def economy(reply):
        return reply["status"]["history"]["economy"]
    # The first Monday lacks seven complete daily observations. The next
    # Monday can use actual consumption and the vacancy is filled the next day.
    assert incomplete["status"]["date"] == "2000-01-04"
    assert economy(incomplete)["people"] == 6 and economy(incomplete)["mill_output_this_month"] == 9
    assert saved == monday and monday["status"]["date"] == "2000-01-10"
    assert economy(monday)["people"] == 6 and economy(monday)["mill_output_this_month"] == 27
    assert received["status"]["date"] == "2000-01-11"
    assert economy(received)["people"] == 7 and economy(received)["mill_output_this_month"] == 30
    assert employed["status"]["date"] == "2000-01-12"
    assert economy(employed)["people"] == 7 and economy(employed)["mill_output_this_month"] == 36
    assert economy(employed)["grain_stock"] == 88 and economy(origin)["people"] == 19_999
    assert before.read_bytes().startswith(b"VIC25-HISTORY-PLAY-4\nBBB\n")
    source.unlink()
    restored = run("--panel-stdio", script=f"history-load {before}\nstep 1\nstep 1\nquit\n")
    success(restored)
    assert list(map(json.loads, restored.stdout.splitlines()))[:3] == [monday, received, employed]
    cli = run("--resume-history", before, script=f"step 2\nsave {replay}\nquit\n")
    success(cli)
    assert after.read_bytes() == replay.read_bytes()
    for separate in (original.replace("19 SHARED", "19 SEPARATE"),
                     original.replace("SHARED workers", "SHARED residents")):
        source.write_text(separate, encoding="ascii")
        closed = run("--panel-stdio", script=(
            f"history-open {source}\nchoose-country BBB\nstep 11\nchoose-country AAA\nquit\n"))
        success(closed)
        replies = list(map(json.loads, closed.stdout.splitlines()))
        assert economy(replies[2])["people"] == 6
        assert economy(replies[2])["mill_output_this_month"] == 33
        assert economy(replies[3])["people"] == 20_000
    for broken, message in (
        (original.replace("HISTORY-3", "HISTORY-2"), "job-market requires"),
        (original + "job-market 7 SHARED workers\n", "duplicate job-market"),
        (original.replace("job-market 7", "job-market 9"), "existing land food-start"),
        (original.replace("SHARED residents", "SHARED peasant"), "invalid job-market record"),
    ):
        source.write_text(broken, encoding="ascii")
        rejected(run("--history", source), message)


def unemployed_origin_adds_to_weekly_migration_after_the_clamp(work):
    for population, destinations, moved in ((19_999, 120, 0),
                                           (20_000, 99, 99),
                                           (20_000, 120, 120)):
        scenario = work / f"migration-{population}-{destinations}.txt"
        checkpoint = work / f"migration-{population}-{destinations}.sav"
        rows = [
            "VIC25-HISTORY-3 MIGRATION_ORIGIN_CAP 2000 1",
            "land 7 WEST AAA",
            f"food-start 7 {population} 240 F SAMPLE-CULTURE SAMPLE-FAITH 0 6 0 0",
            "job-market 7 SHARED workers",
            "executive-start AAA AAA-HEAD AAA-PM 0 0",
            "executive-start BBB BBB-HEAD BBB-PM 0 0",
        ]
        # One funded vacancy per province, one deters over-booking while
        # many provinces make the origin cap observable instead of the job cap.
        for i in range(100, 100 + destinations):
            rows.extend((f"land {i} EAST{i} BBB",
                         f"food-start {i} 6 240 F SAMPLE-CULTURE SAMPLE-FAITH 300 6 0 100",
                         f"food-mill {i} 1 31 62 100 1",
                         f"job-market {i} SHARED residents"))
        scenario.write_text("\n".join(rows) + "\n", encoding="ascii")
        played = run("--panel-stdio", script=(
            f"history-open {scenario}\nchoose-country BBB\nstep 3\nstep 6\nsave {checkpoint}\n"
            "step 1\nstep 1\nchoose-country AAA\nquit\n"))
        success(played)
        replies = list(map(json.loads, played.stdout.splitlines()))
        assert all(x["ok"] for x in replies), replies
        def economy(row):
            return row["status"]["history"]["economy"]
        assert replies[2]["status"]["date"] == "2000-01-04"
        assert economy(replies[2])["people"] == 6 * destinations
        assert replies[3]["status"]["date"] == "2000-01-10"
        assert economy(replies[3])["people"] == 6 * destinations
        assert economy(replies[5])["people"] == 6 * destinations + moved
        assert economy(replies[6])["mill_output_this_month"] == 33 * destinations + 3 * moved
        assert economy(replies[7])["people"] == population - moved
        replayed = run("--panel-stdio", script=(
            f"history-load {checkpoint}\nstep 1\nstep 1\nchoose-country AAA\nquit\n"))
        success(replayed)
        assert list(map(json.loads, replayed.stdout.splitlines()))[:4] == replies[4:8]


def two_foods_share_one_need(work):
    start = work / "two foods.txt"
    scenario = (FIXTURE.replace("HISTORY-1", "HISTORY-2")
                + "food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 30 9 4 0\n"
                + "food-alternate 7 5 1\n")
    start.write_text(scenario, encoding="ascii")
    save = work / "two foods.sav"
    result = run("--panel-stdio", script=(
        f"history-open {start}\nchoose-country AAA\nstep 1\nsave {save}\nstep 1\nquit\n"))
    success(result)
    opened, before, after, saved, next_day, _ = map(json.loads, result.stdout.splitlines())
    assert opened["ok"], opened
    def state(reply, wallet, reserve, seller, gap=0):
        assert reply["ok"], reply
        eco = reply["status"]["history"]["economy"]
        assert (eco["household_cash"], eco["food_stock"], eco["seller_cash"]) == (
            wallet, reserve, seller), eco
        assert eco["local_food_prices"] == {"minimum": 5, "maximum": 9, "purchase_gap": gap}
    state(before, 30, 5, 0)
    state(after, 16, 3, 14)
    state(next_day, 7, 2, 23, gap=1)
    bundled = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-two-food-market.txt"
    shipped = run("--panel-stdio", script=(
        f"history-open {bundled}\nchoose-country FOOD-LAND\nstep 1\nquit\n"))
    success(shipped)
    state(json.loads(shipped.stdout.splitlines()[2]), 16, 3, 14)
    assert saved == after
    start.unlink()
    restored = run("--panel-stdio", script=f"history-load {save}\nstep 1\nquit\n")
    success(restored)
    assert list(map(json.loads, restored.stdout.splitlines()))[:2] == [after, next_day]

    for extra, message in (
        ("food-alternate 12 5 1", "requires a matching food-start"),
        ("food-alternate 7 0 1", "invalid food-alternate price"),
        ("food-alternate 7 5 2", "duplicate food-alternate"),
    ):
        start.write_text(scenario + extra + "\n", encoding="ascii")
        rejected(run("--history", start), message)


def owner_dividend_restores_household_purchase(work):
    start = work / "household ownership.txt"
    control = work / "without ownership.txt"
    data = ("VIC25-HISTORY-2 FICTIONAL_HOUSEHOLD_MARKET 1840 1\n"
            "land 7 RIVER FOOD-LAND\n"
            "food-start 7 1 240 F SAMPLE-CULTURE SAMPLE-FAITH 5 5 2 4\n")
    control.write_text(data, encoding="ascii")
    start.write_text(data + "food-owner 7 4\n", encoding="ascii")
    checkpoint = work / "owner before payout.sav"
    unselected = work / "owner before selection.sav"
    direct = work / "owner after payout.sav"
    reproduced = work / "owner replay.sav"
    success(run("--history", start, script=f"save {unselected}\nquit\n"))
    result = run("--panel-stdio", script=(
        f"history-open {start}\nchoose-country FOOD-LAND\n"
        f"step 31\nsave {checkpoint}\nstep 1\nsave {direct}\nquit\n"))
    success(result)
    opened, _, before, _, after, _, _ = map(json.loads, result.stdout.splitlines())
    assert opened["ok"], opened
    def state(reply, date, stock):
        assert reply["ok"], reply
        assert reply["status"]["date"] == date
        eco = reply["status"]["history"]["economy"]
        assert (eco["food_stock"], eco["household_cash"], eco["seller_cash"]) == (stock, 0, 9), eco
    state(before, "1840-02-01", 1)
    state(after, "1840-02-02", 0)
    start.unlink()
    result = run("--panel-stdio", script=(
        f"history-load {checkpoint}\nstep 1\nsave {reproduced}\n"
        f"history-load {unselected}\nchoose-country FOOD-LAND\nstep 31\nstep 1\n"
        f"history-open {control}\nchoose-country FOOD-LAND\nstep 32\nquit\n"))
    success(result)
    replies = list(map(json.loads, result.stdout.splitlines()))
    assert replies[:2] == [before, after]
    assert replies[3] == opened and replies[6] == after
    state(replies[9], "1840-02-02", 1)
    assert direct.read_bytes() == reproduced.read_bytes()

    samples = Path(__file__).resolve().parents[1] / "data/scenarios"
    bundled = samples / "fictional-household-owned-food-market.txt"
    shipped = run("--panel-stdio", script=(
        f"history-open {bundled}\nchoose-country FOOD-LAND\nstep 32\nquit\n"))
    success(shipped)
    assert json.loads(shipped.stdout.splitlines()[2]) == after

    # The generic settings checkpoint also keeps a public freight project
    # when its scenario happens to include registered household ownership.
    source = samples / "fictional-grain-freight-works.txt"
    start.write_text(source.read_text(encoding="ascii") + "food-owner 11 10\n",
                     encoding="ascii")
    combined = work / "combined freight and ownership.sav"
    projected = run("--panel-stdio", script=(
        f"history-open {start}\nchoose-country FIELD-LAND\npublic-works 20\n"
        f"step 1\nsave {combined}\nquit\n"))
    success(projected)
    states = list(map(json.loads, projected.stdout.splitlines()))
    assert all(r["ok"] for r in states), states
    start.unlink()
    loaded = run("--panel-stdio", script=f"history-load {combined}\nquit\n")
    success(loaded)
    assert json.loads(loaded.stdout.splitlines()[0]) == states[-2]

    for extra, message in (
        ("food-owner 8 4", "requires a matching food-start"),
        ("food-owner 7 -1", "invalid food-owner reserve"),
        ("food-owner 7 4\nfood-owner 7 4", "duplicate food-owner"),
    ):
        start.write_text(data + extra + "\n", encoding="ascii")
        rejected(run("--history", start), message)



def private_dividend_tax_uses_the_owner_and_tax_level(work):
    start = work / "private dividend tax.txt"
    fixture = ("VIC25-HISTORY-2 FICTIONAL_OWNER_TAX 1840 1\n"
               "land 7 RIVER FOOD-LAND\n"
               "land 8 COAST OTHER-LAND\n"
               "food-start 7 1 240 F SAMPLE-CULTURE SAMPLE-FAITH 20 20 2 4\n"
               "food-owner 7 4\n"
               "executive-start FOOD-LAND HEAD PRIME 50 law:proportional_taxation medium\n"
               "executive-start OTHER-LAND OTHER-HEAD OTHER-PRIME 80 law:graduated_taxation very_high\n")
    cases = (
        ("incorporated", 2, None, "proportional_taxation"),
        ("incorporated", 3, "high", "proportional_taxation"),
        ("incorporated", 4, None, "graduated_taxation"),
        ("incorporated", 0, None, "per_capita_based_taxation"),
        ("unincorporated", 0, "high", "proportional_taxation"),
        (None, 0, None, "proportional_taxation"),
    )
    for trial, (incorporation, tax, level, law) in enumerate(cases):
        checkpoint = work / f"dividend tax before payment {trial}.sav"
        direct = work / f"dividend tax direct {trial}.sav"
        replay = work / f"dividend tax replay {trial}.sav"
        record = f"state-status 7 {incorporation}\n" if incorporation else ""
        start.write_text(fixture.replace("proportional_taxation", law) + record, encoding="ascii")
        policy = f"tax-level {level}\n" if level else ""
        days = 30 if level else 31
        result = run("--panel-stdio", script=(
            f"history-open {start}\nchoose-country FOOD-LAND\n{policy}"
            f"step {days}\nsave {checkpoint}\nstep 1\nsave {direct}\n"
            "choose-country OTHER-LAND\nquit\n"))
        success(result)
        replies = list(map(json.loads, result.stdout.splitlines()))
        assert all(r["ok"] for r in replies), replies
        before, after, other = (replies[i]["status"] for i in (-6, -4, -2))
        assert (before["date"], before["treasury"], before["revenue"]) == ("1840-02-01", 50, 0), before
        assert (after["date"], after["treasury"], after["revenue"]) == ("1840-02-02", 50 + tax, tax), after
        assert "dividend_tax_revenue" not in before and "dividend_tax_revenue" not in other
        assert after.get("dividend_tax_revenue") == (tax or None), after
        eco = after["history"]["economy"]
        # At tax zero the owner's full payout finances one extra purchase.
        assert (eco["food_stock"], eco["household_cash"], eco["seller_cash"]) == (
            1 if tax else 0, 20 - tax if tax else 0, 4 if tax else 24), eco
        assert (other["treasury"], other["revenue"]) == (80, 0), other
        start.unlink()
        result = run("--panel-stdio", script=f"history-load {checkpoint}\nstep 1\nsave {replay}\nquit\n")
        success(result)
        assert json.loads(result.stdout.splitlines()[1])["status"] == after
        assert direct.read_bytes() == replay.read_bytes()

    for record, error in (("state-status 9 incorporated\n", "requires an existing land province"),
                          ("state-status 7 colony\n", "invalid state-status record"),
                          ("state-status 7 incorporated\nstate-status 7 unincorporated\n",
                           "duplicate state-status province")):
        start.write_text(fixture + record, encoding="ascii")
        rejected(run("--history", start), error)



def ordinary_wages_respect_explicit_unincorporated_residence(work):
    start = work / "paired ordinary payroll.txt"
    fixture = ("VIC25-HISTORY-2 INCORPORATION_PAYROLL 1840 1\n"
               "land 7 HOME AAA\n"
               "land 8 FRONTIER AAA\n"
               "food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 0 5 0 10000\n"
               "food-mill 7 1 3100 31 100 1\n"
               "food-start 8 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 0 5 0 10000\n"
               "food-mill 8 1 3100 31 100 1\n"
               "executive-start AAA HEAD PRIME 50 law:proportional_taxation medium\n"
               "state-status 7 incorporated\n")
    for trial, (status, tax) in enumerate((("incorporated", 40), (None, 40),
                                          ("unincorporated", 20))):
        record = f"state-status 8 {status}\n" if status else ""
        start.write_text(fixture + record, encoding="ascii")
        checkpoint = work / f"incorporation before wages {trial}.sav"
        direct = work / f"incorporation after wages {trial}.sav"
        replay = work / f"incorporation replay {trial}.sav"
        result = run("--panel-stdio", script=(
            f"history-open {start}\nchoose-country AAA\nsave {checkpoint}\n"
            f"step 1\nsave {direct}\nquit\n"))
        success(result)
        replies = list(map(json.loads, result.stdout.splitlines()))
        assert all(r["ok"] for r in replies), replies
        paid = replies[3]["status"]
        assert paid["date"] == "1840-01-02", paid
        assert (paid["treasury"], paid["revenue"]) == (50 + tax, tax), (status, paid)
        economy = paid["history"]["economy"]
        assert (economy["seller_cash"], economy["household_cash"]) == (
            19_800, 200 - tax), (status, paid)
        start.unlink()
        loaded = run("--panel-stdio", script=(
            f"history-load {checkpoint}\nstep 1\nsave {replay}\nquit\n"))
        success(loaded)
        assert json.loads(loaded.stdout.splitlines()[1])["status"] == paid
        assert direct.read_bytes() == replay.read_bytes()


def local_food_market(work):
    start = work / "local market.txt"
    legacy_header, *rows = FIXTURE.splitlines()
    header = legacy_header.replace("HISTORY-1", "HISTORY-2")
    food = "food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 50 5 9 3"
    # Economy records may precede geography. Only the named land province has data.
    start.write_text("\n".join([header, food, *rows]) + "\n", encoding="ascii")
    saved, direct, replay = [work / (name + ".sav") for name in ("market-saved", "market-direct", "market-replay")]
    first = run("--panel-stdio", script="\n".join((
        f"history-open {start}", "choose-country BBB", "choose-country AAA",
        "step 1", f"save {saved}", "step 1", f"save {direct}", "step 3", "step 1", "quit", "",
    )))
    success(first)
    opened, peer, before, after, saved_reply, day_two, persisted, exhausted, no_refill, _ = map(
        json.loads, first.stdout.splitlines())
    assert opened["ok"], opened
    assert peer["ok"] and peer["status"]["history"]["economy"] is None
    def state(reply, cash, stock, seller):
        assert reply["ok"], reply
        economy = reply["status"]["history"]["economy"]
        assert economy == {"covered_provinces": 1, "people": 2, "household_cash": cash,
                           "food_stock": stock, "seller_cash": seller}, reply
        assert cash + seller == 53
        assert "treasury" not in reply["status"]
    state(before, 50, 9, 3)
    state(after, 40, 7, 13)
    state(day_two, 30, 5, 23)
    state(exhausted, 5, 0, 48)
    state(no_refill, 5, 0, 48)
    assert after == saved_reply and day_two == persisted
    start.unlink()
    restored = run("--panel-stdio", script=f"history-load {saved}\nstep 1\nsave {replay}\nquit\n")
    success(restored)
    assert list(map(json.loads, restored.stdout.splitlines()))[:2] == [after, day_two]
    assert direct.read_bytes() == replay.read_bytes()
    reversed_save = work / "market-reversed.sav"
    start.write_text("\n".join([header, *reversed(rows), food]) + "\n", encoding="ascii")
    reordered = run("--panel-stdio", script=f"history-open {start}\nchoose-country AAA\nstep 2\nsave {reversed_save}\nquit\n")
    success(reordered)
    assert reversed_save.read_bytes() == direct.read_bytes()
    for bad_header, bad_rows, message in (
        (header, rows + [food, food], "duplicate food-start"),
        (header, rows + [food.replace("food-start 7 ", "food-start 31 ")], "land province"),
        (header, rows + [food.replace("food-start 7 ", "food-start 79 ")], "land province"),
        (header, rows + [food.replace(" 240 ", " 1441 ")], "age"),
        (header, rows + [food.replace(" 50 ", " -1 ")], "cash"),
        (header, rows + [food.replace(" 5 ", " 0 ")], "price"),
        (header, rows + [food.replace(" 5 ", " 1000000001 ")], "price"),
        (header, rows + [food.replace(" F ", " X ")], "sex"),
        (legacy_header, rows + [food], "requires VIC25-HISTORY-2"),
    ):
        start.write_text("\n".join([bad_header, *bad_rows]) + "\n", encoding="ascii")
        rejected(run("--history", start), message)


def local_food_mill(work):
    start = work / "mill.txt"
    header, *rows = FIXTURE.splitlines()
    header = header.replace("HISTORY-1", "HISTORY-2")
    food = "food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 0 5 0 100"
    mill = "food-mill 7 1 372 31 2 1"
    start.write_text("\n".join([header, mill, *rows, food]) + "\n", encoding="ascii")
    save, direct, replay = [work / (name + ".sav") for name in ("mill-saved", "mill-direct", "mill-replay")]
    batch = run("--panel-stdio", script="\n".join((
        f"history-open {start}", "choose-country AAA", "step 1", f"save {save}",
        "step 1", f"save {direct}", "step 1", "quit", "",
    )))
    success(batch)
    opened, before, first, _, second, _, exhausted, _ = map(json.loads, batch.stdout.splitlines())
    assert opened["ok"], opened
    def stock(reply, grain, food_stock, household, seller):
        assert reply["ok"], reply
        status = reply["status"]
        eco = status["history"]["economy"]
        assert (eco["grain_stock"], eco["food_stock"], eco["household_cash"], eco["seller_cash"]) == (
            grain, food_stock, household, seller), reply
        assert eco["mills"] == 1 and eco["people"] == 2 and eco["covered_provinces"] == 1
        assert household + seller == 100
        assert "treasury" not in status
    stock(before, 2, 0, 0, 100)
    stock(first, 1, 1, 2, 98)
    stock(second, 0, 2, 4, 96)
    # Existing contracts still pay wages even on a day without production.
    stock(exhausted, 0, 0, 6, 94)
    start.unlink()
    resumed = run("--panel-stdio", script=f"history-load {save}\nstep 1\nsave {replay}\nquit\n")
    success(resumed)
    assert list(map(json.loads, resumed.stdout.splitlines()))[:2] == [first, second]
    assert replay.read_bytes() == direct.read_bytes()
    cli = work / "mill-cli.sav"
    success(run("--resume-history", save, script=f"step 1\nsave {cli}\nquit\n"))
    assert cli.read_bytes() == direct.read_bytes()
    for invalid, message in (
        ([food, mill, mill], "duplicate food-mill"),
        ([mill], "matching food-start"),
        ([food, mill.replace("7 1", "7 3", 1)], "food-mill employment"),
        ([food.replace(" 240 ", " 60 "), mill], "food-mill employment"),
    ):
        start.write_text("\n".join([header, *rows, *invalid]) + "\n", encoding="ascii")
        rejected(run("--history", start), message)


def executive_tax(work):
    start = work / "executive.txt"
    header, *rows = FIXTURE.splitlines()
    header = header.replace("HISTORY-1", "HISTORY-2")
    economy = ["food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 0 5 0 10000",
               "food-mill 7 1 1922 31 100 1"]
    office = "executive-start AAA SAMPLE-HEAD SAMPLE-MINISTER 50 10"
    rows.append("land 39 OTHER CCC")
    other_office = "executive-start CCC OTHER-HEAD OTHER-MINISTER 25 0"

    def write(*records):
        start.write_text("\n".join([header, *rows, *records]) + "\n", encoding="ascii")
    write(*economy, office, other_office)
    pending = work / "tax-pending.sav"
    direct = work / "tax-direct.sav"
    replay = work / "tax-replay.sav"

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        return list(map(json.loads, result.stdout.splitlines()))[:-1]

    prefix = (f"history-open {start}", "choose-country BBB", "income-tax 50",
              "choose-country AAA", "step 29")
    opened, peer, unavailable, selected, january, proposed, _, boundary, changed, _ = panel(
        *prefix, "income-tax 12.5", f"save {pending}", "step 1", "step 1", f"save {direct}")
    assert opened["ok"], opened
    assert peer["ok"] and "treasury" not in peer["status"]
    assert not unavailable["ok"] and unavailable["status"] == peer["status"]
    assert selected["status"]["treasury"] == 50 and selected["status"]["income_tax_ppm"] == 100_000
    assert january["status"]["date"] == "1836-01-30"
    assert proposed["status"]["date"] == "1836-01-31"
    assert proposed["status"]["income_tax_ppm"] == 100_000
    assert proposed["status"]["pending_income_tax_ppm"] == 125_000
    assert proposed["status"]["pending_income_tax_date"] == "1836-02-01"
    assert boundary["status"]["date"] == "1836-02-01"
    assert boundary["status"]["income_tax_ppm"] == 100_000
    assert changed["status"]["date"] == "1836-02-02"
    assert changed["status"]["income_tax_ppm"] == 125_000
    assert changed["status"]["pending_income_tax_ppm"] is None
    separate = panel(*prefix, "income-tax 50", "step 2", "choose-country CCC")[-1]["status"]
    assert separate["treasury"] == 25 and separate["revenue"] == 0
    assert separate["income_tax_ppm"] == 0 and separate["pending_income_tax_ppm"] is None
    control = panel(*prefix, "step 3")[-1]["status"]
    actual = changed["status"]
    assert control["date"] == actual["date"] and control["income_tax_ppm"] == 100_000
    extra_tax = actual["treasury"] - control["treasury"]
    assert extra_tax > 0 and actual["revenue"] - control["revenue"] == extra_tax
    actual_food, control_food = actual["history"]["economy"], control["history"]["economy"]
    assert control_food["household_cash"] - actual_food["household_cash"] == extra_tax
    assert control_food["food_stock"] == actual_food["food_stock"]
    assert actual["treasury"] + actual_food["household_cash"] + actual_food["seller_cash"] == 10050
    # Invalid inputs must not advance the day or reserve a partial change.
    bad = ("12.", ".5", "12.34567", "100.0001", "-1", "+2", "5e1", "12,5")
    replies = panel(*prefix, *("income-tax " + token for token in bad))
    unchanged = replies[len(prefix) - 1]["status"]
    assert all(not row["ok"] and row["status"] == unchanged for row in replies[len(prefix):])
    start.unlink()
    loaded, same, _ = panel(f"history-load {pending}", "step 2", f"save {replay}")
    assert loaded == proposed and same == changed
    assert replay.read_bytes() == direct.read_bytes()

    for offices, message in (
        ([office, office], "duplicate executive-start"),
        ([office.replace("AAA", "ZZZ")], "executive-start requires a country with land"),
        ([office.replace("AAA", "BBB")], "food-mill requires a modeled government"),
        ([office.replace("50 10", "50 101")], "invalid executive-start income tax"),
    ):
        write(*economy, *offices)
        rejected(run("--history", start), message)



def consumption_tax_panel(work):
    start = work / "historical-consumption-tax.txt"
    save = work / "historical-consumption-tax.vic25"
    start.write_text(
        "VIC25-HISTORY-2 CONSUMPTION_TAX 1836 1\n"
        "land 7 WEST AAA\nland 9 EAST BBB\n"
        "food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 100 10 100 100 10 11\n"
        "food-mill 7 1 31 31 100 1\n"
        "executive-start AAA SAMPLE-HEAD SAMPLE-MINISTER 50 law:consumption_based_taxation medium\n",
        encoding="ascii")

    def panel(*cmds):
        result = run("--panel-stdio", script="\n".join((*cmds, "quit", "")))
        success(result)
        return [json.loads(line) for line in result.stdout.splitlines()[:-1]]

    _, before, denied, after_failure, adopted, paid, _, repealed, after, peer = panel(
        f"history-open {start}", "choose-country AAA", "consumption-tax add steel", "status",
        "consumption-tax add groceries", "step 1", f"save {save}",
        "consumption-tax remove groceries", "step 1", "choose-country BBB")
    assert before["status"]["consumption_tax"]["goods"] == [
        {"good": "groceries", "cost": 150, "active": False, "can_add": True}]
    assert before["status"]["consumption_tax"]["rate_ppm"] == 250_000
    assert not denied["ok"] and after_failure["status"] == before["status"]
    assert adopted["ok"] and adopted["status"]["consumption_tax"]["goods"][0]["active"]
    assert adopted["status"]["treasury"] == 50
    assert paid["status"]["treasury"] == 55
    assert "consumption_tax_revenue" not in adopted["status"]
    assert paid["status"]["revenue"] == paid["status"]["consumption_tax_revenue"] == 5
    assert repealed["ok"] and not repealed["status"]["consumption_tax"]["goods"][0]["active"]
    assert repealed["status"]["treasury"] == after["status"]["treasury"] == 60
    assert after["status"]["revenue"] == after["status"]["consumption_tax_revenue"] == 10
    assert "consumption_tax" not in peer["status"]
    loaded, replay = panel(f"history-load {save}", "consumption-tax remove groceries")
    assert loaded["status"] == paid["status"] and replay["status"] == repealed["status"]

    fixture = start.read_text(encoding="ascii")
    start.write_text(fixture.replace("100 10 100 100 10 11", "0 10 100 100 10 11"), encoding="ascii")
    _, insolvent, failed, unchanged = panel(
        f"history-open {start}", "choose-country AAA", "consumption-tax add groceries", "status")
    assert not failed["ok"] and "actual buy orders" in failed["error"]
    assert unchanged["status"] == insolvent["status"]

    start.write_text(fixture.replace("100 10 100 100 10 11", "100 10 100 100"), encoding="ascii")
    _, fixed, failed = panel(f"history-open {start}", "choose-country AAA", "consumption-tax add groceries")
    assert "consumption_tax" not in fixed["status"] and not failed["ok"]

    mixed = fixture.replace("consumption_based_taxation", "proportional_taxation").replace(
        "food-mill 7 1 31 31 100 1", "food-mill 7 1 310 31 100 1")
    start.write_text(mixed, encoding="ascii")
    _, _, adopted, paid = panel(
        f"history-open {start}", "choose-country AAA", "consumption-tax add groceries", "step 1")
    assert adopted["ok"] and adopted["status"]["revenue"] == 2
    assert paid["ok"] and paid["status"]["treasury"] == 59
    assert paid["status"]["revenue"] == 9 and paid["status"]["consumption_tax_revenue"] == 5


def executive_tax_levels(work):
    start = work / "historical-tax-levels.txt"
    save = work / "historical-tax-levels.sav"
    header, *rows = FIXTURE.replace("HISTORY-1", "HISTORY-2").splitlines()
    rows.extend(("land 39 OTHER CCC",
                 "food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 0 5 0 10000",
                 "food-mill 7 1 3100 31 100 1"))
    aaa = "executive-start AAA SAMPLE-HEAD SAMPLE-MINISTER 50 law:proportional_taxation medium"
    ccc = "executive-start CCC OTHER-HEAD OTHER-MINISTER 25 law:graduated_taxation very_high"

    def write(first=aaa, second=ccc):
        start.write_text("\n".join((header, *rows, first, second)) + "\n", encoding="ascii")

    def panel(*cmds):
        result = run("--panel-stdio", script="\n".join((*cmds, "quit", "")))
        success(result)
        return [json.loads(line) for line in result.stdout.splitlines()[:-1]]

    write()
    opened, selected, paid, stored, peer = panel(
        f"history-open {start}", "choose-country AAA", "step 1", f"save {save}",
        "choose-country CCC")
    assert all(row["ok"] for row in (opened, selected, paid, stored, peer)), opened
    assert selected["status"]["income_tax_ppm"] == peer["status"]["income_tax_ppm"] == 200_000
    assert selected["status"]["income_tax_level"] == "medium"
    assert peer["status"]["income_tax_level"] == "very_high"
    assert paid["status"]["treasury"] == 70
    assert paid["status"]["revenue"] == 20
    loaded, resumed_peer = panel(f"history-load {save}", "choose-country CCC")
    assert loaded["status"] == paid["status"]
    assert resumed_peer["status"] == peer["status"]
    _, _, scheduled, applied = panel(
        f"history-open {start}", "choose-country AAA", "income-tax 12.5", "step 31")
    assert scheduled["ok"] and scheduled["status"]["income_tax_level"] == "medium"
    assert scheduled["status"]["pending_income_tax_ppm"] == 125_000
    assert applied["ok"] and applied["status"]["income_tax_ppm"] == 125_000
    assert "income_tax_level" not in applied["status"]
    assert applied["status"]["taxation_law"] == "law_proportional_taxation"
    custom_save = work / "tax-level-custom.sav"
    raw = panel(f"history-open {start}", "choose-country AAA", "income-tax 20",
                "step 31", f"save {custom_save}")[-2]["status"]
    assert raw["income_tax_ppm"] == 200_000 and "income_tax_level" not in raw
    raw_loaded, restored_level = panel(f"history-load {custom_save}", "tax-level medium")
    assert raw_loaded["status"] == raw
    assert restored_level["ok"], restored_level
    assert restored_level["status"]["income_tax_level"] == "medium"
    assert restored_level["status"]["income_tax_ppm"] == raw["income_tax_ppm"]
    button_save = work / "tax-level-play.sav"
    _, base, invalid_level, already, changed, saved_level, paid_level, other = panel(
        f"history-open {start}", "choose-country AAA", "tax-level impossible",
        "tax-level medium", "tax-level high", f"save {button_save}", "step 1",
        "choose-country CCC")
    assert not invalid_level["ok"] and invalid_level["status"] == base["status"]
    assert not already["ok"] and already["status"] == base["status"]
    assert changed["ok"], changed
    assert changed["status"]["date"] == "1836-01-02"
    assert changed["status"]["income_tax_level"] == "high"
    assert changed["status"]["income_tax_ppm"] == 250_000
    assert changed["status"]["treasury"] == 70
    assert paid_level["status"]["treasury"] == 95
    assert paid_level["status"]["revenue"] == 45
    assert base["status"]["wage_tax_rates_ppm"] == {
        "very_low": 100_000, "low": 150_000, "medium": 200_000,
        "high": 250_000, "very_high": 300_000}
    assert other["status"]["wage_tax_rates_ppm"] == {
        "very_low": 100_000, "low": 125_000, "medium": 150_000,
        "high": 175_000, "very_high": 200_000}
    assert other["status"]["income_tax_level"] == "very_high"
    assert other["status"]["treasury"] == 25
    after_load, after_wage = panel(f"history-load {button_save}", "step 1")
    assert after_load["status"] == changed["status"]
    assert after_wage["status"] == paid_level["status"]
    for invalid, message in (
        (aaa.replace(" medium", ""), "taxation level"),
        (aaa.replace("medium", "impossible"), "taxation level"),
        (aaa.replace("proportional_taxation", "bad_law"), "taxation law"),
        (aaa + " 20", "malformed executive-start"),
        (aaa.replace("law:proportional_taxation medium", "20 medium"), "malformed executive-start"),
    ):
        write(invalid)
        rejected(run("--history", start), message)


def grain_freight(work):
    start = work / "grain-freight.txt"
    header, *rows = FIXTURE.splitlines()
    header = header.replace("HISTORY-1", "HISTORY-2")
    supply = "grain-supply 12 4 3"
    road = "grain-road 12 7 31 2 3 FIXTURE-ROAD"
    economy = ["food-start 7 2 240 F SAMPLE-CULTURE SAMPLE-FAITH 100 8 0 200",
               "food-mill 7 1 372 31 1 3", supply]
    pending, final, replay = (work / f"grain-{name}.sav" for name in ("pending", "final", "replay"))

    def write(records, geography=rows):
        start.write_text("\n".join([header, *geography, *records]) + "\n", encoding="ascii")

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        replies = [json.loads(line) for line in result.stdout.splitlines()][:-1]
        assert all(reply["ok"] for reply in replies), replies
        return [reply["status"] for reply in replies]

    def local(status):
        return status["history"]["economy"]

    prefix = (f"history-open {start}", "choose-country AAA")
    write(economy)
    *_, without = panel(*prefix, *("step 1",) * 6)
    assert local(without)["food_stock"] == 0 and local(without).get("grain_in_transit", 0) == 0
    write([*economy, road])
    _, _, first, depleted, dispatched, _, hold_a, hold_b, resumed, _ = panel(
        *prefix, "step 1", "step 1", "step 1", f"save {pending}", "step 1",
        "step 1", "step 1", f"save {final}")
    assert (local(first)["grain_stock"], local(first)["food_stock"]) == (0, 1)
    assert local(depleted)["food_stock"] == 0
    for held in (dispatched, hold_a, hold_b):
        assert local(held)["food_stock"] == 0 and local(held)["grain_stock"] == 0
        assert local(held)["grain_in_transit"] == 1
    assert local(resumed)["food_stock"] == 1
    assert local(resumed).get("grain_in_transit", 0) == 0
    assert local(resumed)["seller_cash"] - local(without)["seller_cash"] == 2 * 8 - 3 - 2
    assert local(without)["household_cash"] - local(resumed)["household_cash"] == 2 * 8
    start.unlink()
    loaded, same, _ = panel(f"history-load {pending}", "step 3", f"save {replay}")
    assert loaded == dispatched and same == resumed
    assert replay.read_bytes() == final.read_bytes()

    for records, geography, error in (
        ([*economy, road], [row for row in rows if not row.startswith("contact 7 12 ")], "grain-road requires adjacent land"),
        ([*economy, road, road], rows, "duplicate grain-road"),
        ([*economy[:-1], road], rows, "grain-road requires a grain supplier and food mill"),
        ([*economy, road.replace("2 3 FIXTURE", "2 0 FIXTURE")], rows, "invalid grain-road transit days"),
    ):
        write(records, geography)
        rejected(run("--history", start), error)


def bundled_trial(work):
    start = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-and-tax.txt"
    save = work / "bundled-trial.sav"
    result = run("--panel-stdio", script="\n".join((
        f"history-open {start}", "choose-country MILL-LAND", "step 3", "step 3",
        "step 23", "income-tax 50", f"save {save}", "step 2", "quit", "",
    )))
    success(result)
    replies = list(map(json.loads, result.stdout.splitlines()))
    assert all(reply["ok"] for reply in replies), replies
    opening, chosen, moving, arrived, _, pending, _, applied, _ = (r["status"] for r in replies)
    assert opening["history"]["dataset"] == "FICTIONAL_GRAIN_AND_TAX"
    assert chosen["treasury"] == 50 and chosen["income_tax_ppm"] == 100_000
    assert moving["date"] == "1840-01-04"
    assert moving["history"]["economy"]["grain_in_transit"] == 1
    assert arrived["date"] == "1840-01-07" and arrived["history"]["economy"]["food_stock"] == 1
    assert "grain_in_transit" not in arrived["history"]["economy"]
    assert pending["pending_income_tax_date"] == "1840-02-01"
    assert applied["date"] == "1840-02-02" and applied["income_tax_ppm"] == 500_000
    assert applied["treasury"] == 93 and applied["revenue"] == 43
    assert save.is_file()
    restored = run("--panel-stdio", script=f"history-load {save}\nstep 2\nquit\n")
    success(restored)
    assert list(map(json.loads, restored.stdout.splitlines()))[:2] == [replies[5], replies[7]]


def staple_price_shock(work):
    start = work / "prices.txt"
    source = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-and-tax.txt"
    text = source.read_text(encoding="ascii")
    text = text.replace("100 8 0 800", "10000 100 0 800 100 104")
    save = work / "price-shock.sav"

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        replies = list(map(json.loads, result.stdout.splitlines()))[:-1]
        assert all(reply["ok"] for reply in replies), replies
        return [reply["status"] for reply in replies]

    prefix = (f"history-open {start}", "choose-country MILL-LAND")
    start.write_text(text.replace("2 3 SAMPLE-ROAD", "2 1 SAMPLE-ROAD"), encoding="ascii")
    _, _, regular = panel(*prefix, "step 4")
    start.write_text(text, encoding="ascii")
    _, _, dispatch, delayed, _, cap, recovered = panel(
        *prefix, "step 3", "step 1", f"save {save}", "step 1", "step 1")
    def economy(status):
        return status["history"]["economy"]
    def price(status):
        return economy(status)["local_food_prices"]
    assert regular["date"] == delayed["date"] == "1840-01-05"
    assert price(dispatch) == {"minimum": 102, "maximum": 102, "purchase_gap": 2}
    assert price(regular) == {"minimum": 101, "maximum": 101, "purchase_gap": 0}
    assert price(delayed) == {"minimum": 103, "maximum": 103, "purchase_gap": 2}
    assert economy(regular)["food_stock"] == 1
    assert economy(delayed)["food_stock"] == 0 and economy(delayed)["grain_in_transit"] == 1
    assert price(cap)["maximum"] == 104
    assert recovered["date"] == "1840-01-07"
    assert price(recovered) == {"minimum": 103, "maximum": 103, "purchase_gap": 0}
    assert economy(recovered)["food_stock"] == 1
    start.unlink()
    assert panel(f"history-load {save}", "step 2") == [delayed, recovered]

    unavailable = "\n".join(line for line in text.splitlines()
                            if not line.startswith("grain-road ")) + "\n"
    start.write_text(unavailable, encoding="ascii")
    _, _, limited = panel(*prefix, "step 20")
    assert price(limited) == {"minimum": 104, "maximum": 104, "purchase_gap": 2}
    assert economy(limited)["food_stock"] == 0

    # Physical need is not price pressure when no customer can pay.
    no_wallet = "\n".join(line for line in text.splitlines()
                          if line.startswith(("VIC25-", "land ", "food-start")))
    no_wallet = no_wallet.replace("10000 100", "0 100")
    start.write_text(no_wallet + "\n", encoding="ascii")
    _, _, poor = panel(*prefix, "step 3")
    assert price(poor) == {"minimum": 100, "maximum": 100, "purchase_gap": 0}
    assert economy(poor)["food_stock"] == economy(poor)["household_cash"] == 0

    for tail, message in (("100", "malformed food-start price band"),
                          ("101 104", "food-start price outside band"),
                          ("100 99", "food-start price outside band"),
                          ("0 104", "invalid food-start price floor")):
        start.write_text(text.replace("800 100 104", "800 " + tail), encoding="ascii")
        rejected(run("--history", start), message)


def staffed_grain_farm(work):
    start = work / "farm.txt"
    sample = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-and-tax.txt"
    base = sample.read_text(encoding="ascii")
    base = base.replace("grain-supply 22 24 3", "grain-supply 22 0 3")
    base += "food-start 22 1 240 F FARM-CULTURE FARM-FAITH 0 1 0 0\n"
    farm = "grain-farm 22 1 31 50 31 2 31"
    save = work / "farm-continued.sav"

    def write(text=base, record=farm):
        start.write_text(text + record + "\n", encoding="ascii")

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        replies = [json.loads(line) for line in result.stdout.splitlines()][:-1]
        assert all(reply["ok"] for reply in replies), replies
        return [reply["status"] for reply in replies]

    def economy(status):
        return status["history"]["economy"]

    def actual_farm(status):
        return economy(status)["grain_farm"]

    prefix = (f"history-open {start}", "choose-country MILL-LAND")
    write()
    _, opening, first, in_transit, arrived, _, month_end, across_month = panel(
        *prefix, "step 1", "step 2", "step 3", f"save {save}", "step 25", "step 4")
    assert actual_farm(opening) == {"sites": 1, "harvested": 0, "saleable": 0, "cash": 50}
    assert actual_farm(first) == {"sites": 1, "harvested": 1, "saleable": 1, "cash": 49}
    assert economy(first)["household_cash"] == 96 and first["treasury"] == 51
    assert economy(in_transit)["grain_in_transit"] == 1 and economy(in_transit)["food_stock"] == 0
    assert actual_farm(in_transit)["cash"] == 50  # Three wages and one paid grain sale.
    assert economy(arrived)["food_stock"] == 1
    assert month_end["date"] == "1840-02-01" and actual_farm(month_end)["harvested"] > 2
    assert across_month["date"] == "1840-02-05"
    assert actual_farm(across_month)["harvested"] > actual_farm(month_end)["harvested"]
    start.unlink()
    assert panel(f"history-load {save}", "step 29") == [arrived, across_month]

    no_road = "\n".join(line for line in base.splitlines()
                        if not line.startswith("grain-road ")) + "\n"
    write(no_road)
    _, _, isolated = panel(*prefix, "step 6")
    assert actual_farm(isolated)["harvested"] == 1 and actual_farm(isolated)["saleable"] == 1
    assert actual_farm(isolated)["cash"] == 44 and economy(isolated)["food_stock"] == 0

    for record, text in (
        (farm.replace("31 50", "31 0"), base),  # No payroll funding.
        (farm.replace("1 31 50", "1 93 50"), base),  # Wage equals price.
    ):
        write(text, record)
        _, _, frozen = panel(*prefix, "step 6")
        assert actual_farm(frozen)["harvested"] == 0 and economy(frozen)["food_stock"] == 0
        assert economy(frozen).get("grain_in_transit", 0) == 0

    for record, text, message in (
        (farm, base.replace("food-start 22", "food-start 33"), "grain-farm requires a local food-start and grain-supply"),
        (farm.replace("22 1 31", "22 2 31"), base, "invalid grain-farm employment"),
        ("", base, "zero initial grain requires a grain-farm"),
    ):
        if record:
            write(text, record)
        else:
            start.write_text(text, encoding="ascii")
        rejected(run("--history", start), message)


def cross_border_grain(work):
    start = work / "trade.txt"
    sample = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-and-tax.txt"
    base = sample.read_text(encoding="ascii")
    base = base.replace("land 22 FARM-DISTRICT MILL-LAND", "land 22 FARM-DISTRICT FIELD-LAND")
    base = base.replace("grain-supply 22 24 3", "grain-supply 22 24 6")
    base = base.replace("SAMPLE-MINISTER 50 10", "SAMPLE-MINISTER 50 0")
    base += "executive-start FIELD-LAND FIELD-HEAD FIELD-MINISTER 20 0\n"
    assessed = base + "grain-tariff MILL-LAND 50\n"
    save = work / "customs-paid.sav"

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        return list(map(json.loads, result.stdout.splitlines()))[:-1]

    def state(reply):
        assert reply["ok"], reply
        return reply["status"]

    def food(status):
        return status["history"]["economy"]

    prefix = (f"history-open {start}", "choose-country MILL-LAND")
    start.write_text(assessed, encoding="ascii")
    opened, opening, departure, _, raised, arrived, stalled, exporter, forbidden = panel(
        *prefix, "step 3", f"save {save}", "tariff 100", "step 2", "step 3",
        "choose-country FIELD-LAND", "tariff 50")
    state(opened)
    opening, departure, raised, arrived, stalled, exporter = map(state, (
        opening, departure, raised, arrived, stalled, exporter))
    assert opening["grain_trade"] == {"tariff_ppm": 500_000, "duties_paid": 0}
    assert departure["grain_trade"]["duties_paid"] == 3
    assert "tariff_revenue" not in opening
    assert departure["treasury"] == 53 and departure["revenue"] == departure["tariff_revenue"] == 3
    assert food(departure)["grain_in_transit"] == 1
    assert raised["grain_trade"] == {"tariff_ppm": 1_000_000, "duties_paid": 3}
    assert raised["tariff_revenue"] == 3
    assert food(raised)["grain_in_transit"] == 1
    assert food(arrived)["food_stock"] == 1 and arrived["grain_trade"]["duties_paid"] == 3
    assert food(stalled)["food_stock"] == 0 and food(stalled).get("grain_in_transit", 0) == 0
    assert stalled["grain_trade"]["duties_paid"] == 3
    assert exporter["treasury"] == 20 and "grain_trade" not in exporter
    assert "tariff_revenue" not in exporter
    assert not forbidden["ok"] and forbidden["status"] == exporter
    start.unlink()
    reloaded, same, same_arrival = map(state, panel(f"history-load {save}", "tariff 100", "step 2"))
    assert (reloaded, same, same_arrival) == (departure, raised, arrived)

    start.write_text(base + "grain-tariff MILL-LAND 100\n", encoding="ascii")
    *_, blocked = panel(*prefix, "step 6")
    blocked = state(blocked)
    assert blocked["grain_trade"]["duties_paid"] == 0 and blocked["treasury"] == 50
    assert "tariff_revenue" not in blocked
    assert food(blocked)["food_stock"] == 0 and food(blocked).get("grain_in_transit", 0) == 0
    start.write_text(base, encoding="ascii")  # Open trade without an editable duty rule.
    *_, no_duty, open_trade = panel(*prefix, "step 3", "step 3")
    no_duty, open_trade = state(no_duty), state(open_trade)
    assert food(no_duty)["seller_cash"] - food(departure)["seller_cash"] == 3
    assert food(no_duty)["household_cash"] == food(departure)["household_cash"]
    assert "grain_trade" not in open_trade and food(open_trade)["food_stock"] == 1
    assert open_trade["treasury"] == 50 and "tariff_revenue" not in open_trade

    for text, error in (
        (assessed.replace("executive-start FIELD-LAND FIELD-HEAD FIELD-MINISTER 20 0\n", ""),
         "cross-border grain-road requires both governments"),
        (assessed.replace("grain-tariff MILL-LAND 50", "grain-tariff FIELD-LAND 50"),
         "grain-tariff requires a cross-border grain import"),
        (assessed + "grain-tariff MILL-LAND 20\n", "duplicate grain-tariff"),
        (assessed.replace("MILL-LAND 50\n", "MILL-LAND 101\n"), "invalid grain-tariff percent"),
    ):
        start.write_text(text, encoding="ascii")
        rejected(run("--history", start), error)



def bundled_border_trade():
    sample = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-border-trade.txt"
    prefix = (f"history-open {sample}", "choose-country MILL-LAND")

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*prefix, *commands, "quit", "")))
        success(result)
        replies = [json.loads(line) for line in result.stdout.splitlines()[:-1]]
        assert all(reply["ok"] for reply in replies), replies
        return [reply["status"] for reply in replies][2:]

    def food(status):
        return status["history"]["economy"]

    departure, arrived, exporter = panel("step 3", "step 3", "choose-country FIELD-LAND")
    assert departure["date"] == "1840-01-04" and departure["treasury"] == 53
    assert food(departure)["grain_in_transit"] == 1
    assert food(departure)["mill_output_this_month"] == 3
    assert arrived["date"] == "1840-01-07" and food(arrived)["food_stock"] == 1
    assert food(arrived)["mill_output_this_month"] == 6
    assert arrived["grain_trade"]["duties_paid"] == 3
    assert "mill_output_this_month" not in food(exporter)
    assert exporter["treasury"] == 20 and food(exporter)["grain_farm"]["harvested"] == 2
    _, blocked = panel("tariff 100", "step 6")
    assert blocked["grain_trade"]["duties_paid"] == 0 and food(blocked)["food_stock"] == 0
    assert food(blocked)["mill_output_this_month"] == 3
    month_open, = panel("step 31")
    assert month_open["date"] == "1840-02-01"
    assert food(month_open)["mill_output_this_month"] == 0
    _, raised, still_arrived = panel("step 3", "tariff 100", "step 2")
    assert food(raised)["grain_in_transit"] == 1 and still_arrived["date"] == arrived["date"]
    assert food(still_arrived) == food(arrived) and still_arrived["treasury"] == 53


def grain_import_contract_margin(work):
    # Identical full-batch receipts (24), landed grain (11 at 50%),
    # and monthly wages (372). Only calendar length changes.
    bundled = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-border-trade.txt"
    source = bundled.read_text(encoding="ascii")
    start = work / "grain-margin.txt"
    for year, month, tariff, expect_dispatch in (
        (1841, 2, 50, False),  # 28 days: even the exact margin is negative
        (1840, 2, 50, True),   # 29 days: ceil payroll would hide the margin
        (1840, 4, 50, True),   # 30 days: same defect
        (1840, 1, 50, True),
        (1840, 1, 60, False),  # landed cost 12 and wages 12: true break-even
    ):
        scenario = source.replace("1840 1\n", f"{year} {month}\n", 1)
        scenario = scenario.replace("grain-tariff MILL-LAND 50",
                                    f"grain-tariff MILL-LAND {tariff}")
        start.write_text(scenario, encoding="ascii")
        result = run("--panel-stdio", script=(
            f"history-open {start}\nchoose-country MILL-LAND\nstep 8\nquit\n"))
        success(result)
        opened, chosen, advanced, _ = map(json.loads, result.stdout.splitlines())
        assert opened["ok"] and chosen["ok"] and advanced["ok"], advanced
        status = advanced["status"]
        dispatched = status["grain_trade"]["duties_paid"] > 0
        assert dispatched == expect_dispatch, (year, month, tariff, status)

    # In the profitable 29-day case, 37 opening cash is one unit short
    # of funding the shipment and keeping the conservative wage reserve.
    checkpoint = work / "grain-margin.sav"
    continued = work / "grain-margin-continued.sav"
    replayed = work / "grain-margin-replayed.sav"
    for cash in (37, 38):
        scenario = source.replace("1840 1\n", "1840 2\n", 1)
        scenario = scenario.replace("100 8 0 800", f"100 8 0 {cash}")
        start.write_text(scenario, encoding="ascii")
        trailing = (f"save {checkpoint}\nstep 2\nsave {continued}\n"
                    if cash == 38 else "")
        result = run("--panel-stdio", script=(
            f"history-open {start}\nchoose-country MILL-LAND\nstep 3\n"
            f"{trailing}quit\n"))
        success(result)
        replies = list(map(json.loads, result.stdout.splitlines()))[:-1]
        assert all(reply["ok"] for reply in replies), replies
        status = replies[2]["status"]
        economy = status["history"]["economy"]
        assert status["grain_trade"]["duties_paid"] == (3 if cash == 38 else 0), status
        assert economy.get("grain_in_transit", 0) == (1 if cash == 38 else 0), status
        assert economy["seller_cash"] == (13 if cash == 38 else 23), status
    start.unlink()
    result = run("--panel-stdio", script=(
        f"history-load {checkpoint}\nstep 2\nsave {replayed}\nquit\n"))
    success(result)
    assert all(json.loads(line)["ok"] for line in result.stdout.splitlines()[:-1]), result
    assert replayed.read_bytes() == continued.read_bytes()


def groceries_return_trade(work):
    bundled = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-groceries-return.txt"
    source = bundled.read_text(encoding="ascii")
    start = work / "groceries-return.txt"
    inflight = work / "groceries-inflight.sav"
    continued = work / "groceries-continued.sav"
    replayed = work / "groceries-replayed.sav"
    return_road = "groceries-road 11 22 31 1 2 SAMPLE-RETURN-ROAD\n"

    def panel(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        rows = list(map(json.loads, result.stdout.splitlines()))[:-1]
        assert all(x["ok"] for x in rows), rows
        return [x["status"] for x in rows]

    def food(status):
        return status["history"]["economy"]

    start.write_text(source, encoding="ascii")
    prefix = (f"history-open {start}", "choose-country FIELD-LAND")
    _, opened, departed, mill_at_departure, _, _, still_in_flight, arrived, both_ways, _, mill = panel(
        *prefix, "step 1", "choose-country MILL-LAND", "choose-country FIELD-LAND",
        f"save {inflight}", "step 1", "step 1", "step 8", f"save {continued}",
        "choose-country MILL-LAND")
    assert food(opened)["grain_farm"]["cash"] == 50
    # On dispatch the farm pays eight to the mill plus one in freight.
    # It cannot resell the unopened cargo while it is still on the road.
    assert (food(departed)["grain_farm"]["cash"], food(departed)["household_cash"]) == (40, 26)
    assert food(mill_at_departure)["seller_cash"] == 812
    assert (food(still_in_flight)["grain_farm"]["cash"],
            food(still_in_flight)["household_cash"]) == (39, 27)
    # The day-of-arrival grocery sale debits the household by ten, after
    # one unit of actual wages, and credits the farm.
    assert (food(arrived)["grain_farm"]["cash"], food(arrived)["household_cash"]) == (48, 18)
    assert both_ways["date"] == "1840-01-12"
    assert (food(both_ways)["grain_farm"]["cash"], food(both_ways)["household_cash"]) == (53, 16)
    assert mill["grain_trade"]["duties_paid"] == 6

    # Loading does not reread the scenario. Both named roads, a real
    # outstanding cargo and all paid balances survive the existing codec.
    start.unlink()
    loaded, _, resumed, _ = panel(f"history-load {inflight}", "step 1", "step 9",
                                  f"save {replayed}")
    assert loaded == departed and resumed == both_ways
    assert replayed.read_bytes() == continued.read_bytes()

    start.write_text(source.replace(return_road, ""), encoding="ascii")
    _, _, no_return = panel(*prefix, "step 11")
    assert food(no_return)["household_cash"] == 36  # wages, but no food resale
    assert food(no_return)["grain_farm"]["cash"] == 51

    for invalid, reason in (
        (source + return_road, "duplicate groceries-road"),
        (source.replace("food-alternate 22 10 0\n", ""),
         "groceries-road requires a mill, a farm food-alternate and a reverse grain-road"),
        (source.replace("groceries-road 11 22", "groceries-road 22 11"),
         "groceries-road requires a mill, a farm food-alternate and a reverse grain-road"),
    ):
        start.write_text(invalid, encoding="ascii")
        rejected(run("--history", start), reason)


def history_public_works(work):
    sample = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-grain-freight-works.txt"
    start = work / "public-works.txt"
    start.write_bytes(sample.read_bytes())
    save = work / "public-works.sav"
    resumed = work / "public-works-resumed.sav"

    def panels(*commands):
        result = run("--panel-stdio", script="\n".join((*commands, "quit", "")))
        success(result)
        rows = [json.loads(line) for line in result.stdout.splitlines()][:-1]
        assert all(row["ok"] for row in rows), rows
        return [row["status"] for row in rows]

    _, ready, enabled, paid, paused, switched, _ = panels(
        f"history-open {start}", "choose-country FIELD-LAND",
        "public-works 20", "step 2", "public-works 0",
        "choose-country MILL-LAND", f"save {save}",
    )
    assert ready["public_works"]["daily_cap"] == 0
    assert ready["expenditure"] == ready["debt"] == 0
    assert ready["public_works"]["invoice_paid"] == enabled["public_works"]["invoice_paid"] == 0
    assert enabled["date"] == ready["date"]
    assert paid["public_works"]["paid_work"] == 1
    assert paid["public_works"]["invoice_paid"] == paused["public_works"]["invoice_paid"] == 20
    assert paid["expenditure"] == paid["debt"] == 0
    assert paid["treasury"] == ready["treasury"] + paid["revenue"] - 20
    assert paused["public_works"]["daily_cap"] == 0
    assert "public_works" not in switched
    assert switched["expenditure"] == switched["debt"] == 0
    start.unlink()
    terminal = run("--resume-history", save, script=f"step 2\nsave {resumed}\nquit\n")
    success(terminal)
    assert not terminal.stderr, terminal.stderr
    _, paused_after, unpaused, finished = panels(
        f"history-load {resumed}", "choose-country FIELD-LAND",
        "public-works 20", "step 2",
    )
    assert paused_after["public_works"]["daily_cap"] == 0
    assert paused_after["public_works"]["paid_work"] == 1
    assert paused_after["public_works"]["invoice_paid"] == 20
    assert finished["public_works"]["paid_work"] == 2
    assert finished["public_works"]["commissioned"]
    assert finished["public_works"]["invoice_paid"] == 40
    assert finished["treasury"] == ready["treasury"] + finished["revenue"] - 40

    for cash in (79, 80):
        narrow = work / f"freight-funding-{cash}.txt"
        narrow.write_text(sample.read_text(encoding="ascii").replace(
            "FIELD-MINISTER 200 0", f"FIELD-MINISTER {cash} 0"), encoding="ascii")
        _, chosen, funded_view, after_step = panels(
            f"history-open {narrow}", "choose-country FIELD-LAND",
            "public-works 20", "step 1")
        assert chosen["treasury"] == cash
        assert funded_view["public_works"]["funding_ready"] == (cash == 80)
        assert after_step["public_works"]["ordered"] == (cash == 80)
        assert after_step["public_works"]["invoice_paid"] == 0
        assert funded_view["date"] == chosen["date"]  # a status report pays nothing

    fixed = (f"history-open {sample}", "choose-country FIELD-LAND")
    _, _, _, funded = panels(*fixed, "public-works 20", "step 4")
    _, _, delayed = panels(*fixed, "step 4")
    assert funded["public_works"]["commissioned"]
    assert not delayed["public_works"]["commissioned"]
    funded_day, funded_delivery = panels(
        *fixed, "public-works 20", "step 4", "choose-country MILL-LAND", "step 3")[-2:]
    delayed_day, delayed_delivery = panels(
        *fixed, "step 4", "choose-country MILL-LAND", "step 3")[-2:]
    assert funded_day["date"] == delayed_day["date"] == "1840-01-05"
    assert funded_day["grain_trade"]["duties_paid"] == 3
    assert delayed_day["grain_trade"]["duties_paid"] == 0
    assert funded_delivery["date"] == delayed_delivery["date"] == "1840-01-08"
    assert funded_delivery["history"]["economy"]["mill_output_this_month"] == 6
    assert delayed_delivery["history"]["economy"]["mill_output_this_month"] == 3

    # The freight terminal is not a subsidy: at 60%, the landed cost
    # exceeds the February batch's exact operating margin. A lower
    # tariff lets the same mill place profitable orders.
    february = (*fixed, "public-works 20", "choose-country MILL-LAND", "step 30")
    unchanged = panels(*february, "tariff 60", "step 28")[-1]
    lowered = panels(*february, "tariff 25", "step 28")[-1]
    assert unchanged["date"] == lowered["date"] == "1840-02-29"
    assert unchanged["history"]["economy"]["mill_output_this_month"] == 3
    assert lowered["history"]["economy"]["mill_output_this_month"] == 18
    assert unchanged["grain_trade"]["duties_paid"] == 18
    assert lowered["grain_trade"]["duties_paid"] == 24

    denied = run("--panel-stdio", script="\n".join((
        f"history-open {sample}", "choose-country MILL-LAND", "public-works 20", "quit", "")))
    success(denied)
    reply = [json.loads(line) for line in denied.stdout.splitlines()]
    assert not reply[2]["ok"] and reply[2]["status"] == reply[1]["status"]


def copper_telephone_trial(work):
    bundled = Path(__file__).resolve().parents[1] / "data/scenarios/fictional-copper-telephone.txt"
    source = bundled.read_text(encoding="ascii")
    start = work / "copper.txt"
    start.write_text(source, encoding="ascii")
    save = work / "copper checkpoint.sav"
    exact = work / "copper exact.sav"
    result = run("--panel-stdio", script=(f"history-open {start}\nchoose-country WIRE-LAND\n"
        f"step 1\nsave {save}\nstep 2\nsave {exact}\nquit\n"))
    success(result)
    opened, opening, mined, saved, sold, finished, _ = map(json.loads, result.stdout.splitlines())
    assert opened["ok"], opened
    assert opening["status"]["history"]["economy"]["copper_telephone"] == {
        "copper_extracted": 0, "copper_sale_receipts": 0,
        "telephones_made": 0, "telephone_sale_receipts": 0,
    }
    first = mined["status"]["history"]["economy"]["copper_telephone"]
    assert first == {"copper_extracted": 1, "copper_sale_receipts": 3,
                     "telephones_made": 0, "telephone_sale_receipts": 0}, first
    last = sold["status"]["history"]["economy"]["copper_telephone"]
    assert last == {"copper_extracted": 3, "copper_sale_receipts": 9,
                    "telephones_made": 2, "telephone_sale_receipts": 22}, last
    food = sold["status"]["history"]["economy"]
    assert (food["food_stock"], food["seller_cash"], food["household_cash"]) == (2, 30, 34), food
    assert finished["ok"] and saved["ok"]
    # Replay with no start file or external policies.
    start.unlink()
    replay = work / "copper replay.sav"
    result = run("--panel-stdio", script=(
        f"history-load {save}\nstep 2\nsave {replay}\nquit\n"))
    success(result)
    restored, replayed, resaved, _ = map(json.loads, result.stdout.splitlines())
    assert restored == mined and replayed == sold and resaved["ok"]
    assert replay.read_bytes() == exact.read_bytes()
    row = "copper-telephones 7 31 100 4 31 31"
    assert row in source
    start.write_text(source.replace(row, "copper-telephones 7 31 100 4 0 31"), encoding="ascii")
    result = run("--panel-stdio", script=f"history-open {start}\nchoose-country WIRE-LAND\nstep 3\nquit\n")
    success(result)
    control = json.loads(result.stdout.splitlines()[2])
    assert control["ok"] and all(
        value == 0 for value in control["status"]["history"]["economy"]["copper_telephone"].values()
    ), control
    for contents, error in (
        (source + row + "\n", "duplicate copper-telephones"),
        (source.replace(row, row.replace(" 7 ", " 8 ")), "matching food-start"),
        (source.replace(row, row.replace(" 4 ", " -1 ")), "invalid copper-telephones stock"),
        (source.replace("food-start 7 2", "food-start 7 1"), "invalid copper-telephones employment"),
    ):
        start.write_text(contents, encoding="ascii")
        rejected(run("--history", start), error)


def victoria3_telephone_input_mix(work):
    sample = work / "four-input-telephone.txt"
    bundled = (Path(__file__).resolve().parents[1] / "data/scenarios"
               / "fictional-copper-telephone-vic3-1152.txt")
    source = bundled.read_text(encoding="ascii")
    checkpoint = work / "four-input-telephone.sav"
    continued = work / "four-input-continued.sav"
    replay = work / "four-input-replay.sav"
    sample.write_text(source, encoding="ascii")
    result = run("--panel-stdio", script=(
        f"history-open {sample}\nchoose-country WIRE-LAND\nstep 1\nsave {checkpoint}\n"
        f"step 2\nsave {continued}\nstep 1\nquit\n"))
    success(result)
    opened, chosen, mined, _, built, _, exhausted, _ = map(json.loads, result.stdout.splitlines())
    assert opened["ok"] and chosen["ok"], (opened, chosen)
    def chain(reply):
        assert reply["ok"], reply
        return reply["status"]["history"]["economy"]["copper_telephone"]
    assert chain(mined) == {"copper_extracted": 3, "copper_sale_receipts": 9,
                            "telephones_made": 0, "telephone_sale_receipts": 0}
    assert chain(built) == {"copper_extracted": 9, "copper_sale_receipts": 18,
                            "telephones_made": 24, "telephone_sale_receipts": 88}
    # Out of iron and rubber after two batches, but the household can still
    # buy previously made phones and the mine can still supply copper.
    assert chain(exhausted) == {"copper_extracted": 12, "copper_sale_receipts": 27,
                                "telephones_made": 24, "telephone_sale_receipts": 132}
    sample.unlink()
    loaded = run("--panel-stdio", script=(
        f"history-load {checkpoint}\nstep 2\nsave {replay}\nquit\n"))
    success(loaded)
    assert replay.read_bytes() == continued.read_bytes()
    sample.write_text(source.replace("8 93 31 vic3-1152","8 0 31 vic3-1152"), encoding="ascii")
    control = run("--panel-stdio", script=f"history-open {sample}\nchoose-country WIRE-LAND\nstep 3\nquit\n")
    success(control)
    assert not any(chain(json.loads(control.stdout.splitlines()[2])).values())
    sample.write_text(source.replace("vic3-1152", "invented"), encoding="ascii")
    rejected(run("--history", sample), "unknown copper-telephones method")
    sample.write_text(source.replace("food-start 7 4", "food-start 7 3"), encoding="ascii")
    rejected(run("--history", sample), "invalid copper-telephones employment")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        start = work / "scenario start.txt"
        start.write_bytes(FIXTURE.replace("\n", "\r\n").encode("ascii"))
        saved, continued, replayed, tutorial = [
            work / f"{name}.sav" for name in ("start saved", "continued", "replayed", "tutorial")
        ]
        result = run("--history", start, script=(
            f"province 7\nprovince 12\nprovince 19\nwater 30\nwater 31\nwater 32\nwater 33\nstep 30\nsave {saved}\n"
            f"step 2\nsave {continued}\nquit\n"))
        success(result)
        water_lines = (
            "Water 30 | ocean | ocean neighbors 32",
            "Water 31 | lake | ocean neighbors -",
            "Water 32 | ocean | ocean neighbors 30",
            "Water 33 | ocean | ocean neighbors -",
        )
        for expected in (*water_lines,
            "History FICTIONAL_TEST | 1836-01-01 | land provinces 3",
            "History FICTIONAL_TEST | 1836-01-31 | land provinces 3",
            "History FICTIONAL_TEST | 1836-02-02 | land provinces 3",
            "Province 7 | country AAA | administration WEST | neighbors 12 | coasts -",
            "Province 12 | country AAA | administration WEST | neighbors 7 | coasts 30",
            "Province 19 | country BBB | administration EAST | neighbors - | coasts 30",
        ):
            assert expected in result.stdout, result
        rejected(run("--history", start, "--resume", saved), "mutually exclusive")
        start.unlink()  # Native history checkpoints do not depend on the source file.
        restored = run("--resume-history", saved, script=f"step 2\nprovince 12\nwater 30\nwater 31\nwater 32\nwater 33\nsave {replayed}\nquit\n")
        success(restored)
        assert "1836-02-02" in restored.stdout and "administration WEST" in restored.stdout
        assert all(line in restored.stdout.splitlines() for line in water_lines), restored
        assert replayed.read_bytes() == continued.read_bytes()
        # Resuming may not replace an existing checkpoint or treat a lake as land.
        unchanged = saved.read_bytes()
        guarded = run("--resume-history", saved, script=f"save {saved}\nprovince 31\nquit\n")
        assert guarded.returncode == 0 and "refusing to overwrite" in guarded.stderr
        assert "unknown land province" in guarded.stderr and saved.read_bytes() == unchanged
        # Contacts may precede their declarations; record order is not game state.
        header, *rows = FIXTURE.splitlines()
        start.write_text("\n".join([header, *reversed(rows)]) + "\n", encoding="ascii")
        reordered = work / "reordered.sav"
        success(run("--history", start, script=f"step 30\nsave {reordered}\nquit\n"))
        assert reordered.read_bytes() == unchanged
        start.unlink()
        rejected(run("--tutorial", "market-v1", "--resume", saved), "does not belong")
        success(run("--tutorial", "market-v1", script=f"save {tutorial}\nquit\n"))
        rejected(run("--resume-history", tutorial), "does not belong")
        history_panel(start, work, tutorial, saved)
        weekly_job_market_survives_a_fresh_process(work)
        unemployed_origin_adds_to_weekly_migration_after_the_clamp(work)
        two_foods_share_one_need(work)
        owner_dividend_restores_household_purchase(work)
        private_dividend_tax_uses_the_owner_and_tax_level(work)
        ordinary_wages_respect_explicit_unincorporated_residence(work)
        local_food_market(work)
        local_food_mill(work)
        executive_tax(work)
        executive_tax_levels(work)
        base_minting_reaches_the_real_treasury_and_replays(work)
        staffed_government_offices_use_one_treasury(work)
        effective_bureaucracy_law_changes_actual_public_wages(work)
        government_wage_levels_change_payroll_and_survive_save(work)
        recent_public_finances_follow_the_last_seven_completed_days(work)
        consumption_tax_panel(work)
        grain_freight(work)
        bundled_trial(work)
        staple_price_shock(work)
        staffed_grain_farm(work)
        cross_border_grain(work)
        bundled_border_trade()
        grain_import_contract_margin(work)
        groceries_return_trade(work)
        history_public_works(work)
        copper_telephone_trial(work)
        victoria3_telephone_input_mix(work)
        rejected(run("--history", start), "regular file")
        rejected(run("--history", work), "regular file")
        for invalid, message in (
            (FIXTURE.replace("1836 1", "1836 13"), "invalid start month"),
            (FIXTURE.replace("land 12 WEST AAA", "land 12 WEST BBB"), "conflicting country"),
            (FIXTURE.replace("ocean 30 - -", "ocean 30 EAST BBB"), "no land ownership"),
            (FIXTURE + "contact 12 7 1\n", "repeated province contact"),
            (FIXTURE + "contact 19 99 1\n", "unknown province"),
            (FIXTURE + "ocean 7 - -\n", "duplicate province ID"),
            (FIXTURE + "route 12 19 1\n", "unknown record"),
            (FIXTURE.replace("land 7", "land +7"), "invalid province ID"),
            (FIXTURE.replace("contact 7 12 1", "contact 7 12 0"), "invalid shared sides"),
            (FIXTURE + " ", "malformed record"),
        ):
            start.write_text(invalid, encoding="ascii")
            rejected(run("--history", start), message)
        with start.open("wb") as big:
            big.truncate(8 * 1024 * 1024 + 1)
        rejected(run("--history", start), "8 MiB limit")


if __name__ == "__main__":
    main()
