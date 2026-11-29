#include "vic25/p0_daily.hpp"
#include "vic25/daily_snapshot.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace vic25;

static void need(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
static daily::DayIndex day(daily::Date d) {
    return daily::to_day_index(d);
}
static const phasec::IntegratedWorld& actual(const daily::World& world) {
    return world.engine().base().core().core();
}
static phasec::P2Clause clause(
        std::string id,std::string target,phasec::P2ClauseKind type,
        std::int64_t value) {
    return {std::move(id),std::move(target),type,value};
}
struct Scenario {
    phasegh::World gh{24000};
    Scenario() {
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"RA","A");
        geo.seed_unit(11,"A","Capital");
        geo.seed_assignment(1,11);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",1000);
        c.seed_government("A","HEAD_A","PM_A",5,3);
        c.seed_p1_constitution("A",{
            phasec::P1GovernancePrinciple::presidential_republic,
            phasec::P1PowerDistribution::universal_vote,
            phasec::P1LegislatureKind::unicameral,"constitution:A"});
        c.p4_register_party({"PARTY_A","A","CANDIDATE_A",900'000,true,true});
        c.p4_register_party({"PARTY_B","A","CANDIDATE_B",100'000,true,true});
        const auto jan2=day({2000,1,2});
        const auto jan2004=day({2004,1,1});
        c.p4_seed_contest({"A-HOUSE","A","national","old-house-election-law",
            phasec::P4Office::legislature,
            phasec::P4BallotMethod::list_dhondt,
            phasec::P4TermMode::restart_after_poll,
            48,1'000'000,5,jan2004,jan2004,-1,true,true,false});
        c.p4_seed_contest({"A-HEAD","A","national","old-head-election-law",
            phasec::P4Office::head_of_state,
            phasec::P4BallotMethod::plurality,
            phasec::P4TermMode::restart_after_poll,
            1,1'000'000,1,jan2,jan2,-1,false,true,false});
        auto& p=c.seed_population();
        const auto h=p.household_profile({"RA","shared","shared",100});
        const auto e=p.economic_profile({
            "RA","worker","wage","employee",p.default_education()});
        const auto d=p.demographic_profile({
            "RA",24000-360,phaseb::Sex::female,"c","r",
            "citizen","free",p.default_health(),phaseb::Service::civilian});
        p.seed_population(d,e,h,100,1);
        phasec::P2BaseLaw law;
        law.id="TERM-LAW-V1";law.country="A";
        law.domain="elected_office_terms";law.scope="national";
        law.base_choice="constitutional-term-act";
        law.legal_basis="legal:term-enactment";
        law.tier=phasec::P2NormTier::statute;
        law.clauses={
            clause("house-term","A-HOUSE",phasec::P2ClauseKind::term_months,48),
            clause("house-cycle","A-HOUSE",phasec::P2ClauseKind::term_cycle_mode,0),
            clause("house-dissolve","A-HOUSE",
                   phasec::P2ClauseKind::dissolution_authorized,1),
            clause("head-term","A-HEAD",phasec::P2ClauseKind::term_months,1),
            clause("head-cycle","A-HEAD",phasec::P2ClauseKind::term_cycle_mode,0),
            clause("head-dissolve","A-HEAD",
                   phasec::P2ClauseKind::dissolution_authorized,0),
            clause("head-consecutive","A-HEAD",
                   phasec::P2ClauseKind::max_consecutive_terms,1)
        };
        c.p2_seed_base(std::move(law));
        gh.validate();
    }
};

static phasec::P2Bill bill_for(
        const std::string& bill_id,phasec::P2BillAction kind,
        std::int64_t effective) {
    phasec::P2Bill bill;
    bill.id=bill_id;bill.country="A";bill.proposer="PM_A";
    bill.action=kind;bill.effective_day=effective;
    bill.legal_basis="act:"+bill_id;
    return bill;
}

static void exact_day_law_enactment_amendment_and_repeal() {
    Scenario state;
    auto world=daily::World::adopt(std::move(state.gh),401);
    const auto start_cash=actual(world).cash("A");
    const auto start_population=actual(world).people().population();
    phasegh::World::Plan day1;
    day1[9].push_back([today=day({2000,1,1})](phasegh::Stage& gh){
        auto& c=gh.phase_c();
        c.hold_country_election("A",100,0,{{"PARTY_A",100}});
        auto bill=bill_for("EXTEND-HOUSE",phasec::P2BillAction::attach_amendment,
                           day({2000,1,3}));
        bill.proposed_amendment={
            "AMEND-HOUSE","TERM-LAW-V1","agreement:house-terms","term-overrides",
            {clause("extra-house","A-HOUSE",phasec::P2ClauseKind::term_months,60)}
        };
        c.p2_submit_bill(bill,today);
        c.p2_approve_bill("EXTEND-HOUSE",{"PARTY_A"});
        c.p2_promulgate_bill("EXTEND-HOUSE","HEAD_A",today);
    });
    world.advance_day(day1);
    need(actual(world).p2_has_due(day({2000,1,3}))&&
         actual(world).p4_contest("A-HOUSE").term_months==48,
         "P2 promulgation changed law before its effective day");

    const auto first_save=daily::SnapshotCodec::encode(world);
    auto replay=daily::SnapshotCodec::decode(first_save);
    need(daily::SnapshotCodec::encode(replay)==first_save,
         "P2 pending amendment was not saved byte-for-byte");
    world.advance_day();replay.advance_day(); // Jan 2; head election
    need(actual(world).p4_contest("A-HOUSE").term_months==48,
         "P2 law became effective a day early");
    world.advance_day();replay.advance_day(); // Jan 3; amendment
    need(actual(world).p4_contest("A-HOUSE").term_months==60&&
         actual(world).p2_amendment_active("AMEND-HOUSE")&&
         actual(world).p4_contest("A-HOUSE").next_poll_day==
             day({2004,1,1})&&
         daily::SnapshotCodec::encode(world)==
             daily::SnapshotCodec::encode(replay),
         "P2 amendment failed to preserve incumbent term and deterministic replay");

    phasegh::World::Plan revoke;
    revoke[9].push_back([today=day({2000,1,4})](phasegh::Stage& gh){
        auto& c=gh.phase_c();
        auto bill=bill_for("REVOKE-HOUSE",
                          phasec::P2BillAction::repeal_amendment,
                          day({2000,1,5}));
        bill.target_id="AMEND-HOUSE";
        c.p2_submit_bill(bill,today);
        c.p2_approve_bill("REVOKE-HOUSE",{"PARTY_A"});
        c.p2_promulgate_bill("REVOKE-HOUSE","CANDIDATE_A",today);
    });
    world.advance_day(revoke); // Jan 4
    world.advance_day(); // Jan 5
    need(!actual(world).p2_amendment_active("AMEND-HOUSE")&&
         actual(world).p4_contest("A-HOUSE").term_months==48&&
         actual(world).p2_history().size()==2&&
         actual(world).cash("A")==start_cash&&
         actual(world).people().population()==start_population,
         "P2 amendment repeal must restore base law without creating resources");
}

static void elected_head_term_limit_and_scheduled_law() {
    Scenario state;
    auto world=daily::World::adopt(std::move(state.gh),402);
    world.advance_day(); // Jan 1
    world.advance_day(); // Jan 2: Candidate A elected
    need(actual(world).p4_nonparliament_results().at("A-HEAD").office_holder==
             "CANDIDATE_A"&&
         !actual(world).p2_candidate_eligible("A-HEAD","CANDIDATE_A"),
         "P2 first electoral term must exhaust a one-term consecutive limit");
    world.advance_day(); // Jan 3: A takes office
    need(actual(world).government("A").head_of_state=="CANDIDATE_A",
         "P1 must apply election result to the real government");
    while(world.date()<daily::Date{2000,2,4})world.advance_day();
    need(actual(world).p4_nonparliament_results().at("A-HEAD").office_holder==
             "CANDIDATE_B"&&
         actual(world).government("A").head_of_state=="CANDIDATE_B",
         "P4 must exclude P2 term-limited incumbent from subsequent election");
}


static void constitutional_transition_explicitly_changes_incumbent_term(){
    Scenario state;
    auto world=daily::World::adopt(std::move(state.gh),404);
    phasegh::World::Plan votes;
    votes[9].push_back([today=day({2000,1,1})](phasegh::Stage& gh){
        auto& c=gh.phase_c();
        c.hold_country_election("A",100,0,{{"PARTY_A",100}});
        auto bill=bill_for("EXTEND-CURRENT",
            phasec::P2BillAction::attach_amendment,day({2000,1,2}));
        bill.proposed_amendment={
            "CURRENT-TERM-60","TERM-LAW-V1","act:term-transitional","incumbent",
            {clause("term-60","A-HOUSE",phasec::P2ClauseKind::term_months,60)}
        };
        bill.transitions.push_back({
            "A-HOUSE",phasec::P2TermTransition::incumbent_as_well,
            day({2005,1,1})});
        c.p2_submit_bill(bill,today);
        c.p2_approve_bill("EXTEND-CURRENT",{"PARTY_A"});
        c.p2_promulgate_bill("EXTEND-CURRENT","HEAD_A",today);
    });
    world.advance_day(votes);
    need(actual(world).p4_contest("A-HOUSE").next_poll_day==
             day({2004,1,1}),
         "P2 transitional amendment changed poll before its effective day");
    world.advance_day();
    need(actual(world).p4_contest("A-HOUSE").term_months==60&&
         actual(world).p4_contest("A-HOUSE").next_poll_day==
             day({2005,1,1}),
         "P2 incumbent-as-well transitional clause did not reschedule legal election");
}

static void invalid_amendments_and_illegal_votes_rollback() {
    Scenario state;
    auto world=daily::World::adopt(std::move(state.gh),403);
    const auto original=daily::SnapshotCodec::encode(world);
    phasegh::World::Plan illegal;
    illegal[9].push_back([today=day({2000,1,1})](phasegh::Stage& gh) {
        auto bill=bill_for("ILLEGAL-BILL",phasec::P2BillAction::attach_amendment,
                           day({2000,1,2}));
        bill.proposed_amendment={
            "ILLEGAL-EXCEPTION","TERM-LAW-V1","exception:wrong-vote","vote",
            {clause("a","A-HEAD",phasec::P2ClauseKind::term_months,2)}
        };
        gh.phase_c().p2_submit_bill(bill,today);
        gh.phase_c().p2_approve_bill("ILLEGAL-BILL",{"NONEXISTENT"});
    });
    bool rejected=false;
    try{world.advance_day(illegal);}catch(const std::exception&){rejected=true;}
    need(rejected&&daily::SnapshotCodec::encode(world)==original,
         "P2 unlawful parliamentary approval must roll back the entire day");

    // 19th/20th century legal hierarchy also forbids a local ordinance from
    // imposing country-wide voting-age or taxation conditions.
    auto state2=Scenario{};
    auto& c=state2.gh.seed_geography().seed_core().seed_core();
    phasec::P2BaseLaw bad;
    bad.id="INVALID-LOCAL";bad.country="A";
    bad.domain="voting_age";bad.scope="RA";
    bad.base_choice="local-voting-rule";bad.legal_basis="bad:local";
    bad.tier=phasec::P2NormTier::local_ordinance;
    bad.clauses={clause("national-age","A",
                  phasec::P2ClauseKind::voting_age_years,16)};
    rejected=false;
    try{c.p2_seed_base(std::move(bad));}catch(const std::exception&){rejected=true;}
    need(rejected,"P2 local ordinance must not overrule nationwide suffrage");
}

static void incompatible_statutory_amendments_are_rejected(){
    Scenario state;
    auto& c=state.gh.seed_geography().seed_core().seed_core();
    c.p2_seed_amendment({
        "FIRST-EXCEPTION","TERM-LAW-V1","proof:first","exclusive-term-treaty",
        {clause("one","A-HOUSE",phasec::P2ClauseKind::term_months,60)}
    });
    need(c.p2_amendment_active("FIRST-EXCEPTION")&&
         c.p4_contest("A-HOUSE").term_months==60,
         "P2 real amendment did not override one named legal provision");
    bool denied=false;
    try{
        c.p2_seed_amendment({
            "SECOND-EXCEPTION","TERM-LAW-V1",
            "proof:incompatible","exclusive-term-treaty",
            {clause("two","A-HOUSE",phasec::P2ClauseKind::term_cycle_mode,1)}
        });
    }catch(const std::exception&){denied=true;}
    need(denied&&!c.p2_amendment_active("SECOND-EXCEPTION")&&
         c.p4_contest("A-HOUSE").term_months==60,
         "P2 mutually exclusive compromises must not coexist");
}

static phasegh::World law_slot_fixture() {
    phasegh::World gh{24000};
    auto& geography=gh.seed_geography();
    geography.seed_province(1,"RA","A");
    geography.seed_province(2,"RB","A");
    geography.seed_unit(1,"A","A");
    geography.seed_assignment(1,1);
    geography.seed_assignment(2,1);
    auto& c=geography.seed_core().seed_core();
    c.seed_actor("A",100);
    c.seed_government("A","HEAD","PM",5,3);
    c.seed_p1_constitution("A",{phasec::P1GovernancePrinciple::monarchy,
        phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,
        "fixture:lawful-executive"});
    c.p2_seed_base({"old-welfare","A","welfare","","law_poor_laws","fixture:law"});
    c.p2_seed_amendment({"old-welfare-amendment","old-welfare","fixture:amendment","",
        {clause("association","A",phasec::P2ClauseKind::political_association_allowed,1)}});
    c.p2_seed_base({"custom-bare","A","municipal_custom","national",
                    "old-custom","fixture:custom"});
    c.p2_seed_base({"custom-qualified","A","lawgroup_municipal_custom","",
                    "another-custom","fixture:custom"});
    c.p2_seed_base({"custom-empty","A","municipal_custom","",
                    "third-custom","fixture:custom"});
    c.p2_seed_base({"ordinance-a","A","municipal_custom","RA",
        "law-of-RA","fixture:ordinance",phasec::P2NormTier::local_ordinance});
    c.p2_seed_base({"ordinance-b","A","municipal_custom","RB",
        "law-of-RB","fixture:ordinance",phasec::P2NormTier::local_ordinance});
    return gh;
}
static void aliases_share_exactly_one_recognized_national_base_slot() {
    {
        auto duplicate=law_slot_fixture();
        auto& c=duplicate.seed_geography().seed_core().seed_core();
        bool blocked=false;
        try {
            c.p2_seed_base({"duplicate-welfare","A","lawgroup_welfare","national",
                "law_no_social_security","fixture:duplicate"});
        } catch(const std::invalid_argument&) {blocked=true;}
        need(blocked&&!c.p2_laws().contains("duplicate-welfare"),
             "alias duplicate seed occupied the same recognized national slot");
    }
    auto world=daily::World::adopt(law_slot_fixture(),29);
    const auto initial=daily::SnapshotCodec::encode(world);
    world=daily::SnapshotCodec::decode(initial);
    need(daily::SnapshotCodec::encode(world)==initial &&
         actual(world).p2_laws().at("old-welfare").domain=="welfare" &&
         actual(world).p2_laws().at("old-welfare").scope.empty(),
         "raw national law display fields or wire state changed without enactment");
    const auto start=world.day_index();
    const auto bill=[&](const std::string& id,const std::string& domain,
                        const std::string& scope) {
        phasec::P2Bill proposed;
        proposed.id=id;proposed.country="A";proposed.proposer="PM";
        proposed.legal_basis="fixture:replace";proposed.effective_day=start+2;
        proposed.proposed_base={id+"-law","A",domain,scope,
            "law_no_social_security","fixture:replace"};
        return proposed;
    };
    phasegh::World::Plan enact;
    enact[9].push_back([&](phasegh::Stage& gh) {
        auto& c=gh.phase_c();
        c.p2_submit_bill(bill("change","lawgroup_welfare","national"),start);
        c.p2_approve_bill("change",{});
        c.p2_promulgate_bill("change","HEAD",start);
    });
    world.advance_day(enact);
    const auto pending=daily::SnapshotCodec::encode(world);
    phasegh::World::Plan competing;
    competing[9].push_back([&](phasegh::Stage& gh) {
        gh.phase_c().p2_submit_bill(bill("competing","welfare",""),start+1);
    });
    bool rejected=false;
    try { world.advance_day(competing); }
    catch(const std::invalid_argument& e) {
        rejected=std::string(e.what()).find("simultaneous replacement")!=std::string::npos;
    }
    need(rejected&&daily::SnapshotCodec::encode(world)==pending,
         "alias and implicit national scope bypassed pending replacement exclusion");
    auto replay=daily::SnapshotCodec::decode(pending);
    world.advance_day();replay.advance_day();
    need(actual(world).p2_is_active_base("old-welfare") &&
         actual(world).p2_amendment_active("old-welfare-amendment"),
         "replacement altered law effects before its exact effective date");
    world.advance_day();replay.advance_day();
    const auto& c=actual(world);
    need(!c.p2_is_active_base("old-welfare") &&
         !c.p2_amendment_active("old-welfare-amendment") &&
         c.p2_laws().contains("old-welfare") &&
         c.p2_is_active_base("change-law") &&
         c.p2_selected_law("A","welfare")==
             std::optional<std::string>("no_social_security") &&
         c.p2_selected_law("A","lawgroup_welfare")==
             std::optional<std::string>("no_social_security"),
         "law alias replacement retained an old active parent or amendment");
    need(c.p2_laws().at("change-law").domain=="lawgroup_welfare" &&
         c.p2_laws().at("change-law").scope=="national" &&
         c.p2_is_active_base("custom-bare") &&
         c.p2_is_active_base("custom-qualified") &&
         c.p2_is_active_base("custom-empty") &&
         c.p2_is_active_base("ordinance-a") && c.p2_is_active_base("ordinance-b")&&
         daily::SnapshotCodec::encode(world)==daily::SnapshotCodec::encode(replay),
         "recognized law replacement rewrote raw data or displaced custom jurisdictions");
}

static void exact_labour_suffrage_spelling_enacts_same_constitutional_choice() {
    using namespace vic25::phasec;
    for(const std::string spelling:{"law_labour_suffrage","law_labor_suffrage"}) {
        Scenario fixture;
        auto& opening=fixture.gh.seed_geography().seed_core().seed_core();
        opening.p2_seed_base({"OPEN","A","distribution_of_power","",
            "law_universal_suffrage","fixture:opening vote"});
        auto world=daily::World::adopt(std::move(fixture.gh),411);
        const auto start=world.day_index();
        phasegh::World::Plan legislative;
        legislative[9].push_back([&](phasegh::Stage& stage) {
            auto& c=stage.phase_c();
            c.hold_country_election("A",100,0,{{"PARTY_A",100}});
            auto bill=bill_for("SUFFRAGE",P2BillAction::enact_or_replace_base,start+2);
            bill.proposed_base={"SUFFRAGE-LAW","A","lawgroup_distribution_of_power",
                "national",spelling,"fixture:actual legislative approval"};
            c.p2_submit_bill(std::move(bill),start);
            c.p2_approve_bill("SUFFRAGE",{"PARTY_A"});
            c.p2_promulgate_bill("SUFFRAGE","HEAD_A",start);
        });
        world.advance_day(legislative);
        const auto pending=daily::SnapshotCodec::encode(world);
        auto replay=daily::SnapshotCodec::decode(pending);
        world.advance_day();replay.advance_day();
        need(actual(world).p1_constitution("A").power==P1PowerDistribution::universal_vote&&
             actual(world).p2_is_active_base("OPEN")&&
             !actual(world).p2_is_active_base("SUFFRAGE-LAW"),
             "suffrage changed before its lawful effective date");
        world.advance_day();replay.advance_day();
        const auto& c=actual(world);
        need(c.p1_constitution("A").power==P1PowerDistribution::labor_suffrage&&
             c.p1_constitution("A").legislature==P1LegislatureKind::unicameral&&
             c.p2_selected_law("A","distribution_of_power")=="labour_suffrage"&&
             c.p2_laws().at("SUFFRAGE-LAW").base_choice==spelling&&
             !c.p2_is_active_base("OPEN")&&c.p2_is_active_base("SUFFRAGE-LAW")&&
             c.country_election("A").seats.at("PARTY_A")==5&&
             c.p4_contest("A-HOUSE").next_poll_day==day({2004,1,1}),
             "lawful suffrage alias did not preserve constitutional identity and representation");
        const auto final=daily::SnapshotCodec::encode(world);
        need(final==daily::SnapshotCodec::encode(replay)&&
             final==daily::SnapshotCodec::encode(daily::SnapshotCodec::decode(final)),
             "effective suffrage failed reproducible pending/final snapshots");
    }
}

static void pending_tax_respects_effective_ceiling(int cap,int pending,bool same_day,
                                                   int opening=200'000) {
    using namespace phasec;
    phasegh::World gh(24000);
    auto& region=gh.seed_geography();
    region.seed_province(1,"REGION","A");
    region.seed_unit(1,"A","Capital");
    region.seed_assignment(1,1);
    auto& core=region.seed_core().seed_core();
    core.seed_actor("A",0);
    core.seed_actor("EMPLOYER",100);
    core.seed_actor("WORKER",0);
    core.seed_government("A","HEAD_A","PM_A",1,1);
    core.seed_country_treasury("A","A");
    core.seed_country_income_tax("A",opening);
    core.seed_p1_constitution("A",{P1GovernancePrinciple::monarchy,
        P1PowerDistribution::autocracy,P1LegislatureKind::none,"tax-trial"});
    const auto tax_law=[](std::string id,int limit) {
        const auto basis="act:"+id;
        return P2BaseLaw{id,"A","tax-guard","national",id,basis,P2NormTier::statute,
            {clause(id+"-ceiling","A",P2ClauseKind::income_tax_max_ppm,limit)}};
    };
    core.p2_seed_base(tax_law("OLD-CAP",300'000));
    auto world=daily::World::adopt(std::move(gh),409);
    const auto jan1=day({2000,1,1});
    const auto feb1=day({2000,2,1});
    phasegh::World::Plan orders;
    orders[9].push_back([&](phasegh::Stage& g) {
        auto& c=g.phase_c();
        c.propose_tax_law("A","PM_A",{},pending);
        auto bill=bill_for("NEW-CAP-BILL",P2BillAction::enact_or_replace_base,
                           same_day?feb1:feb1-1);
        bill.proposed_base=tax_law("NEW-CAP",cap);
        c.p2_submit_bill(std::move(bill),jan1);
        c.p2_approve_bill("NEW-CAP-BILL",{});
        c.p2_promulgate_bill("NEW-CAP-BILL","HEAD_A",jan1);
    });
    world.advance_day(orders);
    while(world.day_index()<feb1)world.advance_day();
    need(actual(world).income_tax_ppm("A")==opening &&
         actual(world).pending_country_tax("A").has_value(),
         "tax changed before the scheduled month");
    auto replay=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(world));
    phasegh::World::Plan payroll;
    payroll[5].push_back([](phasegh::Stage& g){
        g.phase_c().wages_under_law("EMPLOYER","WORKER","A",100,"A");
    });
    world.advance_day(payroll);
    replay.advance_day(payroll);
    const auto expected=pending<=cap?pending:opening;
    const auto& c=actual(world);
    need(c.p2_is_active_base("NEW-CAP") &&
         c.income_tax_ppm("A")==expected &&
         !c.pending_country_tax("A").has_value() &&
         c.cash("A")==expected/10'000 &&
         c.cash("WORKER")==100-expected/10'000,
         "month-opening withholding ignored the newly effective tax ceiling");
    need(daily::SnapshotCodec::encode(world)==daily::SnapshotCodec::encode(replay),
         "a resumed pending tax order diverged under the new law");
}


static void default_wage_tax_uses_active_taxation_law() {
    using namespace phasec;
    const auto run=[](std::string choice,int expected,bool seeded=false) {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"REGION","A");
        geo.seed_unit(1,"A","Capital");
        geo.seed_assignment(1,1);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",0);
        c.seed_actor("EMPLOYER",100);
        c.seed_actor("WORKER",0);
        c.seed_government("A","HEAD_A","PM_A",1,1);
        c.seed_country_treasury("A","A");
        c.seed_p1_constitution("A",{P1GovernancePrinciple::monarchy,
            P1PowerDistribution::autocracy,P1LegislatureKind::none,"tax-trial"});
        if(!choice.empty())
            c.p2_seed_base({"TAX","A","lawgroup_taxation","national",
                           choice,"act:taxation",P2NormTier::statute,{}});
        if(seeded)c.seed_country_income_tax("A",70'000);
        auto world=daily::World::adopt(std::move(gh),410);
        auto replay=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(world));
        phasegh::World::Plan payroll;
        payroll[5].push_back([](phasegh::Stage& stage){
            stage.phase_c().wages_under_law("EMPLOYER","WORKER","A",100,"A");
        });
        world.advance_day(payroll);
        replay.advance_day(payroll);
        const auto& settled=actual(world);
        if(settled.income_tax_ppm("A")!=expected || settled.cash("A")!=expected/10'000 ||
           settled.cash("WORKER")!=100-expected/10'000 || settled.cash("EMPLOYER")!=0)
            throw std::runtime_error("incorrect default wage withholding for "+choice);
        need(daily::SnapshotCodec::encode(world)==daily::SnapshotCodec::encode(replay),
             "canonical default wage withholding diverges after load");
    };
    run("law_consumption_based_taxation",0);
    run("law_land_based_taxation",0);
    run("law_per_capita_based_taxation",100'000);
    run("law_proportional_taxation",200'000);
    run("law_graduated_taxation",150'000);
    run("",100'000);
    run("law_per_capita_based_taxation",70'000,true);
}


static void default_wage_tax_tracks_a_law_change_without_rate_order() {
    using namespace phasec;
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"REGION","A");
    geo.seed_unit(1,"A","Capital");
    geo.seed_assignment(1,1);
    auto& c=geo.seed_core().seed_core();
    c.seed_actor("A",0);
    c.seed_actor("EMPLOYER",200);
    c.seed_actor("WORKER",0);
    c.seed_government("A","HEAD_A","PM_A",1,1);
    c.seed_country_treasury("A","A");
    c.seed_p1_constitution("A",{P1GovernancePrinciple::monarchy,
        P1PowerDistribution::autocracy,P1LegislatureKind::none,"tax-trial"});
    c.p2_seed_base({"PROPORTIONAL","A","taxation","national",
                   "proportional_taxation","act:proportional",P2NormTier::statute,{}});
    auto world=daily::World::adopt(std::move(gh),411);
    const auto jan1=day({2000,1,1});
    // A 100-unit payroll under each statute uses the rate actually active that day.
    phasegh::World::Plan payroll;
    payroll[5].push_back([](phasegh::Stage& stage){
        stage.phase_c().wages_under_law("EMPLOYER","WORKER","A",100,"A");
    });
    auto first=payroll;
    first[9].push_back([=](phasegh::Stage& g) {
        auto& w=g.phase_c();
        auto bill=bill_for("LAND-TAX-BILL",P2BillAction::enact_or_replace_base,jan1+2);
        bill.proposed_base={"LAND","A","taxation","national","land_based_taxation",
                            "act:land",P2NormTier::statute,{}};
        w.p2_submit_bill(std::move(bill),jan1);
        w.p2_approve_bill("LAND-TAX-BILL",{});
        w.p2_promulgate_bill("LAND-TAX-BILL","HEAD_A",jan1);
    });
    world.advance_day(first);
    need(actual(world).cash("A")==20 && actual(world).cash("WORKER")==80,
         "future law changed default wage withholding before the effective day");
    auto replay=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(world));
    world.advance_day();
    replay.advance_day();
    world.advance_day(payroll);
    replay.advance_day(payroll);
    const auto& effective=actual(world);
    need(effective.p2_is_active_base("LAND") && effective.income_tax_ppm("A")==0 &&
         effective.cash("A")==20 && effective.cash("WORKER")==180 &&
         effective.cash("EMPLOYER")==0 && !effective.pending_country_tax("A"),
         "new law did not change the default on real payroll without a new tax order");
    need(daily::SnapshotCodec::encode(world)==daily::SnapshotCodec::encode(replay),
         "default wage tax law transition diverges after load");
}


static void historical_wage_tax_ordinal_follows_the_active_law() {
    using namespace phasec;
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"REGION","A");
    geo.seed_unit(1,"A","Capital");
    geo.seed_assignment(1,1);
    auto& c=geo.seed_core().seed_core();
    c.seed_actor("A",0);
    c.seed_actor("EMPLOYER",200);
    c.seed_actor("WORKER",0);
    c.seed_government("A","HEAD_A","PM_A",1,1);
    c.seed_country_treasury("A","A");
    c.seed_p1_constitution("A",{P1GovernancePrinciple::monarchy,
        P1PowerDistribution::autocracy,P1LegislatureKind::none,"tax-trial"});
    c.p2_seed_base({"PROPORTIONAL","A","taxation","national",
                   "proportional_taxation","act:proportional",P2NormTier::statute,{}});
    c.seed_country_wage_tax_level("A",WageTaxLevel::very_high);
    auto world=daily::World::adopt(std::move(gh),413);
    const auto jan1=day({2000,1,1});
    // A 100-unit payroll under each statute uses the rate actually active that day.
    phasegh::World::Plan payroll;
    payroll[5].push_back([](phasegh::Stage& stage){
        stage.phase_c().wages_under_law("EMPLOYER","WORKER","A",100,"A");
    });
    auto first=payroll;
    first[9].push_back([=](phasegh::Stage& g) {
        auto& w=g.phase_c();
        auto bill=bill_for("NEW-TAX-BILL",P2BillAction::enact_or_replace_base,jan1+2);
        bill.proposed_base={"GRADUATED","A","taxation","national","graduated_taxation",
                            "act:graduated",P2NormTier::statute,{}};
        w.p2_submit_bill(std::move(bill),jan1);
        w.p2_approve_bill("NEW-TAX-BILL",{});
        w.p2_promulgate_bill("NEW-TAX-BILL","HEAD_A",jan1);
    });
    world.advance_day(first);
    need(actual(world).cash("A")==30 && actual(world).cash("WORKER")==70,
         "future law changed default wage withholding before the effective day");
    auto replay=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(world));
    world.advance_day();
    replay.advance_day();
    world.advance_day(payroll);
    replay.advance_day(payroll);
    const auto& effective=actual(world);
    need(effective.p2_is_active_base("GRADUATED") && effective.income_tax_ppm("A")==200'000 &&
         effective.country_wage_tax_level("A")==WageTaxLevel::very_high &&
         effective.cash("A")==50 && effective.cash("WORKER")==150 &&
         effective.cash("EMPLOYER")==0 && !effective.pending_country_tax("A"),
         "same very high level did not change its actual rate on the effective day");
    need(daily::SnapshotCodec::encode(world)==daily::SnapshotCodec::encode(replay),
         "historical wage tax ordinal transition diverges after load");
}

static void ordinary_contract_payroll_respects_verified_tax_waste() {
    using namespace phasec;
    const auto run=[](People population,bool incorporated,int waste,Money tax,
                      Money daily_gross=100,int days=1) {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"REGION","A");
        geo.seed_unit(1,"A","Capital");
        geo.seed_assignment(1,1);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",0);
        const auto gross=daily_gross*days;
        c.seed_actor("EMPLOYER",gross);
        c.seed_government("A","HEAD_A","PM_A",1,1);
        c.seed_country_treasury("A","A");
        c.seed_country_income_tax("A",200'000);
        if(incorporated)c.p1_set_incorporation("REGION",true);
        auto& pop=c.seed_population();
        const auto h=pop.household_profile({"REGION","worker","shared",100});
        const auto e=pop.economic_profile({
            "REGION","worker","wage","employee",pop.default_education()});
        const auto d=pop.demographic_profile({"REGION",23640,phaseb::Sex::female,
            "culture","faith","citizen","free",pop.default_health(),
            phaseb::Service::civilian});
        const auto worker=pop.seed_population(d,e,h,population);
        pop.hire(worker,1,"EMPLOYER","worker",31*daily_gross,{});
        p0::DailyGame game(daily::World::adopt(std::move(gh),412));
        const auto admin=actual(game.world()).p1_bureaucracy("A");
        need(admin.capacity.complete==incorporated && admin.tax_waste_ppm==waste,
             "payroll test fixture has unexpected tax waste");
        if(days>1) {
            game.advance_day();
            need(actual(game.world()).cash("A")==0,
                 "small tax was rounded up rather than carried");
        }
        p0::DailyGame replay(daily::SnapshotCodec::decode(
            daily::SnapshotCodec::encode(game.world())));
        for(int n=days>1?1:0;n<days;++n) {
            game.advance_day();
            replay.advance_day();
        }
        const auto& settled=actual(game.world());
        const auto wallet="HH:"+std::to_string(h);
        need(settled.cash("A")==tax&&settled.cash(wallet)==gross-tax&&
             settled.cash("EMPLOYER")==0&&settled.wage_arrears().empty(),
             "real contract paycheck missed verified administrative tax waste");
        need(daily::SnapshotCodec::encode(game.world())==
             daily::SnapshotCodec::encode(replay.world()),
             "ordinary tax-waste payroll diverges after reload");
    };
    run(1,true,0,20);
    run(3'500'000,true,500'000,10);
    run(3'500'000,false,0,20);
    run(3'500'000,true,500'000,3,3,10);
}

int main() {
    try{
        exact_day_law_enactment_amendment_and_repeal();
        elected_head_term_limit_and_scheduled_law();
        constitutional_transition_explicitly_changes_incumbent_term();
        invalid_amendments_and_illegal_votes_rollback();
        incompatible_statutory_amendments_are_rejected();
        aliases_share_exactly_one_recognized_national_base_slot();
        exact_labour_suffrage_spelling_enacts_same_constitutional_choice();
        pending_tax_respects_effective_ceiling(200'000,250'000,false);
        pending_tax_respects_effective_ceiling(200'000,250'000,true);
        pending_tax_respects_effective_ceiling(250'000,250'000,true);
        pending_tax_respects_effective_ceiling(200'000,200'000,true,250'000);
        default_wage_tax_uses_active_taxation_law();
        default_wage_tax_tracks_a_law_change_without_rate_order();
        ordinary_contract_payroll_respects_verified_tax_waste();
        historical_wage_tax_ordinal_follows_the_active_law();
        std::cout<<"P2 law, amendment, elected-term and tax scenarios: 15 PASS\n";
        return 0;
    }catch(const std::exception& e) {
        std::cerr<<"P2 GOVERNANCE FAILED: "<<e.what()<<"\n";
        return 1;
    }
}
