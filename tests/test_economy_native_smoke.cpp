#include "vic25/p0_daily.hpp"
#include "vic25/economy_campaign.hpp"
#include "vic25/daily_snapshot.hpp"
#include <stdexcept>
#include <optional>
#include <string>
using namespace vic25;

static void check(bool ok,const char* msg) {
    if(!ok)throw std::runtime_error(msg);
}
static phaseb::Id add_worker(phasegh::World& gh,phaseb::People count=1) {
    auto& pop=gh.seed_geography().seed_core().seed_core().seed_population();
    const auto h=pop.household_profile({"R","mixed","shared",1});
    const auto e=pop.economic_profile({"R","worker","wage","employee",
                                       pop.default_education()});
    const auto d=pop.demographic_profile({"R",gh.month()-300,
        phaseb::Sex::female,"culture","faith","citizen","free",
        pop.default_health(),phaseb::Service::civilian});
    return pop.seed_population(d,e,h,count);
}
enum class EntryTrial { ordinary, command_founder, command_private, command_public };

static void greenfield_from_real_cash(EntryTrial trial) {
    phasegh::World gh(24000);
    auto& spatial=gh.seed_geography();
    spatial.seed_province(1,"R","A");
    spatial.seed_unit(11,"A","ROOT");
    spatial.seed_assignment(1,11);
    auto& c=spatial.seed_core().seed_core();
    c.seed_actor("A",10);
    if(trial==EntryTrial::command_public)c.seed_actor("TREASURY",500);
    c.seed_actor("INVESTOR",500);
    c.seed_actor("BUILDER",20);
    c.seed_market("R","food",15,1,100,1);
    c.seed_market("R","ore",2,1,100,0);
    c.seed_market("R","steel",3,1,100,0);
    c.seed_stock("BUILDER","R","steel",3);
    c.seed_stock("BUILDER","R","ore",4);
    c.seed_government("A","HEAD","PRIME",5,3);
    if(trial==EntryTrial::command_public)c.seed_country_treasury("A","TREASURY");
    if(trial!=EntryTrial::ordinary) {
        c.seed_p1_constitution("A",{phasec::P1GovernancePrinciple::monarchy,
            phasec::P1PowerDistribution::autocracy,phasec::P1LegislatureKind::none,"fixture"});
        c.p2_seed_base({"A:economy","A","economic_system","national",
                        "law_command_economy","fixture"});
        check(c.p2_selected_law("A","economic_system")=="command_economy",
              "command economy not active in fixture");
    }
    const auto slice=add_worker(gh);
    auto& pop=c.seed_population();
    const auto unemp_h=pop.household_profile({"R","unemployed","shared",1});
    const auto unemp=pop.seed_population(pop.slice(slice).key.demographic,
        pop.slice(slice).key.economic,unemp_h,1);
    c.seed_actor("HH:"+std::to_string(pop.slice(unemp).key.household),0);
    const auto household=pop.slice(slice).key.household;
    c.seed_actor("HH:"+std::to_string(household),45);
    pop.hire(slice,1,"BUILDER","worker",10,phaseb::JobRequirements{});
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    policy.allow_endogenous_investment_credit=false;
    p0::IndustryOpportunity opportunity;
    opportunity.id="new-food";
    opportunity.founder="INVESTOR";
    opportunity.new_firm_equity=100;
    opportunity.project.contractor="BUILDER";
    opportunity.project.region="R";
    opportunity.project.material_good="steel";
    opportunity.project.work_required=2;
    opportunity.project.material_per_work=1;
    opportunity.project.workers_per_work=1;
    opportunity.project.cash_price_per_work=10;
    opportunity.project.target_capacity=50;
    opportunity.recipe.inputs={{"ore",1}};
    opportunity.recipe.outputs={{"food",2}};
    opportunity.recipe.workers_per_batch=1;
    opportunity.recipe.capacity_per_batch=1;
    if(trial==EntryTrial::command_private || trial==EntryTrial::command_public) {
        opportunity.new_firm_equity=0;
        opportunity.project.client=trial==EntryTrial::command_public?"TREASURY":"INVESTOR";
    }
    policy.industry_opportunities.push_back(opportunity);
    p0::DailyGame game(daily::World::adopt(std::move(gh),9),policy);
    game.advance_day();
    const auto id="P0:ENTRY:new-food:24000";
    const std::string firm="P0:FIRM:new-food:24000";
    const auto& after=game.world().engine().base().core();
    if(trial==EntryTrial::command_founder || trial==EntryTrial::command_private) {
        check(!after.state().constructions.contains(id) && !after.core().has_actor(firm),
              "command economy authorized a private industry entry");
        check(after.core().cash("INVESTOR")==500,
              "rejected private project debited the investor");
        return;
    }
    check(after.state().constructions.contains(id),"new project not entered");
    if(trial==EntryTrial::command_public) {
        check(after.construction(id).client==after.core().country_treasury("A"),
              "authorized public industry requires the actual treasury");
        game.advance_day();
        const auto& built=game.world().engine().base().core();
        check(built.construction(id).paid_work==1,
              "authorized public industry did not perform paid work");
        return;
    }
    check(after.core().cash("INVESTOR")==400,"founder cash not debited");
    check(after.core().cash(firm)==100,"new firm has fictitious/missing cash");
    check(after.core().shares("company:"+firm,"INVESTOR")==100,
          "founder did not receive real shares");
    // New financed actors, corporate share certificates and unfinished
    // construction must survive the native save/load boundary together.
    const auto snapshot=daily::SnapshotCodec::encode(game.world());
    auto restored=daily::SnapshotCodec::decode(snapshot);
    check(restored.engine().base().core().core().cash(firm)==100 &&
          restored.engine().base().core().core().shares(
              "company:"+firm,"INVESTOR")==100 &&
          restored.engine().base().core().state().constructions.contains(id),
          "new company or real WIP planning lost on save/load");
    p0::DailyGame replay(std::move(restored),policy);
    game.advance_day();
    replay.advance_day();
    check(daily::SnapshotCodec::encode(game.world())==
          daily::SnapshotCodec::encode(replay.world()),
          "the same saved corporate economy must replay deterministically");
    check(game.world().engine().base().core().construction(id).accepted_work==1,
          "new private project did not spend real work and material");
}
static void greenfield_uses_yesterdays_solvent_demand(bool has_ore,bool solvent) {
    phasegh::World gh(24000);
    auto& spatial=gh.seed_geography();
    spatial.seed_province(1,"R","A");
    spatial.seed_unit(11,"A","ROOT");
    spatial.seed_assignment(1,11);
    auto& d=spatial.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",10);
    c.seed_actor("INVESTOR",500);
    c.seed_actor("BUILDER",20);
    c.seed_market("R","food",15,1,100,0);
    c.seed_market("R","ore",2,1,100,0);
    c.seed_market("R","steel",3,1,100,0);
    c.seed_stock("BUILDER","R","steel",3);
    if(has_ore)c.seed_stock("BUILDER","R","ore",4);
    c.seed_government("A","HEAD","PRIME",5,3);
    const auto slice=add_worker(gh);
    auto& pop=c.seed_population();
    const auto unemp_h=pop.household_profile({"R","unemployed","shared",1});
    const auto unemp=pop.seed_population(pop.slice(slice).key.demographic,
        pop.slice(slice).key.economic,unemp_h,1);
    c.seed_actor("HH:"+std::to_string(pop.slice(unemp).key.household),0);
    const auto household=pop.slice(slice).key.household;
    c.seed_actor("HH:"+std::to_string(household),solvent?45:0);
    pop.hire(slice,1,"BUILDER","worker",30,phaseb::JobRequirements{});
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    policy.allow_endogenous_investment_credit=false;
    phased::ConstructionProject project;
    project.id="APPROVED_FOOD";
    project.target_site="FOOD_SITE";
    project.client="INVESTOR";
    project.contractor="BUILDER";
    project.region="R";
    project.material_good="steel";
    project.work_required=2;
    project.material_per_work=1;
    project.workers_per_work=1;
    project.cash_price_per_work=10;
    project.target_capacity=50;
    phased::IndustryRecipe recipe;
    recipe.id="FOOD_RECIPE";
    recipe.site=project.target_site;
    recipe.inputs={{"ore",1}};
    recipe.outputs={{"food",2}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    d.seed_construction(project);
    d.seed_recipe(recipe);
    p0::DailyGame game(daily::World::adopt(std::move(gh),9),policy);
    const auto day1=game.world().day_index();
    const auto opening=daily::SnapshotCodec::encode(game.world());
    check(opening.find("VIC25_PHASEC_DAILY_UNMET_1")==std::string::npos,
          "empty market observation changed the legacy snapshot");
    game.advance_day();
    const auto& id=project.id;
    const auto& after=game.world().engine().base().core();
    check(after.construction(id).accepted_work==0,
          "unsold demand cannot start work before it is observed");
    const auto& market=after.core();
    check(market.market("R","food").unmet==0,
          "previous demand leaked into today's live market");
    check(market.previous_daily_solvent_unmet("R","food",day1+1)==(solvent?1:0),
          "verified solvent demand did not survive market close");
    check(market.previous_daily_solvent_unmet("R","food",day1)==0 &&
          market.previous_daily_solvent_unmet("R","food",day1+2)==0 &&
          market.previous_daily_solvent_unmet("R","food",0)==0,
          "market observation escaped its one-day window");
    const auto snapshot=daily::SnapshotCodec::encode(game.world());
    check((snapshot.find("VIC25_PHASEC_DAILY_UNMET_1")!=std::string::npos)==solvent,
          "only positive unmet demand should be stored in daily snapshots");
    // No new food policy or orders on day two; the retained signal can
    // guide construction but must never create a retroactive household sale.
    policy.daily_food_units_per_person=0;
    auto run_next=[&](daily::World next) {
        p0::DailyGame replay(std::move(next),policy);
        replay.advance_day();
        const auto& final=replay.world().engine().base().core();
        check(final.construction(id).accepted_work==(has_ore&&solvent?1:0),
              "yesterday's demand did not authorize only feasible day-two work");
        check(final.core().previous_daily_solvent_unmet("R","food",day1+2)==0,
              "a zero-unmet day must expire the old observation");
        const auto next_snapshot=daily::SnapshotCodec::encode(replay.world());
        check(next_snapshot.find("VIC25_PHASEC_DAILY_UNMET_1")==std::string::npos,
              "zero-unmet close persisted an obsolete observation");
        return next_snapshot;
    };
    check(run_next(game.world())==run_next(daily::SnapshotCodec::decode(snapshot)),
          "saving discarded previous-day investment demand");
}
static void priority_and_class_demand() {
    phaseb::World pop(24000);
    const auto h=pop.household_profile({"R","mixed","shared",2});
    const auto econ=pop.economic_profile({"R","worker","wage","employee",
                                          pop.default_education()});
    const auto d=pop.demographic_profile({"R",23700,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),
        phaseb::Service::civilian});
    pop.seed_population(d,econ,h,2);
    const std::vector<p0::HouseholdBasketRule> rules{
        {"furniture","employee",31,2}};
    const auto basket=p0::household_daily_needs(pop,1,31,1,31,rules);
    check(basket.at({"R",h,"food"}).quantity==2 &&
          basket.at({"R",h,"food"}).priority==0,"food needs wrong");
    check(basket.at({"R",h,"clothing"}).quantity==2 &&
          basket.at({"R",h,"clothing"}).priority==1,"clothing needs wrong");
    check(basket.at({"R",h,"furniture"}).quantity==2 &&
          basket.at({"R",h,"furniture"}).priority==2,"class basket wrong");
    const auto slice=pop.slices().begin()->first;
    const auto explicit_food=p0::household_daily_needs(
        pop,1,31,1,31,rules,{{slice,"groceries"}});
    check(!explicit_food.contains({"R",h,"food"})&&
          !explicit_food.contains({"R",h,"groceries"})&&
          explicit_food.at({"R",h,"clothing"}).quantity==2,
          "explicit groceries must replace only the default food demand");
}
static void endogenous_hiring_production_and_payroll() {
    phasegh::World gh(24000);
    auto& spatial=gh.seed_geography();
    spatial.seed_province(1,"R","A");
    spatial.seed_unit(11,"A","ROOT");
    spatial.seed_assignment(1,11);
    auto& c=spatial.seed_core().seed_core();
    c.seed_actor("A",1);
    c.seed_actor("GROWER",200);
    c.seed_market("R","food",9,1,100,0);
    c.seed_market("R","ore",1,1,100,0);
    c.seed_production_facility("FARM","GROWER","R",31);
    c.seed_stock("GROWER","R","ore",31);
    c.seed_government("A","HEAD","PRIME",5,3);
    const auto slice=add_worker(gh);
    const auto household=c.seed_population().slice(slice).key.household;
    c.seed_actor("HH:"+std::to_string(household),0);
    phased::IndustryRecipe recipe;
    recipe.id="GRAIN";recipe.site="FARM";
    recipe.inputs={{"ore",1}};
    recipe.outputs={{"food",2}};
    recipe.workers_per_batch=1;recipe.capacity_per_batch=1;
    spatial.seed_core().seed_recipe(recipe);
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    p0::DailyGame game(daily::World::adopt(std::move(gh),8),policy);
    game.advance_day();
    const auto& core=game.world().engine().base().core().core();
    check(core.people().employed(slice)==1,"real unemployed POP not hired");
    check(core.stock("GROWER","R","ore")==30,"factory ignored real inputs");
    check(core.stock("GROWER","R","food")==1,"wage-funded food was not bought");
    check(core.cash("HH:"+std::to_string(household))==0,
          "first-day wage or paid consumption was omitted");
    check(core.cash("GROWER")==200,
          "real wage and goods sale failed to balance");
}

