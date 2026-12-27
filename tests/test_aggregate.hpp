#pragma once
#include "vic25/aggregate_campaign.hpp"
#include <iostream>
#include "test_aggregate_balance.hpp"
#include "test_aggregate_social.hpp"
static const aggregate::Nation& economy_of(const daily::World& w) {
    return w.engine().base().core().core().national_economy().value();
}
static void check_factory_staffing(const daily::World& opening){
    namespace ag=vic25::aggregate;
    const auto run=[&](bool mechanized,bool electricity){
        auto n=economy_of(opening);
        auto people=opening.engine().base().core().core().people();
        const auto before=n.money();
        ag::Rules law;
        law.civil_wage=32;law.mechanized=mechanized;
        auto& r=n.states[1];
        r.market[ag::power].price=1;
        r.market[ag::power].sell=electricity?500:0;
        ag::labor(n,people,1,law);
        check(people.population()==4934&&n.money()==before,"factory change moved population or created cash");
        ag::Book book;
        ag::produce(n,people,book,1,law);
        ag::Q payroll=0;
        for(int i=ag::mill;i<=ag::bakery;++i){
            const auto& s=r.sites[i];
            const auto staff=ag::jobs_per_level(i,s.advanced);
            const auto& recipe=ag::recipes.at(i);
            check(s.advanced==(mechanized&&electricity)&&staff<32&&
                  n.jobs(people,1,i)==staff*s.levels&&s.cost==ag::payroll(r,people,i),
                  "factory method did not change hiring and payroll together");
            check(s.produced>=s.levels*recipe.volume&&
                  book.inputs[i][recipe.input]==s.levels*recipe.need&&
                  book.inputs[i][ag::power]==(s.advanced?24*s.levels:0),
                  "factory cut output or primary inputs along with staff");
            check(ag::output_at(i,s.advanced,staff/2)<=ag::output_at(i,s.advanced,staff)/2&&
                  ag::input_orders(i,s.advanced,staff/2)[recipe.input]==(recipe.need+1)/2,
                  "partial crew produced a full level");
            payroll+=s.cost;
        }
        return payroll;
    };
    const auto basic=run(false,true);
    check(run(true,true)<basic&&run(true,false)==basic,"factory labour saving without power");
    check(ag::jobs_per_level(ag::mine,true)==32&&ag::jobs_per_level(ag::construction)==32&&
          ag::jobs_per_level(ag::office)==16,"factory rules leaked into other sectors");
}
static void promulgate_service_law(daily::World& world,std::string domain,std::string choice){
    const auto today=world.day_index();
    phasegh::World::Plan plan;
    plan[9].push_back([today,domain,choice](phasegh::Stage& s){
        auto& state=s.phase_c();
        phasec::P2Bill bill;
        bill.id="service-test:"+choice;bill.country="A";bill.proposer="HEAD";
        bill.legal_basis="valley:charter";bill.effective_day=today+1;
        bill.proposed_base={"service-statute:"+choice,"A",domain,"national",choice,"valley:charter"};
        state.p2_submit_bill(bill,today);
        state.p2_approve_bill(bill.id,{});
        state.p2_promulgate_bill(bill.id,"HEAD",today);
    });
    world.advance_day(plan);
}

// The law takes effect on the following day, before paid school operation.
static void check_school_enactment(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    const auto core=[&]() -> const auto& {return world.engine().base().core().core();};
    world.advance_day();
    const auto& before=economy_of(world);
    const auto buildings=before.states[0].sites[ag::school].levels;
    const auto money=core().cash("A")+core().cash("SECTOR");
    check(buildings>0&&before.states[0].education>0&&before.jobs(core().people(),0,ag::school)>0,
          "school law fixture needs an operating public school");
    promulgate_service_law(world,"education_system","no_schools");
    const auto& pending=economy_of(world);
    check(core().p2_selected_law("A","education_system")=="public_schools"&&
          pending.jobs(core().people(),0,ag::school)>0,
          "promulgation closed the school before the law took effect");
    world.advance_day();
    const auto& after=economy_of(world);
    check(core().p2_selected_law("A","education_system")=="no_schools",
          "school law fixture did not enact abolition");
    check(after.states[0].sites[ag::school].levels==buildings&&
          after.jobs(core().people(),0,ag::office)>0&&
          core().cash("A")+core().cash("SECTOR")==money&&
          core().people().population()==after.population_at_start+after.births-after.deaths,
          "closing education affected unrelated services, buildings, cash or people");
    for(int k=0;k<2;++k)
        check(!after.jobs(core().people(),k,ag::school)&&!after.states[k].education,
              "abolished school still employed staff or delivered education");

    promulgate_service_law(world,"education_system","public_schools");
    check(core().p2_selected_law("A","education_system")=="no_schools"&&
          !economy_of(world).jobs(core().people(),0,ag::school),
          "the school reopened before the new public school law took effect");
    world.advance_day();
    check(core().p2_selected_law("A","education_system")=="public_schools",
          "school law fixture did not restore public schooling");
    for(int i=0;i<6&&!economy_of(world).states[0].education;++i)world.advance_day();
    const auto& restored=economy_of(world);
    check(restored.states[0].sites[ag::school].levels==buildings&&
          restored.jobs(core().people(),0,ag::school)>0&&restored.states[0].education>0&&
          core().cash("A")+core().cash("SECTOR")==money&&
          core().people().population()==restored.population_at_start+restored.births-restored.deaths,
          "restored public school did not resume staffed service with the existing building");
}
// Exercise the default campaign and treasury, not only the services helper.
static void check_independent_public_payroll(){
    namespace ag=vic25::aggregate;
    const auto run=[](int policy){
        auto world=ag::start();
        const auto core=[&]() -> const auto& {return world.engine().base().core().core();};
        const auto total=core().cash("A")+core().cash("SECTOR");
        const auto record=[&](){
            const auto& n=economy_of(world);
            ag::Q civil=0,army=0;
            for(const auto& region:n.states){
                for(int site=ag::office;site<ag::barracks;++site)
                    civil+=ag::payroll(region,core().people(),site);
                army+=ag::payroll(region,core().people(),ag::barracks);
            }
            check(civil>0&&army>0&&n.flow.civil==civil&&n.flow.army==army&&
                  core().cash("A")+core().cash("SECTOR")==total,
                  "public wage policy fixture did not settle both payrolls");
            return std::array<ag::Q,2>{civil,army};
        };
        phasegh::World::Plan plan;
        if(policy)plan[9].push_back([policy](phasegh::Stage& stage){
            auto& state=stage.phase_c();
            if(policy==1)
                state.set_executive_government_wage_level("A","HEAD",phasec::GovernmentWageLevel::low);
            else state.economic_order("HEAD","military-wage",4);
        });
        world.advance_day(plan);
        const auto before=record();
        world.advance_day();
        return std::array{before,record()};
    };
    const auto base=run(0),civil=run(1),military=run(2);
    check(civil[0]==base[0]&&military[0]==base[0],
          "wage command changed a payroll already settled that day");
    check(civil[1][0]<base[1][0]&&civil[1][1]==base[1][1]&&
          military[1][1]>base[1][1]&&military[1][0]==base[1][0],
          "public payroll policies did not affect their own workforce independently");
}

static void check_wage_support_enactment(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;
    opening.welfare="no_social_security";
    auto world=ag::start(opening);
    const auto core=[&]() -> const auto& {return world.engine().base().core().core();};
    const auto paid=[&](){return economy_of(world).flow.welfare;};
    const auto money=[&](){return core().cash("A")+core().cash("SECTOR");};
    const auto total=money();
    world.advance_day();
    check(!paid(),"no-social-security opening paid a wage subsidy");
    promulgate_service_law(world,"welfare","wage_subsidies");
    check(core().p2_selected_law("A","welfare")=="no_social_security"&&!paid(),
          "wage subsidy paid before the welfare law took effect");
    world.advance_day();
    check(core().p2_selected_law("A","welfare")=="wage_subsidies",
          "wage subsidy fixture did not enact the law");
    check(paid()>0&&money()==total,
          "effective wage subsidy did not pay through the aggregate fiscal ledger");
    promulgate_service_law(world,"welfare","no_social_security");
    check(core().p2_selected_law("A","welfare")=="wage_subsidies",
          "wage subsidy repeal took effect on promulgation day");
    world.advance_day();
    check(core().p2_selected_law("A","welfare")=="no_social_security"&&!paid()&&money()==total,
          "repealed wage subsidy still spent money or broke cash conservation");
}

// Follow the campaign's staffed school rates into the same month-end
// calculation, using matched eligible groups rather than PORT's homeland.
static void check_church_organised_school_conversion(){
    namespace ag=vic25::aggregate;
    auto base=ag::start();base.advance_day();
    constexpr auto amendment_id="amendment_church_organised_schools";
    const auto source=ag::Q(std::llround(phasec::p2_catalog_raw_modifier(
        amendment_id,"state_conversion_mult")*1'000'000.0));
    check(source==50000,"canonical direct conversion rate differs");
    struct Control { const char* name;int mode;bool unincorporated; };
    for(const auto x:std::array<Control,5>{{
            {"active",1,false},{"pending",2,false},{"wrong-parent",3,false},
            {"active-unincorporated",1,true},{"neutral-unincorporated",0,true}}}){
        auto w=base;const auto today=w.day_index();
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();
            if(x.unincorporated)c.p1_set_incorporation(ag::regions[0],false);
            if(!x.mode)return;
            phasec::P2Bill bill;
            bill.id="school-conversion:"+std::string(x.name);bill.country="A";bill.proposer="HEAD";
            bill.legal_basis="valley:charter";bill.effective_day=today+(x.mode==2?2:1);
            bill.action=phasec::P2BillAction::attach_amendment;
            bill.proposed_amendment={amendment_id,
                x.mode==3?"A:migration":"A:education_system",bill.legal_basis,"",
                {{"school:clause","A",phasec::P2ClauseKind::political_association_allowed,1}}};
            c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
            c.p2_promulgate_bill(bill.id,"HEAD",today);
        });
        w.advance_day(plan);w.advance_day();
        const auto& d=w.engine().base().core();const auto& c=d.core();
        check(c.p2_amendment_active(amendment_id)==(x.mode==1||x.mode==3),
            "school amendment not in expected effective legal state");
        check(c.p2_selected_law("A","education_system")=="public_schools"&&
              c.p2_selected_law("A","church_and_state")=="freedom_of_conscience",
              "fixture changed public school or church eligibility law");
        const auto rules=phasegh::domestic_rules(c,*c.national_economy(),d.state(),true);
        check(rules.conversion[0]==0,"public schools unexpectedly supply institutional conversion");
        bool seen=false,seen_state=false;
        for(const auto& [id,row]:c.people().slices()){
            const auto& dem=c.people().demographic(row.key.demographic);
            if(dem.region!=ag::regions[0])continue;
            const auto rights=c.p2_social_rights("A",id,dem.region);
            if(dem.religion=="local"){
                check(!rights.convert,"the amendment newly permitted state-faith conversion");
                seen_state=true;
            }
            if(!rights.convert||dem.religion!="tide")continue;
            const auto expected=(1'000'000+(x.mode==1?source:0))/(x.unincorporated?10:1);
            check(rights.conversion_ppm==expected,"effective Church-organised Schools direct conversion omitted");
            const auto found=rules.rights.find({0,dem.culture,dem.religion});
            check(found!=rules.rights.end()&&found->second.conversion_ppm==expected,
                  "actual aggregate rights omitted conversion rate");
            society_test::Fixture f;f.law.participation=0;
            const auto slice=f.seed(0,ag::dependents,12,true);
            auto& supplied=f.law.rights[{0,"coastal","tide"}];
            supplied=rights;
            // Isolate religious conversion from a separate assimilation
            // entitlement using the same actual law-backed rate and permit.
            supplied.assimilate=false;
            f.law.conversion[0]=rules.conversion[0];
            ag::population_close(f.n,f.b,f.law);
            for(const auto& cell:f.n.states[0].pop)if(cell.id==slice)
                check(cell.convert_credit==12*expected/500,
                      "actual month-end religious conversion credit missed direct modifier");
            f.verify();
            // A cohort with accrued fractional conversion immediately
            // below the ordinary threshold crosses it only with the
            // effective amendment. Check an actual resident transfer.
            society_test::Fixture crossing;crossing.law.participation=0;
            const auto prior=crossing.seed(0,ag::dependents,12,true);
            crossing.law.rights[{0,"coastal","tide"}]=supplied;
            const auto ordinary=1'000'000/(x.unincorporated?10:1);
            const auto increment=source/(x.unincorporated?10:1);
            for(auto& cell:crossing.n.states[0].pop)if(cell.id==prior)
                cell.convert_credit=1'000'000-12*(ordinary+increment/2)/500;
            ag::population_close(crossing.n,crossing.b,crossing.law);
            const auto moved=x.mode==1?1:0;
            check(crossing.n.states[0].converted==moved&&
                  crossing.count(0,ag::dependents,"coastal","local")==moved&&
                  crossing.count(0,ag::dependents,"coastal","tide")==12-moved,
                  "effective direct conversion failed actual threshold transition");
            crossing.verify();seen=true;break;
        }
        check(seen&&seen_state,"fixture lacks actual permitted and nonpermitted local faith controls");
    }
}

