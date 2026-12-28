#include "vic25/p0_daily.hpp"
#include "vic25/daily_snapshot.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace vic25;
static void check(bool value,const char* message){
    if(!value)throw std::runtime_error(message);
}
static const phasec::IntegratedWorld& c(const p0::DailyGame& g){
    return g.world().engine().base().core().core();
}
static daily::DayIndex day(daily::Date d){return daily::to_day_index(d);}

struct Scenario {
    phasegh::World gh{24000};
    phaseb::Id urban{}, rural{};
    explicit Scenario(bool fixed_cycle=false,int turnout=1'000'000,
                      bool fragmented=false,bool single_party=false,
                      phaseb::People urban_count=40,phaseb::People rural_count=20,
                      std::string citizenship={},bool with_contests=true) {
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"RA1","A");
        geo.seed_province(2,"RA2","A");
        geo.seed_province(3,"RB1","B");
        geo.seed_border(1,2);
        geo.seed_border(2,3);
        geo.seed_unit(11,"A","CAPITAL");
        geo.seed_unit(22,"B","CAPITAL");
        geo.seed_assignment(1,11);
        geo.seed_assignment(2,11);
        geo.seed_assignment(3,22);
        auto& core=geo.seed_core().seed_core();
        core.seed_actor("A",100);
        core.seed_actor("B",100);
        core.seed_government("A","OLD_PRESIDENT","PM_A",5,3);
        core.seed_government("B","MONARCH_B","PM_B",5,3);
        core.seed_interest_group("Workers");
        core.seed_interest_group("Business");
        core.seed_p1_constitution("A",{
            phasec::P1GovernancePrinciple::presidential_republic,
            phasec::P1PowerDistribution::universal_vote,
            phasec::P1LegislatureKind::unicameral,"act:A-constitution"});
        core.seed_p1_constitution("B",{
            phasec::P1GovernancePrinciple::monarchy,
            phasec::P1PowerDistribution::autocracy,
            phasec::P1LegislatureKind::none,"act:B-constitution"});
        for(const auto& party:std::vector<phasec::P4Party>{
                {"A-Party","A","PRESIDENT_A",100'000,true,true},
                {"B-Party","A","PRESIDENT_B",100'000,true,true},
                {"C-Party","A","PRESIDENT_C",100'000,true,true}})
            if(!single_party||party.id=="A-Party")core.p4_register_party(party);
        core.p4_set_group_affinity("A-Party","Workers",1'000'000);
        if(!single_party){
            core.p4_set_group_affinity("B-Party","Workers",500'000);
            core.p4_set_group_affinity("C-Party","Business",1'000'000);
        }
        if(with_contests){
            const auto election=day({2000,1,2});
            core.p4_seed_contest({"A-lower","A","national","law:house",
                phasec::P4Office::legislature,
                phasec::P4BallotMethod::list_dhondt,
                fixed_cycle?phasec::P4TermMode::fixed_cycle:
                    phasec::P4TermMode::restart_after_poll,
                48,turnout,5,election,election,-1,true,true,false});
            core.p4_seed_contest({"A-local","A","RA1","law:local",
                phasec::P4Office::local,
                phasec::P4BallotMethod::list_dhondt,
                phasec::P4TermMode::fixed_cycle,
                24,turnout,3,election,election,-1,false,true,false});
            core.p4_seed_contest({"A-president","A","national","law:head",
                phasec::P4Office::head_of_state,
                phasec::P4BallotMethod::plurality,
                phasec::P4TermMode::restart_after_poll,
                60,turnout,1,election,election,-1,false,true,false});
        }
        if(!citizenship.empty()){
            core.p2_seed_culture({"AAA",{"h_aaa"},{"hgrp_aaa"},{"lang_aaa"},{"langgroup_aaa"},{"trad_aaa"},{"RA1"}});
            core.p2_seed_culture({"BBB",{"h_bbb"},{"hgrp_bbb"},{"lang_bbb"},{"langgroup_bbb"},{"trad_bbb"},{"RA2","RB1"}});
            core.p2_seed_religion({"FAITH_A",{"relig_a"},{"rgrp_a"}});
            core.p2_seed_national_identity({"A",{"AAA"},{"FAITH_A"}});
            phasec::P2BaseLaw entry;
            entry.id="A:citizenship";entry.country="A";entry.domain="lawgroup_citizenship";
            entry.scope="national";entry.base_choice="law_"+citizenship;
            entry.legal_basis="scenario:constitution";
            core.p2_seed_base(entry);
        }
        auto& pop=core.seed_population();
        const auto make=[&](const char* region,phaseb::People n,
                             phaseb::Id partition) {
            const auto hh=pop.household_profile({region,"shared","shared",n});
            const auto econ=pop.economic_profile({
                region,"worker","wage","employee",pop.default_education()});
            const auto dem=pop.demographic_profile({
                region,24000-360,phaseb::Sex::female,
                citizenship.empty()?"culture":(std::string(region)=="RA1"?"AAA":"BBB"),
                citizenship.empty()?"faith":"FAITH_A","citizen","free",pop.default_health(),
                phaseb::Service::civilian});
            return pop.seed_population(dem,econ,hh,n,partition);
        };
        urban=make("RA1",urban_count,1);
        rural=make("RA2",rural_count,2);
        if(fragmented){
            for(auto id:{urban,rural})
                while(pop.slice(id).count>1)pop.split_partition(id,1);
        }
        (void)make("RB1",10,3);
        gh.validate();
    }
};

// Actual Phase B partition splits change only storage identity, not
// demographic/economic/household profiles, eligibility or turnout law.
static void turnout_is_independent_of_storage_partitions(){
    for(int turnout:{0,500'000,1'000'000}){
        for(bool split:{false,true}){
            Scenario fixture(false,turnout,split,true);
            const auto& core=fixture.gh.seed_geography().seed_core().seed_core();
            const auto verify=[&](const char* contest,phaseb::People total){
                const auto ballot=core.p4_autonomous_ballot(contest);
                const auto repeated=core.p4_autonomous_ballot(contest);
                const auto expected=total*turnout/1'000'000;
                check(ballot.eligible==total&&ballot.registered==total&&ballot.cast==expected&&
                      ballot.invalid==0&&ballot.votes.at("A-Party")==expected&&
                      repeated.cast==ballot.cast&&repeated.votes==ballot.votes,
                      "fixed turnout changed with storage partition or district");
            };
            verify("A-lower",60);
            verify("A-local",40);
            verify("A-president",60);
        }
    }
}
// When a fractional voter is tied, select the stable Phase B slice ID;
// the existing party preferences apply only to the selected real voter.
static void fractional_turnout_tie_preserves_actual_preference(){
    Scenario fixture(false,500'000,false,false,1,1);
    const auto low=std::min(fixture.urban,fixture.rural);
    const auto high=std::max(fixture.urban,fixture.rural);
    p0::DailyGame game(daily::World::adopt(std::move(fixture.gh),41));
    phasegh::World::Plan memberships;
    memberships[9].push_back([=](phasegh::Stage& stage){
        stage.phase_c().join_interest_group(low,"Business",1);
        stage.phase_c().join_interest_group(high,"Workers",1);
    });
    game.advance_day(memberships);
    const auto first=c(game).p4_autonomous_ballot("A-lower");
    check(first.eligible==2&&first.registered==2&&first.cast==1&&
          first.votes.at("C-Party")==1&&first.votes.at("A-Party")==0&&
          first.votes.at("B-Party")==0,
          "tied fractional turnout did not select stable eligible voter preference");
    const auto local=c(game).p4_autonomous_ballot("A-local");
    check(local.eligible==1&&local.cast==0,
          "national fractional turnout was incorrectly shared with local district");
    const auto saved=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(saved));
    const auto again=c(replay).p4_autonomous_ballot("A-lower");
    check(again.cast==first.cast&&again.votes==first.votes,
          "fractional turnout lost deterministic tie on checkpoint");

    // A larger exact residual takes precedence over the lower ID.
    Scenario unequal(false,400'000,false,false,1,2);
    const auto one=unequal.urban,two=unequal.rural;
    check(one<two,"turnout residual fixture ID order");
    p0::DailyGame larger(daily::World::adopt(std::move(unequal.gh),41));
    phasegh::World::Plan different;
    different[9].push_back([=](phasegh::Stage& stage){
        stage.phase_c().join_interest_group(one,"Workers",1);
        stage.phase_c().join_interest_group(two,"Business",2);
    });
    larger.advance_day(different);
    const auto remainder=c(larger).p4_autonomous_ballot("A-lower");
    check(remainder.eligible==3&&remainder.registered==3&&remainder.cast==1&&
          remainder.votes.at("C-Party")==1&&remainder.votes.at("A-Party")==0,
          "turnout allocation did not prefer largest exact residual");
}
static void distinct_elections_party_affinity_and_checkpoint(){
    Scenario fixture;
    p0::DailyGame g(daily::World::adopt(std::move(fixture.gh),41));
    phasegh::World::Plan membership;
    membership[9].push_back([id=fixture.urban](phasegh::Stage& stage){
        stage.phase_c().join_interest_group(id,"Workers",30);
    });
    g.advance_day(membership);  // Jan 1: real workers join P3 group
    check(c(g).p4_due_contests(day({2000,1,2})).size()==3,
          "P4 must allow three independent contests on one date");
    auto live=c(g).p4_autonomous_ballot("A-lower");
    check(live.eligible==60&&live.registered==60&&live.cast==60&&
          live.votes.at("A-Party")>live.votes.at("C-Party"),
          "one interest group may support more than one party without extra voters");
    g.advance_day();  // Jan 2: actual election
    const auto& state=c(g);
    check(state.p4_history().size()==3&&state.country_election("A").eligible==60,
          "P4 national election did not reuse existing C legislature");
    check(state.p4_nonparliament_results().at("A-local").eligible==40&&
          state.p4_nonparliament_results().at("A-president").eligible==60,
          "P4 local and head elections used wrong independent electorate");
    check(state.government("A").head_of_state=="OLD_PRESIDENT",
          "head-of-state election must not be effective before next day");
    const auto competition=state.p4_competition("A");
    check(competition.observed_elections==1&&
          competition.effective_parties_x100>=100,
          "party competition must be derived from seats, not preselected");
    const auto saved=daily::SnapshotCodec::encode(g.world());
    auto restored=daily::SnapshotCodec::decode(saved);
    check(daily::SnapshotCodec::encode(restored)==saved &&
          restored.engine().base().core().core().p4_history().size()==3,
          "P4 election history or due-index did not survive checkpoint");
    p0::DailyGame replay(std::move(restored));
    g.advance_day();replay.advance_day(); // Jan 3: elected head takes office
    check(c(g).government("A").head_of_state=="PRESIDENT_A"&&
          c(g).government("B").head_of_state=="MONARCH_B"&&
          daily::SnapshotCodec::encode(g.world())==
              daily::SnapshotCodec::encode(replay.world()),
          "P4 elected head changed unrelated sovereign or lost deterministic replay");
}

static void dissolve_then_early_poll_restarts_only_one_calendar() {
    Scenario fixture;
    p0::Policies policy;
    policy.dissolutions.push_back({
        "A-lower","PRESIDENT_A","law:early-election",
        {2000,1,3},{2000,2,1}});
    p0::DailyGame g(daily::World::adopt(std::move(fixture.gh),42),policy);
    g.advance_day();
    g.advance_day(); // January 2 election
    g.advance_day(); // January 3 dissolve, new president already in office
    check(c(g).p4_parliament_dissolved("A")&&
          c(g).p4_contest("A-lower").next_poll_day==day({2000,2,1})&&
          c(g).p4_contest("A-local").next_poll_day==day({2002,1,2})&&
          c(g).p4_contest("A-president").next_poll_day==day({2005,1,2}),
          "dissolution must reschedule lower chamber only");
    const auto bytes=daily::SnapshotCodec::encode(g.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(bytes),policy);
    while(g.world().date()<daily::Date{2000,2,2}) {
        g.advance_day();replay.advance_day();
    }
    check(!c(g).p4_parliament_dissolved("A")&&
          c(g).p4_contest("A-lower").next_poll_day==day({2004,2,1})&&
          c(g).p4_history().size()==4&&
          daily::SnapshotCodec::encode(g.world())==
              daily::SnapshotCodec::encode(replay.world()),
          "early election must restart its own term and checkpoint correctly");
}

static void constitutional_reform_changes_date_on_effective_day_only() {
    Scenario fixture;
    p0::Policies policies;
    phasec::P4TermAmendment amendment;
    amendment.contest_id="A-lower";
    amendment.law_id="amendment:shorter-term";
    amendment.effective_day=day({2000,1,4});
    amendment.next_poll_day=day({2002,1,2});
    amendment.term_months=24;
    amendment.applies_to_incumbent=true;
    amendment.term_mode=phasec::P4TermMode::fixed_cycle;
    policies.election_term_reforms.push_back({
        amendment,"PM_A",{"A-Party"},{2000,1,3}});
    p0::DailyGame g(daily::World::adopt(std::move(fixture.gh),43),policies);
    g.advance_day();
    g.advance_day();
    // The vote distribution may or may not give the proposed party a majority.
    // A lawful parliamentary amendment needs the actually elected coalition.
    auto law=policies.election_term_reforms.front();
    law.supporting_parties.clear();
    for(const auto& [party,n]:c(g).country_election("A").seats)
        if(n>0)law.supporting_parties.push_back(party);
    p0::Policies lawful=policies;
    lawful.election_term_reforms.clear();
    lawful.election_term_reforms.push_back(law);
    p0::DailyGame scheduled(g.world(),lawful);
    scheduled.advance_day();  // Jan 3: parliamentary term law approved
    check(c(scheduled).p4_contest("A-lower").next_poll_day==
              day({2004,1,2})&&
          c(scheduled).p4_has_due_amendment(day({2000,1,4})),
          "constitutional law applied before its published effective day");
    scheduled.advance_day(); // Jan 4: exact-day effective law
    check(c(scheduled).p4_contest("A-lower").next_poll_day==
              day({2002,1,2})&&
          c(scheduled).p4_contest("A-lower").term_months==24&&
          c(scheduled).p4_contest("A-local").next_poll_day==
              day({2002,1,2})&&
          c(scheduled).p4_contest("A-president").next_poll_day==
              day({2005,1,2}),
          "constitutional amendment incorrectly changed unrelated election cycle");
}

static void fixed_cycle_early_poll_preserves_original_regular_date(){
    Scenario fixture(true);
    p0::Policies policy;
    policy.dissolutions.push_back({
        "A-lower","PRESIDENT_A","law:fixed-cycle-early",
        {2000,1,3},{2000,2,1}});
    p0::DailyGame g(daily::World::adopt(std::move(fixture.gh),44),policy);
    g.advance_day();
    g.advance_day();
    g.advance_day();
    while(g.world().date()<daily::Date{2000,2,2})g.advance_day();
    check(c(g).p4_contest("A-lower").next_poll_day==day({2004,1,2})&&
          c(g).p4_contest("A-local").next_poll_day==day({2002,1,2}),
          "fixed-cycle early election must preserve old regular polling date");
}

static void native_base_world_counts_due_ballot_without_p0(){
    Scenario fixture;
    auto world=daily::World::adopt(std::move(fixture.gh),45);
    world.advance_day();
    world.advance_day(); // P4 due on January 2, no P0 controller present
    const auto& c=world.engine().base().core().core();
    check(c.p4_history().size()==3&&
          c.country_election("A").registered==60&&
          c.p4_due_contests(day({2000,1,2})).empty(),
          "base daily world must not silently skip or double-count P4 election");
    world.advance_day();
    check(world.engine().base().core().core().government("A").head_of_state==
              "PRESIDENT_A",
          "P4 executive transition must work in native world without P0");
}

static void citizenship_eligibility_consistent_across_national_paths(){
    for(const auto& law:{std::string("ethnostate"),std::string("multicultural"),std::string{}}){
        const auto expected=law=="ethnostate"?40:60;
        {
            Scenario fixture(false,1'000'000,false,false,40,20,law);
            auto urban=fixture.urban,rural=fixture.rural;
            auto world=daily::World::adopt(std::move(fixture.gh),45);
            world.advance_day();
            const auto& before=world.engine().base().core().core();
            check(before.p2_citizenship_vote_allowed("A",urban)&&
                  before.p2_citizenship_vote_allowed("A",rural)==(expected==60),
                  "sourced citizenship acceptance fixture failed");
            const auto ballot=before.p4_autonomous_ballot("A-lower");
            check(ballot.eligible==expected&&ballot.registered==expected&&ballot.cast==expected,
                  "P4 legal electorate incorrect");
            world.advance_day();
            const auto& result=world.engine().base().core().core().country_election("A");
            check(result.eligible==expected&&result.registered==expected&&
                  result.cast==expected&&result.votes==ballot.votes,
                  "national authority counted legally excluded voters");
        }
        {
            Scenario fixture(false,1'000'000,false,false,40,20,law,false);
            p0::Policies policy;
            policy.elections.push_back({"A","A-Party","B-Party",2000,1,1,1'000'000});
            p0::DailyGame g(daily::World::adopt(std::move(fixture.gh),45),policy);
            g.advance_day();
            const auto& result=c(g).country_election("A");
            check(result.eligible==expected&&result.registered==expected&&result.cast==expected,
                  "legacy scheduled election counted legally excluded voters");
        }
        {
            Scenario fixture(false,1'000'000,false,false,40,20,law,false);
            auto world=daily::World::adopt(std::move(fixture.gh),45);
            phasegh::World::Plan plan;
            plan[9].push_back([expected](phasegh::Stage& stage){
                stage.phase_c().hold_country_election("A",expected,0,{{"A-Party",expected}});
            });
            world.advance_day(plan);
            check(world.engine().base().core().core().country_election("A").registered==expected,
                  "legitimate direct national ballot rejected");
        }
    }
    Scenario restricted(false,1'000'000,false,false,40,20,"ethnostate",false);
    auto world=daily::World::adopt(std::move(restricted.gh),45);
    const auto snapshot=daily::SnapshotCodec::encode(world);
    phasegh::World::Plan excessive;
    excessive[9].push_back([](phasegh::Stage& stage){
        stage.phase_c().hold_country_election("A",41,0,{{"A-Party",41}});
    });
    bool rejected=false;
    try{world.advance_day(excessive);}catch(const std::exception&){rejected=true;}
    check(rejected&&daily::SnapshotCodec::encode(world)==snapshot,
          "national registration above actual citizenship electorate accepted");
}

int main(){
    try{
        turnout_is_independent_of_storage_partitions();
        fractional_turnout_tie_preserves_actual_preference();
        citizenship_eligibility_consistent_across_national_paths();
        distinct_elections_party_affinity_and_checkpoint();
        dissolve_then_early_poll_restarts_only_one_calendar();
        constitutional_reform_changes_date_on_effective_day_only();
        fixed_cycle_early_poll_preserves_original_regular_date();
        native_base_world_counts_due_ballot_without_p0();
        std::cout<<"P4 election governance: eight integration scenarios PASS\n";
        return 0;
    }catch(const std::exception& ex){
        std::cerr<<"P4 GOVERNANCE FAILED: "<<ex.what()<<"\n";
        return 1;
    }
}
