#pragma once
static void check_cabinet() {
    using namespace phasec;
    std::map<std::string_view,int> rows;
    for(const auto& row:p2_catalog_115().modifiers) {
        if(!row.institution)continue;
        const auto* source=p2_catalog_law(row.source_id);
        check(source&&!row.boolean,"unassigned institution effect");
        int matches=0;
        for(const auto& p:portfolios)if(p.domain==source->group) {
            ++matches;
            ++rows[p.id];
        }
        check(matches==1,"catalogue row must have exactly one ministry");
    }
    check(rows.size()==7&&rows["interior"]==35&&rows["police"]==9&&
          rows["health"]==11&&rows["education"]==9&&rows["welfare"]==14&&
          rows["colonies"]==3&&rows["labor"]==1,"82 ministry source rows changed");
    const auto opening=[](P1GovernancePrinciple system,bool modern,bool funds,bool workers) {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"R","A");geo.seed_unit(11,"A","ROOT");geo.seed_assignment(1,11);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",funds?1000:0);
        c.seed_actor("SCHOOL",funds?200:0);
        c.seed_government("A","H","PM",5,3);
        c.seed_p1_constitution("A",{system,P1PowerDistribution::universal_vote,
            P1LegislatureKind::unicameral,"charter"});
        c.p1_mark_player_country("A",true);
        c.p1_set_incorporation("R",true);
        c.p2_seed_base({"S","A","education_system","national","public_schools","law"});
        const auto residents=add_worker(gh,20);
        if(workers)c.seed_population().hire(residents,20,"SCHOOL","worker",31,{});
        c.seed_public_institution("S","SCHOOL","R","paper",100,5);
        c.seed_p1_institution("A","S",P1InstitutionKind::education,1);
        if(modern) {
            seed_campaign_cabinet(c,"A",residents);
            auto& d=geo.seed_core();
            d.seed_administrative_studies();
            d.seed_knowledge("A","education_administration",phased::KnowledgeLevel::usable);
            c.seed_department("A","education");
        }
        return daily::World::adopt(std::move(gh),77);
    };
    const auto core=[](const daily::World& w)->const auto& {
        return w.engine().base().core().core();
    };
    using G=P1GovernancePrinciple;
    auto old=opening(G::monarchy,false,true,true);
    const auto bytes=daily::SnapshotCodec::encode(old);
    auto restored=daily::SnapshotCodec::decode(bytes);
    check(!core(restored).has_cabinet("A")&&core(restored).p1_characters().empty()&&
          core(restored).p1_institution_capacity("S").legal_slots==20&&
          daily::SnapshotCodec::encode(restored)==bytes,"legacy cabinet compatibility");
    for(auto g:{G::monarchy,G::parliamentary_republic,G::council_republic,G::social_monarchy}) {
        auto parliamentary=opening(g,true,true,true);
        check(core(parliamentary).separate_executive("A")&&
              core(parliamentary).executive_head("A")=="PM","confidence executive missing");
    }
    for(int i=0;i<2;++i) {
        auto constrained=opening(G::monarchy,true,i==0,i==1);
        check(!core(constrained).ministry("A","education").operation_ppm,
              "missing staff or finance invented service");
    }
    {
        auto chamber=opening(G::monarchy,true,true,true);
        phasegh::World::Plan censure;
        censure[9].push_back([day=chamber.day_index()](phasegh::Stage& s){
            auto& state=s.phase_c();
            state.hold_country_election("A",20,0,{{"OPP",20}});
            state.p1_vote_no_confidence("A",{"OPP"},day);
        });
        chamber.advance_day(censure);
        check(core(chamber).p1_coalition("A").caretaker&&
              !core(chamber).ministry("A","education").can_replace,
              "caretaker granted voluntary appointments");
        phasegh::World::Plan majority;
        majority[9].push_back([day=chamber.day_index()](phasegh::Stage& s){
            s.phase_c().schedule_p1_cabinet_daily("A","H","A-C3",{{},{"OPP"},false},
                                                   day+1,"actual confidence");
        });
        chamber.advance_day(majority);
        check(core(chamber).executive_head("A")=="PM","cabinet formed early");
        chamber.advance_day();
        check(core(chamber).executive_head("A")=="A-C3"&&
              core(chamber).state_head("A")=="H"&&
              !core(chamber).p1_coalition("A").caretaker&&
              core(chamber).ministry("A","education").holder!="A-C3",
              "prime minister retained duplicate portfolio");
    }
    {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"R","AUS");geo.seed_unit(11,"AUS","HOME");geo.seed_assignment(1,11);
        auto& state=geo.seed_core().seed_core();
        state.seed_actor("AUS",100);
        state.seed_government("AUS","EMPEROR","EMPEROR",5,3);
        state.seed_p1_constitution("AUS",{G::monarchy,P1PowerDistribution::autocracy,
                                        P1LegislatureKind::none,"charter"});
        state.p1_mark_player_country("AUS",true);
        state.p2_seed_base({"RULE","AUS","distribution_of_power","national","law_autocracy","law"});
        seed_campaign_cabinet(state,"AUS",add_worker(gh,20));
        state.p2_seed_amendment({"amendment_geheime_staatskonferenz","RULE","council","",
            {{"association","AUS",P2ClauseKind::political_association_allowed,1}}});
        auto monarchy=daily::World::adopt(std::move(gh),12);
        const auto& emperor=core(monarchy);
        check(!emperor.separate_executive("AUS")&&
              !emperor.ministry("AUS","finance").can_replace,"voluntary reform not locked");
        const auto before=daily::SnapshotCodec::encode(monarchy);
        phasegh::World::Plan invalid;
        invalid[9].push_back([day=monarchy.day_index()](phasegh::Stage& s) {
            s.phase_c().appoint_minister("AUS","EMPEROR","finance","AUS-C11",day);
        });
        bool blocked=false;
        try{monarchy.advance_day(invalid);}catch(const std::exception&){blocked=true;}
        check(blocked&&daily::SnapshotCodec::encode(monarchy)==before,"reform lock bypass");
        phasegh::World::Plan succession;
        succession[9].push_back([day=monarchy.day_index()](phasegh::Stage& s) {
            s.phase_c().schedule_p1_head_succession_daily("AUS","EMPEROR","HEIR",day+1,"succession");
        });
        monarchy.advance_day(succession);
        monarchy.advance_day();
        check(core(monarchy).state_head("AUS")=="HEIR"&&core(monarchy).executive_head("AUS")=="HEIR",
              "direct executive succession left a phantom premier");
    }
    {
        auto depleted=opening(G::presidential_republic,true,true,false);
        phasegh::World::Plan loss;
        loss[10].push_back([](phasegh::Stage& s) {
            auto& state=s.phase_c();
            state.phase_time_death(state.phase_e_anchor_slice("A-C3"),20);
        });
        depleted.advance_day(loss);
        auto loaded=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(depleted));
        loaded.advance_day();
        const auto office=core(loaded).ministry("A","education");
        check(office.holder.empty()&&office.choices.empty()&&!office.operation_ppm&&
              !core(loaded).p1_character_available("A-C3"),"unbacked candidate revived");
    }
    {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"R","A");geo.seed_unit(11,"A","HOME");geo.seed_assignment(1,11);
        geo.seed_province(2,"S","A");geo.seed_unit(12,"A","NORTH");geo.seed_assignment(2,12);
        auto& state=geo.seed_core().seed_core();
        state.seed_actor("A",100);
        state.seed_government("A","H","H",5,3);
        state.seed_p1_constitution("A",{G::presidential_republic,P1PowerDistribution::universal_vote,
                                       P1LegislatureKind::unicameral,"charter"});
        state.p1_mark_player_country("A",true);
        state.p4_register_party({"WIN","A","A-C8",1'000'000,true,true});
        seed_campaign_cabinet(state,"A",add_worker(gh,20),"WIN","WIN");
        const auto day=daily::to_day_index({2000,1,1});
        state.p4_seed_contest({"POLL","A","national","law",P4Office::head_of_state,
            P4BallotMethod::plurality,P4TermMode::restart_after_poll,48,1'000'000,1,day,day});
        state.p4_seed_contest({"MAYOR","A","S","law",P4Office::local_head,
            P4BallotMethod::plurality,P4TermMode::fixed_cycle,24,1'000'000,1,day+20,day+20});
        check(state.p4_eligible("MAYOR")==0&&state.p4_eligible("POLL")==20,
              "local executive included other regions");
        auto republic=daily::World::adopt(std::move(gh),12);
        phasegh::World::Plan order;
        order[9].push_back([day](phasegh::Stage& s) {
            s.phase_c().appoint_minister("A","H","finance","A-C11",day);
        });
        republic.advance_day(order);
        check(core(republic).executive_head("A")=="H","elected head took office early");
        republic.advance_day();
        check(core(republic).executive_head("A")=="A-C8"&&
              core(republic).state_head("A")=="A-C8"&&
              core(republic).ministry("A","finance").holder!="A-C8"&&
              core(republic).ministry("A","finance").pending.empty()&&
              core(republic).p4_contest("MAYOR").next_poll_day==day+20,
              "national executive turnover rewrote a local term or kept the old mandate");
    }
    {
        auto trial=opening(G::presidential_republic,true,true,true);
        const auto request=[&](bool establish) {
            phasegh::World::Plan order;
            order[9].push_back([establish,day=trial.day_index()](phasegh::Stage& s){
                s.phase_c().order_department("A","H","education",establish,day);
            });
            trial.advance_day(order);
        };
        request(false);
        check(core(trial).ministry("A","education").enabled,"merged on the proposal day");
        auto copy=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(trial));
        trial.advance_day();copy.advance_day();
        const auto unit=core(trial).ministry("A","education");
        check(!unit.enabled&&unit.owner=="interior"&&unit.can_organize&&unit.served==100&&
              core(trial).regional_effect_ppm("A",P1InstitutionKind::education,"state_education_access_add","R")==125'000&&
              daily::SnapshotCodec::encode(trial)==daily::SnapshotCodec::encode(copy),
              "merge lost mandate or service on replay");
        request(true);
        trial.advance_day();
        check(core(trial).ministry("A","education").holder=="A-C3"&&
              core(trial).career("A-C3")->days.at("education")==2,"split invented tenure");
        const auto welfare=core(trial).ministry("A","welfare");
        check(!welfare.enabled&&!welfare.can_organize&&!welfare.has_work&&welfare.owner.empty(),
              "welfare department exists without a statute");
        const auto& f=*portfolio("foreign");
        check(office_name("KOR",G::monarchy,1895,f).title=="외부대신"&&
              office_name("KOR",G::presidential_republic,1895,f).title=="외교부장관"&&
              office_name("JAP",G::monarchy,1895,f).title=="외무대신"&&
              office_name("A",G::council_republic,1895,f).short_title=="외교위원","office title rules");
    }
    {
        // Dated legislative fixtures still use the real sponsor, chamber,
        // promulgation, next-day law and organizational review.
        p0::DailyGame game(economy::start(),economy::policies());
        const auto& world=game.world();
        const auto enact=[&](std::string choice,bool appoint=false) {
            phasegh::World::Plan plan;
            plan[9].push_back([choice,appoint,today=world.day_index()](phasegh::Stage& s) {
                auto& state=s.phase_c();
                if(appoint)state.appoint_minister("A","HEAD","welfare","A-C12",today);
                P2Bill bill;
                bill.id="law:"+choice;bill.country="A";bill.proposer="HEAD";
                bill.legal_basis="valley:charter";bill.effective_day=today+1;
                bill.proposed_base={"statute:"+choice,"A","welfare","national",choice,"valley:charter"};
                state.p2_submit_bill(bill,today);
                state.p2_approve_bill(bill.id,{});
                state.p2_promulgate_bill(bill.id,"HEAD",today);
            });
            game.advance_day(plan);
            game.advance_day();
        };
        check(!core(world).ministry("A","welfare").can_organize&&
              core(world).ministry("A","welfare").owner=="interior"&&
              core(world).executable_daily_pension("A",5,2)==5,"research required before split only");
        for(int n=0;n<62;++n)game.advance_day();
        check(core(world).ministry("A","welfare").can_organize,"funded public study never effective");
        phasegh::World::Plan setup;
        setup[9].push_back([today=world.day_index()](phasegh::Stage& s) {
            s.phase_c().order_department("A","HEAD","welfare",true,today);
        });
        game.advance_day(setup);
        game.advance_day();
        check(core(world).ministry("A","welfare").holder=="A-C5","social minister missing");
        enact("poor_laws",true);
        check(!core(world).ministry("A","welfare").enabled&&
              core(world).ministry("A","welfare").pending.empty()&&
              core(world).ministry("A","welfare").holder.empty()&&
              core(world).career("A-C5")->days.at("welfare")==2,"repeal left appointment or erased tenure");
        check(!core(world).ministry("A","welfare").law_ok&&
              core(world).ministry("A","welfare").owner=="interior"&&
              !core(world).executable_daily_pension("A",5,2),"poor laws retained old age benefits");
        enact("no_social_security");
        const auto office=core(world).ministry("A","welfare");
        check(!office.has_work&&office.owner.empty()&&!office.served&&
              !core(world).p1_institution_capacity("PENSION").legal_slots,
              "repeal kept welfare services");
    }
    {
        phasegh::World engine(24000);
        auto& geo=engine.seed_geography();
        for(int n=1;n<=2;++n) {
            const std::string region=n==1?"R":"S";
            geo.seed_province(n,region,"A");
            geo.seed_unit(10+n,"A",region);
            geo.seed_assignment(n,10+n);
        }
        auto& d=geo.seed_core();
        auto& c=d.seed_core();
        c.seed_actor("A",1'000);
        c.seed_actor("CLINIC",200);
        c.seed_government("A","H","H",5,3);
        c.seed_p1_constitution("A",{G::monarchy,P1PowerDistribution::autocracy,
                                  P1LegislatureKind::none,"charter"});
        c.p1_mark_player_country("A",true);
        c.p1_set_incorporation("R",true);c.p1_set_incorporation("S",true);
        c.p2_seed_base({"HOSP","A","health_system","national","public_health_insurance","charter"});
        auto& pop=c.seed_population();
        const auto residents=add_worker(engine,50'000);
        const auto other=pop.household_profile({"S","mixed","shared",1});
        const auto job=pop.economic_profile({"S","worker","wage","employee",pop.default_education()});
        const auto demo=pop.demographic_profile({"S",23700,phaseb::Sex::female,"culture","faith",
                         "citizen","free",pop.default_health(),phaseb::Service::civilian});
        pop.seed_population(demo,job,other,50'000,2);
        pop.hire(residents,5'000,"CLINIC","worker",31,{});
        c.seed_public_institution("CARE","CLINIC","R","medicine",50'000,10);
        c.seed_stock("CLINIC","R","medicine",25'000);
        c.seed_p1_institution("A","CARE",P1InstitutionKind::healthcare,0);
        seed_campaign_cabinet(c,"A",residents);
        c.seed_character_trait("A-C1","physician");
        c.seed_character_trait("A-C1","administrator");
        d.seed_administrative_studies();
        d.seed_knowledge("CLINIC","public_health",phased::KnowledgeLevel::usable);
        constexpr auto key="state_mortality_mult";
        constexpr auto kind=P1InstitutionKind::healthcare;
        check(!c.ministry("A","health").can_organize&&c.ministry("A","health").owner=="interior"&&
              c.regional_effect_ppm("A",kind,key,"R")==-30'000&&
              !c.regional_effect_ppm("A",kind,key,"S")&&
              c.institutional_effect_ppm("A",kind,key)==-15'000,
              "private study, medicine or regional coverage leaked");
        const auto before=c.p1_bureaucracy("A").institution_cost;
        d.seed_knowledge("A","public_health",phased::KnowledgeLevel::usable);
        c.seed_department("A","health");
        check(c.ministry("A","health").holder=="A-C4"&&
              c.regional_effect_ppm("A",kind,key,"R")==-30'000&&
              c.p1_bureaucracy("A").institution_cost==before+1,"administration loss or dual holders");
    }
    auto w=opening(G::presidential_republic,true,true,true);
    const auto& c=core(w);
    const auto m=c.ministry("A","education");
    check(!c.separate_executive("A")&&c.executive_head("A")=="H"&&
          m.holder=="A-C3"&&m.capacity==100&&m.served>20&&m.served<=100&&
          c.institutional_effect_ppm("A",P1InstitutionKind::education,
             "state_education_access_add")>0&&!c.ministry("A","police").enabled,
          "presidency or continuous school service failed");
    const auto school=c.p2_catalog_modifier_value("A","state_education_access_add",5);
    check(std::abs(school-0.150*m.operation_ppm/1'000'000)<0.000001&&
          school==c.p2_catalog_modifier_value("A","state_education_access_add",1),
          "flat/legacy/institutional school effect counted twice");
    const auto nominate=[&](std::string actor,std::string person) {
        phasegh::World::Plan plan;
        plan[9].push_back([actor,person,day=w.day_index()](phasegh::Stage& s) {
            s.phase_c().appoint_minister("A",actor,"education",person,day);
        });
        w.advance_day(plan);
    };
    const auto original=daily::SnapshotCodec::encode(w);
    for(const auto& actor:{"PM","H"}) {
        bool rejected=false;
        try {nominate(actor,std::string(actor)=="H"?"A-C8":"A-C11");}
        catch(const std::exception&){rejected=true;}
        check(rejected&&daily::SnapshotCodec::encode(w)==original,
              "nominal premier or duplicate holder authorized");
    }
    nominate("H","A-C11");
    check(core(w).ministry("A","education").pending=="A-C11"&&
          core(w).ministry("A","education").holder==m.holder,"same-day appointment");
    auto resumed=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(w));
    w.advance_day();resumed.advance_day();
    check(core(w).ministry("A","education").holder=="A-C11"&&
          core(w).ministry("A","education").served==m.served&&
          core(w).institutional_effect_ppm("A",P1InstitutionKind::education,"state_education_access_add")==125'000&&
          daily::SnapshotCodec::encode(w)==daily::SnapshotCodec::encode(resumed),
          "appointment lost on reload or trait altered seat capacity");
    {
        auto trained=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(w));
        for(int day=1;day<365;++day)trained.advance_day();
        const auto* record=core(trained).career("A-C11");
        check(record&&record->days.at("education")==365&&record->traits.contains("educator")&&
              record->traits.contains("administrator")&&
              core(trained).institutional_effect_ppm("A",P1InstitutionKind::education,
                  "state_education_access_add")==150'000,
              "earned specialty did not follow verified term of office");
    }
    phasegh::World::Plan exile;
    exile[9].push_back([](phasegh::Stage& s){
        s.phase_c().p1_set_political_exile("A-C11",true);
    });
    w.advance_day(exile);
    check(core(w).ministry("A","education").holder.empty(),"exile kept portfolio");
    w.advance_day();
    check(core(w).ministry("A","education").holder=="A-C3","no eligible replacement");
}