static void check_orthodox_direct_conversion(){
    namespace ag=vic25::aggregate;
    constexpr auto amendment_id="amendment_orthodox_conversions";
    const auto* a=phasec::p2_catalog_amendment(amendment_id);
    const auto delta=ag::Q(std::llround(phasec::p2_catalog_raw_modifier(
        amendment_id,"state_conversion_mult")*1'000'000.0));
    check(a&&a->possible_country_tags=="UBD"&&
          phasec::p2_catalog_amendment_applies(*a,"freedom_of_conscience")&&delta==-100000,
          "canonical Orthodox Conversions direct UBD source changed");
    struct Case{const char* country;int mode;bool incorporated;};
    for(const auto x:std::array<Case,7>{{
            {"UBD",0,true},{"UBD",1,true},{"UBD",2,true},{"UBD",3,true},
            {"XYZ",1,true},{"UBD",1,false},{"UBD",0,false}}}){
        const std::string country=x.country;
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.set_dataset("orthodox-conversion-fixture");
        geo.seed_province(1,"VALLEY",country);
        geo.seed_unit(1,country,"VALLEY");
        geo.seed_assignment(1,1);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor(country,500);
        c.seed_government(country,"HEAD","PRIME",5,3);
        c.seed_p1_constitution(country,{phasec::P1GovernancePrinciple::monarchy,
            phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,
            "fixture:constitution"});
        c.p2_seed_culture({"primary",{"local-h"},{"local-hg"},{"local-language"},
            {"local-lang-group"},{"local-custom"},{"VALLEY"}});
        c.p2_seed_culture({"minority",{"other-h"},{"other-hg"},{"other-language"},
            {"other-lang-group"},{"other-custom"},{"OTHER"}});
        c.p2_seed_religion({"protestant",{"reformed"},{"christian"}});
        c.p2_seed_religion({"orthodox",{"eastern"},{"christian"}});
        c.p2_seed_national_identity({country,{"primary"},{"protestant"}});
        c.p1_set_incorporation("VALLEY",x.incorporated);
        c.p2_seed_base({"fixture:citizenship",country,"citizenship","national",
            "law_cultural_exclusion","fixture:constitution"});
        c.p2_seed_base({"fixture:church",country,"church_and_state","national",
            "law_freedom_of_conscience","fixture:constitution"});
        auto& pop=c.seed_population();
        const auto make=[&](std::string culture,std::string religion){
            auto dem=phaseb::Demographic{"VALLEY",23640,phaseb::Sex::female,
                std::move(culture),std::move(religion),"citizen","free",pop.default_health(),
                phaseb::Service::civilian};
            phaseb::Education ed;
            const auto e=ag::economy_for(pop,0,ag::dependents,0,ed);
            const auto h=pop.household_profile({"VALLEY","dependents","aggregate",1});
            return pop.seed_population(pop.demographic_profile(dem),e,h,12);
        };
        const auto primary=make("primary","protestant"),other=make("minority","orthodox");
        auto world=daily::World::adopt(std::move(gh),19);
        if(x.mode){
            const auto today=world.day_index();phasegh::World::Plan plan;
            plan[9].push_back([&](phasegh::Stage& stage){
                auto& c=stage.phase_c();phasec::P2Bill bill;
                bill.id="fixture:orthodox";bill.country=country;bill.proposer="PRIME";
                bill.legal_basis="fixture:constitution";bill.effective_day=today+(x.mode==2?2:1);
                bill.action=phasec::P2BillAction::attach_amendment;
                bill.proposed_amendment={amendment_id,
                    x.mode==3?"fixture:citizenship":"fixture:church",
                    bill.legal_basis,"",{{"orthodox:clause",country,
                        phasec::P2ClauseKind::political_association_allowed,1}}};
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            world.advance_day(plan);world.advance_day();
        }else{world.advance_day();world.advance_day();}
        const auto& live=world.engine().base().core().core();
        const auto rights=live.p2_social_rights(country,other,"VALLEY");
        check(rights.known&&rights.convert&&
              !live.p2_social_rights(country,primary,"VALLEY").convert,
              "actual national law did not preserve permitted and excluded faiths");
        check(live.p2_amendment_active(amendment_id)==(x.mode==1||x.mode==3)&&
              live.p2_selected_law(country,"church_and_state")=="freedom_of_conscience",
              "actual ordinary effective national amendment state differs");
        const bool applied=country=="UBD"&&x.mode==1;
        const auto ordinary=1'000'000/(x.incorporated?1:10);
        const auto expected=ordinary+(applied?delta:0)/(x.incorporated?1:10);
        check(rights.conversion_ppm==expected,"actual national Orthodox Conversions direct rate omitted or leaked");
        // The existing aggregate monthly transition consumes the actual
        // UBD or wrong-country native rights and resident registry, never
        // an A-country legal proxy. Keep conversion eligibility unchanged.
        for(bool crossing:{false,true}){
            auto b=live.people();ag::Nation n;ag::Rules rules;
            n.population_at_start=b.population();rules.faith="protestant";rules.primary="primary";
            rules.participation=0;
            for(const auto id:{primary,other}){
                auto& r=n.states[0];const auto demo=ag::identity(b,id);
                auto& cell=r.pop[ag::destination(r,b,ag::dependents,0,demo)];
                cell.id=id;cell.cash=600;cell.week_income=132;
                auto legal=live.p2_social_rights(country,id,"VALLEY");
                legal.assimilate=false; // isolate conversion from separate assimilation
                rules.rights[{0,demo.culture,demo.religion}]=legal;
                if(crossing&&id==other)
                    cell.convert_credit=1'000'000-12*(ordinary+delta/(x.incorporated?2:20))/500;
            }
            const auto total=n.money(),population=b.population();
            ag::population_close(n,b,rules);
            check(n.money()==total&&b.population()==population+n.births-n.deaths,
                  "native resident conversion lost cash or population");
            if(!crossing){
                ag::Q credit=-1;
                for(const auto& cell:n.states[0].pop)if(cell.id==other)credit=cell.convert_credit;
                check(credit==12*expected/500,"actual monthly conversion credit disagrees with native rights");
            }else{
                const auto expected_moved=applied?0:1;
                ag::Q converted=0;
                for(const auto& cell:n.states[0].pop)if(cell.id&&
                   ag::identity(b,cell.id).culture=="minority"&&
                   ag::identity(b,cell.id).religion=="protestant")
                    converted+=b.slice(cell.id).count;
                check(n.states[0].converted==expected_moved&&converted==expected_moved,
                      "actual monthly conversion threshold disagrees with direct national modifier");
            }
        }
    }
}

static void check_prussian_education_assimilation(){
    namespace ag=vic25::aggregate;
    constexpr auto amendment="amendment_prussian_education";
    const auto* source=phasec::p2_catalog_amendment(amendment);
    const auto delta=ag::Q(std::llround(phasec::p2_catalog_raw_modifier(
        amendment,"state_assimilation_mult")*1'000'000.0));
    check(source&&delta==100000,"canonical education direct assimilation source changed");
    for(const std::string choice:{"public_schools","religious_schools","private_schools"}){
        check(phasec::p2_catalog_amendment_applies(*source,choice),
            "canonical education amendment compatible law changed");
        for(int mode:{0,1,2,3}){
            phasegh::World gh(24000);
            auto& geo=gh.seed_geography();
            geo.set_dataset("education-amendment-fictional-fixture");
            geo.seed_province(1,"VALLEY","A");
            geo.seed_unit(1,"A","VALLEY");geo.seed_assignment(1,1);
            auto& c=geo.seed_core().seed_core();
            c.seed_actor("A",500);c.seed_government("A","HEAD","PRIME",5,3);
            c.seed_p1_constitution("A",{phasec::P1GovernancePrinciple::monarchy,
                phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,"fixture"});
            c.p2_seed_culture({"primary",{"heritage"},{"heritage-family"},{"language"},
                {"language-family"},{"custom"},{"VALLEY"}});
            c.p2_seed_culture({"other",{"heritage"},{"heritage-family"},{"other-language"},
                {"language-family"},{"other-custom"},{"OTHER"}});
            c.p2_seed_culture({"local-minority",{"heritage"},{"heritage-family"},{"other-language"},
                {"language-family"},{"other-custom"},{"VALLEY"}});
            c.p2_seed_religion({"faith",{},{}});
            c.p2_seed_national_identity({"A",{"primary"},{"faith"}});
            c.p1_set_incorporation("VALLEY",true);
            c.p2_seed_base({"fixture:citizenship","A","citizenship","national",
                "law_cultural_exclusion","fixture"});
            c.p2_seed_base({"fixture:church","A","church_and_state","national",
                "law_freedom_of_conscience","fixture"});
            c.p2_seed_base({"fixture:education","A","education_system","national",
                "law_"+choice,"fixture"});
            auto& b=c.seed_population();
            const auto make=[&](std::string culture){
                auto dem=phaseb::Demographic{"VALLEY",23640,phaseb::Sex::female,
                    std::move(culture),"faith","citizen","free",b.default_health(),
                    phaseb::Service::civilian};
                const auto e=ag::economy_for(b,0,ag::dependents,0,{});
                const auto h=b.household_profile({"VALLEY","dependents","aggregate",1});
                return b.seed_population(b.demographic_profile(dem),e,h,12);
            };
            const auto primary=make("primary"),other=make("other"),local=make("local-minority");
            auto world=daily::World::adopt(std::move(gh),19);
            const auto& before=world.engine().base().core().core();
            const auto ordinary=before.p2_social_rights("A",other,"VALLEY");
            check(ordinary.known&&ordinary.assimilate&&!ordinary.homeland,
                "fictional ordinary legal eligibility missing");
            if(mode){
                const auto today=world.day_index();phasegh::World::Plan plan;
                plan[9].push_back([&](phasegh::Stage& stage){
                    auto& c=stage.phase_c();phasec::P2Bill bill;
                    bill.id="fixture:education-amendment";bill.country="A";bill.proposer="PRIME";
                    bill.legal_basis="fixture";bill.effective_day=today+(mode==2?2:1);
                    bill.action=phasec::P2BillAction::attach_amendment;
                    bill.proposed_amendment={amendment,mode==3?"fixture:citizenship":"fixture:education",
                        bill.legal_basis,"",{{"education:clause","A",
                            phasec::P2ClauseKind::political_association_allowed,1}}};
                    c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                    c.p2_promulgate_bill(bill.id,"HEAD",today);
                });
                world.advance_day(plan);world.advance_day();
            }else{world.advance_day();world.advance_day();}
            const auto& live=world.engine().base().core().core();
            check(live.p2_amendment_active(amendment)==(mode==1||mode==3)&&
                live.p2_selected_law("A","education_system")==choice,
                "actual education amendment effective state differs");
            const auto rights=live.p2_social_rights("A",other,"VALLEY");
            check(rights.assimilate&&!rights.homeland&&
                !live.p2_social_rights("A",primary,"VALLEY").assimilate&&
                !live.p2_social_rights("A",local,"VALLEY").assimilate,
                "education amendment changed prior eligibility");
            const auto expected=ordinary.assimilation_ppm+(mode==1?delta:0);
            check(rights.assimilation_ppm==expected,
                "effective education amendment direct civilian assimilation omitted or leaked");
            // Exercise actual resident credit with unchanged independent school reach.
            for(const ag::Q institutional_rate:{0,200000}){
                auto pop=live.people();ag::Nation n;ag::Rules rules;
                n.population_at_start=pop.population();rules.primary="primary";rules.faith="faith";
                rules.participation=0;rules.assimilation[0]=institutional_rate;
                for(const auto id:{primary,other,local}){
                    const auto demo=ag::identity(pop,id);
                    auto& r=n.states[0];
                    auto& cell=r.pop[ag::destination(r,pop,ag::dependents,0,demo)];
                    cell.id=id;cell.cash=600;cell.week_income=132;
                    rules.rights[{0,demo.culture,demo.religion}]=live.p2_social_rights("A",id,"VALLEY");
                }
                const auto cash=n.money(),population=pop.population();
                ag::population_close(n,pop,rules);
                check(n.money()==cash&&pop.population()==population+n.births-n.deaths,
                    "native education transition lost cash or population");
                for(const auto& cell:n.states[0].pop)if(cell.id){
                    check(cell.assimilate_credit==(cell.id==other?12*(expected+institutional_rate)/500:0),
                        "actual education credit or eligibility differs");
                }
            }
        }
    }
}

static void check_nativist_wage_amendment(){
    namespace ag=vic25::aggregate;
    constexpr auto amendment="amendment_nativist_labour_market";
    constexpr std::array keys{
        "country_wage_violent_hostility_mult","country_wage_cultural_erasure_mult",
        "country_wage_open_prejudice_mult","country_wage_second_rate_citizen_mult"};
    const auto* source=phasec::p2_catalog_amendment(amendment);
    check(source&&phasec::p2_catalog_amendment_applies(*source,"migration_controls")&&
          phasec::p2_catalog_amendment_applies(*source,"no_migration_controls"),
          "canonical wage amendment parent changed");
    for(const auto* key:keys)
        check(std::llround(phasec::p2_catalog_raw_modifier(amendment,key)*1'000'000)==-50000,
            "canonical direct wage amendment rate differs");
    struct Case{const char* migration;int mode;bool floor;};
    // All places, resident identifiers and culture/faith combinations
    // below are synthetic game fixture labels, not real populations.
    for(const auto x:std::array<Case,8>{{
        {"migration_controls",0,false},{"migration_controls",1,false},
        {"migration_controls",2,false},{"migration_controls",3,false},
        {"closed_borders",1,false},{"no_migration_controls",1,false},
        {"migration_controls",0,true},{"migration_controls",1,true}}}){
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();geo.seed_province(1,"HOME","A");
        geo.seed_unit(1,"A","DISTRICT");geo.seed_assignment(1,1);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",1000);c.seed_actor("EMP",10000);
        c.seed_government("A","HEAD","PM",5,3);
        c.seed_country_income_tax("A",0);
        c.seed_p1_constitution("A",{phasec::P1GovernancePrinciple::monarchy,
            phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,"fixture"});
        c.p2_seed_base({"citizen","A","citizenship","national","law_cultural_exclusion","fixture"});
        c.p2_seed_base({"church","A","church_and_state","national","law_state_religion","fixture"});
        c.p2_seed_base({"migration","A","migration","national","law_"+std::string(x.migration),"fixture"});
        if(x.floor)c.p2_seed_base({"wage-floor","A","wages_trade","national","statutory-wage-floor","fixture",
            phasec::P2NormTier::statute,{{"minimum","A",phasec::P2ClauseKind::minimum_monthly_contract_wage,2480}}});
        c.p2_seed_culture({"P",{"H"},{"HF"},{"L"},{"LF"},{"T"},{}});
        c.p2_seed_culture({"F0",{"OH"},{"OHF"},{"OL"},{"OLF"},{"OT"},{}});
        c.p2_seed_culture({"F1",{"OH"},{"HF"},{"OL"},{"OLF"},{"OT"},{}});
        c.p2_seed_culture({"F2",{"H"},{"HF"},{"OL"},{"OLF"},{"OT"},{}});
        c.p2_seed_culture({"F3",{"H"},{"HF"},{"OL"},{"LF"},{"OT"},{}});
        c.p2_seed_religion({"R",{"RF"},{"RFG"}});
        c.p2_seed_religion({"S",{"SF"},{"SFG"}});
        c.p2_seed_national_identity({"A",{"P"},{"R"}});
        auto& pop=c.seed_population();
        std::array<phaseb::Id,5> ids{};
        std::array<std::string,5> wallets{};
        for(int i=0;i<5;++i){
            auto dem=pop.demographic_profile({"HOME",23640,phaseb::Sex::female,
                i==4?"P":"F"+std::to_string(i),i==4?"R":"S","citizen","free",
                pop.default_health(),phaseb::Service::civilian});
            auto eco=pop.economic_profile({"HOME","worker","wage","employee",pop.default_education()});
            auto household=pop.household_profile({"HOME","fixture:"+std::to_string(i),"shared",10});
            ids[i]=pop.seed_population(dem,eco,household,10);
            wallets[i]="HH:"+std::to_string(household);
        }
        auto world=daily::World::adopt(std::move(gh),19);
        const auto day=world.day_index();phasegh::World::Plan attach;
        if(x.mode)attach[9].push_back([&](phasegh::Stage& st){
            auto& live=st.phase_c();phasec::P2Bill bill;
            bill.id="fixture:wages";bill.country="A";bill.proposer="PM";
            bill.legal_basis="fixture";bill.effective_day=day+(x.mode==2?2:1);
            bill.action=phasec::P2BillAction::attach_amendment;
            bill.proposed_amendment={amendment,x.mode==3?"citizen":"migration",
                bill.legal_basis,"",{{"wage:clause","A",phasec::P2ClauseKind::political_association_allowed,1}}};
            live.p2_submit_bill(bill,day);live.p2_approve_bill(bill.id,{});
            live.p2_promulgate_bill(bill.id,"HEAD",day);
        });
        world.advance_day(attach);
        const bool applied=x.mode==1&&std::string_view(x.migration)!="closed_borders";
        constexpr std::array<int,5> base{70,80,90,100,105};
        std::array<ag::Q,5> contract{};
        const auto today=world.day_index();phasegh::World::Plan work;
        work[2].push_back([&](phasegh::Stage& st){
            auto& live=st.phase_c();
            check(live.p2_amendment_active(amendment)==(x.mode==1||x.mode==3),
                "actual wage amendment activation state differs");
            for(int i=0;i<5;++i){
                const auto view=live.p2_acceptance("A",ids[i],"HOME");
                const auto terms=live.p2_acceptance_effect("A",ids[i]);
                const auto rights=live.p2_social_rights("A",ids[i],"HOME");
                check(view&&terms&&rights.known&&static_cast<int>(view->level)==i,
                    "fictional wage fixture has wrong existing acceptance tier");
                const int expected=base[i]-(applied&&i<4?5:0);
                const int religious=i==4?10:-10;
                check(terms->wage_ppm==expected*10000&&
                      rights.wage_ppm==(expected+religious)*10000,
                      "effective direct wage amendment omitted or leaked");
                contract[i]=std::max<ag::Q>(x.floor?2480:0,31*expected);
                live.hire(ids[i],2,"EMP",3100);
                // The same live legal rights feed the aggregate's normal
                // hiring and funded production payroll; no policy or tax
                // exemptions are invented by this test.
                for(const ag::Q minimum:{15,29}){
                    society_test::Fixture f;auto& r=f.n.states[0];
                    const auto worker=f.seed(0,ag::farm,4,false);
                    f.n.days=1;r.arable=1;r.sites[ag::farm].levels=1;
                    r.sites[ag::farm].owner=ag::estates;r.sites[ag::farm].wage=40;
                    f.n.firms[ag::estates].active=true;f.n.firms[ag::estates].cash=10000;
                    f.law.minimum_wage=minimum;
                    f.law.rights[{0,"valley","local"}]=rights;
                    ag::labor(f.n,f.b,0,f.law);
                    const auto per=std::max(minimum,ag::Q((40*(expected+religious)+50)/100));
                    const auto before=f.n.money();
                    ag::Book book;ag::produce(f.n,f.b,book,0,f.law);
                    check(f.b.employed(worker)==4&&r.sites[ag::farm].cost==4*per&&
                        r.sites[ag::farm].produced>0&&
                        f.n.money()+ag::cost(r,book.inputs[ag::farm])==before,
                        "actual aggregate funded wage or cash floor conservation differs");
                    for(const auto& cell:r.pop)if(cell.id==worker)
                        check(cell.pay==per&&cell.income==4*per,
                              "actual aggregate household wage not delivered");
                }
            }
        });
        work[5].push_back([&](phasegh::Stage& st){
            auto& live=st.phase_c();
            for(int i=0;i<5;++i)
                live.phase_time_accrue_live_contract_wage(ids[i],"EMP",
                    "wage:"+std::to_string(i),1,31,today);
            live.phase_time_settle_wage_arrears(today);
        });
        world.advance_day(work);
        const auto& live=world.engine().base().core().core();
        ag::Q total=0;
        for(int i=0;i<5;++i){
            const auto* job=live.people().job(ids[i]);
            const auto gross=daily_budget::increment(2*contract[i],1,31);
            check(job&&job->count==2&&job->wage_per_month==contract[i]&&
                live.cash(wallets[i])==gross,
                "actual detailed new contract or paid wage floor differs");
            total+=gross;
        }
        check(live.cash("EMP")==10000-total&&!live.outstanding_worker_wages("EMP")&&
              live.cash("A")==1000&&live.people().population()==50,
              "detailed wage settlement lost cash, population or left arrears");
    }
}

static void check_school_identity_effects(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    const auto rates=[&](){
        const auto& domain=world.engine().base().core();
        return phasegh::domestic_rules(domain.core(),economy_of(world),domain.state(),true);
    };
    const auto verify_month=[&](const ag::Rules& policy,ag::Q assimilation,ag::Q conversion){
        society_test::Fixture f;
        f.law.participation=0;
        // The second cohort is a no-seat control with identical legal rights.
        f.law.assimilation[0]=policy.assimilation[0];
        f.law.conversion[0]=policy.conversion[0];
        check(f.law.assimilation[0]==assimilation&&f.law.conversion[0]==conversion,
              "campaign did not deliver the expected local school modifiers");
        std::array<phaseb::Id,2> ids{};
        for(int k=0;k<2;++k){
            ids[k]=f.seed(k,ag::dependents,12,true);
            auto& rights=f.law.rights[{k,"coastal","tide"}];
            rights.known=true;rights.assimilate=true;rights.convert=true;
            rights.assimilation_ppm=rights.conversion_ppm=1'000'000;
        }
        ag::population_close(f.n,f.b,f.law);
        for(int k=0;k<2;++k)
            for(const auto& cell:f.n.states[k].pop)if(cell.id==ids[k]){
                check(cell.assimilate_credit==12*(1'000'000+(k?0:assimilation))/500&&
                      cell.convert_credit==12*(1'000'000+(k?0:conversion))/500,
                      "local school modifier reached the wrong monthly POP transition");
            }
        f.verify();
    };
    world.advance_day();
    const auto public_rates=rates();
    check(economy_of(world).states[0].education>0&&public_rates.assimilation[0]>0&&
          public_rates.conversion[0]==0,"public school failed to provide only assimilation");
    verify_month(public_rates,public_rates.assimilation[0],0);
    promulgate_service_law(world,"education_system","no_schools");
    world.advance_day();
    const auto closed=rates();
    for(int k=0;k<2;++k)
        check(!economy_of(world).states[k].education&&!closed.assimilation[k]&&
              !closed.conversion[k],"zero-seat region received a school identity modifier");
    verify_month(closed,0,0);
    promulgate_service_law(world,"education_system","religious_schools");
    world.advance_day();
    for(int i=0;i<6&&!economy_of(world).states[0].education;++i)world.advance_day();
    const auto religious=rates();
    check(economy_of(world).states[0].education>0&&religious.conversion[0]>0&&
          religious.assimilation[0]==0,"religious school failed to provide only conversion");
    verify_month(religious,0,religious.conversion[0]);
}

static void check_tariff_authority_matches_effective_trade_law(){
    namespace ag=vic25::aggregate;
    const auto enact_trade=[](daily::World& world,std::string choice){
        const auto core=[&]() -> const auto& {return world.engine().base().core().core();};
        if(choice=="sakoku"){
            // The catalog excludes open migration under sakoku. Start from
            // compatible law before checking the actually effective trade policy.
            promulgate_service_law(world,"migration","closed_borders");
            world.advance_day();
            check(core().p2_selected_law("A","migration")=="closed_borders",
                  "trade law fixture failed to close migration before sakoku");
            promulgate_service_law(world,"trade_policy","isolationism");
            world.advance_day();
        }
        if(choice!="protectionism"){
            promulgate_service_law(world,"trade_policy",choice);
            world.advance_day();
        }
        check(core().p2_selected_law("A","trade_policy")==choice,
              "trade law fixture did not enact the intended policy");
    };
    const auto order=[](daily::World& world,int rate){
        const auto previous=economy_of(world).duty;
        phasegh::World::Plan plan;
        plan[9].push_back([rate](phasegh::Stage& stage){
            stage.phase_c().economic_order("HEAD","tariff",rate);
        });
        try {
            world.advance_day(plan);
        } catch(const std::exception& error) {
            if(std::string_view(error.what()).find("invalid tariff")==std::string_view::npos)throw;
            check(economy_of(world).duty==previous,"rejected tariff changed the stored rate");
            return false;
        }
        check(economy_of(world).duty==rate,"accepted tariff did not change the stored rate");
        return true;
    };
    const auto allows=[&](std::string choice){
        auto world=ag::start();
        enact_trade(world,choice);
        return order(world,20);
    };
    check(allows("protectionism")&&!allows("free_trade")&&!allows("isolationism"),
          "existing trade-law tariff controls did not behave as expected");
    // The superseded open-migration law remains in history. It must not
    // retroactively conflict with the enacted law during validation or load.
    auto closed=ag::start();
    check(order(closed,20),"initial protectionist tariff was not accepted");
    enact_trade(closed,"sakoku");
    const auto saved=daily::SnapshotCodec::encode(closed);
    auto reloaded=daily::SnapshotCodec::decode(saved);
    closed.advance_day();
    reloaded.advance_day();
    check(daily::SnapshotCodec::encode(reloaded)==daily::SnapshotCodec::encode(closed),
          "sakoku replay rejected a superseded migration law");
    check(!order(closed,30),"sakoku accepted a tariff order while its market was closed");
    promulgate_service_law(closed,"trade_policy","protectionism");
    closed.advance_day();
    check(closed.engine().base().core().core().p2_selected_law("A","trade_policy")=="protectionism"&&
          economy_of(closed).duty==20&&order(closed,30),
          "reopening failed to preserve the old tariff or accept a new one");
}

// The same player order can reach different statutory maxima for exports
// and imports. Exercise the enacted law, clearing and actual ledger together.
static void check_directional_tariff_ceiling(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    promulgate_service_law(world,"trade_policy","mercantilism");
    world.advance_day();
    phasegh::World::Plan plan;
    plan[9].push_back([](phasegh::Stage& s){s.phase_c().economic_order("HEAD","tariff",50);});
    world.advance_day(plan);
    const auto rules=[&](){
        const auto& d=world.engine().base().core();
        return phasegh::domestic_rules(d.core(),economy_of(world),d.state(),false);
    };
    check(world.engine().base().core().core().p2_selected_law("A","trade_policy")=="mercantilism"&&
          economy_of(world).duty==50,"tariff fixture must enact mercantilism and accept the single rate");
    const auto shipment=[&](ag::Rules law,ag::Q imp,ag::Q exp,bool exempt=false) {
        society_test::Fixture f;f.law=law;auto& n=f.n;auto& r=n.states[1];n.foreign=900'000;
        n.firms[ag::commerce].active=true;r.sites[ag::trade].owner=ag::commerce;
        r.sites[ag::trade].wage=26;r.ships=r.ports=2;
        f.seed(0,ag::dependents,4,false);
        const auto buyer=f.seed(1,ag::dependents,20,false);
        const auto hired=f.seed(1,ag::trade,12,false);
        f.b.hire(hired,12,std::string(ag::regions[1])+":"+ag::names[ag::trade],ag::occupation(ag::trade,0),30*26,{});
        auto& exporter=r.sites[ag::mine];exporter.owner=ag::industrial;
        exporter.produced=40;n.firms[ag::industrial].active=true;
        auto& offer=r.market[ag::ore];offer.sell=40;offer.price=1;
        auto& order=r.market[ag::grain];order.buy=40;order.price=100;
        f.law.free[ag::grain]=f.law.free[ag::ore]=exempt;
        ag::Book a,b;a.needs.resize(n.states[0].pop.size());a.next_cost.resize(a.needs.size());
        b.needs.resize(r.pop.size());b.next_cost.resize(b.needs.size());
        for(std::size_t j=0;j<r.pop.size();++j)if(r.pop[j].id==buyer){
            b.needs[j][ag::grain]=40;r.pop[j].cash=10'000;
        }
        const auto before=n.money(),foreign=n.foreign;
        ag::clear(n,f.law,f.b);ag::Observation today;ag::Q treasury=0;
        ag::settle(n,f.b,a,0,f.law,treasury,today);ag::settle(n,f.b,b,1,f.law,treasury,today);
        treasury+=n.flow.tariff;
        const auto ip=n.trade_price(ag::grain),ep=n.trade_price(ag::ore);
        const auto expected=exempt?0:40*((ip*imp+99)/100+(ep*exp+99)/100);
        check(order.imports==40&&offer.exports==40&&n.sea.used==80&&
              n.foreign==foreign+40*(ip-ep),"directional tariff fixture trade incomplete");
        check(treasury==expected,"statutory import/export ceilings not respected");
        check(n.money()+treasury==before,"directional duties violate settlement conservation");
    };
    const auto forecast=[&](ag::Rules law){
        society_test::Fixture f;auto& n=f.n;auto& r=n.states[1];
        n.foreign=900'000;n.partner_index=ag::policy::trade_index(n.foreign);
        n.sea.freight=2;r.ships=r.ports=2;r.sites[ag::trade].wage=26;
        auto& q=r.market[ag::ore];q.sell=40;q.price=n.trade_price(ag::ore)-7;
        return ag::trade_opportunity(n,law);
    };
    auto mercantilist=rules();
    auto twenty=mercantilist;twenty.trade_rate=20;
    check(forecast(mercantilist)==forecast(twenty),"export forecast ignored its law ceiling");
    shipment(mercantilist,50,20);
    shipment(mercantilist,0,0,true);
    auto low=mercantilist;low.trade_rate=10;
    shipment(low,10,10);
    const auto decision_day=world.day_index();
    phasegh::World::Plan statute;
    statute[9].push_back([decision_day](phasegh::Stage& st){
        auto& c=st.phase_c();phasec::P2Bill bill;
        bill.id="explicit-import-ceiling";bill.country="A";bill.proposer="HEAD";
        bill.legal_basis="valley:charter";bill.effective_day=decision_day+1;
        bill.proposed_base={"explicit-import-ceiling-law","A","trade_policy","national","mercantilism","valley:charter"};
        bill.proposed_base.clauses.push_back({"import-max","A",phasec::P2ClauseKind::maximum_import_tariff_ppm,250000});
        c.p2_submit_bill(bill,decision_day);c.p2_approve_bill(bill.id,{});
        c.p2_promulgate_bill(bill.id,"HEAD",decision_day);
    });
    world.advance_day(statute);world.advance_day();
    check(economy_of(world).duty==50&&rules().tariff_rate(false)==25&&rules().tariff_rate(true)==20,
          "explicit import ceiling must override the canonical policy limit");
    shipment(rules(),25,20);
    promulgate_service_law(world,"trade_policy","protectionism");world.advance_day();
    check(economy_of(world).duty==50,"law change rewrote the nominal user rate");
    const auto protection=rules();
    auto protective_twenty=protection;protective_twenty.trade_rate=20;
    check(forecast(protection)<forecast(protective_twenty),"law changes did not affect export opportunity");
    shipment(protection,50,50);
    promulgate_service_law(world,"trade_policy","free_trade");world.advance_day();
    check(economy_of(world).duty==50,"free-trade interval destroyed nominal order history");
    shipment(rules(),0,0);

    constexpr auto amendment="amendment_migration_tariff_exemptions";
    const auto* source=phasec::p2_catalog_amendment(amendment);
    check(source&&phasec::p2_catalog_amendment_applies(*source,"migration_controls")&&
          phasec::p2_catalog_amendment_applies(*source,"closed_borders")&&
          std::llround(phasec::p2_catalog_raw_modifier(amendment,"state_tariff_import_add")*1'000'000)==-100000,
          "canonical migration tariff exemption source changed");
    struct Case{const char* migration;const char* trade;int mode;bool explicit_cap;ag::Q imp,exp;};
    for(const auto x:std::array<Case,8>{{
        {"migration_controls","mercantilism",0,false,50,20},
        {"migration_controls","mercantilism",1,false,40,20},
        {"migration_controls","mercantilism",2,false,50,20},
        {"migration_controls","mercantilism",3,false,50,20},
        {"no_migration_controls","mercantilism",1,false,50,20},
        {"closed_borders","protectionism",1,false,40,50},
        {"migration_controls","free_trade",1,false,0,0},
        {"migration_controls","mercantilism",1,true,25,20}}}){
        auto game=ag::start();
        // Store the actual nominal order before closing any trade authority.
        phasegh::World::Plan rate;
        rate[9].push_back([](phasegh::Stage& st){st.phase_c().economic_order("HEAD","tariff",50);});
        game.advance_day(rate);
        if(std::string_view(x.migration)!="no_migration_controls"){
            promulgate_service_law(game,"migration",x.migration);game.advance_day();
        }
        if(std::string_view(x.trade)!="protectionism"){
            promulgate_service_law(game,"trade_policy",x.trade);game.advance_day();
        }
        if(x.explicit_cap){
            const auto today=game.day_index();phasegh::World::Plan explicit_plan;
            explicit_plan[9].push_back([today](phasegh::Stage& st){
                auto& c=st.phase_c();phasec::P2Bill bill;
                bill.id="exempt-explicit";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+1;
                bill.proposed_base={"exempt-explicit-law","A","trade_policy","national","mercantilism",bill.legal_basis};
                bill.proposed_base.clauses.push_back({"explicit-import","A",phasec::P2ClauseKind::maximum_import_tariff_ppm,250000});
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            game.advance_day(explicit_plan);game.advance_day();
        }
        const auto today=game.day_index();
        phasegh::World::Plan attach;
        if(x.mode)attach[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();phasec::P2Bill bill;
            bill.id="migration-exemption";bill.country="A";bill.proposer="HEAD";
            bill.legal_basis="valley:charter";bill.effective_day=today+(x.mode==2?2:1);
            bill.action=phasec::P2BillAction::attach_amendment;
            const auto parent=x.mode==3?std::string("A:education_system"):
                std::string_view(x.migration)=="no_migration_controls"?"A:migration":"service-statute:"+std::string(x.migration);
            bill.proposed_amendment={amendment,parent,bill.legal_basis,"",
                {{"exemption:clause","A",phasec::P2ClauseKind::political_association_allowed,1}}};
            c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
            c.p2_promulgate_bill(bill.id,"HEAD",today);
        });
        game.advance_day(attach);
        ag::Q legal=-1;
        phasegh::World::Plan read;
        read[9].push_back([&](phasegh::Stage& st){legal=st.legal_import_tariff_ceiling("A");});
        game.advance_day(read);
        const auto& d=game.engine().base().core();const auto& c=d.core();
        check(economy_of(game).duty==50&&c.p2_selected_law("A","migration")==x.migration&&
              c.p2_selected_law("A","trade_policy")==x.trade&&
              c.p2_amendment_active(amendment)==(x.mode==1||x.mode==3),
              "actual tariff amendment fixture law or nominal order changed");
        const auto projected=phasegh::domestic_rules(c,economy_of(game),d.state(),false);
        check(legal==x.imp*10'000&&projected.tariff_rate(false)==x.imp&&
              projected.tariff_rate(true)==x.exp,
              "effective migration tariff import exemption omitted or leaked to export");
        shipment(projected,x.imp,x.exp);
    }
}

static void check_health_enactment(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    const auto core=[&]() -> const auto& {return world.engine().base().core().core();};
    const auto hospital_pay=[&](int k){
        ag::Q wages=0;
        for(const auto& p:economy_of(world).states[k].pop)
            if(p.id&&p.site==ag::hospital)wages+=p.income;
        return wages;
    };
    world.advance_day();
    const auto& before=economy_of(world);
    const auto buildings=before.states[1].sites[ag::hospital].levels;
    const auto money=core().cash("A")+core().cash("SECTOR");
    check(buildings>0&&before.states[1].health>0&&before.jobs(core().people(),1,ag::hospital)>0&&
          hospital_pay(1)>0,"health law fixture needs a funded public hospital");
    promulgate_service_law(world,"health_system","no_health_system");
    check(core().p2_selected_law("A","health_system")=="public_health_insurance"&&hospital_pay(1)>0,
          "promulgation cut public hospital payroll before the law took effect");
    world.advance_day();
    const auto& after=economy_of(world);
    check(core().p2_selected_law("A","health_system")=="no_health_system",
          "health law fixture did not enact abolition");
    check(after.states[1].sites[ag::hospital].levels==buildings&&
          after.jobs(core().people(),0,ag::office)>0&&
          after.jobs(core().people(),0,ag::school)>0&&
          core().cash("A")+core().cash("SECTOR")==money&&
          core().people().population()==after.population_at_start+after.births-after.deaths,
          "closing public healthcare affected unrelated services, buildings, cash or people");
    for(int k=0;k<2;++k){
        check(!after.jobs(core().people(),k,ag::hospital)&&!hospital_pay(k)&&!after.states[k].health,
              "abolished public healthcare still employed staff, paid wages or delivered care");
        check(!core().regional_effect_ppm("A",phasec::P1InstitutionKind::healthcare,
                                         "state_mortality_mult",ag::regions[k]),
              "abolished public healthcare retained a mortality effect");
    }
}
static void check_aggregate_consumption_tax_order(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;
    opening.taxation="consumption_based_taxation";
    auto taxed=ag::start(opening);
    auto untaxed=ag::start(opening);
    taxed.advance_day();
    untaxed.advance_day();
    const auto core=[](const daily::World& w)->const auto& {
        return w.engine().base().core().core();
    };
    // Under the standard opening law grain is traded, but costs 500
    // Authority and the government only has 450. The whole day rolls back.
    auto denied=ag::start();
    denied.advance_day();
    const auto choices=core(denied).p1_consumption_tax_choices("A");
    const auto available=core(denied).p1_authority_budget("A").available;
    check(choices.contains("grain")&&available>=0&&
          core(denied).p1_consumption_tax_authority_cost("A","grain")>available,
          "consumption tax rejection fixture lacks traded, unaffordable grain");
    const auto before_denial=daily::SnapshotCodec::encode(denied);
    phasegh::World::Plan rejected_order;
    const auto rejected_day=denied.day_index();
    rejected_order[9].push_back([rejected_day](phasegh::Stage& stage) {
        stage.phase_c().set_executive_consumption_tax("A","HEAD","grain",true,rejected_day);
    });
    bool refused=false;
    try { denied.advance_day(rejected_order); }
    catch(const std::exception& error) {
        if(std::string_view(error.what()).find("insufficient unreserved national authority")==std::string_view::npos)
            throw;
        refused=true;
    }
    check(refused&&daily::SnapshotCodec::encode(denied)==before_denial,
          "unaffordable consumption tax changed the national day");
    const auto option=core(taxed).p1_consumption_tax_choices("A").at("food");
    const auto budget=core(taxed).p1_authority_budget("A");
    check(!option.active&&budget.available>=150&&
          core(taxed).p1_consumption_tax_authority_cost("A","food")==150&&
          economy_of(taxed).market[ag::food].taken>0,
          "consumption tax fixture needs an affordable, traded aggregate food");
    const auto money=core(taxed).cash("A")+core(taxed).cash("SECTOR");
    const auto advance=[](daily::World& w,bool active) {
        const auto today=w.day_index();
        phasegh::World::Plan plan;
        plan[9].push_back([today,active](phasegh::Stage& stage) {
            stage.phase_c().set_executive_consumption_tax("A","HEAD","food",active,today);
        });
        w.advance_day(plan);
    };
    advance(taxed,true);
    untaxed.advance_day();
    check(core(taxed).p1_consumption_tax_choices("A").at("food").active&&
          core(taxed).p1_authority_budget("A").reserved==budget.reserved+150&&
          economy_of(taxed).flow.consumption==0&&
          core(taxed).cash("A")==core(untaxed).cash("A"),
          "aggregate consumption tax failed to reserve authority or taxed settled purchases retroactively");
    const auto opening_treasury=core(taxed).cash("A");
    taxed.advance_day();
    untaxed.advance_day();
    const auto& flow=economy_of(taxed).flow;
    check(flow.consumption>0&&economy_of(untaxed).flow.consumption==0&&
          core(taxed).cash("A")==opening_treasury+flow.receipts()-flow.expenses()+flow.raised-flow.redeemed&&
          core(taxed).cash("A")+core(taxed).cash("SECTOR")==money,
          "effective aggregate food tax did not settle real consumption into treasury");
    advance(taxed,false);
    check(!core(taxed).p1_consumption_tax_choices("A").at("food").active&&
          core(taxed).p1_authority_budget("A").reserved==budget.reserved&&
          economy_of(taxed).flow.consumption>0,
          "consumption tax repeal failed to release authority or reversed settled purchases");
    taxed.advance_day();
    check(economy_of(taxed).flow.consumption==0&&
          core(taxed).cash("A")+core(taxed).cash("SECTOR")==money,
          "repealed consumption tax still collected from later purchases");

    // Allocate the same food to a business, public procurement and a
    // household, with only half of each order delivered. Tax just the
    // household's five paid units, not the full order or the other buyers.
    society_test::Fixture f;
    auto& region=f.n.states[0];
    const auto buyer=f.seed(0,ag::seekers,10,false);
    auto it=std::find_if(region.pop.begin(),region.pop.end(),
                         [buyer](const auto& p){return p.id==buyer;});
    check(it!=region.pop.end(),"missing consumption tax fixture household");
    const auto initial_cash=it->cash;
    ag::Book book;
    book.needs.resize(region.pop.size());
    book.next_cost.resize(region.pop.size());
    book.needs[static_cast<std::size_t>(it-region.pop.begin())][ag::food]=10;
    book.inputs[ag::bakery][ag::food]=10;
    book.civil[ag::food]=book.civil_requested[ag::food]=10;
    auto& quote=region.market[ag::food];
    quote.price=10;quote.buy=30;quote.taken=15;
    region.collection=100;
    f.law.taxable[ag::food]=true;
    f.law.goods_tax=250'000;
    ag::Observation today;
    ag::Q treasury=1000;
    ag::settle(f.n,f.b,book,0,f.law,treasury,today);
    check(region.sites[ag::bakery].cost==50&&f.n.flow.procurement==50&&
          it->spent==62&&it->spent-f.n.flow.consumption==50&&
          it->cash==initial_cash-50-12&&f.n.flow.consumption==12&&
          it->week_spent==it->spent,
          "aggregate consumption tax or gross household expense includes non-household or undelivered food");
}


static void check_construction_prices_and_work(){
    namespace ag=vic25::aggregate;
    using ag::Q;
    auto fixture=ag::start();
    fixture.advance_day();
    const auto& economy=fixture.engine().base().core().core();
    const auto& base=economy.national_economy().value();
    const auto& pop=economy.people();
    // Like-for-like quantities are physically identical; prices still
    // determine the real expense and the unchanged escrow refund.
    struct ConstructionQuote { Q work, paid, refund; };
    const auto construct=[&](Q price,Q units,bool half_order){
        auto n=base;
        auto b=pop;
        auto& r=n.states[0];
        for(auto& market:r.market)market={};
        for(auto& site:r.sites)site.produced=0;
        n.capacity=0;n.private_paid=0;n.flow={};n.pool=0;
        ag::Book book;
        book.needs.resize(r.pop.size());
        book.next_cost.resize(r.pop.size());
        book.builders=32;book.private_budget=1600;
        book.works[ag::steel]=half_order?5:10;
        book.works[ag::tools]=half_order?2:5;
        auto& steel=r.market[ag::steel];
        steel.price=price;steel.buy=book.works[ag::steel];steel.taken=units;
        auto& tools=r.market[ag::tools];
        tools.price=33;tools.buy=book.works[ag::tools];tools.taken=units/2;
        ag::Rules rules;rules.mechanized=true;
        ag::Observation today;
        Q treasury=0;
        ag::settle(n,b,book,0,rules,treasury,today);
        check(n.private_paid+n.pool==1600&&n.flow.construction_paid==0&&treasury==0,
              "private construction escrow did not balance");
        return ConstructionQuote{n.capacity,n.private_paid,n.pool};
    };
    const auto empty=construct(20,0,false);
    const auto short_fill=construct(20,4,false);
    const auto half_order=construct(20,5,true);
    const auto full=construct(20,10,false);
    for(Q units:{0,4,10}){
        const auto low=construct(20,units,false);
        const auto high=construct(21,units,false);
        check(high.paid-low.paid==units&&low.refund-high.refund==units,
              "construction prices did not change actual payment and refund");
        check(low.work==high.work,"same delivered construction basket changed physical progress with price");
    }
    check(!empty.work&&short_fill.work>0&&half_order.work>0&&
          short_fill.work<full.work&&half_order.work<full.work,
          "short delivery or an affordable partial order granted full construction work");
}
static void check_aggregate_debt_attribution(){
 namespace a=vic25::aggregate;
 bool ok=true;
 for(int k=0;k<3;++k){
  a::Nation n; n.days=29; n.coupon=3650;n.domestic=k==1?0:12000;n.external=k==1?12000:0;
  n.liquidity=k==1?10000:0;n.foreign=k==1?0:10000;
  a::Q cash=k==2?1012:0;
  a::Rules law;law.blockade=k==2;
  auto ledger=[&]{return cash+n.liquidity+n.foreign;};
  auto before=ledger();
  a::finance(n,cash,law,0);
  ok &= ledger()==before && n.flow.interest==12 && n.flow.redeemed==1000 && cash==0;
  if(k==0) ok &= n.flow.raised==1012 && n.domestic==11000 && n.external==1012 && n.liquidity==1012 && n.foreign==8988;
  if(k==1) ok &= n.flow.raised==1012 && n.domestic==1012 && n.external==11000 && n.liquidity==8988 && n.foreign==1012;
  if(k==2) ok &= n.flow.raised==0 && n.domestic==11000 && n.external==0 && n.liquidity==1012 && n.foreign==10000;
 }
 check(ok,"new sovereign lender received opening debt service or changed the ledger");
}

// A route with no built capacity is disconnected even without an executable
// cross-state order. A positive-capacity empty route retains full access.
static void check_zero_capacity_route_access(){
    namespace ag=vic25::aggregate;
    struct Result {ag::Q capacity,wanted,access,price,deliveries,cash_delta;};
    const auto run=[](bool cut,bool infrastructure){
        auto opening=ag::start();
        auto n=economy_of(opening);
        auto people=opening.engine().base().core().core().people();
        for(auto& r:n.states){
            r.roads=infrastructure?1:0;r.rail=0;
            for(int g=0;g<ag::goods;++g){r.market[g]={};r.market[g].price=ag::base[g];}
        }
        n.inland.cut=cut;
        n.states[0].market[ag::grain].buy=100;
        n.states[1].market[ag::grain].buy=50;
        n.states[1].market[ag::grain].sell=50;
        ag::Rules law;law.closed=true;
        const auto initial=n.money();
        ag::clear(n,law,people);ag::reprice(n,n.states[1],law);
        return Result{n.inland.capacity,n.inland.wanted,n.states[1].access,
                      n.states[1].market[ag::grain].price,n.inland.used,n.money()-initial};
    };
    const auto unbuilt=run(false,false),cut=run(true,false),open=run(false,true);
    check(!unbuilt.capacity&&!cut.capacity&&open.capacity>0&&
          !unbuilt.wanted&&!cut.wanted&&!open.wanted&&
          !unbuilt.deliveries&&!cut.deliveries&&!open.deliveries&&
          !unbuilt.cash_delta&&!cut.cash_delta&&!open.cash_delta,
          "empty-route fixture changed capacity, settlement or cash");
    check(unbuilt.access==0&&cut.access==0&&unbuilt.price==cut.price&&
          open.access==100&&open.price>unbuilt.price,
          "zero-capacity route incorrectly grants national market access");
}

// The active economic law adjusts the national-price share of local
// quotes, not physical access, local-only electricity or the cash ledger.
static void check_traditionalism_market_price_impact(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.economic_system="traditionalism";
    opening.taxation="land_based_taxation";
    auto w=ag::start(opening);
    const auto verify=[&](bool traditional){
        const auto& d=w.engine().base().core();const auto& c=d.core();
        auto n=economy_of(w);
        const auto rules=phasegh::domestic_rules(c,n,d.state(),false);
        check(c.p2_selected_law("A","economic_system")==
              (traditional?"traditionalism":"interventionism"),
              "MAPI fixture active law");
        check(rules.market_access_price_impact_ppm==(traditional?-150'000:0),
              "MAPI statutory points");
        const auto before=n.money();
        for(auto& r:n.states){
            r.access=100;
            for(int g=0;g<ag::goods;++g){r.market[g]={};r.market[g].price=ag::base[g];}
            r.market[ag::steel].buy=25;r.market[ag::steel].sell=100;
            r.market[ag::power].buy=25;r.market[ag::power].sell=100;
        }
        n.states[1].access=0;
        n.market[ag::steel].price=ag::price(ag::base[ag::steel],275,100);
        n.market[ag::power].price=26;
        check(n.market[ag::steel].price==44&&ag::price(ag::base[ag::steel],25,100)==6,
              "MAPI fixture prices");
        ag::reprice(n,n.states[0],rules);ag::reprice(n,n.states[1],rules);
        check(n.states[0].market[ag::steel].price==(traditional?27:30)&&
              n.states[1].market[ag::steel].price==16,
              "statute changed wrong market access price");
        check(n.states[0].market[ag::power].price==10&&
              n.states[1].market[ag::power].price==10&&
              n.states[0].access==100&&n.states[1].access==0&&n.money()==before,
              "MAPI altered local-only good, route access or cash");
    };
    verify(true);
    promulgate_service_law(w,"economic_system","interventionism");
    verify(true);
    w.advance_day();verify(false);
}

// Direct tax must not disappear with the same eligible people in split cultural cohorts.
static void check_aggregate_direct_tax_rounding(){
    namespace ag=vic25::aggregate;
    const auto active=[](const char* choice){
        ag::Opening opening;opening.taxation=choice;
        auto w=ag::start(opening);
        const auto& d=w.engine().base().core();const auto& c=d.core();
        check(c.p2_selected_law("A","taxation")==choice,"direct-tax law fixture");
        return phasegh::domestic_rules(c,economy_of(w),d.state(),false);
    };
    const auto poll_law=active("per_capita_based_taxation"),land_law=active("land_based_taxation");
    check(poll_law.capitation==550&&poll_law.land_tax==275&&
          !land_law.capitation&&land_law.land_tax==550,"direct-tax rate fixture");
    struct Result {ag::Q poll{},land{},first{},second{};};
    const auto run=[&](const ag::Rules& law,int site,ag::Q first,ag::Q second,
                       ag::Q collection,bool reverse,int poor){
        society_test::Fixture f;auto& r=f.n.states[0];
        const auto a=f.seed(0,site,first,false);
        const auto b=second?f.seed(0,site,second,true):phaseb::Id{};
        r.collection=collection;
        if(poor)for(auto& p:r.pop)if(p.id==(poor==1?std::min(a,b):std::max(a,b)))p.cash=0;
        if(reverse)std::reverse(r.pop.begin(),r.pop.end());
        const auto before=f.n.money();ag::Book book;
        ag::consume(f.n,f.b,book,0,law);
        check(f.n.money()+f.n.flow.poll+f.n.flow.land==before,
              "direct-tax fractional allocation did not conserve real payments");
        Result got{f.n.flow.poll,f.n.flow.land};
        for(std::size_t j=0;j<r.pop.size();++j){
            if(r.pop[j].id==a)got.first=book.paid_direct_tax[j];
            if(b&&r.pop[j].id==b)got.second=book.paid_direct_tax[j];
        }
        return got;
    };
    const auto whole=run(poll_law,ag::seekers,2,0,100,false,0);
    const auto split=run(poll_law,ag::seekers,1,1,100,false,0);
    const auto reversed=run(poll_law,ag::seekers,1,1,100,true,0);
    check(whole.poll==1&&split.poll==whole.poll&&reversed.poll==split.poll&&
          !whole.land&&!split.land&&split.first==reversed.first&&split.second==reversed.second,
          "poll tax depended on cohort division or row order");
    const auto poor_first=run(poll_law,ag::seekers,1,1,100,false,1);
    const auto poor_reversed=run(poll_law,ag::seekers,1,1,100,true,1);
    const auto poor_second=run(poll_law,ag::seekers,1,1,100,false,2);
    check(!poor_first.poll&&!poor_reversed.poll&&poor_second.poll==1,
          "unpaid tax rounding entitlement was shifted to another payer");
    const auto land_whole=run(land_law,ag::farm,2,0,100,false,0);
    const auto land_split=run(land_law,ag::farm,1,1,100,true,0);
    check(!land_whole.poll&&!land_split.poll&&land_whole.land==1&&land_split.land==1,
          "land tax depended on cohort division");
    const auto mixed_whole=run(poll_law,ag::farm,11,0,90,false,0);
    const auto mixed_split=run(poll_law,ag::farm,7,4,90,false,0);
    const auto mixed_reverse=run(poll_law,ag::farm,7,4,90,true,0);
    check(mixed_whole.poll==5&&mixed_whole.land==2&&mixed_split.poll==5&&mixed_split.land==2&&
          mixed_split.first==4&&mixed_split.second==3&&
          mixed_reverse.first==4&&mixed_reverse.second==3,
          "double-rounding allocation overcharged a fractional cohort or changed existing tax rates");
}

// Consumption taxes settle on actual household deliveries, not cultural
// row boundaries; business and public purchases are never taxable.
static void check_aggregate_consumption_tax_rounding(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.taxation="consumption_based_taxation";
    opening.taxes=phasec::WageTaxLevel::very_high;
    auto w=ag::start(opening);w.advance_day();
    const auto day=w.day_index();phasegh::World::Plan plan;
    plan[9].push_back([day](phasegh::Stage& s){
        s.phase_c().set_executive_consumption_tax("A","HEAD","grain",true,day);
    });
    w.advance_day(plan);w.advance_day();
    const auto& d=w.engine().base().core();
    const auto law=phasegh::domestic_rules(d.core(),economy_of(w),d.state(),false);
    check(law.taxable[ag::grain]&&law.goods_tax==350'000,"actual consumption-tax fixture");
    struct Result {ag::Q tax{},first{},second{};};
    const auto run=[&](bool split,bool reverse,bool partial){
        society_test::Fixture f;auto& r=f.n.states[0];
        const auto a=f.seed(0,ag::seekers,split?1:2,false);
        const auto b=split?f.seed(0,ag::seekers,1,true):phaseb::Id{};
        if(reverse)std::reverse(r.pop.begin(),r.pop.end());
        r.collection=100;r.market[ag::grain].price=10;
        ag::Book book;book.needs.resize(r.pop.size());book.next_cost.resize(r.pop.size());
        for(std::size_t i=0;i<r.pop.size();++i)
            if(r.pop[i].id==a||(b&&r.pop[i].id==b))
                book.needs[i][ag::grain]=(split?1:2)*(partial?2:1);
        if(partial){
            book.inputs[ag::bakery][ag::grain]=2;
            book.civil[ag::grain]=book.civil_requested[ag::grain]=2;
            r.market[ag::grain].buy=8;r.market[ag::grain].taken=4;
        }else r.market[ag::grain].buy=r.market[ag::grain].taken=2;
        r.sites[ag::farm].produced=r.market[ag::grain].taken;
        r.market[ag::grain].sell=r.market[ag::grain].sold=r.sites[ag::farm].produced;
        const auto before=f.n.money();
        ag::Observation today;ag::Q treasury=1000;
        ag::settle(f.n,f.b,book,0,law,treasury,today);
        Result got{f.n.flow.consumption};
        for(const auto& p:r.pop)if(p.id==a)got.first=p.spent;
        else if(b&&p.id==b)got.second=p.spent;
        check(got.first+got.second==20+got.tax&&today.consumption==20,
              "consumption tax did not use delivered household goods");
        if(partial)check(f.n.flow.procurement==10&&r.sites[ag::bakery].cost==10,
                         "consumption tax included business or public purchases");
        else check(f.n.money()+got.tax==before&&r.sites[ag::farm].revenue==20,
                   "consumption tax changed buyer cash or seller receipts");
        return got;
    };
    const auto whole=run(false,false,false),split=run(true,false,false);
    const auto reverse=run(true,true,false),partial=run(true,false,true);
    check(whole.tax==7&&split.tax==7&&reverse.tax==7&&partial.tax==7&&
          split.first==reverse.first&&split.second==reverse.second,
          "consumption tax depended on POP division or undelivered goods");
    // Old funded orders are not made unaffordable by the regional
    // rounding. Extra tax units can only use actual remaining payer cash.
    const auto funded_orders=[&](bool both_tight){
        society_test::Fixture f;auto& r=f.n.states[0];
        const auto poor=f.seed(0,ag::seekers,30,false);
        const auto funded=f.seed(0,ag::seekers,30,true);
        r.collection=100;
        for(auto& q:r.market){q.price=100;q.fill=100;}
        r.market[ag::grain].price=10;
        for(auto& p:r.pop)if(p.id){p.cash=p.id==poor||both_tight?13:14;p.standard=12;}
        ag::Book book;ag::consume(f.n,f.b,book,0,law);
        for(std::size_t i=0;i<r.pop.size();++i)if(r.pop[i].id)
            check(book.needs[i][ag::grain]==1,
                  "regional tax rounding denied a previously affordable order");
        for(auto& q:r.market)q.taken=q.buy;
        ag::Observation today;ag::Q treasury=1000;
        ag::settle(f.n,f.b,book,0,law,treasury,today);
        check(f.n.flow.consumption==(both_tight?6:7)&&today.consumption==20&&
              std::all_of(r.pop.begin(),r.pop.end(),[](const auto& p){return !p.id||p.cash==0;}),
              "regional rounding failed affordable actual tax settlement");
    };
    funded_orders(false);funded_orders(true);
    // With one active household the aggregate liability is the exact
    // original two-stage floor, so no additional unit can be assessed.
    society_test::Fixture single;
    auto& only=single.n.states[0];
    single.seed(0,ag::seekers,30,false);
    only.collection=100;
    for(auto& q:only.market){q.price=100;q.fill=100;}
    only.market[ag::grain].price=10;
    for(auto& p:only.pop)if(p.id){p.cash=13;p.standard=12;}
    ag::Book single_book;ag::consume(single.n,single.b,single_book,0,law);
    check(only.market[ag::grain].buy==1,
          "single household cannot afford its exact rounded consumption tax");
    for(auto& q:only.market)q.taken=q.buy;
    ag::Observation single_today;ag::Q single_treasury=1000;
    ag::settle(single.n,single.b,single_book,0,law,single_treasury,single_today);
    check(single.n.flow.consumption==3&&single_today.consumption==10&&
          std::all_of(only.pop.begin(),only.pop.end(),[](const auto& p){return !p.id||p.cash==0;}),
          "single-household marginal funds changed at settlement");
}

// A restart decision must price the same freight, trade premium, funded
// export budget and capacity that the re-opened centre actually settles.
static void check_trade_restart_forecast(){
    namespace ag=vic25::aggregate;
    for(int scenario=0;scenario<3;++scenario){
        society_test::Fixture f;
        auto& n=f.n;auto& r=n.states[1];
        n.foreign=scenario==0?900'000:10'000;
        n.firms[ag::commerce].active=true;
        r.sites[ag::trade].owner=ag::commerce;
        r.sites[ag::trade].wage=26;
        r.ships=r.ports=2;
        n.sea.freight=1+n.sea.distance/300;
        const auto id=f.seed(1,ag::trade,12,false);
        for(auto& p:r.pop)if(p.id==id)p.pay=26;
        f.b.hire(id,12,std::string(ag::regions[1])+":"+ag::names[ag::trade],
                 ag::occupation(ag::trade,0),30*26,{});
        f.law.trade_rate=5;
        if(scenario!=1){r.market[ag::ore].buy=scenario?200:40;r.market[ag::ore].price=35;}
        if(scenario!=0){r.market[ag::wood].sell=300;r.market[ag::wood].price=1;}
        const auto opening=n.foreign;
        const auto expected=ag::trade_opportunity(n,f.law);
        ag::clear(n,f.law,f.b);
        const auto carrier=n.firms[ag::commerce].revenue;
        const auto wage=ag::payroll(r,f.b,ag::trade);
        ag::Q net=0;
        for(int g=0;g<ag::goods;++g)net+=(r.market[g].imports-r.market[g].exports)*r.market[g].price;
        check(net==(n.foreign-opening)+n.flow.tariff+carrier,
              "international trade payment conservation");
        check(expected==carrier-wage,"restart forecast did not match settled trade profit");
        if(scenario==0)
            check(r.market[ag::ore].imports==40&&carrier==640&&expected==328,
                  "profitable low-volume import fixture");
        if(scenario==1)
            check(r.market[ag::wood].exports>0&&r.market[ag::wood].exports<300,
                  "export cash limit did not bind");
        if(scenario==2)
            check(r.market[ag::ore].imports>0&&r.market[ag::wood].exports>0&&n.sea.used<=n.sea.capacity,
                  "shared capacity and import-backed export fixture");
    }
}
static void check_trade_forecast_statutory_payroll(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    const auto run=[&](ag::Q minimum,ag::Q vacant_margin){
        const auto& d=world.engine().base().core();const auto& c=d.core();
        auto n=economy_of(world);auto people=c.people();
        const auto law=phasegh::domestic_rules(c,n,d.state(),false);
        check(law.minimum_wage==minimum,"trade wage forecast law activation");
        ag::labor(n,people,1,law);
        auto& r=n.states[1];auto& carrier=n.firms[r.sites[ag::trade].owner];
        for(auto& state:n.states)for(auto& q:state.market){q.buy=q.sell=q.taken=q.sold=0;}
        n.foreign=900000;
        auto& q=r.market[ag::ore];q.buy=33;
        const auto quoted=(ag::partner_price(ag::ore)*ag::policy::trade_index(n.foreign)+50)/100;
        const auto duty=(quoted*law.tariff_rate(false)+99)/100;
        q.price=quoted+duty+10;
        const auto forecast=ag::trade_opportunity(n,law,&people);
        auto vacant=people;
        ag::release_workers(r,vacant,ag::trade,6);
        const auto partial_bill=ag::payroll(r,vacant,ag::trade);
        const auto neutral=ag::pay_rate(r.sites[ag::trade],ag::trade,0,{},law.minimum_wage);
        check(ag::trade_shift_payroll(n,law,&vacant)==partial_bill+6*neutral&&
              ag::trade_opportunity(n,law,&vacant)==330-partial_bill-6*neutral,
              "partly staffed trade forecast duplicated or guessed identity wages");
        ag::release_workers(r,vacant,ag::trade,6);
        check(ag::trade_shift_payroll(n,law,&vacant)==12*neutral&&
              ag::trade_opportunity(n,law,&vacant)==vacant_margin,
              "unfilled restart posts ignored statutory floor");
        const auto wages=ag::payroll(r,people,ag::trade);
        const auto old_receipts=carrier.revenue;
        ag::clear(n,law,people);
        const auto receipt=carrier.revenue-old_receipts;
        check(n.jobs(people,1,ag::trade)==12&&n.sea.used==33&&receipt==330&&
              wages==348&&wages==ag::trade_shift_payroll(n,law,&people)&&
              forecast==receipt-wages&&forecast==-18,
              "restart margin ignored actual statutory paid wage");
    };
    run(15,18);
    promulgate_service_law(world,"labor_rights","worker_protections");
    run(15,18);
    world.advance_day();
    run(29,-18);
    promulgate_service_law(world,"labor_rights","no_workers_rights");
    run(29,-18);
    world.advance_day();
    run(15,18);
}

static void check_welfare_borrowing_uses_eligible_claims(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    const auto& core=world.engine().base().core().core();
    ag::Q baseline=0;
    for(int mode:{0,2,3}){
        auto n=*core.national_economy();
        auto people=core.people();
        ag::Rules law;
        law.welfare=mode;law.civil_wage=32;law.minimum_wage=15;
        for(auto& r:n.states)r.relief=0;
        const auto initial=n.money();
        ag::day(n,people,law,0);
        const auto treasury=n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        check(treasury>=0&&n.money()+treasury==initial,"welfare borrowing cash conservation");
        check(!n.flow.welfare,"uncovered welfare paid");
        if(mode==0)baseline=n.flow.raised;
        else check(n.flow.raised==baseline,"uncovered welfare caused borrowing");
    }
    {
        society_test::Fixture f;
        f.seed(0,ag::seekers,10,false);
        f.n.states[0].relief=3;f.law.welfare=2;
        check(ag::anticipated_welfare(f.n,f.b,0,f.law)==18,
              "poor relief forecast ignored eligible claim cap");
    }
    {
        society_test::Fixture f;
        auto& r=f.n.states[0];
        const auto id=f.seed(0,ag::farm,10,false);
        for(auto& p:r.pop)if(p.id==id)p.pay=20;
        f.b.hire(id,10,std::string(ag::regions[0])+":"+ag::names[ag::farm],
                 ag::occupation(ag::farm,0),30*20,{});
        f.law.welfare=3;f.law.wage_tax=200'000;r.relief=5;
        const auto forecast=ag::anticipated_welfare(f.n,f.b,0,f.law);
        ag::wages(r,f.b,ag::farm,200,f.law,f.n.flow);
        ag::Q treasury=1000;ag::Book book;
        ag::services(f.n,f.b,book,0,f.law,treasury);
        check(forecast==43&&f.n.flow.welfare==forecast&&treasury==1000-forecast,
              "wage support forecast disagreed with net wages and covered workers");
    }
}
static void check_aggregate_refinancing_coupon(){
    namespace ag=vic25::aggregate;
    for(int scenario=0;scenario<4;++scenario){
        ag::Nation n;
        n.days=scenario==3?28:29;n.coupon=3650;
        n.domestic=scenario==1?0:scenario==2?108'000:120'000;
        n.external=120'000-n.domestic;
        n.liquidity=scenario==1?100'000:scenario==2?5'000:0;
        n.foreign=100'000;
        ag::Q treasury=0;ag::Rules law;
        const auto debt=n.debt(),coupon=n.coupon,ext=n.external;
        const auto before=n.money()+treasury;
        ag::finance(n,treasury,law,20'000);
        const auto ext_paid=n.flow.redeemed*ext/debt;
        const auto outside=n.external+ext_paid-ext;
        const auto domestic=n.flow.raised-outside;
        const auto expected=((debt-n.flow.redeemed)*coupon+domestic*n.rate+outside*(n.rate+200))/n.debt();
        check(n.money()+treasury==before&&n.flow.raised>0&&outside>=0&&domestic>=0,
              "refinancing coupon fixture broke funding");
        check(n.coupon==expected,"refinancing coupon retained repaid principal");
        if(scenario==0){
            check(n.flow.redeemed==10'000&&n.flow.raised==30'000&&n.coupon==3060,
                  "same-day external refinancing coupon fixture drift");
            n.days=30;n.flow={};ag::finance(n,treasury,law,0);
            check(n.flow.interest==118&&n.money()+treasury==before,
                  "next-day interest did not use remaining weighted principal");
        }
    }
    {
        ag::Nation n;n.days=29;n.domestic=1;n.coupon=3650;
        ag::Q treasury=2;ag::Rules law;
        const auto before=n.money()+treasury;
        ag::finance(n,treasury,law,0);
        check(!n.debt()&&!n.coupon&&n.flow.redeemed==1&&n.flow.interest==1&&
              n.money()+treasury==before,"fully repaid debt retained a coupon or lost lender cash");
        n.days=30;n.flow={};
        ag::finance(n,treasury,law,2);
        check(n.debt()==2&&n.coupon==n.rate&&n.flow.interest==0&&
              n.money()+treasury==before,"new borrowing after full repayment inherited old coupon");
    }
}
static void check_statutory_office_payroll(){
    namespace ag=vic25::aggregate;
    auto w=ag::start();
    const auto cash=w.engine().base().core().core().cash("A")+
                    w.engine().base().core().core().cash("SECTOR");
    std::array<ag::Q,4> opening{};
    const auto verify=[&](ag::Q office_wage,ag::Q other_wage,ag::Q legal_modifier){
        const auto& c=w.engine().base().core().core();
        const auto& n=economy_of(w);
        check(c.p2_government_office_wage_modifier_ppm("A")==legal_modifier,"office statute not active as expected");
        std::array<ag::Q,4> paid{};
        for(int k=0;k<2;++k){
            const auto& r=n.states[k];
            for(int i=ag::office;i<=ag::barracks;++i){
                const auto expected=i==ag::office?office_wage:i==ag::barracks?28:other_wage;
                check(r.sites[i].wage==expected,"office statute changed the wrong posted wage");
                for(const auto& p:r.pop)if(p.id&&p.site==i){
                    auto rights=c.p2_social_rights("A",p.id,ag::regions[k]);
                    const auto exact=ag::pay_rate(r.sites[i],i,p.role,rights,15);
                    check(p.pay==exact&&(!c.people().employed(p.id)||
                          c.people().job(p.id)->wage_per_month==30*exact),
                          "paid office contract did not use the legal posted wage");
                }
                paid[i-ag::office]+=ag::payroll(r,c.people(),i);
            }
        }
        check(paid[0]>0&&paid[1]>0&&paid[2]>0&&paid[3]>0&&
              n.flow.civil==paid[0]+paid[1]+paid[2]&&n.flow.army==paid[3]&&
              c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money(),
              "office payroll cash or gross settlement drift");
        return paid;
    };
    w.advance_day();opening=verify(32,32,0);
    promulgate_service_law(w,"bureaucracy","communal_administration");
    check(verify(32,32,0)==opening,"pending office law changed payroll");
    w.advance_day();
    auto changed=verify(28,32,-150'000);
    check(changed[0]<opening[0]&&changed[1]==opening[1]&&changed[2]==opening[2]&&changed[3]==opening[3],
          "office-only statute did not change actual payroll");
    phasegh::World::Plan wage;
    wage[9].push_back([](phasegh::Stage& s){
        s.phase_c().set_executive_government_wage_level("A","HEAD",phasec::GovernmentWageLevel::low);
    });
    w.advance_day(wage);verify(28,32,-150'000);
    w.advance_day();verify(23,28,-150'000);
    promulgate_service_law(w,"bureaucracy","appointed_bureaucrats");
    verify(23,28,-150'000);
    w.advance_day();verify(28,28,0);
}

static void check_partner_isolationism(){
    namespace ag=vic25::aggregate;
    ag::Opening o;o.diplomatic_counterpart=true;auto w=ag::start(o);
    const auto cash=w.engine().base().core().core().cash("A")+
                    w.engine().base().core().core().cash("SECTOR")+
                    w.engine().base().core().core().cash("B");
    const auto enact=[&](std::string choice){
        const auto today=w.day_index();phasegh::World::Plan p;
        p[9].push_back([today,choice](phasegh::Stage& s){
            auto& c=s.phase_c();phasec::P2Bill bill;
            bill.id="B:trade-bill:"+choice;bill.country="B";bill.proposer="PM_B";
            bill.legal_basis="foreign:charter";bill.effective_day=today+1;
            bill.proposed_base={"B:trade-statute:"+choice,"B","trade_policy","national",choice,"foreign:charter"};
            c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
            c.p2_promulgate_bill(bill.id,"HEAD_B",today);
        });
        w.advance_day(p);
    };
    const auto verify=[&](bool closed){
        const auto& c=w.engine().base().core().core();const auto& n=economy_of(w);
        check(c.p2_selected_law("A","trade_policy")=="protectionism"&&
              c.p2_selected_law("B","trade_policy")==
                  (closed?"isolationism":"protectionism"),"partner law timing changed");
        ag::Q im=0,ex=0;for(const auto& m:n.market){im+=m.imports;ex+=m.exports;}
        check(closed?(!im&&!ex&&!n.sea.capacity&&!n.sea.used&&!n.flow.tariff):
              (im>0&&ex>0&&n.sea.used>0),"partner isolationism did not restrict the actual trade");
        check(n.inland.used>0&&!n.blockaded&&
              c.cash("A")+c.cash("SECTOR")+c.cash("B")==cash&&c.cash("SECTOR")==n.money(),
              "partner isolationism blocked domestic transport, set false blockade or lost cash");
    };
    for(int d=0;d<5;++d)w.advance_day();
    verify(false);
    enact("isolationism");verify(false);
    for(int d=0;d<4;++d){w.advance_day();verify(true);}
    enact("protectionism");verify(true);
    w.advance_day();verify(false);
    // Ordinary trade closure is narrower than foreign financial access.
    ag::Nation n;n.foreign=100'000;ag::Q treasury=0;
    ag::Rules law;law.partner_trade_closed=true;
    const auto before=n.money();
    ag::finance(n,treasury,law,2'000);
    check(n.external==2'000&&treasury==2'000&&n.money()+treasury==before,
          "partner commodity restriction also closed external credit");
}

static void check_aggregate_monthly_trade_quota(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.diplomatic_counterpart=true;
    auto w=ag::start(opening);w.advance_day();
    const auto cash=w.engine().base().core().core().cash("A")+
                    w.engine().base().core().core().cash("SECTOR");
    phasegh::World::Plan plan;
    plan[9].push_back([](phasegh::Stage& s){
        std::vector<phasegh::TreatyClause> clauses;
        for(int g=0;g<ag::goods;++g)if(g!=ag::power&&g!=ag::grain){
            phasegh::TreatyClause c;
            c.id="quota-"+std::to_string(g);c.obligor="A";c.beneficiary="B";
            c.good=ag::labels[g];c.kind=phasegh::ClauseKind::trade_quota;
            c.amount=g==ag::fiber?10000:1;clauses.push_back(c);
        }
        s.propose_treaty_package("Q",{"A","B"},clauses,"A","HEAD");
        s.ratify_package_member("Q","B","PM_B");
    });
    w.advance_day(plan);
    check(!w.engine().diplomacy().treaties.at("Q").active&&
          w.engine().diplomacy().quota_used.empty(),"pending quota applied");
    bool pending_trade=false;
    for(int d=0;d<60&&!w.engine().diplomacy().treaties.at("Q").active;++d){
        const auto& n=economy_of(w);
        pending_trade|=n.market[ag::fish].imports>1||n.market[ag::steel].exports>1;
        w.advance_day();
    }
    check(pending_trade&&w.engine().diplomacy().treaties.at("Q").active,
          "quota fixture has no pending trade or activation");
    const auto first=w.engine().month();
    std::array<ag::Basket,2> used{};
    auto month=first;
    bool imported=false,exported=false,underfill=false,reset_trade=false;
    for(int d=0;d<75;++d){
        const auto& e=w.engine();const auto& n=economy_of(w);
        const auto shipment_month=daily::legacy_month(daily::from_day_index(w.day_index()-1));
        if(shipment_month!=month){used={};month=shipment_month;}
        const auto& ledger=e.diplomacy().quota_used;
        for(int g=0;g<ag::goods;++g)if(g!=ag::power&&g!=ag::grain){
            used[0][g]+=n.market[g].imports;used[1][g]+=n.market[g].exports;
            for(int side=0;side<2;++side){
                auto key=std::make_tuple(std::string("Q"),"quota-"+std::to_string(g),
                                         std::string(side?"B":"A"),month);
                auto it=ledger.find(key);
                const auto amount=used[side][g];const ag::Q cap=g==ag::fiber?10000:1;
                check(amount<=cap&&(amount?it!=ledger.end()&&it->second==amount:it==ledger.end()),
                      "quota ledger differs from accepted directional shipments");
                if(g==ag::fiber&&amount>0&&amount<cap)underfill=true;
                if(g!=ag::fiber&&amount>0){
                    if(side)exported=true;else imported=true;
                    if(month>first)reset_trade=true;
                }
            }
        }
        for(const auto& [key,amount]:ledger)
            check(std::get<3>(key)==month&&amount>0,"old or empty quota usage retained");
        const auto& c=e.base().core().core();
        check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money(),"quota cash drift");
        w.advance_day();
    }
    check(imported&&exported&&underfill&&reset_trade,"quota fixture missed trade/reset/underfill");
}


static void check_aggregate_agricultural_yield_law(){
    namespace ag=vic25::aggregate;
    for(const auto* enacted:{"industry_banned","extraction_economy"}){
        auto w=ag::start(),control=ag::start();
        const auto cash=w.engine().base().core().core().cash("A")+
                        w.engine().base().core().core().cash("SECTOR");
        const auto verify=[&](ag::Q modifier,const std::array<std::array<ag::Q,3>,2>& efficiency){
            const auto& c=w.engine().base().core().core();const auto& n=economy_of(w);
            check(c.p2_agricultural_throughput_ppm("A","building_group_bg_agriculture_throughput_add")==modifier&&
                  c.p2_agricultural_throughput_ppm("A","building_group_bg_plantations_throughput_add")==modifier&&
                  !c.p2_agricultural_throughput_ppm("A","building_group_bg_ranching_throughput_add"),
                  "agricultural statute was not effective as expected");
            for(int k=0;k<2;++k)for(int i=ag::farm;i<=ag::plantation;++i){
                const auto& f=n.states[k].sites[i];
                const auto base=ag::output_at(i,f.advanced,n.jobs(c.people(),k,i));
                const auto output=ag::pct(base*(1'000'000+(i==ag::ranch?0:modifier))/1'000'000,efficiency[k][i]);
                check(f.produced==output&&n.jobs(c.people(),k,i)>0,
                      "output of actual paid agricultural crew missed scoped legal yield");
            }
            check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money(),"agricultural yield cash drift");
        };
        const auto before=[&](){
            std::array<std::array<ag::Q,3>,2> r{};
            for(int k=0;k<2;++k)for(int i=ag::farm;i<=ag::plantation;++i)
                r[k][i]=economy_of(w).states[k].sites[i].efficiency;
            return r;
        };
        w.advance_day();control.advance_day();
        auto eff=before();promulgate_service_law(w,"economic_system",enacted);
        control.advance_day();verify(0,eff);
        eff=before();w.advance_day();control.advance_day();verify(100'000,eff);
        for(int k=0;k<2;++k)for(int i=ag::farm;i<=ag::plantation;++i){
            const auto& n=economy_of(w);const auto& baseline=economy_of(control);
            check(n.jobs(w.engine().base().core().core().people(),k,i)==
                  baseline.jobs(control.engine().base().core().core().people(),k,i),
                  "legal yield altered staffing on same-day matched shift");
            const auto actual=n.states[k].sites[i].produced,old=baseline.states[k].sites[i].produced;
            check(i==ag::ranch?actual==old:actual>old,"yield law affected wrong product group");
        }
        eff=before();promulgate_service_law(w,"economic_system","interventionism");
        verify(100'000,eff);
        eff=before();w.advance_day();verify(0,eff);
    }
}

static void check_aggregate_taxed_buyer_substitution(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.taxation="consumption_based_taxation";
    opening.taxes=phasec::WageTaxLevel::very_high;
    auto world=ag::start(opening);world.advance_day();
    const auto cash=world.engine().base().core().core().cash("A")+
                    world.engine().base().core().core().cash("SECTOR");
    const auto day=world.day_index();phasegh::World::Plan plan;
    plan[9].push_back([day](phasegh::Stage& s){
        s.phase_c().set_executive_consumption_tax("A","HEAD","grain",true,day);
    });
    world.advance_day(plan);
    check(!economy_of(world).flow.consumption,"grain tax applied before decision took effect");
    world.advance_day();
    const auto& d=world.engine().base().core();
    const auto& c=d.core();
    auto law=phasegh::domestic_rules(c,economy_of(world),d.state(),false);
    check(law.taxable[ag::grain]&&law.goods_tax==350'000&&economy_of(world).flow.consumption>0&&
          c.cash("A")+c.cash("SECTOR")==cash,"funded grain tax fixture not active");
    const auto trial=[&](bool taxed,ag::Q collection,ag::Q grain_price,ag::Q budget){
        society_test::Fixture f;f.seed(0,ag::dependents,1000,false);
        auto& r=f.n.states[0];
        for(auto& q:r.market){q.price=10;q.fill=100;}
        r.market[ag::grain].price=grain_price;r.collection=collection;
        for(auto& p:r.pop)if(p.id){p.cash=budget;p.standard=12;}
        auto active=law;active.taxable.fill(false);active.taxable[ag::grain]=taxed;
        ag::Book book;ag::consume(f.n,f.b,book,0,active);
        ag::Basket bought{};
        for(int g=0;g<ag::goods;++g)bought[g]=r.market[g].buy;
        check(r.market[ag::grain].price==grain_price&&r.market[ag::fish].price==10,
              "buyer tax changed seller quote");
        ag::Q order_value=0;for(int g=0;g<ag::goods;++g)order_value+=bought[g]*r.market[g].price;
        const auto paid=order_value+(taxed?ag::collect(bought[ag::grain]*grain_price,active.goods_tax,collection):0);
        check(paid<=budget,"tax-sensitive household bid exceeded its funds");
        return bought;
    };
    const auto untaxed=trial(false,100,10,100'000);
    const auto taxed=trial(true,100,10,100'000);
    const auto partial=trial(true,50,10,100'000);
    const auto uncollected=trial(true,0,10,100'000);
    check(untaxed[ag::grain]==untaxed[ag::fish]&&
          taxed[ag::grain]<partial[ag::grain]&&partial[ag::grain]<untaxed[ag::grain]&&
          taxed[ag::fish]>partial[ag::fish]&&partial[ag::fish]>untaxed[ag::fish]&&
          uncollected==untaxed,"effective buyer tax did not adjust staple substitution smoothly");
    check(taxed[ag::grain]+taxed[ag::fish]+taxed[ag::food]==
          untaxed[ag::grain]+untaxed[ag::fish]+untaxed[ag::food],
          "tax alone changed the fully funded staple quantity");
    const auto cheap_grain=trial(false,100,9,60);
    const auto taxed_grain=trial(true,100,9,60);
    check(cheap_grain[ag::grain]==6&&!cheap_grain[ag::fish]&&
          !taxed_grain[ag::grain]&&taxed_grain[ag::fish]==6,
          "cash-constrained basket prioritized nominal shelf prices");
    ag::Quote a,b;a.price=b.price=10;a.fill=b.fill=100;
    check(ag::preferred_units(100,a,b,13'500'000,10'000'000)==43&&
          ag::preferred_units(100'000'000,a,b,13'500'000,10'000'000)==42'553'191,
          "normalized fixed-point substitute weighting lost precision");
}

static void check_consumption_tax_does_not_fake_deprivation(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.taxation="consumption_based_taxation";
    opening.taxes=phasec::WageTaxLevel::very_high;
    auto world=ag::start(opening);world.advance_day();
    const auto day=world.day_index();phasegh::World::Plan plan;
    plan[9].push_back([day](phasegh::Stage& s){
        s.phase_c().set_executive_consumption_tax("A","HEAD","grain",true,day);
    });
    world.advance_day(plan);
    const auto cash=world.engine().base().core().core().cash("A")+
                    world.engine().base().core().core().cash("SECTOR");
    struct Prior{ag::Q week_spent,count,standard;int radical,loyal,site;};
    bool complete=false,incomplete=false;
    for(int tick=0;tick<4;++tick){
        std::map<phaseb::Id,Prior> prior;
        const auto& c0=world.engine().base().core().core();
        for(const auto& r:economy_of(world).states)for(const auto& p:r.pop)
            if(p.id&&c0.p3_attitudes().contains(p.id)){
                const auto a=c0.p3_attitudes().at(p.id);
                prior[p.id]={p.week_spent,c0.people().slice(p.id).count,p.standard,a.radical_ppm,a.loyal_ppm,p.site};
            }
        world.advance_day();
        const auto& c=world.engine().base().core().core();const auto& n=economy_of(world);
        check(n.flow.consumption>0&&c.cash("A")+c.cash("SECTOR")==cash&&
              c.cash("SECTOR")==n.money(),"taxed political observation lost actual collection or cash");
        if(n.days%7==0)continue;
        for(int k=0;k<2;++k)for(const auto& p:n.states[k].pop)
            if(p.id&&prior.contains(p.id)&&c.p3_attitudes().contains(p.id)){
                const auto old=prior.at(p.id);const auto a=c.p3_attitudes().at(p.id);
                if(old.count!=c.people().slice(p.id).count||old.site!=p.site||
                   old.standard!=p.standard||!p.needs||
                   c.people().employed(p.id)!=old.count||c.food_grievance(ag::regions[k])!=0)continue;
                const auto gross=p.week_spent-old.week_spent;
                check(p.spent==gross,"daily expenditure differs from settled gross buyer payment");
                if(gross==p.needs){
                    const auto radical=std::max(0,old.radical-1100);
                    const auto loyal=std::min(1'000'000-radical,old.loyal+500);
                    check(a.radical_ppm==radical&&a.loyal_ppm==loyal,
                          "fully supplied taxed household incurred false political deprivation");
                    complete=true;
                }else if(gross<p.needs){
                    check(a.loyal_ppm<=old.loyal,"actual basket shortage no longer caused hardship");
                    incomplete=true;
                }
            }
    }
    check(complete&&incomplete,"taxed political fixture lacks fully supplied and unsupplied employed cohorts");
}

static void check_trade_working_capital(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    for(int j=0;j<7;++j)world.advance_day();
    const auto& core=world.engine().base().core().core();
    const auto original=economy_of(world);
    ag::Rules law;law.civil_wage=32;
    const int owner=original.states[1].sites[ag::trade].owner;
    check(ag::trade_opportunity(original,law)>0&&original.jobs(core.people(),1,ag::trade)==12,
          "trade working-capital fixture requires profitable operating centre");
    const auto run=[&](bool empty,bool credit){
        auto n=original;auto people=core.people();
        auto& f=n.firms[owner];
        if(empty){n.liquidity+=f.cash;f.cash=0;}
        f.limit=credit?10000:0;f.revenue=credit?700:0;
        const auto before=n.money()+core.cash("A");
        ag::day(n,people,law,core.cash("A"));
        const auto treasury=core.cash("A")+n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        check(n.money()+treasury==before&&f.cash>=0&&f.debt<=f.limit,
              "trade working-capital settlement escaped cash or credit limit");
        return std::pair{n,n.jobs(people,1,ag::trade)};
    };
    const auto [funded,staff]=run(false,true);
    const auto [borrowed,borrowed_staff]=run(true,true);
    const auto [denied,denied_staff]=run(true,false);
    check(staff==12&&funded.sea.used==312&&borrowed_staff==staff&&borrowed.sea.used==funded.sea.used&&
          !denied_staff&&!denied.sea.used,
          "trade wage credit did not preserve a profitable shift within its actual limit");
    // Share a single owner and credit line across plant and port shifts.
    auto n=original;auto people=core.people();
    auto& f=n.firms[owner];
    const auto& r=n.states[1];
    n.states[1].sites[ag::workshop].owner=owner;
    n.liquidity+=f.cash;f.cash=0;f.limit=500;f.debt=0;
    const auto before=n.liquidity;
    std::array<ag::Book,2> books{};
    ag::reserve_shifts(n,people,books,law);
    ag::Q reserved=0;
    for(int k=0;k<2;++k)for(int i=0;i<=ag::trade;++i)
        if(n.states[k].sites[i].owner==owner)reserved+=books[k].reserve[i];
    check(f.debt==500&&n.liquidity==before-500&&reserved<=f.cash&&books[1].reserve[ag::trade]>0,
          "trade and factory did not share one capped credit line");
    (void)r;
    ag::produce(n,people,books[1],1,law,true);
    check(f.cash>=0,"paid trade shift spent another facility's reservation");
}

static void check_trade_site_receipts_and_payroll(){
    namespace ag=vic25::aggregate;
    for(bool cut:{false,true}){
        ag::Opening config;config.blockade=config.disconnected=cut;
        auto world=ag::start(config);
        const auto before=world.engine().base().core().core().cash("A")+
                          world.engine().base().core().core().cash("SECTOR");
        for(int day=0;day<28;++day){
            world.advance_day();
            const auto& c=world.engine().base().core().core();
            const auto& n=economy_of(world);const auto& port=n.states[1].sites[ag::trade];
            const auto& carrier=n.firms[port.owner];
            check(port.cost==ag::payroll(n.states[1],c.people(),ag::trade)&&port.cost>0&&
                  port.revenue==n.transport_income&&carrier.revenue==port.revenue&&
                  carrier.cost==port.cost&&n.states[0].sites[ag::trade].cost==0&&
                  n.states[0].sites[ag::trade].revenue==0&&
                  c.cash("A")+c.cash("SECTOR")==before,
                  "trade site display did not mirror the existing paid ledger");
            check(cut?port.revenue==0:port.revenue>0,
                  "disconnected/open trade fixture did not settle the expected traffic");
        }
    }
    auto opening=ag::start();for(int j=0;j<7;++j)opening.advance_day();
    const auto& c=opening.engine().base().core().core();
    auto n=economy_of(opening);auto people=c.people();
    ag::Rules law;law.civil_wage=32;
    auto& port=n.states[1].sites[ag::trade];
    port.owner=ag::industrial;
    // Same owner has several production plants and this port: don't report
    // their receipts or interest as the trade site's own sales or wages.
    const auto before=n.money()+c.cash("A");
    ag::day(n,people,law,c.cash("A"));
    const auto& industrial=n.firms[ag::industrial];
    ag::Q sales=0,expenses=0;
    for(const auto& r:n.states)for(int i=0;i<=ag::trade;++i)
        if(i!=ag::construction&&r.sites[i].owner==ag::industrial){
            sales+=r.sites[i].revenue;expenses+=r.sites[i].cost;
        }
    check(port.revenue==n.transport_income&&port.revenue>0&&
          port.cost==ag::payroll(n.states[1],people,ag::trade)&&
          industrial.revenue==sales&&industrial.cost==expenses+industrial.interest&&
          n.money()+c.cash("A")+n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed==before,
          "shared owner trade site duplicated other site revenue/cost or cash");
    // An idle port cannot inherit yesterday's site receipts; actual road
    // haulage goes to the existing household fallback, not its owner's site.
    port.idle_days=1;port.revenue=123;port.cost=456;
    ag::release_workers(n.states[1],people,ag::trade,people.population());
    auto& r0=n.states[0];auto& r1=n.states[1];
    for(auto& r:n.states)for(auto& q:r.market){q={};q.price=10;}
    r0.market[ag::ore].sell=100;r1.market[ag::ore].buy=100;r1.market[ag::ore].price=35;
    const auto old=industrial.revenue;
    ag::Q household=0;for(const auto& p:r1.pop)household+=p.cash;
    ag::clear(n,law,people);
    ag::Q after=0;for(const auto& p:r1.pop)after+=p.cash;
    check(n.inland.used>0&&n.sea.used==0&&port.revenue==0&&industrial.revenue==old&&
          after-household==n.transport_income,
          "idle port showed road household freight as its own receipt");
    ag::Book book;ag::produce(n,people,book,1,law,true);
    check(port.cost==0&&port.revenue==0,"idle trade site retained yesterday's paid ledger");
}

static void check_investment_respects_statutory_payroll(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    const auto inspect=[&](ag::Q minimum,bool may_invest){
        const auto& d=world.engine().base().core();const auto& c=d.core();
        auto n=economy_of(world);auto people=c.people();
        const auto law=phasegh::domestic_rules(c,n,d.state(),false);
        check(law.minimum_wage==minimum,"investment forecast effective wage law");
        n.days=n.observations=28;n.priority=-1;n.investment={};n.public_work={};
        // Use existing capital, not a newly created investment subsidy.
        check(n.pool>=100000,"investment wage fixture requires available capital");
        n.savings=0;
        for(auto& h:n.history)h={};
        for(auto& r:n.states)for(auto& q:r.market){q={};q.price=10;}
        auto& r=n.states[0];r.survey=100;
        auto& site=r.sites[ag::well];site.wage=26;site.idle_days=site.levels=0;
        r.market[ag::oil].price=10;r.market[ag::tools].price=3;
        for(auto& h:n.history)h.plants[0][ag::well].orders=95;
        const auto staff=ag::jobs_per_level(ag::well);
        const auto projected=ag::returns(r,ag::well,false,law);
        const auto expected=minimum==29?-11:85;
        check(projected==expected&&ag::posted_pay(site,ag::well,false,staff,minimum)==staff*std::max<ag::Q>(26,minimum),
              "factory or resource expected earnings omitted the wage floor");
        // Review and actual investment use identical legal cost assumptions.
        ag::InvestmentReview reasons{};auto copy=n;
        ag::choose(copy,law,people,&reasons);
        ag::choose(n,law,people);
        check((n.investment.site==ag::well)==may_invest&&
              std::string(reasons[0][ag::well])==(may_invest?"expand":"margin"),
              "investment selected a guaranteed legally loss-making facility");
        if(minimum==29){
            // Force the same isolated site to hire, solely to observe the
            // wages it would really have to pay after construction.
            n.observations=0;site.levels=1;
            ag::labor(n,people,0,law);
            const auto hired=n.jobs(people,0,ag::well);
            const auto paid=ag::payroll(r,people,ag::well);
            check(hired==staff&&paid>=staff*minimum&&
                  ag::output_at(ag::well,false,hired)*r.market[ag::oil].price-paid-
                    ag::cost(r,ag::input_orders(ag::well,false,hired))<=projected,
                  "actual recruited payroll contradicted the forecast floor");
        }
    };
    inspect(15,true);
    promulgate_service_law(world,"labor_rights","worker_protections");
    inspect(15,true);
    world.advance_day();
    inspect(29,false);
    promulgate_service_law(world,"labor_rights","no_workers_rights");
    inspect(29,false);
    world.advance_day();
    inspect(15,true);
}

static void check_known_incumbent_method_payroll(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();
    promulgate_service_law(world,"labor_rights","worker_protections");
    world.advance_day();
    const auto& d=world.engine().base().core();const auto& c=d.core();
    auto n=economy_of(world);auto people=c.people();
    auto law=phasegh::domestic_rules(c,n,d.state(),false);law.mechanized=true;
    constexpr int k=1,i=ag::workshop;
    auto& r=n.states[k];auto& site=r.sites[i];
    site.levels=1;site.wage=29;site.efficiency=100;n.days=1;n.observations=0;
    for(auto& q:r.market){q={};q.price=10;}
    r.market[ag::power].sell=1;r.market[ag::power].fill=100;
    r.market[ag::tools].price=11;r.market[ag::steel].price=1;r.market[ag::power].price=27;
    std::array<ag::Q,2> paid{},margin{};
    for(bool advanced:{false,true}){
        auto trial=n;auto roster=people;auto& area=trial.states[k];
        area.sites[i].advanced=advanced;
        ag::labor(trial,roster,k,law);
        ag::Book book;ag::produce(trial,roster,book,k,law);
        const auto& factory=area.sites[i];const auto staff=ag::jobs_per_level(i,advanced);
        check(trial.jobs(roster,k,i)==staff&&book.inputs[i]==ag::input_orders(i,advanced,staff),
              "method payroll fixture did not actually fund its full alternative shift");
        paid[advanced]=factory.cost;
        margin[advanced]=factory.produced*area.market[ag::tools].price-factory.cost-ag::cost(area,book.inputs[i]);
    }
    check(paid[0]==847&&paid[1]==481&&margin[0]==14&&margin[1]==40&&
          !ag::best_method(r,i,law)&&ag::best_method(r,i,law,&people,k),
          "known incumbent wages did not correct the method ranking");
    auto chosen=n;auto hired=people;chosen.days=7;
    const auto before=chosen.money();
    ag::labor(chosen,hired,k,law);
    check(chosen.states[k].sites[i].advanced&&chosen.jobs(hired,k,i)==14&&
          chosen.money()==before&&hired.population()==people.population(),
          "actual weekly method selection ignored projected retained wages");
    // The original three-level factory has mixed known identities and exact total-grade
    // targets. Do not select one arbitrary level or count the same person twice.
    auto mixed=n;auto roster=people;auto& area=mixed.states[k];
    auto& textile=area.sites[ag::textile];textile.levels=3;textile.wage=29;textile.advanced=false;
    ag::labor(mixed,roster,k,law);
    std::set<std::string> cultures;
    for(const auto& p:area.pop)if(p.id&&p.site==ag::textile&&roster.employed(p.id))
        cultures.insert(ag::identity(roster,p.id).culture);
    const auto capacity=3*ag::jobs_per_level(ag::textile,false);
    check(cultures.size()>1&&mixed.jobs(roster,k,ag::textile)==capacity&&
          ag::incumbent_method_payroll(area,k,ag::textile,false,law,roster)==ag::payroll(area,roster,ag::textile),
          "known multi-level mixed payroll did not match the settled roster");
    auto vacant=roster;
    ag::release_workers(area,vacant,ag::textile,vacant.population());
    for(bool method:{false,true}){
        const auto posts=3*ag::jobs_per_level(ag::textile,method);
        check(ag::incumbent_method_payroll(area,k,ag::textile,method,law,vacant)==
              ag::posted_pay(textile,ag::textile,method,posts,law.minimum_wage),
              "vacant factory posts guessed a worker's identity");
    }
}

static void check_public_procurement_financial_shortfall(){
    namespace ag=vic25::aggregate;
    for(ag::Q opening:{512,632,752}){
        society_test::Fixture f;auto& n=f.n;auto& people=f.b;
        n.priority=-1;n.liquidity=n.foreign=0;
        auto& office=n.states[0].sites[ag::office];office.levels=1;office.owner=ag::state;
        n.firms[ag::state].active=true;
        const auto id=f.seed(0,ag::office,16,false);
        f.seed(1,ag::dependents,4,false);
        for(auto& p:n.states[0].pop)if(p.id==id)p.pay=32;
        people.hire(id,16,"VALLEY:office",ag::occupation(ag::office,0),960,{});
        const auto before=n.money()+opening;
        // Fully paid staff but zero, half or fully funded materials. In
        // all three cases no stock is offered; only funding should count.
        auto preview=n;auto roster=people;auto cash=opening;ag::Book book;
        ag::services(preview,roster,book,0,f.law,cash);
        const auto requested=ag::cost(preview.states[0],book.civil_requested);
        const auto reserved=ag::cost(preview.states[0],book.civil);
        const auto expected=752-opening;
        check(book.staff==16&&preview.flow.civil==512&&requested==240&&
              reserved==opening-512&&preview.flow.unfunded==expected,
              "financial procurement gap was absent or double counted");
        ag::day(n,people,f.law,opening);
        const auto treasury=opening+n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        check(n.jobs(people,0,ag::office)==16&&n.flow.civil==512&&!n.flow.procurement&&
              !n.flow.raised&&!n.defaulted&&n.flow.expenses()==512&&n.flow.unfunded==expected&&
              treasury==opening-512&&n.money()+treasury==before,
              "actual procurement funding report changed cash, wages or stock-shortfall semantics");
    }
}

static void check_civil_procurement_borrowing_forecast(){
    namespace ag=vic25::aggregate;
    for(bool war:{false,true})for(bool all_services:{false,true})
    for(ag::Q tool_price:{20,40})for(ag::Q liquid:{0,100,10000}){
        society_test::Fixture f;auto& n=f.n;auto& people=f.b;
        n.priority=-1;n.liquidity=liquid;n.foreign=0;f.law.war=war;
        auto& r=n.states[0];r.market[ag::tools].price=tool_price;
        n.firms[ag::state].active=true;
        for(int site=ag::office;site<=(all_services?ag::barracks:ag::office);++site){
            r.sites[site].levels=1;r.sites[site].owner=ag::state;
            f.seed(0,site,ag::jobs_per_level(site),false);
        }
        f.seed(1,ag::dependents,4,false);
        ag::labor(n,people,0,f.law);
        ag::Q salary=0;
        for(int site=ag::office;site<=ag::barracks;++site)
            salary+=ag::payroll(r,people,site);
        check(n.jobs(people,0,ag::office)==16&&
              n.jobs(people,0,ag::school)==(all_services?10:0)&&
              n.jobs(people,0,ag::hospital)==(all_services?10:0)&&
              n.jobs(people,0,ag::barracks)==(all_services?10:0),
              "procurement forecast fixture must staff every intended cohort");
        const ag::Q wood=all_services?28:8;
        const ag::Q military=all_services?(war?5:2):0;
        const ag::Q tools=(all_services?18:8)+military;
        const ag::Q demand=wood*10+tools*tool_price+military*25+
            (all_services?15*15+20*15:0);
        auto preview=n;auto roster=people;auto cash=salary+demand;ag::Book book;
        ag::services(preview,roster,book,0,f.law,cash);
        check(ag::cost(preview.states[0],book.civil_requested)==demand&&
              ag::cost(preview.states[0],book.civil)==demand&&!cash,
              "whole public service basket and actual hire forecast differ");
        const auto before=n.money()+salary;
        ag::day(n,people,f.law,salary);
        const auto treasury=salary+n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        check(n.flow.raised==std::min(liquid,demand)&&
              n.flow.civil+n.flow.army==salary&&!n.flow.procurement&&
              !n.defaulted&&treasury==n.flow.raised&&n.money()+treasury==before,
              "actual daily borrowing ignored public material cost or exceeded liquid credit");
    }
}

static void check_public_construction_borrowing_share(){
    namespace ag=vic25::aggregate;
    for(bool mixed:{false,true}) for(ag::Q share:{25,50,75}) for(ag::Q liquid:{0,100,10000}){
        society_test::Fixture f;auto& n=f.n;auto& b=f.b;auto& r=n.states[0];
        n.liquidity=liquid;n.foreign=0;n.priority=ag::railway;n.location=0;
        n.firms[ag::state].active=true;n.firms[ag::industrial].active=true;
        if(mixed){n.investment={1,ag::mill,ag::industrial,0};n.pool=10000;}
        f.law.private_share=share;
        r.sites[ag::construction].levels=1;r.sites[ag::construction].owner=ag::industrial;
        f.seed(0,ag::construction,32,false);f.seed(1,ag::dependents,4,false);
        const auto before=n.money();
        const ag::Q public_budget=32*44*(mixed?100-share:100)/100;
        const ag::Q private_budget=mixed?32*44*share/100:0;
        const auto borrowed=std::min(liquid,public_budget);
        ag::day(n,b,f.law,0);
        const auto cash=n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        const auto workers=(borrowed+private_budget)/44;
        const auto used=workers*30;
        const auto private_paid=borrowed+private_budget?used*private_budget/(borrowed+private_budget):0;
        check(n.flow.raised==borrowed&&n.jobs(b,0,ag::construction)==workers&&
              n.private_paid==private_paid&&n.flow.construction_paid==used-private_paid&&
              !n.capacity&&!n.defaulted&&cash==borrowed-n.flow.construction_paid&&
              n.money()+cash==before,
              "public construction forecast used absent private queue or exceeded available credit");
    }
}

static void check_aggregate_statutory_birth_multipliers(){
    namespace ag=vic25::aggregate;
    struct Choice {const char* name;ag::Q modifier;bool pending;};
    for(const auto& choice:std::array<Choice,7>{{
        {"",0,false},{"no_womens_rights",50'000,false},{"women_own_property",0,false},
        {"women_in_the_fields",-100'000,false},{"women_in_the_workplace",-50'000,false},
        {"womens_suffrage",-50'000,false},{"no_womens_rights",0,true}}}){
        ag::Opening opening;
        // Women in the fields and interventionism are mutually exclusive.
        // Use the compatible starting laws rather than bypassing P2.
        if(std::string_view(choice.name)=="women_in_the_fields"){
            opening.economic_system="traditionalism";opening.taxation="land_based_taxation";
        }
        auto world=ag::start(opening);
        while(world.date().day<daily::days_in_month(world.date().year,world.date().month)-1)
            world.advance_day();
        if(*choice.name){
            const auto today=world.day_index();
            phasegh::World::Plan plan;
            plan[9].push_back([today,choice](phasegh::Stage& stage){
                auto& c=stage.phase_c();
                phasec::P2Bill bill;
                bill.id="birth-law-test";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+(choice.pending?2:1);
                bill.proposed_base={"birth-law-statute","A","rights_of_women","national",
                                    choice.name,"valley:charter"};
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            world.advance_day(plan);
            check(!world.engine().base().core().core().p2_selected_law("A","rights_of_women"),
                  "rights law became effective on promulgation day");
        } else world.advance_day();
        const auto& before=world.engine().base().core().core();
        const auto births=before.national_economy()->births;
        const auto money=before.cash("A")+before.cash("SECTOR");
        ag::Q expected_births=0,expected_credit=0;
        phasegh::World::Plan plan;
        plan[10].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();const auto& n=*c.national_economy();
            const auto law=c.p2_selected_law("A","rights_of_women");
            check(choice.pending||!*choice.name?!law:law==std::string(choice.name),
                  "birth fixture has wrong active legal scope");
            for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id){
                const auto count=c.people().slice(p.id).count;
                const auto rate=ag::policy::births(p.standard)*(1'000'000+choice.modifier)/1'000'000;
                const auto accumulated=p.birth_credit+count*rate;
                expected_births+=accumulated/1'000'000;
                expected_credit+=accumulated%1'000'000;
            }
        });
        world.advance_day(plan);
        const auto& after=world.engine().base().core().core();
        const auto& n=*after.national_economy();
        ag::Q actual_credit=0;
        for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id)actual_credit+=p.birth_credit;
        check(n.births-births==expected_births&&actual_credit==expected_credit&&
              after.people().population()==n.population_at_start+n.births-n.deaths&&
              after.cash("A")+after.cash("SECTOR")==money,
              "active statutory birth law lost whole births, fractional credits or cash");
    }
}

static void check_aggregate_child_labor_mortality(){
    namespace ag=vic25::aggregate;
    struct Choice {const char* name;ag::Q manual;ag::Q machinist;bool pending;};
    for(const auto& choice:std::array<Choice,5>{{
        {"",0,0,false},{"child_labor_allowed",50'000,50'000,false},
        {"restricted_child_labor",20'000,0,false},
        {"compulsory_primary_school",0,0,false},{"child_labor_allowed",0,0,true}}}){
        auto world=ag::start();
        while(world.date().day<daily::days_in_month(world.date().year,world.date().month)-1)
            world.advance_day();
        if(*choice.name){
            const auto today=world.day_index();
            phasegh::World::Plan plan;
            plan[9].push_back([today,choice](phasegh::Stage& stage){
                auto& c=stage.phase_c();phasec::P2Bill bill;
                bill.id="child-mortality-test";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+(choice.pending?2:1);
                bill.proposed_base={"child-mortality-statute","A","childrens_rights","national",
                                    choice.name,"valley:charter"};
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            world.advance_day(plan);
            check(!world.engine().base().core().core().p2_selected_law("A","childrens_rights"),
                  "child labor law applied on promulgation day");
        } else world.advance_day();
        const auto& before=world.engine().base().core().core();
        const auto deaths=before.national_economy()->deaths;
        const auto money=before.cash("A")+before.cash("SECTOR");
        ag::Q expected_deaths=0,expected_credit=0;
        phasegh::World::Plan plan;
        plan[10].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();const auto& n=*c.national_economy();
            const auto law=c.p2_selected_law("A","childrens_rights");
            check(choice.pending||!*choice.name?!law:law==std::string(choice.name),
                  "child mortality fixture has wrong legal scope");
            const auto rules=phasegh::domestic_rules(c,n,stage.phase_d().state(),true);
            const auto expected=[&](const std::string& profession){
                if(profession=="machinist")return choice.machinist;
                if(profession=="laborer"||profession=="farmer"||profession=="peasant")return choice.manual;
                return ag::Q{0};
            };
            std::map<std::string,ag::Q> seen;
            for(int k=0;k<2;++k){
                const auto health=c.regional_effect_ppm("A",phasec::P1InstitutionKind::healthcare,
                    "state_mortality_mult",ag::regions[k]);
                for(const auto& p:n.states[k].pop)if(p.id){
                    const auto count=c.people().slice(p.id).count;
                    const auto& profession=c.people().economic(c.people().slice(p.id).key.economic).profession;
                    const auto modifier=expected(profession);
                    seen[profession]+=count;
                    const auto it=rules.child_labor_mortality_ppm.find(profession);
                    check((it==rules.child_labor_mortality_ppm.end()?0:it->second)==modifier,
                          "wrong canonical child labor occupation mortality");
                    const auto accumulated=p.death_credit+count*ag::policy::mortality(p.standard)*
                        std::max<ag::Q>(0,1'000'000+health+modifier)/1'000'000;
                    expected_deaths+=accumulated/1'000'000;
                    expected_credit+=accumulated%1'000'000;
                }
            }
            for(const auto* profession:{"laborer","machinist","farmer","peasant","dependent","bureaucrat"})
                check(seen[profession]>0,"missing actual covered or control occupational cohort");
        });
        world.advance_day(plan);
        const auto& after=world.engine().base().core().core();
        const auto& n=*after.national_economy();
        ag::Q actual_credit=0;
        for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id)actual_credit+=p.death_credit;
        check(n.deaths-deaths==expected_deaths&&actual_credit==expected_credit&&
              after.people().population()==n.population_at_start+n.births-n.deaths&&
              after.cash("A")+after.cash("SECTOR")==money,
              "occupation mortality changed healthcare, fractional carry, population or money");
    }
}

static void check_aggregate_flat_national_mortality(){
    namespace ag=vic25::aggregate;
    auto base=ag::start();
    // The initial public schools law conflicts with state religion.
    // Enact compatible religious schools normally, then the parent law.
    promulgate_service_law(base,"education_system","religious_schools");
    base.advance_day();
    promulgate_service_law(base,"church_and_state","state_religion");
    while(base.date().day<daily::days_in_month(base.date().year,base.date().month)-1)
        base.advance_day();
    for(int mode:{0,1,2,3}){
        auto world=base;
        const auto& parent=world.engine().base().core().core();
        check(parent.p2_selected_law("A","church_and_state")=="state_religion",
              "flat mortality fixture lacks compatible active national parent");
        if(mode){
            const auto today=world.day_index();
            phasegh::World::Plan plan;
            plan[9].push_back([today,mode](phasegh::Stage& stage){
                auto& c=stage.phase_c();phasec::P2Bill bill;
                bill.id="blasphemy-mortality-test";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+(mode==2?2:1);
                bill.action=phasec::P2BillAction::attach_amendment;
                bill.proposed_amendment={"amendment_draconian_blasphemy_laws",
                    "service-statute:state_religion","valley:charter","",
                    {{"civil-law","A",phasec::P2ClauseKind::political_association_allowed,1}}};
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
                if(mode==3){
                    phasec::P2Bill labor;
                    labor.id="combined-child-mortality";labor.country="A";labor.proposer="HEAD";
                    labor.legal_basis="valley:charter";labor.effective_day=today+1;
                    labor.proposed_base={"combined-child-statute","A","childrens_rights","national",
                                         "child_labor_allowed","valley:charter"};
                    c.p2_submit_bill(labor,today);c.p2_approve_bill(labor.id,{});
                    c.p2_promulgate_bill(labor.id,"HEAD",today);
                }
            });
            world.advance_day(plan);
            check(!world.engine().base().core().core().p2_amendment_active("amendment_draconian_blasphemy_laws"),
                  "national mortality amendment applied before effective date");
        }else world.advance_day();
        const auto& before=world.engine().base().core().core();
        const auto deaths=before.national_economy()->deaths;
        const auto money=before.cash("A")+before.cash("SECTOR");
        ag::Q expected_deaths=0,expected_credit=0;
        phasegh::World::Plan plan;
        plan[10].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();const auto& n=*c.national_economy();
            const ag::Q modifier=mode==1||mode==3?20'000:0;
            check(c.p2_amendment_active("amendment_draconian_blasphemy_laws")==(mode==1||mode==3)&&
                  c.p2_flat_national_mortality_ppm("A")==modifier,
                  "flat mortality amendment missed effective date/compatible parent");
            const auto rules=phasegh::domestic_rules(c,n,stage.phase_d().state(),true);
            check(rules.flat_national_mortality_ppm==modifier,
                  "aggregate demographic rules omitted active national mortality");
            for(int k=0;k<2;++k){
                const auto health=c.regional_effect_ppm("A",phasec::P1InstitutionKind::healthcare,
                    "state_mortality_mult",ag::regions[k]);
                for(const auto& p:n.states[k].pop)if(p.id){
                    const auto count=c.people().slice(p.id).count;
                    const auto& profession=c.people().economic(c.people().slice(p.id).key.economic).profession;
                    const ag::Q occupation=mode==3&&(profession=="laborer"||profession=="machinist"||
                        profession=="farmer"||profession=="peasant")?50'000:0;
                    if(mode==3)check(c.p2_selected_law("A","childrens_rights")=="child_labor_allowed",
                                    "combined mortality fixture lacks active occupational law");
                    const auto accumulated=p.death_credit+count*ag::policy::mortality(p.standard)*
                        std::max<ag::Q>(0,1'000'000+health+modifier+occupation)/1'000'000;
                    expected_deaths+=accumulated/1'000'000;
                    expected_credit+=accumulated%1'000'000;
                }
            }
        });
        world.advance_day(plan);
        const auto& after=world.engine().base().core().core();
        const auto& n=*after.national_economy();
        ag::Q actual_credit=0;
        for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id)actual_credit+=p.death_credit;
        check(n.deaths-deaths==expected_deaths&&actual_credit==expected_credit&&
              after.people().population()==n.population_at_start+n.births-n.deaths&&
              after.cash("A")+after.cash("SECTOR")==money,
              "flat national mortality altered healthcare, fractional credits, population or cash");
    }
}

static void check_nonfactory_powered_method_requires_supply(){
    namespace ag=vic25::aggregate;
    // All seven nonfactory production methods also order electricity.
    // A region with no prior electricity orders reports fill100, which
    // must not be mistaken for a functioning generating market.
    for(int site=ag::farm;site<=ag::fishery;++site)
    for(const auto& scenario:std::array<std::array<ag::Q,3>,4>{{
            {0,100,1},{185,60,1},{185,61,1},{185,100,0}}}){
        const auto [power_supply,power_fill,research]=scenario;
        society_test::Fixture f;auto& n=f.n;auto& b=f.b;auto& r=n.states[0];
        n.priority=-1;f.law.mechanized=research;
        r.arable=site<=ag::plantation?1:0;
        r.timber=r.iron=r.petroleum=r.fishing=1;r.survey=100;
        auto& building=r.sites[site];
        building.levels=1;building.owner=ag::default_owners[site];
        auto& owner=n.firms[building.owner];owner.active=true;owner.cash=20'000;
        const auto product=ag::recipes[site].product;
        r.market[product].price=ag::base[product]*175/100;
        r.market[ag::power].price=1;
        r.market[ag::power].sell=power_supply;r.market[ag::power].fill=power_fill;
        f.seed(0,site,32,false);
        if(power_supply){
            auto& generator=r.sites[ag::generator];generator.levels=1;generator.owner=ag::utility;
            n.firms[ag::utility].active=true;n.firms[ag::utility].cash=20'000;
            f.seed(0,ag::generator,32,false);
        }
        f.seed(1,ag::dependents,4,false);
        // Prices deliberately make the advanced recipe preferable, so
        // failure to switch can only arise from the existing prerequisite.
        check(ag::returns(r,site,true,f.law)>ag::returns(r,site,false,f.law),
              "nonfactory power fixture does not prefer advanced output");
        const bool advanced=power_supply>0&&power_fill>60&&research;
        auto preview=n;auto roster=b;ag::Book book;
        ag::labor(preview,roster,0,f.law);
        ag::produce(preview,roster,book,0,f.law);
        check(preview.states[0].sites[site].advanced==advanced&&
              book.inputs[site][ag::power]==(advanced?24:0),
              "nonfactory powered process ignored actual local electricity supply or research");
        const auto before=n.money();
        ag::day(n,b,f.law,0);
        const auto cash=n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        check(building.advanced==advanced&&n.jobs(b,0,site)==32&&
              building.produced==ag::output_at(site,advanced,32)&&
              r.market[ag::power].sell==power_supply&&n.money()+cash==before,
              "actual daily nonfactory method lost staffing, output, local power or cash");
        if(advanced)check(r.market[ag::power].taken>=24,"supplied advanced shift could not obtain electricity");
    }
}

static void check_aggregate_extraction_yield_law(){
    namespace ag=vic25::aggregate;
    auto world=ag::start();world.advance_day();
    const auto& opening=world.engine().base().core().core();
    const auto money=opening.cash("A")+opening.cash("SECTOR");
    std::array<ag::Q,5> neutral_inputs{};
    std::array<ag::Q,5> neutral_wages{};
    const std::array<int,5> sites{ag::mine,ag::well,ag::logging,ag::fishery,ag::workshop};
    const auto verify=[&](ag::Q modifier,const std::array<ag::Q,2>& efficiency,bool fixture){
        const auto& d=world.engine().base().core();
        const auto& c=d.core();const auto& n=*c.national_economy();
        const auto rules=phasegh::domestic_rules(c,n,d.state(),false);
        check(rules.agricultural_yield_ppm[ag::mine]==modifier&&
              rules.agricultural_yield_ppm[ag::well]==modifier&&
              !rules.agricultural_yield_ppm[ag::logging]&&!rules.agricultural_yield_ppm[ag::fishery]&&
              !rules.agricultural_yield_ppm[ag::workshop]&&
              rules.agricultural_yield_ppm[ag::farm]==modifier&&
              rules.agricultural_yield_ppm[ag::plantation]==modifier&&!rules.agricultural_yield_ppm[ag::ranch],
              "extraction law failed exact mining group or duplicated agriculture");
        ag::Q miners=0;
        for(int k=0;k<2;++k){
            const auto& mine=n.states[k].sites[ag::mine];
            const auto jobs=n.jobs(c.people(),k,ag::mine);miners+=jobs;
            check(mine.produced==ag::pct(ag::output_at(ag::mine,mine.advanced,jobs,modifier),efficiency[k]),
                  "actual enacted mining output missed canonical extraction yield");
        }
        check(miners&&c.cash("A")+c.cash("SECTOR")==money,"actual mine fixture lost workers or cash");
        if(!fixture)return;
        // Exercise oil and ore together in one actual aggregate paid
        // market with tool supply and unchanged logging/fishing controls.
        // Use rules produced by the legally enacted national bridge.
        society_test::Fixture f;auto& local=f.n;auto& b=f.b;auto& r=local.states[0];
        f.law=rules;f.law.anchors.clear();
        local.priority=-1;r.iron=r.petroleum=r.timber=r.fishing=1;r.survey=100;
        for(const auto site:sites){
            r.sites[site].levels=1;r.sites[site].owner=ag::default_owners[site];
            auto& owner=local.firms[r.sites[site].owner];owner.active=true;owner.cash=50'000;
            f.seed(0,site,ag::jobs_per_level(site),false);
        }
        f.seed(1,ag::dependents,4,false);
        const auto before=local.money();
        ag::day(local,b,f.law,0);
        const auto treasury=local.flow.receipts()-local.flow.expenses()+local.flow.raised-local.flow.redeemed;
        for(std::size_t j=0;j<sites.size();++j){
            const auto site=sites[j];const auto& s=r.sites[site];
            const auto crew=local.jobs(b,0,site);const auto wage=ag::payroll(r,b,site);
            const auto inputs=s.cost-wage;
            const auto yield=site==ag::mine||site==ag::well?modifier:0;
            check(crew==ag::jobs_per_level(site)&&s.produced==ag::output_at(site,false,crew,yield),
                  "paid oil, iron or non-extraction output changed the wrong group");
            if(!modifier){neutral_inputs[j]=inputs;neutral_wages[j]=wage;}
            else check(inputs==neutral_inputs[j]&&wage==neutral_wages[j],
                       "extraction law changed actual paid materials or payroll");
        }
        check(neutral_inputs[0]==140&&neutral_inputs[1]==220&&local.money()+treasury==before,
              "oil/ore fixture lost actual input settlement or cash");
    };
    const auto prior=[&](){
        return std::array<ag::Q,2>{economy_of(world).states[0].sites[ag::mine].efficiency,
                                   economy_of(world).states[1].sites[ag::mine].efficiency};
    };
    auto efficiency=prior();promulgate_service_law(world,"economic_system","extraction_economy");
    verify(0,efficiency,true);
    efficiency=prior();world.advance_day();verify(100'000,efficiency,true);
    efficiency=prior();promulgate_service_law(world,"economic_system","interventionism");
    verify(100'000,efficiency,false);
    efficiency=prior();world.advance_day();verify(0,efficiency,false);
}

static void check_colonial_subsistence_scope(){
    namespace ag=vic25::aggregate;
    auto seed=ag::start();
    auto engine=seed.engine();
    auto& d=engine.seed_geography().seed_core();
    auto& setup=d.seed_core();
    setup.p2_seed_base({"colonial:opening","A","colonization","national",
        "law_no_colonial_affairs","valley:charter"});
    d.seed_technology({"colonization",{},false});
    d.seed_knowledge("A","colonization",phased::KnowledgeLevel::usable);
    setup.p1_set_incorporation(ag::regions[0],false);
    // Do not turn the aggregate's own regions into foreign-owned sites.
    // Explicitly verified other sovereign territory is the negative scope control.
    setup.seed_region("foreign-colonial-control","B");
    setup.p1_set_incorporation("foreign-colonial-control",false);
    auto world=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    const auto initial=world.engine().base().core().core().cash("A")+
                       world.engine().base().core().core().cash("SECTOR");
    const auto verify=[&](bool active){
        const auto& c=world.engine().base().core().core();
        const auto& n=*c.national_economy();
        check((c.p2_selected_law("A","colonization")=="colonial_exploitation")==active,
              "unexpected effective colonial law");
        check(phasegh::colonial_subsistence_output_ppm(c,"foreign-colonial-control")==0&&
              phasegh::colonial_subsistence_output_ppm(c,"unknown-colonial-control")==0,
              "colonial output restriction leaked outside owned unincorporated territory");
        for(int k=0;k<2;++k){
            const auto jobs=n.jobs(c.people(),k,ag::subsistence);
            const auto expected=jobs*2*(active&&!k?90:100)/100;
            const auto& r=n.states[k];
            check(jobs>0&&r.sites[ag::subsistence].produced==expected&&
                  phasegh::colonial_subsistence_output_ppm(c,ag::regions[k])==(active&&!k?-100000:0),
                  "actual subsistence output ignored scoped effective colonial law");
            check(r.sites[ag::subsistence].revenue>=0&&
                  r.market[ag::grain].sell>=expected,
                  "subsistence output was not offered to actual local market");
        }
        check(c.cash("A")+c.cash("SECTOR")==initial&&c.cash("SECTOR")==n.money(),
              "colonial subsistence output created cash");
    };
    world.advance_day();verify(false);
    promulgate_service_law(world,"colonization","colonial_exploitation");verify(false);
    world.advance_day();verify(true);
    promulgate_service_law(world,"colonization","no_colonial_affairs");verify(true);
    world.advance_day();verify(false);
}
static void check_aggregate_regional_institution_scope(){
    namespace ag=vic25::aggregate;
    using K=phasec::P1InstitutionKind;
    auto restored=ag::start();
    const auto start_money=restored.engine().base().core().core().cash("A")+
        restored.engine().base().core().core().cash("SECTOR");
    restored.advance_day();
    for(bool incorporated:{false,true}){
        auto control=restored;
        control.advance_day();
        phasegh::World::Plan change;
        change[9].push_back([incorporated](phasegh::Stage& s){
            for(auto region:ag::regions)s.phase_c().p1_set_incorporation(region,incorporated);
        });
        restored.advance_day(change);
        const auto& c=restored.engine().base().core().core();
        const auto& n=*c.national_economy();
        const auto& comparison=economy_of(control);
        for(int k=0;k<2;++k){
            const auto& r=n.states[k];
            check(r.education==comparison.states[k].education&&
                  r.health==comparison.states[k].health,
                  "institution incorporation changed physical paid operation");
            const auto ed=c.regional_effect_ppm("A",K::education,
                "state_education_access_add",ag::regions[k]);
            const auto health=c.regional_effect_ppm("A",K::healthcare,
                "state_mortality_mult",ag::regions[k]);
            check((incorporated&&r.education?ed>0:ed==0)&&
                  (incorporated&&r.health?health<0:health==0),
                  "institution scope did not follow actual incorporation/restoration");
        }
        check(n.flow.civil==comparison.flow.civil&&n.flow.procurement==comparison.flow.procurement&&
              n.flow.expenses()==comparison.flow.expenses()&&
              c.cash("A")+c.cash("SECTOR")==start_money,
              "regional institution scope changed same-day costs or cash");
    }

    auto base=ag::start();
    promulgate_service_law(base,"education_system","religious_schools");
    base.advance_day();
    promulgate_service_law(base,"church_and_state","state_religion");
    while(base.date().day<daily::days_in_month(base.date().year,base.date().month)-1)
        base.advance_day();
    int education_merges=0,stable_dependents=0;
    for(int mode:{0,1,2}){
        auto waiting=base;
        if(mode){
            const auto today=waiting.day_index();
            phasegh::World::Plan request;
            request[9].push_back([today,mode](phasegh::Stage& s){
                auto& c=s.phase_c();phasec::P2Bill bill;
                bill.id="regional-institution-flat-mortality";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.action=phasec::P2BillAction::attach_amendment;
                bill.effective_day=today+(mode==2?2:1);
                bill.proposed_amendment={"amendment_draconian_blasphemy_laws",
                    "service-statute:state_religion","valley:charter","",
                    {{"civil-law","A",phasec::P2ClauseKind::political_association_allowed,1}}};
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            waiting.advance_day(request);
        }else waiting.advance_day();
        for(int mask:{0,1,2,3}){
            auto world=waiting;
            const auto& before=world.engine().base().core().core();
            const auto deaths=before.national_economy()->deaths;
            const auto money=before.cash("A")+before.cash("SECTOR");
            ag::Q expected_deaths=0,expected_death_credit=0;
            struct Progress {ag::Q count{},credit{};bool dependent{};};
            std::map<phaseb::Id,Progress> education;
            std::set<phaseb::Id> untouched;
            std::size_t event_start=0;
            ag::Q civil=0,procurement=0;
            std::array<ag::Q,2> school_slots{},hospital_slots{};
            phasegh::World::Plan month;
            month[9].push_back([mask](phasegh::Stage& s){
                for(int k=0;k<2;++k)
                    s.phase_c().p1_set_incorporation(ag::regions[k],(mask&(1<<k))!=0);
            });
            month[10].push_back([&](phasegh::Stage& s){
                const auto& c=s.phase_c();const auto& n=*c.national_economy();
                const auto rules=phasegh::domestic_rules(c,n,s.phase_d().state(),true);
                const ag::Q flat=mode==1?20000:0;
                check(c.p2_flat_national_mortality_ppm("A")==flat&&
                      rules.flat_national_mortality_ppm==flat,
                      "regional institutional scope suppressed effective flat national mortality");
                civil=n.flow.civil;procurement=n.flow.procurement;
                event_start=c.people().events().size();
                for(int k=0;k<2;++k){
                    const auto& r=n.states[k];
                    const bool incorporated=(mask&(1<<k))!=0;
                    school_slots[k]=r.education;hospital_slots[k]=r.health;
                    check(r.education>0&&(k==0||r.health>0),
                          "regional law test lacks physically operated school/clinic");
                    check((incorporated?rules.education[k]>0:rules.education[k]==0)&&
                          (incorporated&&r.health?rules.health[k]<0:rules.health[k]==0),
                          "institutional legal scope leaked to unincorporated region");
                    for(const auto& p:r.pop)if(p.id){
                        const auto count=c.people().slice(p.id).count;
                        const auto mortality=p.death_credit+count*ag::policy::mortality(p.standard)*
                            std::max<ag::Q>(0,1'000'000+rules.health[k]+flat)/1'000'000;
                        const auto lost=mortality/1'000'000;
                        expected_deaths+=lost;expected_death_credit+=mortality%1'000'000;
                        auto credit=p.education_credit;
                        if(p.site==ag::dependents&&r.education)credit+=std::max<ag::Q>(0,rules.education[k]);
                        education.emplace(p.id,Progress{count,credit%1'000'000,p.site==ag::dependents});
                        untouched.insert(p.id);
                    }
                }
            });
            world.advance_day(month);
            const auto& c=world.engine().base().core().core();const auto& n=*c.national_economy();
            // Education progress is per cohort, not a population or cash
            // quantity. Reconstruct weighted progress using actual Phase B
            // transfers; no summing of unlike cohort progress values.
            const auto& events=c.people().events();
            check(events.size()>=event_start,"missing actual POP events");
            for(std::size_t ei=event_start;ei<events.size();++ei){
                const auto& e=events[ei];
                if(e.kind==phaseb::EventKind::birth){
                    education[e.to].count+=e.count;education[e.to].dependent=true;
                    untouched.erase(e.to);
                }else if(e.kind==phaseb::EventKind::death){
                    auto& src=education.at(e.from);src.count-=e.count;
                    if(!src.count)education.erase(e.from);
                    untouched.erase(e.from);
                }else if((e.kind==phaseb::EventKind::migration||e.kind==phaseb::EventKind::occupation)&&
                         e.from&&e.to&&e.from!=e.to){
                    auto& src=education.at(e.from);
                    auto& dst=education[e.to];
                    check(src.count>=e.count,"unexpected actual cohort movement count");
                    const auto total=dst.count+e.count;
                    if(dst.count&&src.credit!=dst.credit)++education_merges;
                    dst.credit=(dst.count*dst.credit+e.count*src.credit+total/2)/total;
                    dst.count=total;src.count-=e.count;
                    if(!src.count)education.erase(e.from);
                    untouched.erase(e.from);untouched.erase(e.to);
                }
            }
            ag::Q actual_death_credit=0;
            for(int k=0;k<2;++k){
                check(n.states[k].education==school_slots[k]&&n.states[k].health==hospital_slots[k],
                      "monthly regional legal effect modified physical capacity");
                for(const auto& p:n.states[k].pop)if(p.id){
                    actual_death_credit+=p.death_credit;
                    const auto expected=education.at(p.id);
                    check(expected.count==c.people().slice(p.id).count&&
                          expected.credit==p.education_credit,
                          "actual regional education progress/weighted merge mismatch");
                    if(untouched.contains(p.id)&&expected.dependent)++stable_dependents;
                    education.erase(p.id);
                }
            }
            check(n.deaths-deaths==expected_deaths&&actual_death_credit==expected_death_credit&&
                  education.empty()&&
                  n.flow.civil==civil&&n.flow.procurement==procurement&&
                  c.people().population()==n.population_at_start+n.births-n.deaths&&
                  c.cash("A")+c.cash("SECTOR")==money,
                  "regional institution scope changed credits, cost, population or cash");
        }
    }
    check(education_merges>0&&stable_dependents>0,
          "regional education fixture lacked weighted merge and untouched dependent");
}

static void check_partner_isolationism_upkeep_parity(){
    namespace ag=vic25::aggregate;
    for(bool disconnected:{false,true}){
        ag::Opening opening;opening.diplomatic_counterpart=true;opening.disconnected=disconnected;
        auto base=ag::start(opening);
        for(int d=0;d<5;++d)base.advance_day();
        const auto sum_cash=[](const daily::World& w){
            const auto& c=w.engine().base().core().core();
            return c.cash("A")+c.cash("SECTOR")+c.cash("B");
        };
        const auto total=sum_cash(base);
        struct Actual {ag::Basket orders{};ag::Q procurement{},inland{};};
        std::array<Actual,2> results{};
        for(int side=0;side<2;++side){
            auto w=base;const std::string country=side?"B":"A";
            const auto enact=[&](const std::string& policy){
                const auto today=w.day_index();phasegh::World::Plan p;
                p[9].push_back([today,side,country,policy](phasegh::Stage& stage){
                    auto& c=stage.phase_c();phasec::P2Bill bill;
                    bill.id="upkeep-"+country+policy;bill.country=country;
                    bill.proposer=side?"PM_B":"HEAD";
                    bill.legal_basis=side?"foreign:charter":"valley:charter";
                    bill.effective_day=today+1;
                    bill.proposed_base={"upkeep-statute-"+country+policy,country,"trade_policy","national",
                                        policy,bill.legal_basis};
                    c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                    c.p2_promulgate_bill(bill.id,side?"HEAD_B":"HEAD",today);
                });
                w.advance_day(p);
            };
            enact("isolationism");
            const auto& prev=economy_of(w);
            check(prev.sea.used>0,"upkeep isolation fixture missing prior paid sea traffic");
            // Identical actual last traffic with ample unborrowed cash;
            // isolate the upkeep order itself before actual next-day settlement.
            const auto orders=[&](int mode){
                auto n=prev;n.flow={};ag::Rules law;
                if(mode==1)law.closed=true;
                if(mode==2)law.partner_trade_closed=true;
                if(mode==3)n.sea.cut=true;
                if(mode==4)law.blockade=true;
                std::array<ag::Book,2> books{};ag::Q cash=1'000'000;
                ag::upkeep(n,books,cash,law);
                ag::Q cost=0;
                for(int k=0;k<2;++k)cost+=ag::cost(n.states[k],books[k].upkeep);
                check(cash+cost==1'000'000,"maintenance order over-reserved cash");
                return std::array<ag::Basket,2>{books[0].upkeep,books[1].upkeep};
            };
            const auto open=orders(0),own=orders(1);
            check(own==orders(2)&&own==orders(3)&&own==orders(4)&&
                  open[0]==own[0]&&open[1][ag::wood]>own[1][ag::wood]&&
                  open[1][ag::tools]>own[1][ag::tools],
                  "sea route closure did not preserve domestic maintenance and suppress sea ordering equally");
            w.advance_day();
            const auto& c=w.engine().base().core().core();const auto& n=economy_of(w);
            check(c.p2_selected_law(country,"trade_policy")=="isolationism"&&
                  !n.sea.capacity&&!n.sea.used&&sum_cash(w)==total&&
                  (disconnected?!n.inland.used:n.inland.used>0),
                  "actual isolation upkeep altered domestic route, law timing or cash");
            for(int g=0;g<ag::goods;++g)results[side].orders[g]=n.states[1].market[g].buy;
            results[side].procurement=n.flow.procurement;results[side].inland=n.inland.used;
            enact("protectionism");w.advance_day();
            check(economy_of(w).sea.capacity>0&&economy_of(w).sea.used>0&&sum_cash(w)==total,
                  "route reopening failed after legal closure");
        }
        check(results[0].orders==results[1].orders&&
              results[0].procurement==results[1].procurement&&results[0].inland==results[1].inland,
              "actual partner isolation procurement or orders differed from own isolation");
    }
}

static void check_aggregate_production_research_evidence(){
    namespace ag=vic25::aggregate;
    auto base=ag::start();
    for(int d=0;d<150;++d){
        const auto& n=economy_of(base);
        if(n.study==3&&n.innovation>=1000&&n.innovation<1200)break;
        base.advance_day();
    }
    check(economy_of(base).study==3&&economy_of(base).innovation>=1000&&
          economy_of(base).innovation<1200,"mechanization fixture missed partially earned innovation");
    for(int mode:{0,1,2}){
        auto world=base;
        const auto& opening=world.engine().base().core().core();
        const auto money=opening.cash("A")+opening.cash("SECTOR");
        if(mode){
            const auto today=world.day_index();
            phasegh::World::Plan plan;
            plan[9].push_back([today,mode](phasegh::Stage& stage){
                auto& c=stage.phase_c();phasec::P2Bill bill;
                bill.id="industry-research-test";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+(mode==1?1:20);
                bill.proposed_base={"industry-research-statute","A","economic_system","national",
                                    "industry_banned","valley:charter"};
                c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            world.advance_day(plan);
            check(world.engine().base().core().core().p2_selected_law("A","economic_system")=="interventionism",
                  "pending industry restriction took effect on promulgation day");
        }else world.advance_day();
        bool completed=false,waited=false,surveyed=false;
        for(int d=0;d<80&&!surveyed;++d){
            ag::Q before_study=-1,before_innovation=-1;bool restricted=false;
            phasegh::World::Plan plan;
            plan[9].push_back([&](phasegh::Stage& stage){
                const auto& c=stage.phase_c();const auto& n=*c.national_economy();
                before_study=n.study;before_innovation=n.innovation;
                restricted=c.p2_selected_law("A","economic_system")=="industry_banned";
            });
            world.advance_day(plan);
            const auto& n=economy_of(world);const auto& c=world.engine().base().core().core();
            check(c.cash("A")+c.cash("SECTOR")==money,
                  "public research changed cash conservation");
            const ag::Q required=before_study==3&&restricted?1867:1400;
            if(n.study>before_study){
                check(n.study==before_study+1&&before_innovation>=required&&
                      before_innovation-n.innovation==required,
                      "public study spent wrong innovation or applied production penalty to another topic");
                if(before_study==3){
                    check(restricted==(mode==1),"wrong effective/pending law at mechanization review");
                    completed=true;
                }
                if(before_study==4)surveyed=true;
            } else {
                check(n.innovation==before_innovation,"unfinished public study lost innovation");
                if(before_study==3&&restricted&&before_innovation>=1400&&before_innovation<1867)
                    waited=true;
            }
        }
        check(completed&&surveyed&&waited==(mode==1),
              "active industry restriction did not delay only the mechanization threshold");
    }
}

static void check_restricted_colonial_outsourcing(){
    namespace ag=vic25::aggregate;
    constexpr auto amendment_id="amendment_restricted_colonial_outsourcing";
    const auto source=ag::Q(std::llround(phasec::p2_catalog_raw_modifier(
        amendment_id,"building_unincorporated_throughput_add")*1'000'000.0));
    const auto* canonical=phasec::p2_catalog_amendment(amendment_id);
    check(source==-50000&&canonical&&canonical->parent=="law_regulatory_bodies"&&
          phasec::p2_catalog_amendment_applies(*canonical,"law_colonial_exploitation")&&
          phasec::p2_catalog_amendment_applies(*canonical,"law_colonial_resettlement")&&
          !phasec::p2_catalog_amendment_applies(*canonical,"law_regulatory_bodies"),
          "canonical outsourcing amendment rate or compatible parent changed");
    const auto sector_rate=[](int site)->ag::Q{
        const char* sector=ag::factory(site)?"manufacturing":
            site==ag::plantation?"plantations":site==ag::logging?"logging":
            site==ag::mine||site==ag::well?"mining":"";
        return !*sector?0:ag::Q(std::llround(phasec::p2_catalog_raw_modifier(
            "law_colonial_exploitation","building_group_bg_"+std::string(sector)+
            "_unincorporated_throughput_add")*1'000'000.0));
    };
    struct Case{const char* name;const char* law;int mode;bool incorporated;};
    for(const auto& x:std::array<Case,6>{{
            {"resettlement-active","colonial_resettlement",1,false},
            {"exploitation-active","colonial_exploitation",1,false},
            {"pending","colonial_resettlement",2,false},
            {"wrong-parent","colonial_resettlement",3,false},
            {"incorporated","colonial_resettlement",1,true},
            {"incompatible-colony","no_colonial_affairs",1,false}}}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& d=engine.seed_geography().seed_core();auto& setup=d.seed_core();
        d.seed_technology({"colonization",{},false});
        d.seed_knowledge("A","colonization",phased::KnowledgeLevel::usable);
        d.seed_technology({"labor_movement",{},false});
        d.seed_knowledge("A","labor_movement",phased::KnowledgeLevel::usable);
        setup.p2_seed_base({"outsourcing:colonization","A","colonization","national",
            "law_"+std::string(x.law),"valley:charter"});
        setup.p2_seed_base({"outsourcing:regulatory","A","labor_rights","national",
            "law_regulatory_bodies","valley:charter"});
        setup.p1_set_incorporation(ag::regions[0],x.incorporated);
        setup.seed_region("outsourcing:foreign","B");
        setup.p1_set_incorporation("outsourcing:foreign",false);
        setup.seed_region("outsourcing:unknown","A");
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        const auto cash=w.engine().base().core().core().cash("A")+
            w.engine().base().core().core().cash("SECTOR");
        w.advance_day();
        const auto today=w.day_index();phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();phasec::P2Bill bill;
            bill.id="outsourcing:"+std::string(x.name);bill.country="A";bill.proposer="HEAD";
            bill.legal_basis="valley:charter";bill.effective_day=today+(x.mode==2?2:1);
            bill.action=phasec::P2BillAction::attach_amendment;
            bill.proposed_amendment={amendment_id,
                x.mode==3?"outsourcing:regulatory":"outsourcing:colonization",
                bill.legal_basis,"",{{"outsourcing:clause","A",
                    phasec::P2ClauseKind::political_association_allowed,1}}};
            c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
            c.p2_promulgate_bill(bill.id,"HEAD",today);
        });
        w.advance_day(plan);
        std::array<std::array<ag::Q,ag::construction>,2> efficiency{};
        for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i)
            efficiency[k][i]=economy_of(w).states[k].sites[i].efficiency;
        w.advance_day();
        const auto& domain=w.engine().base().core();const auto& c=domain.core();
        const auto& n=economy_of(w);
        check(c.p2_selected_law("A","labor_rights")=="regulatory_bodies"&&
              c.p2_selected_law("A","colonization")==x.law&&
              c.p2_amendment_active(amendment_id)==(x.mode!=2),
              "unexpected actual law or amendment state");
        const auto eligible=x.mode==1&&!x.incorporated&&
              std::string_view(x.law)!="no_colonial_affairs";
        const auto expected_rate=[&](int site){
            return (!x.incorporated&&std::string_view(x.law)=="colonial_exploitation"?
                sector_rate(site):0)+(eligible?source:0);
        };
        const auto rules=phasegh::domestic_rules(c,n,domain.state(),false);
        for(int i=0;i<ag::construction;++i){
            const auto expected=expected_rate(i);
            const auto projected=phasegh::colonial_recipe_throughput_ppm(c,ag::regions[0],i);
            check(projected==expected&&rules.colonial_recipe_yield_ppm[0][i]==expected&&
                  !rules.colonial_recipe_yield_ppm[1][i]&&
                  !phasegh::colonial_recipe_throughput_ppm(c,"outsourcing:unknown",i)&&
                  !phasegh::colonial_recipe_throughput_ppm(c,"outsourcing:foreign",i),
                  "outsourcing direct rate not applied to exactly the lawful paid regional recipe");
            const auto& r=n.states[0];const auto& site=r.sites[i];
            const auto crew=n.jobs(c.people(),0,i);
            const auto yielded=ag::output_at(i,site.advanced,crew,expected,expected<0);
            if(crew)check(site.produced==ag::pct(yielded,efficiency[0][i])&&
                          site.cost>=ag::payroll(r,c.people(),i),
                          "actual paid output or payroll omitted outsourcing legal effect");
        }
        check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money(),
              "outsourcing production altered cash conservation");
        // A non-recipe service does not acquire an invented production yield.
        check(!phasegh::colonial_recipe_throughput_ppm(c,ag::regions[0],ag::construction)&&
              !phasegh::colonial_recipe_throughput_ppm(c,ag::regions[0],ag::office),
              "outsourcing leaked beyond implemented paid recipe family");
        // Exact same paid prospective crew and supplies; well included even
        // before discovery in the normal campaign. No raw extraction path.
        if(!eligible)continue;
        const std::array<int,5> sites{ag::farm,ag::logging,ag::mine,ag::well,ag::fishery};
        society_test::Fixture f;auto& local=f.n;auto& people=f.b;
        auto& r=local.states[0];f.law=rules;f.law.anchors.clear();
        local.priority=-1;r.iron=r.petroleum=r.timber=r.fishing=1;r.arable=1;r.survey=100;
        for(auto site:sites){
            r.sites[site].levels=1;r.sites[site].owner=ag::default_owners[site];
            auto& owner=local.firms[r.sites[site].owner];owner.active=true;owner.cash=50'000;
            f.seed(0,site,ag::jobs_per_level(site),false);
        }
        f.seed(1,ag::dependents,4,false);
        auto neutral=local;auto neutral_people=people;auto neutral_law=f.law;
        for(int i=0;i<ag::construction;++i)neutral_law.colonial_recipe_yield_ppm[0][i]-=source;
        // Same pre-day source, check the explicit input reservations and
        // the investment quote's paid-recipe output valuation as well.
        auto quoted=local;auto quoted_people=people;
        auto prior=neutral;auto prior_people=neutral_people;
        ag::Book quoted_book{},prior_book{};
        ag::produce(quoted,quoted_people,quoted_book,0,f.law);
        ag::produce(prior,prior_people,prior_book,0,neutral_law);
        for(auto site:sites){
            check(quoted_book.inputs[site]==prior_book.inputs[site],
                  "outsourcing changed the physical input order");
            const auto staff=ag::jobs_per_level(site);
            const auto& quote=r.market[ag::recipes[site].product];
            const auto value=[&](ag::Q rate){
                auto sales=ag::output_at(site,false,staff,rate,rate<0)*quote.price;
                if(quote.sell)sales=ag::pct(sales,
                    std::min<ag::Q>(100,15+ag::ratio(quote.sold,quote.sell)));
                return sales;
            };
            check(ag::returns(r,site,false,f.law,0)-ag::returns(r,site,false,neutral_law,0)==
                  value(expected_rate(site))-value(expected_rate(site)-source),
                  "outsourcing forecast did not use the actual additive yield");
        }
        const auto before=local.money();
        ag::day(local,people,f.law,0);ag::day(neutral,neutral_people,neutral_law,0);
        const auto treasury_delta=[](const ag::Nation& n){
            return n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
        };
        check(local.money()+treasury_delta(local)==before&&
              neutral.money()+treasury_delta(neutral)==before,"paid outsourcing fixture lost cash");
        for(auto site:sites){
            const auto& now=r.sites[site];const auto& old=neutral.states[0].sites[site];
            const auto crew=local.jobs(people,0,site);
            check(crew==ag::jobs_per_level(site)&&crew==neutral.jobs(neutral_people,0,site)&&
                  now.cost==old.cost&&ag::payroll(r,people,site)==ag::payroll(neutral.states[0],neutral_people,site)&&
                  now.produced==ag::output_at(site,false,crew,expected_rate(site),expected_rate(site)<0)&&
                  old.produced==ag::output_at(site,false,crew,expected_rate(site)-source,false),
                  "paid outsourcing changed inputs, staff, compensation or applied yield incorrectly");
        }
    }
}

static void check_colonial_paid_recipe_scope(){
    namespace ag=vic25::aggregate;
    std::array<int,ag::construction> seen{};
    const auto expected_modifier=[](int site)->ag::Q{
        const char* sector=ag::factory(site)?"manufacturing":
            site==ag::plantation?"plantations":site==ag::logging?"logging":
            site==ag::mine||site==ag::well?"mining":"";
        if(!*sector)return 0;
        return static_cast<ag::Q>(std::llround(phasec::p2_catalog_raw_modifier(
            "law_colonial_exploitation","building_group_bg_"+std::string(sector)+
            "_unincorporated_throughput_add")*1'000'000.0));
    };
    check(expected_modifier(ag::logging)==200000&&expected_modifier(ag::mine)==200000&&
          expected_modifier(ag::well)==200000&&expected_modifier(ag::fishery)==0,
          "canonical colonial source rows differ");
    for(int target:{0,1}){
        auto seed=ag::start();
        auto engine=seed.engine();
        auto& d=engine.seed_geography().seed_core();
        auto& c=d.seed_core();
        c.p2_seed_base({"colonial:recipe-opening","A","colonization","national",
            "law_no_colonial_affairs","valley:charter"});
        d.seed_technology({"colonization",{},false});
        d.seed_knowledge("A","colonization",phased::KnowledgeLevel::usable);
        c.p1_set_incorporation(ag::regions[target],false);
        c.seed_region("foreign-colonial-recipe","B");
        c.p1_set_incorporation("foreign-colonial-recipe",false);
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        const auto initial=w.engine().base().core().core().cash("A")+
                           w.engine().base().core().core().cash("SECTOR");
        w.advance_day();
        for(int phase=0;phase<4;++phase){
            const bool active=phase==1||phase==2;
            const auto& opening=economy_of(w);
            std::array<std::array<ag::Q,ag::construction>,2> efficiency{};
            for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i)
                efficiency[k][i]=opening.states[k].sites[i].efficiency;
            if(phase==0||phase==2)
                promulgate_service_law(w,"colonization",phase==0?"colonial_exploitation":"no_colonial_affairs");
            else w.advance_day();
            const auto& core=w.engine().base().core().core();
            const auto& n=economy_of(w);
            check((core.p2_selected_law("A","colonization")=="colonial_exploitation")==active,
                  "colonial production law changed before effective day");
            for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
                const auto scoped=active&&k==target;
                const ag::Q modifier=scoped?expected_modifier(i):0;
                check(phasegh::colonial_recipe_throughput_ppm(core,ag::regions[k],i)==modifier&&
                      phasegh::colonial_recipe_throughput_ppm(core,"foreign-colonial-recipe",i)==0&&
                      phasegh::colonial_recipe_throughput_ppm(core,"unknown-colonial-recipe",i)==0,
                      "colonial recipe law leaked beyond owned explicit unincorporated family");
                const auto& r=n.states[k];const auto& site=r.sites[i];
                const auto jobs=n.jobs(core.people(),k,i);
                const auto normal=ag::output_at(i,site.advanced,jobs);
                const ag::Q yielded=normal*(1'000'000+modifier)/1'000'000;
                const ag::Q expected=ag::pct(modifier<0&&normal>0?std::max<ag::Q>(1,yielded):yielded,
                                             efficiency[k][i]);
                if(jobs){
                    check(site.produced==expected&&n.recent().plants[k][i].made==expected&&
                          site.cost>=ag::payroll(r,core.people(),i),
                          "actual paid recipe output/settlement omitted scoped legal yield");
                    if(modifier)++seen[i];
                }
            }
            check(core.cash("A")+core.cash("SECTOR")==initial&&core.cash("SECTOR")==n.money(),
                  "colonial recipe yield created cash");
            // Wells open only once petroleum is discovered. Replay an actual
            // paid extraction fixture with the enacted bridge rules, preserving
            // workers, materials and cash rather than relying on a zero site.
            if(active&&phase==1&&target==0){
                const auto run=[&](bool apply){
                    society_test::Fixture f;auto& local=f.n;auto& workers=f.b;
                    auto& r=local.states[0];
                    f.law=phasegh::domestic_rules(core,n,w.engine().base().core().state(),false);
                    f.law.anchors.clear();
                    if(!apply)f.law.colonial_recipe_yield_ppm[0].fill(0);
                    local.priority=-1;r.iron=r.petroleum=r.timber=r.fishing=1;r.survey=100;
                    const std::array<int,4> sites{ag::logging,ag::mine,ag::well,ag::fishery};
                    for(auto site:sites){
                        r.sites[site].levels=1;r.sites[site].owner=ag::default_owners[site];
                        auto& owner=local.firms[r.sites[site].owner];owner.active=true;owner.cash=50'000;
                        f.seed(0,site,ag::jobs_per_level(site),false);
                    }
                    f.seed(1,ag::dependents,4,false);
                    const auto before=local.money();
                    ag::day(local,workers,f.law,0);
                    const auto treasury=local.flow.receipts()-local.flow.expenses()+local.flow.raised-local.flow.redeemed;
                    check(local.money()+treasury==before,"paid colonial extraction lost cash");
                    std::array<ag::Q,4> costs{};
                    for(std::size_t index=0;index<sites.size();++index){
                        const auto site=sites[index];const auto& building=r.sites[site];
                        const auto crew=local.jobs(workers,0,site);
                        const auto expected=ag::output_at(site,false,crew,
                            apply?expected_modifier(site):0);
                        check(crew==ag::jobs_per_level(site)&&building.produced==expected,
                            "paid colonial extraction output missed or duplicated direct yield");
                        costs[index]=building.cost;
                        if(apply&&expected_modifier(site))++seen[site];
                    }
                    return costs;
                };
                const auto neutral=run(false),legal=run(true);
                check(neutral==legal,"colonial extraction changed paid input or wage cost");
            }
        }
        // Full-funding same paid crew and equipment: legal yield changes
        // output in forecasts and production, not input quantities or pay.
        auto old=economy_of(w);
        auto people=w.engine().base().core().core().people();
        auto adjusted=old;auto adjusted_people=people;
        ag::Rules neutral,policy;
        neutral.minimum_wage=policy.minimum_wage=15;
        for(int i=0;i<ag::construction;++i)
            policy.colonial_recipe_yield_ppm[target][i]=expected_modifier(i);
        ag::Book book{},legal_book{};
        ag::produce(old,people,book,target,neutral);
        ag::produce(adjusted,adjusted_people,legal_book,target,policy);
        const auto& ordinary=old.states[target];const auto& colonial=adjusted.states[target];
        for(int i=0;i<ag::construction;++i){
            check(old.jobs(people,target,i)==adjusted.jobs(adjusted_people,target,i)&&
                  ordinary.sites[i].cost==colonial.sites[i].cost&&book.inputs[i]==legal_book.inputs[i],
                  "colonial throughput changed physical input order or paid labor");
            const auto method=ordinary.sites[i].advanced;
            const auto staff=ag::jobs_per_level(i,method);
            const auto& quote=ordinary.market[ag::recipes[i].product];
            auto price_delta=(ag::regional_recipe_output(policy,target,i,method,staff)-
                              ag::regional_recipe_output(neutral,target,i,method,staff))*quote.price;
            // A fully offered market keeps the valuation independent of
            // other sites; with partial sales, independently weight sales.
            const auto full=[&](const ag::Rules& law){
                auto sales=ag::regional_recipe_output(law,target,i,method,staff)*quote.price;
                if(quote.sell)sales=ag::pct(sales,std::min<ag::Q>(100,15+ag::ratio(quote.sold,quote.sell)));
                return sales;
            };
            (void)price_delta;
            check(ag::returns(ordinary,i,method,policy,target)-ag::returns(ordinary,i,method,neutral,target)==
                  full(policy)-full(neutral),"colonial recipe forecast used different legal yield");
        }
        check(old.money()==adjusted.money(),"colonial physical production altered funding");
    }
    for(int i=0;i<ag::construction;++i)
        if(expected_modifier(i))check(seen[i]>0,"colonial actual fixture missing paid legal family");
    ag::Rules combined;combined.agricultural_yield_ppm[ag::plantation]=100000;
    combined.agricultural_yield_ppm[ag::mine]=100000;
    combined.colonial_recipe_yield_ppm[0][ag::mine]=200000;
    const auto mining_jobs=ag::jobs_per_level(ag::mine,false);
    check(ag::regional_recipe_output(combined,0,ag::mine,false,mining_jobs)==175&&
          ag::regional_recipe_output(combined,1,ag::mine,false,mining_jobs)==148,
          "national and colonial mining multipliers were not added once");
    combined.colonial_recipe_yield_ppm[0][ag::plantation]=200000;
    check(ag::regional_recipe_output(combined,0,ag::plantation,false,32)==149&&
          ag::regional_recipe_output(combined,1,ag::plantation,false,32)==126&&
          ag::output_at(ag::mill,false,1,-100000,true)>=1,
          "colonial yield double-applied or changed existing national scope");
}

static void check_aggregate_tariff_treaty_forms(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.diplomatic_counterpart=true;
    auto base=ag::start(opening);
    for(int d=0;d<3;++d)base.advance_day();
    phasegh::World::Plan tariff;
    tariff[9].push_back([](phasegh::Stage&s){
        s.phase_c().economic_order("HEAD","tariff",10);
    });
    base.advance_day(tariff);base.advance_day();
    const auto& initial=economy_of(base);
    std::array<int,2> goods{-1,-1};
    for(int g=0;g<ag::goods;++g){
        if(initial.market[g].imports>0&&(goods[0]<0||initial.market[g].imports>initial.market[goods[0]].imports))goods[0]=g;
        if(initial.market[g].exports>0&&(goods[1]<0||initial.market[g].exports>initial.market[goods[1]].exports))goods[1]=g;
    }
    check(goods[0]>=0&&goods[1]>=0&&goods[0]!=goods[1]&&initial.flow.tariff>0,
          "tariff treaty fixture lacks actual paid import/export");
    const auto cash=[](const daily::World& w){
        const auto& c=w.engine().base().core().core();
        return c.cash("A")+c.cash("SECTOR")+c.cash("B");
    };
    const auto total=cash(base);
    // Fully ratified daily, late approval daily, fully ratified legacy,
    // unratified legacy, and explicitly scoped monthly package with expiry.
    for(int mode:{0,1,2,3,4}){
        auto w=base;
        const auto today=w.day_index();
        const auto expiry=w.engine().base().core().month()+1;
        phasegh::World::Plan request;
        request[9].push_back([today,mode,goods,expiry](phasegh::Stage&s){
            if(mode==4){
                std::vector<phasegh::TreatyClause> clauses;
                for(int k=0;k<2;++k){
                    phasegh::TreatyClause clause;
                    clause.id="exempt-"+std::to_string(k);
                    clause.obligor=k?"B":"A";clause.beneficiary=k?"A":"B";
                    clause.good=ag::labels[goods[k]];
                    clause.kind=phasegh::ClauseKind::tariff_exemption;
                    clause.expires=expiry;clauses.push_back(clause);
                }
                s.propose_treaty_package("PACKAGE",{"A","B"},clauses,"A","HEAD");
                s.ratify_package_member("PACKAGE","B","PM_B");
            }else for(int k=0;k<2;++k){
                const auto id="EXEMPT-"+std::to_string(k);
                if(mode<=1){
                    s.propose_daily_treaty(id,"A","B",ag::labels[goods[k]],"HEAD",today,today+1);
                    if(mode==0)s.ratify_daily_treaty(id,"B","PM_B");
                }else{
                    s.propose_tariff_treaty(id,"A","B",ag::labels[goods[k]],"HEAD");
                    if(mode==2)s.ratify_treaty(id,"B","PM_B");
                }
            }
        });
        // Stage 8 settles against the month of the advancing day,
        // before MonthClose advances the exposed campaign calendar.
        auto settled_month=w.engine().base().core().month();
        w.advance_day(request);
        bool observed_pending=false,observed_active=false,observed_import=false,observed_export=false;
        bool observed_other_tax=false,observed_expiry=false;
        for(int d=0;d<75;++d){
            const auto& e=w.engine();const auto& core=e.base().core().core();const auto& n=economy_of(w);
            auto rules=phasegh::domestic_rules(core,n,e.base().core().state(),false);
            ag::Q expected=0,ordinary=0;
            for(int g=0;g<ag::goods;++g){
                bool active=false;
                for(int k=0;k<2;++k)if(g==goods[k]){
                    if(mode<=1){
                        const auto& treaty=e.diplomacy().daily_treaties.at("EXEMPT-"+std::to_string(k));
                        active=treaty.active;
                        if(mode==0)check(active==(d>0),"daily ratification effective date shifted");
                        if(mode==1)check(active==(d>3),"late ratification applied before next day");
                    }else if(mode==4){
                        const auto& treaty=e.diplomacy().treaties.at("PACKAGE");
                        active=treaty.active&&settled_month<=expiry;
                        if(treaty.active&&settled_month>expiry&&
                           (n.market[g].imports||n.market[g].exports))observed_expiry=true;
                    }else{
                        active=e.diplomacy().treaties.at("EXEMPT-"+std::to_string(k)).active;
                        if(mode==3)check(!active,"unratified legacy treaty became effective");
                    }
                    if(!active)observed_pending=true;
                    else{
                        observed_active=true;observed_import|=n.market[g].imports>0;
                        observed_export|=n.market[g].exports>0;
                    }
                }
                const auto quote=n.trade_price(g);
                const ag::Q normal=n.market[g].imports*((quote*rules.tariff_rate(false)+99)/100)+
                                   n.market[g].exports*((quote*rules.tariff_rate(true)+99)/100);
                ordinary+=normal;
                if(!active){expected+=normal;if(g!=goods[0]&&g!=goods[1]&&normal>0)observed_other_tax=true;}
            }
            check(n.flow.tariff==expected&&n.flow.tariff<=ordinary&&cash(w)==total&&core.cash("SECTOR")==n.money(),
                  "actual tariff payment disagrees with effective reciprocal exemption");
            if(mode==3&&d>=35)break;
            if(observed_active&&observed_import&&observed_export&&observed_other_tax&&
               (mode!=4||observed_expiry))break;
            phasegh::World::Plan next;
            if(mode==1&&d==2)next[9].push_back([](phasegh::Stage&s){
                for(int k=0;k<2;++k)s.ratify_daily_treaty("EXEMPT-"+std::to_string(k),"B","PM_B");
            });
            settled_month=w.engine().base().core().month();
            w.advance_day(next);
        }
        check(observed_pending&&observed_other_tax,"tariff fixture did not exercise pending and unrelated paid goods");
        if(mode!=3)check(observed_active&&observed_import&&observed_export,
                         "effective tariff exemption fixture lacks actual imports and exports");
        if(mode==4)check(observed_expiry,"package tariff exemption did not reach expiry");
    }
}

static aggregate::Q workforce_ratio_fixture_count(const aggregate::Nation& n,const phaseb::World& b,int k){
    const auto& r=n.states[k];return n.population(b,k)-r.persons(b,aggregate::owners)-r.persons(b,aggregate::dependents);
}
static void check_aggregate_statutory_workforce_ratio(){
  aggregate::Opening opening;opening.economic_system="traditionalism";opening.taxation="land_based_taxation";opening.disconnected=true;
  auto base=aggregate::start(opening);
  while(base.date().day<daily::days_in_month(base.date().year,base.date().month)-1)base.advance_day();
  const auto& c0=base.engine().base().core().core();
  auto common=*c0.national_economy();auto common_b=c0.people();
  aggregate::Rules neutral;
  for(int k=0;k<2;++k){
    auto& r=common.states[k];aggregate::Q gap=aggregate::pct(common.population(common_b,k),47)-workforce_ratio_fixture_count(common,common_b,k);
    for(std::size_t j=0;gap&&j<r.pop.size();++j){const auto p=r.pop[j];if(!p.id||p.site!=(gap>0?aggregate::dependents:aggregate::seekers))continue;
      auto count=std::min(std::abs(gap),common_b.slice(p.id).count);if(!count)continue;
      aggregate::relocate(common,common_b,neutral,k,j,k,gap>0?aggregate::seekers:aggregate::dependents,0,count,aggregate::identity(common_b,p.id));
      gap+=gap>0?-count:count;
    }
    check(!gap,"fixture cannot achieve common 47% workforce");check(workforce_ratio_fixture_count(common,common_b,k)==aggregate::pct(common.population(common_b,k),47),"wrong common workforce");
  }
  check(common.inland.cut,"fixture requires no inter-state migration");
  const auto original_population=common_b.population(),original_money=common.money();
  struct Case {const char* right;const char* child;bool pending;aggregate::Q ratio;aggregate::Q modifier;};
  const std::array<Case,9> choices{{
    {"","",false,45,0},{"no_womens_rights","",false,39,0},
    {"women_in_the_fields","",false,69,300000},{"women_own_property","",false,44,50000},
    {"women_in_the_workplace","",false,49,100000},{"womens_suffrage","",false,54,150000},
    {"women_in_the_fields","",true,45,0},{"women_in_the_fields","child_labor_allowed",false,71,300000},
    {"women_own_property","compulsory_primary_school",false,42,50000}}};
  int failures=0;
  for(const auto& choice:choices){
    auto world=base;const auto today=world.day_index();
    phasegh::World::Plan plan;
    for(const auto& [domain,name]:std::array<std::pair<const char*,const char*>,2>{{
        {"rights_of_women",choice.right},{"childrens_rights",choice.child}}})if(*name){
      plan[9].push_back([&,domain,name](phasegh::Stage& stage){auto& c=stage.phase_c();phasec::P2Bill bill;
        bill.id=std::string("working-ratio:")+domain;bill.country="A";bill.proposer="HEAD";bill.legal_basis="valley:charter";bill.effective_day=today+(choice.pending?2:1);
        bill.proposed_base={std::string("working-ratio-statute:")+domain,"A",domain,"national",name,"valley:charter"};
        c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});c.p2_promulgate_bill(bill.id,"HEAD",today);
      });
    }
    world.advance_day(plan);
    check(!world.engine().base().core().core().p2_selected_law("A","rights_of_women"),"law effective too early");
    phasegh::World::Plan close;
    close[10].push_back([&](phasegh::Stage& stage){
      const auto& c=stage.phase_c();const auto active=c.p2_selected_law("A","rights_of_women");check(choice.pending||!*choice.right?!active:active==std::string(choice.right),"wrong enacted law");
      const auto child=c.p2_selected_law("A","childrens_rights");check(!*choice.child?!child:child==std::string(choice.child),"wrong enacted child law");
      auto rules=phasegh::domestic_rules(c,*c.national_economy(),stage.phase_d().state(),true);
      auto n=common;auto b=common_b;
      const auto w0=workforce_ratio_fixture_count(n,b,0),p0=n.population(b,0),before_births=n.births,before_deaths=n.deaths;
      check(b.population()==original_population&&n.money()==original_money,"nonidentical copied state");
      const auto raw=active?phasec::p2_catalog_raw_modifier(phasec::p2_catalog_canonical_choice(*active),"state_working_adult_ratio_add"):0.0;
      check(aggregate::Q(std::llround(raw*1'000'000.0))==choice.modifier,"wrong canonical workforce source");
      aggregate::population_close(n,b,rules);
      const auto w1=workforce_ratio_fixture_count(n,b,0);
      check(b.population()==original_population+(n.births-before_births)-(n.deaths-before_deaths),"population accounting mismatch");
      check(n.money()==original_money,"cash accounting mismatch");
      check(n.migrated==common.migrated,"fixture migrated unexpectedly");
      const bool expected_direction=choice.ratio>47?w1>w0:w1<w0;
      if(rules.participation!=choice.ratio||!expected_direction)++failures;
      std::cout<<choice.right<<"/"<<choice.child<<" pending="<<choice.pending<<" canonical_ppm="<<choice.modifier<<" expected_ratio="<<choice.ratio<<" actual_ratio="<<rules.participation<<" state_population_before="<<p0<<" workforce_before="<<w0<<" workforce_after="<<w1<<" workforce_delta="<<w1-w0<<" cash_delta="<<n.money()-original_money<<"\n";
    });
    world.advance_day(close);
  }
  check(!failures,"active canonical workforce ratio left incorrect targets or reversed worker participation");
}

static void check_aggregate_trade_union_workforce_ratio(){
    namespace ag=vic25::aggregate;
    ag::Opening opening;opening.disconnected=true;
    auto seed=ag::start(opening);auto engine=seed.engine();
    auto& c0=engine.seed_geography().seed_core().seed_core();
    c0.seed_interest_group("AUDIT-UNIONS");
    c0.p3_seed_group({"A","AUDIT-UNIONS","","economic_system","law_interventionism",
                     phasec::P3GroupType::trade_unions});
    c0.p3_set_ideologies("A","AUDIT-UNIONS",{"patriotic"});
    auto base=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    while(base.date().day<daily::days_in_month(base.date().year,base.date().month)-1)
        base.advance_day();
    const auto& c0b=base.engine().base().core().core();
    auto common=*c0b.national_economy();auto people=c0b.people();ag::Rules neutral;
    for(int k=0;k<2;++k){
        auto& r=common.states[k];
        auto gap=ag::pct(common.population(people,k),47)-
            workforce_ratio_fixture_count(common,people,k);
        for(std::size_t j=0;gap&&j<r.pop.size();++j){
            const auto p=r.pop[j];
            if(!p.id||p.site!=(gap>0?ag::dependents:ag::seekers))continue;
            const auto n=std::min(std::abs(gap),people.slice(p.id).count);
            if(!n)continue;
            ag::relocate(common,people,neutral,k,j,k,gap>0?ag::seekers:ag::dependents,
                         0,n,ag::identity(people,p.id));
            gap+=gap>0?-n:n;
        }
        check(!gap,"trade-union workforce fixture cannot establish common 47% ratio");
    }
    check(common.inland.cut,"fixture must isolate the workforce changes from migration");
    for(bool member:{false,true}){
        auto w=base;phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&ag::factory(p.site))
                    c.join_interest_group(p.id,"AUDIT-UNIONS",c.people().slice(p.id).count);
        });
        w.advance_day(plan);phasegh::World::Plan close;
        close[10].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto view=c.p3_group_view("A","AUDIT-UNIONS");
            const auto rate=c.p3_trait_modifier_ppm("A","state_working_adult_ratio_add");
            check(rate==(member?50000:0)&&((view.members>0)==member)&&view.approval>=75,
                  "fixture lacks actual active or inactive solidarity trait");
            check(!c.p2_selected_law("A","rights_of_women"),"fixture has an unintended law");
            auto rules=phasegh::domestic_rules(c,*c.national_economy(),st.phase_d().state(),true);
            auto n=common;auto b=people;
            const auto money=n.money(),pop=b.population(),birth=n.births,death=n.deaths;
            std::array<ag::Q,2> before{};
            for(int k=0;k<2;++k)before[k]=workforce_ratio_fixture_count(n,b,k);
            ag::population_close(n,b,rules);
            check(rules.participation==45+rate/10000,"solidarity did not change the actual workforce goal");
            for(int k=0;k<2;++k){
                const auto delta=workforce_ratio_fixture_count(n,b,k)-before[k];
                check(member?delta>0:delta<0,"solidarity did not change actual resident workforce");
                std::cerr<<"union workforce member "<<member<<" region "<<k<<" target "<<rules.participation
                         <<" delta "<<delta<<" money "<<n.money()-money<<"\n";
            }
            check(n.money()==money&&b.population()==pop+(n.births-birth)-(n.deaths-death)&&
                  n.migrated==common.migrated,"solidarity changed cash or population conservation");
        });
        w.advance_day(close);
    }
}

static void check_aggregate_colonial_migration_pull(){
namespace ag=vic25::aggregate;
struct Case {
    const char* name;
    const char* statute;
    bool pending,incorporated,reversed,blocked;
    ag::Q ppm;
    ag::Q legacy=64,capacity=2000;
    int amendment=0; // 1 active national Homestead, 2 pending, 3 wrong parent
    int nativist=0; // 1 national, 2 pending, 3 wrong parent, 4 foreign country
};
    ag::Opening opening;
    opening.land="homesteading";
    opening.diverse=false;
    opening.diplomatic_counterpart=true;
    auto seed=ag::start(opening);
    auto engine=seed.engine();
    auto& d=engine.seed_geography().seed_core();
    auto& setup=d.seed_core();
    setup.p2_seed_base({"B:migration","B","migration","national",
        "law_no_migration_controls","foreign:charter"});
    setup.p2_seed_base({"migration-colonial:opening","A","colonization","national",
        "law_no_colonial_affairs","valley:charter"});
    d.seed_technology({"colonization",{},false});
    d.seed_knowledge("A","colonization",phased::KnowledgeLevel::usable);
    setup.p1_set_incorporation(ag::regions[1],false);
    setup.seed_region("colonial-unknown-incorporation","A");
    setup.seed_region("colonial-foreign-control","B");
    setup.p1_set_incorporation("colonial-foreign-control",false);
    auto base=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    while(base.date().day<daily::days_in_month(base.date().year,base.date().month)-1)
        base.advance_day();
    const auto& c0=base.engine().base().core().core();
    auto common=*c0.national_economy();
    auto common_b=c0.people();
    // Deterministic positive, eligible route. Seed ample seekers from actual
    // resident dependents in both states; the reverse control uses same POPs.
    // Neither the statute nor incorporation modifies the common initial
    // population, job-vacancy, attraction, route, or cash fixture.
    ag::Rules neutral;
    for(int k=0;k<2;++k){
        auto& r=common.states[k];
        ag::Q need=100;
        for(std::size_t j=0;need&&j<r.pop.size();++j){
            const auto p=r.pop[j];
            if(!p.id||p.site!=ag::dependents)continue;
            const auto count=std::min(need,common_b.slice(p.id).count);
            if(!count)continue;
            ag::relocate(common,common_b,neutral,k,j,k,ag::seekers,0,count,
                         ag::identity(common_b,p.id));
            need-=count;
        }
        check(!need,"not enough real dependents to prepare seekers");
        r.vacant=0;
    }
    const auto common_pop=common_b.population(),common_cash=common.money();
    const std::array<Case,31> cases{{
        {"unincorporated-neutral","",false,false,false,false,0},
        {"unincorporated-pending","frontier_colonization",true,false,false,false,0},
        {"unincorporated-frontier","frontier_colonization",false,false,false,false,500000},
        {"unincorporated-resettlement","colonial_resettlement",false,false,false,false,500000},
        {"incorporated-neutral","",false,true,false,false,0},
        {"incorporated-frontier","frontier_colonization",false,true,false,false,0},
        {"source-only-neutral","",false,false,true,false,0},
        {"source-only-frontier","frontier_colonization",false,false,true,false,0},
        {"blocked-neutral","",false,false,false,true,0},
        {"blocked-frontier","frontier_colonization",false,false,false,true,500000},
        {"legacy-cap-neutral","",false,false,false,false,0,16},
        {"legacy-cap-frontier","frontier_colonization",false,false,false,false,500000,16},
        {"no-capacity-neutral","",false,false,false,false,0,64,0},
        {"no-capacity-frontier","frontier_colonization",false,false,false,false,500000,64,0},
        {"homestead-frontier","frontier_colonization",false,false,false,false,750000,64,2000,1},
        {"homestead-pending","frontier_colonization",false,false,false,false,500000,64,2000,2},
        {"homestead-wrong-parent","frontier_colonization",false,false,false,false,500000,64,2000,3},
        {"homestead-incorporated","frontier_colonization",false,true,false,false,0,64,2000,1},
        {"homestead-source-only","frontier_colonization",false,false,true,false,0,64,2000,1},
        {"homestead-blocked","frontier_colonization",false,false,false,true,750000,64,2000,1},
        {"homestead-legacy-cap","frontier_colonization",false,false,false,false,750000,16,2000,1},
        {"homestead-no-capacity","frontier_colonization",false,false,false,false,750000,64,0,1},
        {"nativist-unincorporated","",false,false,false,false,-100000,64,2000,0,1},
        {"nativist-incorporated","",false,true,false,false,-100000,64,2000,0,1},
        {"nativist-reverse","",false,false,true,false,-100000,64,2000,0,1},
        {"nativist-pending","",false,false,false,false,0,64,2000,0,2},
        {"nativist-wrong-parent","",false,false,false,false,0,64,2000,0,3},
        {"nativist-foreign","",false,false,false,false,0,64,2000,0,4},
        {"nativist-homestead-frontier","frontier_colonization",false,false,false,false,650000,64,2000,1,1},
        {"nativist-blocked","",false,false,false,true,-100000,64,2000,0,1},
        {"nativist-no-capacity","",false,false,false,false,-100000,64,0,0,1}
    }};
    int failures=0;
    std::map<std::string,ag::Q> migration;
    for(const auto& x:cases){
        auto world=base;
        const auto today=world.day_index();
        const int from=x.reversed?1:0,to=1-from;
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();
            if(x.incorporated)c.p1_set_incorporation(ag::regions[1],true);
            if(*x.statute){
                phasec::P2Bill bill;
                bill.id=std::string("migration-pull:")+x.name;
                bill.country="A";bill.proposer="HEAD";bill.legal_basis="valley:charter";
                bill.effective_day=today+(x.pending?2:1);
                bill.proposed_base={std::string("migration-pull-law:")+x.name,"A",
                    "colonization","national",x.statute,"valley:charter"};
                c.p2_submit_bill(bill,today);
                c.p2_approve_bill(bill.id,{});
                c.p2_promulgate_bill(bill.id,"HEAD",today);
            }
            if(x.amendment){
                phasec::P2Bill amendment;
                amendment.id="migration-pull:homestead";amendment.country="A";
                amendment.proposer="HEAD";amendment.legal_basis="valley:charter";
                amendment.action=phasec::P2BillAction::attach_amendment;
                amendment.effective_day=today+(x.amendment==2?2:1);
                amendment.proposed_amendment={"amendment_homestead_acts",
                    x.amendment==3?"A:migration":"A:land_reform","valley:charter","",
                    {{"homestead:clause","A",phasec::P2ClauseKind::political_association_allowed,1}}};
                c.p2_submit_bill(amendment,today);
                c.p2_approve_bill(amendment.id,{});
                c.p2_promulgate_bill(amendment.id,"HEAD",today);
            }
            if(x.nativist){
                const auto foreign=x.nativist==4;
                phasec::P2Bill amendment;
                amendment.id="migration-pull:nativist";
                amendment.country=foreign?"B":"A";amendment.proposer=foreign?"PM_B":"HEAD";
                amendment.legal_basis=foreign?"foreign:charter":"valley:charter";
                amendment.action=phasec::P2BillAction::attach_amendment;
                amendment.effective_day=today+(x.nativist==2?2:1);
                amendment.proposed_amendment={"amendment_nativist_labour_market",
                    foreign?"B:migration":x.nativist==3?"A:land_reform":"A:migration",
                    amendment.legal_basis,"",
                    {{"nativist:clause",amendment.country,
                        phasec::P2ClauseKind::political_association_allowed,1}}};
                c.p2_submit_bill(amendment,today);
                c.p2_approve_bill(amendment.id,{});
                c.p2_promulgate_bill(amendment.id,foreign?"HEAD_B":"HEAD",today);
            }
        });
        world.advance_day(plan);
        check(world.engine().base().core().core().p2_selected_law("A","colonization")
                    =="no_colonial_affairs","new colonial law effective early");
        phasegh::World::Plan close;
        close[10].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();
            const auto active=c.p2_selected_law("A","colonization");
            check(active==std::string(x.pending||!*x.statute?"no_colonial_affairs":x.statute),
                    "unexpected actual effective law");
            check(c.is_sovereign_region(ag::regions[from],"A")&&
                    c.is_sovereign_region(ag::regions[to],"A"),"invalid sovereign root");
            check(c.p1_region_incorporated(ag::regions[to])==
                    std::optional<bool>{x.incorporated||x.reversed},"wrong destination incorporation");
            const auto raw=ag::Q(std::llround(phasec::p2_catalog_raw_modifier(
                phasec::p2_catalog_canonical_choice(*active),
                "state_migration_pull_unincorporated_mult")*1'000'000.0));
            check(c.p2_amendment_active("amendment_homestead_acts")==
                    (x.amendment==1||x.amendment==3),"unexpected Homestead amendment effective state");
            const auto homestead=x.amendment==1?ag::Q(std::llround(
                phasec::p2_catalog_raw_modifier("amendment_homestead_acts",
                    "state_migration_pull_unincorporated_mult")*1'000'000.0)):0;
            check(c.p2_amendment_active("amendment_nativist_labour_market")==
                    (x.nativist==1||x.nativist==3||x.nativist==4),"unexpected nativist amendment effective state");
            const auto nativist=x.nativist==1?ag::Q(std::llround(
                phasec::p2_catalog_raw_modifier("amendment_nativist_labour_market",
                    "state_migration_pull_mult")*1'000'000.0)):0;
            const auto scoped=(c.p1_region_incorporated(ag::regions[to])==
                std::optional<bool>{false}?raw+homestead:0)+nativist;
            check(scoped==x.ppm,"wrong canonical law scope");
            check(c.is_sovereign_region("colonial-unknown-incorporation","A")&&
                    !c.p1_region_incorporated("colonial-unknown-incorporation").has_value()&&
                    phasegh::colonial_migration_pull_ppm(c,"colonial-unknown-incorporation")==0&&
                    phasegh::colonial_migration_pull_ppm(c,"colonial-foreign-control")==0,
                    "colonial attraction leaked to unknown or foreign region");
            auto n=common;auto b=common_b;
            n.inland.cut=x.blocked;n.inland.capacity=x.capacity;
            n.states[from].attraction=0;n.states[to].attraction=x.legacy;
            auto rules=phasegh::domestic_rules(c,*c.national_economy(),stage.phase_d().state(),true);
            // Baseline permits migration independently of the test law. We
            // do not manufacture passage by rewriting Rules::migration.
            check(rules.migration[from],"fixture has no legal migration eligibility");
            check(rules.migration_pull_ppm[to]==x.ppm,
                    "actual bridge did not project exact receiving-state attraction");
            check(b.population()==common_pop&&n.money()==common_cash,"initial fixture drift");
            const auto n0=n.migrated,out0=n.states[from].outgoing,in0=n.states[to].incoming;
            const auto reverse_out0=n.states[to].outgoing,reverse_in0=n.states[from].incoming;
            const auto births0=n.births,deaths0=n.deaths;
            ag::population_close(n,b,rules);
            const auto delta=n.migrated-n0;
            check(n.states[from].outgoing-out0==delta&&n.states[to].incoming-in0==delta&&
                    n.states[to].outgoing==reverse_out0&&n.states[from].incoming==reverse_in0,
                    "migration moved wrong route or counters");
            check(n.money()==common_cash&&b.population()==common_pop+
                    (n.births-births0)-(n.deaths-deaths0),"cash or POP conservation broken");
            // The pre-migration source total is reconstructed from the
            // actual post-month demographic population and actual departures.
            const auto pop=n.population(b,from)+delta;
            const auto base_desire=std::max<ag::Q>(1,pop/200);
            const auto expected=x.blocked||!x.capacity?0:std::min(x.legacy/2,
                base_desire*(1'000'000+scoped)/1'000'000);
            if(x.capacity)check(expected<=n.inland.capacity/20-n.jobless(b,to)/20,
                    "receiving capacity would cap test demand");
            migration.emplace(x.name,delta);
            if(delta!=expected)++failures;
            if(!scoped||x.blocked)check(delta==expected,"control failed to realize uncapped base demand");
        });
        world.advance_day(close);
    }
    check(migration.at("unincorporated-neutral")>0,"no positive baseline flow");
    check(migration.at("unincorporated-pending")==migration.at("unincorporated-neutral"),
            "pending law affected migration");
    check(migration.at("incorporated-neutral")==migration.at("incorporated-frontier"),
            "colonial law leaked to incorporated destination");
    check(migration.at("source-only-neutral")==migration.at("source-only-frontier"),
            "colonial law incorrectly followed origin");
    check(!migration.at("blocked-neutral")&&!migration.at("blocked-frontier"),
            "colonial attraction bypassed physical cut");
    check(migration.at("legacy-cap-neutral")==8&&migration.at("legacy-cap-frontier")==8,
            "colonial attraction bypassed legacy admission cap");
    check(!migration.at("no-capacity-neutral")&&!migration.at("no-capacity-frontier"),
            "colonial attraction bypassed destination receiving capacity");
    check(migration.at("homestead-frontier")>migration.at("unincorporated-frontier"),
            "active Homestead amendment did not increase actual migration");
    check(migration.at("homestead-pending")==migration.at("homestead-wrong-parent")&&
          migration.at("homestead-pending")==migration.at("unincorporated-frontier"),
            "inactive or wrong-parent Homestead amendment affected migration");
    check(!migration.at("homestead-blocked")&&!migration.at("homestead-no-capacity")&&
          migration.at("homestead-legacy-cap")==8,
            "Homestead attraction bypassed physical/admission caps");
    check(migration.at("nativist-unincorporated")<migration.at("unincorporated-neutral")&&
          migration.at("nativist-incorporated")<migration.at("incorporated-neutral")&&
          migration.at("nativist-reverse")<migration.at("source-only-neutral"),
            "national nativist attraction did not change actual eligible arrivals");
    check(migration.at("nativist-pending")==migration.at("unincorporated-neutral")&&
          migration.at("nativist-wrong-parent")==migration.at("unincorporated-neutral")&&
          migration.at("nativist-foreign")==migration.at("unincorporated-neutral")&&
          !migration.at("nativist-blocked")&&!migration.at("nativist-no-capacity"),
            "inactive, wrong parent, foreign or capped nativist attraction leaked");
    check(!failures,"active scoped colonial migration pull ignored by aggregate migration");
}

static void check_aggregate_terakoya_direct_school(){
    namespace ag=vic25::aggregate;
    auto seed=ag::start();
    auto engine=seed.engine();
    auto& d=engine.seed_geography().seed_core();
    d.seed_technology({"academia",{},false});
    d.seed_knowledge("A","academia",phased::KnowledgeLevel::usable);
    auto base=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    const auto money=base.engine().base().core().core().cash("A")+
                     base.engine().base().core().core().cash("SECTOR");
    for(const std::string choice:{"public_schools","private_schools","terakoya","no_schools"}){
        auto w=base;
        if(choice=="terakoya"){
            promulgate_service_law(w,"education_system","private_schools");
            w.advance_day();
        }
        if(choice!="public_schools"){
            promulgate_service_law(w,"education_system",choice);
            w.advance_day();
        }
        while(w.date().day<daily::days_in_month(w.date().year,w.date().month))
            w.advance_day();
        std::array<ag::Q,2> expected{};
        phasegh::World::Plan plan;
        plan[10].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();
            const auto& n=*c.national_economy();
            const auto rules=phasegh::domestic_rules(c,n,stage.phase_d().state(),true);
            check(c.p2_selected_law("A","education_system")==choice,
                  "direct school fixture lacks enacted legal scope");
            const ag::Q direct=choice=="terakoya"?250000:0;
            for(int k=0;k<2;++k){
                check((choice=="no_schools")==(n.states[k].education==0),
                      "direct school fixture must use actual paid education");
                for(const auto& p:n.states[k].pop)if(p.id&&p.site==ag::dependents)
                    expected[k]+=p.education_credit+direct+
                        (n.states[k].education?rules.education[k]+c.regional_effect_ppm("A",phasec::P1InstitutionKind::education,"state_education_access_wealth_add",ag::regions[k])*p.standard:0);
            }
        });
        w.advance_day(plan);
        const auto& c=w.engine().base().core().core();
        const auto& n=*c.national_economy();
        for(int k=0;k<2;++k){
            ag::Q actual=0;int count=0;
            for(const auto& p:n.states[k].pop)if(p.id&&p.site==ag::dependents){
                actual+=p.education_credit;++count;
            }
            check(count>0&&actual==expected[k],
                  "direct school law lost actual dependent education credit");
        }
        check(c.cash("A")+c.cash("SECTOR")==money&&
              c.people().population()==n.population_at_start+n.births-n.deaths,
              "direct school law changed unrelated money or population");
    }
}

static void check_aggregate_terakoya_direct_research(){
    namespace ag=vic25::aggregate;
    auto seed=ag::start();
    auto engine=seed.engine();
    auto& d=engine.seed_geography().seed_core();
    for(const auto* tech:{"academia","romanticism"}){
        d.seed_technology({tech,{},false});
        d.seed_knowledge("A",tech,phased::KnowledgeLevel::usable);
    }
    auto base=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    for(int mode:{0,1,2,3}){
        const bool terakoya=mode&1,industry=mode&2;
        auto world=base;
        promulgate_service_law(world,"education_system","private_schools");
        world.advance_day();
        if(terakoya){
            promulgate_service_law(world,"education_system","terakoya");
            world.advance_day();
        }
        if(industry){
            promulgate_service_law(world,"economic_system","industry_banned");
            world.advance_day();
        }
        const auto& opening=world.engine().base().core().core();
        const auto money=opening.cash("A")+opening.cash("SECTOR");
        int completed=0;
        bool waited=false;
        for(int day=0;day<240&&completed<4;++day){
            ag::Q study=-1,evidence=-1;
            phasegh::World::Plan plan;
            plan[9].push_back([&](phasegh::Stage& stage){
                const auto& c=stage.phase_c();
                const auto& n=*c.national_economy();
                check(c.p2_selected_law("A","education_system")==std::string(terakoya?"terakoya":"private_schools")&&
                      c.p2_selected_law("A","economic_system")==std::string(industry?"industry_banned":"interventionism"),
                      "wrong active laws in direct research fixture");
                study=n.study;evidence=n.innovation;
            });
            world.advance_day(plan);
            const auto& c=world.engine().base().core().core();
            const auto& n=*c.national_economy();
            const ag::Q required=study==3&&industry?(terakoya?2154:1867):(terakoya?1556:1400);
            if(n.study>study){
                ++completed;
                check(n.study==study+1&&evidence>=required&&evidence-n.innovation==required,
                      "direct education-law research speed not applied to actual study evidence");
            }else{
                check(n.innovation==evidence,"unfinished public study lost evidence");
                if(terakoya&&evidence>=1400&&evidence<required)waited=true;
            }
            check(c.cash("A")+c.cash("SECTOR")==money,
                  "research law changed unrelated cash");
        }
        check(completed==4&&(!terakoya||waited),
              "research law did not reach and delay applicable actual study");
    }
}

static void check_aggregate_peasant_education(){
    namespace ag=vic25::aggregate;
    auto seed=ag::start();
    auto engine=seed.engine();
    auto& d=engine.seed_geography().seed_core();
    for(const auto* tech:{"academia","romanticism"}){
        d.seed_technology({tech,{},false});
        d.seed_knowledge("A",tech,phased::KnowledgeLevel::usable);
    }
    auto base=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    for(int mode:{0,1,2,3,4}){
        const bool active=mode==1||mode==3, industry=mode>=2;
        const bool no_school=mode==4;
        const ag::Q expected=active?(industry?350000:450000):0;
        auto w=base;
        if(active){
            promulgate_service_law(w,"education_system","private_schools");
            w.advance_day();
            promulgate_service_law(w,"education_system","terakoya");
            w.advance_day();
        }
        if(no_school){promulgate_service_law(w,"education_system","no_schools");w.advance_day();}
        if(industry){promulgate_service_law(w,"economic_system","industry_banned");w.advance_day();}
        const auto initial_money=w.engine().base().core().core().cash("A")+w.engine().base().core().core().cash("SECTOR");
        while(w.date().day<daily::days_in_month(w.date().year,w.date().month))w.advance_day();
        ag::Q before=0; int count=0;
        phasegh::World::Plan plan;
        plan[10].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();const auto& n=*c.national_economy();
            check(c.p2_selected_law("A","education_system")==std::string(active?"terakoya":no_school?"no_schools":"public_schools")&&c.p2_selected_law("A","economic_system")==std::string(industry?"industry_banned":"interventionism"),"fixture lacks actual law");
            for(int k=0;k<2;++k)for(const auto& p:n.states[k].pop)
                if(p.id&&c.people().economic(c.people().slice(p.id).key.economic).profession=="peasant"){
                    before+=p.education_credit;++count;
                }
        });
        w.advance_day(plan);
        const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
        ag::Q after=0; int end_count=0;
        for(int k=0;k<2;++k)for(const auto& p:n.states[k].pop)
            if(p.id&&c.people().economic(c.people().slice(p.id).key.economic).profession=="peasant"){
                after+=p.education_credit;++end_count;
            }
        std::cerr<<"peasant actual law "<<mode<<" cells "<<count<<"/"<<end_count<<" credit "<<before<<" -> "<<after<<" expect "<<before+expected*count<<"\n";
        check(count>0&&count==end_count,"fixture peasant cohort count changed");
        check(after==before+expected*count,"enacted Terakoya peasant access omitted from aggregate");
        check(c.cash("A")+c.cash("SECTOR")==initial_money&&c.people().population()==n.population_at_start+n.births-n.deaths,"peasant school change affected cash or population");
    }
}

