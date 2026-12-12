#pragma once
#include "vic25/p0_daily.hpp"
#include "vic25/campaign_cabinet.hpp"

namespace vic25::economy {
inline constexpr auto origin="panel:industrial-economy-v1:A";
inline constexpr auto scenario="industrial-economy-v1";
inline constexpr auto district="VALLEY";
inline constexpr auto outputs=std::array{"steel","tools","clothes","groceries","furniture"};

inline p0::Policies policies() {
    p0::Policies p;
    p.player_controlled_countries.insert("A");
    p.adaptive_households=true;
    p.daily_food_units_per_person=0;
    p.monthly_clothing_units_per_person=0;
    p.household_basket={{"groceries","",4,0},{"clothes","",2,1},{"coal","",1,2,true}};
    p.sovereign_financing.push_back({"A","SAVINGS",3650,500,3650,3650,100'000,90});
    p.public_budget.push_back({"A","CIVIL",35,0});
    p.old_age_pensions.push_back({"A",5});
    for(const auto* good:outputs)
        p.registered_dividend_reserves.emplace(std::string("WORKS:")+good,20'000);
    p.gate_local_input_procurement_by_production=true;
    return p;
}

// One explicit opening balance sheet. No daily grants, price subsidies,
// automatic technology grants or replacement goods after initialization.
inline daily::World start(bool failed_harvest=false) {
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    geo.set_dataset(origin);
    geo.seed_province(1,district,"A");
    geo.seed_unit(1,"A",district);
    geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",0);c.seed_actor("SAVINGS",4150);c.seed_actor("CIVIL",31);
    c.seed_government("A","HEAD","HEAD",5,3);
    c.seed_p1_constitution("A",{phasec::P1GovernancePrinciple::monarchy,
        phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,
        "valley:charter"});
    c.p1_mark_player_country("A",true);
    c.p1_set_incorporation(district,true);
    const auto statute=[&](const std::string& group,const std::string& choice) {
        phasec::P2BaseLaw law;
        law.id="A:"+group;law.country="A";law.domain=group;
        law.scope="national";law.base_choice="law_"+choice;
        law.legal_basis="valley:charter";
        c.p2_seed_base(law);
    };
    statute("economic_system","interventionism");
    statute("taxation","proportional_taxation");
    statute("bureaucracy","appointed_bureaucrats");
    statute("welfare","old_age_pension");
    c.seed_country_income_tax("A",100'000);
    d.seed_standard_industries();
    auto& pop=c.seed_population();
    phaseb::Education training;
    training.literacy=65;training.occupational_skill=65;
    auto general=training;
    general.occupational_skill=15;
    const auto employee=pop.economic_profile(
        {district,"worker","wage","employee",pop.education_profile(general)});
    const auto demo=pop.demographic_profile({district,23700,phaseb::Sex::female,
        "valley","local","citizen","free",pop.default_health(),phaseb::Service::civilian});
    phaseb::Id serial=1;
    const auto staff=[&](const std::string& owner,phaseb::People n) {
        const auto home=pop.household_profile({district,owner,"shared",n});
        const auto technicians=owner=="UTILITY"?n/2:
            owner.starts_with("WORKS:")&&owner!="WORKS:furniture"?n/10:0;
        const auto resident=pop.seed_population(demo,employee,home,n-technicians,serial++);
        c.seed_actor("HH:"+std::to_string(home),n*40);
        if(owner=="SOURCE:grain")phasec::seed_campaign_cabinet(c,"A",resident);
        if(owner=="SEEKERS") {
            // One existing adult works for the funded civilian provider.
            // Transfer a month's opening float from the grain enterprise.
            pop.hire(resident,1,"CIVIL","worker",31,{});
            c.seed_public_institution("PENSION","CIVIL",district,"paper",20,20);
            c.seed_p1_institution("A","PENSION",phasec::P1InstitutionKind::welfare,0);
            return;
        }
        c.seed_actor(owner,failed_harvest&&owner=="WORKS:groceries"?0:n*4200-(owner=="SOURCE:grain"?31:0));
        if(owner.starts_with("WORKS:"))
            c.seed_shares("company:"+owner,"HH:"+std::to_string(home),100);
        pop.hire(resident,n-technicians,owner,"worker",310,{});
        if(technicians) {
            const auto profession=owner=="WORKS:steel"||owner=="UTILITY"?"engineer":"machinist";
            const auto specialist=pop.economic_profile(
                {district,profession,"wage","employee",pop.education_profile(training)});
            const auto crew=pop.seed_population(demo,specialist,home,technicians,serial++);
            phaseb::JobRequirements req;
            req.minimum_skill=30;
            pop.hire(crew,technicians,owner,profession,310,req);
        }
    };
    staff("SEEKERS",4);
    // The office must employ a real official, pay wages and consume paper.
    c.seed_public_institution("OFFICE","A",district,"paper",1,1);
    c.seed_p1_institution("A","OFFICE",phasec::P1InstitutionKind::administration,1);
    c.seed_production_facility("REGISTRY","A",district,1);
    c.p1_register_office({"OFFICE","REGISTRY",phasec::P1OfficeMethod::horizontal,1,1});
    // Twenty-four of the original 120 sheets go to the commissioned surveys.
    c.seed_stock("A",district,"paper",96);
    c.seed_market(district,"paper",12,10,16,10);
    const auto official=pop.economic_profile(
        {district,"bureaucrat","wage","employee",pop.education_profile(training)});
    const auto household=pop.household_profile({district,"staff","shared",1});
    c.seed_actor("HH:"+std::to_string(household),40);
    pop.hire(pop.seed_population(demo,official,household,1,serial++),1,"A","bureaucrat",310,{});
    const auto retired=pop.economic_profile(
        {district,"worker","inactive","retired",pop.default_education()});
    const auto elder=pop.demographic_profile({district,23160,phaseb::Sex::female,
        "valley","local","citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto elders=pop.household_profile({district,"retired","shared",2});
    c.seed_actor("HH:"+std::to_string(elders),100);
    pop.seed_population(elder,retired,elders,2,serial++);
    struct Source {std::string good,type;int workers;bool renewable;};
    for(const auto& src:std::array<Source,8>{{
        {"grain","wheat_farms",16,true},{"fabric","cotton_plantations",9,true},
        {"dye","dye_plantations",2,true},{"sugar","sugar_plantations",6,true},
        {"wood","logging_camps",10,true},{"coal","coal_mines",8,false},
        {"iron","iron_mines",14,false},{"copper","copper_mines",2,false}}}) {
        const auto owner="SOURCE:"+src.good;
        staff(owner,src.workers);
        const auto title=(src.renewable?"land:":"mining_right:")+src.good;
        c.seed_shares(title,owner,1);
        phased::ResourceSite s;
        s.site="FIELD:"+src.good;s.owner=owner;s.region=district;
        s.id=src.good;s.good=src.good;s.renewable=src.renewable;
        s.monthly_capacity=src.workers*30;
        const bool depleted=failed_harvest&&src.good=="grain";
        if(s.renewable) {
            s.carrying_capacity=s.monthly_capacity*2;
            s.standing_biomass=depleted?0:s.carrying_capacity;
            s.renewal_per_month=depleted?0:s.monthly_capacity;
        }
        geo.seed_building_in_province(s.site,owner,1,src.workers*34,
            "vic3_115.rural."+src.type,title);
        d.seed_building_resource_site(s);
        c.seed_market(district,src.good,12,11,14,src.workers*5);
        if(!depleted)c.seed_stock(owner,district,src.good,src.workers*3);
    }
    struct Line {std::string good,type,upgrade;int workers,price,target;};
    for(const auto& line:std::array<Line,5>{{
        {"engines","motor_industries","",10,48,24},
        {"steel","steel_mills","converter",10,30,36},
        {"tools","tooling_workshops","machined",10,60,24},
        {"clothes","textile_mills","power_loom",10,27,56},
        {"groceries","food_industries","leavened",20,26,86}}}) {
        const auto firm="WORKS:"+line.good;
        staff(firm,line.workers);
        c.seed_market(district,line.good,line.price,line.price-2,line.price+3,line.target);
        if(!(failed_harvest&&line.good=="groceries"))
            c.seed_stock(firm,district,line.good,line.target/2);
        geo.seed_building_in_province(line.good,firm,1,line.workers*4,
            "vic3_115.urban."+line.type);
        std::map<std::string,Quantity> stock;
        for(const auto& m:phased::industry_methods()) {
            const bool electric=m.key=="arc"||m.key=="electric_sewing";
            if(m.building!=line.type||(!m.technology.empty()&&m.key!=line.upgrade&&!electric))continue;
            if(!m.technology.empty()) {
                d.seed_technology({m.technology,{},false});
                d.seed_knowledge(firm,m.technology,phased::KnowledgeLevel::usable);
            }
            d.seed_building_recipe(m.recipe(line.good));
            for(const auto& in:phased::recipe_input_totals(m.recipe(line.good)))
                stock[in.good]=std::max(stock[in.good],in.per_unit*3);
        }
        for(const auto& [good,units]:stock)
            if(!(failed_harvest&&good=="grain"))c.seed_stock(firm,district,good,units);
    }
    staff("UTILITY",4);
    geo.seed_building_in_province("station","UTILITY",1,62,
        "vic3_115.development.power_plants");
    d.seed_technology({"steam_turbine",{},false});
    d.seed_knowledge("UTILITY","steam_turbine",phased::KnowledgeLevel::usable);
    d.seed_power_grid(district,{"station","turbine",10,1,22});
    for(const auto& row:phased::generator("turbine").materials)
        c.seed_stock("UTILITY",district,row.good,row.per_unit*3);
    // A blueprint alone creates no facility. The client competes for labor,
    // keeps a cash reserve and pays for verified work before commissioning.
    staff("BUILDER",2);
    // The existing survey staff share labor and inputs with construction.
    // This late industrial trial starts with the prerequisites, not the result.
    c.seed_stock("BUILDER",district,"paper",24);
    c.seed_production_facility("SURVEY","BUILDER",district,31);
    d.seed_administrative_studies();
    for(const auto* prior:{"modern_administration","statistics","labor_administration"}) {
        d.seed_knowledge("BUILDER",prior,phased::KnowledgeLevel::usable);
        d.seed_knowledge("A",prior,phased::KnowledgeLevel::usable);
    }
    for(const auto& rule:phasec::departments) {
        if(rule.technology.empty()||rule.id=="labor")continue;
        d.seed_research({"A:study:"+std::string(rule.id),"BUILDER","A","SURVEY",district,
                         "paper",std::string(rule.technology),1,rule.id=="welfare"?8:4,0,0,1,1});
    }
    c.seed_stock("BUILDER",district,"steel",6);
    phased::ConstructionProject annex;
    annex.id="BAKERY-ANNEX";annex.client="WORKS:groceries";annex.contractor="BUILDER";
    annex.region=district;annex.material_good="steel";annex.target_site="annex";
    annex.work_required=6;annex.material_per_work=1;annex.workers_per_work=2;
    annex.target_capacity=31;annex.cash_price_per_work=55;
    geo.seed_building_construction_in_province(annex,1,"vic3_115.urban.food_industries");
    for(const auto& m:phased::industry_methods())
        if(m.key=="bakery"||m.key=="leavened")d.seed_building_recipe(m.recipe("annex"));
    staff("WORKS:furniture",8);
    geo.seed_building_in_province("furniture","WORKS:furniture",1,124,
         "vic3_115.urban.furniture_manufacturies");
    phased::IndustryRecipe fittings;
    fittings.id="fittings";fittings.site="furniture";fittings.industry_class="MANU";
    fittings.inputs={{"wood",2},{"tools",1}};fittings.outputs={{"furniture",45}};
    fittings.workers_per_batch=2;
    d.seed_building_recipe(fittings);
    c.seed_market(district,"furniture",3,3,4,180);
    c.seed_stock("WORKS:furniture",district,"wood",8);
    c.seed_stock("WORKS:furniture",district,"tools",4);
    return daily::World::adopt(std::move(engine),1153,origin);
}
} // namespace vic25::economy