static void migrant_household_can_be_hired_and_buy_food(bool existing_wallet) {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"SOURCE","A");
    geo.seed_province(2,"TARGET","A");
    geo.seed_unit(11,"A","ROOT");
    geo.seed_assignment(1,11);geo.seed_assignment(2,11);
    geo.seed_border(1,2);
    auto& industry=geo.seed_core();
    auto& c=industry.seed_core();
    c.seed_actor("A",1);
    c.seed_actor("GROWER",200);
    c.seed_government("A","HEAD","PRIME",5,3);
    c.seed_market("TARGET","food",1,1,1,0);
    c.seed_market("TARGET","ore",1,1,1,0);
    c.seed_production_facility("FARM","GROWER","TARGET",31);
    c.seed_stock("GROWER","TARGET","ore",31);
    phased::IndustryRecipe recipe;
    recipe.id="GRAIN";recipe.site="FARM";
    recipe.inputs={{"ore",1}};recipe.outputs={{"food",3}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    industry.seed_recipe(recipe);
    auto& pop=c.seed_population();
    const auto origin=pop.household_profile({"SOURCE","mixed","migrant",1});
    const auto target=pop.household_profile({"TARGET","mixed","migrant",0});
    const auto origin_wallet="HH:"+std::to_string(origin);
    const auto target_wallet="HH:"+std::to_string(target);
    c.seed_actor(origin_wallet,17);
    if(existing_wallet)c.seed_actor(target_wallet,0);
    const auto econ=pop.economic_profile({"SOURCE","worker","wage","employee",
                                         pop.default_education()});
    const auto demo=pop.demographic_profile({"SOURCE",23700,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),
        phaseb::Service::civilian});
    pop.seed_population(demo,econ,origin,100);
    const auto settled_home=pop.household_profile({"TARGET","mixed","settled",1});
    auto settled_demo=pop.demographic(demo);settled_demo.region="TARGET";
    auto settled_econ=pop.economic(econ);settled_econ.region="TARGET";
    const auto settled=pop.seed_population(pop.demographic_profile(settled_demo),
        pop.economic_profile(settled_econ),settled_home,1);
    phaseb::DemographyRules rates;
    rates.fertility_ppm=rates.infant_death_ppm=rates.child_death_ppm=0;
    rates.adult_death_ppm=rates.senior_death_ppm=rates.very_old_death_ppm=0;
    rates.illness_incidence_ppm=rates.accident_ppm=rates.training_ppm=0;
    rates.primary_access_ppm=rates.secondary_access_ppm=0;
    rates.tertiary_access_ppm=rates.adult_literacy_access_ppm=0;
    rates.migration_ppm=310'000;
    rates.destination_by_region["SOURCE"]="TARGET";
    c.enable_demography(rates);
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    p0::DailyGame game(daily::World::adopt(std::move(gh),8),policy);
    p0::DailyGame replay(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),policy);
    const auto& core=game.world().engine().base().core().core();
    game.advance_day();replay.advance_day();
    phaseb::Id arrival=0;
    for(const auto& [id,row]:core.people().slices())
        if(row.key.household==target)arrival=id;
    check(arrival&&core.people().slice(arrival).count==1 &&
          core.people().population()==101 && core.cash(origin_wallet)==17,
          "one worker should arrive without creating people or moving savings");
    check(core.has_actor(target_wallet)==existing_wallet,
          "an arrival with no paid work must not create a wallet");
    check(!core.people().job(settled)&&
          !core.has_actor("HH:"+std::to_string(settled_home)),
          "an unseeded local worker is not a migrant payroll exception");
    auto reloaded=p0::DailyGame(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),policy);
    game.advance_day();replay.advance_day();
    reloaded.advance_day();
    const auto* job=core.people().job(arrival);
    check(job&&job->employer=="GROWER"&&job->count==1,
          existing_wallet?"existing-wallet control could not fill a funded vacancy":
                          "a migrated worker without a seeded wallet could not fill a funded vacancy");
    check(core.has_actor(target_wallet)&&core.cash(target_wallet)==0 &&
          core.cash(origin_wallet)==17&&core.cash("GROWER")==200 &&
          core.firm_finance("GROWER").expenses>0 &&
          core.stock("GROWER","TARGET","food")==2 &&
          core.financial().balanced(),
          "migrant wage and food purchase must settle without seeding money");
    check(daily::SnapshotCodec::encode(game.world())==
          daily::SnapshotCodec::encode(replay.world()),
          "migrant hiring and purchases must replay");
    check(daily::SnapshotCodec::encode(game.world())==
          daily::SnapshotCodec::encode(reloaded.world()),
          "recorded arrival must still enable payroll after reload");
}

