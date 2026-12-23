#pragma once
#include "vic25/daily_time.hpp"
#include "vic25/campaign_cabinet.hpp"

namespace vic25::aggregate {
// Two fictional states with differentiated resource endowments and a
// price-taking overseas market. Parameters are scenario data.
struct Opening {
    Q cash{260000},funds{180000},bank{150000},foreign{900000};
    bool blockade{},disconnected{},scarcity{},failure{};
    int rail{};
    bool diverse{true};
    bool diplomatic_counterpart{};
    phasec::WageTaxLevel taxes{phasec::WageTaxLevel::low};
    std::string economic_system{"interventionism"},taxation{"proportional_taxation"},
                land{"tenant_farmers"},welfare{"old_age_pension"};
};
inline daily::World start(const Opening& opening={}) {
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    geo.set_dataset(origin);
    for(int k=0;k<2;++k){
        geo.seed_province(k+1,regions[k],"A");
        geo.seed_unit(k+1,"A",regions[k]);
        geo.seed_assignment(k+1,k+1);
    }
    if(opening.diplomatic_counterpart){
        geo.seed_province(3,"FOREIGN","B");
        geo.seed_unit(3,"B","B-ROOT");geo.seed_assignment(3,3);
    }
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    if(opening.diplomatic_counterpart){
        c.seed_actor("B",0);
        c.seed_government("B","HEAD_B","PM_B",5,3);
        c.seed_p1_constitution("B",{phasec::P1GovernancePrinciple::monarchy,
            phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,"foreign:charter"});
        c.p2_seed_base({"B:trade-policy","B","trade_policy","national","law_protectionism","foreign:charter"});
    }
    c.seed_actor("A",opening.cash);
    c.seed_government("A","HEAD","HEAD",5,3);
    c.seed_p1_constitution("A",{phasec::P1GovernancePrinciple::monarchy,
        phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,"valley:charter"});
    c.p1_mark_player_country("A",true);
    for(auto region:regions)c.p1_set_incorporation(region,true);
    const auto statute=[&](const std::string& group,const std::string& choice){
        phasec::P2BaseLaw law;
        law.id="A:"+group;law.country="A";law.domain=group;
        law.scope="national";law.base_choice="law_"+choice;law.legal_basis="valley:charter";
        c.p2_seed_base(law);
    };
    statute("distribution_of_power","autocracy");
    statute("economic_system",opening.economic_system);
    statute("taxation",opening.taxation);
    statute("bureaucracy","appointed_bureaucrats");
    statute("welfare",opening.welfare);
    statute("education_system","public_schools");
    statute("health_system","public_health_insurance");
    statute("land_reform",opening.land);
    statute("trade_policy","protectionism");
    statute("migration","no_migration_controls");
    if(opening.diverse){
        statute("slavery","slavery_banned");
        statute("citizenship","cultural_exclusion");
        statute("church_and_state","freedom_of_conscience");
        c.p2_seed_culture({"valley",{"river"},{"inland"},{"valley_tongue"},{"central"},{"valley_custom"},{"VALLEY"}});
        c.p2_seed_culture({"coastal",{"coast"},{"maritime"},{"coast_tongue"},{"central"},{"port_custom"},{"PORT"}});
        c.p2_seed_religion({"local",{"river_faith"},{"inland"}});
        c.p2_seed_religion({"tide",{"tide_faith"},{"maritime"}});
        c.p2_seed_religion({"atheist",{},{}});
        c.p2_seed_national_identity({"A",{"valley"},{"local"}});
        d.seed_technology({"rationalism",{},false});
        d.seed_technology({"empiricism",{"rationalism"},false});
        for(auto tech:{"rationalism","empiricism"})d.seed_knowledge("A",tech,phased::KnowledgeLevel::usable);
    }
    c.seed_country_wage_tax_level("A",opening.taxes);
    d.seed_administrative_studies();
    d.seed_technology({"mechanization",{"statistics"},false});
    d.seed_technology({"surveying",{"mechanization"},false});
    for(const auto* topic:{"modern_administration","statistics","labor_administration"})
        d.seed_knowledge("A",topic,phased::KnowledgeLevel::usable);
    Nation n;
    n.pool=opening.funds;n.liquidity=opening.bank;n.foreign=opening.foreign;
    n.sea.cut=opening.blockade;n.inland.cut=opening.disconnected;
    for(int f=0;f<companies;++f){
        auto& firm=n.firms[f];
        if(f==entrant)continue;
        firm.active=true;firm.cash=f==state?0:f==industrial||f==consumer?240000:105000;firm.generation=1;
    }
    n.firms[consumer].parent=industrial;n.firms[consumer].parent_pct=15;
    n.firms[utility].public_pct=35;n.firms[state].public_pct=100;
    if(opening.failure)n.firms[consumer].cash=0;
    for(int i=0;i<goods;++i)n.market[i].price=base[i];
    auto& b=c.seed_population();
    for(int k=0;k<2;++k){
        auto& r=n.states[k];
        r.arable=k?9:26;r.iron=k?0:14;r.timber=k?3:12;r.petroleum=k?4:9;r.fishing=k?9:0;
        r.rail=k?0:opening.rail;r.ports=r.ships=k?2:0;
        for(int i=0;i<goods;++i)r.market[i].price=base[i];
        const std::array<int,subsistence+1> levels=k?
            std::array{3,1,1,2,0,0,3,3,2,3,2,1,1,1,1,1,1,1,0}:
            std::array{9,3,3,5,3,0,0,0,2,2,2,1,2,0,1,1,0,0,0};
        const auto id=b.demographic_profile({regions[k],23640,phaseb::Sex::female,
            "valley","local","citizen","free",b.default_health(),phaseb::Service::civilian});
        // Changing a production method must not change the opening population.
        constexpr std::array<Q,2> opening_workers{1278,902};
        Q workers=0;
        for(int i=0;i<groups;++i){
            Q count=1;
            if(i<=subsistence){
                auto& s=r.sites[i];
                s.levels=i==subsistence?r.arable-r.used():levels[i];s.owner=default_owners[i];
                if(opening.scarcity&&i==mine)s.levels=0;
                count=job_capacity(i,s);
                if(!count&&opening.diverse)continue;
                count=std::max<Q>(1,count);
            }else if(i==seekers)count=opening_workers[k]-workers;
            else if(i==owners)count=45;
            else count=workers*11/9;
            if(i<=seekers)workers+=count;
            phaseb::Education ed;
            ed.literacy=i<mill?38:65;ed.occupational_skill=i==seekers?18:55;
            const auto home=b.household_profile({regions[k],names[i],"aggregate",1});
            const auto profile=b.economic_profile({regions[k],opening.diverse?occupation(i,0):professions[i],i>=owners?"inactive":"wage",
                i>=owners?"inactive":"employee",b.education_profile(ed)});
            auto& p=r.pop[i];
            p.site=i;
            p.id=b.seed_population(id,profile,home,count);
            p.cash=count*(i==owners?230:60);
            if(i==owners)p.standard=28;
        }
    }
    if(opening.diverse){
        Rules initial;
        for(int k=0;k<2;++k){
            auto& r=n.states[k];
            for(int i=0;i<groups;++i) {
                auto& p=r.pop[i];
                if(!p.id)continue;
                if(i==owners)p.previous_standard=p.standard;
                if(i!=farm&&i!=seekers&&i!=dependents&&i!=textile&&i!=owners&&i!=fishery)continue;
                auto d=identity(b,p.id);
                const auto part=b.slice(p.id).count*(k?32:12)/100;
                if(!part)continue;
                d.culture="coastal";d.religion="tide";
                relocate(n,b,initial,k,i,k,i,0,part,d);
            }
            // Both communities have landed and commercial owners.
            const auto opening_groups=r.pop.size();
            for(std::size_t j=0;j<opening_groups;++j){
                const auto owner=r.pop[j];
                if(!owner.id||owner.site!=owners)continue;
                const auto landed=b.slice(owner.id).count/4;
                if(landed)relocate(n,b,initial,k,j,k,owners,1,landed,identity(b,owner.id));
            }
        }
    }
    n.population_at_start=b.population();
    c.seed_national_economy(n);
    phasec::seed_campaign_cabinet(c,"A",n.states[0].pop[office].id);
    return daily::World::adopt(std::move(engine),2512,origin);
}
} // namespace vic25::aggregate
