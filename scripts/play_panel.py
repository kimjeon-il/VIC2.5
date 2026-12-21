"""Native VIC2.5 trial and historical preview panel; requires Python/Tk."""
from datetime import date
import json
from pathlib import Path
from queue import Empty, Queue
import re
import subprocess
import sys
from threading import Thread
from time import monotonic
import tkinter as tk
from tkinter import filedialog, ttk


class NativeEngine:
    """Run one local, line-oriented child process without blocking Tk."""
    def __init__(self, executable):
        self.process = subprocess.Popen(
            [str(Path(executable).resolve()), "--panel-stdio"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            text=True, encoding="utf-8", bufsize=1,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        self.commands = Queue()
        self.replies = Queue()
        Thread(target=self._exchange, daemon=True).start()

    def _exchange(self):
        try:
            while True:
                command = self.commands.get()
                self.process.stdin.write(command + "\n")
                self.process.stdin.flush()
                line = self.process.stdout.readline()
                if not line:
                    raise EOFError("the native engine exited without a reply")
                self.replies.put((command, json.loads(line), None))
                if command == "quit":
                    return
        except (OSError, ValueError, EOFError) as exc:
            self.replies.put((None, None, str(exc)))
        finally:
            try:
                self.process.stdin.close()
            except OSError:
                pass  # The child may already have closed its input.
            self.process.stdout.close()


class PlayPanel:
    FACTORY = "공장 시범판"
    BUDGETS = {"A 예산 시범판": "BUDGET-A", "B 예산 시범판": "BUDGET-B"}
    LEGISLATURE = "A 입법 시범판"
    EDUCATION = "A 교육 시범판"
    CAMPAIGN = "A 공동 캠페인"
    EXPANSION = "A 민간 증설 시범판"
    SUPPLY = "A 공급망 복구 시범판"
    STAPLES = "A 가계 소비 시범판"
    ECONOMY = "A 산업·가계·재정"
    LEGACY = "A 상세 경제 (구형)"
    STEEL = "A 철강·건설 시범판"
    HISTORY = "역사 지리 미리보기"
    TAX_LEVELS = {"매우 낮음": "very_low", "낮음": "low", "보통": "medium",
                  "높음": "high", "매우 높음": "very_high"}

    TAX_GOODS = {"power": "전력", "food": "가공식품", "fiber": "직물 원료", "tools": "공구", "grain": "곡물", "fish": "생선", "fabric": "직물", "wood": "목재",
                 "groceries": "식료품", "clothes": "의류", "furniture": "가구", "paper": "종이",
                 "services": "서비스", "transportation": "운송", "electricity": "전기",
                 "oil": "석유", "meat": "육류", "fruit": "과일", "coal": "석탄"}

    TAX_LAWS = {
        "law_consumption_based_taxation": "소비세 중심",
        "law_land_based_taxation": "토지세 중심",
        "law_per_capita_based_taxation": "인두세 중심",
        "law_proportional_taxation": "비례과세",
        "law_graduated_taxation": "누진과세",
    }

    @classmethod
    def _protocol_tag(cls, choice):
        if choice == cls.LEGISLATURE:
            return "LAW-A"
        if choice == cls.EDUCATION:
            return "EDU-A"
        if choice == cls.CAMPAIGN:
            return "CAMPAIGN-A"
        if choice == cls.LEGACY:
            return "DETAILED-A"
        if choice == cls.ECONOMY:
            return "ECONOMY-A"
        if choice == cls.STAPLES:
            return "STAPLES-A"
        if choice == cls.STEEL:
            return "STEEL-A"
        if choice == cls.SUPPLY:
            return "SUPPLY-A"
        if choice == cls.EXPANSION:
            return "EXPANSION-A"
        return "TUT" if choice == cls.FACTORY else cls.BUDGETS.get(choice, choice)

    def __init__(self, root, executable):
        self.root = root
        self.current = None
        self.busy = False
        self.closing = False
        self.disconnected = False
        self.country = tk.StringVar(root, self.ECONOMY)
        self.tariff = tk.StringVar(root, "0")
        self.tax = tk.StringVar(root, "0")
        self.tax_level = tk.StringVar(root, "")
        self.consumption_good = tk.StringVar(root, "")
        self.spending = tk.StringVar(root, "0")
        self.law_party = tk.StringVar(root, "")
        self.heading = tk.StringVar(root, "열린 시범 시나리오 없음")
        self.budget = tk.StringVar(root, "국가를 선택하고 시나리오를 시작하세요.")
        self.policy = tk.StringVar(root, "법률·관세·세금 정보 없음")
        self.market = tk.StringVar(root, "시장 정보 없음")
        self.diplomacy = tk.StringVar(root, "외교 정보 없음")
        self.notice = tk.StringVar(root, "국가 또는 공장 시범판을 선택한 뒤 시작하거나 저장본을 불러오세요.")
        root.title("VIC2.5 | 시범판")
        root.geometry("740x520")
        root.minsize(540, 440)
        root.columnconfigure(0, weight=1)
        root.rowconfigure(0, weight=1)

        frame = ttk.Frame(root, padding=(18, 14))
        frame.grid(sticky="nsew")
        frame.columnconfigure(0, weight=1)
        ttk.Label(frame, text="VIC2.5 시범판",
                  font=("TkDefaultFont", 16, "bold")).grid(row=0, sticky="w")
        ttk.Label(frame, text="시범판 또는 역사 지리 미리보기 · 지도 화면 없음").grid(row=1, sticky="w")
        setup = ttk.Frame(frame, padding=(0, 10))
        setup.grid(row=2, sticky="ew")
        ttk.Label(setup, text="시작·불러올 국가/시나리오:").grid(row=0, column=0, padx=(0, 6))
        choices = ("A", "B", self.FACTORY, *self.BUDGETS, self.LEGISLATURE,
                   self.EDUCATION, self.CAMPAIGN, self.EXPANSION, self.SUPPLY, self.STAPLES, self.ECONOMY, self.STEEL, self.HISTORY, self.LEGACY)
        self.selector = ttk.Combobox(setup, textvariable=self.country, values=choices,
                                     width=16, state="readonly")
        self.selector.grid(row=0, column=1, padx=(0, 8))
        self.new_button = ttk.Button(setup, text="새로 시작", command=self.new)
        self.load_button = ttk.Button(setup, text="불러오기…", command=self.load)
        self.save_button = ttk.Button(setup, text="다른 이름으로 저장…", command=self.save)
        for column, button in enumerate((self.new_button, self.load_button, self.save_button), 2):
            button.grid(row=0, column=column, padx=(0, 5))
        self.politics_window = None
        self.politics_button = ttk.Button(setup, text="정치·내각", command=self.show_politics)
        self.politics_button.grid(row=0, column=5, padx=(4, 0))
        self.history_label = ttk.Label(setup, text="미리 볼 국가:")
        self.history_label.grid(row=1, column=0, sticky="w", pady=(6, 0))
        self.history_choice = ttk.Combobox(setup, width=16, state="readonly")
        self.history_choice.grid(row=1, column=1, sticky="w", pady=(6, 0))
        self.history_choice.bind("<<ComboboxSelected>>", lambda event:
                                 self._send("choose-country " + self.history_choice.get()))
        ttk.Label(frame, textvariable=self.heading, font=("TkDefaultFont", 11, "bold")
                  ).grid(row=3, sticky="w")
        details = ttk.Frame(frame)
        details.grid(row=4, sticky="nsew")
        details.columnconfigure((0, 1), weight=1, uniform="card")
        details.rowconfigure((0, 1), weight=1)
        frame.rowconfigure(4, weight=1)
        self.cards = []
        for i, (name, value) in enumerate((
            ("재정", self.budget), ("법률·관세·세금", self.policy),
            ("광석 시장", self.market), ("외교", self.diplomacy),
        )):
            card = ttk.LabelFrame(details, text=name, padding=(10, 6))
            self.cards.append(card)
            card.grid(row=i//2, column=i%2, sticky="nsew", padx=(0, 6), pady=4)
            label = ttk.Label(card, textvariable=value, justify="left")
            label.pack(fill="both", expand=True, anchor="nw")
            card.bind("<Configure>", lambda event, label=label:
                      label.configure(wraplength=max(100, event.width - 25)))

        actions = ttk.Frame(frame, padding=(0, 8))
        actions.grid(row=5, sticky="ew")
        self.step_button = ttk.Button(actions, text="하루 진행", command=self.step)
        self.step_button.grid(row=0, column=0, padx=(0, 12))
        self.week_button = ttk.Button(actions, text="7일 진행", command=lambda: self._send("step 7"))
        self.month_button = ttk.Button(actions, text="30일 진행", command=lambda: self._send("step 30"))
        self.economic_window = None
        self.national_button = ttk.Button(actions, text="경제 상세·정책", command=self.show_national)
        self.national_button.grid(row=0, column=3, sticky="w")
        self.society_window = None
        self.society_button = ttk.Button(actions, text="인구·사회", command=self.show_society)
        self.society_button.grid(row=0, column=4, padx=(4, 0), sticky="w")
        self.week_button.grid(row=0, column=1)
        self.month_button.grid(row=0, column=2)
        self.ore_pact_button = ttk.Button(actions, text="광석 면제 협정 제안", command=self.propose_ore_pact)
        self.ore_pact_button.grid(row=3, column=0, sticky="w", padx=(0, 8), pady=(4, 0))
        self.tariff_label = ttk.Label(actions, text="수입 관세율(%):")
        self.tariff_label.grid(row=0, column=1)
        self.tariff_entry = ttk.Entry(actions, textvariable=self.tariff, width=9)
        self.tariff_entry.grid(row=0, column=2, padx=5)
        self.tariff_button = ttk.Button(actions, text="관세 적용 후 하루 진행", command=self.set_tariff)
        self.tariff_button.grid(row=0, column=3)
        self.tariff_entry.bind("<Return>", lambda event: self.set_tariff())
        self.tax_label = ttk.Label(actions, text="소득세율(%):")
        self.tax_label.grid(row=1, column=1, pady=(4, 0))
        self.tax_entry = ttk.Entry(actions, textvariable=self.tax, width=9)
        self.tax_entry.grid(row=1, column=2, padx=5, pady=(4, 0))
        self.tax_level_choice = ttk.Combobox(actions, textvariable=self.tax_level,
            values=tuple(self.TAX_LEVELS), state="readonly", width=9)
        self.tax_level_choice.grid(row=1, column=2, padx=5, pady=(4, 0))
        self.tax_level_choice.grid_remove()
        self.tax_level_choice.bind("<Return>", lambda event: self.set_income_tax())
        self.tax_level_choice.bind("<<ComboboxSelected>>", lambda event: self._update_tax_level_preview())
        self.tax_level_preview = ttk.Label(actions)
        self.tax_level_preview.grid(row=4, column=1, columnspan=3, sticky="w", pady=(4, 0))
        self.tax_level_preview.grid_remove()
        self.tax_button = ttk.Button(actions, text="소득세 제출 후 하루 진행", command=self.set_income_tax)
        self.tax_button.grid(row=1, column=3, pady=(4, 0))
        self.tax_entry.bind("<Return>", lambda event: self.set_income_tax())
        self.consumption_box = ttk.Frame(actions)
        self.consumption_box.grid(row=5, column=0, columnspan=4, sticky="w", pady=(5, 0))
        self.consumption_box.grid_remove()
        ttk.Label(self.consumption_box, text="품목별 소비세:").grid(row=0, column=0)
        self.consumption_choice = ttk.Combobox(self.consumption_box, width=13,
            textvariable=self.consumption_good, state="readonly")
        self.consumption_choice.grid(row=0, column=1, padx=5)
        self.consumption_choice.bind("<<ComboboxSelected>>", lambda event: self._update_consumption_tax())
        self.consumption_choice.bind("<Return>", lambda event: self.set_consumption_tax())
        self.consumption_button = ttk.Button(self.consumption_box, command=self.set_consumption_tax)
        self.consumption_button.grid(row=0, column=2)
        self.consumption_preview = ttk.Label(self.consumption_box, wraplength=550, justify="left")
        self.consumption_preview.grid(row=1, column=0, columnspan=3, sticky="w", pady=(3, 0))
        self.government_wages = ttk.Frame(actions)
        self.government_wages.grid(row=6, column=0, columnspan=4, sticky="w", pady=(5, 0))
        ttk.Label(self.government_wages, text="공무원 급여:").grid(row=0, column=0)
        self.government_wage_choice = ttk.Combobox(self.government_wages, width=9,
            values=tuple(self.TAX_LEVELS), state="readonly")
        self.government_wage_choice.grid(row=0, column=1, padx=5)
        self.government_wage_choice.bind("<Return>", lambda event: self.set_government_wages())
        self.government_wage_button = ttk.Button(self.government_wages, text="급여 변경 후 하루 진행",
                                                 command=self.set_government_wages)
        self.government_wage_button.grid(row=0, column=2)
        self.government_wage_status = ttk.Label(self.government_wages)
        self.government_wage_status.grid(row=0, column=3, padx=5)
        self.government_wages.grid_remove()
        self.spending_label = ttk.Label(actions, text="하루 공공사업 한도:")
        self.spending_label.grid(row=2, column=1, pady=(4, 0))
        self.spending_entry = ttk.Entry(actions, textvariable=self.spending, width=9)
        self.spending_entry.grid(row=2, column=2, padx=5, pady=(4, 0))
        self.spending_button = ttk.Button(actions, text="지출 한도 제출 후 하루 진행", command=self.set_spending_cap)
        self.spending_button.grid(row=2, column=3, pady=(4, 0))
        self.spending_entry.bind("<Return>", lambda event: self.set_spending_cap())
        self.build_button = ttk.Button(actions, text="건설 신청 후 하루 진행", command=self.public_build)
        self.build_button.grid(row=3, column=1, columnspan=3, sticky="w", pady=(4, 0))
        self.law_party_choice = ttk.Combobox(actions, textvariable=self.law_party,
                                             width=17, state="readonly")
        self.law_party_choice.grid(row=0, column=1, columnspan=2, padx=(0, 6), sticky="w")
        self.law_party_choice.bind("<<ComboboxSelected>>", lambda event: self._update_controls())
        self.law_action_button = ttk.Button(actions, command=self.advance_bill)
        self.law_action_button.grid(row=0, column=3, sticky="w")
        ttk.Separator(frame).grid(row=6, sticky="ew")
        notice = ttk.Label(frame, textvariable=self.notice, justify="left", wraplength=500)
        notice.grid(row=7, sticky="ew", pady=(5, 0))
        frame.bind("<Configure>", lambda event: notice.configure(wraplength=max(100, event.width - 36)))
        root.bind("<Control-l>", lambda event: self.load())
        root.bind("<Control-s>", lambda event: self.save())
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.engine = NativeEngine(executable)
        self._update_controls()
        self.selector.focus_set()
        root.after(30, self._poll)

    _laws = {
        "old_age_pension": "노령 연금", "proportional_taxation": "비례 과세",
        "no_schools": "학교 없음", "public_schools": "공립학교", "private_schools": "사립학교",
        "religious_schools": "종교 학교", "no_social_security": "사회보장 없음",
        "wage_subsidies": "임금 보조", "poor_laws": "구빈법", "chiefs_distribute_aid": "전통적 구호",
        "no_workers_rights": "노동권 없음", "regulatory_bodies": "규제 기관", "worker_protections": "노동자 보호",
        "no_home_affairs": "내무 치안법 없음", "no_police": "경찰 없음",
        "no_health_system": "의료 제도 없음", "no_colonial_affairs": "식민 행정 없음",
    }

    def show_politics(self):
        if not self.current or not self.current.get("politics"):
            return
        if self.politics_window and self.politics_window.winfo_exists():
            self.politics_window.lift()
            return
        win = self.politics_window = tk.Toplevel(self.root)
        win.title("VIC2.5 · 정치와 내각")
        win.columnconfigure(0, weight=1)
        win.rowconfigure(0, weight=1)
        box = ttk.Frame(win, padding=16)
        box.grid(sticky="nsew")
        box.columnconfigure(0, weight=1)
        box.rowconfigure(3, weight=1)
        self.constitution = ttk.Label(box, font=("TkDefaultFont", 12, "bold"))
        self.constitution.grid(row=0, sticky="w")
        self.assembly = ttk.Label(box, justify="left", wraplength=760)
        self.assembly.grid(row=1, sticky="ew", pady=(6, 8))
        self.confidence_button = ttk.Button(box, text="현 연정 신임 확인 후 하루 진행",
                                            command=lambda: self._send("confirm-cabinet"))
        self.confidence_button.grid(row=2, sticky="w", pady=(0, 8))
        self.show_department_options = tk.BooleanVar(win, value=False)
        self.department_filter = ttk.Checkbutton(
            box, text="미설치 부처와 설립 조건 보기", variable=self.show_department_options,
            command=self._update_controls)
        self.department_filter.grid(row=2, sticky="e", pady=(0, 8))
        cols = ("office", "law", "minister", "title", "capacity", "operation", "pending")
        table = self.cabinet_table = ttk.Treeview(box, columns=cols, show="headings",
                                                  height=10, selectmode="browse")
        for key, heading, width in zip(cols, ("부처", "시행 법률", "각료 · 담당", "직함",
                                            "가용 / 전체", "대상 충족률", "발효 대기"),
                                       (104, 130, 108, 132, 96, 92, 88)):
            table.heading(key, text=heading)
            table.column(key, width=width, anchor="center")
        table.tag_configure("off", foreground="#747474")
        table.grid(row=3, sticky="nsew")
        table.bind("<<TreeviewSelect>>", lambda event: self._cabinet_selection())
        controls = ttk.Frame(box)
        controls.grid(row=4, sticky="ew", pady=(12, 4))
        ttk.Label(controls, text="교체 후보").pack(side="left")
        self.nominee = ttk.Combobox(controls, width=23, state="readonly")
        self.nominee.pack(side="left", padx=8)
        self.nominee.bind("<<ComboboxSelected>>", lambda event: self._cabinet_preview())
        self.nominate_button = ttk.Button(controls, text="임명 제청 후 하루 진행",
                                          command=self._nominate)
        self.nominate_button.pack(side="left")
        self.organize_button = ttk.Button(controls, command=self._organize)
        self.organize_button.pack(side="right")
        self.forecast = ttk.Label(box, justify="left", wraplength=750)
        self.forecast.grid(row=5, sticky="ew", pady=4)
        ttk.Label(box, text="서비스는 지역별 대상 인구, 기본 부처는 관청 인력 기준입니다. 인사와 조직 개편은 다음 날 다시 심사합니다."
                  ).grid(row=6, sticky="w", pady=(4, 0))
        ttk.Label(box, textvariable=self.notice, wraplength=750).grid(row=7, sticky="w")
        self._update_controls()

    def _refresh_politics(self, info, ready):
        systems = ("족장제", "군주제", "신정", "대통령제 공화국", "의원내각제 공화국",
                   "평의회 공화국", "식민 통치", "사회군주제", "기업 통치")
        power = ("전제정", "과두정", "지주 선거", "재산 선거", "보통선거", "법적 일당제",
                 "기술관료제", "막부", "신절대주의", "유기적 규제", "원로회", "제한 선거", "노동자 선거", "무정부")
        chambers = ("무의회", "단원제", "양원제")
        veto = ("거부권 없음", "재의결 가능", "절대 거부권")
        justice = ("행정부 종속", "제한적 독립", "독립", "법률 미지정")
        competition = ("경쟁 구도 미확정", "법적 일당제", "일당우위제", "양당제", "다당제")
        offices = ("총선", "지방선거", "국가원수 선거", "상원선거", "지방 수반 선거")
        system = systems[info["government"]]
        title = f"{self.current['country']}  ·  {self.current['date']}    {system}  ·  {power[info['power']]}"
        if info["read_only"]:
            title += "  ·  열람 전용"
        self.constitution.configure(text=title)
        leader = (f"국가원수 {info['head']}   행정수반 {info['executive']}" if info["separate"]
                  else f"국가원수 겸 행정수반 {info['head']}")
        ruling = " + ".join(info["ruling"]) or "소속 정당 없음"
        state = "관리내각" if info["caretaker"] else "현 정부"
        lines = [f"{leader}     {state}  {ruling}   ·   정통성 {info['legitimacy']}/100",
                 f"{chambers[info['legislature']]}  ·  {veto[info['veto']]}  ·  사법부 {justice[info['judiciary']]}"]
        if info["legislature"]:
            seats = " / ".join(f"{p} {n}석" for p, n in info["seats"].items()) or "개표 전"
            if info["dissolved"]:
                seats = "의회 해산"
            lines.append(f"총 {info['total']}석  ·  정족수 {info['quorum']}석  ·  {seats}  ·  "
                         + competition[info["competition"]])
        for poll in sorted(info["polls"], key=lambda row: row["date"]):
            method = ("비례대표", "다수대표")[poll["method"]]
            result = "  ".join(f"{p} {n}석" for p, n in poll["seats"].items())
            lines.append(f"다음 {offices[poll['office']]}  {poll['date']}  ·  {method}  ·  임기 {poll['term']}개월  {result}")
        if not info["polls"]:
            lines.append("예정된 선거 없음")
        self.assembly.configure(text="\n".join(lines))
        if info["caretaker"] and info["confidence"]:
            self.confidence_button.grid()
            self.confidence_button.state(["!disabled"] if ready and info["can_confirm"] else ["disabled"])
        else:
            self.confidence_button.grid_remove()
        table = self.cabinet_table
        for key, m in info["ministries"].items():
            active = m["enabled"]
            if not active and not self.show_department_options.get():
                if table.exists(key):
                    table.delete(key)
                continue
            law = self._laws.get(m["law"], m["law"]) or ("기본 행정" if active else "—")
            owner = info["ministries"].get(m["owner"], {}).get("name", "")
            assigned = f"{owner} 소관" if owner else "전통 구호" if m["work"] else "업무 없음"
            pending = {"form": "설립", "merge": "통폐합"}.get(m["organization"], m["pending"])
            row = (m["name"] if active else f"{m['name']} 업무", law,
                   (m["holder"] or "공석") if active else assigned, m["title"] if active else "—",
                   f"{m['served']} / {m['capacity']}" if active or m["work"] else "—",
                   f"{m['operation']/10000:.1f}%" if active or m["work"] else "—", pending or "—")
            if not table.exists(key):
                table.insert("", "end", iid=key)
            table.item(key, values=row, tags=() if active else ("off",))
        available = sum(m["can_organize"] and not m["enabled"] for m in info["ministries"].values())
        self.department_filter.configure(text=f"미설치 부처와 설립 조건 보기  ·  설립 가능 {available}")
        if not table.selection():
            table.selection_set("finance")
        self._cabinet_selection()

    def _cabinet_selection(self):
        if not self.cabinet_table.selection() or not (self.current or {}).get("politics"):
            return
        key = self.cabinet_table.selection()[0]
        row = self.current["politics"]["ministries"][key]
        names = [x["id"] for x in row["choices"]]
        prior = self.nominee.get()
        self.nominee.configure(values=names)
        self.nominee.set(prior if prior in names else next(iter(names), ""))
        self._cabinet_preview()

    def _cabinet_preview(self):
        info = self.current["politics"]
        key = self.cabinet_table.selection()[0]
        row = info["ministries"][key]
        enabled = row["can_replace"] and not (self.busy or self.closing or self.disconnected)
        self.nominate_button.state(["!disabled"] if enabled else ["disabled"])
        self.nominee.configure(state="readonly" if enabled else "disabled")
        choice = next((p for p in row["choices"] if p["id"] == self.nominee.get()), None)
        editable = row["can_organize"] and not (self.busy or self.closing or self.disconnected)
        if row["parent"]:
            self.organize_button.pack(side="right")
        else:
            self.organize_button.pack_forget()
        self.organize_button.configure(text=("통폐합" if row["enabled"] else "독립 설립") + " 제청 후 하루 진행")
        self.organize_button.state(["!disabled"] if editable else ["disabled"])
        if row["organization"]:
            message = "설립 대기 중" if row["organization"] == "form" else "통폐합 대기 중"
        elif not row["enabled"]:
            owner = info["ministries"].get(row["owner"], {}).get("name")
            law = "임금보조 또는 노령연금" if key == "welfare" else "관련 법률 시행"
            research = "연구 완료" if row["researched"] else "연구 필요"
            message = (f"{row['name']} 독립 조건    {law} {'충족' if row['law_ok'] else '필요'}"
                       f"   ·   {row['study']} {research}\n"
                       + (f"현재 {owner} 담당" if owner else "전통적 구호 유지" if row["work"] else "시행 업무 없음"))
            if row["work"]:
                message += f"   ·   대상 {row['eligible']:,}명"
            if editable:
                message += f"   ·   설립 시 {row['title']} 한 자리 신설"
            elif row["law_ok"] and row["researched"]:
                message += "   ·   열람 전용" if info["read_only"] else "   ·   정부 개편 제한"
        elif row["pending"]:
            message = f"{row['pending']} 임명 대기 중입니다. 하루를 더 진행하면 발효 여부를 확인할 수 있습니다."
        elif not row["can_replace"]:
            message = ("열람 전용입니다." if info["read_only"] else
                       "관리내각에서는 각료를 교체할 수 없습니다." if info["caretaker"] else
                       "교체 가능한 후보가 없습니다." if not choice else "정부 개편이 제한되어 있습니다.")
        elif choice:
            relation = "연정 소속" if choice["allied"] else "연정 외부" if choice["party"] else "무소속"
            stance = {-1: "현행법과 이견", 0: "입장 미확인", 1: "현행법 지지"}[choice["aligned"]]
            ideology = {"reform": "개혁", "traditional": "전통"}.get(choice["ideology"], choice["ideology"])
            message = (f"예상 정책    {choice['traits'] or '특성 없음'} → {choice['effects']}   ·   "
                       f"정통성 {choice['legitimacy_delta']:+d}   ·   {stance}\n"
                       f"{relation}  ·  {choice['party'] or '당적 없음'}  ·  {choice['group'] or '소속 집단 없음'}"
                       f"  ·  {ideology}  ·  인기도 {choice['popularity']/10000:+.1f}%")
        else:
            message = "후보를 선택하세요."
        if row["enabled"]:
            duties = f"   ·   겸관 {row['duties']}" if row["duties"] else ""
            message = (f"{row['title']}   {row['holder'] or '공석'}   ·   {row['traits'] or '특성 없음'}"
                       f"   ·   {row['effects']}{duties}\n" + message)
            if row["parent"]:
                message += f"\n대상 {row['eligible']:,}명   ·   통폐합 시 {info['ministries'][row['parent']]['name']}로 이관하고 현 직책을 폐지합니다."
        if row["enabled"] and row["tenure"]:
            message += f"   ·   해당 직책 누적 재임 {row['tenure']:,}일"
        self.forecast.configure(text=message)

    def _organize(self):
        key = self.cabinet_table.selection()[0]
        row = self.current["politics"]["ministries"][key]
        if row["can_organize"]:
            action = "merge-ministry" if row["enabled"] else "form-ministry"
            self._send(f"{action} {key}")

    def _nominate(self):
        key = self.cabinet_table.selection()[0]
        self._send(f"minister {key} {self.nominee.get()}")

    _regions = {"VALLEY": "내륙", "PORT": "해안"}
    _firms = {"Rural": "전원농산", "Iron": "산맥철강", "Union": "연합제조", "Grid": "지역전력",
              "Exchange": "해협상사", "Pioneer": "개척산업", "Public": "국영"}
    _sites = dict(zip(("farm", "ranch", "plantation", "logging", "mine", "well", "fishery", "mill",
                       "workshop", "textile", "bakery", "generator", "construction", "trade", "office",
                       "school", "hospital", "barracks", "subsistence", "seekers", "owners", "dependents"),
                      ("농장", "목장", "플랜테이션", "벌목장", "철광산", "유전", "어장", "제철소", "공구공장",
                       "방직공장", "식품공장", "발전소", "건설 부문", "무역센터", "관청", "학교", "병원",
                       "병영", "자급농", "구직자", "자본가", "부양인구")))
    _sites.update(railway="철도", port="항만", shipping="해운", road="도로", none="대기")

    def _show_national(self, status):
        n = status["national"]
        x = n["fiscal"]
        self.heading.set(f"국가 A  |  {status['date']}  |  산업·가계·재정")
        for card, title in zip(self.cards, ("국고와 신용", "건설과 투자", "시장과 물류", "인구와 고용")):
            card.configure(text=title)
        warning = " · 국가부도" if n["defaulted"] else " · 신용 경색" if n["crisis"] else ""
        self.budget.set(f"국고 {status['treasury']:,}   수지 {x['income']-x['expenses']:+,}{warning}\n"
                        f"국내채무 {n['domestic']:,} · 외채 {n['external']:,}\n"
                        f"임금세 {self._percent(status['income_tax_ppm'])}% · 관세 {n['duty']}%")
        def work(key):
            p = n[key]
            if p["kind"] == "none":
                return "대기"
            return f"{self._regions[p['region']]} {self._sites[p['kind']]}  {p['work']}/{p['total']}"
        self.policy.set(f"민간 {work('investment')} · 준공 {n['completed']}\n"
                        f"공공 {work('public')} · 준공 {n['public_done']}\n"
                        f"투자재원 {n['pool']:,} · 오늘 건설력 {n['capacity']}")
        route = n["inland"]
        q = n["market"]["ore"]
        shortage = min((key for key in n["market"] if n["market"][key]["buy"]),
                       key=lambda key: n["market"][key]["fill"], default=None)
        issue = "주문 집계 전" if not shortage else "부족 없음"
        if shortage and n["market"][shortage]["fill"] < 100:
            issue = f"{self._good_name(shortage)} 충족률 {n['market'][shortage]['fill']}%"
        self.market.set(f"철광석 {q['price']} · 구매 {q['buy']} / 공급 {q['sell']}\n"
                        f"내륙 운송 {route['used']}/{route['capacity']} · 운임 {route['freight']}\n"
                        f"해상 교역 {n['sea']['used']} · {issue}")
        groups = [p for r in n["regions"].values() for p in r["groups"].values()]
        living = sum(p["standard"] * p["count"] for p in groups) / n["population"]
        self.diplomacy.set(f"인구 {n['population']:,} · 생활수준 {living:.1f}\n"
                           f"고용 {n['employed']:,} · 실업 {n['unemployed']:,}\n"
                           f"출생 {n['births']} · 사망 {n['deaths']} · 주 사이 이동 {n['migrated']}")
        self.tax_level.set(next(k for k, v in self.TAX_LEVELS.items() if v == status["income_tax_level"]))
        self.current = status

    def _good_name(self, key):
        return {"ore": "철광석", "steel": "철강", "power": "전력"}.get(key, self.TAX_GOODS.get(key, key))

    _social_domains = {"시민권": "citizenship", "정교 관계": "church_and_state", "이주": "migration"}
    _social_names = {
        "subjecthood": "신민제", "ethnostate": "민족국가", "national_supremacy": "국민우월주의",
        "racial_segregation": "인종 분리", "cultural_exclusion": "문화 배척", "multicultural": "다문화주의",
        "state_religion": "국교", "freedom_of_conscience": "양심의 자유", "total_separation": "완전 분리",
        "state_atheism": "국가 무신론", "closed_borders": "국경 폐쇄", "migration_controls": "이주 통제",
        "no_migration_controls": "이주 자유", "public_schools": "공립학교", "private_schools": "사립학교",
        "religious_schools": "종교학교", "theocracy": "신정국가", "sakoku": "쇄국",
    }

    def show_society(self):
        if self.society_window and self.society_window.winfo_exists():
            self.society_window.lift()
            return
        win = self.society_window = tk.Toplevel(self.root)
        win.title("국가 A · 인구와 사회")
        win.geometry("960x570")
        win.minsize(720, 460)
        body = ttk.Frame(win, padding=12)
        body.pack(fill="both", expand=True)
        line = ttk.Frame(body)
        line.pack(fill="x")
        ttk.Label(line, text="통계 범위").pack(side="left")
        self.society_region = ttk.Combobox(line, width=9, state="readonly",
                                           values=("전국", *self._regions.values()))
        self.society_region.current(0)
        self.society_region.pack(side="left", padx=8)
        self.society_region.bind("<<ComboboxSelected>>", lambda event: self._refresh_society(True))
        self.social_step = ttk.Button(line, text="30일 진행", command=lambda: self._send("step 30"))
        self.social_step.pack(side="right")
        self.social_day = ttk.Button(line, text="하루 진행", command=lambda: self._send("step 1"))
        self.social_day.pack(side="right", padx=6)
        self.society_summary = ttk.Label(body, justify="left")
        self.society_summary.pack(anchor="w", pady=8)
        self.society_tables = {}
        tabs = self.society_tabs = ttk.Notebook(body)
        tabs.pack(fill="both", expand=True)
        for caption, fields, hint in (
            ("인구", "지역 인구 고용 실업 부양인구 출생 사망 전입 전출 동화 개종",
             "출생부터 개종까지는 개시 후 누계입니다. 전입과 전출은 두 주 사이에서 일어난 이동입니다."),
            ("계층·직업", "계층 직업 인구 고용 실업 부양인구 소득 생활수준 문해율 숙련도",
             "소득은 당일 수령액 합계입니다. 생활수준과 문해율, 숙련도는 인구로 가중한 평균입니다."),
            ("문화·종교", "지역 문화 종교 인구 수용도 단계 본토 주류문화 국교 시민권상투표 공직자격 임금비율 동화가능 개종가능",
             "시민권상 투표 자격은 현행 선거제와 별개입니다. 수용도 자료가 없는 집단은 —로 표시합니다."),
            ("교육·보건", "지역 계층 인구 문해율 숙련도 교육보급률 보건보급률 생활수준",
             "주별 교육·보건 서비스의 적용 범위와 각 계층의 학력 및 생활수준을 비교합니다."),
            ("사회 불안", "지역 계층 문화 종교 인구 실업 생활수준 전일대비 소비충족 급진파 충성파",
             "급진파 비율이 높은 집단부터 표시합니다. 전일 대비 생활수준 변화는 주간 정산일에 반영됩니다."),
            ("사회법", "분야 시행법 법안 진행상태 다음심의일 시행일",
             "법률은 전국에 적용됩니다. 내각 구성과 사회 여건이 심의에 영향을 주며 법안은 부결될 수 있습니다."),
        ):
            page = ttk.Frame(tabs, padding=8)
            tabs.add(page, text=caption)
            ttk.Label(page, text=hint, wraplength=650).pack(anchor="w", pady=(0, 6))
            if caption == "사회법":
                self._social_law_controls(page)
            columns = fields.split()
            tree = self.society_tables[caption] = ttk.Treeview(
                page, columns=columns, show="headings", height=5 if caption == "사회법" else 11)
            for col in columns:
                size = 143 if caption == "사회법" else 115 if col in ("직업", "문화", "종교", "시민권상투표", "단계") else 78
                tree.heading(col, text=col)
                tree.column(col, anchor="center", width=size, minwidth=size)
            vertical = ttk.Scrollbar(page, orient="vertical", command=tree.yview)
            horizontal = ttk.Scrollbar(page, orient="horizontal", command=tree.xview)
            tree.configure(yscrollcommand=vertical.set, xscrollcommand=horizontal.set)
            vertical.pack(side="right", fill="y")
            horizontal.pack(side="bottom", fill="x")
            tree.pack(fill="both", expand=True)
        ttk.Label(body, textvariable=self.notice, wraplength=670).pack(anchor="w", pady=(6, 0))
        self._refresh_society(True)

    def _social_law_controls(self, page):
        line = ttk.Frame(page)
        line.pack(fill="x", pady=(2, 4))
        self.social_domain = ttk.Combobox(line, width=12, values=tuple(self._social_domains), state="readonly")
        self.social_domain.current(0)
        self.social_domain.pack(side="left")
        self.social_choice = ttk.Combobox(line, width=21, state="readonly")
        self.social_choice.pack(side="left", padx=6)
        self.social_action = ttk.Button(line, command=lambda: self._send(self.social_command))
        self.social_action.pack(side="left")
        for widget in (self.social_domain, self.social_choice):
            widget.bind("<<ComboboxSelected>>", lambda event: self._social_preview())
        self.social_note = ttk.Label(page, wraplength=650, justify="left")
        self.social_note.pack(anchor="w", pady=(0, 8))

    def _social_preview(self):
        domain = self._social_domains[self.social_domain.get()]
        law = self.current["national"]["social_laws"][domain]
        phase = law["phase"]
        names = self._social_names
        options = {names[key]: key for key in law["options"] if key != law["current"]}
        pending = phase in ("submitted", "ready", "approved", "promulgated")
        self.social_choice.configure(values=tuple(options), state="disabled" if pending else "readonly")
        if pending:
            self.social_choice.set(names[law["proposal"]])
        elif self.social_choice.get() not in options:
            self.social_choice.set(next((label for label, key in options.items() if not law["options"][key]),
                                        next(iter(options))))
        note = {
            "citizenship": "수용도에 따라 임금과 투표·공직 자격이 달라집니다.",
            "church_and_state": "국교와 신앙의 관계가 종교별 수용도와 개종에 영향을 줍니다.",
            "migration": "국경을 넘는 이주 조건입니다. 두 주 사이의 국내 이동은 별도로 처리됩니다.",
        }[domain]
        command = None
        if phase == "submitted":
            label = "심의일까지 진행"
            days = (date.fromisoformat(law["next_review"]) - date.fromisoformat(self.current["date"])).days + 1
            command = f"step {max(1, min(366, days))}"
            note += f"  심의 {law['stage']}/3단계  ·  난항 {law['setbacks']}/3회"
        elif phase == "ready":
            label, command = "승인 후 하루 진행", "society-approve " + domain
        elif phase == "approved":
            label, command = "공포 후 하루 진행", "society-promulgate " + domain
        elif phase == "promulgated":
            label, command = "시행일 처리", "step 1"
        else:
            label = "발의 후 하루 진행"
            choice = options[self.social_choice.get()]
            blocked = law["options"][choice]
            if not blocked:
                command = f"society-introduce {domain} {choice}"
            elif blocked.startswith("retry:"):
                note += "  재발의 가능일 " + blocked.split(":", 1)[1]
            else:
                reasons = {"human_rights": "인권 연구 필요", "nationalism": "민족주의 연구 필요",
                           "rationalism": "합리론 연구 필요", "empiricism": "경험론 연구 필요",
                           "slavery": "노예제 관련 법률 요건 미충족", "government": "통치체제 요건 미충족"}
                note += "  " + reasons.get(blocked, names.get(blocked, blocked) + " 법률과 충돌")
        self.social_command = command
        self.social_note.configure(text=note)
        self.social_action.configure(text=label, state="normal" if command else "disabled")

    def _refresh_society(self, ready):
        for widget in (self.society_region, self.social_domain, self.social_choice):
            widget.configure(state="readonly" if ready else "disabled")
        for button in (self.social_action, self.social_day, self.social_step):
            button.state(["!disabled"] if ready else ["disabled"])
        if not ready:
            return
        n = self.current["national"]
        tables = self.society_tables
        for table in tables.values():
            table.delete(*table.get_children())

        def row(caption, *values):
            tables[caption].insert("", "end", values=values)

        scope = self.society_region.get()
        rows = [r for r in n["society"] if scope in ("전국", self._regions[r["region"]]) and r["people"]]

        def grouped(*keys):
            result = {}
            for r in rows:
                result.setdefault(tuple(r[key] for key in keys), []).append(r)
            return result.items()

        def total(key, group):
            return sum(r[key] for r in group)

        def avg(key, group):
            return sum(r[key]*r["people"] for r in group)/max(1, total("people", group))

        def percent(key, group):
            return f"{avg(key, group):.1f}%"

        def eligibility(key, group):
            options = {r[key] for r in group}
            return "일부" if len(options) > 1 else "예" if True in options else "아니요"

        self.society_summary.configure(text=(
            f"{self.current['date']}   ·   {scope}   ·   인구 {total('people', rows):,}명   ·   "
            f"고용 {total('employed', rows):,}명   ·   실업 {total('unemployed', rows):,}명\n"
            f"생활수준 {avg('standard', rows):.1f}   ·   문해율 {percent('literacy', rows)}   ·   "
            f"급진파 {percent('radical', rows)}   ·   충성파 {percent('loyal', rows)}"))
        counters = ("births", "deaths", "incoming", "outgoing", "assimilated", "converted")
        by_state = [group[0] for _, group in grouped("region")]
        if scope == "전국":
            row("인구", "전국", *(total(k, rows) for k in ("people", "employed", "unemployed", "dependents")),
                *(total(k, by_state) for k in counters))
        for (area,), group in grouped("region"):
            row("인구", self._regions[area],
                *(total(k, group) for k in ("people", "employed", "unemployed", "dependents")),
                *(group[0][k] for k in counters))
        for (layer, profession), group in grouped("stratum", "profession"):
            row("계층·직업", layer, profession,
                *(total(k, group) for k in ("people", "employed", "unemployed", "dependents", "income")),
                f"{avg('standard', group):.1f}", percent("literacy", group), percent("skill", group))
        for (area, culture, faith), group in grouped("region", "culture", "religion"):
            known = [r for r in group if r["score"] >= 0]
            score = avg("score", known) if known else -1
            tiers = ("극심한 적대", "문화적 억압", "노골적 편견", "이등 시민", "완전 수용")
            def right(key):
                return eligibility(key, known) if known else "—"
            row("문화·종교", self._regions[area], culture, faith, total("people", group),
                f"{score:.1f}" if known else "—", tiers[min(4, int(score)//20)] if known else "—",
                right("homeland"), right("primary"), right("state_faith"), right("voting"), right("government"),
                percent("wage_pct", known) if known else "—", right("assimilate"), right("convert"))
        for (area, layer), group in grouped("region", "stratum"):
            row("교육·보건", self._regions[area], layer, total("people", group), percent("literacy", group),
                percent("skill", group), percent("education", group), percent("health", group),
                f"{avg('standard', group):.1f}")
        for (area, layer, culture, faith), group in sorted(
                grouped("region", "stratum", "culture", "religion"),
                key=lambda item: avg("radical", item[1]), reverse=True):
            row("사회 불안", self._regions[area], layer, culture, faith,
                total("people", group), total("unemployed", group), f"{avg('standard', group):.1f}",
                f"{avg('standard_change', group):+.1f}",
                f"{100*total('spent', group)/total('needs', group):.1f}%" if total("needs", group) else "—",
                percent("radical", group), percent("loyal", group))
        phases = {"available": "발의 전", "submitted": "심의 중", "ready": "승인 대기",
                  "approved": "승인됨", "promulgated": "공포됨", "effective": "시행 중", "rejected": "부결"}
        for title, domain in self._social_domains.items():
            law = n["social_laws"][domain]
            names = self._social_names
            row("사회법", title, names.get(law["current"], "미설정"), names.get(law.get("proposal"), "—"),
                phases[law["phase"]], law.get("next_review") or "—", law.get("effective_date") or "—")
        self._social_preview()

    def show_national(self):
        if self.economic_window and self.economic_window.winfo_exists():
            self.economic_window.lift()
            return
        win = self.economic_window = tk.Toplevel(self.root)
        win.title("국가 A · 경제 상세와 정책")
        win.geometry("960x600")
        win.minsize(720, 440)
        body = ttk.Frame(win, padding=12)
        body.pack(fill="both", expand=True)
        self.national_summary = ttk.Label(body, justify="left")
        self.national_summary.pack(anchor="w", pady=(0, 8))
        tabs = ttk.Notebook(body)
        tabs.pack(expand=True, fill="both")
        self.economic_tables = {}
        for label, cols in (
            ("시장", "상품 기준가 시장가 내륙가 해안가 구매 공급 충족률 수입 수출"),
            ("4주 추세", "기간 관측일수 생산 소비 인당소비 실업률 민간투자 수입액 수출액"),
            ("기업", "기업 매출 비용 이익 현금 부채 배당 정부지분 최대점유"),
            ("사업장", "주 산업 소유기업 규모 고용 정원 단계당정원 일급 산출 매출 비용 생산방식 가동상태 투자판단"),
            ("POP", "주 소속 인구 고용 문해율 자격 소득 소비 생활수준 급진화"),
            ("토지·교통", "주 경작지 철광산 유전 벌목장 어장 철도 접근성 징세율"),
            ("재정", "항목 금액 항목별설명"),
        ):
            page = ttk.Frame(tabs)
            tabs.add(page, text=label)
            if label == "4주 추세":
                ttk.Label(page, text="최근 28일의 하루 평균입니다. 생산과 소비는 기준가로, 교역은 실제 결제액으로 표시합니다.",
                          wraplength=670).pack(anchor="w", pady=(4, 8))
            columns = cols.split()
            tree = self.economic_tables[label] = ttk.Treeview(page, columns=columns, show="headings")
            for i, title in enumerate(columns):
                tree.heading(title, text=title)
                tree.column(title, anchor="w" if i == 0 or label == "재정" else "center",
                            width=300 if title == "항목별설명" else 158 if title in ("가동상태", "투자판단") else 100 if i < 3 else 76, minwidth=56)
            vertical = ttk.Scrollbar(page, orient="vertical", command=tree.yview)
            horizontal = ttk.Scrollbar(page, orient="horizontal", command=tree.xview)
            tree.configure(yscrollcommand=vertical.set, xscrollcommand=horizontal.set)
            vertical.pack(side="right", fill="y")
            horizontal.pack(side="bottom", fill="x")
            tree.pack(fill="both", expand=True)
        options = {}
        for key in ("railway", "road", "port", "shipping", "office", "school", "hospital",
                    "construction", "mill", "generator"):
            for area, region in self._regions.items():
                if area == "VALLEY" and key in ("port", "shipping"):
                    continue
                options[f"공공 건설 · {region} {self._sites[key]}"] = f"priority {key} {area}"
        options["다음 공공 건설 보류"] = "priority none"
        for key in list(self._sites)[:12]:
            options[f"산업 육성 · {self._sites[key]}"] = f"focus {key}"
        for amount in (0, 100, 250, 500):
            options[f"하루 보조금 한도 {amount}"] = f"subsidy {amount}"
        for rate in (0, 5, 10, 20, 30, 50):
            options[f"보호 관세 {rate}%"] = f"tariff {rate}"
        for i, (label, level) in enumerate(self.TAX_LEVELS.items()):
            options[f"공무원 급여 · {label}"] = "government-wages " + level
            options[f"군인 급여 · {label}"] = f"military-wage {i}"
        actions = ttk.Frame(body)
        actions.pack(fill="x", pady=(12, 4))
        self.policy_action = ttk.Combobox(actions, width=34, values=tuple(options), state="readonly")
        self.policy_action.pack(side="left")
        self.policy_action.current(0)
        self.policy_apply = ttk.Button(actions, text="하루 진행 및 결정 등록",
                                       command=lambda: self._send(options[self.policy_action.get()]))
        self.policy_apply.pack(side="left", padx=8)
        self.economic_step = ttk.Button(actions, text="7일 진행", command=lambda: self._send("step 7"))
        self.economic_step.pack(side="right")
        explanation = self.policy_explanation = ttk.Label(body, wraplength=680)
        explanation.pack(anchor="w")
        def preview(event=None):
            cmd = options[self.policy_action.get()].split()[0]
            explanation.configure(text={
                "priority": "진행 중인 공사는 계속합니다. 다음 사업은 국고와 건설 자재를 사용하며 민간과 건설력을 나눕니다.",
                "focus": "보조금을 받을 산업을 지정합니다. 지원 한도가 0이면 지출과 투자 유인이 없습니다.",
                "subsidy": "선택한 산업의 당일 손실을 한도 내에서 지원합니다. 손실이 없으면 국고에서 지급하지 않습니다.",
                "tariff": "관세가 오르면 거래당 세수가 늘지만 운임을 포함한 수익이 낮아져 교역이 줄 수 있습니다. 변경한 관세율은 다음 날 경제 정산부터 반영됩니다.",
                "government-wages": "다음 급여부터 공무원의 소득과 정부 지출이 함께 바뀝니다. 자금이 부족하면 서비스가 줄어듭니다.",
                "military-wage": "다음 급여부터 병영의 인건비와 군인 POP의 소득이 함께 바뀝니다.",
            }[cmd])
        self.policy_action.bind("<<ComboboxSelected>>", preview)
        preview()
        ttk.Label(body, textvariable=self.notice).pack(anchor="w", pady=(6, 0))
        self._refresh_national(True)

    def _refresh_national(self, ready):
        n = self.current["national"]
        x = n["fiscal"]
        tables = self.economic_tables
        for button in (self.policy_apply, self.economic_step):
            button.state(["!disabled"] if ready else ["disabled"])
        if not ready:
            return
        for tree in tables.values():
            tree.delete(*tree.get_children())
        def row(table, *values):
            tables[table].insert("", "end", values=values)
        regions = n["regions"]
        trend = n["trend"]
        if not trend:
            row("4주 추세", "관측 전")
        for offset in range(0, len(trend), 7):
            window = trend[max(0, len(trend)-offset-7):len(trend)-offset]
            def total(key):
                return sum(entry[key] for entry in window)
            def mean(key):
                return f"{total(key)/len(window):,.0f}"
            row("4주 추세", "최근" if not offset else f"{offset//7}주 전", len(window),
                mean("output"), mean("consumption"),
                f"{total('consumption')/max(1, total('population')):,.2f}",
                f"{total('jobless')*100/max(1, total('workforce')):.1f}%",
                mean("investment"), mean("imports"), mean("exports"))
        for name, q in n["market"].items():
            row("시장", self._good_name(name), q["base"], q["price"],
                *(r["market"][name]["price"] for r in regions.values()), q["buy"], q["sell"],
                f"{q['fill']}%" if q["buy"] else "—", q["imports"], q["exports"])
        for name, f in n["firms"].items():
            if not f["generation"]:
                continue
            good = max(f["shares"], key=f["shares"].get)
            share = f"{self._good_name(good)} {f['shares'][good]}%" if f["shares"][good] else "—"
            row("기업", self._firms[name] + ("" if f["active"] else " (파산)"), f["revenue"], f["cost"],
                f["profit"], f["cash"], f["debt"], f["dividend"], f"{f['public_pct']}%", share)
        reasons = {
            "opening": "개시 전", "idle": "휴업", "inputs": "투입재 부족", "running": "가동",
            "stalled": "28일 생산 없음", "hiring": "채용 대기", "capital": "가용 자금 부족",
            "workers": "가용 인력 부족", "orders": "추가 주문 부족", "history": "실적 집계 중",
            "policy": "민간투자 제한", "busy": "기존 사업 진행 중", "cooldown": "인수 대기",
            "land": "입지 한도", "reserved": "공공 사업 또는 국영",
            "performance": "손실 또는 판매 부진", "capacity": "기존 설비 여유",
            "own_funds": "자체 자금 보유", "margin": "예상 수익 부족", "rank": "다른 사업 우선",
            "restart": "재가동 검토", "expand": "증설 검토",
        }
        for area, r in regions.items():
            title = self._regions[area]
            for name, p in r["groups"].items():
                if p.get("levels"):
                    operator = "휴업" if p["idle_days"] else self._firms[p["owner"]]
                    method = ("자동화" if p["factory"] else "전동화") if p["advanced"] else "기본"
                    row("사업장", title, self._sites[name], operator, p["levels"],
                        p["jobs"], p["job_capacity"], p["jobs_per_level"], p["wage"],
                        p["produced"], p["revenue"], p["cost"],
                        f"휴업 {p['idle_days']}일" if p["idle_days"] else method,
                        reasons.get(p.get("operation"), "—"), reasons.get(p.get("investment_review"), "—"))
                row("POP", title, self._sites[name], p["count"], p["jobs"], f"{p['literacy']}%",
                    p["skill"], p["income"], p["spent"], p["standard"], f"{p['radical_ppm']/10000:.1f}%")
            def cap(site, total):
                return f"{r['groups'][site]['levels']} / {total}"
            row("토지·교통", title, f"{r['used']} / {r['arable']}", cap("mine", r["iron"]),
                cap("well", r["petroleum"]) if r["survey"] >= 100 else "미발견",
                cap("logging", r["timber"]), cap("fishery", r["fishing"]), r["rail"],
                f"{r['access']}%", f"{r['collection']}%")
        row("재정", "금 보유고", f"{self.current['treasury']:,}", "국고 잔액")
        row("재정", "금 보유 기준", f"{n['gold_reference']:,}" if trend else "—", "최근 4주 평균 부가가치 연환산액의 20%")
        row("재정", "해외시장 자금", f"{n['foreign']:,}", "무역과 대외 신용의 가용 잔액")
        row("재정", "가계 저축", f"{n['savings']:,}", "금융 부문")
        row("재정", "가용 유동성", f"{n['liquidity']:,}", "금융 부문")
        row("재정", "누적 대손", f"{n['credit_losses']:,}", "금융 부문")
        for group, mapping in (("세입", {"wages_tax":"임금세", "consumption":"소비세", "dividend_tax":"배당세",
                                       "dividends":"정부 배당", "poll":"인두세", "land":"토지세", "tariff":"관세"}),
                               ("세출", {"civil":"공무원 급여", "army":"군인 급여", "welfare":"복지",
                                       "procurement":"조달·시설 유지", "construction_paid":"공공 건설",
                                       "interest":"이자", "subsidies":"보조금"}),
                               ("자금 조달", {"raised":"신규 차입", "redeemed":"원금 상환"})):
            for key, label in mapping.items():
                row("재정", label, f"{x[key]:,}", group)
        self.national_summary.configure(text=(
            f"{self.current['date']}   ·   민간 건설 배분 {n['share']}%   ·   {list(self._sites.values())[n['focus']]} "
            f"지원 {x['subsidies']}/{n['subsidy']}   ·   관세 {n['duty']}%   ·   미집행 {x['unfunded']:,}\n"
            f"대출 금리 {n['rate']/100:g}%   ·   국가채무 평균금리 {n['coupon']/100:g}%   ·   "
            f"신용 한도 {n['limit']:,}   ·   채무 상환 예정 {n['due']:,}   ·   파산 {n['failed']}건 · 인수 {n['acquisitions']}건"))

    def _update_controls(self):
        ready = not (self.busy or self.closing or self.disconnected)
        politics = (self.current or {}).get("politics")
        self.politics_button.state(["!disabled"] if ready and politics else ["disabled"])
        if self.politics_window and self.politics_window.winfo_exists():
            if politics:
                self._refresh_politics(politics, ready)
            else:
                self.politics_window.destroy()
        for widget in (self.new_button, self.load_button):
            widget.state(["!disabled"] if ready else ["disabled"])
        history = self._history(self.current)
        can_advance = self.current and (not history or self.current["country"] is not None)
        for widget in (self.save_button, self.step_button):
            widget.state(["!disabled"] if ready and can_advance else ["disabled"])
        if history:
            self.history_label.grid()
            self.history_choice.grid()
            self.history_choice.configure(state="readonly" if ready else "disabled")
        else:
            self.history_label.grid_remove()
            self.history_choice.grid_remove()
        factory = self._industry(self.current)
        legislature = self._legislature(self.current)
        campaign = self._campaign(self.current)
        economy = self._economy(self.current)
        national = bool(self.current and "national" in self.current)
        if national:
            self.national_button.grid()
            self.national_button.state(["!disabled"] if ready else ["disabled"])
        else:
            self.national_button.grid_remove()
        if national:
            self.society_button.grid()
            self.society_button.state(["!disabled"] if ready else ["disabled"])
        else:
            self.society_button.grid_remove()
        if self.society_window and self.society_window.winfo_exists():
            if national:
                self._refresh_society(ready)
            else:
                self.society_window.destroy()
        if self.economic_window and self.economic_window.winfo_exists():
            if national:
                self._refresh_national(ready)
            else:
                self.economic_window.destroy()
        for button in (self.week_button, self.month_button):
            button.state(["!disabled"] if ready and economy else ["disabled"])
            if economy:
                button.grid()
            else:
                button.grid_remove()
        direct_actions = not (economy or history or factory or legislature or campaign or self._expansion(self.current)
                              or self._staples(self.current))
        can_campaign_act = self._campaign_can_act(self.current)
        pact = self.current.get("ore_trade_pact") if can_campaign_act else None
        self.ore_pact_button.state(["!disabled"] if ready and pact and pact["can_propose"] else ["disabled"])
        if pact:
            self.ore_pact_button.grid()
        else:
            self.ore_pact_button.grid_remove()
        bill = self.current.get("law_bill") if legislature or can_campaign_act else None
        campaign_tax = bool(can_campaign_act and self.current["campaign_tax_allowed"])
        elected_spending = self._campaign_spending_scope(self.current)
        spending_vote = elected_spending and self.current["campaign_spending_cap_allowed"]
        campaign_party = self._selected_bill_party(bill) if (campaign_tax or spending_vote) and bill else None
        campaign_tariff = self._campaign_tariff_scope(self.current)
        can_set_tariff = campaign_tariff and self.current["campaign_ore_tariff_allowed"]
        history_tariff = history and "grain_trade" in self.current
        self.tariff_label.configure(text="곡물 수입 관세율(%):" if history_tariff else
                                    "광석 수입 관세율(%):" if campaign_tariff else "수입 관세율(%):")
        for widget in (self.tariff_label, self.tariff_button, self.tariff_entry):
            enabled = ready and self.current and (direct_actions or can_set_tariff or history_tariff)
            widget.state(["!disabled"] if enabled else ["disabled"])
            if direct_actions or campaign_tariff or history_tariff:
                # Row 0 is the elected party picker in the shared campaign.
                widget.grid(row=4 if campaign_tariff else 0, pady=(4, 0) if campaign_tariff else 0)
            else:
                widget.grid_remove()
        history_tax = history and "income_tax_ppm" in self.current
        direct_tax = (ready and self.current and (direct_actions or economy or history_tax)
                      and self.current["pending_income_tax_ppm"] is None)
        level_mode = national or bool(history_tax and self.current.get("taxation_law"))
        self.tax_label.configure(text="임금세 단계:" if level_mode else "소득세율(%):")
        self.tax_button.configure(text="임금세 단계 제출 후 하루 진행" if level_mode else
                                  "소득세 표결 후 하루 진행" if campaign else "소득세 제출 후 하루 진행")
        self.tax_level_choice.state(["!disabled"] if direct_tax and level_mode else ["disabled"])
        if level_mode:
            self.tax_level_choice.grid()
        else:
            self.tax_level_choice.grid_remove()
        for widget in (self.tax_label, self.tax_entry, self.tax_button):
            can_edit = (campaign_tax and ready and (campaign_party or widget is not self.tax_button)
                        if campaign else direct_tax)
            widget.state(["!disabled"] if can_edit else ["disabled"])
            if (direct_actions or economy or can_campaign_act or history_tax) and not (
                    level_mode and widget is self.tax_entry):
                widget.grid()
            else:
                widget.grid_remove()
        self._update_tax_level_preview()
        self._update_consumption_tax()
        wage_level = self.current.get("government_wage_level") if history else None
        if wage_level:
            self.government_wages.grid()
            key = (self.current["country"], wage_level)
            if getattr(self, "_government_wage_selection", None) != key:
                label = next(label for label, level in self.TAX_LEVELS.items() if level == wage_level)
                self.government_wage_choice.set(label)
                self._government_wage_selection = key
            modifier = self.current["government_wage_modifier_ppm"] / 10_000
            authority = self.current["government_wage_available_authority"]
            prestige = self.current["government_wage_prestige_modifier_ppm"] / 10_000
            penalty = f" · 위신 {prestige:+g}%" if prestige else ""
            self.government_wage_status.configure(text=f"현재 {modifier:+g}% · 남은 권위 {authority}{penalty}")
        else:
            self.government_wages.grid_remove()
            self._government_wage_selection = None
        self.government_wage_choice.configure(state="readonly" if ready and wage_level else "disabled")
        self.government_wage_button.state(["!disabled"] if ready and wage_level else ["disabled"])
        budget = self._budget(self.current)
        history_works = history and "public_works" in self.current
        spending_ready = ready and (history_works or spending_vote or
                    (budget and self.current["pending_civilian_spending_cap"] is None))
        self.spending_label.configure(text="운송 기반시설 일간 한도:" if history_works
                                      else "하루 공공사업 한도:")
        self.spending_button.configure(text="한도 설정" if history_works else
                                       "지출 한도 표결 후 하루 진행" if elected_spending
                                       else "지출 한도 제출 후 하루 진행")
        for widget in (self.spending_label, self.spending_entry, self.spending_button):
            can_edit = spending_ready and (not elected_spending or campaign_party or
                                          widget is not self.spending_button)
            widget.state(["!disabled"] if can_edit else ["disabled"])
            if budget or elected_spending or history_works:
                widget.grid()
            else:
                widget.grid_remove()
        construction = self._build_quote(self.current)
        build_command, build_label = self._build_action(self.current, construction)
        self.build_button.configure(text=build_label)
        self.build_button.state(["!disabled"] if ready and build_command else ["disabled"])
        if construction:
            self.build_button.grid()
        else:
            self.build_button.grid_remove()
        if bill:
            command, label = self._law_action(self.current)
            voting = (campaign_tax or spending_vote or self._build_budget_vote(construction)
                      or (bill["phase"] == "submitted" and bill["vote_ready"]))
            self.law_party_choice.configure(state="readonly" if ready and voting else "disabled")
            if voting:
                self.law_party_choice.grid()
            else:
                self.law_party_choice.grid_remove()
            self.law_action_button.configure(text=label)
            self.law_action_button.state(["!disabled"] if ready and command else ["disabled"])
            self.law_action_button.grid()
        else:
            self.law_party_choice.grid_remove()
            self.law_action_button.grid_remove()
        self.selector.configure(state="readonly" if ready else "disabled")

    def _send(self, command):
        if self.busy or self.closing or self.disconnected:
            return
        self.busy = True
        self.notice.set("진행 중…")
        self._update_controls()
        self.engine.commands.put(command)

    def _poll(self):
        if self.closing:
            return
        try:
            command, reply, failure = self.engine.replies.get_nowait()
        except Empty:
            if self.engine.process.poll() is not None and not self.disconnected:
                self.disconnected = True
                self.busy = False
                self.notice.set("오류: 게임 엔진이 종료됐습니다.")
                self._update_controls()
        else:
            self.busy = False
            if failure:
                self.disconnected = True
                self.notice.set("오류: " + failure)
            elif not isinstance(reply, dict) or not isinstance(reply.get("ok"), bool):
                self.disconnected = True
                self.notice.set("오류: 게임 엔진의 응답 형식이 잘못됐습니다.")
            elif not reply["ok"]:
                self.notice.set("오류: " + str(reply.get("error", "게임 엔진이 요청을 거절했습니다.")))
            elif reply.get("status") is not None:
                try:
                    opening = command.startswith(("new ", "load ", "history-open ", "history-load "))
                    if opening:
                        self.law_party.set("")
                    self._show(reply["status"])
                    if opening:
                        choice = self.current["country"]
                        if self._history(self.current):
                            choice = self.HISTORY
                        elif self._industry(self.current):
                            choice = self.FACTORY
                        elif self._budget(self.current):
                            choice += " 예산 시범판"
                        elif self._campaign(self.current):
                            if self.current.get("steel_chain"):
                                choice = self.STEEL
                            else:
                                choice = self.SUPPLY if self.current.get("supply_recovery") else self.CAMPAIGN
                        elif self._economy(self.current):
                            choice = self.ECONOMY if "national" in self.current else self.LEGACY
                        elif self._staples(self.current):
                            choice = self.STAPLES
                        elif self._expansion(self.current):
                            choice = self.EXPANSION
                        elif self._education(self.current):
                            choice = self.EDUCATION
                        elif self._legislature(self.current):
                            choice = self.LEGISLATURE
                        self.country.set(choice)
                    if command.startswith("income-tax "):
                        self.notice.set("소득세 변경을 예약했습니다.")
                    elif command.startswith("spending-cap "):
                        self.notice.set("공공사업 지출 한도를 예약했습니다.")
                    elif command.startswith("public-build-budget "):
                        self.notice.set("건설 예산이 승인됐습니다. 공사는 아직 신청하지 않았습니다.")
                    elif command == "public-build":
                        self.notice.set("건설 신청을 접수했습니다.")
                    elif command == "ore-pact":
                        self.notice.set("광석 관세 면제 협정을 제안했습니다.")
                    elif self._history(self.current) and self.current["country"] is None:
                        self.notice.set("미리 볼 국가를 선택하세요.")
                    else:
                        self.notice.set("저장했습니다." if command.startswith("save ") else "준비됐습니다.")
                except (KeyError, TypeError, ValueError):
                    self.disconnected = True
                    self.notice.set("오류: 게임 엔진에서 잘못된 상태를 받았습니다.")
            else:
                self.notice.set("준비됐습니다.")
            self._update_controls()
        self.root.after(30, self._poll)

    @staticmethod
    def _percent(ppm):
        whole, fraction = divmod(ppm, 10_000)
        return f"{whole}.{fraction:04d}".rstrip("0") if fraction else str(whole)

    @staticmethod
    def _history(status):
        return bool(status and "history" in status)

    @staticmethod
    def _industry(status):
        return bool(status and status.get("scenario") == "industry-v1")

    @staticmethod
    def _budget(status):
        return bool(status and status.get("scenario") == "budget-v1")

    @staticmethod
    def _legislature(status):
        return bool(status and status.get("scenario") in ("law-v1", "education-v1"))

    @staticmethod
    def _education(status):
        return bool(status and status.get("scenario") == "education-v1")

    @staticmethod
    def _campaign(status):
        return bool(status and status.get("scenario") == "campaign-v1")

    @staticmethod
    def _expansion(status):
        return bool(status and status.get("scenario") == "expansion-v1")

    @staticmethod
    def _economy(status):
        return bool(status and status.get("scenario") in ("industrial-economy-v1", "aggregate-economy-v1"))

    @staticmethod
    def _staples(status):
        return bool(status and status.get("scenario") == "staples-v1")

    @staticmethod
    def _basket_text(case):
        return (f"누적 실수령 임금: {case['wage_received']}\n"
                f"가계 잔액: {case['cash']}\n"
                f"식량 구매: {case['groceries_bought']}\n"
                f"의류 구매: {case['clothes_bought']}\n"
                f"목재 부품 구매: {case['fittings_bought']}")

    @classmethod
    def _campaign_can_act(cls, status):
        return cls._campaign(status) and status["can_act"] and status["country"] == status["player_country"]

    @classmethod
    def _campaign_tariff_scope(cls, status):
        return cls._campaign_can_act(status) and "campaign_ore_tariff_allowed" in status

    @classmethod
    def _campaign_spending_scope(cls, status):
        return cls._campaign_can_act(status) and "campaign_spending_cap_allowed" in status

    @staticmethod
    def _seat_label(seat):
        return f"{seat['party']} ({seat['seats']}석)"

    def _selected_bill_party(self, bill):
        chosen = self.law_party.get()
        for seat in bill["seats"]:
            party = seat["party"]
            if (seat["seats"] > 0 and chosen == self._seat_label(seat)
                    and party and not any(char.isspace() for char in party)):
                return party
        return None

    def _law_action(self, status):
        bill = status["law_bill"]
        phase = bill["phase"]
        if phase == "available":
            return ("bill-introduce" if bill["seats"] else None, "법안 발의 후 하루 진행")
        if phase == "submitted" and bill["vote_ready"]:
            party = self._selected_bill_party(bill)
            return ("bill-approve " + party if party else None, "선택 정당으로 표결 후 하루 진행")
        if phase == "approved":
            return ("bill-promulgate", "공포 후 하루 진행")
        if phase in ("submitted", "promulgated"):
            reviewing = phase == "submitted"
            due = bill["next_review" if reviewing else "effective_date"]
            label = "다음 심의일까지 진행" if reviewing else "시행일까지 진행"
            if due:
                # The native cursor is the next date to process, not the
                # last date processed. Include the scheduled day itself.
                days = (date.fromisoformat(due) - date.fromisoformat(status["date"])).days + 1
                if 1 <= days <= 366:
                    return (f"step {days}", label)
            return (None, label)
        return (None, "추가 법안 조치 없음")

    def _bill_text(self, bill, proposal):
        phase = {"available": "발의 전", "submitted": "심의 중", "approved": "가결",
                 "promulgated": "공포됨", "effective": "시행 중", "rejected": "부결"}[bill["phase"]]
        if bill["phase"] == "submitted" and bill["vote_ready"]:
            phase = "표결 가능"
        policy = f"{proposal}: {phase}\n가결 기준: {bill['threshold']}석"
        if bill["seats"]:
            policy += "\n" + " · ".join(f"{s['party']}: {s['seats']}석" for s in bill["seats"])
        else:
            policy += "\n선거 결과 대기 중"
        if bill["next_review"]:
            policy += f"\n다음 심의일: {bill['next_review']}"
        if bill["effective_date"]:
            policy += f"\n시행일: {bill['effective_date']}"
        self.law_party_choice.configure(values=tuple(self._seat_label(s) for s in bill["seats"]))
        return policy

    def _show_history(self, status):
        history, tag = status["history"], status["country"]
        self.history_choice.configure(values=history["countries"])
        self.history_choice.set(tag or "")
        perspective = f"국가 {tag}" if tag else "국가 선택"
        self.heading.set(f"역사 지리 미리보기  |  {perspective}  |  {status['date']}")
        territory = history["territory"]
        self.budget.set((f"육지 프로빈스: {territory['land']}\n"
                         f"행정구역: {territory['administrations']}\n"
                         f"해안 프로빈스: {territory['coastal']}")
                        if territory is not None else "목록에서 미리 볼 국가를 선택하세요.")
        policy = f"자료 ID: {history['dataset']}"
        has_treasury = "treasury" in status
        can_edit_tax = "income_tax_ppm" in status
        if has_treasury:
            budget = (self.budget.get() + f"\n국고: {status['treasury']} · 국가 부채: {status['debt']}"
                      f"\n누적 세입: {status['revenue']} · 누적 경상 비용: {status['expenditure']}")
            if recent := status.get("recent_operating_flow"):
                balance = recent["revenue"] - recent["expenditure"]
                budget += (f"\n최근 7일: 수입 {recent['revenue']} · 경상 비용 "
                           f"{recent['expenditure']} · 수지 {balance:+}")
            unpaid = [(label, status[key]) for key, label in (
                ("unpaid_treasury_wages", "정부 임금"), ("unpaid_bank_interest", "은행 이자")
            ) if status.get(key, 0) > 0]
            if unpaid:
                parts = " · ".join(f"{label} {amount}" for label, amount in unpaid)
                budget += f"\n경상 비용에 포함된 미지급액: {parts}"
            for key, label in (("consumption_tax_revenue", "소비세"),
                               ("dividend_tax_revenue", "배당세"),
                               ("minting_revenue", "주화 발행 수입")):
                if key in status:
                    budget += f"\n기록된 {label}: {status[key]} (세입에 포함)"
            if "weekly_base_minting" in status:
                budget += f"\n향후 7일 기본 주화 발행 예정: {status['weekly_base_minting']}"
            if "government_office_output" in status:
                budget += f"\n정부청사 행정력: {status['government_office_output']}"
            if "national_administration" in status:
                administration = status["national_administration"]
                if administration is None:
                    budget += "\n국가 행정력·징수 손실률: 자료 부족"
                else:
                    waste = self._percent(administration["direct_tax_waste_ppm"])
                    budget += (f"\n국가 행정력: 공급 {administration['generated']} · "
                               f"사용 {administration['committed']} · 잔여 {administration['balance']}"
                               f"\n행정력 부족에 따른 임금세·배당세 징수 손실률: {waste}%")
            budget += self._tariff_budget_line(status)
            if works := status.get("public_works"):
                budget += f"\n누적 공사 지급액: {works['invoice_paid']}"
            self.budget.set(budget)
        if can_edit_tax:
            pending = status["pending_income_tax_ppm"]
            if law := status.get("taxation_law"):
                label = next((name for name, key in self.TAX_LEVELS.items()
                              if key == status.get("income_tax_level")), "")
                self.tax_level.set(label)
                policy += (f"\n과세법: {self.TAX_LAWS.get(law, law)}"
                           f"\n임금세 단계: {label or '직접 지정'} · "
                           f"임금세율: {self._percent(status['income_tax_ppm'])}%")
            else:
                policy += f"\n소득세율: {self._percent(status['income_tax_ppm'])}%"
            if pending is not None:
                policy += (f"\n소득세 예약: {self._percent(pending)}% "
                           f"({status['pending_income_tax_date']} 시행)")
            self.tax.set(self._percent(status["income_tax_ppm"] if pending is None else pending))
        if grain_trade := status.get("grain_trade"):
            tariff = self._percent(grain_trade["tariff_ppm"])
            self.tariff.set(tariff)
            policy += f"\n곡물 수입 관세율: {tariff}% · 누적 관세 수입: {grain_trade['duties_paid']}"
        if works := status.get("public_works"):
            cap = works["daily_cap"]
            self.spending.set(str(cap))
            if works["commissioned"]:
                phase = "준공"
            elif works["ordered"] and works["paid_work"] == works["required_work"]:
                phase = "준공 대기"
            elif cap < works["invoice_per_work"]:
                phase = "일시정지" if works["ordered"] else "발주 대기"
            elif not works.get("funding_ready", True):
                phase = "국고 부족으로 일시정지" if works["ordered"] else "국고 부족으로 발주 대기"
            else:
                phase = "공사 중" if works["ordered"] else "자동 발주 대기"
            policy += (f"\n운송 기반시설: {phase} · 공사 {works['paid_work']}/{works['required_work']}"
                       f"\n일간 한도: {cap} · 작업 1회 비용: {works['invoice_per_work']}")
        self.policy.set(policy)
        economy = history["economy"]
        if economy is None:
            market = "경제 자료 없음. 시작 파일에 입력된 지역에만 표시됩니다."
        else:
            market = (f"자료가 있는 프로빈스: {economy['covered_provinces']}/{territory['land']}\n"
                      f"입력 지역의 인구: {economy['people']}명\n"
                      f"식량 재고: {economy['food_stock']}\n"
                      f"가계 잔액: {economy['household_cash']} · 판매자 잔액: {economy['seller_cash']}")
            if economy.get("mills"):
                market += f"\n식량 작업장: {economy['mills']}곳 · 원료 곡물: {economy['grain_stock']}"
                if economy.get("grain_in_transit"):
                    market += f" · 운송 중: {economy['grain_in_transit']}"
                market += f"\n이번 달 가공식품 생산: {economy['mill_output_this_month']}"
            if farms := economy.get("grain_farm"):
                market += (f"\n곡물 농장: {farms['sites']}곳 · 누적 수확: {farms['harvested']} "
                           f"· 출하 가능: {farms['saleable']}")
            if copper := economy.get("copper_telephone"):
                market += (f"\n구리 누적 채굴: {copper['copper_extracted']} · 판매액: {copper['copper_sale_receipts']}"
                           f"\n전화기 누적 생산: {copper['telephones_made']} · 판매액: {copper['telephone_sale_receipts']}")
            if prices := economy.get("local_food_prices"):
                low, high = prices["minimum"], prices["maximum"]
                price = str(low) if low == high else f"{low}~{high}"
                market += (f"\n변동가 지역의 식품 단가: {price} "
                           f"· 전날 살 돈은 있었지만 못 산 양: {prices['purchase_gap']}")
        self.market.set(market)
        if status.get("taxation_law"):
            scope = "단계를 제출하면서 처리하는 하루의 급여에는 현재 세율을 씁니다."
        elif can_edit_tax:
            scope = "직접 입력한 소득세율은 다음 달 첫날부터 적용됩니다."
        else:
            scope = "이 국가에는 소득세를 조작할 수 있는 정부 자료가 없습니다."
        self.diplomacy.set(scope + " 식량 생산·임금·구매는 입력된 지역에서 자동으로 처리됩니다.")
        market_title = "지역 식량·산업 시장" if economy and economy.get("copper_telephone") else "지역 식량 시장"
        titles = ("영토·국고" if has_treasury else "선택 국가의 영토",
                  "자료·소득세" if can_edit_tax else "시작 자료", market_title, "미리보기 범위")
        for card, title in zip(self.cards, titles):
            card.configure(text=title)
        self.current = status

    @staticmethod
    def _tariff_budget_line(status):
        return (f"\n누적 관세 수입: {status['tariff_revenue']} (수입에 포함)"
                if "tariff_revenue" in status else "")

    def _show(self, status):
        if "national" in status:
            self._show_national(status)
            return
        if self._history(status):
            self._show_history(status)
            return
        factory = self._industry(status)
        expansion = self._expansion(status)
        staples = self._staples(status)
        economy = self._economy(status)
        campaign = self._campaign(status)
        recovery = status.get("supply_recovery") if campaign else None
        steel = status.get("steel_chain") if campaign else None
        perspective = self.FACTORY if factory else f"국가 {status['country']}"
        if steel:
            perspective += " · 철강·건설 시범판"
        elif campaign:
            perspective += " · 공급망 복구 시범판" if recovery else " · 공동 캠페인"
        elif expansion:
            perspective += " · 민간 증설 시범판"
        elif economy:
            perspective += " · 산업·가계·재정"
        elif staples:
            perspective += " · 가계 소비 시범판"
        elif self._budget(status):
            perspective += " · 예산 시범판"
        elif self._education(status):
            perspective += " · 교육 시범판"
        elif self._legislature(status):
            perspective += " · 입법 시범판"
        headline = f"{perspective}  |  {status['date']}  |  진행 기록 {status['commit']}"
        construction = self._build_quote(status)
        cost_label = "누적 비용(공사비 별도)" if construction else "누적 지출"
        budget = (f"국고: {status['treasury']}\n"
                  f"누적 수입: {status['revenue']}\n"
                  f"{cost_label}: {status['expenditure']}\n"
                  f"부채: {status['debt']}")
        budget += self._tariff_budget_line(status)
        elected_spending = self._campaign_spending_scope(status)
        if self._budget(status) or elected_spending:
            cap = status["civilian_spending_cap"]
            pending = status["pending_civilian_spending_cap"]
            default_cap = status["campaign_spending_cap_max"] if elected_spending else None
            shown_cap = cap if cap is not None else default_cap
            budget += f"\n공공사업 하루 한도: {shown_cap if shown_cap is not None else '미설정'}"
            budget += f"\n공공사업 누적 지급: {status['public_program_paid']}"
            if pending is not None:
                budget += f"\n예약 한도: {pending} ({status['pending_civilian_spending_date']} 시행)"
            self.spending.set(str(pending if pending is not None else shown_cap or 0))
        if construction:
            state = construction["state"]
            if self._campaign(status):
                budget += ("\n건설 예산: 승인됨" if construction["budget_approval"] == "approved"
                           else "\n건설 예산: 승인 전")
            label = {"available": "미신청", "queued": "신청 접수",
                     "paid": "공사비 지급 완료", "commissioned": "준공"}[state]
            budget += f"\n공공 공구공장: {label}"
            if state in ("available", "queued"):
                budget += (f"\n국고 공사비 {construction['invoice']} · 보유 최소액 {construction['treasury_reserve']}"
                           f"\n필요 철강 {construction['steel_required']} "
                           f"(예상 시공사 구매비 {construction['steel_purchase_cost']})")
                if state == "queued":
                    held = construction["contractor_steel"]
                    budget += f" · 확보 {held}"
                    if steel and held < construction["steel_required"]:
                        budget += "\n철강 조달 대기"
                elif self._steel_shortfall(steel, construction):
                    budget += "\n철강 생산 대기"
            else:
                budget += f" · 지급 {construction['invoice_paid']}"
                if state == "commissioned":
                    budget += f" · 설비 용량 {construction['commissioned_capacity']}"
        if factory:
            policy = ("광석을 투입해 식량을 생산합니다.\n"
                      "광석이 부족하면 생산이 멈춥니다.")
            market = (f"공장 광석 재고: {status['ore_stock']}\n"
                      f"배치당 필요한 광석: {status['ore_per_batch']}\n"
                      f"공장 식량 재고: {status['food_stock']}\n"
                      f"누적 생산 배치: {status['production_batches']}\n"
                      + ("현재 광석 부족" if status["ore_insufficient"] else "배치에 필요한 광석 있음"))
            diplomacy = (f"공공사업 지급처 잔액: {status['public_works_cash']}\n"
                         "실제 국고 지급액을 보여줍니다.\n"
                         "일정 금액은 국고에 남겨 둡니다.")
            titles = ("재정", "생산 조건", "공장 재고·생산", "공공사업 지급")
        elif economy:
            data = status["economy"]
            budget += (f"\n국채 원금 {data['bond']} · 미지급 이자 {data['arrears']}"
                       f"\n오늘 상환 예정 {data['due']} · 공공사업 지급 {data['public_paid']}")
            budget += f"\n행정력 {data['office_output']} · 관청 종이 재고 {data['paper']}"
            rate = status["income_tax_ppm"]
            pending = status["pending_income_tax_ppm"]
            self.tax.set(self._percent(rate if pending is None else pending))
            law = {"interventionism": "개입주의", "industry_banned": "산업 금지",
                   "extraction_economy": "자원 수탈 경제"}.get(data["law"], data["law"])
            policy = (f"{law} · 소득세 {self._percent(rate)}%\n"
                      "세율을 올리면 실수령 임금이 줄어듭니다.\n"
                      "실제 세수는 고용과 임금 지급에 따라 달라집니다.")
            if pending is not None:
                policy += f"\n{status['pending_income_tax_date']}부터 {self._percent(pending)}% 시행"
            names = {"steel": "철강", "tools": "공구", "clothes": "의류",
                     "groceries": "식품", "furniture": "가구", "engines": "엔진"}
            if grid := data.get("power"):
                policy += (f"\n전일 발전 {grid['generated']} · 송전 손실 {grid['loss']} · 잉여 {grid['curtailed']}"
                           f"\n수전 {grid['delivered']} / 요청 {grid['requested']} · 부족 {grid['shortfall']}"
                           f"\n누적 수전 {grid['total_delivered']} · 전기료 {grid['total_paid']}")
            methods = {"arc": "전기로", "electric_sewing": "전동 재봉", "steam_engines": "증기기관",
                       "crucible": "도가니", "converter": "전로", "wooden": "목제",
                       "machined": "기계 가공", "loom": "직기", "power_loom": "동력 직기",
                       "bakery": "제빵", "leavened": "팽창제", "fittings": "가구 조립",
                       "": "가동 전"}
            market = "\n".join(
                f"{names[good]} · {methods.get(row['method'], row['method'])} · "
                f"{row['batches']}회 · 재고 {row['stock']} · 단가 {row['price']}"
                for good, row in data["lines"].items())
            annex = "준공" if data["annex_open"] else f"대금 지급 {data['annex_paid']}/{data['annex_total']}회"
            market += f"\n제빵공장 증설 · {annex}"
            living = data["living_bp"]
            score = "첫 주 집계 중" if living is None else f"{living / 100:.2f} (기준 100)"
            diplomacy = (f"취업 {data['employed']}명 · 실업 {data['unemployed']}명\n"
                         f"생활수준 {score}\n"
                         f"추가 소비 가능 {data['upgraded']}명 / 집계 {data['observed']}명\n"
                         "식품·의류·연료를 충족한 뒤 가구를 구매합니다.")
            overdue = sum(row["wage_debt"] for row in data["lines"].values())
            if overdue:
                diplomacy += f"\n공장 체불 임금 {overdue}"
            titles = ("재정과 국채", "소득세와 가계", "마지막 공정과 누적 생산", "고용과 주간 생활수준")
        elif staples:
            basket = status["household_staples"]
            policy = ("식량과 의류 우선\n"
                      "예산이 남고 재고가 있으면 목재 부품도 구매합니다.\n"
                      "구매 수량은 누적입니다.")
            market = self._basket_text(basket["necessities_only"])
            diplomacy = self._basket_text(basket["with_discretionary"])
            titles = ("재정", "구매 순서", "낮은 임금 가계", "높은 임금 가계")
        elif expansion:
            result = status["private_expansion"]
            capacity = result["commissioned_capacity"]
            paid = result["paid_construction"]
            if capacity:
                construction_state = "준공 완료"
            elif paid:
                construction_state = "준공 대기"
            else:
                construction_state = "증설 대기"
            policy = (f"{construction_state}\n"
                      f"공사비 지급: {paid}\n"
                      f"준공 설비 용량: {capacity}\n"
                      f"시공사 철강 재고: {result['builder_steel']}")
            market = (f"식량 업체 잔액: {result['maker_cash']}\n"
                      f"누적 판매대금: {result['sales_receipts']}\n"
                      f"증설 설비 생산 횟수: {result['expansion_batches']}\n"
                      f"식량 재고: {result['food_stock']}")
            employment = "고용됨" if result["new_worker_employed"] else "미고용"
            diplomacy = (f"신규 직원: {employment}\n"
                         f"신규 직원 지갑 잔액: {result['new_worker_cash']}")
            titles = ("재정", "민간 공사", "식량 생산·판매", "고용")
        elif self._campaign(status):
            acting = self._campaign_can_act(status)
            budget += f"\n플레이어 조작 국가: {status['player_country']}"
            policy = f"소득세율: {self._percent(status['income_tax_ppm'])}%"
            pending = status["pending_income_tax_ppm"]
            if pending is not None:
                policy += f"\n소득세 예약: {self._percent(pending)}% ({status['pending_income_tax_date']} 시행)"
            if acting and "law_bill" in status:
                policy += "\n" + self._bill_text(status["law_bill"], "최저임금 법안")
                self.tax.set(self._percent(status["income_tax_ppm"]))
            else:
                policy += "\n조회 전용"
            market = (f"도착 광석: {status['delivered_ore']}\n"
                      f"운송 중 광석: {status['in_transit_ore']}")
            chain = status.get("supply_chain") if acting else None
            if steel:
                market = (f"누적 석탄 채굴: {steel['coal_mined']}\n"
                          f"제강소 재고: 철 {steel['mill_iron_stock']} · 석탄 {steel['mill_coal_stock']}\n"
                          f"철강 재고: {steel['steel_stock']}\n"
                          f"철강 생산: {steel['steel_produced']} · 누적 수량\n"
                          f"제강소 판매대금: {steel['steel_receipts']}")
            elif recovery:
                route = {"rail": "철도", "closed": "없음", "road": "도로 우회"}[recovery["route"]]
                market = (f"신규 운송 경로: {route}\n"
                          f"전체 운송 중 광석: {status['in_transit_ore']}\n"
                          f"도로 운송 중 광석: {recovery['road_in_transit_ore']}\n"
                          f"도로 운임 지급: {recovery['road_freight_paid']}\n"
                          f"A 제철소 광석 재고: {recovery['ore_stock']}\n"
                          f"철 생산 횟수: {recovery['iron_batches']} · 철 판매대금: {recovery['smelter_receipts']}")
            elif chain:
                waiting = {"construction": "공구공장 준공 대기", "iron": "철 부족",
                           "wood": "목재 부족", "staff": "인력 부족",
                           "none": None}.get(chain.get("tools_waiting_for"))
                market = (f"운송 중 광석: {status['in_transit_ore']}"
                          f"\n제철소 재고: 광석 {chain['ore_stock']} · 철 {chain['iron_stock']}"
                          f"\n공구공장 재고: 철 {chain['factory_iron_stock']} · 목재 {chain['factory_wood_stock']}"
                          f" · 공구 {chain['tools_stock']}"
                          f"\n목재 공급자 잔액 {chain['wood_seller_cash']}")
                if waiting:
                    market += f" · {waiting}"
                harvested = chain.get("logs_harvested")
                tool_wood = chain.get("toolworks_wood_bought")
                mill_wood = chain.get("mill_wood_bought")
                boards = chain.get("mill_boards_produced")
                if None not in (harvested, tool_wood, mill_wood, boards):
                    market += (f"\n벌목 {harvested} · 원목 확보: 공구공장 {tool_wood} · 제재소 {mill_wood}"
                               f" · 판재 생산 {boards}")
                tools_sold = chain.get("tools_sold")
                buyer_output = chain.get("tool_buyer_output_stock")
                if tools_sold is not None and buyer_output is not None:
                    market += f"\n공구 판매량 {tools_sold} · 목공소 목재 부품 재고 {buyer_output}"
                    board_receipts = chain.get("board_vendor_receipts")
                    if board_receipts is not None:
                        market += f" · 판재 판매대금 {board_receipts}"
                fittings_bought = chain.get("household_fittings_bought")
                fittings_receipts = chain.get("fittings_sales_receipts")
                if fittings_bought is not None and fittings_receipts is not None:
                    market += f"\n가계 부품 구매 {fittings_bought} · 목공소 판매대금 {fittings_receipts}"
            pact = status.get("ore_trade_pact")
            if self._campaign_tariff_scope(status):
                tariff = self._percent(status["tariff_ppm"])
                limit = self._percent(status["max_tariff_ppm"])
                self.tariff.set(tariff)
                effective = " · 협정 적용 관세: 0%" if pact and pact["state"] == "active" else ""
                market = (f"광석 수입 관세: {tariff}% (상한 {limit}%){effective}"
                          f" · 누적 관세 징수: {status['paid_duty']}\n" + market)
            role = "플레이어" if status["peer_is_player"] else "조회 전용"
            diplomacy = (f"{status['peer_country']} · {role}\n"
                         f"국고: {status['peer_treasury']}\n"
                         f"소득세율: {self._percent(status['peer_income_tax_ppm'])}%")
            if pact:
                phase = {"available": "미제안", "proposed": "B 비준 대기",
                         "ratified": "양국 비준 완료", "active": "발효"}[pact["state"]]
                diplomacy += f"\n양국 광석 관세 면제: {phase}"
                if pact["effective_date"]:
                    diplomacy += f" ({pact['effective_date']})"
            wars = status.get("wars")
            if wars is not None:
                labels = {"active": "전쟁 중", "armistice": "휴전 중"}
                current = " · ".join(f"{war['opponent']} ({labels[war['state']]})" for war in wars)
                diplomacy += f"\n현재 분쟁: {current or '없음'}"
            peer_pending = status["peer_pending_income_tax_ppm"]
            if peer_pending is not None:
                diplomacy += (f"\n소득세 예약: {self._percent(peer_pending)}% "
                              f"({status['peer_pending_income_tax_date']} 시행)")
            market_title = "제강·자재 조달" if steel else "광석 운송·생산" if recovery else "공동 교역"
            titles = ("재정", "소득세·의회", market_title, "다른 나라")
        elif self._legislature(status):
            proposal = "공립학교 법안" if self._education(status) else "최저임금 법안"
            policy = self._bill_text(status["law_bill"], proposal)
            if self._education(status):
                education = status["education"]
                market = (f"현지 운영 인력: {education['local_staff']}명\n"
                          f"운영 가능 정원: {education['usable_slots']}\n"
                          f"학교 운영자 잔액: {education['operator_cash']}\n"
                          f"운영 인력 지갑 잔액: {education['staff_cash']}")
                diplomacy = (f"학교 지역: {education['school_primary']}명\n"
                             f"비편입 비교 지역: {education['comparison_primary']}명")
                titles = ("재정", "교육 법안·의석", "학교 운영", "초등교육 이상 취득")
            else:
                minimum = status["minimum_monthly_contract_wage"]
                policy += f"\n월 최저임금: {minimum if minimum else '없음'}"
                market = "새 근로계약에 적용합니다. 기존 계약의 임금은 자동으로 바뀌지 않습니다."
                diplomacy = "선출 의회에서 지지 정당을 명시적으로 골라 표결합니다."
                titles = ("재정", "최저임금 법안·의석", "근로계약 적용", "의회 조작")
        else:
            policy = (f"무역법: {status['law']}\n"
                      f"수입 관세율: {self._percent(status['tariff_ppm'])}%\n"
                      f"법정 상한: {self._percent(status['max_tariff_ppm'])}%\n"
                      f"소득세율: {self._percent(status['income_tax_ppm'])}%")
            pending_tax = status["pending_income_tax_ppm"]
            if pending_tax is not None:
                policy += (f"\n예약: {self._percent(pending_tax)}% "
                           f"({status['pending_income_tax_date']} 시행)")
            market = (f"광석 시세: {status['ore_price']}\n"
                      f"수입업자 도착 광석: {status['delivered_ore']}\n"
                      f"운송 중 광석: {status['in_transit_ore']}\n"
                      f"납부된 광석 관세(수입에 포함): {status['paid_duty']}")
            diplomacy = "\n".join(f"{war['opponent']}: {war['state']}" for war in status["wars"])
            titles = ("재정", "법률·관세·세금", "광석 시장", "외교")
        for card, title in zip(self.cards, titles):
            card.configure(text=title)
        self.heading.set(headline)
        self.budget.set(budget)
        self.policy.set(policy)
        self.market.set(market)
        self.diplomacy.set(diplomacy or "현재 분쟁 없음.")
        if not (factory or expansion or staples or economy or self._legislature(status) or self._campaign(status)):
            self.tariff.set(self._percent(status["tariff_ppm"]))
            self.tax.set(self._percent(status["income_tax_ppm"] if pending_tax is None else pending_tax))
        self.current = status

    def new(self):
        if self.country.get() == self.HISTORY:
            self._file("history-open", filedialog.askopenfilename(
                parent=self.root, title="역사 시작 자료 열기",
            ))
        else:
            self._send("new " + self._protocol_tag(self.country.get()))

    def step(self):
        if self.current:
            self._send("step 1")

    def propose_ore_pact(self):
        pact = self.current.get("ore_trade_pact") if self._campaign_can_act(self.current) else None
        if pact and pact["can_propose"]:
            self._send("ore-pact")

    def set_tariff(self):
        if (not self.current or self._industry(self.current) or self._legislature(self.current)
                or self._expansion(self.current) or self._staples(self.current) or self._economy(self.current)):
            return
        if self._history(self.current) and "grain_trade" not in self.current:
            return
        shared = self._campaign(self.current)
        if shared and (not self._campaign_tariff_scope(self.current)
                       or not self.current["campaign_ore_tariff_allowed"]):
            return
        limit = self.current["max_tariff_ppm"] // 10_000 if shared else 100
        value = self.tariff.get().strip()
        if not value or not value.isascii() or not value.isdecimal() or len(value) > 3 or int(value) > limit:
            self.notice.set(f"오류: 관세율을 0부터 {limit} 사이의 정수로 입력하세요.")
            return
        self._send("tariff " + value)

    def _update_tax_level_preview(self):
        status = self.current or {}
        level = self.TAX_LEVELS.get(self.tax_level.get())
        rate = status.get("wage_tax_rates_ppm", {}).get(level)
        if (rate is None or level == status.get("income_tax_level")
                or status.get("pending_income_tax_ppm") is not None):
            self.tax_level_preview.grid_remove()
            return
        self.tax_level_preview.configure(
            text=f"선택한 기본 임금세율: {self._percent(rate)}% · 제출 후 다음 급여부터")
        self.tax_level_preview.grid()

    def _consumption_tax_items(self):
        status = self.current or {}
        tax = status.get("consumption_tax", {})
        items = {self.TAX_GOODS.get(row["good"], row["good"]): row
                 for row in tax.get("goods", [])}
        return tax, items

    def _update_consumption_tax(self):
        tax, items = self._consumption_tax_items()
        if not items:
            self.consumption_good.set("")
            self.consumption_box.grid_remove()
            return
        self.consumption_box.grid()
        self.consumption_choice.configure(values=tuple(items))
        if self.consumption_good.get() not in items:
            self.consumption_good.set(next(iter(items)))
        row = items[self.consumption_good.get()]
        ready = not (self.busy or self.closing or self.disconnected)
        self.consumption_choice.configure(state="readonly" if ready else "disabled")
        self.consumption_button.state(["!disabled"] if ready and (row["active"] or row["can_add"])
                                      else ["disabled"])
        rate = self._percent(tax["rate_ppm"])
        available = tax["authority_available"]
        if row["active"]:
            self.consumption_button.configure(text="해제 후 하루 진행")
            explanation = f"부과 중: 가계 구매액의 {rate}% · 해제 시 권위 {row['cost']} 반환"
        else:
            self.consumption_button.configure(text="부과 후 하루 진행")
            reason = "구매 주문이 있으면 적용" if row["can_add"] else "권위 부족"
            explanation = f"가계 구매액의 {rate}% · 권위 {row['cost']} 필요 · {reason}"
        self.consumption_preview.configure(text=f"{explanation} (가용 권위 {available}) · 다음 날 구매부터 반영")

    def set_consumption_tax(self):
        _, items = self._consumption_tax_items()
        row = items.get(self.consumption_good.get())
        if row and (row["active"] or row["can_add"]):
            action = "remove" if row["active"] else "add"
            self._send(f"consumption-tax {action} {row['good']}")

    def set_government_wages(self):
        status = self.current or {}
        active = status.get("government_wage_level")
        level = self.TAX_LEVELS.get(self.government_wage_choice.get())
        if active and level and level != active:
            self._send("government-wages " + level)

    def set_income_tax(self):
        if (not self.current or self._industry(self.current) or self._legislature(self.current)
                or self._expansion(self.current) or self._staples(self.current)
                or "pending_income_tax_ppm" not in self.current
                or self.current["pending_income_tax_ppm"] is not None):
            return
        if "national" in self.current or (self._history(self.current) and self.current.get("taxation_law")):
            level = self.TAX_LEVELS.get(self.tax_level.get())
            if level and level != self.current.get("income_tax_level"):
                self._send("tax-level " + level)
            return
        value = self.tax.get().strip()
        if not re.fullmatch(r"[0-9]{1,3}(?:\.[0-9]{1,4})?", value):
            self.notice.set("오류: 소득세율을 0~100 사이 숫자로 입력하세요. 소수점 아래 네 자리까지 가능합니다.")
            return
        whole, _, fraction = value.partition(".")
        if int(whole) * 10_000 + int(fraction.ljust(4, "0")) > 1_000_000:
            self.notice.set("오류: 소득세율은 100%를 넘을 수 없습니다.")
            return
        if self._campaign(self.current):
            if not self._campaign_can_act(self.current) or not self.current["campaign_tax_allowed"]:
                return
            party = self._selected_bill_party(self.current["law_bill"])
            if not party:
                return
            self._send("income-tax " + value + " " + party)
        else:
            self._send("income-tax " + value)

    def set_spending_cap(self):
        if self._history(self.current) and "public_works" in self.current:
            value = self.spending.get().strip()
            if not value or not value.isascii() or not value.isdecimal() or len(value) > 7 or int(value) > 1_000_000:
                self.notice.set("오류: 한도를 0부터 1000000 사이의 정수로 입력하세요.")
                return
            self._send("public-works " + value)
            return
        elected = self._campaign_spending_scope(self.current)
        if not (elected or self._budget(self.current)) or self.current["pending_civilian_spending_cap"] is not None:
            return
        limit = self.current["campaign_spending_cap_max"] if elected else 1_000_000
        value = self.spending.get().strip()
        if not value or not value.isascii() or not value.isdecimal() or len(value) > 7 or int(value) > limit:
            self.notice.set(f"오류: 하루 지출 한도를 0부터 {limit} 사이의 정수로 입력하세요.")
            return
        if elected:
            if not self.current["campaign_spending_cap_allowed"]:
                return
            party = self._selected_bill_party(self.current["law_bill"])
            if not party:
                return
            self._send("spending-cap " + value + " " + party)
        else:
            self._send("spending-cap " + value)

    def _build_quote(self, status):
        if self._budget(status) or self._campaign_can_act(status):
            return status.get("public_construction")
        return None

    @staticmethod
    def _build_budget_vote(quote):
        return bool(quote and quote["state"] == "available"
                    and quote.get("budget_approval") == "available" and quote["budget_vote_allowed"])

    @staticmethod
    def _steel_shortfall(steel, quote):
        return bool(steel and steel["steel_stock"] + quote["contractor_steel"] < quote["steel_required"])

    def _build_action(self, status, quote):
        build_label = "건설 신청 후 하루 진행"
        if not quote or quote["state"] != "available":
            return None, build_label
        if self._campaign(status) and quote["budget_approval"] != "approved":
            party = self._selected_bill_party(status["law_bill"]) if self._build_budget_vote(quote) else None
            return ("public-build-budget " + party if party else None), "건설 예산 표결 후 하루 진행"
        if self._steel_shortfall(status.get("steel_chain"), quote):
            return None, "철강 생산 대기"
        return "public-build", build_label

    def public_build(self):
        command, _ = self._build_action(self.current, self._build_quote(self.current))
        if command:
            self._send(command)

    def advance_bill(self):
        if self._legislature(self.current) or self._campaign_can_act(self.current):
            command, _ = self._law_action(self.current)
            if command:
                self._send(command)

    def _file(self, verb, path):
        if not path:
            return
        if "\n" in path or "\r" in path or path != path.strip():
            self.notice.set("오류: 저장 경로에는 줄바꿈이나 앞뒤 공백을 넣을 수 없습니다.")
            return
        self._send(verb + " " + path)

    def save(self):
        if (not self.current or self.busy or self.closing or self.disconnected
                or (self._history(self.current) and self.current["country"] is None)):
            return
        self._file("save", filedialog.asksaveasfilename(
            parent=self.root, title="시나리오 저장", defaultextension=".vic25",
        ))

    def load(self):
        if self.busy or self.closing or self.disconnected:
            return
        choice = self.country.get()
        verb = "history-load" if choice == self.HISTORY else "load " + self._protocol_tag(choice)
        self._file(verb, filedialog.askopenfilename(parent=self.root, title="시나리오 불러오기"))

    def close(self):
        if self.closing:
            return
        self.closing = True
        self._update_controls()
        self.engine.commands.put("quit")
        deadline = monotonic() + 1

        def finish():
            child = self.engine.process
            if child.poll() is None and monotonic() < deadline:
                self.root.after(30, finish)
                return
            if child.poll() is None:
                child.kill()
                child.wait()
            self.root.destroy()

        finish()


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python scripts/play_panel.py <vic25_play path>")
    root = None
    try:
        root = tk.Tk()
        PlayPanel(root, sys.argv[1])
    except (OSError, tk.TclError) as exc:
        if root is not None:
            root.destroy()
        raise SystemExit(f"VIC2.5 화면을 열지 못했습니다: {exc}") from exc
    root.mainloop()


if __name__ == "__main__":
    main()