static void intermediate_goods_are_purchased_not_created() {
    phasegh::World gh(24000);
    auto& spatial=gh.seed_geography();
    spatial.seed_province(1,"R","A");
    spatial.seed_unit(11,"A","ROOT");
    spatial.seed_assignment(1,11);
    auto& c=spatial.seed_core().seed_core();
    c.seed_actor("A",1);
    c.seed_actor("FACTORY",200);
    c.seed_actor("MINE",0);
    c.seed_market("R","food",9,1,100,0);
    c.seed_market("R","ore",1,1,100,0);
    c.seed_stock("MINE","R","ore",5);
    c.seed_production_facility("PLANT","FACTORY","R",31);
    c.seed_government("A","HEAD","PRIME",5,3);
    const auto slice=add_worker(gh);
    const auto house=c.seed_population().slice(slice).key.household;
    c.seed_actor("HH:"+std::to_string(house),0);
    phased::IndustryRecipe recipe;
    recipe.id="PROCESS";recipe.site="PLANT";
    recipe.inputs={{"ore",1}};recipe.outputs={{"food",2}};
    recipe.workers_per_batch=1;recipe.capacity_per_batch=1;
    spatial.seed_core().seed_recipe(recipe);
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    p0::DailyGame game(daily::World::adopt(std::move(gh),8),policy);
    game.advance_day();
    const auto& day1=game.world().engine().base().core().core();
    check(day1.people().employed(slice)==1,"industry did not hire real labor");
    // The first purchase supplies today's run; the late purchase restocks
    // one input that can be used tomorrow. Both must reach the real seller.
    const auto verify_procurement = [&](Quantity expected_batches) {
        const auto& industrial=game.world().engine().base().core();
        const auto& ledger=industrial.core();
        Quantity used_ore=0;
        for(const auto& run:industrial.state().actual_production_runs)
            if(run.recipe=="PROCESS")used_ore+=run.batches;
        const auto factory_ore=ledger.stock("FACTORY","R","ore");
        const auto mine_ore=ledger.stock("MINE","R","ore");
        check(used_ore==expected_batches,"purchased ore did not feed real production");
        check(factory_ore+mine_ore+used_ore==5,
              "same-region input procurement created or lost ore");
        check(ledger.cash("MINE")==5-mine_ore,
              "mine did not receive actual payment for the ore sold");
    };
    check(day1.stock("FACTORY","R","ore")==1 && day1.stock("MINE","R","ore")==3,
          "same-day production and replenishment did not each buy one input");
    verify_procurement(1);
    game.advance_day();
    verify_procurement(2);
}
// Both outputs are real catalog-bound manufactured goods; a daily test
// with only legacy "food" does not exercise either consumer market.
static void real_food_and_textile_sales(bool legacy_quotes,bool custom_goods=false) {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(11,"A","ROOT");
    geo.seed_assignment(1,11);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",0);
    c.seed_government("A","HEAD","PRIME",5,3);
    c.seed_actor("FOOD_CO",200);
    c.seed_actor("TEXTILE_CO",200);
    c.seed_market("R","grain",1,1,100,0);
    c.seed_market("R","fabric",1,1,100,0);
    c.seed_market("R","groceries",9,1,100,0);
    c.seed_market("R","clothes",8,1,100,0);
    if(legacy_quotes) {
        c.seed_market("R","food",9,1,100,0);
        c.seed_market("R","clothing",8,1,100,0);
    }
    c.seed_stock("FOOD_CO","R","grain",2);
    c.seed_stock("TEXTILE_CO","R","fabric",2);
    d.seed_standard_industries();
    d.seed_building_facility("FOOD","FOOD_CO","R",31,
                            "vic3_115.urban.food_industries");
    d.seed_building_facility("TEXTILE","TEXTILE_CO","R",31,
                            "vic3_115.urban.textile_mills");
    phased::IndustryRecipe r;
    r.id="PROCESS";r.site="FOOD";r.industry_class="MANU";
    r.inputs={{"grain",1}};r.outputs={{"groceries",3}};
    r.workers_per_batch=1;
    d.seed_building_recipe(r);
    r.id="WEAVE";r.site="TEXTILE";
    r.inputs={{"fabric",1}};r.outputs={{"clothes",3}};
    d.seed_building_recipe(r);
    const auto food_worker=add_worker(gh);
    auto& people=c.seed_population();
    const auto& first=people.slice(food_worker);
    const auto home=first.key.household;
    const auto economic=first.key.economic;
    const auto second=people.demographic_profile({"R",gh.month()-330,
        phaseb::Sex::male,"culture","faith","citizen","free",
        people.default_health(),phaseb::Service::civilian});
    const auto textile_worker=people.seed_population(second,economic,home,1,2);
    const auto wallet="HH:"+std::to_string(home);
    c.seed_actor(wallet,0);
    people.hire(food_worker,1,"FOOD_CO","worker",620,{});
    people.hire(textile_worker,1,"TEXTILE_CO","worker",620,{});
    p0::Policies policies;
    policies.monthly_clothing_units_per_person=31;
    if(custom_goods)policies.household_basket={
        {"groceries","employee",31,0},{"clothes","employee",31,1}};
    p0::DailyGame game(daily::World::adopt(std::move(gh),17),policies);
    p0::DailyGame replay(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),policies);
    game.advance_day();replay.advance_day();
    const auto& live=game.world().engine().base().core().core();
    check(live.stock("FOOD_CO","R","grain")==1&&
          live.stock("TEXTILE_CO","R","fabric")==1,
          "catalog-bound plants did not run real-input production");
    if(!legacy_quotes||custom_goods) {
        check(live.stock("FOOD_CO","R","groceries")==1&&
              live.stock("TEXTILE_CO","R","clothes")==1,
              "household demand did not buy both real catalog products");
        check(live.cash(wallet)==2&&live.cash("FOOD_CO")==198&&
              live.cash("TEXTILE_CO")==196&&live.cash("A")==4,
              "the two wages, sales and tax did not conserve household, firm and treasury cash");
        check(live.regional_food_grievances().empty(),
              "fulfilled groceries falsely left a second legacy food gap");
    } else {
        check(live.stock("FOOD_CO","R","groceries")==1&&
              live.stock("TEXTILE_CO","R","clothes")==3&&live.cash(wallet)==18&&
              live.cash("A")==4,
              "basic food should substitute without opening a second clothing need");
        check(live.regional_food_grievances().empty(),
              "fulfilled groceries should not leave a separate legacy food gap");
    }
    check(daily::SnapshotCodec::encode(game.world())==
          daily::SnapshotCodec::encode(replay.world()),
          "catalog household demand changed after save and restore");
}
static void grocery_shortage_cannot_cancel_a_different_goods_tariff() {
    for(const bool legacy_need:{false,true}) {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"R","A");
        geo.seed_unit(11,"A","ROOT");
        geo.seed_assignment(1,11);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",0);
        c.seed_government("A","HEAD","PRIME",5,3);
        c.seed_market("R","food",9,1,100,0);
        c.seed_market("R","groceries",9,1,100,0);
        gh.seed_tariff("A","food",100'000);
        const auto slice=add_worker(gh);
        const auto home=c.people().slice(slice).key.household;
        c.seed_actor("HH:"+std::to_string(home),100);
        p0::Policies p;
        p.monthly_clothing_units_per_person=0;
        if(!legacy_need)p.household_basket={{"groceries","employee",62,0}};
        else p.daily_food_units_per_person=2;
        p0::DailyGame game(daily::World::adopt(std::move(gh),29),p);
        game.advance_day();
        check(game.world().engine().base().core().core()
                  .regional_food_grievances().at("R")==1,
              "both physical foods must register genuine deprivation");
        game.advance_day();
        check(game.world().engine().diplomacy().tariffs.at({"A","food"}).ppm==
              (legacy_need?0:100'000),
              "mixed-market relief must follow observed need for the tariffed good");
    }
}
static void staple_food_substitutes_share_one_need() {
    struct Case { Quantity available_food; phasec::Money funds; Quantity expected; };
    for(const Case trial:std::array{Case{4,30,2},Case{1,30,1},Case{4,14,1}}) {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"R","A");
        geo.seed_unit(11,"A","ROOT");
        geo.seed_assignment(1,11);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",0);
        c.seed_government("A","HEAD","PRIME",5,3);
        c.seed_actor("FARM",0);
        c.seed_actor("MILL",0);
        c.seed_market("R","food",9,1,100,0);
        c.seed_market("R","groceries",5,1,100,0);
        c.seed_stock("FARM","R","food",trial.available_food);
        c.seed_stock("MILL","R","groceries",1);
        const auto slice=add_worker(gh);
        const auto wallet="HH:"+std::to_string(c.people().slice(slice).key.household);
        c.seed_actor(wallet,trial.funds);
        p0::Policies p;
        p.daily_food_units_per_person=3;
        p.monthly_clothing_units_per_person=0;
        p0::DailyGame game(daily::World::adopt(std::move(gh),29),p);
        p0::DailyGame replay(daily::SnapshotCodec::decode(
            daily::SnapshotCodec::encode(game.world())),p);
        bool checked_before_close=false;
        phasegh::World::Plan observe{};
        observe[7].push_back([&](phasegh::Stage& stage) {
            const auto& fresh=stage.phase_c();
            const auto& staple=fresh.market("R","food");
            const auto& cheap=fresh.market("R","groceries");
            const Quantity shortfall=trial.available_food==1?1:0;
            check(staple.delivered==trial.expected&&staple.solvent_demand==trial.expected&&
                  staple.unmet==0,"alternative recorded unmet or duplicated demand");
            check(cheap.delivered==1&&cheap.solvent_demand==1+shortfall&&
                  cheap.unmet==shortfall,"cheap food recorded wrong live demand");
            checked_before_close=true;
        });
        game.advance_day(observe);replay.advance_day();
        check(checked_before_close,"the observation must run before market close");
        const auto& live=game.world().engine().base().core().core();
        const auto bought_food=trial.expected;
        check(live.cash("MILL")==5&&live.cash("FARM")==9*bought_food&&
              live.cash(wallet)==trial.funds-5-9*bought_food,
              "one food need should split between the cheaper and fallback sellers");
        check(live.stock("MILL","R","groceries")==0&&
              live.stock("FARM","R","food")==trial.available_food-bought_food,
              "the two purchases must use distinct real inventories without extra demand");
        check(live.regional_food_grievances().contains("R")==(bought_food<2),
              "only combined food shortage may become a regional grievance");
        check(live.previous_daily_solvent_unmet("R","groceries",game.world().day_index())==
                  (trial.available_food==1?1:0)&&
              live.previous_daily_solvent_unmet("R","food",game.world().day_index())==0,
              "only one market should receive the single unmet unit");
        check(daily::SnapshotCodec::encode(game.world())==
              daily::SnapshotCodec::encode(replay.world()),
              "food substitution changed after save and restore");
    }
}
static void substitute_food_sales_redirect_next_day_production() {
    phasegh::World gh(24000);
    auto& spatial=gh.seed_geography();
    spatial.seed_province(1,"R","A");
    spatial.seed_unit(11,"A","ROOT");
    spatial.seed_assignment(1,11);
    auto& c=spatial.seed_core().seed_core();
    c.seed_actor("A",0);
    c.seed_actor("MILL",0);
    c.seed_actor("GROWER",100);
    c.seed_market("R","groceries",5,5,5,0);
    c.seed_market("R","food",9,9,9,2);
    c.seed_market("R","grain",1,1,1,0);
    c.seed_stock("MILL","R","groceries",3);
    c.seed_stock("GROWER","R","food",2);
    c.seed_stock("GROWER","R","grain",10);
    c.seed_production_facility("FARM","GROWER","R",31);
    c.seed_government("A","HEAD","PRIME",5,3);
    const auto slice=add_worker(gh);
    auto& pop=c.seed_population();
    const auto home=pop.slice(slice).key.household;
    c.seed_actor("HH:"+std::to_string(home),100);
    pop.hire(slice,1,"GROWER","worker",31,{});
    phased::IndustryRecipe recipe;
    recipe.id="MORE-FOOD";recipe.site="FARM";
    recipe.inputs={{"grain",1}};recipe.outputs={{"food",2}};
    recipe.workers_per_batch=1;recipe.capacity_per_batch=1;
    spatial.seed_core().seed_recipe(recipe);
    p0::Policies p;
    p.monthly_clothing_units_per_person=0;
    p.daily_food_units_per_person=3;
    p0::DailyGame game(daily::World::adopt(std::move(gh),8),p);
    phasegh::World::Plan observe{};
    std::int64_t cheap=0,alt=0,unmet=0;
    observe[7].push_back([&](phasegh::Stage& stage){
        const auto& market=stage.phase_c();
        cheap=market.market("R","groceries").delivered;
        alt=market.market("R","food").delivered;
        unmet=market.market("R","groceries").unmet+market.market("R","food").unmet;
    });
    game.advance_day(observe);
    auto get=[&]()->const phasec::IntegratedWorld&{return game.world().engine().base().core().core();};
    check(cheap==3&&alt==0&&unmet==0&&get().stock("GROWER","R","grain")==10,
         "producer funded and staffed but shouldn't run on cheap-only day");
    game.advance_day(observe);
    check(cheap==0&&alt==3&&unmet==0&&get().stock("GROWER","R","grain")==9&&
         get().stock("GROWER","R","food")==1,
         "depleted cheap food should redirect forecast to real alternative production and sales");
}
enum class DividendTrial { enabled, disabled, no_title, no_income, indebted, forgiven, reserve };
static void registered_household_dividend(DividendTrial trial) {
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    geo.seed_province(1,"R","A");geo.seed_unit(11,"A","ROOT");geo.seed_assignment(1,11);
    auto& c=geo.seed_core().seed_core();
    const bool support_only=trial==DividendTrial::no_income;
    c.seed_actor("A",support_only?10:0);c.seed_actor("SELLER",4);
    c.seed_government("A","HEAD","PRIME",5,3);
    c.seed_market("R","food",5,5,5,0);c.seed_stock("SELLER","R","food",2);
    auto& pop=c.seed_population();
    const auto payer=pop.household_profile({"R","payer","shared",1});
    const auto owner=pop.household_profile({"R","worker-owner","shared",1});
    const auto d=pop.demographic_profile({"R",engine.month()-300,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto e=pop.economic_profile({"R","worker","wage","employee",pop.default_education()});
    pop.seed_population(d,e,payer,1);pop.seed_population(d,e,owner,1);
    const auto payer_actor="HH:"+std::to_string(payer);
    const auto owner_actor="HH:"+std::to_string(owner);
    const phasec::Money payer_open=(support_only||trial==DividendTrial::forgiven)?0:5;
    c.seed_actor(payer_actor,payer_open);c.seed_actor(owner_actor,0);
    if(trial!=DividendTrial::no_title)c.seed_shares("company:SELLER",owner_actor,1);
    p0::Policies p;p.monthly_clothing_units_per_person=0;
    p.allow_endogenous_debt_repayment=false;
    p.observe_household_need_settlements=true;
    if(trial!=DividendTrial::disabled)
        p.registered_dividend_reserves["SELLER"]=trial==DividendTrial::reserve?10:4;
    p0::DailyGame game(daily::World::adopt(std::move(engine),8),p);
    const auto get=[&]()->const phasec::IntegratedWorld&{return game.world().engine().base().core().core();};
    phasegh::World::Plan borrow{};
    const phasec::Money borrowing=trial==DividendTrial::forgiven?7:
        (trial==DividendTrial::indebted?2:0);
    if(borrowing>0)borrow[1].push_back([borrowing](phasegh::Stage& stage){
        stage.phase_c().lend("SELLER",borrowing);
    });
    if(trial==DividendTrial::forgiven)borrow[8].push_back([borrowing](phasegh::Stage& stage){
        stage.phase_c().forgive_defaulted_loan("SELLER",borrowing);
    });
    if(support_only)borrow[3].push_back([](phasegh::Stage& stage){
        stage.phase_c().pay("A","SELLER",10);
    });
    game.advance_day(borrow);
    while(game.world().date().day<31)game.advance_day();
    game.advance_day();
    p0::DailyGame restored(daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(game.world())),p);
    const Quantity initial_sales=payer_open>0?1:0;
    check(get().stock("SELLER","R","food")==2-initial_sales,"new funds or food were fabricated before month close");
    const auto report=game.advance_day();
    const auto replay=restored.advance_day();
    const auto extra=trial==DividendTrial::enabled?1:0;
    const auto& receipts=report.household_registered_dividends_net;
    check(receipts==replay.household_registered_dividends_net,
          "paid registered dividends must replay at exactly the same net amount");
    check(extra?(receipts.size()==1&&receipts.contains(owner_actor)&&
                  receipts.at(owner_actor)==5):receipts.empty(),
          "report must show paid dividends, not untitled sales, reserves, loans or support");
    check(get().stock("SELLER","R","food")==2-initial_sales-extra,
          "real share dividend should fund exactly one extra purchase");
    check(daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(restored.world()),
          "automatic payout changed across save and replay");
    check(get().cash("SELLER")+get().cash(payer_actor)+get().cash(owner_actor)==
          4+payer_open+(support_only?10:0)+borrowing,"dividend or purchase minted money");
    check(game.advance_day().household_registered_dividends_net.empty(),
          "last day's net dividend must never be counted a second time");
    if(trial==DividendTrial::enabled) {
        // The February purchase earned one new real receipt. The next
        // payout can transfer that receipt, but the idle fourth month
        // must not distribute it again simply because the firm has cash.
        while(game.world().date().month==2)game.advance_day();
        game.advance_day();
        check(get().cash(owner_actor)==5&&get().cash("SELLER")==4,
              "only newly realized sales may be distributed a second time");
        while(game.world().date().month==3)game.advance_day();
        game.advance_day();
        check(get().cash(owner_actor)==5&&get().cash("SELLER")==4,
              "the same monthly earnings must not be paid repeatedly");
    }
}

// A fixture ratio, not a claim about the official 1.15 production values.
static void copper_mine_supplies_paid_telephone_sales(bool has_mine) {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(1,"A","Copper fixture");
    geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",0);
    c.seed_government("A","HEAD","PM",5,3);
    c.seed_actor("PLANT",100);
    c.seed_actor("MINER",100);
    c.seed_market("R","copper",3,3,3,3);
    c.seed_market("R","tools",2,2,2,0);
    c.seed_market("R","steel",2,2,2,0);
    c.seed_market("R","telephones",11,11,11,2);
    c.seed_stock("PLANT","R","tools",4);
    c.seed_stock("PLANT","R","steel",4);
    d.seed_standard_industries();
    d.seed_building_facility("ELECTRICS","PLANT","R",31,
                             "vic3_115.urban.electrics_industries");
    phased::IndustryRecipe recipe;
    recipe.id="WIRED";recipe.site="ELECTRICS";recipe.industry_class="MANU";
    recipe.inputs={{"tools",1},{"steel",1},{"copper",1}};
    recipe.outputs={{"telephones",1}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    d.seed_building_recipe(recipe);
    if(has_mine) {
        d.seed_building_facility("MINE","MINER","R",31,
                                 "vic3_115.rural.copper_mines");
        phased::ResourceSite mine;
        mine.id="EXTRACT";mine.site="MINE";mine.owner="MINER";mine.region="R";
        mine.good="copper";mine.monthly_capacity=31;
        d.seed_building_resource_site(mine);
    }
    auto& pop=c.seed_population();
    auto hire=[&](const std::string& actor) {
        const auto home=pop.household_profile({"R",actor,"shared",1});
        const auto eco=pop.economic_profile({"R","worker","wage","employee",
                                             pop.default_education()});
        const auto demo=pop.demographic_profile({"R",23640,phaseb::Sex::female,
            "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
        const auto worker=pop.seed_population(demo,eco,home,1);
        const auto wallet="HH:"+std::to_string(home);
        c.seed_actor(wallet,actor=="PLANT"?22:0);
        pop.hire(worker,1,actor,"worker",31,{});
        return wallet;
    };
    const auto buyer=hire("PLANT");
    const auto miner=hire("MINER");
    p0::Policies rules;
    rules.daily_food_units_per_person=0;
    rules.monthly_clothing_units_per_person=0;
    rules.allow_endogenous_staffing=false;
    rules.household_basket={{"telephones","employee",31,0}};
    p0::DailyGame game(daily::World::adopt(std::move(gh),17),rules);
    game.advance_day();
    const auto state=[&]() -> const phased::World& {
        return game.world().engine().base().core();
    };
    check(state().core().firm_finance("PLANT").receipts==0,
          "telephones appeared before extraction made copper available");
    const auto saved=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(saved),rules);
    for(int day=2;day<=3;++day) {
        game.advance_day();
        replay.advance_day();
        const auto& ledger=state().core();
        const auto made=state().realized_batches("MANU",24000,24001);
        const auto extracted=has_mine?state().resource_site("EXTRACT").cumulative_output:0;
        const auto mine_stock=ledger.stock("MINER","R","copper");
        const auto plant_stock=ledger.stock("PLANT","R","copper");
        const auto sales=ledger.firm_finance("PLANT").receipts;
        check(mine_stock+plant_stock+made==extracted &&
              ledger.firm_finance("MINER").receipts==3*(plant_stock+made),
              "copper moved or disappeared without purchase and conversion");
        check(ledger.stock("PLANT","R","tools")==4-made &&
              ledger.stock("PLANT","R","steel")==4-made &&
              sales==11*(made-ledger.stock("PLANT","R","telephones")),
              "real components and telephone purchases do not reconcile");
        check(ledger.cash("A")+ledger.cash("MINER")+ledger.cash("PLANT")+
              ledger.cash(buyer)+ledger.cash(miner)==222&&ledger.financial().balanced(),
              "cash was created or lost in the copper-to-telephone chain");
        check(daily::SnapshotCodec::encode(game.world())==
              daily::SnapshotCodec::encode(replay.world()),"copper replay diverged");
        if(has_mine)check(made>0 && sales>0,"extracted copper never reached a real telephone buyer");
        else check(made==0 && sales==0,"telephone recipe bypassed its copper requirement");
    }
}

static void plain_clothing_has_a_bounded_fabric_fallback() {
    struct Case {
        Quantity clothes; phasec::Money funds; bool exact_basket;
        Quantity bought_clothes,bought_fabric,unmet;
    };
    for(const auto trial:std::array{Case{1,40,false,1,2,1},Case{4,40,false,4,0,0},
                                  Case{0,5,false,0,0,0},Case{1,40,true,1,0,3}}) {
        phasegh::World gh(24000);
        auto& geo=gh.seed_geography();
        geo.seed_province(1,"R","A");geo.seed_unit(1,"A","Clothing fixture");
        geo.seed_assignment(1,1);
        auto& c=geo.seed_core().seed_core();
        c.seed_actor("A",0);c.seed_government("A","HEAD","PM",5,3);
        for(const auto seller:{"BAKER","MILL","FARM"})c.seed_actor(seller,0);
        c.seed_market("R","groceries",5,5,5,0);
        c.seed_market("R","clothes",8,8,8,0);
        c.seed_market("R","fabric",3,3,3,0);
        c.seed_stock("BAKER","R","groceries",1);
        c.seed_stock("FARM","R","fabric",10);
        if(trial.clothes>0)c.seed_stock("MILL","R","clothes",trial.clothes);
        const auto pop=add_worker(gh);
        const auto wallet="HH:"+std::to_string(c.people().slice(pop).key.household);
        c.seed_actor(wallet,trial.funds);
        p0::Policies p;
        p.monthly_clothing_units_per_person=124; // four integer fixture units each January day
        if(trial.exact_basket)p.household_basket={{"clothes","employee",124,1}};
        p0::DailyGame game(daily::World::adopt(std::move(gh),29),p);
        p0::DailyGame replay(daily::SnapshotCodec::decode(
            daily::SnapshotCodec::encode(game.world())),p);
        phasegh::World::Plan audit;
        audit[7].push_back([&](phasegh::Stage& stage) {
            const auto& live=stage.phase_c();
            const auto& clothes=live.market("R","clothes");
            const auto& fabric=live.market("R","fabric");
            check(fabric.delivered==trial.bought_fabric&&fabric.unmet==0,
                  "fabric did not fill just the allowed clothing shortage");
            check(clothes.delivered==trial.bought_clothes&&clothes.unmet==trial.unmet,
                  "substituted demand still counted as unmet clothes");
        });
        game.advance_day(audit);replay.advance_day();
        const auto& live=game.world().engine().base().core().core();
        check(live.cash("BAKER")==5&&live.cash("MILL")==8*trial.bought_clothes&&
              live.cash("FARM")==3*trial.bought_fabric&&
              live.cash(wallet)+live.cash("BAKER")+live.cash("MILL")+live.cash("FARM")==trial.funds&&
              live.stock("FARM","R","fabric")==10-trial.bought_fabric&&
              live.stock(wallet,"R","fabric")==0&&live.financial().balanced()&&
              daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
              "food priority, paid cloth purchases or replay changed");
    }
}

static void monthly_clothing_cap_is_shared_across_household_slices() {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(1,"A","Clothing rounding fixture");
    geo.seed_assignment(1,1);
    auto& c=geo.seed_core().seed_core();
    c.seed_actor("A",0);
    c.seed_actor("SUPPLIER",0);
    c.seed_market("R","fabric",3,3,3,0);
    c.seed_stock("SUPPLIER","R","fabric",10);
    const auto slice=add_worker(gh);
    auto& pop=c.seed_population();
    const auto original=pop.slice(slice).key;
    pop.seed_population(original.demographic,original.economic,original.household,1,2);
    const auto wallet="HH:"+std::to_string(original.household);
    c.seed_actor(wallet,20);
    p0::Policies p;
    p.daily_food_units_per_person=0;
    p.monthly_clothing_units_per_person=1;
    p0::DailyGame game(daily::World::adopt(std::move(gh),29),p);
    const auto ledger=[&]() -> const phasec::IntegratedWorld& {
        return game.world().engine().base().core().core();
    };
    for(int day=1;day<=30;++day)game.advance_day();
    check(ledger().cash(wallet)==20&&ledger().stock("SUPPLIER","R","fabric")==10,
          "fabric purchased before the household's second monthly clothing unit was due");
    const auto saved=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(saved),p);
    game.advance_day();replay.advance_day();
    check(ledger().cash(wallet)==17&&ledger().cash("SUPPLIER")==3&&
          ledger().stock("SUPPLIER","R","fabric")==9&&
          daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
          "half of two monthly household clothing units must be replaceable after splitting the POP");
}

enum class StapleTrial { viable, break_even, supply_interruption, open_prices };
static void linked_staples_hold_across_months(StapleTrial trial) {
    constexpr phasec::Money grain_quote=4;
    const bool open_prices=trial==StapleTrial::open_prices;
    const bool shock=trial==StapleTrial::supply_interruption;
    const bool break_even=trial==StapleTrial::break_even;
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");geo.seed_unit(1,"A","Regional food and clothing");
    geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("GOV",0);
    c.seed_government("A","HEAD","PM",5,3);
    c.seed_country_treasury("A","GOV");
    c.seed_country_income_tax("A",0);
    const std::array actors={"WHEAT","COTTON","BAKERY","WEAVER"};
    for(const auto firm:actors)c.seed_actor(firm,500);
    c.seed_market("R","grain",grain_quote,open_prices?2:grain_quote,open_prices?8:grain_quote,2);
    c.seed_market("R","fabric",6,open_prices?3:6,open_prices?12:6,2);
    c.seed_market("R","groceries",2,open_prices?1:2,open_prices?4:2,4);
    c.seed_market("R","clothes",5,open_prices?2:5,open_prices?10:5,2);
    c.seed_stock("BAKERY","R","grain",1);
    c.seed_stock("WEAVER","R","fabric",1);
    c.seed_stock("WHEAT","R","tools",31);
    d.seed_standard_industries();
    auto crop=[&](std::string actor,std::string commodity,std::string archetype) {
        auto title="land:R:"+commodity;
        c.seed_shares(title,actor,1);
        geo.seed_building_in_province(actor,actor,1,31,archetype,title);
        phased::ResourceSite source;
        source.id=source.site=source.owner=actor;
        source.region="R";source.good=commodity;source.monthly_capacity=31;
        source.renewable=true;source.standing_biomass=source.carrying_capacity=100;
        source.renewal_per_month=31;
        d.seed_building_resource_site(source);
    };
    auto factory=[&](std::string actor,std::string input,std::string output,Quantity count,std::string archetype) {
        geo.seed_building_in_province(actor,actor,1,31,archetype);
        phased::IndustryRecipe r;
        r.id=r.site=actor;r.industry_class="MANU";
        r.inputs={{input,1}};r.outputs={{output,count}};
        r.workers_per_batch=r.capacity_per_batch=1;
        d.seed_building_recipe(r);
    };
    crop("WHEAT","grain","vic3_115.rural.wheat_farms");
    crop("COTTON","fabric","vic3_115.rural.cotton_plantations");
    factory("BAKERY","grain","groceries",4,"vic3_115.urban.food_industries");
    factory("WEAVER","fabric","clothes",open_prices?3:2,"vic3_115.urban.textile_mills");
    auto& pop=c.seed_population();
    const auto home=pop.household_profile({"R","workers","shared",4});
    const auto econ=pop.economic_profile({"R","worker","wage","employee",pop.default_education()});
    const auto demo=pop.demographic_profile({"R",23640,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto wallet="HH:"+std::to_string(home);
    c.seed_actor(wallet,150);
    for(std::size_t i=0;i<actors.size();++i) {
        const auto worker=pop.seed_population(demo,econ,home,1,static_cast<phaseb::Id>(i+1));
        const std::string_view role=actors[i];
        const auto wage=role=="BAKERY"&&break_even?116:
            open_prices&&(role=="COTTON"||role=="WEAVER")?58:93;
        pop.hire(worker,1,actors[i],"worker",wage,{});
        if(open_prices)c.seed_shares("company:"+std::string(role),wallet,1);
    }
    p0::Policies rules;
    rules.monthly_clothing_units_per_person=open_prices?12:8;
    if(open_prices)for(const auto firm:actors)rules.registered_dividend_reserves[firm]=120;
    rules.allow_endogenous_staffing=false;
    rules.allow_endogenous_investment_credit=false;
    rules.allow_endogenous_factory_expansion=false;
    p0::DailyGame game(daily::World::adopt(std::move(gh),17),rules);
    std::optional<p0::DailyGame> replay;
    phasec::Money prev_sales=0;
    Quantity food_sold=0,clothes_sold=0;
    const int days=open_prices?730:65;
    for(int day=1;day<=days;++day) {
        phasegh::World::Plan events{};
        if(shock&&day==35) events[10].push_back([](phasegh::Stage& gh){
            gh.phase_c().war_damage_facility("WHEAT",31);
        });
        if(shock&&day==40) events[4].push_back([](phasegh::Stage& gh){
            gh.phase_c().phase_time_maintain_facility("WHEAT","tools",31,1,1);
        });
        if(open_prices)events[7].push_back([&](phasegh::Stage& stage) {
            const auto& market=stage.phase_c();
            food_sold+=market.market("R","groceries").delivered;
            clothes_sold+=market.market("R","clothes").delivered;
        });
        game.advance_day(events);
        const auto& d=game.world().engine().base().core();
        const auto& c=d.core();
        if(replay) {
            if(open_prices)replay->advance_day();
            else replay->advance_day(events);
            check(daily::SnapshotCodec::encode(game.world())==
                  daily::SnapshotCodec::encode(replay->world()),"replay changed");
        }
        if(day==(open_prices?days-5:31)) replay.emplace(daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(game.world())),rules);
        auto cash=c.cash(wallet)+c.cash("GOV");
        for(const auto firm:actors)cash+=c.cash(firm);
        check(cash==2150&&c.financial().balanced(),"cash changed");
        const auto sales=c.firm_finance("BAKERY").receipts;
        if(!open_prices&&day>=32&&day<=60) {
            // Damage enters at worker-day close. Existing grain feeds the
            // next batch; replacement grain arrives only after real repair.
            const bool no_sale=break_even||(shock&&day>=37&&day<=41);
            check(sales-prev_sales==(no_sale?0:8),
                  "linked food chain did not match its viable, break-even or interrupted market");
            if(shock&&day>=35&&day<40)
                check(c.facility("WHEAT").damaged==31&&c.stock("WHEAT","R","tools")==31,"damage did not persist");
            if(shock&&day>=40)
                check(c.facility("WHEAT").damaged==0&&c.stock("WHEAT","R","tools")==0,"restoration without inputs");
            check(c.firm_finance("BAKERY").outstanding_wages==0,"bakery wages unpaid");
            check(c.firm_finance("WHEAT").outstanding_wages==0,"wheat wages unpaid");
        }
        if(!open_prices&&day==60)
            check(c.firm_finance("BAKERY").expenses>0&&c.firm_finance("WEAVER").receipts>100,
                  "linked market failed to pay wages or sell clothes after the opening fabric");
        if(open_prices) {
            for(const auto firm:actors)
                check(c.firm_finance(firm).outstanding_wages==0,
                      "viable staple baseline left wages unpaid");
            if(day==days) {
                check(food_sold==4*days&&clothes_sold>=1100&&
                      c.market("R","fabric").price!=6&&c.market("R","clothes").price!=5,
                      "staple chains failed to trade with moving quotes");
                check(c.cash("WEAVER")>=120&&c.cash("COTTON")>=120,
                      "baseline textiles consumed their entire working reserves");
            }
        }
        prev_sales=sales;
    }
}

enum class IndustrialBidTrial { recovery, cashless, competing_inputs, priced_stock_first };

static void empty_stock_keeps_funded_industrial_bid(IndustrialBidTrial trial) {
    const bool recovery=trial==IndustrialBidTrial::recovery;
    const bool cashless=trial==IndustrialBidTrial::cashless;
    const bool two_inputs=!recovery&&!cashless;
    const bool offer_dye=trial==IndustrialBidTrial::priced_stock_first;
    const phasec::Money opening_mill_cash=recovery?500:(cashless?0:8);
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");geo.seed_unit(1,"A","Textile region");
    geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",0);
    c.seed_government("A","HEAD","PM",5,3);
    c.seed_actor("COTTON",500);
    c.seed_actor("MILL",opening_mill_cash);
    c.seed_market("R","fabric",3,3,8,2);
    c.seed_market("R","clothes",5,2,10,2);
    if(two_inputs)c.seed_market("R","dye",3,3,8,0);
    if(offer_dye)c.seed_stock("COTTON","R","dye",1);
    d.seed_standard_industries();
    c.seed_shares("land:R:fabric","COTTON",1);
    geo.seed_building_in_province("COTTON","COTTON",1,31,
                                  "vic3_115.rural.cotton_plantations","land:R:fabric");
    phased::ResourceSite source;
    source.id=source.site=source.owner="COTTON";
    source.region="R";source.good="fabric";source.monthly_capacity=31;
    source.renewable=true;source.standing_biomass=source.carrying_capacity=100;
    source.renewal_per_month=31;
    d.seed_building_resource_site(source);
    geo.seed_building_in_province("MILL","MILL",1,31,"vic3_115.urban.textile_mills");
    phased::IndustryRecipe recipe;
    recipe.id=recipe.site="MILL";recipe.industry_class="MANU";
    recipe.inputs={{"fabric",1}};recipe.outputs={{"clothes",2}};
    if(two_inputs)recipe.inputs.push_back({"dye",1});
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    d.seed_building_recipe(recipe);
    auto& pop=c.seed_population();
    const auto cotton_worker=add_worker(gh);
    const auto& key=pop.slice(cotton_worker).key;
    const auto home=key.household;
    const auto mill_worker=pop.seed_population(key.demographic,key.economic,home,1,2);
    const auto wallet="HH:"+std::to_string(home);
    c.seed_actor(wallet,120);
    pop.hire(cotton_worker,1,"COTTON","worker",93,{});
    pop.hire(mill_worker,1,"MILL","worker",93,{});
    p0::Policies rules;
    rules.daily_food_units_per_person=0;
    rules.monthly_clothing_units_per_person=16;
    rules.allow_endogenous_staffing=false;
    rules.allow_endogenous_investment_credit=false;
    rules.allow_endogenous_factory_expansion=false;
    p0::DailyGame game(daily::World::adopt(std::move(gh),17),rules);
    std::optional<p0::DailyGame> replay;
    for(int day=1;day<=(two_inputs?1:45);++day) {
        phasegh::World::Plan observe{};
        if(day==1)observe[7].push_back([=](phasegh::Stage& stage){
            const auto& market=stage.phase_c();
            const auto& fabric=market.market("R","fabric");
            check(fabric.solvent_demand==(recovery?1:0)&&
                  fabric.unmet==(recovery?1:0)&&fabric.delivered==0,
                  "an empty material market must see exactly one affordable, unfilled bid");
            if(two_inputs) {
                const auto& dye=market.market("R","dye");
                check(dye.solvent_demand==(offer_dye?0:1)&&
                      dye.unmet==(offer_dye?0:1)&&dye.delivered==0&&
                      market.stock("MILL","R","dye")==(offer_dye?1:0)&&
                      market.cash("MILL")==(offer_dye?2:5)&&
                      market.outstanding_worker_wages("MILL")==0,
                      "the factory counted its input funds twice or bypassed an actual payment");
            }
        });
        game.advance_day(observe);
        if(replay) {
            replay->advance_day();
            check(daily::SnapshotCodec::encode(game.world())==
                  daily::SnapshotCodec::encode(replay->world()),
                  "native input shortage replay differed");
        }
        if(day==3&&recovery)replay.emplace(daily::SnapshotCodec::decode(
                                daily::SnapshotCodec::encode(game.world())),rules);
        const auto& ledger=game.world().engine().base().core().core();
        check(ledger.cash(wallet)+ledger.cash("A")+ledger.cash("COTTON")+
              ledger.cash("MILL")==620+opening_mill_cash&&ledger.financial().balanced(),
              "industrial bids must not create, spend or lose unposted cash");
        if(day==45) {
            const auto fabric_sales=ledger.firm_finance("COTTON").receipts;
            const auto clothes_sales=ledger.firm_finance("MILL").receipts;
            check(recovery?(fabric_sales>0&&clothes_sales>0):
                           (fabric_sales==0&&clothes_sales==0&&
                            ledger.market("R","fabric").price==3),
                  "only a funded textile order should restart the chain");
        }
    }
}

enum class DistilleryTrial {
    unpriced, no_gap, single_batch, stocked, auto_hire, already_staffed, replenish
};

static void daily_distillery_recognizes_a_marketable_coproduct(DistilleryTrial trial) {
    const bool multiple=trial>=DistilleryTrial::auto_hire;
    const bool pre_staffed=trial>=DistilleryTrial::already_staffed;
    const bool replenishing=trial==DistilleryTrial::replenish;
    const bool stocked=trial==DistilleryTrial::stocked;
    const bool viable=trial==DistilleryTrial::single_batch||multiple;
    const auto capacity=multiple?4:1;
    phasegh::World gh(24000);
    auto& spatial=gh.seed_geography();
    spatial.seed_province(1,"R","A");
    spatial.seed_unit(11,"A","ROOT");
    spatial.seed_assignment(1,11);
    auto& industry=spatial.seed_core();
    auto& c=industry.seed_core();
    c.seed_actor("A",1);
    c.seed_actor("DISTILLER",200);
    for(const auto* good:{"food","groceries","grain","sugar","glass"})
        c.seed_market("R",good,1,1,1,
                      good==std::string_view("groceries")?6*capacity:0);
    if(trial!=DistilleryTrial::unpriced)
        c.seed_market("R","liquor",5,5,5,multiple?5:(viable||stocked?8:0));
    if(stocked)c.seed_stock("DISTILLER","R","liquor",8);
    if(replenishing)c.seed_actor("SUPPLIER",0);
    const auto* input_owner=replenishing?"SUPPLIER":"DISTILLER";
    c.seed_stock(input_owner,"R","grain",8*capacity);
    c.seed_stock(input_owner,"R","sugar",5*capacity);
    c.seed_stock(input_owner,"R","glass",capacity);
    c.seed_government("A","HEAD","PRIME",5,3);
    const auto slice=add_worker(gh,capacity);
    const auto household=c.seed_population().slice(slice).key.household;
    c.seed_actor("HH:"+std::to_string(household),0);
    if(pre_staffed)c.seed_population().hire(slice,4,"DISTILLER","worker",31,{});
    industry.seed_standard_industries();
    industry.seed_building_facility("FOOD_SITE","DISTILLER","R",31*capacity,
                                    "vic3_115.urban.food_industries");
    phased::IndustryRecipe recipe;
    recipe.id="POT";recipe.site="FOOD_SITE";recipe.industry_class="MANU";
    recipe.inputs={{"grain",8},{"sugar",5},{"glass",1}};
    recipe.outputs={{"groceries",6},{"liquor",10}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    industry.seed_building_recipe(recipe);
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    // Explicit selection isolates Stage 4/7 from staffing and the separate
    // one-batch same-day input purchase used by autonomous recipes.
    if(pre_staffed)policy.manufacturers={{"POT",24}};
    p0::DailyGame game(daily::World::adopt(std::move(gh),8),policy);
    game.advance_day();
    const auto& d=game.world().engine().base().core();
    const auto& core=d.core();
    const auto& runs=d.state().actual_production_runs;
    if(replenishing) {
        check(runs.empty()&&core.firm_finance("SUPPLIER").receipts==28&&
              core.stock("DISTILLER","R","grain")==16&&
              core.stock("DISTILLER","R","sugar")==10&&
              core.stock("DISTILLER","R","glass")==2,
              "end-of-day procurement must only replenish two supported batches");
        return;
    }
    // Revenue across 1/2/3/4 feasible batches is 31/37/43/49. Costs are
    // 15/30/45/60: the one five-unit liquor gap supports at most two.
    const auto made=viable?(multiple?2:1):0;
    check(runs.size()==static_cast<std::size_t>(made>0)&&
          (made==0||runs.front().batches==made),
          "daily production cannot spend the same liquor gap on each batch");
    check(core.people().employed(slice)==(pre_staffed?capacity:made)&&
          core.firm_finance("DISTILLER").expenses==(pre_staffed?capacity:made),
          "marketable output must affect new hires without dropping existing payroll");
    check(core.stock("DISTILLER","R","grain")==8*(capacity-made)&&
          core.stock("DISTILLER","R","sugar")==5*(capacity-made)&&
          core.stock("DISTILLER","R","glass")==capacity-made&&
          core.stock("DISTILLER","R","liquor")==10*made+(stocked?8:0),
          "daily forecast must not fabricate output or bypass actual input debits");
    check(core.firm_finance("DISTILLER").receipts<=6*made,
          "unbought secondary production must not be booked as a sale");
}

static void paid_consumption_tax(bool explicit_buyer) {
    using namespace phasec;
    // First two days are not on the normal integer price update tick.
    phasegh::World gh(24005);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(1,"A","ROOT");geo.seed_assignment(1,1);
    const auto slice=add_worker(gh,5);
    auto& c=geo.seed_core().seed_core();
    const auto wallet="HH:"+std::to_string(c.seed_population().slice(slice).key.household);
    c.seed_actor(wallet,85);c.seed_actor("TAX",0);
    c.seed_actor("S1",0);c.seed_actor("S2",0);c.seed_actor("FACTORY",10);
    c.seed_government("A","HEAD","PM",5,3);
    c.seed_country_treasury("A","TAX");
    c.seed_p1_constitution("A",{P1GovernancePrinciple::monarchy,
        P1PowerDistribution::autocracy,P1LegislatureKind::none,"fixture"});
    c.p2_seed_base({"A:power","A","distribution_of_power","","law_autocracy","fixture"});
    c.p2_seed_base({"A:tax","A","taxation","national","law_consumption_based_taxation","fixture"});
    c.seed_country_wage_tax_level("A",WageTaxLevel::medium);
    c.seed_market("R","groceries",10,5,15,0);
    c.seed_stock("S1","R","groceries",explicit_buyer?20:6);
    c.seed_stock("S2","R","groceries",20);
    p0::Policies rules;
    rules.monthly_clothing_units_per_person=0;
    if(explicit_buyer)rules.buyers.push_back({slice,wallet,"S1","R","groceries",1});
    auto w=daily::World::adopt(std::move(gh),29);
    p0::PoliticalOrder order;
    order.date=w.date();
    order.mandate={"tax-grocery","A","groceries",P1PoliticalMandateKind::consumption_tax,
        P1DecreeKind::construction_drive,150};
    rules.political_orders.push_back(order);
    p0::DailyGame game(std::move(w),rules);
    const auto state=[&]()->const IntegratedWorld& {return game.world().engine().base().core().core();};
    game.advance_day();
    check(state().cash(wallet)==35&&state().cash("TAX")==0&&
          state().p1_authority_budget("A").reserved==150,
          "adoption charged past purchases or failed to reserve authority");
    auto replay=p0::DailyGame(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),rules);
    const auto replay_before=daily::SnapshotCodec::encode(replay.world());
    phasegh::World::Plan duplicate;
    duplicate[9].push_back([&](phasegh::Stage& s) {
        auto again=order.mandate;
        again.id="tax-grocery-duplicate";
        s.phase_c().p1_activate_mandate(again,replay.world().day_index());
    });
    bool rejected=false;
    try {replay.advance_day(duplicate);}
    catch(const std::invalid_argument& e) {rejected=std::string(e.what()).find("cannot stack")!=std::string::npos;}
    check(rejected&&daily::SnapshotCodec::encode(replay.world())==replay_before,
          "duplicate consumption tax was accepted or partly committed");
    phasegh::World::Plan plan;
    plan[7].push_back([wallet](phasegh::Stage& s) {
        auto& c=s.phase_c();
        check(c.household_cash_quote(wallet,"R","groceries",3)==37&&
              c.household_purchase_unit_quote("R","groceries")==12&&
              c.household_cash_quote("TAX","R","groceries",3)==30&&
              !c.household_cash_quote(wallet,"R","missing",3),
              "full quote must round tax once per order, ignore funds, and retain buyer exemption");
        check(c.clear_household_market("FACTORY","R","groceries",1,{"S2"})==1,
              "factory was charged the consumer surcharge");
    });
    game.advance_day(plan);replay.advance_day(plan);
    check(state().cash(wallet)==10&&state().cash("TAX")==5,
          "household did not pay exactly two units plus five tax");
    check(state().cash("S1")== (explicit_buyer?70:60)&&
          state().cash("S2")== (explicit_buyer?10:20)&&state().cash("FACTORY")==0,
          "tax changed seller receipts or factory input costs");
    check(state().market("R","groceries").price==10,"surcharge changed the untaxed base quote");
    check(daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
          "per-good tax setup or settled money changed after save/reload");
    phasegh::World::Plan release;
    release[9].push_back([](phasegh::Stage& s){s.phase_c().p1_deactivate_mandate("tax-grocery");});
    game.advance_day(release);
    check(state().p1_authority_budget("A").reserved==0,"repeal did not release authority");
}

static void staple_substitution_uses_paid_prices() {
    using namespace phasec;
    phasegh::World gh(24005);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(1,"A","ROOT");geo.seed_assignment(1,1);
    const auto slice=add_worker(gh,5);
    auto& c=geo.seed_core().seed_core();
    const auto wallet="HH:"+std::to_string(c.seed_population().slice(slice).key.household);
    c.seed_actor(wallet,300);c.seed_actor("A",0);
    c.seed_actor("FRESH",0);c.seed_actor("STORE",0);
    c.seed_government("A","HEAD","PM",5,3);
    c.seed_p1_constitution("A",{P1GovernancePrinciple::monarchy,
        P1PowerDistribution::autocracy,P1LegislatureKind::none,"fixture"});
    c.p2_seed_base({"A:power","A","distribution_of_power","","law_autocracy","fixture"});
    c.p2_seed_base({"A:tax","A","taxation","national","law_consumption_based_taxation","fixture"});
    c.seed_market("R","food",10,10,15);
    c.seed_market("R","groceries",9,9,15);
    c.seed_stock("FRESH","R","food",100);
    c.seed_stock("STORE","R","groceries",100);
    p0::Policies rules;
    rules.monthly_clothing_units_per_person=0;
    auto native=daily::World::adopt(std::move(gh),29);
    p0::PoliticalOrder order;
    order.date=native.date();
    order.mandate={"grocery-tax","A","groceries",P1PoliticalMandateKind::consumption_tax,
        P1DecreeKind::construction_drive,150};
    rules.political_orders.push_back(order);
    p0::DailyGame game(std::move(native),rules);
    const auto ledger=[&]()->const IntegratedWorld& {
        return game.world().engine().base().core().core();
    };
    game.advance_day();
    check(ledger().cash("STORE")==45&&ledger().cash(wallet)==255&&ledger().cash("A")==0,
          "untaxed cheaper groceries were not selected before the effective day");
    p0::DailyGame replay(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),rules);
    game.advance_day();replay.advance_day();
    check(ledger().cash("STORE")==45&&ledger().stock("STORE","R","groceries")==95&&
          ledger().cash("FRESH")==50&&ledger().stock("FRESH","R","food")==95&&
          ledger().cash("A")==0&&ledger().cash(wallet)==205,
          "staple substitution used untaxed shelf prices rather than buyer prices");
    check(daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
          "tax-sensitive substitution changed after loading the same state");
}

static void explicit_household_only_spends_free_market_resources(bool hold_cash) {
    phasegh::World gh(24005);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(1,"A","ROOT");geo.seed_assignment(1,1);
    const auto slice=add_worker(gh,5);
    auto& c=geo.seed_core().seed_core();
    const auto wallet="HH:"+std::to_string(c.seed_population().slice(slice).key.household);
    c.seed_actor(wallet,50);c.seed_actor("FARM",0);
    c.seed_market("R","food",10,10,15);
    c.seed_stock("FARM","R","food",5);
    p0::Policies rules;
    rules.monthly_clothing_units_per_person=0;
    rules.buyers.push_back({slice,wallet,"FARM","R","food",1});
    p0::DailyGame game(daily::World::adopt(std::move(gh),29),rules);
    const auto before=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(before),rules);
    phasegh::World::Plan orders;
    orders[1].push_back([=](phasegh::Stage& stage) {
        auto& live=stage.phase_c();
        if(hold_cash)live.phase_d_reserve_cash(wallet,"existing obligation",30);
        else live.phase_d_reserve_material("FARM","R","food","committed shipment",3);
    });
    orders[7].push_back([=](phasegh::Stage& stage) {
        auto& live=stage.phase_c();
        const auto& quote=live.market("R","food");
        check(quote.delivered==2&&quote.solvent_demand==(hold_cash?2:5)&&
              quote.unmet==(hold_cash?0:3)&&quote.stock_offered==(hold_cash?5:2),
              "explicit household order did not distinguish available funds and free stock");
        if(hold_cash) {
            check(live.phase_d_cash_available(wallet)==0,"reserved funds were spent");
            live.phase_d_release_cash(wallet,"existing obligation",30);
        } else {
            check(live.phase_d_material_available("FARM","R","food")==0,"reserved stock was sold");
            live.phase_g_release_reserved_goods("FARM","R","food","committed shipment",3);
        }
    });
    game.advance_day(orders);replay.advance_day(orders);
    const auto& live=game.world().engine().base().core().core();
    check(live.cash(wallet)==30&&live.cash("FARM")==20&&live.stock("FARM","R","food")==3,
          "available partial order lost actual goods or money");
    check(daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
          "native replay diverged in the reservation-aware order");
}

static void realized_welfare_breaks_vacancy_tie() {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    auto& c=geo.seed_core().seed_core();
    for(const auto& [id,place]:std::map<int,std::string>{{1,"HOME"},{2,"COLD"},{3,"WARM"}}) {
        geo.seed_province(id,place,"A");geo.seed_unit(id,"A",place);geo.seed_assignment(id,id);
    }
    c.seed_actor("A",0);c.seed_actor("WOOD",0);
    c.seed_government("A","H","PM",5,3);
    auto& pop=c.seed_population();
    const auto add=[&](const std::string& place,const std::string& role,phaseb::People count) {
        const auto h=pop.household_profile({place,role,"shared",1});
        c.seed_actor("HH:"+std::to_string(h),20);
        const auto e=pop.economic_profile({place,role,"wage","employee",pop.default_education()});
        const auto d=pop.demographic_profile({place,23700,phaseb::Sex::male,"culture","faith",
            "citizen","free",pop.default_health(),phaseb::Service::civilian});
        return pop.seed_population(d,e,h,count);
    };
    const auto mover=add("HOME","worker",1);
    add("HOME","clerk",19999);
    for(const auto* place:{"COLD","WARM"}) {
        add(place,"clerk",1);
        c.seed_market(place,"wood",1,1,1);
    }
    c.seed_stock("WOOD","WARM","wood",10);
    p0::Policies p;
    p.daily_food_units_per_person=p.monthly_clothing_units_per_person=0;
    p.household_basket={{"wood","",31,2}};
    p.adaptive_households=true;
    p0::DailyGame game(daily::World::adopt(std::move(gh),42),p);
    for(int day=0;day<7;++day)game.advance_day();
    phasegh::World::Plan move;
    move[10].push_back([](phasegh::Stage& stage) {
        stage.phase_c().apply_market_job_migration({
            {"HOME",{"valley",1000,0}},{"COLD",{"valley",9000,1}},
            {"WARM",{"valley",9000,1}}},500);
    });
    game.advance_day(move);
    const auto& people=game.world().engine().base().core().core().people();
    for(const auto& event:people.events())
        if(event.kind==phaseb::EventKind::migration&&event.from==mover) {
            check(people.demographic(people.slice(event.to).key.demographic).region=="WARM",
                  "observed household hardship ignored at tied destinations");
            return;
        }
    check(false,"unemployed worker did not move into the open job");
}
static void skilled_hiring_and_fuel() {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    geo.seed_province(1,"R","A");geo.seed_unit(1,"A","R");geo.seed_assignment(1,1);
    auto& c=geo.seed_core().seed_core();
    c.seed_actor("A",0);c.seed_government("A","H","PM",5,3);
    c.seed_actor("WORKSHOP",24);c.seed_actor("YARD",0);
    const auto first=add_worker(gh);
    auto& pop=c.seed_population();
    const auto row=pop.slice(first);
    auto profile=pop.economic(row.key.economic);
    phaseb::Education training;training.occupational_skill=40;
    profile.education=pop.education_profile(training);
    const auto next=pop.seed_population(row.key.demographic,pop.economic_profile(profile),
        row.key.household,1,2);
    const auto wallet="HH:"+std::to_string(row.key.household);
    c.seed_actor(wallet,20);
    c.seed_market("R","coal",2,2,2);c.seed_market("R","wood",3,3,3);
    c.seed_stock(wallet,"R","wood",1);c.seed_stock("YARD","R","coal",1);
    c.seed_stock("YARD","R","wood",4);
    p0::Policies p;
    p.adaptive_households=true;
    p.daily_food_units_per_person=p.monthly_clothing_units_per_person=0;
    p.household_basket={{"coal","",62,2,true}};
    p.staffing.push_back({"WORKSHOP","R",1,310,true,35,1});
    p0::DailyGame game(daily::World::adopt(std::move(gh),11),p);
    const auto report=game.advance_day();
    const auto& live=game.world().engine().base().core().core();
    check(live.people().employed(first)==0&&live.people().employed(next)==1,
          "untrained applicant displaced the qualified crew");
    const auto& settled=report.household_need_settlements.at({"R",row.key.household,"coal"});
    check(settled.in_kind_fulfilled==1&&settled.fulfilled==4&&settled.cash_paid==8&&
          live.cash("YARD")==8&&live.stock("YARD","R","wood")==2&&
          live.stock("YARD","R","coal")==0,"physical fuel substitution was duplicated");
}
static void method_catalogue() {
    phased::World w(24000);
    auto& c=w.seed_core();
    c.seed_actor("A",1);c.seed_actor("F",1);c.seed_region("R","A");
    w.seed_standard_industries();
    std::set<std::string> sites,techs,keys;
    int powered=0;
    for(const auto& m:phased::industry_methods()) {
        check(keys.insert(m.key).second,"ambiguous operating key");
        if(sites.insert(m.building).second)
            w.seed_building_facility(m.building,"F","R",31,"vic3_115.urban."+m.building);
        if(!m.technology.empty()&&techs.insert(m.technology).second)
            w.seed_technology({m.technology,{},false});
        auto recipe=m.recipe(m.building);
        w.seed_building_recipe(recipe);
        check(phased::production_method(recipe)==&m,"wrong canonical method");
        if(m.dispatch) {
            ++powered;
            check(phased::power_units(recipe)>0&&
                  !w.state().service_connected(w.core(),recipe,"F","R"),
                  "missing grid authorized electricity");
            for(const auto& row:phased::recipe_input_totals(recipe))
                check(row.good!="electricity","electricity in freight order");
        }
        recipe.outputs.back().per_unit++;
        check(!phased::method_matches("vic3_115.urban."+m.building,recipe),
              "forged primary or joint output");
    }
    check(sites.size()==18&&keys.size()==46&&powered==5,"incomplete urban catalogue");
    const auto bytes=phased::SnapshotCodec::encode(w);
    check(bytes.find("VIC25_PHASED_SNAPSHOT_8")!=std::string::npos&&
          phased::SnapshotCodec::encode(phased::SnapshotCodec::decode(bytes))==bytes,
          "legacy non-grid byte replay");
}

static void power_trial(Quantity transfer,bool fuel,bool local_purchase=false) {
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    geo.seed_province(1,"R","A");
    geo.seed_unit(1,"A","R");
    geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",100);
    c.seed_government("A","HEAD","PRIME",5,3);
    d.seed_standard_industries();
    auto& pop=c.seed_population();
    phaseb::Education trained;
    trained.literacy=80;trained.occupational_skill=70;
    auto econ=pop.economic_profile({"R","engineer","wage","employee",pop.education_profile(trained)});
    auto demo=pop.demographic_profile({"R",23700,phaseb::Sex::female,"local","local",
                       "citizen","free",pop.default_health(),phaseb::Service::civilian});
    phaseb::Id serial=1;
    const auto staff=[&](const std::string& actor,phaseb::People n) {
        auto home=pop.household_profile({"R",actor,"shared",n});
        c.seed_actor("HH:"+std::to_string(home),0);
        c.seed_actor(actor,2000);
        pop.hire(pop.seed_population(demo,econ,home,n,serial++),n,actor,"engineer",31,{});
    };
    for(const auto* good:{"coal","iron","engines","copper"})
        c.seed_market("R",good,1,1,1,0);
    c.seed_market("R","steel",5,5,5,0);
    staff("GRID",2);
    geo.seed_building_in_province("station","GRID",1,31,"vic3_115.development.power_plants");
    d.seed_technology({"steam_turbine",{},false});
    d.seed_knowledge("GRID","steam_turbine",phased::KnowledgeLevel::usable);
    d.seed_power_grid("R",{"station","turbine",transfer,1,3});
    if(local_purchase)c.seed_actor("LOCAL",1);
    for(const auto& row:phased::generator("turbine").materials)
        if(fuel||row.good!="coal")c.seed_stock(
            local_purchase&&row.good=="copper"?"LOCAL":"GRID","R",row.good,row.per_unit);
    d.seed_technology({"electric_arc_process",{},false});
    p0::Policies policy;
    policy.daily_food_units_per_person=0;
    policy.monthly_clothing_units_per_person=0;
    policy.allow_endogenous_input_procurement=local_purchase;
    policy.allow_endogenous_staffing=false;
    for(const std::string site:{"Z","M"}) { // deliberately reversed policy order
        staff(site,10);
        geo.seed_building_in_province(site,site,1,31,"vic3_115.urban.steel_mills");
        c.seed_stock(site,"R","iron",20);c.seed_stock(site,"R","coal",6);
        d.seed_knowledge(site,"electric_arc_process",phased::KnowledgeLevel::usable);
        for(const auto& m:phased::industry_methods())
            if(m.key=="arc")d.seed_building_recipe(m.recipe(site));
        policy.manufacturers.push_back({"method/"+site+"/arc",30});
    }
    p0::DailyGame game(daily::World::adopt(std::move(engine),77),policy);
    phasegh::World::Plan install;
    install[9].push_back([](phasegh::Stage& s) {
        for(const auto* site:{"M","Z"})s.phase_d().propose_adoption(site,"electric_arc_process");
    });
    game.advance_day(install);
    for(int i=1;i<31;++i)game.advance_day();
    const auto& before=game.world().engine().base().core();
    check(before.state().deliveries.empty(),"used future technology or billed idle day");
    const auto opening=daily::SnapshotCodec::encode(game.world());
    const auto seller=before.core().cash("GRID"),buyer=before.core().cash("M");
    auto replay=p0::DailyGame(daily::SnapshotCodec::decode(opening),policy);
    phasegh::World::Plan forged;
    forged[4].push_back([](phasegh::Stage& s){s.phase_d().manufacture("method/Z/arc",1);});
    bool rejected=false;
    try {game.advance_day(forged);} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected&&daily::SnapshotCodec::encode(game.world())==opening,
          "direct power bypass or failed day leaked a reservation");
    game.advance_day();replay.advance_day();
    const auto& world=game.world().engine().base().core();
    const auto& live=world.core();
    const auto& state=world.state();
    check(state.deliveries.size()==1,"missing regional meter");
    const auto& bill=state.deliveries.front();
    const bool run=fuel&&transfer>=6;
    check(bill.draws.size()==2&&bill.requested==12&&bill.delivered==(run?6:0)&&
          bill.generated==(run?11:0)&&bill.loss==(run?1:0)&&bill.curtailed==(run?4:0)&&
          bill.paid==(run?18:0),"line allocation, loss, curtailment or fee");
    check(live.stock("Z","R","iron")==20&&live.stock("Z","R","steel")==0&&
          live.stock("M","R","steel")==(run?30:0)&&live.stock("M","R","iron")==(run?0:20)&&
          live.stock("GRID","R","engines")==(run?0:2),"unbacked conversion or phantom fuel");
    const auto fuel_payment=local_purchase&&run?1:0;
    if(local_purchase)check(live.cash("LOCAL")==1+fuel_payment,"fuel supplier receipt");
    check(live.cash("GRID")==seller-p0::daily_increment(62,1,29)+bill.paid-fuel_payment&&
          live.cash("M")==buyer-p0::daily_increment(310,1,29)-bill.paid&&
          live.financial().balanced(),"fee debits and payroll do not reconcile");
    auto gdp=live.p1_gdp("A",24001,24001);
    check(gdp.output==(run?168:0)&&gdp.inputs==(run?50:0)&&gdp.value_added==(run?118:0),
          "power was counted twice in GDP");
    auto broken=state;
    ++broken.deliveries.front().delivered;
    rejected=false;
    try {broken.check_deliveries(live);} catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"unbalanced meter accepted");
    const auto saved=daily::SnapshotCodec::encode(game.world());
    check(saved.find("phase-c-grid/1.0")!=std::string::npos&&
          saved==daily::SnapshotCodec::encode(replay.world())&&
          saved==daily::SnapshotCodec::encode(daily::SnapshotCodec::decode(saved)),
          "electric replay diverged");
    game.advance_day();
    const auto& tomorrow=game.world().engine().base().core();
    check(tomorrow.state().deliveries.back().delivered==0&&
          tomorrow.core().stock("Z","R","steel")==0,"stored yesterday's power");
}