static void check_agriculture_construction(){
    namespace ag=vic25::aggregate;
    check(phasec::p2_catalog_raw_modifier("amendment_vertically_integrated_agriculture",
          "building_group_bg_agriculture_construction_efficiency_add")==0.05,
          "canonical agriculture construction rate differs");
    ag::Opening opening;opening.land="commercialized_agriculture";
    std::map<int,std::vector<ag::Q>> neutral;
    for(int mode:{0,2,3,1}){
        auto w=ag::start(opening);w.advance_day();
        const auto day=w.day_index();
        phasegh::World::Plan enact;
        if(mode)enact[9].push_back([=](phasegh::Stage& st){
            auto& c=st.phase_c();phasec::P2Bill bill;
            bill.id="agri-construction-test";bill.country="A";bill.proposer="HEAD";
            bill.legal_basis="valley:charter";bill.effective_day=day+(mode==2?2:1);
            bill.action=phasec::P2BillAction::attach_amendment;
            bill.proposed_amendment={"amendment_vertically_integrated_agriculture",mode==3?"A:migration":"A:land_reform","valley:charter","",{{"civil-law","A",phasec::P2ClauseKind::political_association_allowed,1}}};
            c.p2_submit_bill(bill,day);c.p2_approve_bill(bill.id,{});
            c.p2_promulgate_bill(bill.id,"HEAD",day);
        });
        w.advance_day(enact);
        phasegh::World::Plan test;
        test[9].push_back([=,&neutral](phasegh::Stage& st){
            const auto& c=st.phase_c();
            check(c.p2_amendment_active("amendment_vertically_integrated_agriculture")==(mode==1||mode==3),"fixture not active");
            check(c.p2_selected_law("A","land_reform")=="commercialized_agriculture","fixture parent");
            const auto& base=*c.national_economy();
            auto law=phasegh::domestic_rules(c,base,st.phase_d().state(),false);
            law.mechanized=true;
            for(int category:{ag::ranch,ag::plantation,ag::mill,ag::farm}){
                auto n=base;auto b=c.people();
                n.investment={0,category,n.states[0].sites[category].owner,0};
                n.public_work={1,category,ag::state,0};
                n.pool=100000;
                const auto before=n;const auto people=b;
                ag::day(n,b,law,260000);
                check(n.investment.site==category&&n.public_work.site==category,"fixture project commissioned or lost");
                check(n.private_paid>0&&n.capacity>=20,"fixture paid work too small");
                const auto private_work=n.capacity*n.private_paid/(n.private_paid+n.flow.construction_paid);
                const auto factor=mode==1&&category==ag::farm?105:100;
                const auto want=private_work*factor/100;
                const auto public_want=(n.capacity-private_work)*factor/100;
                check(n.public_work.progress==public_want,"agriculture public construction efficiency omitted");
                std::vector<ag::Q> signature{n.capacity,n.private_paid,n.flow.construction_paid,n.money(),n.pool};
                for(const auto& r:n.states)for(const auto& m:r.market)signature.push_back(m.taken);
                if(mode==0)neutral[category]=signature;
                else check(signature==neutral.at(category),"construction modifier changed actual paid costs, materials, cash or capacity");
                std::cerr<<"mode "<<mode<<" sector "<<category<<" actual "<<n.investment.progress<<" expected "<<want<<" work "<<n.capacity<<" paid "<<n.private_paid<<std::endl;
                check(n.investment.progress==want,"agriculture construction efficiency omitted");
                if(category==ag::farm){
                    auto edge=before;auto edge_people=people;
                    check(edge.states[0].remaining(category)>0&&edge.states[1].remaining(category)>0,
                          "fixture farm has no room to commission");
                    edge.investment.progress=ag::work_required-private_work-1;
                    edge.public_work.progress=ag::work_required-(n.capacity-private_work)-1;
                    const auto private_levels=edge.states[0].sites[category].levels;
                    const auto public_levels=edge.states[1].sites[category].levels;
                    ag::day(edge,edge_people,law,260000);
                    const auto completed=mode==1?1:0;
                    check(edge.states[0].sites[category].levels==private_levels+completed&&
                          edge.states[1].sites[category].levels==public_levels+completed&&
                          (completed?(edge.investment.site==-1&&edge.public_work.site==-1):
                             (edge.investment.progress==ag::work_required-1&&
                              edge.public_work.progress==ag::work_required-1)),
                          "agriculture completion threshold or commissioning accounting wrong");
                }
            }
        });
        w.advance_day(test);
    }
}

