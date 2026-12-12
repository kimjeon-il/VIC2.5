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
        if(modern)seed_campaign_cabinet(c,"A",residents);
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
    auto w=opening(G::presidential_republic,true,true,true);
    const auto& c=core(w);
    const auto m=c.ministry("A","education");
    check(!c.separate_executive("A")&&c.executive_head("A")=="H"&&
          m.holder=="A-C3"&&m.capacity==100&&m.served>20&&m.served<=100&&
          c.institutional_effect_ppm("A",P1InstitutionKind::education,
             "state_education_access_add")>0&&!c.ministry("A","police").enabled,
          "presidency or continuous school service failed");
    const auto school=c.p2_catalog_modifier_value("A","state_education_access_add",5);
    check(std::abs(school-0.625*m.operation_ppm/1'000'000)<0.000001&&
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
          core(w).ministry("A","education").served<m.served&&
          daily::SnapshotCodec::encode(w)==daily::SnapshotCodec::encode(resumed),
          "appointment lost on reload or skill ignored");
    phasegh::World::Plan exile;
    exile[9].push_back([](phasegh::Stage& s){
        s.phase_c().p1_set_political_exile("A-C11",true);
    });
    w.advance_day(exile);
    check(core(w).ministry("A","education").holder.empty(),"exile kept portfolio");
    w.advance_day();
    check(core(w).ministry("A","education").holder=="A-C3","no eligible replacement");
}