static void industrial_year() {
    auto p=economy::policies();
    p0::DailyGame game(economy::start(),p),scarce(economy::start(true),p);
    const auto core=[](const p0::DailyGame& g)->const auto& {
        return g.world().engine().base().core().core();
    };
    const auto production=[](const p0::DailyGame& g,const std::string& good) {
        const auto& d=g.world().engine().base().core().state();
        Quantity n=0;
        for(const auto& run:d.actual_production_runs)
            if(d.recipes.at(run.recipe).site==good)n+=run.batches;
        return n;
    };
    const auto welfare=[&](const p0::DailyGame& g) {
        std::int64_t score=0;
        for(const auto& [id,row]:core(g).living_conditions()) {
            (void)id;
            if(row.realized_bp>=0)score+=row.population*row.realized_bp;
        }
        return score;
    };
    for(int day=0;day<14;++day) {
        const auto paid=game.advance_day();
        scarce.advance_day();
        check(!paid.household_pensions_paid.empty(),"active pension not settled");
    }
    check(core(game).executive_head("A")=="HEAD"&&!core(game).separate_executive("A")&&
          core(game).ministry("A","welfare").served>0&&
          core(game).executable_daily_pension("A",5,2)==5&&
          core(game).executable_daily_pension("A",5,100)<5,"real pension coverage");
    check(core(game).sovereign_bond_principal("A")==3650&&core(game).cash("SAVINGS")==513,
          "bond subscription or accrued coupons not settled");
    check(production(game,"groceries")>0&&production(scarce,"groceries")==0&&
          welfare(game)>welfare(scarce),"missing harvest must reach household fulfillment");
    for(const auto* site:economy::outputs)
        check(production(game,site)>0,"opening industry did not run");
    const auto before=core(scarce).people().labor();
    for(int i=14;i<35;++i)scarce.advance_day();
    const auto after=core(scarce).people().labor();
    check(core(scarce).firm_bankrupt("WORKS:groceries")&&
          core(scarce).outstanding_worker_wages("WORKS:groceries")>0&&
          after.unemployed>before.unemployed&&before.population==after.population&&
          core(scarce).financial().balanced(),"insolvency erased claims or workers");
    phasegh::World::Plan reform;
    reform[9].push_back([](phasegh::Stage& s) {
        s.phase_c().propose_tax_law("A",s.phase_c().executive_head("A"),{},150'000);
    });
    game.advance_day(reform);
    check(core(game).income_tax_ppm("A")==100'000&&core(game).has_pending_country_tax("A"),
          "proposal changed an accrued wage");
    bool distributed=false;
    for(int day=15;day<92;++day) {
        const auto report=game.advance_day();
        distributed|=!report.household_registered_dividends_net.empty();
        if(day==33) {
            const auto& meters=game.world().engine().base().core().state().deliveries;
            check(std::any_of(meters.begin(),meters.end(),[](const auto& m){return m.paid>0;}),
                  "no power order in first panel month");
        }
    }
    check(distributed,"household shareholder received no operating surplus");
    check(core(game).income_tax_ppm("A")==150'000&&core(game).sovereign_bond_principal("A")==0&&
          core(game).cash("SAVINGS")==4240&&core(game).cash("CIVIL")>0,
          "tax change, funded public expense or maturity failed");
    check(!game.world().engine().base().core().state().active_site_tech.empty(),
          "no qualified firm adopted its more profitable technique");
    check(core(game).stock("A",economy::district,"paper")<120&&
          core(game).p1_bureaucracy("A").office_output>0,"staffed administration not operating");
    check(core(game).facilities().contains("annex"),"profitable expansion not commissioned");
    const auto& grid_state=game.world().engine().base().core().state();
    check(std::any_of(grid_state.deliveries.begin(),grid_state.deliveries.end(),
          [](const auto& bill){return bill.delivered>0&&bill.paid>0;}),
          "industrial firms did not install and consume paid power");
    check(!core(game).has_market(economy::district,"electricity")&&
          core(game).stock("UTILITY",economy::district,"electricity")==0,
          "nonstorable service turned into stock");
    for(int day=92;day<359;++day)game.advance_day();
    p0::DailyGame resumed(daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(game.world())),p);
    for(int day=359;day<366;++day){game.advance_day();resumed.advance_day();}
    check(game.world().date()==daily::Date{2001,1,1}&&core(game).financial().balanced()&&
          daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(resumed.world()),
          "industrial year diverged after save/load");
}
#include "test_cabinet.hpp"
#include "test_aggregate.hpp"
static void check_vacancy_ratio_inland_migration(aggregate::Q raw1,aggregate::Q expected_movers){
    namespace ag=vic25::aggregate;
    using ag::Q;
    society_test::Fixture f;
    f.law.participation=100;
    f.law.migration[0]=f.law.migration[1]=true;
    f.n.inland.capacity=6000;
    f.n.firms[ag::estates].active=true;
    for(int k=0;k<2;++k){
        const Q workers=k?400:50;
        const Q subs=k?590:765;
        auto& r=f.n.states[k];
        r.arable=r.sites[ag::farm].levels=workers/10+2;
        const auto workers_id=f.seed(k,ag::farm,workers,false);
        for(auto& p:r.pop)if(p.id==workers_id)p.pay=32;
        f.b.hire(workers_id,workers,std::string(ag::regions[k])+":"+ag::names[ag::farm],
                 ag::occupation(ag::farm,0),30*32,{});
        f.seed(k,ag::seekers,20,true);
        f.seed(k,ag::subsistence,subs,false);
        f.seed(k,ag::subsistence,subs,true);
        for(auto& p:r.pop)if(p.id)p.standard=25;
        auto& rights=f.law.rights[{k,"coastal","tide"}];
        rights.known=true;rights.score=80;rights.homeland=true;
        r.attraction=k?raw1:160;
        r.vacant=k?40:20;
        check(f.n.population(f.b,k)==1600 && f.n.jobs(f.b,k,ag::farm)==workers,
               "incorrect migration fixture population or employment");
        check(f.count(k,ag::seekers,"coastal","tide")==20,"incorrect migration fixture seekers");
    }
    ag::population_close(f.n,f.b,f.law);
    check(!f.n.births&&!f.n.deaths,"migration fixture experienced demography");
    check(f.n.migrated==expected_movers&&f.n.states[0].outgoing==0
           &&f.n.states[1].outgoing==expected_movers&&f.n.states[0].incoming==expected_movers,
           "rank by regular job vacancy ratio, but admit only the legacy allowance");
    check(f.count(0,ag::seekers,"coastal","tide")==20+expected_movers
           &&f.count(1,ag::seekers,"coastal","tide")==20-expected_movers,
           "migrants or matching identities were lost");
    f.verify();
}