static void check_aggregate_road_maintenance_paid_construction(){
    namespace ag=vic25::aggregate;
    auto w=ag::start();
    const auto day=w.day_index();phasegh::World::Plan schedule;
    schedule[9].push_back([day](phasegh::Stage& st){
        st.phase_c().p1_schedule_mandate({"road-test","A","VALLEY","valley:charter",
            phasec::P1MandateKind::decree_road_maintenance},"HEAD",day);
    });
    w.advance_day(schedule);w.advance_day();
    for(bool ended:{false,true}){
        if(ended){
            const auto d=w.day_index();phasegh::World::Plan end;
            end[9].push_back([d](phasegh::Stage& st){
                st.phase_c().p1_schedule_mandate_termination("A","road-test","HEAD",d);
            });
            w.advance_day(end);w.advance_day();
        }
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            const auto& c=st.phase_c();const auto& base=*c.national_economy();
            auto law=phasegh::domestic_rules(c,base,st.phase_d().state(),false);
            law.mechanized=true;
            for(int k=0;k<2;++k){
                const auto ppm=c.p1_local_decree_ppm("A",ag::regions[k],"state_construction_mult");
                check(ppm==(ended||k?0:100000),"road decree fixture lacks actual scoped authority");
                for(bool delivered:{false,true}){
                    auto n=base;auto b=c.people();auto& r=n.states[k];
                    for(auto& m:r.market)m={};
                    for(auto& f:r.sites)f.produced=0;
                    n.capacity=0;n.private_paid=0;n.flow={};n.pool=0;
                    ag::Book book;
                    book.needs.resize(r.pop.size());book.next_cost.resize(r.pop.size());
                    book.builders=32;book.private_budget=1600;
                    book.works[ag::steel]=10;book.works[ag::tools]=5;
                    auto& steel=r.market[ag::steel];steel.price=20;steel.buy=10;steel.taken=delivered?10:0;
                    auto& tools=r.market[ag::tools];tools.price=33;tools.buy=5;tools.taken=delivered?5:0;
                    ag::Q treasury=0;ag::Observation ob;
                    ag::settle(n,b,book,k,law,treasury,ob);
                    const auto expected=(delivered?64:0)*(1000000+law.construction_bonus)/1000000*
                        (1000000+ppm)/1000000;
                    check(n.capacity==expected,"active local road decree did not change paid construction work");
                    check(n.private_paid==(delivered?1325:960)&&
                          n.private_paid+n.pool==1600&&!n.flow.construction_paid&&!treasury,
                          "road decree changed material expenditure or escrow");
                    std::cerr<<"road decree ended "<<ended<<" region "<<k<<" delivered "<<delivered
                             <<" actual "<<n.capacity<<" expected "<<expected<<" paid "<<n.private_paid<<"\n";
                }
            }
        });w.advance_day(plan);
    }
}

