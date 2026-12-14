#!/usr/bin/env python3
"""Black-box smoke and deterministic checkpoint checks for the native tutorial."""
from calendar import monthrange
from datetime import date as civil_date
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def native_save_with_origin(raw, origin, old_origin=b"tutorial:market-v1"):
    # Only the outer Daily World origin metadata is changed. The nested
    # committed C/D/E/G/H snapshot and remaining journal bytes stay exact.
    def field_end(offset):
        return offset + 8 + struct.unpack_from("<Q", raw, offset)[0]

    offset = 0
    for _ in range(5):  # four header strings plus nested native payload
        offset = field_end(offset)
    offset += 24  # day index, commit counter, seed
    require(raw[offset + 8:field_end(offset)] == old_origin,
            "fixture did not locate the expected outer origin")
    payload = (raw[:offset] + struct.pack("<Q", len(origin)) + origin
               + raw[field_end(offset):-8])
    checksum = 1469598103934665603
    for byte in payload:  # canonical native checksum, not a corruption test
        checksum = ((checksum ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return payload + struct.pack("<Q", checksum)


def check_shared_campaign_year(panel, directory):
    """One playable policy year, not a proof of autonomous national solvency."""
    awaiting = directory / "policy year awaiting B.sav"
    midyear = directory / "policy year July.sav"
    final = directory / "policy year January.sav"
    mid_replay = directory / "policy year July resumed.sav"
    final_replay = directory / "policy year January resumed.sav"

    setup = ("new CAMPAIGN-A", "tariff 20", "step 1", "public-build-budget WORKERS",
             "public-build", "ore-pact")
    after_proposal = ("step 1", "spending-cap 1 WORKERS", "income-tax 13 WORKERS")
    spring = ("step 83", "inspect B", "inspect A")
    summer = ("step 91", "inspect B", "inspect A")
    autumn = ("step 92", "inspect B", "inspect A")
    winter = ("step 92", "inspect B", "inspect A")
    first_half = (*after_proposal, *spring, *summer)
    second_half = (*autumn, *winter)

    def play(*commands):
        replies = panel(*commands, "quit")
        failed = [(command, reply.get("error")) for command, reply in zip(commands, replies)
                  if not reply["ok"]]
        require(not failed and replies[-1]["ok"], f"yearly shared campaign failed: {failed}")
        return [reply["status"] for reply in replies[:-1]]

    # Saving does not tick the clock. Use one uninterrupted player session
    # as the reference, then actually reconstruct a process at each seam.
    trace = play(*setup, f"save {awaiting}", *first_half, f"save {midyear}",
                 *second_half, f"save {final}")
    first = len(setup) + 1
    middle = first + len(first_half)
    proposed = trace[first - 1]
    require(proposed["date"] == "2000-01-06" and
            proposed["ore_trade_pact"]["state"] == "proposed" and
            not proposed["ore_trade_pact"]["b_ratified"] and
            trace[first]["ore_trade_pact"]["b_ratified"] and
            trace[first]["ore_trade_pact"]["effective_date"] == "2000-02-01",
            "the first checkpoint must be before B's actual response")
    first_replay = play(f"load CAMPAIGN-A {awaiting}", *first_half, f"save {mid_replay}")
    require(first_replay == trace[first - 1:middle + 1] and
            mid_replay.read_bytes() == midyear.read_bytes(),
            "resuming while awaiting B altered interim results or the July checkpoint")
    second_replay = play(f"load CAMPAIGN-A {mid_replay}", *second_half,
                         f"save {final_replay}")
    require(second_replay == trace[middle:] and final_replay.read_bytes() == final.read_bytes(),
            "resuming in July altered the remaining quarters or final checkpoint bytes")

    quarters = (first + len(after_proposal), first + len(after_proposal) + len(spring),
                middle + 1, middle + 1 + len(autumn))
    dates = ("2000-04-01", "2000-07-01", "2000-10-01", "2001-01-01")
    prior_a, prior_b = {}, {}
    prior_chain = {}
    for i, (idx, day) in enumerate(zip(quarters, dates)):
        a, b, returned = trace[idx:idx + 3]
        chain = a["supply_chain"]
        require(a == returned and a["date"] == b["date"] == day
                and a["country"] == "A" and b["country"] == "B"
                and a["can_act"] and not b["can_act"] and a["commit"] == b["commit"],
                f"{day}: inspection must read the same shared world without advancing it")
        require(a["ore_trade_pact"] == b["ore_trade_pact"] and
                a["ore_trade_pact"]["state"] == "active" and a["tariff_ppm"] == 200_000
                and a["paid_duty"] == 62 and a["income_tax_ppm"] == 130_000
                and a["civilian_spending_cap"] == 1 and a["public_program_paid"] ==
                    62 + (civil_date.fromisoformat(day) - civil_date(2000, 2, 1)).days,
                f"{day}: enacted policies must govern real recurring payments and settled customs")
        # The public invoice is a capitalized payment outside ordinary expenditure.
        invoice = a["public_construction"]["invoice_paid"]
        require(a["treasury"] == 100 + a["revenue"] - a["expenditure"] - invoice > 0
                and a["debt"] == 0
                and b["treasury"] == 100 + b["revenue"] - b["expenditure"] == 0 and b["debt"] == 100
                and b["income_tax_ppm"] == 110_000 + i * 30_000
                and a["peer_revenue"] == b["revenue"] and b["peer_treasury"] == a["treasury"]
                and a["peer_public_program_paid"] == b["public_program_paid"]
                and b["public_program_paid"] > prior_b.get("public_program_paid", 0),
                f"{day}: B must pay from actual revenue but its opening debt is not repaid")
        require(a["supplier_cash"] == b["supplier_cash"] > prior_a.get("supplier_cash", 0)
                and a["carrier_cash"] == b["carrier_cash"] > prior_a.get("carrier_cash", 0)
                and a["supplier_cash"] == 5 * a["carrier_cash"]
                and a["supplier_cash"] == 10 * (
                    chain["iron_batches"] + chain["ore_stock"] + a["in_transit_ore"])
                and chain["iron_batches"] == (
                    chain["iron_stock"] + chain["factory_iron_stock"] + chain["tools_batches"])
                and chain["tools_batches"] == chain["tools_stock"] + chain["tools_sold"]
                and invoice == 20 and a["public_construction"]["commissioned_capacity"] == 31
                and chain["fittings_sales_receipts"] == 90 * chain["household_fittings_bought"]
                and all(chain[key] > prior_chain.get(key, 0) for key in
                        ("iron_batches", "mill_boards_produced", "tools_batches",
                         "logger_worker_cash", "mill_worker_cash", "household_fittings_bought")),
                f"{day}: paid rail deliveries, real public commissioning and private output must persist")
        prior_a, prior_b, prior_chain = a, b, chain
    require(trace[quarters[-1]]["commit"] == 366,
            "the shared campaign must reach the next January in exactly one leap year")


def main():
    binary = Path(sys.argv[1]).resolve()
    require(binary.is_file(), f"native terminal entrypoint does not exist: {binary}")

    def run(commands, *flags, success=True):
        out = subprocess.run(
            [str(binary), *map(str, flags)], input=commands, encoding="utf-8",
            capture_output=True, timeout=30, check=False,
        )
        require((out.returncode == 0) == success,
                f"unexpected process status {out.returncode}: {out.stdout} {out.stderr}")
        return out

    def statuses(out):
        return [line for line in out.stdout.splitlines() if line.startswith("date=")]

    with tempfile.TemporaryDirectory(prefix="vic25-terminal-") as temp:
        d = Path(temp)
        start, split, full, resumed, after_invalid = [
            d / (name + ".sav") for name in
            ("start", "split checkpoint", "full", "resumed", "invalid")
        ]
        saved = run(f"status\nsave {start}\nquit\n")
        opening = statuses(saved)[-1]
        require("date=2000-01-01" in opening and "population=4" in opening
                and "treasury=100" in opening and "food_price=10" in opening
                and "buyer_cash=50" in opening and "buyer_food=0" in opening
                and "producer_ore=62" in opening,
                f"opening status doesn't reflect actual tutorial state: {opening}")
        byte_before = start.read_bytes()

        invalid = run(f"buy 99\nstatus\nsave {after_invalid}\nquit\n",
                      "--tutorial", "market-v1", "--resume", start)
        require("could not be filled" in invalid.stderr and statuses(invalid)[-1] == opening,
                "an unaffordable partial order was not rejected atomically")
        require(after_invalid.read_bytes() == byte_before,
                "rejected command changed actual checkpoint bytes")
        overwritten = run(f"step 1\nsave {start}\nquit\n")
        require("refus" in overwritten.stderr.lower() and start.read_bytes() == byte_before,
                "an existing checkpoint was replaced or not reported")

        blocked = d / "blocked.sav"
        staging = Path(str(blocked) + ".vic25-saving")
        staging.mkdir()
        sentinel = staging / "other-file"
        sentinel.write_bytes(b"unchanged")
        staging_error = run(f"save {blocked}\nquit\n")
        require("staging path already exists" in staging_error.stderr and
                not blocked.exists() and sentinel.read_bytes() == b"unchanged",
                "save rewrote a foreign staging directory or published an incomplete save")

        first = run(f"buy 2\nstatus\nsave {split}\nquit\n")
        result = statuses(first)[-1]
        require("date=2000-01-02" in result and "buyer_cash=30" in result
                and "buyer_food=2" in result and "producer_ore=60" in result,
                f"real purchase or same-day production did not commit: {result}")
        uninterrupted = run(f"buy 2\nstep 3\nstatus\nsave {full}\nquit\n")
        continued = run(f"step 3\nstatus\nsave {resumed}\nquit\n",
                        "--tutorial", "market-v1", "--resume", split)
        require(statuses(uninterrupted)[-1] == statuses(continued)[-1] and
                full.read_bytes() == resumed.read_bytes(),
                "same tutorial policies did not restore exact deterministic native bytes")
        bad_tutorial = run("", "--tutorial", "unavailable", "--resume", split, success=False)
        require("unknown tutorial" in bad_tutorial.stderr.lower(),
                "unknown tutorial was not reported")
        implicit = run("", "--resume", split, success=False)
        require("resume requires --tutorial" in implicit.stderr,
                "resume accepted a snapshot without explicit tutorial selection")
        unrelated = d / "unrelated.sav"
        unrelated.write_bytes(native_save_with_origin(byte_before, b"other-scenario-v1"))
        guarded = run("", "--tutorial", "market-v1", "--resume", unrelated, success=False)
        require("checkpoint does not belong to market-v1" in guarded.stderr,
                "a valid native snapshot with an unrelated origin bypassed tutorial selection")
        damaged = d / "damaged.sav"
        damaged.write_bytes(byte_before[:-1] + bytes([byte_before[-1] ^ 1]))
        run("", "--tutorial", "market-v1", "--resume", damaged, success=False)
        flags = ("--trial", "tariff-v1", "--country")
        a_start, a_bad, a_full, a_split, a_resumed = [
            d / (name + ".sav") for name in
            ("tariff start","tariff rejected","tariff full","tariff split","tariff resumed")
        ]
        a = run(f"status\nsave {a_start}\nquit\n", *flags, "A")
        def trade_status(out):
            line = statuses(out)[-1]
            return dict(kv.split("=", 1) for kv in line.split())
        opening = trade_status(a)
        require("synthetic" in a.stdout and opening["country"] == "A"
                and opening["treasury"] == "100" and opening["max_tariff_ppm"] == "200000"
                and opening["tariff_ppm"] == "0" and opening["delivered_ore"] == "0",
                f"unexpected synthetic trial opening: {opening}")
        require("tariff <percent>" in a.stdout and "--resume" in a.stdout,
                "commands and explicit resume path must be discoverable from launch")
        bad = run(f"tariff 21\nsave {a_bad}\nquit\n", *flags, "A", "--resume", a_start)
        require("forbids excessive import duties" in bad.stderr
                and a_bad.read_bytes() == a_start.read_bytes(),
                "over-ceiling tariff did not roll back the whole day")
        x = run(f"tariff 10\nstep 91\nsave {a_full}\nquit\n", *flags, "A")
        y = run(f"tariff 10\nstep 30\nsave {a_split}\nquit\n", *flags, "A")
        z = run(f"step 61\nsave {a_resumed}\nquit\n", *flags, "A", "--resume", a_split)
        no_duty = trade_status(run("step 92\nquit\n", *flags, "A"))
        end = trade_status(x)
        require(end["date"] == "2000-04-02" and end["tariff_ppm"] == "100000"
                and int(end["delivered_ore"]) > 70 and int(end["paid_duty"]) > 70
                and int(end["treasury"]) == 100 + int(end["paid_duty"])
                and no_duty["paid_duty"] == "0" and no_duty["treasury"] == "100"
                and no_duty["delivered_ore"] == end["delivered_ore"],
                f"real settled cargo or treasury duty incorrect: {end}; baseline: {no_duty}")
        require(not x.stderr and not y.stderr and not z.stderr
                and end == trade_status(z) and a_full.read_bytes() == a_resumed.read_bytes(),
                "same selected country and fixed policy failed exact snapshot replay")
        other = run("tariff 10\nstep 2\nquit\n", *flags, "B")
        b = trade_status(other)
        require(not other.stderr and b["country"] == "B" and b["max_tariff_ppm"] == "400000"
                and int(b["treasury"]) > 100 and int(b["delivered_ore"]) > 0,
                f"second country not independently playable: {b}")
        wrong = run("", *flags, "B", "--resume", a_split, success=False)
        require("selected trial country" in wrong.stderr,
                "trial accepted another country's authentic save")
        forged = d / "forged-selected-country.sav"
        forged.write_bytes(native_save_with_origin(
            a_split.read_bytes(), b"trial:tariff-v1:B", b"trial:tariff-v1:A"))
        run("", *flags, "B", "--resume", forged, success=False)
        run("", *flags, "A", "--resume", start, success=False)
        run("", "--tutorial", "market-v1", "--resume", a_split, success=False)
        run("", "--trial", "tariff-v1", success=False)
        panel_save = d / "한글 checkpoint.sav"
        panel_final = d / "panel final.sav"
        corrupt = d / "corrupt.sav"
        corrupt.write_bytes(b"not a snapshot")

        def panel(*commands):
            result = run("\n".join(commands) + "\n", "--panel-stdio")
            require(not result.stderr, result.stderr)
            replies = [json.loads(line) for line in result.stdout.splitlines()]
            require(len(replies) == len(commands), f"unexpected panel replies: {replies}")
            return replies

        nomination = d / "각료 임명.sav"
        actions = panel("new ECONOMY-A", "minister finance A-C9", "minister finance A-C11",
                        f"save {nomination}", "step 1", f"load ECONOMY-A {nomination}", "step 1", "quit")
        require(not actions[1]["ok"] and all(actions[i]["ok"] for i in (0, 2, 3, 4, 5, 6)),
                "cabinet command or save failed")
        government = actions[0]["status"]["politics"]
        require(government["head"] == government["executive"] and not government["separate"] and
                len(government["ministries"]) == 10 and
                government["ministries"]["finance"]["holder"] == "A-C8" and
                actions[2]["status"]["politics"]["ministries"]["finance"]["pending"] == "A-C11" and
                actions[4]["status"]["politics"]["ministries"]["finance"]["holder"] == "A-C11" and
                actions[2]["status"] == actions[5]["status"] and actions[4]["status"] == actions[6]["status"],
                "pending cabinet identity, executive or replay mismatch")
        organization = d / "사회부 설립.sav"
        trial = panel("new ECONOMY-A", "form-ministry welfare", "step 62", "form-ministry welfare",
                      f"save {organization}", "step 1", f"load ECONOMY-A {organization}", "step 1",
                      "merge-ministry welfare", "step 1", "quit")
        def welfare(index):
            return trial[index]["status"]["politics"]["ministries"]["welfare"]
        require(not trial[1]["ok"] and welfare(0)["owner"] == "interior" and
                welfare(2)["can_organize"] and not welfare(2)["enabled"] and
                welfare(3)["organization"] == "form" and welfare(5)["holder"] == "A-C5" and
                trial[5]["status"] == trial[7]["status"] and welfare(9)["owner"] == "interior" and
                not welfare(9)["holder"], "social insurance research or organization replay failed")
        poll = panel("new LAW-A", "step 2", "minister finance A-C11", "confirm-cabinet", "step 1", "quit")
        assembly = poll[1]["status"]["politics"]
        require(assembly["separate"] and assembly["head"] != assembly["executive"] and
                assembly["caretaker"] and assembly["can_confirm"] and
                sum(assembly["seats"].values()) == 5 and len(assembly["polls"]) == 1 and
                not poll[2]["ok"] and poll[3]["ok"] and not poll[4]["status"]["politics"]["caretaker"],
                "election must precede a distinct confidence decision")
        peer = panel("new CAMPAIGN-A", "inspect B", "minister finance B-C11", "quit")
        require(peer[1]["status"]["politics"]["read_only"] and not peer[2]["ok"],
                "foreign cabinet was editable")

        # The aggregate monarchy has direct executive authority. Its population
        # laws still require the normal P2 review, approval and promulgation.
        social_save = d / "사회법 심의.sav"
        social = panel("new ECONOMY-A", "society-introduce citizenship cultural_exclusion",
                       "society-introduce citizenship multicultural",
                       "society-introduce church_and_state state_religion",
                       "society-introduce migration total_separation",
                       "society-introduce church_and_state total_separation",
                       "society-approve church_and_state", "society-promulgate church_and_state",
                       "society-introduce church_and_state state_atheism", f"save {social_save}",
                       "step 30", f"load ECONOMY-A {social_save}", "step 30", "quit")
        require(all(not social[i]["ok"] and social[i]["status"] == social[0]["status"]
                    for i in (1, 2, 3, 4)), "unlawful or duplicate social law accepted")
        require(social[5]["ok"] and all(not social[i]["ok"] and social[i]["status"] == social[5]["status"]
                    for i in (6, 7, 8)), "premature social approval or parallel replacement")
        require(all(social[i]["ok"] for i in range(9, 13)) and social[10]["status"] == social[12]["status"],
                "social review checkpoint lost pending law or population")
        report = social[10]["status"]["national"]
        groups = report["society"]
        require(sum(p["people"] for p in groups) == report["population"] and
                sum(p["employed"] for p in groups) == report["employed"] and
                sum(p["unemployed"] for p in groups) == report["unemployed"] and
                all(sum(p["people"] for p in groups if p["region"] == area) == item["population"]
                    for area, item in report["regions"].items()), "social breakdown double counts residents")
        review = report["social_laws"]["church_and_state"]
        require(review["phase"] == "submitted" and review["current"] == "freedom_of_conscience" and
                review["proposal"] == "total_separation" and review["next_review"] and
                review["options"]["state_religion"] == "public_schools", "social law selection changed early")
        alternatives = panel("new ECONOMY-A", "society-introduce migration migration_controls",
                             "society-introduce citizenship national_supremacy", "quit")
        require(all(item["ok"] for item in alternatives[:3]) and
                all(alternatives[2]["status"]["national"]["social_laws"][field]["phase"] == "submitted"
                    for field in ("migration", "citizenship")), "independent social measures blocked")
        duty = panel("new ECONOMY-A", "step 2", "consumption-tax add meat", "step 2",
                     "consumption-tax remove meat", "step 1", "quit")
        require(all(row["ok"] for row in duty[:6]) and
                duty[3]["status"]["national"]["fiscal"]["consumption"] > 0 and
                duty[5]["status"]["national"]["fiscal"]["consumption"] == 0,
                str([row.get("error") for row in duty]))
        require(duty[0]["status"]["income_tax_ppm"] == 150000 and
                not duty[0]["status"]["national"]["trend"] and
                len(duty[1]["status"]["national"]["trend"]) == 2, "opening tax and economic observations")
        factories = duty[1]["status"]["national"]["regions"]["PORT"]["groups"]
        for plant, staff in (("mill", 28), ("workshop", 26), ("textile", 28), ("bakery", 24)):
            site = factories[plant]
            require(site["operation"] in ("running","inputs") and site["investment_review"] == "history" and
                    site["factory"] and site["jobs_per_level"] == staff and
                    site["jobs"] <= site["job_capacity"] == site["levels"] * staff,
                    "invalid factory capacity shown by panel")
        national = d / "집계 경제.sav"
        run_a = panel("new ECONOMY-A", "tax-level high", "government-wages low", "military-wage 3",
                      "priority hospital VALLEY", "focus mill", "subsidy 100", "tariff 20",
                      "step 30", f"save {national}", "step 7", f"load ECONOMY-A {national}",
                      "step 7", "priority port VALLEY", "tariff 51", f"load DETAILED-A {national}", "quit")
        require(all(row["ok"] for row in run_a[:13]), str([row.get("error") for row in run_a]))
        now = run_a[8]["status"]
        series = now["national"]["trend"]
        require(len(series) == 28 and series[-1]["day"] == now["national"]["days"] and
                series[-1]["day"] - series[0]["day"] == 27 and
                sum(item["added"] for item in series) // 28 == now["national"]["average_added"] and
                all(item["consumption"] >= 0 and 0 <= item["jobless"] <= item["workforce"] <= item["population"]
                    for item in series), "four-week history drift")
        require(now["income_tax_ppm"] == 250000 and now["government_wage_level"] == "low" and
                now["national"]["military"] == 3 and now["national"]["duty"] == 20 and
                now["national"]["subsidy"] == 100 and now["national"]["private_paid"] >= 0 and
                now["national"]["market"]["power"]["imports"] == 0 and
                now["national"]["gold_reference"] == max(1000, now["national"]["average_added"] * 73) and
                now == run_a[11]["status"] and run_a[10]["status"] == run_a[12]["status"] and
                all(not row["ok"] and row["status"] == run_a[12]["status"] for row in run_a[13:16]),
                "aggregate policy, invalid action or replay mismatch")

        integrated = d / "통합 경제.sav"
        year = panel("new DETAILED-A", "income-tax 15", "step 13", f"save {integrated}",
                     "step 20", "tariff 5", "quit")
        require(all(r["ok"] for r in year[:5]) and not year[5]["ok"], str(year))
        early, late = year[2]["status"], year[4]["status"]
        require(early["economy"]["living_bp"] is not None and early["economy"]["bond"] == 3650
                and early["income_tax_ppm"] == 100000 and early["pending_income_tax_ppm"] == 150000,
                str(early))
        require(late["income_tax_ppm"] == 150000 and
                all(r["batches"] > 0 for r in late["economy"]["lines"].values()), str(late))
        meter = late["economy"]["power"]
        require(meter["generated"] == meter["loss"] + meter["curtailed"] + meter["delivered"]
                and meter["delivered"] <= meter["limit"]
                and meter["total_paid"] == meter["total_delivered"] * meter["rate"]
                and meter["total_delivered"] > 0, str(meter))
        replay = panel(f"load STAPLES-A {integrated}", f"load ECONOMY-A {integrated}", "step 20", "quit")
        require(not replay[0]["ok"] and replay[1]["status"] == early and replay[2]["status"] == late,
                str(replay))
        # Private investment relies on earned sales, not free construction,
        # and the grown facility must pay a previously idle worker.
        private_work = d / "private paid work.sav"
        private_end = d / "private sold output.sav"
        private_replay = d / "private replay.sav"
        steps = panel("new EXPANSION-A", "step 1", *["step 1"] * 11, "quit")
        require(steps[0]["ok"], f"private expansion launch failed: {steps[0]}")
        trace = [row["status"] for row in steps[:-1]]
        require(all(row["ok"] for row in steps), "private expansion rejected an ordinary day")
        require(trace[0]["scenario"] == "expansion-v1" and
                trace[0]["private_expansion"] == {
                    "maker_cash": 30, "sales_receipts": 0, "builder_cash": 1000,
                    "builder_steel": 8, "paid_construction": 0, "commissioned_capacity": 0,
                    "new_worker_cash": 0, "new_worker_employed": False,
                    "expansion_batches": 0, "food_stock": 0,
                }, "the scenario grants a sale, job or completed plant at opening")
        ledgers = [row["private_expansion"] for row in trace]
        require(ledgers[1]["sales_receipts"] == 25 and ledgers[1]["maker_cash"] == 45
                and ledgers[1]["paid_construction"] == 0
                and ledgers[1]["commissioned_capacity"] == 0,
                "a wage-funded sale must settle first: without it the maker has only 20")
        paid = next((i for i, row in enumerate(ledgers) if row["paid_construction"]), None)
        traded = next((i for i, row in enumerate(ledgers) if row["expansion_batches"]), None)
        require(paid is not None and traded is not None and 1 < paid < traded,
                "the buyer-funded expansion did not progress from payment to new output")
        require(ledgers[paid]["paid_construction"] == 30 and ledgers[paid]["builder_steel"] == 7
                and ledgers[paid]["builder_cash"] == 1000 - 70 * paid + 30
                and trace[paid]["treasury"] == 8 * paid and trace[paid]["expenditure"] == 0
                and trace[paid]["debt"] == 0 and ledgers[paid]["commissioned_capacity"] == 0
                and not ledgers[paid]["new_worker_employed"],
                "paid work must transfer the actual invoice and consume steel before commissioning")
        event = ledgers[traded]
        # Both sold units happen to come from the new mill; the economy
        # gains one sale versus the established mill's prior paid day.
        formerly_sold = (ledgers[traded-1]["sales_receipts"] -
                         ledgers[traded-2]["sales_receipts"]) // 25
        now_sold = (event["sales_receipts"] - ledgers[traded-1]["sales_receipts"]) // 25
        require(event["commissioned_capacity"] == 31 and event["new_worker_employed"]
                and event["new_worker_cash"] == 9 and trace[traded]["treasury"] == 8 * traded + 1
                and event["expansion_batches"] == 2 and ledgers[traded-1]["food_stock"] == 0
                and event["food_stock"] == 0 and formerly_sold == 1 and now_sold == 2
                and event["sales_receipts"] - ledgers[traded-1]["sales_receipts"] == 50,
                "extra output must settle in the market, and the actual new payroll must remit tax")
        require(event["maker_cash"] == 30 + event["sales_receipts"] - 10 * traded
                - 10 - event["paid_construction"],
                "sales, wages and capex did not reconcile on the maker's actual wallet")
        first = panel("new EXPANSION-A", f"step {paid}", f"save {private_work}",
                      f"step {traded-paid}", f"save {private_end}", "quit")
        second = panel(f"load EXPANSION-A {private_work}", f"step {traded-paid}",
                       f"save {private_replay}", "quit")
        require(all(row["ok"] for row in first + second)
                and second[0]["status"] == trace[paid] and second[1]["status"] == trace[traded]
                and private_end.read_bytes() == private_replay.read_bytes(),
                "paid but uncommissioned construction changed across save/replay")
        foreign = panel("new EXPANSION-A", f"load EXPANSION-A {start}", "quit")
        require(not foreign[1]["ok"] and foreign[1]["status"] == foreign[0]["status"],
                "foreign checkpoint replaced the private expansion scenario")

        basket_open = d / "staples opening.sav"
        basket_paid = d / "staples after payroll.sav"
        basket_full = d / "staples full.sav"
        basket_replay = d / "staples replay.sav"
        samples = panel("new STAPLES-A", f"save {basket_open}", "step 1", f"save {basket_paid}",
                        "step 2", f"save {basket_full}", "quit")
        require(all(row["ok"] for row in samples), f"staples did not execute: {samples[0]}")
        first, settled = samples[0]["status"], samples[2]["status"]
        require(first["country"] == "A" and first["scenario"] == "staples-v1"
                and first["treasury"] == 0, "staples opened as the wrong scenario or gave away wages")
        goods = ("groceries", "clothes", "fittings")
        for case_name, wage, cash, fitting in (("necessities_only", 45, 0, 0),
                                               ("with_discretionary", 76, 1, 1)):
            case = first["household_staples"][case_name]
            require(case["wage_received"] == case["cash"] == 0
                    and all(case[good + suffix] == 0 for good in goods
                            for suffix in ("_made", "_stock", "_bought", "_receipts"))
                    and (case["grain_stock"], case["fabric_stock"],
                         case["boards_stock"], case["tools_stock"]) == (8, 8, 8, 8),
                    "matched opening must have equal raw inputs and no free finished goods")
            current = settled["household_staples"][case_name]
            require((current["wage_received"], current["cash"]) == (wage, cash)
                    and settled["treasury"] == 13 and settled["expenditure"] == 0,
                    "private wage settlement or taxes did not use existing ledgers")
            require((current["grain_stock"], current["fabric_stock"],
                     current["boards_stock"], current["tools_stock"]) == (7, 7, 7, 7)
                    and tuple(current[good + "_made"] for good in goods) == (1, 1, 1),
                    "finished goods must be produced from equal actual material supplies")
            require(tuple(current[good + "_bought"] for good in goods) == (1, 1, fitting)
                    and tuple(current[good + "_receipts"] for good in goods) == (20, 25, 30 * fitting)
                    and tuple(current[good + "_stock"] for good in goods) == (0, 0, 1 - fitting)
                    and cash + sum(current[good + "_receipts"] for good in goods) == wage,
                    "market purchasing must prioritize essentials over an available optional good")
        baskets_again = panel(f"load CAMPAIGN-A {basket_open}", f"load STAPLES-A {start}",
                              f"load STAPLES-A {basket_paid}", "step 2",
                              f"save {basket_replay}", "quit")
        require(not baskets_again[0]["ok"] and not baskets_again[1]["ok"]
                and baskets_again[2]["status"] == settled
                and baskets_again[3]["status"] == samples[4]["status"] and baskets_again[4]["ok"]
                and basket_replay.read_bytes() == basket_full.read_bytes(),
                "ordinary saves and staples crossed scenarios, or purchases did not replay exactly")

        tax_start = d / "예약 전 소득세.sav"
        tax_pending = d / "예약 소득세.sav"
        tax_failed = d / "중복 거절 소득세.sav"
        tax_effective = d / "그대로 진행 소득세.sav"
        tax_replayed = d / "불러오기 소득세.sav"
        taxes = panel("new A", f"save {tax_start}", "income-tax 101",
                      "income-tax 15", f"save {tax_pending}", "income-tax 20",
                      f"save {tax_failed}", "step 30", "step 1",
                      f"save {tax_effective}", "quit")
        tax_open = taxes[0]["status"]
        require(tax_open.get("income_tax_ppm") == 100000
                and tax_open.get("pending_income_tax_ppm") is None,
                "the selected country must expose its actual opening income-tax rate")
        require(not taxes[2]["ok"] and taxes[2]["status"] == tax_open,
                "invalid income-tax order must not advance the trial")
        proposed = taxes[3]["status"]
        require(taxes[3]["ok"] and proposed["date"] == "2000-01-02"
                and proposed["income_tax_ppm"] == 100000
                and proposed["pending_income_tax_ppm"] == 150000
                and proposed["pending_income_tax_date"] == "2000-02-01",
                f"native tax proposal must change the later schedule, not today's rate: {taxes[3]}")
        require(not taxes[5]["ok"] and "duplicate" in taxes[5]["error"]
                and taxes[5]["status"] == proposed
                and tax_pending.read_bytes() == tax_failed.read_bytes(),
                "a duplicate pending income-tax bill must be rejected atomically")
        require(taxes[7]["status"]["date"] == "2000-02-01"
                and taxes[7]["status"]["income_tax_ppm"] == 100000
                and taxes[7]["status"]["pending_income_tax_ppm"] == 150000,
                "an unprocessed Feb 1 must still expose the effective-day tax order")
        effective = taxes[8]["status"]
        require(effective["date"] == "2000-02-02" and effective["income_tax_ppm"] == 150000
                and effective["pending_income_tax_ppm"] is None,
                f"lawful income tax must start on the processed effective day: {effective}")
        rerun = panel(f"load B {tax_pending}", f"load A {tax_pending}",
                      "step 31", f"save {tax_replayed}", "quit")
        require(not rerun[0]["ok"] and rerun[0]["status"] is None
                and rerun[1]["status"] == proposed and rerun[2]["status"] == effective
                and tax_effective.read_bytes() == tax_replayed.read_bytes(),
                "pending and effective policy failed exact selected-country native save replay")
        cli_tax_save = d / "터미널 소득세.sav"
        cli_tax = run(f"income-tax 15\nsave {cli_tax_save}\nquit\n", *flags, "A")
        terminal_tax_status = trade_status(cli_tax)
        require(not cli_tax.stderr
                and terminal_tax_status["pending_income_tax_ppm"] == "150000"
                and terminal_tax_status["pending_income_tax_date"] == "2000-02-01"
                and cli_tax_save.read_bytes() == tax_pending.read_bytes(),
                "the terminal action and graphical protocol must use the same native law path")
        b_tax = panel("new B", "income-tax 20", "step 31", "quit")
        require(b_tax[1]["status"]["country"] == "B"
                and b_tax[1]["status"]["pending_income_tax_ppm"] == 200000
                and b_tax[2]["status"]["income_tax_ppm"] == 200000,
                "second selected country must independently use its own native authority")

        budget_pending = d / "예산 예약.sav"
        budget_final = d / "예산 시행.sav"
        budget_replayed = d / "예산 재실행.sav"
        budgets = panel("new BUDGET-A", "spending-cap -1", "spending-cap 0",
                        f"save {budget_pending}", "spending-cap 3", "step 30",
                        "step 1", f"save {budget_final}", "quit")
        require(budgets[0]["ok"], "the selected country's funded public spending trial must open")
        budget_open = budgets[0]["status"]
        require(budget_open["country"] == "A" and budget_open["scenario"] == "budget-v1"
                and budget_open["treasury"] == 200 and budget_open["public_program_paid"] == 0
                and budget_open["civilian_spending_cap"] is None,
                f"wrong native spending trial opening: {budget_open}")
        require(not budgets[1]["ok"] and budgets[1]["status"] == budget_open,
                "negative cap changed the actual budget")
        pending = budgets[2]["status"]
        require(budgets[2]["ok"] and pending["public_program_paid"] == 5
                and pending["pending_civilian_spending_cap"] == 0
                and pending["pending_civilian_spending_date"] == "2000-02-01"
                and pending["civilian_spending_cap"] is None,
                "zero must be stored as a real next-month limit, not a missing value")
        require(not budgets[4]["ok"] and budgets[4]["status"] == pending,
                "duplicate active-month spending submission was not rejected atomically")
        boundary, settled = budgets[5]["status"], budgets[6]["status"]
        require(boundary["public_program_paid"] == 155
                and boundary["pending_civilian_spending_cap"] == 0
                and settled["public_program_paid"] == 155 and settled["revenue"] == 3
                and settled["treasury"] == 48
                and settled["civilian_spending_cap"] == 0
                and settled["pending_civilian_spending_cap"] is None
                and settled["peer_public_program_paid"] == 160,
                f"zero must stop only that government's real February payments: {settled}")
        budget_resume = panel(f"load A {budget_pending}", f"load BUDGET-B {budget_pending}",
                              f"load BUDGET-A {budget_pending}", "step 31",
                              f"save {budget_replayed}", "quit")
        require(not budget_resume[0]["ok"] and not budget_resume[1]["ok"]
                and budget_resume[2]["status"] == pending
                and budget_resume[3]["status"] == settled
                and budget_final.read_bytes() == budget_replayed.read_bytes(),
                "pending public spending did not survive exact country/scenario replay")
        positive = panel("new BUDGET-B", "spending-cap 3", "step 31", "step 4", "quit")
        require(positive[2]["status"]["public_program_paid"] == 158
                and positive[2]["status"]["civilian_spending_cap"] == 3
                and positive[3]["status"]["public_program_paid"] == 163
                and positive[3]["status"]["revenue"] == 3
                and positive[3]["status"]["treasury"] == 40,
                "both programs must share one daily cap and stop at actual treasury reserve")
        budget_cli = run("spending-cap 3\nstep 31\nquit\n",
                         "--trial", "budget-v1", "--country", "B")
        require(not budget_cli.stderr
                and trade_status(budget_cli)["civilian_spending_cap"] == "3"
                and trade_status(budget_cli)["public_program_paid"] == "158",
                "standalone budget trial did not use the same native spending order")
        same_country = panel("new BUDGET-A", "tariff 10", "income-tax 15",
                             "spending-cap 2", "step 29", "quit")
        combined = same_country[4]["status"]
        require(all(reply["ok"] for reply in same_country)
                and combined["tariff_ppm"] == 100000 and combined["paid_duty"] > 0
                and combined["income_tax_ppm"] == 150000
                and combined["civilian_spending_cap"] == 2,
                "tariff, tax and public spending must operate together for the same trial government")
        legacy_spending = panel(f"load BUDGET-A {a_split}", "new A", "spending-cap 3", "quit")
        require(not legacy_spending[0]["ok"] and legacy_spending[0]["status"] is None
                and not legacy_spending[2]["ok"]
                and legacy_spending[2]["status"] == legacy_spending[1]["status"],
                "legacy tariff scenario must not create native spending accounts")

        build_pending = d / "공공 건설 접수.sav"
        build_done = d / "공공 건설 완공.sav"
        build_replay = d / "공공 건설 재실행.sav"
        builds = panel("new BUDGET-A", "step 25", "public-build",
                       f"save {build_pending}", "public-build", "step 1", "step 1",
                       "step 1", f"save {build_done}", "quit")
        offer = builds[0]["status"].get("public_construction")
        require(offer is not None and offer["state"] == "available"
                and offer["invoice"] == 20 and offer["treasury_reserve"] == 40
                and offer["steel_required"] == 2 and offer["contractor_steel"] == 0
                and offer["commissioned_capacity"] == 0,
                "the real trial must show the ordinary construction order and cost before purchase")
        queued = builds[2]["status"]
        require(builds[2]["ok"] and queued["country"] == "A"
                and queued["public_construction"]["state"] == "queued"
                and queued["public_construction"]["commissioned_capacity"] == 0
                and queued["public_construction"]["contractor_steel"] == 0
                and queued["treasury"] == 72 and queued["revenue"] == 2,
                "accepting the real order must not invent a facility, material or paid work")
        require(not builds[4]["ok"] and builds[4]["status"] == queued,
                "duplicate order changed the actual pending public construction")
        bought = builds[5]["status"]
        require(bought["public_construction"]["contractor_steel"] == 2
                and bought["public_construction"]["supplier_receipts"] == 6
                and bought["public_construction"]["paid_work"] == 0
                and bought["treasury"] == 67 and bought["revenue"] == 2,
                f"steel must be bought locally before construction: {bought}")
        paid, commissioned = builds[6]["status"], builds[7]["status"]
        require(paid["public_construction"]["state"] == "paid"
                and paid["public_construction"]["paid_work"] == 1
                and paid["public_construction"]["contractor_steel"] == 0
                and paid["public_construction"]["contractor_receipts"] == 20
                and paid["public_construction"]["commissioned_capacity"] == 0
                and paid["treasury"] == 42 and paid["public_program_paid"] == 140,
                f"real paid construction must consume steel and leave the treasury reserve: {paid}")
        require(commissioned["public_construction"]["state"] == "commissioned"
                and commissioned["public_construction"]["commissioned_capacity"] == 31
                and commissioned["treasury"] == 40
                and commissioned["public_program_paid"] == 142
                and commissioned["peer_public_program_paid"] == 145,
                "only following-day physical commissioning should add capacity, not free money")
        rerun = panel(f"load BUDGET-B {build_pending}", f"load BUDGET-A {build_pending}",
                      "step 3", f"save {build_replay}", "quit")
        require(not rerun[0]["ok"] and rerun[1]["status"] == queued
                and rerun[2]["status"] == commissioned
                and build_done.read_bytes() == build_replay.read_bytes(),
                "native paid construction did not replay exactly from its queued save")
        no_funds = panel("new BUDGET-B", "step 34", "public-build", "step 2", "quit")
        require(no_funds[1]["status"]["treasury"] == 40
                and not no_funds[2]["ok"] and "unfunded" in no_funds[2]["error"]
                and no_funds[2]["status"] == no_funds[1]["status"]
                and no_funds[3]["status"]["treasury"] == 40
                and no_funds[3]["status"]["public_construction"]["paid_work"] == 0
                and no_funds[3]["status"]["public_construction"]["commissioned_capacity"] == 0,
                "a government at its real treasury reserve cannot fund or commission the order")
        build_cli = run("step 25\npublic-build\nstep 3\nquit\n",
                        "--trial", "budget-v1", "--country", "A")
        require(not build_cli.stderr and trade_status(build_cli)["public_build_state"] == "commissioned"
                and trade_status(build_cli)["public_build_paid_work"] == "1"
                and trade_status(build_cli)["treasury"] == "40",
                "terminal and country panel must use the same public construction command")
        legacy_build = panel("new A", "public-build", "quit")
        require(not legacy_build[1]["ok"] and legacy_build[1]["status"] == legacy_build[0]["status"],
                "the old tariff trial must not receive a construction offer")

        pending_law = d / "law-pending.vic25"
        effective_law = d / "law-effective.vic25"
        replayed_law = d / "law-replayed.vic25"
        law = panel("new LAW-A", "bill-introduce", "step 2", "law-hire",
                    "bill-introduce", "bill-approve FAKE", "bill-promulgate", "quit")
        require(law[0]["ok"] and law[0]["status"]["scenario"] == "law-v1",
                "genuine elected law trial unavailable")
        require(not law[1]["ok"] and law[1]["status"] == law[0]["status"],
                "opening unelected government must not introduce this fixture bill")
        direct = panel("new LAW-A", "step 2", "income-tax 10", "tariff 10", "quit")
        require(all(not row["ok"] and row["status"] == direct[1]["status"] for row in direct[2:4]),
                "direct executive controls must not write to the elected trial")
        elected = law[2]["status"]["law_bill"]
        require(elected["threshold"] == 3 and
                sum(row["seats"] for row in elected["seats"]) == 5 and
                any(row["party"] == "WORKERS" and row["seats"] >= 3 for row in elected["seats"]) and
                any(row["party"] == "OTHER" and 0 < row["seats"] < 3 for row in elected["seats"]),
                "actual autonomous election did not earn chamber quorum")
        require(law[3]["ok"] and law[3]["status"]["workers"][0] ==
                   {"contract_wage": 31, "cash": 1} and law[3]["status"]["employer_cash"] == 999,
                "pre-law worker did not receive actual funded baseline pay")
        proposed = law[4]["status"]
        require(law[4]["ok"] and proposed["law_bill"]["phase"] == "submitted" and
                not proposed["law_bill"]["vote_ready"] and proposed["law_bill"]["next_review"] and
                proposed["minimum_monthly_contract_wage"] == 0 and
                not law[5]["ok"] and not law[6]["ok"],
                "proposal bypassed native political review or unauthorized command succeeded")
        # Same opening election/hire, now advance checkpoints from native dates
        # one at a time rather than presuming fixed bill success.
        def run_law(steps, *tail):
            return panel("new LAW-A", "step 2", "law-hire", "bill-introduce",
                         *(f"step {n}" for n in steps), *tail, "quit")
        steps = []
        for _ in range(12):
            last = run_law(steps)[-2]["status"]
            if last["law_bill"]["vote_ready"]:
                break
            due = last["law_bill"]["next_review"]
            require(due, "actual movement-backed wage bill never became ready")
            steps.append((civil_date.fromisoformat(due) - civil_date.fromisoformat(last["date"])).days + 1)
        else:
            raise AssertionError("actual movement failed to reach its voting stage")
        rows = run_law(steps, "bill-approve OTHER", "bill-approve FAKE",
                       "bill-approve WORKERS", "bill-promulgate",
                       f"save {pending_law}", "law-hire", f"save {effective_law}")
        wrong_party, fake_party, approved, promulgated, _, hired, _ = rows[-8:-1]
        require(not wrong_party["ok"] and not fake_party["ok"] and
                wrong_party["status"] == fake_party["status"] == last and
                approved["status"]["law_bill"]["phase"] == "approved",
                "actual elected quorum did not gate native approval")
        pending = promulgated["status"]
        require(pending["law_bill"]["phase"] == "promulgated" and
                pending["law_bill"]["effective_date"] == pending["date"] and
                pending["minimum_monthly_contract_wage"] == 0,
                "promulgation must wait for actual effective-day processing")
        after = hired["status"]
        processed = civil_date.fromisoformat(pending["date"])
        month_days = monthrange(processed.year, processed.month)[1]
        def due(wage):
            return wage * processed.day // month_days - wage * (processed.day - 1) // month_days
        require(hired["ok"] and after["minimum_monthly_contract_wage"] == 62 and
                after["law_bill"]["phase"] == "effective" and
                after["workers"][0]["contract_wage"] == 31 and
                after["workers"][1]["contract_wage"] == 62 and
                after["workers"][1]["cash"] == due(62) and
                pending["employer_cash"] - after["employer_cash"] == due(31) + due(62) and
                after["workers"][0]["cash"] - pending["workers"][0]["cash"] == due(31),
                "new effective contract failed real pay or rewrote the existing contract")
        control = run_law(steps, "step 2", "law-hire")[-2]["status"]
        require(control["workers"][1]["contract_wage"] == 31 and
                control["workers"][1]["cash"] == due(31) < after["workers"][1]["cash"],
                "no-law worker control did not isolate the effective wage increase")
        resumed_law = panel(f"load A {pending_law}", f"load LAW-A {pending_law}",
                            "law-hire", f"save {replayed_law}", "quit")
        require(not resumed_law[0]["ok"] and resumed_law[1]["status"] == pending and
                resumed_law[2]["status"] == after and
                effective_law.read_bytes() == replayed_law.read_bytes(),
                "law scenario cross-load, pending reopening, or exact paid replay failed")

        # The school trial shares real elected legislation and adds no
        # independent enrollment, classroom, or education wallet.
        school_pending = d / "education-pending.vic25"
        school_effective = d / "education-effective.vic25"
        school_replay = d / "education-replay.vic25"
        school_steps = []
        def run_school(choice, *tail):
            return panel(f"new {choice}", "step 2", "bill-introduce",
                         *(f"step {days}" for days in school_steps), *tail, "quit")
        for _ in range(12):
            current = run_school("EDU-A")[-2]
            require(current["ok"] and current["status"]["scenario"] == "education-v1",
                    "elected education trial unavailable")
            school_status = current["status"]
            if school_status["law_bill"]["vote_ready"]:
                break
            review = school_status["law_bill"]["next_review"]
            require(review, "native school bill failed before a vote")
            school_steps.append((civil_date.fromisoformat(review) -
                                 civil_date.fromisoformat(school_status["date"])).days + 1)
        else:
            raise AssertionError("native movement-backed school bill never became ready")
        school_tail = ("bill-approve WORKERS", "bill-promulgate")
        stayed_closed, closed_after = run_school("EDU-A", "step 2", "step 1")[-3:-1]
        rows = run_school("EDU-A", *school_tail, f"save {school_pending}", "step 1",
                          f"save {school_effective}")[-6:-1]
        passed, school_notice, _, school_next, _ = rows
        before = school_notice["status"]
        actual = school_next["status"]
        remote_before, remote_after = run_school("EDU-REMOTE-A", *school_tail, "step 1")[-3:-1]
        inactive = remote_after["status"]
        require(passed["ok"] and passed["status"]["law_bill"]["phase"] == "approved" and
                before["law_bill"]["effective_date"] == before["date"] and
                before["education"]["usable_slots"] == 0 and
                before["education"]["school_primary"] == before["education"]["comparison_primary"] == 0 and
                stayed_closed["status"]["date"] == before["date"],
                "schooling changed before real approval and processing its effective day")
        require(actual["date"] == inactive["date"] == closed_after["status"]["date"] and
                actual["law_bill"]["phase"] == inactive["law_bill"]["phase"] == "effective" and
                before["education"]["local_staff"] == actual["education"]["local_staff"] == 2 and
                inactive["education"]["local_staff"] == 0 and
                actual["politics"]["caretaker"] and
                actual["politics"]["ministries"]["education"]["holder"] == "" and
                actual["education"]["usable_slots"] ==
                    actual["politics"]["ministries"]["education"]["served"] == 10 and
                actual["politics"]["ministries"]["education"]["owner"] == "interior" and
                0 < actual["education"]["access_ppm"] < 125000 and
                actual["education"]["comparison_access_ppm"] == inactive["education"]["access_ppm"] == 0 and
                actual["education"]["school_primary"] >= actual["education"]["comparison_primary"] > 0 and
                inactive["education"]["usable_slots"] == 0 and
                inactive["education"]["school_primary"] == inactive["education"]["comparison_primary"] ==
                    actual["education"]["comparison_primary"] and
                closed_after["status"]["education"]["school_primary"] ==
                    closed_after["status"]["education"]["comparison_primary"] == 0,
                "actual aggregate access, law-only access, and forbidden control were not distinct")
        for earlier, later in ((before, actual), (remote_before["status"], inactive),
                               (stayed_closed["status"], closed_after["status"])):
            early, late = earlier["education"], later["education"]
            require(early["operator_cash"] - late["operator_cash"] ==
                    late["staff_cash"] - early["staff_cash"] > 0 and late["operator_cash"] > 0,
                    "matched same-date staff payroll did not move real operator funds")
        require(actual["education"]["staff_cash"] == inactive["education"]["staff_cash"] ==
                closed_after["status"]["education"]["staff_cash"],
                "matched controls paid different ordinary labor")
        school_reload = panel(f"load LAW-A {school_pending}", f"load EDU-REMOTE-A {school_pending}",
                              f"load EDU-A {school_pending}", "step 1", f"save {school_replay}", "quit")
        require(not school_reload[0]["ok"] and not school_reload[1]["ok"] and
                school_reload[2]["status"] == before and school_reload[3]["status"] == actual and
                school_replay.read_bytes() == school_effective.read_bytes(),
                "education checkpoint origin replay changed real payroll or demographic attainment")

        # Same A/B institutions, but a grounded rail link is out of
        # service before an alternate road becomes available. Observe actual
        # stock and industry ledgers, not the date/route label alone.
        outage = d / "rail outage.vic25"
        arriving = d / "road cargo.vic25"
        supply_complete = d / "supply recovery.vic25"
        supply_again = d / "supply replay.vic25"
        flow = panel("new SUPPLY-A", "step 20", "step 11", "step 1", "step 6",
                     f"save {outage}", "inspect B", "inspect A", "step 22", "step 1",
                     f"save {arriving}", "step 1", "step 1", "step 1",
                     f"save {supply_complete}", "quit")
        require(all(row["ok"] for row in flow), f"supply recovery did not execute: {flow}")
        (opening, rail, last_rail_cargo, rail_arrived, stalled, _, peer, _,
         reopening, dispatched, _, en_route_a, en_route_b, recovered) = [
            row["status"] for row in flow[:14]
        ]
        def supply(row):
            require(row["scenario"] == "campaign-v1", "supply is not the shared campaign")
            return row["supply_recovery"]
        require(supply(opening)["route"] == "rail" and supply(opening)["iron_batches"] == 0
                and opening["peer_country"] == "B", "the variant must begin with the shared rail economy")
        require(supply(rail)["iron_batches"] > 0 and supply(rail)["smelter_receipts"] > 0
                and rail["carrier_cash"] > 0 and supply(rail)["road_freight_paid"] == 0,
                "the ordinary railway never carried real inputs to paid domestic sales")
        require(last_rail_cargo["date"] == "2000-02-01"
                and supply(last_rail_cargo)["route"] == "closed"
                and last_rail_cargo["in_transit_ore"] == 1
                and rail_arrived["in_transit_ore"] == 0
                and rail_arrived["supplier_cash"] == last_rail_cargo["supplier_cash"]
                and rail_arrived["carrier_cash"] == last_rail_cargo["carrier_cash"]
                and supply(rail_arrived)["iron_batches"] == supply(last_rail_cargo)["iron_batches"] + 1
                and supply(rail_arrived)["smelter_receipts"] == supply(last_rail_cargo)["smelter_receipts"] + 40,
                "rail closure must honor an already paid shipment without booking a new departure")
        require(supply(stalled)["route"] == "closed" and supply(stalled)["ore_stock"] == 0
                and stalled["in_transit_ore"] == 0 and supply(stalled)["artisan_cash"] >= 40
                and supply(stalled)["smelter_worker_cash"] > supply(rail)["smelter_worker_cash"],
                "the ore shortage must leave the funded workforce and payable orders intact")
        require(peer["country"] == "B" and not peer["can_act"] and supply(peer) == supply(stalled),
                "peer inspection must read the very same disruption")
        require(reopening["date"] == "2000-03-01" and supply(reopening)["route"] == "road"
                and reopening["supplier_cash"] == stalled["supplier_cash"]
                and supply(reopening)["iron_batches"] == supply(stalled)["iron_batches"]
                and supply(reopening)["smelter_receipts"] == supply(stalled)["smelter_receipts"],
                "ore purchases and paid iron production did not actually stop through the gap")
        for row in (dispatched, en_route_a, en_route_b):
            require(supply(row)["road_freight_paid"] > 0 and supply(row)["road_in_transit_ore"] > 0
                    and supply(row)["ore_stock"] == 0
                    and supply(row)["iron_batches"] == supply(stalled)["iron_batches"]
                    and supply(row)["smelter_receipts"] == supply(stalled)["smelter_receipts"],
                    "paid road cargo was available to the smelter before the three-day trip ended")
        require(dispatched["supplier_cash"] - reopening["supplier_cash"] == 10
                and supply(dispatched)["road_freight_paid"] == 19
                and supply(dispatched)["road_in_transit_ore"] == 1
                and dispatched["carrier_cash"] == reopening["carrier_cash"],
                "the new road's real cargo purchase and freight did not settle to the right wallets")
        require(recovered["date"] == "2000-03-05"
                and supply(recovered)["iron_batches"] == supply(stalled)["iron_batches"] + 1
                and supply(recovered)["smelter_receipts"] == supply(stalled)["smelter_receipts"] + 40
                and supply(recovered)["artisan_cash"] == supply(en_route_b)["artisan_cash"] + 45 - 40,
                "physically restored ore did not become smelted and paid output")
        supply_replay = panel(f"load CAMPAIGN-A {outage}", f"load SUPPLY-A {arriving}",
                              "step 3", f"save {supply_again}", "quit")
        require(not supply_replay[0]["ok"] and supply_replay[1]["status"] == dispatched
                and supply_replay[2]["status"] == recovered and supply_replay[3]["ok"]
                and supply_again.read_bytes() == supply_complete.read_bytes(),
                "supply-recovery save did not preserve the real delayed cargo exactly")

        # When rail has shut, tariff policy cannot change the old cargo or
        # open a road stashed in the future. It can pay or prevent new trade
        # once the detour raises the landed quote.
        recovery_cut = d / "tariff recovery cut.sav"
        recovery_transit = d / "tariff recovery transit.sav"
        recovery_final = d / "tariff recovery full.sav"
        recovery_replay = d / "tariff recovery replay.sav"
        initial = panel("new SUPPLY-A", "step 31", f"save {recovery_cut}", "quit")
        require(all(row["ok"] for row in initial), "could not save the recovery fork")
        cut = initial[1]["status"]
        require(cut.get("campaign_ore_tariff_allowed") and cut["in_transit_ore"] == 1,
                "A must be able to set the ore tariff during the rail cut")
        def recovery_policy(percent, transit_save, final_save):
            commands = (f"load SUPPLY-A {recovery_cut}", "inspect B", f"tariff {percent}",
                        "inspect A", f"tariff {percent}", "step 28", "step 1",
                        f"save {transit_save}", "step 3", f"save {final_save}", "quit")
            replies = panel(*commands)
            require(not replies[2]["ok"] and replies[2]["status"] == replies[1]["status"],
                    "B inspection incorrectly applied A's tariff")
            require(all(r["ok"] for i,r in enumerate(replies) if i != 2), replies)
            return [replies[i]["status"] for i in (4, 5, 6, 8)]
        low_day, low_open, low_cargo, low_made = recovery_policy(
            50, recovery_transit, recovery_final)
        high_day, high_open, high_cargo, high_made = recovery_policy(
            100, d / "high duty transit.sav", d / "high duty final.sav")
        require(low_day["supplier_cash"] == high_day["supplier_cash"] == cut["supplier_cash"]
                and low_day["paid_duty"] == high_day["paid_duty"] == 0
                and supply(low_day)["iron_batches"] == supply(high_day)["iron_batches"]
                == supply(cut)["iron_batches"] + 1,
                "a new tariff changed already paid rail cargo")
        require(low_open["date"] == high_open["date"] == "2000-03-01"
                and low_open["in_transit_ore"] == high_open["in_transit_ore"] == 0
                and low_open["supplier_cash"] == high_open["supplier_cash"] == cut["supplier_cash"],
                "a tariff reopened trade while both physical routes were closed")
        require(low_cargo["paid_duty"] == 5 and high_cargo["paid_duty"] == 0
                and low_cargo["treasury"] - high_cargo["treasury"] == 5
                and supply(low_cargo)["road_freight_paid"] == 19
                and supply(high_cargo)["road_freight_paid"] == 0
                and supply(low_cargo)["road_in_transit_ore"] == 1
                and supply(low_cargo)["iron_batches"] == supply(high_cargo)["iron_batches"]
                == supply(low_open)["iron_batches"],
                "new cargo should face the landed-cost gate, but not produce until arrival")
        require(supply(low_made)["iron_batches"] == supply(low_open)["iron_batches"] + 1
                and supply(low_made)["smelter_receipts"] == supply(low_open)["smelter_receipts"] + 40
                and supply(high_made)["iron_batches"] == supply(high_open)["iron_batches"],
                "the duty choice did not affect real shipments and production")
        # Lower the rate after deliberately missing the first road day,
        # exactly as the Tk button test does. Unused quota carries over.
        late = panel(f"load SUPPLY-A {recovery_cut}", "tariff 100", "step 29",
                     "tariff 50", "quit")
        require(all(row["ok"] for row in late), late)
        blocked, cut_rate = (row["status"] for row in late[2:4])
        require(supply(blocked)["road_in_transit_ore"] == 0 and blocked["paid_duty"] == 0
                and supply(cut_rate)["road_in_transit_ore"] == 2 and cut_rate["paid_duty"] == 10
                and supply(cut_rate)["iron_batches"] == supply(blocked)["iron_batches"],
                "lowering the rate after the first road day must use carried-over capacity")
        reload = panel(f"load SUPPLY-A {recovery_transit}", "step 3",
                       f"save {recovery_replay}", "quit")
        require(all(row["ok"] for row in reload) and reload[0]["status"] == low_cargo
                and reload[1]["status"] == low_made
                and recovery_replay.read_bytes() == recovery_final.read_bytes(),
                "loading an in-flight taxed cargo changed the saved world")

        timber_close = d / "timber month opening.sav"
        timber_final = d / "timber month close.sav"
        timber_replay = d / "timber month replay.sav"
        opening_months = ("new CAMPAIGN-A", "step 2", "public-build-budget WORKERS",
                          "public-build", "step 27", "step 29", "step 31", "step 30")
        late_timber = panel(*opening_months, *["step 1"] * 31, f"save {timber_close}",
                            *["step 1"] * 30, f"save {timber_final}", "quit")
        require(all(row["ok"] for row in late_timber),
                f"ordinary timber campaign failed {[(i, r.get('error')) for i, r in enumerate(late_timber) if not r['ok']][:3]}")
        may_close_index = len(opening_months)-1+31
        june_close_index = may_close_index+1+30
        may_open, june_open, july_open = (
            late_timber[i]["status"] for i in (len(opening_months)-1, may_close_index, june_close_index))
        require(all(row["status"]["supply_chain"][key] == 0
                    for row in late_timber[len(opening_months)-1:june_close_index+1]
                    for key in ("logger_wage_arrears", "mill_wage_arrears",
                                "workshop_wage_arrears", "timber_private_loans")),
                "the chain must not rely on new credit or a missed working-day payroll")
        require([row["date"] for row in (may_open, june_open, july_open)] ==
                ["2000-05-01", "2000-06-01", "2000-07-01"],
                "timber continuation must cover two complete later months")
        for earlier, later in ((may_open, june_open), (june_open, july_open)):
            b, a = earlier["supply_chain"], later["supply_chain"]
            def gain(field):
                return a[field] - b[field]
            require(gain("household_fittings_bought") >= 4,
                    "after starter inventories are gone, each full late month must have paid fittings sales")
            # A 31 gross wage costs each firm 31 and pays each worker 28 after tax.
            require(gain("logs_harvested") == 8 and gain("logger_receipts") == 32
                    and gain("logger_worker_cash") == gain("mill_worker_cash") == 28
                    and gain("wood_seller_cash") == 32 - 31,
                    "renewal and actual wood sales must support genuinely paid wood-industry wages")
            require(gain("mill_boards_produced") == gain("tools_batches") == 4
                    and gain("mill_wood_bought") == gain("toolworks_wood_bought") == 4
                    and gain("board_vendor_receipts") == 80
                    and gain("tools_sold") == 4,
                    "both real wood-production branches must replenish paid workshop inputs")
            require(gain("household_fittings_bought") == 4 and gain("fittings_sales_receipts") == 360
                    and gain("workshop_worker_cash") == 28
                    and gain("mill_cash") == 80 - 4 * 4 - 31
                    and gain("tool_buyer_cash") == 360 - 4 * 60 - 80 - 31,
                    "real purchases, paid workers and no prime-stock drawdown must reconcile")
        read_timber = panel(f"load CAMPAIGN-A {timber_close}", "step 30",
                            f"save {timber_replay}", "quit")
        require(all(row["ok"] for row in read_timber) and read_timber[0]["status"] == june_open
                and read_timber[1]["status"] == july_open
                and timber_replay.read_bytes() == timber_final.read_bytes(),
                "later timber and household cash must replay at an actual calendar boundary")

        tariff_open = d / "campaign ore booked.sav"
        tariff_pending = d / "campaign ore rate set.sav"
        tariff_done = d / "campaign paid ore duty.sav"
        tariff_replay = d / "campaign ore duty replay.sav"
        tariff_untouched = d / "campaign ore invalid attempts.sav"
        trade = panel("new CAMPAIGN-A", "step 1", f"save {tariff_open}", "tariff 20",
                      f"save {tariff_pending}", "inspect B", "tariff 0", "inspect A",
                      "tariff 101", "tariff -1", "step 1", f"save {tariff_done}", "quit")
        require(trade[3]["ok"], f"the common campaign must permit its own canonical ore tariff: {trade[3]}")
        require(all(row["ok"] == (i not in {6, 8, 9}) for i, row in enumerate(trade)),
                "tariff, save, bounds or read-only peer authority failed")
        base, loaded, changed, peer, charged = (trade[i]["status"] for i in (0, 1, 3, 5, 10))
        require(base["campaign_ore_tariff_allowed"] and base["tariff_ppm"] == base["paid_duty"] == 0
                and base["max_tariff_ppm"] == 1_000_000 and loaded["in_transit_ore"] == 2
                and loaded["supply_chain"]["iron_batches"] == 0 and loaded["supplier_cash"] == 20,
                "the initial rate, lawful maximum and already paid rail cargo must be visible")
        require(changed["tariff_ppm"] == 200_000 and changed["paid_duty"] == 0
                and changed["supply_chain"]["iron_batches"] == changed["supply_chain"]["ore_stock"] == 1
                and changed["in_transit_ore"] == 0
                and changed["supplier_cash"] == loaded["supplier_cash"]
                and changed["carrier_cash"] == loaded["carrier_cash"],
                "a rate change must not retroactively charge the two previously booked units")
        require(peer["country"] == "B" and not peer["can_act"]
                and "campaign_ore_tariff_allowed" not in peer and "paid_duty" not in peer
                and trade[6]["status"] == peer
                and all(trade[i]["status"] == changed for i in (7, 8, 9)),
                "read-only B or out-of-bounds percentages changed the game")
        controls = panel(f"load CAMPAIGN-A {tariff_open}", "tariff 0", "step 1", "quit")
        zero = controls[2]["status"]
        require(all(row["ok"] for row in controls) and controls[1]["status"]["paid_duty"] == 0
                and charged["date"] == zero["date"] and zero["paid_duty"] == 0
                and charged["paid_duty"] == 2
                and charged["treasury"] - zero["treasury"] == 2
                and charged["revenue"] - zero["revenue"] == 2
                and zero["supply_chain"]["smelter_cash"] - charged["supply_chain"]["smelter_cash"] == 2
                and charged["supplier_cash"] == zero["supplier_cash"] == loaded["supplier_cash"] + 10
                and charged["carrier_cash"] == zero["carrier_cash"] == loaded["carrier_cash"] + 2
                and charged["in_transit_ore"] == zero["in_transit_ore"] == 1
                and charged["supply_chain"]["iron_batches"] == zero["supply_chain"]["iron_batches"],
                "the canonical duty must settle on subsequent ore without altering the matched rail shipment")
        reloaded = panel(f"load CAMPAIGN-A {tariff_pending}", "inspect B", "tariff 0",
                         "inspect A", "tariff 101", "tariff -1", f"save {tariff_untouched}",
                         "step 1", f"save {tariff_replay}", "quit")
        require(all(row["ok"] == (i not in {2, 4, 5}) for i, row in enumerate(reloaded))
                and reloaded[0]["status"] == changed and reloaded[7]["status"] == charged
                and tariff_untouched.read_bytes() == tariff_pending.read_bytes()
                and tariff_replay.read_bytes() == tariff_done.read_bytes(),
                "invalid requests mutated the rate checkpoint, or paid duty did not replay exactly")
        restored_zero = panel(f"load CAMPAIGN-A {tariff_done}", "tariff 0", "quit")
        require(all(row["ok"] for row in restored_zero)
                and restored_zero[1]["status"]["tariff_ppm"] == 0
                and restored_zero[1]["status"]["paid_duty"] == 2,
                "returning to zero must not erase the duty already paid before the old parcel arrives")
        optional = panel("new STEEL-A", "tariff 20", "quit")
        require(optional[0]["ok"] and not optional[1]["ok"]
                and "campaign_ore_tariff_allowed" not in optional[0]["status"]
                and optional[1]["status"] == optional[0]["status"],
                "the new ordinary policy must not leak into an existing optional campaign")
        opening_order = panel("new CAMPAIGN-A", "tariff 100", "quit")
        at_max = opening_order[1]["status"]
        require(opening_order[1]["ok"] and at_max["tariff_ppm"] == 1_000_000
                and at_max["paid_duty"] == 20 and at_max["peer_debt"] == 100
                and at_max["in_transit_ore"] == 2,
                "the lawful maximum tariff must retain the authored B financing on the opening day")

        peace_a = d / "campaign peace A.sav"
        peace_b = d / "campaign peace B.sav"
        peace = panel("new CAMPAIGN-A", f"save {peace_a}", "inspect B", "status",
                      f"save {peace_b}", "inspect A", f"load CAMPAIGN-A {peace_b}", "quit")
        require(all(row["ok"] for row in peace) and all(
                    peace[i]["status"].get("wars") == [] for i in range(7)),
                "ordinary A and B must both publish an empty current conflict list in peacetime")
        require(peace[2]["status"]["country"] == "B"
                and not peace[2]["status"]["can_act"]
                and peace[2]["status"] == peace[3]["status"]
                and peace[0]["status"] == peace[5]["status"] == peace[6]["status"]
                and peace_a.read_bytes() == peace_b.read_bytes(),
                "viewing the peer's conflict summary must not change authority or saved world state")
        require("wars" not in optional[0]["status"],
                "the additive ordinary campaign view must not change optional campaign status")

        pact_baseline = d / "ore pact before proposal.sav"
        pact_proposed = d / "ore pact awaiting B.sav"
        pact_rejected = d / "ore pact rejected duplicate.sav"
        pact_active = d / "ore pact active.sav"
        pact_again = d / "ore pact replay.sav"
        pact_run = panel("new CAMPAIGN-A", "tariff 20", "step 28", f"save {pact_baseline}",
                         "ore-pact", f"save {pact_proposed}", "ore-pact", "inspect B",
                         "ore-pact", f"save {pact_rejected}", "inspect A", "step 1",
                         "step 1", f"save {pact_active}", "quit")
        require(pact_run[4]["ok"], f"the ordinary campaign could not offer the fixed ore treaty: {pact_run[4]}")
        require(all(row["ok"] == (i not in {6, 8}) for i, row in enumerate(pact_run)),
                "canonical ore agreement or its rejected controls did not run")
        before, proposed, inspection, ratified, active = (
            pact_run[i]["status"] for i in (2, 4, 7, 11, 12))
        def pact_status(row):
            return row["ore_trade_pact"]
        require(pact_status(before) == {
                    "state": "available", "can_propose": True,
                    "a_ratified": False, "b_ratified": False, "effective_date": None}
                and [row["date"] for row in (before, proposed, ratified, active)] ==
                    ["2000-01-30", "2000-01-31", "2000-02-01", "2000-02-02"],
                "the campaign must initially offer the agreement and cross the real calendar boundary")
        require(pact_status(proposed) == {
                    "state": "proposed", "can_propose": False,
                    "a_ratified": True, "b_ratified": False, "effective_date": None}
                and pact_status(inspection) == pact_status(proposed)
                and inspection["country"] == "B" and not inspection["can_act"]
                and pact_run[6]["status"] == pact_run[10]["status"] == proposed
                and pact_run[8]["status"] == inspection
                and pact_proposed.read_bytes() == pact_rejected.read_bytes(),
                "B must not be autostamped in A's proposal or mutable through read-only/duplicate commands")
        require(pact_status(ratified) == {
                    "state": "ratified", "can_propose": False,
                    "a_ratified": True, "b_ratified": True, "effective_date": "2000-02-01"}
                and pact_status(active) == dict(pact_status(ratified), state="active"),
                "B's own mandate must ratify before the first processed day of the effective month")
        no_pact = panel(f"load CAMPAIGN-A {pact_baseline}", "step 1", "step 1", "step 1", "quit")
        control_proposed, control_ratified, control_active = (no_pact[i]["status"] for i in (1, 2, 3))
        require(all(row["ok"] for row in no_pact)
                and pact_status(no_pact[0]["status"])["state"] == "available"
                and before["paid_duty"] == 58
                and proposed["paid_duty"] == control_proposed["paid_duty"] == 60
                and ratified["paid_duty"] == control_ratified["paid_duty"] == 62
                and ratified["in_transit_ore"] == 1 and ratified["supply_chain"]["ore_stock"] == 0,
                "a proposal, unprocessed first day of month or old rail cargo must not receive the exemption")
        require(active["tariff_ppm"] == control_active["tariff_ppm"] == 200_000
                and active["paid_duty"] == ratified["paid_duty"] == 62
                and control_active["paid_duty"] == 64
                and control_active["treasury"] - active["treasury"] == 2
                and control_active["revenue"] - active["revenue"] == 2
                and active["supply_chain"]["smelter_cash"] - control_active["supply_chain"]["smelter_cash"] == 2
                and active["supplier_cash"] == control_active["supplier_cash"] == ratified["supplier_cash"] + 10
                and active["carrier_cash"] == control_active["carrier_cash"] == ratified["carrier_cash"] + 2
                and active["in_transit_ore"] == control_active["in_transit_ore"] == 1
                and active["supply_chain"]["iron_batches"] ==
                    control_active["supply_chain"]["iron_batches"] == ratified["supply_chain"]["iron_batches"] + 1,
                "the active pact must exempt only a new paid B ore dispatch, with no rewrite of the domestic rate")
        replay_pact = panel(f"load CAMPAIGN-A {pact_proposed}", "step 1", "step 1",
                            f"save {pact_again}", "quit")
        require(all(row["ok"] for row in replay_pact)
                and [replay_pact[i]["status"] for i in range(3)] == [proposed, ratified, active]
                and pact_again.read_bytes() == pact_active.read_bytes(),
                "a snapshot between A's proposal and B's response must replay the same legal and cash outcomes")

        late_agreement = panel(f"load CAMPAIGN-A {pact_baseline}", "step 1", "ore-pact", "step 1", "quit")
        late_proposal, late_consent = (late_agreement[i]["status"] for i in (2, 3))
        require(all(row["ok"] for row in late_agreement)
                and late_proposal["date"] == "2000-02-01"
                and pact_status(late_proposal)["state"] == "proposed"
                and late_consent["date"] == "2000-02-02"
                and pact_status(late_consent)["state"] == "ratified"
                and pact_status(late_consent)["effective_date"] == "2000-03-01"
                and late_consent["paid_duty"] == 64,
                "a Jan31 proposal signed by B in February must not backdate February trade relief")
        only_a = panel("new CAMPAIGN-A", "inspect B", "ore-pact", "inspect A",
                       "ore-pact IRON", "new SUPPLY-A", "ore-pact", "quit")
        require(all(row["ok"] == (i not in {2, 4, 6}) for i, row in enumerate(only_a))
                and pact_status(only_a[1]["status"]) ==
                    dict(pact_status(only_a[0]["status"]), can_propose=False)
                and only_a[2]["status"] == only_a[1]["status"]
                and only_a[4]["status"] == only_a[0]["status"]
                and "ore_trade_pact" not in only_a[5]["status"]
                and only_a[6]["status"] == only_a[5]["status"],
                "the fixed ordinary pact must not leak to B, other goods or optional modes")

        check_shared_campaign_year(panel, d)

        steel_out = d / "steel order.sav"
        steel_done = d / "steel commissioned.sav"
        steel_replay = d / "steel commissioned replay.sav"
        steel_flow = panel("new STEEL-A", "step 1", "step 1", "public-build",
                           "public-build-budget WORKERS", "step 2", "public-build",
                           f"save {steel_out}", *["step 1"] * 5,
                           f"save {steel_done}", "quit")
        require(steel_flow[0]["ok"], f"steel trial launch failed: {steel_flow[0]}")
        opening = steel_flow[0]["status"]
        require(opening["scenario"] == "campaign-v1" and opening["peer_country"] == "B"
                and opening["public_construction"]["invoice"] == 52
                and opening["public_construction"]["treasury_reserve"] == 40
                and opening["public_construction"]["steel_purchase_cost"] == 48
                and opening["public_construction"]["contractor_steel"] == 0
                and all(opening["steel_chain"][key] == 0 for key in
                        ("coal_mined", "coal_stock", "mill_coal_stock", "mill_iron_stock",
                         "steel_produced", "steel_stock", "steel_receipts")),
                "no construction steel, processed material or coal may be granted at opening")
        require(not steel_flow[3]["ok"] and steel_flow[3]["status"] == steel_flow[2]["status"]
                and all(row["ok"] for i, row in enumerate(steel_flow) if i != 3),
                f"steel campaign improperly waived elected approval or rejected a paid step: {steel_flow}")
        paid_coal, paid_iron, mandate, queued = (steel_flow[i]["status"] for i in (1, 2, 4, 6))
        require(paid_coal["steel_chain"]["coal_mined"] == 1
                and paid_coal["steel_chain"]["coal_miner_cash"] == 1
                and paid_coal["steel_chain"]["coal_receipts"] == 4
                and paid_coal["steel_chain"]["mill_coal_stock"] == 1
                and paid_iron["steel_chain"]["mill_coal_stock"] == 1
                and paid_iron["steel_chain"]["mill_iron_stock"] == 1
                and paid_iron["supply_chain"]["smelter_receipts"] == 40
                and paid_iron["steel_chain"]["steel_produced"] == 0,
                "physical, paid coal and iron must precede any steel batch")
        require(mandate["public_construction"]["budget_approval"] == "approved"
                and mandate["public_construction"]["invoice_paid"] == 0
                and queued["public_construction"]["state"] == "queued"
                and queued["public_construction"]["commissioned_capacity"] == 0,
                "authority and an order are not payment or productive capacity")
        evidence = [steel_flow[i]["status"] for i in (1, 2, 4, 5, 6, 8, 9, 10, 11, 12)]
        first_steel = next((state for state in evidence if state["steel_chain"]["steel_produced"]), None)
        steel_transferred = next((state for state in evidence
                                if state["public_construction"]["contractor_steel"] == 2), None)
        paid = next((state for state in evidence if state["public_construction"]["state"] == "paid"), None)
        commissioned = steel_flow[12]["status"]
        require(first_steel and steel_transferred and paid
                and first_steel["date"] < steel_transferred["date"] < paid["date"] < commissioned["date"],
                "smelting, contractor purchase and paid commissioning must be real separate stages")
        work = first_steel["steel_chain"]
        require(work["steel_batches"] >= 1 and work["steel_produced"] == 2 * work["steel_batches"]
                and work["coal_mined"] >= 1 and work["coal_receipts"] >= 4
                and work["coal_miner_cash"] > 0 and work["mill_worker_cash"] > 0
                and work["mill_iron_used"] == work["mill_coal_used"] == work["steel_batches"]
                and first_steel["supply_chain"]["smelter_receipts"] >= 40,
                "steel must use bought coal and bought local pig iron, with real wages")
        require(steel_transferred["public_construction"]["supplier_receipts"] == 48
                and steel_transferred["public_construction"]["invoice_paid"] == 0
                and steel_transferred["steel_chain"]["steel_stock"] == 0
                and paid["public_construction"]["contractor_steel"] == 0
                and paid["steel_chain"]["builder_worker_cash"] ==
                    steel_transferred["steel_chain"]["builder_worker_cash"] + 1
                and paid["public_construction"]["invoice_paid"] == 52
                and paid["public_construction"]["contractor_receipts"] == 52
                and paid["public_construction"]["commissioned_capacity"] == 0
                and paid["treasury"] >= 40 and commissioned["public_construction"]["commissioned_capacity"] == 31,
                "actual construction must consume bought steel and pay the invoice before commission")
        no_order = panel("new STEEL-A", "step 2", "public-build-budget WORKERS", "step 5", "quit")[3]["status"]
        require(no_order["date"] == paid["date"] and no_order["treasury"] - paid["treasury"] == 52
                and no_order["expenditure"] == paid["expenditure"]
                and no_order["public_construction"]["invoice_paid"] == 0,
                "the treasury must really pay the invoice without recording it twice")
        resume_work = panel(f"load CAMPAIGN-A {steel_out}", f"load STEEL-A {steel_out}",
                            "step 5", f"save {steel_replay}", "quit")
        require(not resume_work[0]["ok"] and resume_work[1]["status"] == queued
                and resume_work[2]["status"] == commissioned and resume_work[3]["ok"]
                and steel_replay.read_bytes() == steel_done.read_bytes(),
                "the ordered steel project did not resume through identical paid commission")

        cap_waiting = d / "campaign spending pending.vic25"
        cap_applied = d / "campaign spending after.vic25"
        cap_again = d / "campaign spending replay.vic25"
        schedule = panel("new CAMPAIGN-A", "spending-cap 1 WORKERS", "step 2",
                         "spending-cap 1 OTHER", "spending-cap 3 WORKERS",
                         "spending-cap 1 WORKERS", "spending-cap 0 WORKERS", "inspect B",
                         "spending-cap 0 WORKERS", "inspect A", f"save {cap_waiting}",
                         "step 28", "step 1", f"save {cap_applied}", "quit")
        opening, unelected, elected, minority, excess, pending_cap, duplicate, peer, read_only = (
            row["status"] for row in schedule[:9])
        require([r["ok"] for r in schedule] ==
                [True, False, True, False, False, True, False, True, False, True,
                 True, True, True, True, True]
                and unelected == opening and minority == excess == elected
                and duplicate == pending_cap and read_only == peer
                and schedule[9]["status"] == pending_cap
                and not opening["campaign_spending_cap_allowed"]
                and elected["campaign_spending_cap_allowed"]
                and opening["campaign_spending_cap_max"] == 2
                and "campaign_spending_cap_allowed" not in peer
                and "civilian_spending_cap" not in peer,
                "unelected, minority, excess, duplicate or peer vote altered the campaign")
        require(pending_cap["date"] == "2000-01-04"
                and pending_cap["civilian_spending_cap"] is None
                and pending_cap["pending_civilian_spending_cap"] == 1
                and pending_cap["pending_civilian_spending_date"] == "2000-02-01"
                and not pending_cap["campaign_spending_cap_allowed"],
                "a valid majority did not schedule exactly one next-month recurring cap")
        unchanged = panel("new CAMPAIGN-A", "step 3", "step 28", "step 1", "quit")
        for key in ("treasury", "revenue", "expenditure", "public_program_paid"):
            require(pending_cap[key] == unchanged[1]["status"][key]
                    and schedule[11]["status"][key] == unchanged[2]["status"][key],
                    "a spending vote changed actual money before its effective date")
        zero = panel("new CAMPAIGN-A", "step 2", "spending-cap 0 WORKERS",
                     "step 28", "step 1", "public-build-budget WORKERS",
                     "public-build", "step 3", "quit")
        require(all(r["ok"] for r in zero), "zero cap or subsequent construction failed")
        outcomes = ((0, zero[3]["status"], zero[4]["status"]),
                    (1, schedule[11]["status"], schedule[12]["status"]),
                    (2, unchanged[2]["status"], unchanged[3]["status"]))
        for amount, before, after in outcomes:
            require(before["date"] == "2000-02-01" and after["date"] == "2000-02-02"
                    and after["civilian_spending_cap"] == (None if amount == 2 else amount)
                    and after["pending_civilian_spending_cap"] is None
                    and after["campaign_spending_cap_allowed"]
                    and after["public_program_paid"] - before["public_program_paid"] == amount
                    and after["expenditure"] - before["expenditure"] == amount
                    and after["treasury"] - before["treasury"] == 10 - amount,
                    "effective cap bypassed actual provider payment or the national treasury")
        for key in ("peer_treasury", "peer_revenue", "peer_debt", "peer_public_program_paid"):
            require(len({after[key] for _, _, after in outcomes}) == 1,
                    "A recurring cap altered B fiscal behavior at the same date")
        require(zero[7]["status"]["public_construction"]["invoice_paid"] == 20
                and zero[7]["status"]["public_construction"]["commissioned_capacity"] == 31
                and zero[7]["status"]["public_program_paid"] == zero[4]["status"]["public_program_paid"],
                "zero recurring cap must not block approved construction or restore recurring payments")
        resumed_cap = panel(f"load CAMPAIGN-A {cap_waiting}", "step 29",
                            f"save {cap_again}", "quit")
        require(all(r["ok"] for r in resumed_cap) and resumed_cap[0]["status"] == pending_cap
                and resumed_cap[1]["status"] == schedule[12]["status"]
                and cap_again.read_bytes() == cap_applied.read_bytes(),
                "pending elected program cap or physical ledger changed on replay")

        campaign_pending = d / "campaign-pending.vic25"
        campaign_inspected = d / "campaign-inspected.vic25"
        campaign_done = d / "campaign-done.vic25"
        campaign_replay = d / "campaign-replay.vic25"
        campaign = panel("new CAMPAIGN-A", "income-tax 13 WORKERS", "step 2",
                         "bill-introduce", "income-tax 13 OTHER", "step 26",
                         "income-tax 13 WORKERS", "step 1", f"save {campaign_pending}",
                         "inspect B", "bill-introduce", "income-tax 27 B-MAJORITY",
                         f"save {campaign_inspected}", "inspect A", "step 1",
                         "step 28", "step 1", f"save {campaign_done}", "quit")
        fresh = campaign[0]["status"]
        require(campaign[0]["ok"] and fresh["scenario"] == "campaign-v1" and
                fresh["player_country"] == "A" and fresh["country"] == "A" and
                not fresh["peer_is_player"] and fresh["peer_country"] == "B",
                "single common-world campaign is unavailable")
        require(not campaign[1]["ok"] and campaign[1]["status"] == fresh and
                not campaign[4]["ok"] and campaign[4]["status"] == campaign[3]["status"] and
                campaign[3]["status"]["law_bill"]["phase"] == "submitted",
                "campaign needs actual elections, an ordinary P2 bill and valid selected tax quorum")
        morning = campaign[7]["status"]
        require(morning["date"] == "2000-02-01" and morning["income_tax_ppm"] == 100000 and
                morning["law_bill"]["phase"] == "submitted" and
                morning["pending_income_tax_ppm"] == 130000 and
                morning["pending_income_tax_date"] == "2000-02-01" and
                morning["peer_pending_income_tax_ppm"] is None and morning["peer_debt"] == 100 and
                morning["peer_income_tax_ppm"] == 100000 and morning["in_transit_ore"] > 0 and
                0 < morning["delivered_ore"] + morning["in_transit_ore"] <= 2 and
                morning["supplier_cash"] > 0 and
                morning["carrier_cash"] > 0 and morning["public_program_paid"] > 0,
                "one campaign checkpoint needs pending elected tax, real paid freight and B's real pressure")
        inspect = campaign[9]["status"]
        require(inspect["country"] == "B" and inspect["player_country"] == "A" and
                not inspect["can_act"] and not inspect["campaign_tax_allowed"] and
                not campaign[10]["ok"] and not campaign[11]["ok"] and
                campaign[10]["status"] == campaign[11]["status"] == inspect and
                campaign_pending.read_bytes() == campaign_inspected.read_bytes() and
                campaign[13]["status"] == morning,
                "B inspection or a command issued while inspecting B changed authoritative state")
        feb = campaign[14]["status"]
        require(feb["date"] == "2000-02-02" and feb["income_tax_ppm"] == 130000 and
                feb["revenue"] - morning["revenue"] == 13 and
                feb["household_cash"] - morning["household_cash"] == 93 and
                feb["peer_pending_income_tax_ppm"] == 110000 and
                feb["peer_pending_income_tax_date"] == "2000-03-01" and
                feb["supply_chain"]["iron_batches"] > morning["supply_chain"]["iron_batches"],
                "ordinary resumed day needs actual arrival and a fresh independent B decision")
        mar_open = campaign[15]["status"]
        mar_closed = campaign[16]["status"]
        require(mar_open["date"] == "2000-03-01" and mar_closed["peer_income_tax_ppm"] == 110000 and
                mar_closed["peer_revenue"] - mar_open["peer_revenue"] == 11 and
                mar_closed["peer_household_cash"] - mar_open["peer_household_cash"] == 89,
                "B's own enacted tax did not reach its actual treasury and payroll")
        campaign_saved = panel(f"load CAMPAIGN-A {campaign_pending}", "step 1", "step 28",
                               "step 1", f"save {campaign_replay}", "quit")
        require(campaign_saved[0]["status"] == morning and campaign_saved[1]["status"] == feb and
                campaign_saved[3]["status"] == mar_closed and
                campaign_replay.read_bytes() == campaign_done.read_bytes(),
                "one loaded world lost a pending action, paid cargo or AI deterministic replay")

        require(not panel("new CAMPAIGN-B", "quit")[0]["ok"] and
                not panel(f"load LAW-A {campaign_pending}", "quit")[0]["ok"],
                "campaign cannot change player identity or load under an old trial")

        # One elected appropriation authorizes the same treasury to place
        # one ordinary order. It is not itself a contractor payment or work.
        approved_save = d / "campaign-construction-approved.vic25"
        finished_save = d / "campaign-construction-finished.vic25"
        replay_build = d / "campaign-construction-replayed.vic25"
        result = panel("new CAMPAIGN-A", "public-build-budget WORKERS", "step 2",
                       "public-build", "public-build-budget OTHER", "inspect B",
                       "public-build-budget WORKERS", "public-build", "inspect A",
                       "public-build-budget WORKERS", f"save {approved_save}",
                       "public-build-budget WORKERS", "public-build", "public-build",
                       "step 1", "step 1", "step 1", f"save {finished_save}", "quit")
        require(result[0]["ok"] and "public_construction" in result[0]["status"],
                "shared campaign has no real construction offer")
        require(not result[1]["ok"] and result[1]["status"] == result[0]["status"] and
                not result[3]["ok"] and not result[4]["ok"] and
                result[3]["status"] == result[4]["status"] == result[2]["status"],
                "unelected, unappropriated or minority construction changed the campaign")
        require("public_construction" not in result[5]["status"] and
                not result[6]["ok"] and not result[7]["ok"] and
                result[6]["status"] == result[7]["status"] == result[5]["status"],
                "B can see or spend A's construction appropriation")
        mandate = result[9]["status"]
        approved = mandate["public_construction"]
        require(result[9]["ok"] and approved["budget_approval"] == "approved" and
                approved["state"] == "available" and approved["invoice"] == 20 and
                approved["paid_work"] == approved["contractor_receipts"] == 0 and
                not result[11]["ok"] and result[11]["status"] == mandate,
                "appropriation must authorize exactly once without spending on construction")
        queued = result[12]["status"]
        material = result[14]["status"]["public_construction"]
        paid = result[15]["status"]
        completed = result[16]["status"]
        no_build = panel(f"load CAMPAIGN-A {approved_save}", "step 3", "quit")
        # A real cash outflow becomes an asset through D capitalization;
        # the native recurring-cost total must not count the invoice twice.
        require(result[12]["ok"] and queued["public_construction"]["state"] == "queued" and
                queued["public_construction"]["contractor_receipts"] == 0 and
                not result[13]["ok"] and result[13]["status"] == queued and
                material["state"] == "queued" and material["contractor_steel"] == 2 and
                material["supplier_receipts"] == 6 and material["invoice_paid"] == 0 and
                paid["date"] == no_build[1]["status"]["date"] and
                paid["public_construction"]["state"] == "paid" and
                paid["public_construction"]["paid_work"] == 1 and
                paid["public_construction"]["contractor_receipts"] == 20 and
                paid["public_construction"]["invoice_paid"] == 20 and
                paid["public_construction"]["contractor_steel"] == 0 and
                paid["public_construction"]["supplier_receipts"] == 6 and
                no_build[1]["status"]["treasury"] - paid["treasury"] == 20 and
                paid["expenditure"] == no_build[1]["status"]["expenditure"] and
                completed["public_construction"]["state"] == "commissioned" and
                completed["public_construction"]["commissioned_capacity"] == 31,
                "real same-treasury invoice, steel purchase, labor or commissioning failed")
        resumed_build = panel(f"load CAMPAIGN-A {approved_save}", "public-build",
                              "step 3", f"save {replay_build}", "quit")
        require(resumed_build[0]["status"] == mandate and resumed_build[1]["status"] == queued and
                resumed_build[2]["status"] == completed and
                replay_build.read_bytes() == finished_save.read_bytes(),
                "appropriation/order/payment state failed deterministic saved replay")

        # The commissioned project is not a product spawn. Follow paid
        # B freight, actual A smelting, local purchases and ordinary work.
        supply_checkpoint = d / "campaign-operating-chain.vic25"
        supply_completed = d / "campaign-operating-end.vic25"
        supply_replay = d / "campaign-operating-replay.vic25"
        timeline = panel("new CAMPAIGN-A", "step 1", "step 1",
                         "public-build-budget WORKERS", "public-build",
                         f"save {supply_checkpoint}", *["step 1"] * 18,
                         f"save {supply_completed}", "quit")
        require(all(row["ok"] for row in timeline), "ordinary campaign chain threw during a day")
        supply_start, transit = (row["status"] for row in timeline[:2])
        require("supply_chain" in supply_start, "shared campaign does not expose a real supply chain")
        initial = supply_start["supply_chain"]
        en_route = transit["supply_chain"]
        require(initial.get("logs_harvested") == 0 and initial["wood_seller_stock"] == 0 and
                initial.get("mill_boards_produced") == 0 and
                initial.get("logger_receipts") == 0,
                "new campaign did not start a genuine unharvested native timber chain")
        require(initial.get("board_vendor_stock") == 1 and
                initial.get("workshop_board_stock") == 1 and
                initial.get("board_vendor_receipts") == 0,
                "campaign has no independent seller with exactly one physical board")
        require(initial.get("household_fittings_bought") == 0 and
                initial.get("fittings_sales_receipts") == 0 and
                supply_start["household_cash"] == 0,
                "campaign has no fitting demand from an initially cashless wage household")
        require(initial.get("tool_buyer_cash", 0) > 0 and
                initial["tools_sold"] == initial["tool_buyer_batches"] ==
                initial["tool_buyer_tools_stock"] == initial["tool_buyer_output_stock"] == 0,
                "campaign has no independently funded domestic tool buyer")
        require(initial["ore_stock"] == initial["iron_batches"] == initial["tools_stock"] == 0 and
                transit["in_transit_ore"] > 0 and en_route["ore_stock"] == en_route["iron_batches"] == 0,
                "smelter used ore before the first paid cargo physically arrived")

        days = [row["status"] for row in timeline[2:-2]]
        first_iron = next((row for row in days if row["supply_chain"]["iron_batches"] > 0), None)
        first_tool = next((row for row in days if row["supply_chain"]["tools_batches"] > 0), None)
        require(first_iron and first_tool and first_iron["date"] < first_tool["date"] and
                first_iron["supplier_cash"] > 0 and first_iron["carrier_cash"] > 0 and
                first_tool["public_construction"]["state"] == "commissioned" and
                first_tool["supply_chain"]["tools_stock"] + first_tool["supply_chain"]["tools_sold"] > 0 and
                first_tool["supply_chain"]["smelter_receipts"] > initial["smelter_receipts"] and
                first_tool["supply_chain"]["logger_receipts"] > initial["logger_receipts"] and
                first_tool["supply_chain"]["factory_worker_cash"] > 0,
                "paid trade, intermediate iron and staffed public tools operation were not connected")
        require(all(row["supply_chain"]["tools_stock"] == row["supply_chain"]["factory_worker_cash"] == 0
                    for row in days if row["public_construction"]["state"] != "commissioned"),
                "tools or operating wages appeared before actual commissioning")
        later = days[-1]["supply_chain"]
        require(all(row["supply_chain"]["ore_stock"] + row["in_transit_ore"] <= 2
                    for row in (supply_start, transit, *days)) and later["iron_batches"] >= 21,
                "the ore route must replenish a bounded physical buffer without stalling smelting")
        unbuilt = panel("new CAMPAIGN-A", "step 22", "quit")[1]["status"]
        unbuilt_chain = unbuilt["supply_chain"]
        require(unbuilt["date"] == days[-1]["date"] and
                unbuilt_chain["iron_batches"] > 0 and
                unbuilt_chain["tools_stock"] == unbuilt_chain["factory_worker_cash"] == 0 and
                unbuilt_chain["smelter_receipts"] == initial["smelter_receipts"] and
                unbuilt_chain["toolworks_wood_bought"] == 0 and
                unbuilt_chain["household_fittings_bought"] == 0 and
                unbuilt_chain["tools_waiting_for"] == "construction",
                "without commissioning the other industries cannot replace tool production")
        tool_sale = next((row for row in days if row["supply_chain"]["tools_sold"]), None)
        downstream = next((row for row in days if row["supply_chain"]["tool_buyer_batches"]), None)
        before_tool_sale = days[days.index(tool_sale) - 1] if tool_sale in days[1:] else None
        require(tool_sale and downstream and before_tool_sale and
                first_tool["date"] <= tool_sale["date"] < downstream["date"] and
                tool_sale["supply_chain"]["tool_buyer_tools_stock"] == 1 and
                tool_sale["supply_chain"]["tool_buyer_output_stock"] == 0 and
                downstream["supply_chain"]["tool_buyer_output_stock"] == 0 and
                # The first tool contributes exactly 60 in addition to
                # the same ordinary 10 income tax; aggregate later revenue
                # can also include native raw wood resale by the treasury.
                tool_sale["revenue"] - before_tool_sale["revenue"] == 70 and
                days[-1]["revenue"] - unbuilt["revenue"] >= 60 * later["tools_sold"],
                "domestic shop did not pay 60 to the public maker for each actual tool")
        observed = downstream["supply_chain"]
        require(tool_sale["supply_chain"]["household_fittings_bought"] == 0 and
                tool_sale["household_cash"] > 0 and
                observed["household_fittings_bought"] == 1 and
                observed["fittings_sales_receipts"] == 90 and
                downstream["household_cash"] == tool_sale["household_cash"] and
                later["household_fittings_bought"] >= 3 and
                later["fittings_sales_receipts"] == 90 * later["household_fittings_bought"] and
                unbuilt["household_cash"] - days[-1]["household_cash"] == later["fittings_sales_receipts"],
                "harvested wood and milled boards did not enable an additional wage-funded sale")
        for row in days:
            chain = row["supply_chain"]
            require(chain["logs_harvested"] == chain["wood_seller_stock"] +
                    chain["mill_wood_bought"] + chain["toolworks_wood_bought"] and
                    chain["logger_receipts"] ==
                    chain["wood_price"] * (chain["mill_wood_bought"] + chain["toolworks_wood_bought"]) and
                    chain["mill_boards_produced"] + initial["board_vendor_stock"] +
                    initial["workshop_board_stock"] ==
                    chain["board_vendor_stock"] + chain["workshop_board_stock"] +
                    chain["tool_buyer_batches"] and
                    chain["board_vendor_receipts"] == 20 * (
                        chain["tool_buyer_batches"] + chain["workshop_board_stock"] -
                        initial["workshop_board_stock"]) and
                    chain["tools_sold"] == chain["tool_buyer_tools_stock"] + chain["tool_buyer_batches"] and
                    chain["tools_batches"] == chain["tools_stock"] + chain["tools_sold"],
                    "funded transfers and production did not conserve timber, boards and tools")
            ore_owned = chain["ore_stock"] + row["in_transit_ore"]
            ore_bought = ore_owned + chain["iron_batches"]
            require(ore_owned <= 2 and row["supplier_cash"] == 10 * ore_bought and
                    row["carrier_cash"] == 2 * ore_bought,
                    "paid ore must be in transit, held or used by the real smelter")
        require(later["mill_boards_produced"] >= 4 and later["household_fittings_bought"] >= 6,
                "preventing the excess purchase must free real boards and additional paid fittings")
        require(later["logger_worker_cash"] > 0 and later["mill_worker_cash"] > 0 and
                later["mill_wood_bought"] >= later["mill_boards_produced"] > 0 and
                later["toolworks_wood_bought"] >= later["tools_batches"] >= 3 and
                later["board_vendor_receipts"] >= 40 and
                later["tool_buyer_batches"] >= later["household_fittings_bought"] and
                later["tool_buyer_cash"] == initial["tool_buyer_cash"] +
                later["fittings_sales_receipts"] - 60 * later["tools_sold"] -
                later["board_vendor_receipts"] - (days[-1]["commit"] - supply_start["commit"]),
                "both staffed production routes must buy real harvests and support finished sales")

        restarted = panel(f"load CAMPAIGN-A {supply_checkpoint}", "inspect B", "inspect A",
                          "step 18", f"save {supply_replay}", "quit")
        require(all(row["ok"] for row in restarted) and
                "supply_chain" not in restarted[1]["status"] and
                restarted[0]["status"] == restarted[2]["status"] == timeline[5]["status"] and
                restarted[3]["status"] == days[-1] and
                supply_replay.read_bytes() == supply_completed.read_bytes(),
                "active trade/industry and the shortage did not resume identically after saving")
        # Once the mill reaches its finished-stock target, two full idle
        # months must not spend any more on this standing import.
        quiet = panel("new CAMPAIGN-A", "step 60", "step 31", "step 30", "quit")
        march, april, may = (row["status"] for row in quiet[1:4])
        require(all(row["ok"] for row in quiet) and
                [row["date"] for row in (march, april, may)] ==
                    ["2000-03-01", "2000-04-01", "2000-05-01"] and
                march["supply_chain"]["iron_batches"] >= 32 and
                all(row["supplier_cash"] == march["supplier_cash"] and
                    row["carrier_cash"] == march["carrier_cash"] and
                    row["supply_chain"]["iron_batches"] == march["supply_chain"]["iron_batches"] and
                    row["supply_chain"]["ore_stock"] == 2 and row["in_transit_ore"] == 0
                    for row in (march, april, may)),
                "an idle, fully supplied smelter must not pay for further ore or trips")
        mislabeled_campaign = d / "campaign-wrong-dataset.vic25"
        mislabeled_campaign.write_bytes(native_save_with_origin(
            supply_checkpoint.read_bytes(), b"panel:campaign-procurement-v2",
            old_origin=b"panel:campaign-ore-pact-v7"))
        mismatch = panel(f"load CAMPAIGN-A {mislabeled_campaign}", "quit")
        require(not mismatch[0]["ok"],
                "a current snapshot with only its outer origin changed was resumed under old rules")
        purchased_checkpoint = d / "campaign-tool-purchased.vic25"
        until_tool_sale = tool_sale["commit"] - timeline[5]["status"]["commit"]
        purchased = panel(f"load CAMPAIGN-A {supply_checkpoint}", f"step {until_tool_sale}",
                          f"save {purchased_checkpoint}", "quit")
        require(all(row["ok"] for row in purchased) and purchased[1]["status"] == tool_sale,
                "tool purchase needs to remain in the shop before any downstream output")
        retail_checkpoint = d / "campaign-fitting-sold.vic25"
        until_fitting = downstream["commit"] - tool_sale["commit"]
        after_purchase = panel(f"load CAMPAIGN-A {purchased_checkpoint}", f"step {until_fitting}",
                               f"save {retail_checkpoint}", "quit")
        require(all(row["ok"] for row in after_purchase) and
                after_purchase[0]["status"] == tool_sale and
                after_purchase[1]["status"] == downstream,
                "resuming a paid physical tool should consume it once without repeating payment")
        retail_replayed = d / "campaign-fitting-replayed.vic25"
        until_end = days[-1]["commit"] - downstream["commit"]
        resumed_retail = panel(f"load CAMPAIGN-A {retail_checkpoint}", f"step {until_end}",
                               f"save {retail_replayed}", "quit")
        require(all(row["ok"] for row in resumed_retail) and
                resumed_retail[0]["status"] == downstream and
                resumed_retail[1]["status"] == days[-1] and
                retail_replayed.read_bytes() == supply_completed.read_bytes(),
                "resuming after household consumption must not repeat the fitting sale")

        campaign_reviews = []
        def campaign_law(*tail):
            return panel(f"load CAMPAIGN-A {campaign_done}",
                         *(f"step {n}" for n in campaign_reviews), *tail, "quit")
        for _ in range(12):
            waiting_vote = campaign_law()[-2]["status"]
            if waiting_vote["law_bill"]["vote_ready"]:
                break
            review = waiting_vote["law_bill"]["next_review"]
            require(review, "the campaign wage bill was not reviewed natively")
            campaign_reviews.append((civil_date.fromisoformat(review) -
                                     civil_date.fromisoformat(waiting_vote["date"])).days+1)
        else:
            raise AssertionError("shared campaign's actual wage bill never became vote-ready")
        refused, voted, pending_wage, active_wage = campaign_law("bill-approve OTHER",
            "bill-approve WORKERS", "bill-promulgate", "step 1")[-5:-1]
        require(not refused["ok"] and refused["status"] == waiting_vote and voted["ok"] and
                pending_wage["status"]["law_bill"]["effective_date"] == pending_wage["status"]["date"] and
                pending_wage["status"]["minimum_monthly_contract_wage"] == 0 and
                active_wage["status"]["law_bill"]["phase"] == "effective" and
                active_wage["status"]["minimum_monthly_contract_wage"] == 62 and
                active_wage["status"]["workers"][0]["contract_wage"] == 3100 and
                active_wage["status"]["peer_is_player"] is False and
                active_wage["status"]["supply_chain"]["iron_batches"] > morning["supply_chain"]["iron_batches"],
                "the shared world did not enact an actual voted ordinary wage statute")

        replies = panel("status", "new A", "status", "tariff 21",
                        "tariff 10", "step 30", f"save {panel_save}",
                        f"load B {panel_save}", f"load A {corrupt}",
                        f"save {panel_save}", "step 61", f"save {panel_final}", "quit")
        require(replies[0] == {"ok": True, "status": None}, "empty panel status")
        opening = replies[1]["status"]
        require(opening["country"] == "A" and opening["date"] == "2000-01-01"
                and opening["treasury"] == 100 and opening["revenue"] == 0
                and opening["expenditure"] == 0 and opening["debt"] == 0
                and opening["max_tariff_ppm"] == 200000 and opening["law"] == "TRIAL-CUSTOMS-A"
                and opening["ore_price"] == 30 and opening["wars"] == [],
                f"unexpected opening panel projection: {opening}")
        require(replies[2] == replies[1] and not replies[3]["ok"]
                and replies[3]["status"] == opening, "status or rejected tariff advanced")
        split = replies[5]["status"]
        require(replies[6]["ok"] and replies[6]["status"] == split,
                f"Unicode checkpoint save failed: {replies[6]}")
        require(replies[11]["ok"], f"final checkpoint save failed: {replies[11]}")
        require(all(not r["ok"] and r["status"] == split and r["error"]
                    for r in replies[7:10]), "failed load or save replaced live state")
        finish = replies[10]["status"]
        require(finish["date"] == "2000-04-02" and finish["treasury"] == 194
                and finish["revenue"] == finish["paid_duty"] == 94
                and finish["delivered_ore"] == 93
                and finish["tariff_ppm"] == 100000 and finish["in_transit_ore"] > 0
                and finish["commit"] > opening["commit"],
                f"unexpected final panel projection: {finish}")
        require(panel_save.read_bytes() == a_split.read_bytes()
                and panel_final.read_bytes() == a_full.read_bytes(),
                "panel and CLI native save bytes differ")
        resumed = panel(f"load A {panel_save}", "step 61", "quit")
        require(resumed[0]["status"] == split and resumed[1]["status"] == finish,
                "panel resume differs from uninterrupted native simulation")
        require(panel("new B", "quit")[0]["status"]["max_tariff_ppm"] == 400000,
                "panel second country does not get its own statute")
        industry_initial = d / "industry opening.sav"
        industry_full = d / "industry final.sav"
        industry_replayed = d / "industry replayed.sav"
        rows = panel("new TUT", "tariff 10", f"load TUT {panel_save}",
                     f"load TUT {start}", f"save {industry_initial}", "step 1",
                     "step 3", "step 1", f"save {industry_full}", "quit")
        def industry_values(status):
            require(status["scenario"] == "industry-v1" and status["country"] == "TUT"
                    and status["ore_per_batch"] == 1, f"wrong industry identity: {status}")
            return tuple(status[key] for key in (
                "ore_stock", "food_stock", "production_batches", "treasury",
                "expenditure", "public_works_cash", "ore_insufficient"))
        require(rows[0]["ok"], f"industry launch failed: {rows[0]}")
        initial = rows[0]["status"]
        require(initial["date"] == "2000-01-01" and industry_values(initial)
                == (8, 4, 0, 100, 0, 0, False), f"unexpected industry opening: {initial}")
        require(all(not row["ok"] and row["status"] == initial for row in rows[1:4]),
                "industry tariff or foreign checkpoint changed the live session")
        require(rows[4]["ok"] and rows[8]["ok"], "industry save failed")
        expected = [(6, 8, 2, 98, 2, 2, False), (0, 20, 8, 98, 2, 2, True),
                    (0, 20, 8, 98, 2, 2, True)]
        for idx, date, values in zip((5, 6, 7), ("2000-01-02", "2000-01-05", "2000-01-06"), expected):
            require(rows[idx]["ok"] and rows[idx]["status"]["date"] == date
                    and industry_values(rows[idx]["status"]) == values,
                    f"unexpected causal industry trace: {rows[idx]}")
        replay = panel(f"load TUT {industry_initial}", "step 5",
                       f"save {industry_replayed}", "quit")
        require(replay[0]["ok"] and replay[0]["status"] == initial
                and replay[1]["status"] == rows[7]["status"]
                and replay[2]["ok"] and industry_full.read_bytes() == industry_replayed.read_bytes(),
                "industry did not restore native policies and replay exactly")
        forged_industry = d / "forged industry origin.sav"
        forged_industry.write_bytes(native_save_with_origin(
            start.read_bytes(), b"panel:industry-v1:TUT"))
        forged_reply = panel("new TUT", f"load TUT {forged_industry}", "quit")
        require(not forged_reply[1]["ok"] and forged_reply[1]["status"] == initial,
                "industry accepted a forged outer-only scenario ID")
        cross = panel("new A", f"load A {industry_initial}", "quit")
        require(not cross[1]["ok"] and cross[1]["status"] == cross[0]["status"],
                "tariff trial loaded the industry checkpoint")
        run("", "--tutorial", "market-v1", "--resume", industry_initial, success=False)
    print("Native terminal tutorial: launch, real purchase, rollback and exact replay PASS")


if __name__ == "__main__":
    main()