int main() {
    // Direction follows the vacancy ratio, not a region's raw job count.
    check_vacancy_ratio_inland_migration(160,0); // original admission allowance zero
    check_vacancy_ratio_inland_migration(170,5); // reversed direction, original cap
    check_vacancy_ratio_inland_migration(215,0); // tie after ranking adjustment
    check_aggregate();
    check_cabinet();
    method_catalogue();
    power_trial(6,true);
    power_trial(6,true,true);
    power_trial(5,true);
    power_trial(10,false);
    realized_welfare_breaks_vacancy_tie();
    skilled_hiring_and_fuel();
    industrial_year();
    explicit_household_only_spends_free_market_resources(false);
    explicit_household_only_spends_free_market_resources(true);
    staple_substitution_uses_paid_prices();
    paid_consumption_tax(false);
    paid_consumption_tax(true);
    for(const auto trial:{DistilleryTrial::unpriced,DistilleryTrial::no_gap,
                          DistilleryTrial::single_batch,DistilleryTrial::stocked,
                          DistilleryTrial::auto_hire,DistilleryTrial::already_staffed,
                          DistilleryTrial::replenish})
        daily_distillery_recognizes_a_marketable_coproduct(trial);
    for(const auto trial:{IndustrialBidTrial::recovery,IndustrialBidTrial::cashless,
                          IndustrialBidTrial::competing_inputs,IndustrialBidTrial::priced_stock_first})
        empty_stock_keeps_funded_industrial_bid(trial);
    for(const auto trial:{StapleTrial::viable,StapleTrial::break_even,
                          StapleTrial::supply_interruption,StapleTrial::open_prices})
        linked_staples_hold_across_months(trial);
    plain_clothing_has_a_bounded_fabric_fallback();
    monthly_clothing_cap_is_shared_across_household_slices();
    copper_mine_supplies_paid_telephone_sales(false);
    copper_mine_supplies_paid_telephone_sales(true);
    for(const auto trial:{DividendTrial::enabled,DividendTrial::disabled,
                          DividendTrial::no_title,DividendTrial::no_income,
                          DividendTrial::indebted,DividendTrial::forgiven,
                          DividendTrial::reserve})
        registered_household_dividend(trial);
    staple_food_substitutes_share_one_need();
    substitute_food_sales_redirect_next_day_production();
    grocery_shortage_cannot_cancel_a_different_goods_tariff();
    real_food_and_textile_sales(false);
    real_food_and_textile_sales(true);
    real_food_and_textile_sales(true,true);
    priority_and_class_demand();
    endogenous_hiring_production_and_payroll();
    migrant_household_can_be_hired_and_buy_food(true);
    migrant_household_can_be_hired_and_buy_food(false);
    intermediate_goods_are_purchased_not_created();
    for(const auto trial:{EntryTrial::ordinary,EntryTrial::command_founder,
                          EntryTrial::command_private,EntryTrial::command_public})
        greenfield_from_real_cash(trial);
    greenfield_uses_yesterdays_solvent_demand(true,true);
    greenfield_uses_yesterdays_solvent_demand(false,true);
    greenfield_uses_yesterdays_solvent_demand(true,false);
}