static void check_aggregate_sector_payroll_tax(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        std::cerr<<"sector payroll trial begin "<<member<<std::endl;
        ag::Opening opening;opening.economic_system="extraction_economy";
        auto seed=ag::start(opening);auto engine=seed.engine();
        auto& core=engine.seed_geography().seed_core().seed_core();
        core.seed_interest_group("AUDIT-INDUSTRY");
        core.p3_seed_group({"A","AUDIT-INDUSTRY","","economic_system",
            "laissez_faire",phasec::P3GroupType::industrialists});
        core.p3_set_ideologies("A","AUDIT-INDUSTRY",{"laissez_faire"});
        core.seed_interest_group("AUDIT-ESTATES");
        core.p3_seed_group({"A","AUDIT-ESTATES","","land_reform",
            "serfdom",phasec::P3GroupType::landowners});
        core.p3_set_ideologies("A","AUDIT-ESTATES",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        promulgate_service_law(w,"trade_policy","isolationism");w.advance_day();
        phasegh::World::Plan join;
        join[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id){
                if(ag::factory(p.site)||p.site==ag::owners)
                    c.join_interest_group(p.id,"AUDIT-INDUSTRY",c.people().slice(p.id).count);
                else if(p.site==ag::farm||p.site==ag::ranch||p.site==ag::plantation)
                    c.join_interest_group(p.id,"AUDIT-ESTATES",c.people().slice(p.id).count);
            }
        });w.advance_day(join);
        phasegh::World::Plan verify;
        verify[9].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();const auto& base=*c.national_economy();
            const auto industry=c.p3_trait_modifier_ppm("A","building_group_bg_manufacturing_tax_mult");
            const auto farm=c.p3_trait_modifier_ppm("A","building_group_bg_agriculture_tax_mult");
            const auto ranch=c.p3_trait_modifier_ppm("A","building_group_bg_ranching_tax_mult");
            const auto plantation=c.p3_trait_modifier_ppm("A","building_group_bg_plantations_tax_mult");
            const auto expected_trait=member?-100000:0;
            check(industry==expected_trait&&farm==expected_trait&&ranch==expected_trait&&
                  plantation==expected_trait,"sector payroll tax fixture lacks active trait");
            const auto law=phasegh::domestic_rules(c,base,stage.phase_d().state(),false);
            int covered=0,others=0;
            for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
                auto n=base;auto b=c.people();auto& r=n.states[k];
                auto& firm=n.firms[r.sites[i].owner];const auto gross=ag::payroll(r,b,i);
                if(!gross||gross>firm.cash)continue;
                const bool scoped=ag::factory(i)||i==ag::farm||i==ag::ranch||i==ag::plantation;
                const auto rate=law.wage_tax*(1000000+(scoped?expected_trait:0))/1000000;
                const auto expected=ag::collect(gross,rate,r.collection),before=n.money();
                ag::Fiscal fiscal;
                firm.cash-=gross;ag::wages(r,b,i,gross,law,fiscal);
                check(fiscal.wages_tax==expected&&n.money()+fiscal.wages_tax==before,
                      "sector payroll withholding incorrect or nonconserving");
                if(scoped)++covered;else ++others;
                std::cerr<<"sector wages "<<member<<" region "<<k<<" site "<<ag::names[i]
                         <<" actual "<<fiscal.wages_tax<<" expected "<<expected<<"\n";
            }
            check(covered&&others,"sector wage test failed to pay scoped and control workers");
            // Feed the actual projected farm adjustment into the already
            // validated covered-worker fixture, and compare paid welfare.
            std::cerr<<"sector welfare fixture begin "<<member<<" covered "<<covered<<" controls "<<others<<std::endl;
            society_test::Fixture f;
            auto& r=f.n.states[0];const auto id=f.seed(0,ag::farm,10,false);
            std::cerr<<"sector welfare seeded "<<member<<" id "<<id<<std::endl;
            for(auto& p:r.pop)if(p.id==id)p.pay=20;
            f.b.hire(id,10,std::string(ag::regions[0])+":"+ag::names[ag::farm],
                     ag::occupation(ag::farm,0),30*20,{});
            std::cerr<<"sector welfare hired "<<member<<std::endl;
            f.law.welfare=3;f.law.wage_tax=200000;r.relief=5;
            f.law.wage_tax_sector_ppm[ag::farm]=law.wage_tax_sector_ppm[ag::farm];
            const ag::Q expected_rate=ag::Q{200000}*(1000000+expected_trait)/1000000;
            const auto net=200-ag::collect(200,expected_rate,r.collection);
            const auto expected_support=ag::wage_support_claim(10,5,net);
            const auto forecast=ag::anticipated_welfare(f.n,f.b,0,f.law);
            std::cerr<<"sector welfare forecast "<<member<<" actual "<<forecast<<" expected "<<expected_support<<" net "<<net<<std::endl;
            ag::wages(r,f.b,ag::farm,200,f.law,f.n.flow);
            std::cerr<<"sector welfare wages paid "<<member<<" tax "<<f.n.flow.wages_tax<<std::endl;
            ag::Q treasury=1000;ag::Book book;
            ag::services(f.n,f.b,book,0,f.law,treasury);
            std::cerr<<"sector welfare settled "<<member<<" actual "<<f.n.flow.welfare<<" forecast "<<forecast<<" treasury "<<treasury<<std::endl;
            check(forecast==expected_support&&f.n.flow.welfare==forecast&&treasury==1000-forecast,
                  "sector payroll modifier not reflected in actual eligible welfare forecast");
        });w.advance_day(verify);
        std::cerr<<"sector payroll trial complete "<<member<<std::endl;
    }
}

static void check_aggregate_corporatized_sol_reactions(){
    namespace ag=vic25::aggregate;
    for(bool active:{false,true}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& d=engine.seed_geography().seed_core();auto& c0=d.seed_core();
        d.seed_technology({"corporatism",{},false});
        d.seed_knowledge("A","corporatism",phased::KnowledgeLevel::usable);
        if(active)c0.p2_seed_base({"A:labour_associations","A","labour_associations",
            "national","law_corporatized_unions","valley:charter"});
        auto world=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        int gains=0,losses=0,unchanged=0;
        for(int day=0;day<90;++day){
            const auto& opening=world.engine().base().core().core();
            const auto prior=opening.p3_attitudes();
            // Compare the same actual population cohort. Recruitment can
            // merge or split IDs and demographic close is after Stage9.
            std::map<phaseb::Id,std::pair<ag::Q,int>> before;
            for(const auto& r:opening.national_economy()->states)for(const auto& p:r.pop)
                if(p.id)before.emplace(p.id,std::pair{opening.people().slice(p.id).count,p.site});
            phasegh::World::Plan inspect;
            inspect[9].push_back([&](phasegh::Stage& stage){
            const auto& c=stage.phase_c();
            const auto& n=*c.national_economy();
            const ag::Q shock=active?4600:4000;
            check(c.p2_modifier_ppm("A","state_radicals_and_loyalists_from_sol_change_mult")==
                  (active?150000:0),"actual lawful SoL reaction modifier");
            for(int k=0;k<2;++k)for(const auto& p:n.states[k].pop){
                if(!p.id||!prior.contains(p.id)||!c.p3_attitudes().contains(p.id))continue;
                const auto& old=prior.at(p.id);const auto& now=c.p3_attitudes().at(p.id);
                const auto count=c.people().slice(p.id).count;
                if(!before.contains(p.id)||before.at(p.id)!=std::pair{count,p.site})continue;
                const auto employed=c.people().employed(p.id);
                const auto& ec=c.people().economic(c.people().slice(p.id).key.economic);
                const auto unemployment=(ec.labor_class=="employee"||ec.labor_class=="worker")?
                    c.people().unemployed_in_slice(p.id):0;
                const auto unmet=std::min(count,std::max<phaseb::People>(0,c.food_grievance(ag::regions[k])));
                const auto scarcity=unmet*1000000/count;
                const auto deprivation=(100-ag::ratio(p.spent,p.needs))*10000;
                const ag::Q pressure=unemployment*1000000/count/400+
                    std::max<ag::Q>(scarcity,deprivation)/250;
                const auto change=p.standard-p.previous_standard;
                const auto adjusted=change<0?std::max(pressure,-change*shock):pressure;
                const auto relief=(employed>0?900:250)+(scarcity==0&&deprivation==0?200:0);
                const auto radical=std::clamp<ag::Q>(old.radical_ppm+adjusted-relief,0,1000000);
                const auto loyalty=change>0&&adjusted==0?change*shock:adjusted>0?
                    -adjusted/2:(employed>0?500:100);
                const auto loyal=std::clamp<ag::Q>(old.loyal_ppm+loyalty,0,1000000-radical);
                if(change>0&&pressure==0&&loyal>old.loyal_ppm)++gains;
                else if(change<0&&pressure<4000&&radical>old.radical_ppm)++losses;
                else if(!change)++unchanged;
                else continue;
                check(now.radical_ppm==radical&&now.loyal_ppm==loyal,
                      "statutory response changed realized living-standard or unrelated hardship reaction");
            }
            });world.advance_day(inspect);
        }
        check(gains&&losses&&unchanged,"fixture requires actual rise, fall and stable standard");
    }
}

static void check_aggregate_tax_collection_amendment(){
 namespace ag=vic25::aggregate;
 auto seed=ag::start();seed.advance_day();
 for(int mode:{0,1,2}){
  auto w=seed;
  if(mode){
   const auto today=w.day_index();phasegh::World::Plan enact;
   enact[9].push_back([today,mode](phasegh::Stage& st){
    auto& c=st.phase_c();phasec::P2Bill bill;
    bill.id="collection-cut-audit";bill.country="A";bill.proposer="HEAD";
    bill.legal_basis="valley:charter";bill.effective_day=today+(mode==2?2:1);
    bill.action=phasec::P2BillAction::attach_amendment;
    bill.proposed_amendment={"amendment_short_term_tax_cuts","A:taxation","valley:charter","",
     {{"civil-law","A",phasec::P2ClauseKind::political_association_allowed,1}}};
    c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
    c.p2_promulgate_bill(bill.id,"HEAD",today);
   });w.advance_day(enact);
  }else w.advance_day();
  phasegh::World::Plan test;test[9].push_back([&](phasegh::Stage& st){
   auto&c=st.phase_c();if(c.p2_amendment_active("amendment_short_term_tax_cuts")!=(mode==1))throw std::runtime_error("fixture timing");
   if(c.p2_selected_law("A","taxation")!="proportional_taxation" ||
      phasec::p2_catalog_raw_modifier("amendment_short_term_tax_cuts","state_tax_collection_mult")!=-0.1)
     throw std::runtime_error("statutory rate");
   const auto&base=*c.national_economy();auto law=phasegh::domestic_rules(c,base,st.phase_d().state(),false);
   int paid=0,distinct=0;
   for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
    auto n=base;auto b=c.people();auto&r=n.states[k];auto&firm=n.firms[r.sites[i].owner];
    auto gross=ag::payroll(r,b,i);if(!gross||gross>firm.cash)continue;
    auto original=ag::collect(gross,ag::sector_wage_tax(law,i),r.collection);
    auto expected=(gross*ag::sector_wage_tax(law,i)/1000000)*r.collection*(mode==1?90:100)/10000;
    if(original!=expected)++distinct;
    ag::Fiscal fiscal;const auto money=n.money();firm.cash-=gross;ag::wages(r,b,i,gross,law,fiscal);
    std::cerr<<"tax collection mode "<<mode<<" region "<<k<<" site "<<ag::names[i]<<" gross "<<gross<<" collection "<<r.collection<<" actual "<<fiscal.wages_tax<<" expected "<<expected<<std::endl;
    check(fiscal.wages_tax==expected,"effective collection omitted actual payroll tax");
    if(n.money()+fiscal.wages_tax!=money)throw std::runtime_error("cash");
    ++paid;
   }
   if(paid<4||(mode==1&&distinct<2))throw std::runtime_error("fixture lacks actual funded material taxes");
   const auto factor=mode==1?90:100;
   check(law.tax_collection_ppm==(mode==1?-100000:0),
         "actual national amendment was not qualified");
   // Reuse the active statutory value in real payment fixtures so
   // affordable consumption, fiscal settlement, welfare, and direct
   // claims cannot diverge from paid payroll.
   {
    society_test::Fixture f;
    auto& r=f.n.states[0];const auto buyer=f.seed(0,ag::seekers,10,false);
    auto it=std::find_if(r.pop.begin(),r.pop.end(),[buyer](const auto& p){return p.id==buyer;});
    const auto initial=it->cash;ag::Book book;
    book.needs.resize(r.pop.size());book.next_cost.resize(r.pop.size());
    book.needs[static_cast<std::size_t>(it-r.pop.begin())][ag::food]=10;
    book.inputs[ag::bakery][ag::food]=10;
    book.civil[ag::food]=book.civil_requested[ag::food]=10;
    r.market[ag::food].price=10;r.market[ag::food].buy=30;r.market[ag::food].taken=15;
    r.collection=100;f.law.taxable[ag::food]=true;f.law.goods_tax=250000;
    f.law.tax_collection_ppm=law.tax_collection_ppm;
    check(ag::household_price_weight(r,f.law,ag::food)==
          10*(1000000+250000*factor/100),"taxed substitution price ignored effective collection");
    ag::Q treasury=1000;ag::Observation today;
    ag::settle(f.n,f.b,book,0,f.law,treasury,today);
    const auto tax=12*factor/100;
    check(f.n.flow.consumption==tax&&it->spent==50+tax&&it->cash==initial-50-tax&&
          r.sites[ag::bakery].cost==50&&f.n.flow.procurement==50,
          "consumption collection applied to nonhousehold or unpaid goods");
   }
   {
    society_test::Fixture f;auto& r=f.n.states[0];f.seed(0,ag::farm,1000,false);
    r.collection=100;f.law.capitation=100;f.law.land_tax=200;
    f.law.tax_collection_ppm=law.tax_collection_ppm;
    ag::Book book;const auto initial=f.n.money();
    ag::consume(f.n,f.b,book,0,f.law);
    check(f.n.flow.poll==factor&&f.n.flow.land==2*factor&&
          f.n.money()+f.n.flow.poll+f.n.flow.land==initial,
          "actual direct tax payment missed national collection");
   }
   {
    society_test::Fixture f;auto& r=f.n.states[0];const auto id=f.seed(0,ag::farm,10,false);
    for(auto& p:r.pop)if(p.id==id)p.pay=20;
    f.b.hire(id,10,std::string(ag::regions[0])+":"+ag::names[ag::farm],
             ag::occupation(ag::farm,0),600,{});
    r.collection=100;r.relief=5;f.law.welfare=3;f.law.wage_tax=200000;
    f.law.tax_collection_ppm=law.tax_collection_ppm;
    const auto net=200-40*factor/100;
    const auto forecast=ag::anticipated_welfare(f.n,f.b,0,f.law);
    ag::wages(r,f.b,ag::farm,200,f.law,f.n.flow);
    ag::Q treasury=1000;ag::Book book;ag::services(f.n,f.b,book,0,f.law,treasury);
    check(forecast==ag::wage_support_claim(10,5,net)&&f.n.flow.welfare==forecast&&
          treasury==1000-forecast,"welfare forecast missed paid tax collection");
   }
   {
    society_test::Fixture f;f.seed(0,ag::owners,10,false);f.seed(1,ag::owners,10,false);
    for(auto& r:f.n.states)r.collection=100;
    f.n.days=6;f.n.pool=16000;f.n.subsidy=0;
    auto& firm=f.n.firms[ag::industrial];firm.active=true;
    firm.cash=10000;firm.retained=10000;firm.public_pct=0;firm.parent_pct=0;firm.worker_pct=0;
    f.law.dividend_tax=200000;f.law.tax_collection_ppm=law.tax_collection_ppm;
    ag::Q treasury=0;const auto before=f.n.money();
    ag::companies_close(f.n,f.b,f.law,treasury);
    check(firm.dividend==10000&&f.n.flow.dividend_tax==20*factor&&
          f.n.money()+f.n.flow.dividend_tax+treasury==before,
          "actual private dividend payment missed statutory collection");
   }
  });w.advance_day(test);
 }
}

static void check_aggregate_devout_school_trait(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& d=engine.seed_geography().seed_core();auto& core=d.seed_core();
        d.seed_technology({"academia",{},false});
        d.seed_knowledge("A","academia",phased::KnowledgeLevel::usable);
        core.seed_interest_group("AUDIT-DEVOUT");
        core.p3_seed_group({"A","AUDIT-DEVOUT","","church_and_state",
            "state_religion",phasec::P3GroupType::devout});
        core.p3_set_ideologies("A","AUDIT-DEVOUT",{"moralist"});
        auto world=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        promulgate_service_law(world,"church_and_state","total_separation");
        world.advance_day();
        phasegh::World::Plan join;
        join[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&c.people().economic(c.people().slice(p.id).key.economic).profession=="peasant")
                    c.join_interest_group(p.id,"AUDIT-DEVOUT",c.people().slice(p.id).count);
        });world.advance_day(join);
        for(int mode:{0,1,2}){
            auto w=world;
            if(mode==1){
                promulgate_service_law(w,"education_system","private_schools");w.advance_day();
                promulgate_service_law(w,"education_system","terakoya");w.advance_day();
            }else if(mode==2){
                promulgate_service_law(w,"education_system","no_schools");w.advance_day();
            }
            phasegh::World::Plan verify;
            verify[9].push_back([&](phasegh::Stage& stage){
                const auto& c=stage.phase_c();const auto& base=*c.national_economy();
                const auto group=c.p3_group_view("A","AUDIT-DEVOUT");
                const auto trait=c.p3_trait_modifier_ppm("A","state_education_access_add");
                const auto policy=c.p2_selected_law("A","education_system");
                check(group.approval<=35&&((group.members>0)==member)&&trait==(member?-100000:0),
                      "devout school fixture lacks active trait");
                check(policy==(mode==1?"terakoya":mode==2?"no_schools":"public_schools"),
                    "devout school fixture lacks enacted school law");
                const auto law=phasegh::domestic_rules(c,base,stage.phase_d().state(),true);
                const ag::Q direct=(mode==1?250000:0)+trait;
                for(int k=0;k<2;++k){
                    check(law.direct_school_access_ppm[k]==direct,"flat schooling trait omitted or duplicated");
                    for(bool delivered:{false,true}){
                        auto n=base;auto b=c.people();auto& r=n.states[k];
                        if(!delivered)r.education=0;
                        if(delivered&&mode==0)check(r.education>0,"paid school fixture absent");
                        std::map<phaseb::Id,ag::Q> expected;
                        for(const auto& p:r.pop)if(p.id&&p.site==ag::dependents){
                            const auto service=r.education?law.education[k]+law.wealth_school_access_ppm[k]*p.standard:0;
                            expected[p.id]=(p.education_credit+std::max<ag::Q>(0,service+direct))%1000000;
                        }
                        check(!expected.empty(),"devout school fixture lacks dependent cells");
                        const auto money=n.money();ag::population_close(n,b,law);
                        int found=0;
                        for(const auto& p:n.states[k].pop)if(expected.contains(p.id)){
                            ++found;check(p.education_credit==expected.at(p.id),"actual education credit omitted devout trait");
                        }
                        check(found==static_cast<int>(expected.size())&&n.money()==money,"school trait changed cohorts or cash");
                        std::cerr<<"devout school member "<<member<<" mode "<<mode<<" region "<<k
                                 <<" delivered "<<delivered<<" direct "<<direct<<" matched "<<found<<"\n";
                    }
                }
            });w.advance_day(verify);
        }
    }
}

static void check_aggregate_union_work_to_rule(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        ag::Opening opening;
        opening.economic_system="extraction_economy";
        opening.taxation="per_capita_based_taxation";
        opening.welfare="no_social_security";
        auto seed=ag::start(opening);auto engine=seed.engine();
        auto& core=engine.seed_geography().seed_core().seed_core();
        core.seed_interest_group("AUDIT-UNIONS");
        core.p3_seed_group({"A","AUDIT-UNIONS","","economic_system",
            "cooperative_ownership",phasec::P3GroupType::trade_unions});
        core.p3_set_ideologies("A","AUDIT-UNIONS",{"proletarian"});
        auto world=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        const auto enacted=world.day_index();phasegh::World::Plan health;
        health[9].push_back([enacted](phasegh::Stage& stage){
            auto& c=stage.phase_c();phasec::P2Bill bill;
            bill.id="work-to-rule-health";bill.country="A";bill.proposer="HEAD";
            bill.legal_basis="valley:charter";bill.effective_day=enacted+1;
            bill.proposed_base={"work-to-rule-health-statute","A",
                "health_system","national","no_health_system","valley:charter"};
            c.p2_submit_bill(bill,enacted);c.p2_approve_bill(bill.id,{});
            c.p2_promulgate_bill(bill.id,"HEAD",enacted);
        });world.advance_day(health);world.advance_day();
        const auto today=world.day_index();phasegh::World::Plan organize;
        organize[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&ag::factory(p.site))
                    c.join_interest_group(p.id,"AUDIT-UNIONS",c.people().slice(p.id).count);
            c.p1_schedule_mandate({"road-test","A","VALLEY","valley:charter",
                phasec::P1MandateKind::decree_road_maintenance},"HEAD",today);
        });world.advance_day(organize);world.advance_day();
        phasegh::World::Plan verify;
        verify[9].push_back([&](phasegh::Stage& stage){
            auto& c=stage.phase_c();const auto& base=*c.national_economy();
            const auto group=c.p3_group_view("A","AUDIT-UNIONS");
            const auto trait=c.p3_trait_modifier_ppm("A","state_construction_mult");
            check(group.approval<=35&&((group.members>0)==member)&&
                  trait==(member?-100000:0),"work to rule fixture inactive");
            auto law=phasegh::domestic_rules(c,base,stage.phase_d().state(),false);
            law.mechanized=true;
            for(int k=0;k<2;++k){
                const auto decree=c.p1_local_decree_ppm("A",ag::regions[k],"state_construction_mult");
                check(decree==(k?0:100000),"road decree fixture inactive");
                for(bool delivered:{false,true}){
                    auto n=base;auto b=c.people();auto& r=n.states[k];
                    for(auto& m:r.market)m={};
                    for(auto& site:r.sites)site.produced=0;
                    n.capacity=0;n.private_paid=0;n.flow={};n.pool=0;
                    ag::Book book;book.needs.resize(r.pop.size());
                    book.next_cost.resize(r.pop.size());book.builders=32;
                    book.private_budget=1600;book.works[ag::steel]=10;book.works[ag::tools]=5;
                    auto& steel=r.market[ag::steel];steel.price=20;steel.buy=10;steel.taken=delivered?10:0;
                    auto& tools=r.market[ag::tools];tools.price=33;tools.buy=5;tools.taken=delivered?5:0;
                    ag::Q treasury=0;ag::Observation ob;ag::settle(n,b,book,k,law,treasury,ob);
                    const auto expected=(delivered?64:0)*(1000000+law.construction_bonus)/1000000*
                        (1000000+trait+decree)/1000000;
                    check(n.capacity==expected,"work to rule not applied to actual paid construction");
                    check(n.private_paid==(delivered?1325:960)&&n.private_paid+n.pool==1600&&
                          !n.flow.construction_paid&&!treasury,"work to rule changed paid materials or escrow");
                    std::cerr<<"work to rule member "<<member<<" region "<<k
                             <<" delivered "<<delivered<<" work "<<n.capacity
                             <<" expected "<<expected<<" paid "<<n.private_paid<<"\n";
                }
            }
        });world.advance_day(verify);
    }
}

static void check_qualification_modifiers(){
    namespace ag=vic25::aggregate;
    for(int mode:{0,1,2,3,4,5}){
        const bool guild=mode==1||mode==3;
        auto w=ag::start();w.advance_day();
        if(guild){
            const auto today=w.day_index();phasegh::World::Plan plan;
            plan[9].push_back([=](phasegh::Stage& st){
                auto& state=st.phase_c();phasec::P2Bill bill;
                bill.id="qualification-guild";bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+1;
                bill.proposed_base={"qualification-guild-base","A","labour_associations","national","guild_system",bill.legal_basis};
                state.p2_submit_bill(bill,today);state.p2_approve_bill(bill.id,{});
                state.p2_promulgate_bill(bill.id,"HEAD",today);
            });w.advance_day(plan);w.advance_day();
        }
        if(mode>=2){
            const auto today=w.day_index();phasegh::World::Plan plan;
            plan[9].push_back([=](phasegh::Stage& st){
                st.phase_c().p1_schedule_mandate({"qualification-mobility","A","VALLEY","valley:charter",
                    phasec::P1MandateKind::decree_promote_social_mobility},"HEAD",today);
            });w.advance_day(plan);
            if(mode!=4)w.advance_day();
            if(mode==5){
                const auto end=w.day_index();phasegh::World::Plan stop;
                stop[9].push_back([=](phasegh::Stage& st){
                    st.phase_c().p1_schedule_mandate_termination("A","qualification-mobility","HEAD",end);
                });w.advance_day(stop);w.advance_day();
            }
        }
        const auto& d=w.engine().base().core();const auto& c=d.core();
        const bool decree=mode==2||mode==3;
        check((c.p2_selected_law("A","labour_associations")=="guild_system")==guild,"guild fixture law timing");
        check(c.p1_local_decree_ppm("A","VALLEY","state_pop_qualifications_mult")==(decree?250000:0)&&
              c.p1_local_decree_ppm("A","PORT","state_pop_qualifications_mult")==0,"decree scope/timing");
        check(phasec::p2_catalog_raw_modifier("law_guild_system","state_pop_qualifications_mult")==-.2,"source rate");
        auto rules=phasegh::domestic_rules(c,*c.national_economy(),d.state(),true);
        for(int k:{0,1})for(int workers:{0,6,12}){
            society_test::Fixture f;
            f.law=rules;f.law.participation=100;f.law.migration={false,false};
            const auto id=f.seed(k,ag::office,12,false);
            f.law.anchors[id]=12;
            auto initial_ed=ag::qualifications(f.b,id);initial_ed.occupational_skill=14;
            f.b.group_education(id,initial_ed);
            check(!ag::qualified(ag::qualifications(f.b,id),ag::mill,2),"engineer threshold fixture");
            auto& r=f.n.states[k];auto& p=r.pop[ag::office];
            p.practice=5000000;
            if(workers)f.b.hire(id,workers,std::string(ag::regions[k])+":office","bureaucrat",960,{});
            const auto before=f.n.money();
            const auto expected=5000000+(1000000-(guild?200000:0)+(decree&&!k?250000:0))*workers/12;
            ag::population_close(f.n,f.b,f.law);
            check(f.b.has_slice(id)&&f.b.slice(id).count==12&&f.b.employed(id)==workers,"employment/population changed");
            const auto& now=r.pop[ag::office];
            const auto ed=ag::qualifications(f.b,id);
            std::cerr<<"qualification mode "<<mode<<" region "<<k<<" workers "<<workers<<" skill "<<int(ed.occupational_skill)
                     <<" credit "<<now.practice<<" expected "<<14+expected/6000000<<"/"<<expected%6000000<<std::endl;
            check(ed.occupational_skill==14+expected/6000000&&now.practice==expected%6000000,"qualification practice modifier absent");
            check(ag::qualified(ed,ag::mill,2)==(expected>=6000000),"qualification credit does not determine actual skilled-job eligibility");
            check(ed.literacy==50&&f.n.money()==before&&f.b.validate(),"qualification changed schooling, cash or canonical records");
        }
    }
}

static void check_aggregate_local_mobility_decree(){
    namespace ag=vic25::aggregate;
    for(int mode:{0,1,2}){
    auto w=ag::start();
    const auto today=w.day_index();
    phasegh::World::Plan schedule;
    schedule[9].push_back([today](phasegh::Stage& stage){
        auto& c=stage.phase_c();
        std::cerr<<"authority before "<<c.p1_authority_capacity("A").balance<<"\n";
        c.p1_schedule_mandate({"mobility-test","A","VALLEY","valley:charter",
                phasec::P1MandateKind::decree_promote_social_mobility},"HEAD",today);
    });
    w.advance_day(schedule);w.advance_day();
    if(mode==1){
        const auto when=w.day_index();
        phasegh::World::Plan end;
        end[9].push_back([when](phasegh::Stage& stage){
            stage.phase_c().p1_schedule_mandate_termination("A","mobility-test","HEAD",when);
        });
        w.advance_day(end);w.advance_day();
    }
    if(mode==2){promulgate_service_law(w,"education_system","no_schools");w.advance_day();}
    const auto cash=w.engine().base().core().core().cash("A")+w.engine().base().core().core().cash("SECTOR");
    while(w.date().day<daily::days_in_month(w.date().year,w.date().month))w.advance_day();
    std::array<ag::Q,2> expected{},peasants{};std::array<int,2> cells{},pcells{};
    phasegh::World::Plan plan;
    plan[10].push_back([&](phasegh::Stage& stage){
        const auto& c=stage.phase_c();const auto& n=*c.national_economy();
        const auto rules=phasegh::domestic_rules(c,n,stage.phase_d().state(),true);
        check(c.p1_local_decree_ppm("A","VALLEY","state_education_access_add")== (mode==1?0:250000) &&
              c.p1_local_decree_ppm("A","PORT","state_education_access_add")==0,
              "fixture lacks active scoped decree");
        for(int k=0;k<2;++k)for(const auto& p:n.states[k].pop)if(p.id&&p.site==ag::dependents){
            ++cells[k];
            expected[k]+=p.education_credit+(n.states[k].education?rules.education[k]:0)+(k||mode?0:250000);
        }
        for(int k=0;k<2;++k)for(const auto& p:n.states[k].pop)if(p.id&&c.people().economic(c.people().slice(p.id).key.economic).profession=="peasant"){
            ++pcells[k];peasants[k]+=p.education_credit+(k||mode?0:250000);
        }
    });
    w.advance_day(plan);
    const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
    for(int k=0;k<2;++k){
        ag::Q actual=0;int count=0;
        for(const auto& p:n.states[k].pop)if(p.id&&p.site==ag::dependents){actual+=p.education_credit;++count;}
        std::cerr<<"decree mode "<<mode<<" region "<<k<<" cells "<<cells[k]<<"/"<<count<<" actual "<<actual<<" expected "<<expected[k]<<"\n";
        check(count==cells[k]&&count>0,"fixture dependent count changed");
        check(actual==expected[k],"aggregate ignored active regional education decree");
        ag::Q actual_peasants=0;int pcount=0;
        for(const auto& p:n.states[k].pop)if(p.id&&c.people().economic(c.people().slice(p.id).key.economic).profession=="peasant"){
            actual_peasants+=p.education_credit;++pcount;
        }
        check(pcount==pcells[k]&&pcount>0&&actual_peasants==peasants[k],"aggregate regional decree peasant scope mismatch");
    }
    check(c.cash("A")+c.cash("SECTOR")==cash&&c.people().population()==n.population_at_start+n.births-n.deaths,"regional education decree changed cash or population");
    }
}

static void check_aggregate_private_school_wealth(){
    namespace ag=vic25::aggregate;
    for(int mode:{0,1,2}){
    auto seed=ag::start();
    auto engine=seed.engine();
    auto& d=engine.seed_geography().seed_core();
    d.seed_technology({"academia",{},false});
    d.seed_knowledge("A","academia",phased::KnowledgeLevel::usable);
    if(mode==1)d.seed_core().p1_set_incorporation("PORT",false);
    auto base=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
    auto w=base;
    promulgate_service_law(w,"education_system",mode==2?"no_schools":"private_schools");
    w.advance_day();
    while(w.date().day<daily::days_in_month(w.date().year,w.date().month))w.advance_day();
    std::array<ag::Q,2> expected{};std::array<int,2> cells{};
    phasegh::World::Plan plan;
    plan[10].push_back([&](phasegh::Stage& stage){
        const auto& c=stage.phase_c();const auto& n=*c.national_economy();
        const auto rules=phasegh::domestic_rules(c,n,stage.phase_d().state(),true);
        check(c.p2_selected_law("A","education_system")==std::string(mode==2?"no_schools":"private_schools"),"fixture lacks enacted private schools");
        for(int k=0;k<2;++k){
            const auto rate=c.regional_effect_ppm("A",phasec::P1InstitutionKind::education,"state_education_access_wealth_add",ag::regions[k]);
            std::cerr<<"wealth coefficient "<<k<<" "<<rate<<" paid reach "<<n.states[k].education<<"\n";
            if(mode==2||(mode==1&&k==1))check(rate==0,"school effect bypassed legal/region scope");
            else check(rate>0&&n.states[k].education>0,"fixture has no paid wealth-linked school access");
            for(const auto& p:n.states[k].pop)if(p.id&&p.site==ag::dependents){
                ++cells[k];
                expected[k]+=p.education_credit+(n.states[k].education?rules.education[k]+rate*p.standard:0);
            }
        }
    });
    w.advance_day(plan);
    const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
    for(int k=0;k<2;++k){
        ag::Q actual=0;int count=0;
        for(const auto& p:n.states[k].pop)if(p.id&&p.site==ag::dependents){actual+=p.education_credit;++count;}
        std::cerr<<"private-school region "<<k<<" cells "<<cells[k]<<"/"<<count<<" actual "<<actual<<" expected "<<expected[k]<<"\n";
        check(count==cells[k]&&count>0,"fixture dependent count changed");
        check(actual==expected[k],"aggregate omitted wealth-linked education access");
    }
    }
}

static void check_aggregate_private_health_wealth(){
    namespace ag=vic25::aggregate;
    for(int mode:{0,1,2}){
        auto seed=ag::start();auto engine=seed.engine();auto& d=engine.seed_geography().seed_core();
        d.seed_technology({"pharmaceuticals",{},false});
        d.seed_knowledge("A","pharmaceuticals",phased::KnowledgeLevel::usable);
        if(mode==1)d.seed_core().p1_set_incorporation("PORT",false);
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        const std::string choice=mode==2?"no_health_system":"private_health_insurance";
        promulgate_service_law(w,"health_system",choice);
        w.advance_day();
        while(w.date().day<daily::days_in_month(w.date().year,w.date().month))w.advance_day();
        const auto& before=w.engine().base().core().core();
        const auto deaths=before.national_economy()->deaths;
        const auto cash=before.cash("A")+before.cash("SECTOR");
        ag::Q expected=0,credit=0,without=0,without_credit=0;
        int covered=0;
        phasegh::World::Plan month;
        month[10].push_back([&](phasegh::Stage& s){
            const auto& c=s.phase_c();const auto& n=*c.national_economy();
            const auto rules=phasegh::domestic_rules(c,n,s.phase_d().state(),true);
            check(c.p2_selected_law("A","health_system")==choice,"fixture lacks enacted health law");
            for(int k=0;k<2;++k){
                const auto rate=c.regional_effect_ppm("A",phasec::P1InstitutionKind::healthcare,
                    "state_mortality_wealth_mult",ag::regions[k]);
                std::cerr<<"private-health mode "<<mode<<" region "<<k<<" coefficient "<<rate
                         <<" paid "<<n.states[k].health<<"\n";
                if(mode==2||(mode==1&&k==1)||!n.states[k].health)
                    check(rate==0,"healthcare wealth effect bypassed scope or paid service");
                if(rate<0)++covered;
                for(const auto& p:n.states[k].pop)if(p.id){
                    const auto count=c.people().slice(p.id).count;
                    const auto& profession=c.people().economic(c.people().slice(p.id).key.economic).profession;
                    auto factor=rules.health[k]+rules.flat_national_mortality_ppm;
                    if(auto it=rules.child_labor_mortality_ppm.find(profession);
                       it!=rules.child_labor_mortality_ppm.end())factor+=it->second;
                    const auto full=p.death_credit+count*ag::policy::mortality(p.standard)*
                        std::max<ag::Q>(0,1'000'000+factor+rate*p.standard)/1'000'000;
                    const auto flat=p.death_credit+count*ag::policy::mortality(p.standard)*
                        std::max<ag::Q>(0,1'000'000+factor)/1'000'000;
                    expected+=full/1'000'000;credit+=full%1'000'000;
                    without+=flat/1'000'000;without_credit+=flat%1'000'000;
                }
            }
        });
        w.advance_day(month);
        const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
        ag::Q actual_credit=0;
        for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id)actual_credit+=p.death_credit;
        std::cerr<<"private-health mode "<<mode<<" coverage "<<covered<<" actual "
                 <<n.deaths-deaths<<"/"<<actual_credit<<" expected "<<expected<<"/"<<credit
                 <<" omitted "<<without<<"/"<<without_credit<<"\n";
        if(mode==0)check(covered>0&&(expected!=without||credit!=without_credit),
                         "fixture has no measurable wealth-linked mortality");
        check(n.deaths-deaths==expected&&actual_credit==credit,
              "aggregate omitted wealth-linked private healthcare");
        check(c.cash("A")+c.cash("SECTOR")==cash&&
              c.people().population()==n.population_at_start+n.births-n.deaths,
              "healthcare wealth effect changed cash or population accounting");
    }
}

static void check_aggregate_industrialist_research_trait(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        ag::Opening opening;opening.economic_system="laissez_faire";
        opening.land="commercialized_agriculture";
        auto seed=ag::start(opening);auto engine=seed.engine();
        auto& d=engine.seed_geography().seed_core();auto& c=d.seed_core();
        c.seed_interest_group("AUDIT-INDUSTRIALISTS");
        c.p3_seed_group({"A","AUDIT-INDUSTRIALISTS","","economic_system","laissez_faire",
                        phasec::P3GroupType::industrialists});
        c.p3_set_ideologies("A","AUDIT-INDUSTRIALISTS",{"market_liberal"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        promulgate_service_law(w,"trade_policy","free_trade");
        w.advance_day();
        int completed=0;bool measured=false;
        const auto& initial=w.engine().base().core().core();
        const auto money=initial.cash("A")+initial.cash("SECTOR");
        for(int day=0;day<250&&completed<4;++day){
            ag::Q before=-1,study=-1,rate=0;
            phasegh::World::Plan plan;
            plan[9].push_back([&](phasegh::Stage& s){
                auto& state=s.phase_c();const auto& n=*state.national_economy();
                if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                    if(p.id&&state.people().economic(state.people().slice(p.id).key.economic).profession=="capitalist"){
                        state.join_interest_group(p.id,"AUDIT-INDUSTRIALISTS",state.people().slice(p.id).count);
                    }
                rate=state.p3_trait_modifier_ppm("A","country_production_tech_research_speed_mult");
                const auto view=state.p3_group_view("A","AUDIT-INDUSTRIALISTS");
                check(view.approval>=60&&((view.members>0)==member)&&rate==(member?100000:0),
                      "fixture lacks actual active or inactive industrialist trait");
                before=n.innovation;study=n.study;
            });
            w.advance_day(plan);
            const auto& state=w.engine().base().core().core();const auto& n=*state.national_economy();
            if(n.study>study){
                ++completed;
                const ag::Q expected=study==3?(member?1273:1400):1400;
                if(study==3){
                    std::cerr<<"industrialist research members "<<member<<" evidence "
                             <<before-n.innovation<<" expected "<<expected<<" rate "<<rate<<"\n";
                    measured=true;
                }
                check(n.study==study+1&&before-n.innovation==expected,
                      "production research ignored actual industrialist trait or affected other disciplines");
            }else check(n.innovation==before,"unfinished industrial study lost evidence");
            check(state.cash("A")+state.cash("SECTOR")==money,
                  "industrialist research changed total money");
        }
        check(measured&&completed==4,"fixture failed to complete actual mechanization study");
    }
}

static void check_aggregate_trade_union_paid_yield(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& c0=engine.seed_geography().seed_core().seed_core();
        c0.seed_interest_group("AUDIT-UNIONS");
        c0.p3_seed_group({"A","AUDIT-UNIONS","","economic_system","law_interventionism",
                         phasec::P3GroupType::trade_unions});
        c0.p3_set_ideologies("A","AUDIT-UNIONS",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&ag::factory(p.site))
                    c.join_interest_group(p.id,"AUDIT-UNIONS",c.people().slice(p.id).count);
        });
        w.advance_day(plan);
        const auto& before=w.engine().base().core().core();
        const auto view=before.p3_group_view("A","AUDIT-UNIONS");
        const auto rate=member?100000:0;
        check((view.members>0)==member&&view.approval>=60&&
              before.p3_trait_modifier_ppm("A","building_group_bg_manufacturing_throughput_add")==rate,
              "fixture lacks actual trade-union yield trait");
        std::array<std::array<ag::Q,ag::construction>,2> efficiency{};
        for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i)
            efficiency[k][i]=before.national_economy()->states[k].sites[i].efficiency;
        const auto money=before.cash("A")+before.cash("SECTOR");
        w.advance_day();
        const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
        int paid_manufacturing=0,paid_other=0;
        for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
            const auto& f=n.states[k].sites[i];const auto staff=n.jobs(c.people(),k,i);
            const auto base=ag::output_at(i,f.advanced,staff);
            const auto expected=ag::pct(base*(1000000+(ag::factory(i)?rate:0))/1000000,efficiency[k][i]);
            check(f.produced==expected,"trade-union paid factory output missed trait or leaked outside manufacturing");
            if(staff>0&&f.produced>0)(ag::factory(i)?paid_manufacturing:paid_other)++;
            std::cerr<<"union paid yield member "<<member<<" state "<<k<<" site "<<i<<
                " actual "<<f.produced<<" expected "<<expected<<"\n";
        }
        check(paid_manufacturing>=4&&paid_other>=4,"fixture lacks actual paid production");
        check(c.cash("A")+c.cash("SECTOR")==money&&c.cash("SECTOR")==n.money(),
              "trade-union yield modified cash conservation");
    }
}

static void check_aggregate_treasury_bond_coupon(){
    namespace ag=vic25::aggregate;
    for(bool legal:{false,true})for(bool member:{false,true}){
        ag::Opening opening;opening.economic_system=legal?"laissez_faire":"interventionism";
        auto seed=ag::start(opening);auto engine=seed.engine();
        auto& c0=engine.seed_geography().seed_core().seed_core();
        c0.seed_interest_group("AUDIT-SHOPS");
        c0.p3_seed_group({"A","AUDIT-SHOPS","","economic_system",legal?"law_laissez_faire":"law_interventionism",
                         phasec::P3GroupType::petite_bourgeoisie});
        c0.p3_set_ideologies("A","AUDIT-SHOPS",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        phasegh::World::Plan join;
        join[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&(p.site==ag::trade||p.site==ag::owners))
                    c.join_interest_group(p.id,"AUDIT-SHOPS",c.people().slice(p.id).count);
        });
        w.advance_day(join);
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto view=c.p3_group_view("A","AUDIT-SHOPS");
            const auto ppm=c.p3_trait_modifier_ppm("A","country_loan_interest_rate_mult");
            check(ppm==(member?-100000:0)&&((view.members>0)==member)&&view.approval>=75,
                  "fixture lacks actual active or inactive treasury bond trait");
            check(c.p2_selected_law("A","economic_system")==
                  (legal?"laissez_faire":"interventionism"),"fixture lacks active national law");
            const auto statutory=legal?static_cast<ag::Q>(std::llround(
                phasec::p2_catalog_raw_modifier("law_laissez_faire",
                   "country_loan_interest_rate_mult")*1'000'000.0)):0;
            check(statutory==(legal?-250000:0),"unexpected sovereign law rate");
            auto law=phasegh::domestic_rules(c,*c.national_economy(),st.phase_d().state(),false);
            for(bool outside:{false,true}){
                auto n=*c.national_economy();
                n.domestic=n.external=n.coupon=0;n.crisis=n.defaulted=0;n.days=0;n.flow={};
                n.liquidity=outside?0:100000;n.foreign=100000;
                for(auto& f:n.firms)f.debt=0;
                const ag::Q principal=outside?50000:100000;
                ag::Q treasury=0;const auto before=n.money()+treasury;
                ag::finance(n,treasury,law,principal);
                const ag::Q base=outside?700:300;
                const auto coupon=(base+(outside?200:0))*(1000000+ppm+statutory)/1000000;
                check(n.rate==base&&n.coupon==coupon&&n.debt()==principal&&
                      n.flow.raised==principal&&treasury==principal&&
                      n.money()+treasury==before&&!n.flow.interest,
                      "new actual sovereign coupon omitted trait or changed general interest rate");
                check(outside?n.external==principal:n.domestic==principal,
                      "sovereign trait changed lender identity");
                n.flow={};n.days=1;
                const auto expected=(principal*coupon+3649999)/3650000;
                ag::finance(n,treasury,law,0);
                check(n.flow.interest==expected&&n.coupon==coupon&&
                      n.debt()==principal&&!n.flow.raised&&n.money()+treasury==before,
                      "sovereign interest payment did not follow the real contracted rate");
                std::cerr<<"treasury bonds legal "<<legal<<" member "<<member<<" outside "<<outside
                         <<" coupon "<<coupon<<" interest "<<n.flow.interest<<"\n";
            }
            // An opening historical fixed coupon must not be repriced by
            // the new-tranche trait or alter the original creditors.
            auto n=*c.national_economy();n.domestic=100000;n.external=0;n.coupon=500;
            n.days=1;n.flow={};n.crisis=n.defaulted=0;
            ag::Q treasury=1000;const auto before=n.money()+treasury;
            ag::finance(n,treasury,law,0);
            check(n.coupon==500&&n.flow.interest==14&&n.debt()==100000&&
                  !n.flow.raised&&n.money()+treasury==before,
                  "treasury bond trait retroactively repriced the opening fixed coupon");
        });w.advance_day(plan);
    }
}

static void check_aggregate_flat_sovereign_amendment(){
 namespace ag=vic25::aggregate;
 for(bool legal:{false,true}){
  ag::Opening opening;opening.economic_system=legal?"laissez_faire":"interventionism";
  auto base=ag::start(opening);
  promulgate_service_law(base,"education_system","religious_schools");base.advance_day();
  promulgate_service_law(base,"church_and_state","state_religion");base.advance_day();
  for(int mode:{0,1,2}){
   auto w=base;
   if(mode){
    const auto today=w.day_index();phasegh::World::Plan act;
    act[9].push_back([today,mode](phasegh::Stage& st){
      auto&c=st.phase_c();phasec::P2Bill bill;
      bill.id="flat-bond-amendment";bill.country="A";bill.proposer="HEAD";
      bill.legal_basis="valley:charter";bill.effective_day=today+(mode==2?2:1);
      bill.action=phasec::P2BillAction::attach_amendment;
      bill.proposed_amendment={"amendment_draconian_blasphemy_laws",
        "service-statute:state_religion","valley:charter","",
        {{"civil-law","A",phasec::P2ClauseKind::political_association_allowed,1}}};
      c.p2_submit_bill(bill,today);c.p2_approve_bill(bill.id,{});
      c.p2_promulgate_bill(bill.id,"HEAD",today);
    });w.advance_day(act);
   }else w.advance_day();
   phasegh::World::Plan test;test[9].push_back([&](phasegh::Stage&st){
     auto&c=st.phase_c();if(c.p2_amendment_active("amendment_draconian_blasphemy_laws")!=(mode==1))throw std::runtime_error("fixture timing");
     if(c.p2_selected_law("A","church_and_state")!="state_religion")throw std::runtime_error("fixture parent");
     const auto raw=phasec::p2_catalog_raw_modifier("amendment_draconian_blasphemy_laws","country_loan_interest_rate_add");
     if(raw!=0.02)throw std::runtime_error("source flat points");
     auto rules=phasegh::domestic_rules(c,*c.national_economy(),st.phase_d().state(),false);
     for(bool outside:{false,true}){
      auto n=*c.national_economy();n.domestic=n.external=n.coupon=0;n.crisis=n.defaulted=0;n.days=0;n.flow={};n.liquidity=outside?0:100000;n.foreign=100000;for(auto&f:n.firms)f.debt=0;
      ag::Q treasury=0;auto before=n.money()+treasury;ag::finance(n,treasury,rules,50000);
      auto expected=((outside?900:300)+(mode==1?200:0))*(legal?750000:1000000)/1000000;
      std::cerr<<"flat sovereign legal "<<legal<<" mode "<<mode<<" active "<<(mode==1)<<" outside "<<outside<<" rate "<<n.rate<<" coupon "<<n.coupon<<" expected "<<expected<<" cash "<<n.money()+treasury-before<<std::endl;
      check(n.coupon==expected,"actual sovereign amendment not reflected in contracted coupon");
      check(n.debt()==50000&&n.flow.raised==50000&&treasury==50000&&
            n.money()+treasury==before&&n.rate==(outside?700:300)&&
            (outside?n.external==50000:n.domestic==50000),"sovereign finance invariant");
      const auto principal=n.debt();
      n.days=1;n.flow={};
      const auto due=(principal*expected+3'649'999)/3'650'000;
      ag::finance(n,treasury,rules,0);
      check(n.flow.interest==due&&n.coupon==expected&&n.debt()==principal&&
            n.money()+treasury==before&&!n.flow.raised,
            "fixed sovereign amendment coupon payment mismatch");

     }
     auto n=*c.national_economy();n.domestic=100000;n.external=0;n.coupon=500;
     n.days=1;n.flow={};n.crisis=n.defaulted=0;
     ag::Q treasury=1000;const auto before=n.money()+treasury;
     ag::finance(n,treasury,rules,0);
     check(n.coupon==500&&n.flow.interest==14&&n.debt()==100000&&
           !n.flow.raised&&n.money()+treasury==before,
           "sovereign amendment repriced opening fixed coupon");
   });w.advance_day(test);
  }
 }
}

static void check_aggregate_rural_folk_infrastructure(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& c0=engine.seed_geography().seed_core().seed_core();
        c0.seed_interest_group("AUDIT-FARMERS");
        c0.p3_seed_group({"A","AUDIT-FARMERS","","economic_system","law_interventionism",
                         phasec::P3GroupType::rural_folk});
        c0.p3_set_ideologies("A","AUDIT-FARMERS",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        phasegh::World::Plan join;
        join[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&(p.site==ag::farm||p.site==ag::ranch||p.site==ag::plantation))
                    c.join_interest_group(p.id,"AUDIT-FARMERS",c.people().slice(p.id).count);
        });
        w.advance_day(join);
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto view=c.p3_group_view("A","AUDIT-FARMERS");
            const auto rate=c.p3_trait_modifier_ppm("A","state_infrastructure_mult");
            check(rate==(member?100000:0)&&((view.members>0)==member)&&view.approval>=75,
                  "fixture lacks actual farmers' market trait");
            const auto& original=*c.national_economy();
            const auto law=phasegh::domestic_rules(c,original,st.phase_d().state(),false);
            for(bool cut:{false,true})for(ag::Q orders:{80,250}){
                auto n=original;auto b=c.people();n.inland.cut=cut;n.sea.cut=true;n.inland.distance=90;
                auto& a=n.states[0];auto& z=n.states[1];a.roads=z.roads=1;a.rail=z.rail=0;
                for(auto& m:a.market)m={};for(auto& m:z.market)m={};
                a.market[ag::grain].sell=orders;a.market[ag::grain].price=10;
                z.market[ag::grain].buy=orders;z.market[ag::grain].price=100;
                const auto cash=n.money();
                ag::clear(n,law,b);
                const auto capacity=cut?0:140*(1000000+rate)/1000000;
                const auto quantity=std::min(orders,capacity);
                check(n.inland.capacity==capacity&&n.inland.used==quantity&&
                      a.market[ag::grain].sold==quantity&&z.market[ag::grain].taken==quantity&&
                      n.market[ag::grain].sold==n.market[ag::grain].taken&&!n.sea.used,
                      "farmers' markets did not change actual inland clearing capacity or exceeded demand");
                // Clearing credits provisional freight before buyer settlement.
                // Full daily and long-run tests verify the final cash ledger.
                check(n.money()-cash==n.transport_income&&n.transport_income==quantity*90,
                      "rural infrastructure changed provisional freight accounting");
                std::cerr<<"rural infrastructure member "<<member<<" cut "<<cut
                         <<" orders "<<orders<<" cap "<<n.inland.capacity<<" moved "<<n.inland.used<<"\n";
            }
        });w.advance_day(plan);
    }
}

static void check_aggregate_rural_folk_paid_yield(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& c0=engine.seed_geography().seed_core().seed_core();
        c0.seed_interest_group("AUDIT-FARMERS");
        c0.p3_seed_group({"A","AUDIT-FARMERS","","economic_system","law_interventionism",
                         phasec::P3GroupType::rural_folk});
        c0.p3_set_ideologies("A","AUDIT-FARMERS",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&c.people().economic(c.people().slice(p.id).key.economic).profession=="peasant")
                    c.join_interest_group(p.id,"AUDIT-FARMERS",c.people().slice(p.id).count);
        });
        w.advance_day(plan);
        const auto& before=w.engine().base().core().core();
        const auto view=before.p3_group_view("A","AUDIT-FARMERS");
        const auto rate=member?100000:0;
        check((view.members>0)==member&&view.approval>=60&&
              before.p3_trait_modifier_ppm("A","building_group_bg_agriculture_throughput_add")==rate&&
              before.p3_trait_modifier_ppm("A","building_group_bg_plantations_throughput_add")==rate&&
              before.p3_trait_modifier_ppm("A","building_group_bg_ranching_throughput_add")==rate,
              "fixture lacks active rural paid-yield traits");
        std::array<std::array<ag::Q,3>,2> efficiency{};
        for(int k=0;k<2;++k)for(int i=ag::farm;i<=ag::plantation;++i)
            efficiency[k][i]=before.national_economy()->states[k].sites[i].efficiency;
        const auto money=before.cash("A")+before.cash("SECTOR");
        w.advance_day();
        const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
        for(int k=0;k<2;++k)for(int i=ag::farm;i<=ag::plantation;++i){
            const auto& f=n.states[k].sites[i];const auto staff=n.jobs(c.people(),k,i);
            const auto base=ag::output_at(i,f.advanced,staff);
            const auto expected=ag::pct(base*(1000000+rate)/1000000,efficiency[k][i]);
            check(staff>0&&f.produced==expected,"paid farm/ranch/plantation output omitted or doubled rural trait");
            std::cerr<<"rural paid yield member "<<member<<" state "<<k<<" site "<<i<<
                " actual "<<f.produced<<" expected "<<expected<<"\n";
        }
        check(c.cash("A")+c.cash("SECTOR")==money&&c.cash("SECTOR")==n.money(),
              "rural yield modified cash conservation");
    }
}

static void check_aggregate_intelligentsia_migration_trait(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        ag::Opening opening;opening.land="homesteading";opening.diverse=false;
        auto seed=ag::start(opening);auto engine=seed.engine();
        auto& setup=engine.seed_geography().seed_core().seed_core();
        setup.seed_interest_group("AUDIT-INTELLIGENTSIA");
        setup.p3_seed_group({"A","AUDIT-INTELLIGENTSIA","","economic_system",
                             "law_interventionism",phasec::P3GroupType::intelligentsia});
        setup.p3_set_ideologies("A","AUDIT-INTELLIGENTSIA",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        while(w.date().day<daily::days_in_month(w.date().year,w.date().month))w.advance_day();
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&c.people().eligible_for(p.id,phaseb::JobRequirements{})){
                    auto it=c.p3_attitudes().find(p.id);
                    if(it==c.p3_attitudes().end()||it->second.radical_ppm<20000)
                        c.join_interest_group(p.id,"AUDIT-INTELLIGENTSIA",c.people().slice(p.id).count);
                }
        });
        plan[10].push_back([&](phasegh::Stage& st){
            const auto& c=st.phase_c();const auto& existing=*c.national_economy();
            auto common=existing;auto common_b=c.people();
            const auto view=c.p3_group_view("A","AUDIT-INTELLIGENTSIA");
            const auto trait=c.p3_trait_modifier_ppm("A","state_migration_pull_mult");
            check((view.members>0)==member&&view.approval>=75&&trait==(member?150000:0),
                  "fixture lacks actual intelligentsia membership and trait");
            ag::Rules neutral;
            for(int k=0;k<2;++k){
                auto& r=common.states[k];ag::Q need=100;
                for(std::size_t j=0;need&&j<r.pop.size();++j){
                    const auto p=r.pop[j];if(!p.id||p.site!=ag::dependents)continue;
                    const auto count=std::min(need,common_b.slice(p.id).count);
                    if(!count)continue;
                    ag::relocate(common,common_b,neutral,k,j,k,ag::seekers,0,count,
                                 ag::identity(common_b,p.id));need-=count;
                }
                check(!need,"fixture lacks persons for eligible migration path");
                r.vacant=0;
            }
            const auto rules=phasegh::domestic_rules(c,existing,st.phase_d().state(),true);
            check(rules.migration[0]&&rules.migration_pull_ppm[0]==trait&&
                  rules.migration_pull_ppm[1]==trait,"receiving-state rule lost or duplicated IG attraction");
            const auto money=common.money(),people=common_b.population();
            for(int scenario=0;scenario<3;++scenario){
                auto n=common;auto b=common_b;
                n.inland.cut=scenario==1;n.inland.capacity=2000;
                n.states[0].attraction=0;n.states[1].attraction=scenario==2?16:64;
                const auto prior=n.migrated,births=n.births,deaths=n.deaths;
                const auto out=n.states[0].outgoing,in=n.states[1].incoming;
                ag::population_close(n,b,rules);
                const auto delta=n.migrated-prior;
                const auto pop=n.population(b,0)+delta;
                const auto base=std::max<ag::Q>(1,pop/200);
                const auto expected=scenario==1?0:std::min<ag::Q>(scenario==2?8:32,
                    base*(1000000+trait)/1000000);
                check(scenario!=0||!member||expected>base,"fixture has no measurable IG migration effect");
                check(delta==expected&&n.states[0].outgoing-out==delta&&
                      n.states[1].incoming-in==delta,"IG attraction bypassed a cap or lost actual movers");
                check(n.money()==money&&b.population()==people+(n.births-births)-(n.deaths-deaths),
                      "IG migration broke population or cash accounting");
                std::cerr<<"intelligentsia migration member "<<member<<" scenario "<<scenario<<
                    " actual "<<delta<<" expected "<<expected<<"\n";
            }
        });
        w.advance_day(plan);
    }
}

static void check_aggregate_devout_birth_trait(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true})for(bool statute:{false,true}){
        auto seed=ag::start();auto engine=seed.engine();
        auto& c0=engine.seed_geography().seed_core().seed_core();
        c0.seed_interest_group("AUDIT-DEVOUT");
        c0.p3_seed_group({"A","AUDIT-DEVOUT","","economic_system","law_interventionism",
                         phasec::P3GroupType::devout});
        // This fixture's patriotic ideology has no stance on the adopted laws,
        // so the real preferred-law approval remains 75 without a synthetic buff.
        c0.p3_set_ideologies("A","AUDIT-DEVOUT",{"patriotic"});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        if(statute)promulgate_service_law(w,"rights_of_women","no_womens_rights");
        while(w.date().day<daily::days_in_month(w.date().year,w.date().month))w.advance_day();
        const auto& before=w.engine().base().core().core();
        const auto births=before.national_economy()->births;
        const auto money=before.cash("A")+before.cash("SECTOR");
        ag::Q expected_births=0,expected_credit=0,base_births=0,base_credit=0;
        phasegh::World::Plan plan;
        plan[9].push_back([&](phasegh::Stage& st){
            auto& c=st.phase_c();const auto& n=*c.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&c.people().eligible_for(p.id,phaseb::JobRequirements{})){
                    const auto it=c.p3_attitudes().find(p.id);
                    if(it==c.p3_attitudes().end()||it->second.radical_ppm<20000)
                        c.join_interest_group(p.id,"AUDIT-DEVOUT",c.people().slice(p.id).count);
                }
        });
        plan[10].push_back([&](phasegh::Stage& st){
            const auto& c=st.phase_c();const auto& n=*c.national_economy();
            const auto view=c.p3_group_view("A","AUDIT-DEVOUT");
            const auto trait=c.p3_trait_modifier_ppm("A","state_birth_rate_mult");
            const auto law=c.p2_selected_law("A","rights_of_women");
            check((view.members>0)==member&&view.approval>=75&&trait==(member?30000:0)&&
                  (statute?law=="no_womens_rights":!law),"devout birth fixture lacks active group or law");
            const ag::Q legal=statute?50000:0;
            for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id){
                const auto count=c.people().slice(p.id).count;
                const auto base=p.birth_credit+count*(ag::policy::births(p.standard)*(1000000+legal)/1000000);
                const auto actual=p.birth_credit+count*(ag::policy::births(p.standard)*(1000000+legal+trait)/1000000);
                base_births+=base/1000000;base_credit+=base%1000000;
                expected_births+=actual/1000000;expected_credit+=actual%1000000;
            }
        });
        w.advance_day(plan);
        const auto& c=w.engine().base().core().core();const auto& n=*c.national_economy();
        ag::Q actual_credit=0;
        for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id)actual_credit+=p.birth_credit;
        check(!member||expected_births!=base_births||expected_credit!=base_credit,
              "devout birth fixture has no measurable effect");
        check(n.births-births==expected_births&&actual_credit==expected_credit,
              "aggregate birth accounting omitted or duplicated actual devout trait");
        check(c.people().population()==n.population_at_start+n.births-n.deaths&&
              c.cash("A")+c.cash("SECTOR")==money,"devout birth effect broke accounting");
        std::cerr<<"devout birth member "<<member<<" statutory "<<statute<<" actual "<<
            n.births-births<<"/"<<actual_credit<<" expected "<<expected_births<<"/"<<expected_credit<<"\n";
    }
}

static void check_aggregate_rural_knowledge_spread_trait(){
    namespace ag=vic25::aggregate;
    for(bool member:{false,true}){
        ag::Opening opening;opening.economic_system="laissez_faire";
        opening.taxation="land_based_taxation";opening.diplomatic_counterpart=true;
        auto seed=ag::start(opening);auto engine=seed.engine();
        auto& d=engine.seed_geography().seed_core();auto& c=d.seed_core();
        c.seed_interest_group("AUDIT-RURAL");
        c.p3_seed_group({"A","AUDIT-RURAL","","economic_system","agrarianism",
                         phasec::P3GroupType::rural_folk});
        c.p3_set_ideologies("A","AUDIT-RURAL",{"agrarian"});
        d.seed_technology({"audit-contact-tech",{},false});
        d.seed_knowledge("B","audit-contact-tech",phased::KnowledgeLevel::usable);
        d.seed_contact({"AUDIT-CONTACT","B","A","audit-contact-tech",100,0,0,1,0,0,false});
        auto w=daily::World::adopt(std::move(engine),seed.world_seed(),ag::origin);
        phasegh::World::Plan membership;
        membership[9].push_back([&](phasegh::Stage& st){
            auto& state=st.phase_c();const auto& n=*state.national_economy();
            if(member)for(const auto& r:n.states)for(const auto& p:r.pop)
                if(p.id&&state.people().economic(state.people().slice(p.id).key.economic).profession=="peasant")
                    state.join_interest_group(p.id,"AUDIT-RURAL",state.people().slice(p.id).count);
        });
        w.advance_day(membership);
        const auto& c0=w.engine().base().core().core();
        const auto view=c0.p3_group_view("A","AUDIT-RURAL");
        const auto rate=c0.p3_trait_modifier_ppm("A","country_tech_spread_mult");
        check(view.approval<=35&&rate==(member?-100000:0)&&((view.members>0)==member),
              "fixture lacks intended active/inactive rural folk spread trait");
        const ag::Q expected=member?112:100;
        for(bool excessive:{false,true}){
            auto trial=w;
            const auto opening_day=trial.day_index();
            phasegh::World::Plan plan;
            plan[1].push_back([&](phasegh::Stage& st){
                st.phase_d().plan_contact("AUDIT-CONTACT",expected+(excessive?1:0));
            });
            bool rejected=false;
            try{trial.advance_day(plan);}
            catch(const std::exception& e){
                check(std::string(e.what()).find("invalid knowledge transfer plan")!=std::string::npos,
                      "unexpected contact fixture failure");
                rejected=true;
            }
            const auto& row=trial.engine().base().core().state().contacts.at("AUDIT-CONTACT");
            check(rejected==excessive,"actual knowledge instruction plan ignored scoped trait limit");
            check(row.planned_instruction==(excessive?0:expected)&&row.verified_instruction==0&&
                  row.paid_instruction==0&&!row.reviewed,
                  "contact planning minted instruction or payment");
            if(excessive)check(trial.day_index()==opening_day,"rejected contact advanced day");
            std::cerr<<"rural spread member "<<member<<" rate "<<rate<<" planned "
                     <<row.planned_instruction<<" rejected "<<rejected<<"\n";
        }
    }
}

static void check_aggregate(){
    check_aggregate_trade_union_paid_yield();
    check_aggregate_rural_folk_paid_yield();
    check_aggregate_rural_folk_infrastructure();
    check_aggregate_treasury_bond_coupon();
    check_aggregate_flat_sovereign_amendment();
    check_aggregate_intelligentsia_migration_trait();
    check_aggregate_devout_birth_trait();
    check_aggregate_rural_knowledge_spread_trait();
    check_aggregate_industrialist_research_trait();
    check_aggregate_private_health_wealth();
    check_aggregate_private_school_wealth();
    check_qualification_modifiers();
    check_aggregate_local_mobility_decree();
    check_agriculture_construction();
    check_aggregate_road_maintenance_paid_construction();
    check_aggregate_union_work_to_rule();
    check_aggregate_sector_payroll_tax();
    check_aggregate_tax_collection_amendment();
    check_aggregate_corporatized_sol_reactions();
    check_aggregate_devout_school_trait();
    check_aggregate_peasant_education();
    check_aggregate_terakoya_direct_research();
    check_aggregate_terakoya_direct_school();
    check_aggregate_tariff_treaty_forms();
    check_colonial_paid_recipe_scope();
    check_restricted_colonial_outsourcing();
    check_partner_isolationism_upkeep_parity();
    check_aggregate_production_research_evidence();
    check_colonial_subsistence_scope();
    check_aggregate_colonial_migration_pull();
    check_aggregate_regional_institution_scope();
    check_aggregate_extraction_yield_law();
    check_nonfactory_powered_method_requires_supply();
    check_aggregate_flat_national_mortality();
    check_aggregate_child_labor_mortality();
    check_aggregate_statutory_birth_multipliers();
    check_aggregate_statutory_workforce_ratio();
    check_aggregate_trade_union_workforce_ratio();
    check_public_construction_borrowing_share();
    check_civil_procurement_borrowing_forecast();
    check_public_procurement_financial_shortfall();
    check_known_incumbent_method_payroll();
    check_investment_respects_statutory_payroll();
    check_trade_site_receipts_and_payroll();
    check_trade_working_capital();
    check_consumption_tax_does_not_fake_deprivation();
    check_aggregate_taxed_buyer_substitution();
    check_statutory_office_payroll();
    check_partner_isolationism();
    check_aggregate_monthly_trade_quota();
    check_aggregate_agricultural_yield_law();
    check_aggregate_refinancing_coupon();
    check_welfare_borrowing_uses_eligible_claims();
    check_zero_capacity_route_access();
    check_traditionalism_market_price_impact();
    check_aggregate_direct_tax_rounding();
    check_aggregate_consumption_tax_rounding();
    check_trade_restart_forecast();
    check_trade_forecast_statutory_payroll();
    check_aggregate_debt_attribution();
    check_construction_prices_and_work();
    namespace ag=vic25::aggregate;
    check(ag::policy::private_allocation("laissez_faire")==75&&
          ag::policy::private_allocation("interventionism")==50&&
          ag::policy::private_allocation("traditionalism")==25,"law allocations");
    check(ag::price(20,20,10)==35&&ag::price(20,10,20)==5&&ag::price(20,0,0)==20&&
          ag::policy::throughput(100,0)==25&&ag::policy::throughput(95,40)==94,"price or shortage");
    check_aggregate_society();
    check_school_enactment();
    check_health_enactment();
    check_wage_support_enactment();
    check_independent_public_payroll();
    check_tariff_authority_matches_effective_trade_law();
    check_directional_tariff_ceiling();
    check_aggregate_consumption_tax_order();
    check_school_identity_effects();
    check_church_organised_school_conversion();
    check_orthodox_direct_conversion();
    check_prussian_education_assimilation();
    check_nativist_wage_amendment();
    auto world=aggregate::start();
    check_factory_staffing(world);
    const auto& opening=world.engine().base().core().core();
    const auto cash=opening.cash("A")+opening.cash("SECTOR");
    const auto population=opening.people().population();
    std::string checkpoint;
    balance_test::Annual first;
    ag::Q automated_days=0;
    for(int d=1;d<=366;++d){
        world.advance_day();
        const auto& c=world.engine().base().core().core();
        const auto& n=economy_of(world);
        first.add(n);
        check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money(),"lost sector cash");
        check(c.people().population()==population+n.births-n.deaths,"lost population");
        for(int k=0;k<2;++k)for(int i=ag::mill;i<=ag::bakery;++i){
            const auto& s=n.states[k].sites[i];
            const auto capacity=ag::job_capacity(i,s);
            check(n.jobs(c.people(),k,i)<=capacity,"factory has too many workers");
            if(s.advanced&&s.produced)++automated_days;
        }
        check(c.physical_inventory().empty()&&c.facilities().empty(),"detailed path ran");
        check(c.p3_attitudes().size()==c.people().slices().size(),"POP political projection");
        ag::Q imports=0;
        for(int i=0;i<ag::goods;++i)imports+=n.market[i].imports*n.trade_price(i);
        check(world.engine().trade_influence("B","A").bilateral_imports==imports,
              "unsettled foreign exposure");
        check(n.market[ag::power].imports==0&&n.market[ag::power].exports==0,"nonlocal electricity");
        if(d==1){
            check(n.states[0].health==0&&n.states[1].health>0&&n.states[0].education>0,
                  "public services need local staff and supplies");
            check(n.states[0].sites[ag::subsistence].levels==n.states[0].arable-n.states[0].used(),
                  "subsistence must only use free land");
        }
        if(d==47)checkpoint=daily::SnapshotCodec::encode(world);
        if(d==53){
            auto copy=daily::SnapshotCodec::decode(checkpoint);
            for(int i=0;i<6;++i)copy.advance_day();
            check(daily::SnapshotCodec::encode(copy)==daily::SnapshotCodec::encode(world),"aggregate replay");
        }
        if(d==1||d==30||d==62||d==90||d==180||d==366){
            for(int i=0;i<aggregate::companies;++i){
                const auto& f=n.firms[i];
                if(f.generation)std::cerr<<"  "<<aggregate::firm_names[i]<<" cash "<<f.cash
                    <<" profit "<<f.profit<<" debt "<<f.debt<<" dividend "<<f.dividend<<'\n';
            }
            std::cerr<<"national day "<<d<<" foreign "<<n.foreign<<" bank "<<n.liquidity<<" cash "<<c.cash("A")<<" debt "<<n.debt()<<" default "<<n.defaults
                     <<" output "<<n.value_added<<" private "<<n.completed<<" public "<<n.public_done
                     <<" firms "<<n.founded<<" failures "<<n.failed<<" tech "<<n.study
                     <<" unemployment "<<n.jobless(c.people(),0)+n.jobless(c.people(),1)
                     <<" trade "<<n.sea.used<<" freight "<<n.inland.used<<" pool "<<n.pool
                     <<" income "<<n.flow.receipts()<<" costs "<<n.flow.expenses()<<'\n';
        }
    }
    const auto& end=economy_of(world);
    balance_test::project(world,first);
    {
        ag::Nation test;
        test.public_work={0,ag::mill,ag::state,0};
        test.firms[ag::state].active=true;
        ag::Q grant=5000;
        ag::finish(test,test.public_work,true,ag::work_required,grant);
        check(test.firms[ag::state].cash==4000&&grant==1000&&
              test.flow.construction_paid==4000&&test.states[0].sites[ag::mill].levels==1,
              "public plant needs funded operating capital");
    }
    check(end.firms[ag::industrial].generation&&end.debt()==world.engine().base().core().core().country_fiscal("A").total_debt(),
          "national debt mismatch");
    auto fixture=ag::start();
    fixture.advance_day();
    const auto& b=fixture.engine().base().core().core().people();
    for(const auto& state:economy_of(fixture).states){
        ag::Q owners=0;
        for(auto culture:{"valley","coastal"}){
            std::array<ag::Q,2> roles{};
            for(const auto& p:state.pop)if(p.id&&p.site==ag::owners&&ag::identity(b,p.id).culture==culture)
                roles.at(p.role)+=b.slice(p.id).count;
            check(roles[0]>0&&roles[1]>0,"culture determined the occupation of every owner");
            owners+=roles[0]+roles[1];
        }
        check(owners==45,"opening diversity changed the number of property owners");
    }
    balance_test::check_recovery(fixture);
    ag::Opening legacy;legacy.diverse=false;
    auto old=ag::start(legacy);
    balance_test::check_history(economy_of(old),old.engine().base().core().core().people(),true);
    balance_test::check_tax_choice();
    {
        auto pensions=economy_of(fixture);
        pensions.flow={};
        pensions.flow.raised=100;
        ag::Q available=110;
        pensions.states[0].relief=2;pensions.states[1].relief=3;
        const auto household_cash=[&](int k){
            ag::Q amount=0;
            for(const auto& p:pensions.states[k].pop)if(p.id&&p.site==ag::dependents)amount+=p.cash;
            return amount;
        };
        const auto first=household_cash(0),second=household_cash(1);
        ag::pensions(pensions,b,available);
        check(available==100&&pensions.flow.welfare==10&&pensions.flow.unfunded==10&&
              household_cash(0)-first==4&&
              household_cash(1)-second==6,"loan-funded or uneven pensions");
        ag::Opening lean;lean.cash=0;
        auto pension=ag::start(lean);
        lean.welfare="no_social_security";
        auto control=ag::start(lean);
        pension.advance_day();control.advance_day();
        check(!economy_of(pension).flow.welfare&&economy_of(pension).flow.raised>0&&
              economy_of(pension).flow.raised==economy_of(control).flow.raised,
              "pension demand raised borrowing");
    }
    const auto route_test=[&](bool rail,bool closed,bool blockade){
        auto n=economy_of(fixture);
        for(auto& r:n.states)for(auto& q:r.market)q={};
        n.states[0].market[ag::ore].sell=500;
        n.states[0].market[ag::ore].price=10;
        n.states[1].market[ag::ore].buy=500;
        n.states[1].market[ag::ore].price=35;
        n.inland.cut=closed;
        n.states[0].rail=rail?2:0;
        ag::Rules rules;
        rules.blockade=blockade;
        ag::clear(n,rules,b);
        return n;
    };
    const auto road=route_test(false,false,true);
    const auto rail=route_test(true,false,true);
    const auto sea=route_test(false,true,false);
    const auto isolated=route_test(false,true,true);
    check(rail.inland.used>road.inland.used&&rail.inland.freight<road.inland.freight&&
          rail.states[1].access>road.states[1].access&&sea.sea.used>0&&
          !isolated.market[ag::ore].taken&&!isolated.sea.used,"capacity or blockade bypass");
    {
        ag::Opening rural;rural.taxation="land_based_taxation";rural.land="homesteading";
        rural.economic_system="laissez_faire";rural.welfare="no_social_security";
        auto contrasting=ag::start(rural);
        contrasting.advance_day();
        const auto& other=economy_of(contrasting);
        check(other.flow.land>0&&!other.flow.poll&&!other.flow.wages_tax&&!other.flow.welfare&&
              other.share==75&&other.firms[ag::estates].worker_pct==65,"policy or land-tax base");
        const auto before=daily::SnapshotCodec::encode(contrasting);
        phasegh::World::Plan bad;
        bad[9].push_back([](phasegh::Stage& s){s.phase_c().economic_order("HEAD","tariff",51);});
        bool rejected=false;
        try{contrasting.advance_day(bad);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected&&daily::SnapshotCodec::encode(contrasting)==before,"national day rollback");
    }
    ag::Opening failure;failure.failure=true;
    failure.scarcity=true;failure.blockade=true;failure.disconnected=true;
    auto shocked=ag::start(failure);
    for(int i=0;i<8;++i)shocked.advance_day();
    const auto& shock=economy_of(shocked);
    check(shock.failed>0&&!shock.firms[ag::consumer].active&&
          shock.jobless(shocked.engine().base().core().core().people(),1)>0&&
          shock.states[1].sites[ag::mill].efficiency<100,"industrial shock failed");
    ag::Nation borrower;
    borrower.liquidity=10000;borrower.foreign=30000;
    ag::Q treasury=0;
    ag::finance(borrower,treasury,{},27000);
    check(treasury==27000&&borrower.domestic==10000&&borrower.external==17000&&
          !borrower.defaulted&&!borrower.flow.receipts(),"credit funding or tax double count");
    borrower.days=29;borrower.flow={};treasury=0;
    ag::Rules blocked;blocked.blockade=true;
    ag::finance(borrower,treasury,blocked,0);
    check(borrower.defaulted&&borrower.crisis&&borrower.due>0&&borrower.flow.unfunded>0,
          "unserviceable national debt");
    check(automated_days>0,"factories never automated");
    check(!first.stopped&&end.defaults==0&&end.value_added>0&&end.days==366&&end.completed>end.public_done&&end.public_done&&end.births&&end.deaths&&
          end.mechanized&&end.prospecting&&end.states[0].survey>=100,"missing national activity");
    const auto first_year_projects=end.completed;
    balance_test::Annual late;
    first.report("campaign",1,end,world.engine().base().core().core().cash("A"));
    balance_test::Tail tail;
    for(int y=2;y<=30;++y){
        balance_test::Annual annual;
        const int days=daily::leap(1999+y)?366:365;
        for(int d=1;d<=days;++d){
            world.advance_day();
            const auto& c=world.engine().base().core().core();
            const auto& n=economy_of(world);
            check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money()&&
                  c.people().population()==population+n.births-n.deaths,"long-run accounting");
            annual.add(n);tail.observe(n,c.people());
            if(y>=8&&y<=10)late.add(n);
            if((y==8||y==25)&&d==120)checkpoint=daily::SnapshotCodec::encode(world);
            if((y==8||y==25)&&d==127){
                auto reloaded=daily::SnapshotCodec::decode(checkpoint);
                for(int k=0;k<7;++k)reloaded.advance_day();
                check(daily::SnapshotCodec::encode(reloaded)==daily::SnapshotCodec::encode(world),
                      "late-campaign checkpoint changed weekly results");
                checkpoint.clear();
            }
        }
        const auto& n=economy_of(world);
        annual.report("campaign",y,n,world.engine().base().core().core().cash("A"));
        check(!annual.stopped,"national production stopped");
        balance_test::diagnose(n,world.engine().base().core().core().people(),"campaign",y);
        if(y>=26)tail.record(annual);
        if(y==30)tail.report("campaign",first,n);
        if(y!=10)continue;
        std::cerr<<"campaign years 8-10 retention_bp "<<late.per_capita()*10'000/first.per_capita()
                 <<" treasury_bp "<<world.engine().base().core().core().cash("A")*10'000/cash
                 <<" real_per_person "<<late.per_capita()<<" unemployment_bp "
                 <<late.jobless*10'000/late.workforce<<'\n';
        check(late.invested>0&&economy_of(world).completed>first_year_projects,
              "private development never resumed after the opening investment cycle");
        check(!economy_of(world).defaults&&late.consumed*first.people*100>=85*first.consumed*late.people,
              "unattended campaign failed to sustain first-year consumption");
    }
}
