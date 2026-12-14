#include "vic25/phase_d_snapshot.hpp"
#include "vic25/building_catalog.hpp"
#include "vic25/building_operating_profiles.hpp"
#include "vic25/phase_e.hpp"
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace vic25::phased;
using vic25::phaseb::Sex;
using vic25::phaseb::Service;
static void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
template<class F> static bool rejects(F&& f) {
    try { f(); } catch(const std::exception&) { return true; }
    return false;
}
static Id seed_worker(World& w,People count,Id partition=1) {
    auto& pop=w.seed_core().seed_population();
    const auto hh=pop.household_profile({"R","shared","shared",count});
    const auto eco=pop.economic_profile({"R","worker","wage","employee",pop.default_education()});
    const auto dem=pop.demographic_profile({"R",w.month()-300,Sex::female,
        "culture","faith","citizen","free",pop.default_health(),Service::civilian});
    return pop.seed_population(dem,eco,hh,count,partition);
}
static void test_native_catalog_and_actual_production() {
    check(vic25::building::archetypes.size()==99 &&
          vic25::building::operating_profiles.size()==52 &&
          vic25::building::valid_profiles() &&
          vic25::building::industries.size()==13 &&
          vic25::building::group_count("urban")==23 &&
          vic25::building::group_count("rural")==34 &&
          vic25::building::group_count("development")==14 &&
          vic25::building::group_count("special")==28,
          "1.15 source counts do not match native catalog");

    World w{4200};auto& core=w.seed_core();
    core.seed_actor("FIRM",50);core.seed_actor("MINER",0);
    core.seed_actor("SHIPPING",10);core.seed_region("R","STATE");
    w.seed_standard_industries();
    check(w.state().industry_classes.size()==13,"13 industry roots not initialized");
    w.seed_building_facility("FOOD","FIRM","R",3,
                            "vic3_115.urban.food_industries");
    w.seed_building_facility("MINE","MINER","R",3,
                            "vic3_115.rural.iron_mines");
    w.seed_building_facility("PORT","SHIPPING","R",2,
                            "vic3_115.development.port");
    check(rejects([&]{
        w.seed_building_facility("GHOST","FIRM","R",1,
                                  "vic3_115.urban.urban_center");
    }) && !core.facilities().contains("GHOST"),
    "derived urban-center must not create an asset");
    check(rejects([&]{
        w.seed_building_facility("MONEY","FIRM","R",1,
                                  "vic3_115.urban.financial_districts");
    }) && !core.facilities().contains("MONEY"),
    "financial district is an ownership view, not a free factory");

    ResourceSite ore;
    ore.id="ORE";ore.site="MINE";ore.owner="MINER";ore.region="R";
    ore.good="coal";ore.monthly_capacity=3;
    check(rejects([&]{w.seed_building_resource_site(ore);}) &&
          w.state().resource_sites.empty(),
          "iron mine accepted a mismatched coal resource");
    ore.good="iron";w.seed_building_resource_site(ore);
    IndustryRecipe wrong;
    wrong.id="PORT_GROCERIES";wrong.site="PORT";wrong.industry_class="LOGI";
    wrong.inputs={{"grain",1}};wrong.outputs={{"groceries",1}};
    wrong.workers_per_batch=1;
    check(rejects([&]{w.seed_building_recipe(wrong);}),
          "port incorrectly became a manufacturing recipe");

    IndustryRecipe food;
    food.id="BREAD";food.site="FOOD";food.industry_class="MANU";
    food.inputs={{"grain",1},{"grain",2}};food.outputs={{"groceries",2}};
    food.workers_per_batch=1;
    w.seed_building_recipe(food);
    core.seed_stock("FIRM","R","grain",6);
    check(w.building_production_capacity("BREAD").feasible_batches==0,
          "unemployed staff incorrectly created product capacity");
    const auto worker=seed_worker(w,2);
    World::Plan p;
    p[2].push_back([worker](Stage& s){
        s.phase_c().hire(worker,2,"FIRM",1);
    });
    w.advance(p);
    const auto capacity=w.building_production_capacity("BREAD");
    check(capacity.equipment_batches==3 && capacity.labor_batches==2 &&
          capacity.input_batches==2 && capacity.feasible_batches==2 &&
          w.core().stock("FIRM","R","grain")==6,
          "capacity must quote the cumulative ingredient requirement without consuming stock");
    World::Plan production;
    production[4].push_back([](Stage& s){s.manufacture("BREAD",2);});
    w.advance(production);
    check(w.building_production_capacity("BREAD").feasible_batches==0,
          "exhausted physical inputs should cap future production");
    check(w.core().stock("FIRM","R","groceries")==4 &&
          w.core().stock("FIRM","R","grain")==0 &&
          w.realized_batches("MANU",4200,4201)==2,
          "building recipe did not perform real inventory-backed production");
    check(w.site_archetype("PORT")->industry=="LOGI" &&
          !w.state().recipes.contains("PORT_GROCERIES"),
          "transport facility has acquired unsupported free service output");
    const auto before=SnapshotCodec::encode(w);
    auto after=SnapshotCodec::decode(before);
    check(SnapshotCodec::encode(after)==before &&
          after.site_archetype("FOOD") &&
          after.site_archetype("FOOD")->name_en=="Food Industries" &&
          after.site_archetype("MINE")->representative_good=="iron",
          "building site provenance did not round-trip in snapshot");
}
static void test_construction_and_recipe_before_commission() {
    World w{4300};auto& c=w.seed_core();
    c.seed_actor("CLIENT",100);c.seed_actor("BUILDER",20);
    c.seed_region("R","STATE");
    w.seed_standard_industries();
    ConstructionProject project;
    project.id="NEW_STEEL";project.client="CLIENT";project.contractor="BUILDER";
    project.region="R";project.target_site="STEEL_SITE";
    project.material_good="stone";project.work_required=1;
    project.material_per_work=1;project.workers_per_work=1;
    project.target_capacity=4;project.cash_price_per_work=10;
    w.seed_building_construction(project,"vic3_115.urban.steel_mills");
    IndustryRecipe recipe;
    recipe.id="MAKE_STEEL";recipe.site="STEEL_SITE";recipe.industry_class="MANU";
    recipe.inputs={{"iron",1},{"coal",1}};
    recipe.outputs={{"steel",1}};recipe.workers_per_batch=1;
    auto missing_coal=recipe;
    missing_coal.id="BAD_STEEL";
    missing_coal.inputs={{"iron",1}};
    check(rejects([&]{w.seed_building_recipe(missing_coal);}) &&
          !w.state().recipes.contains("BAD_STEEL"),
          "steel archetype accepted recipe without physical coal input");
    w.seed_building_recipe(recipe);
    check(!c.facilities().contains("STEEL_SITE") &&
          !w.construction("NEW_STEEL").commissioned &&
          w.site_archetype("STEEL_SITE")->name_en=="Steel Mills",
          "planned factory was prematurely materialized");
    const auto data=SnapshotCodec::encode(w);
    auto restored=SnapshotCodec::decode(data);
    check(SnapshotCodec::encode(restored)==data &&
          restored.state().recipes.contains("MAKE_STEEL") &&
          !restored.core().facilities().contains("STEEL_SITE"),
          "planned building or recipe lost across save/load");
    // Completion is not inferred from a building type. It still costs real
    // construction labor, materials and a settled construction invoice.
    c.seed_stock("BUILDER","R","stone",1);
    const auto worker=seed_worker(w,1);
    World::Plan construction;
    construction[1].push_back([](Stage& s){s.plan_work("NEW_STEEL",1);});
    construction[2].push_back([worker](Stage& s){
        s.phase_c().hire(worker,1,"BUILDER",1);
    });
    construction[4].push_back([](Stage& s){s.perform_work("NEW_STEEL",1);});
    construction[5].push_back([](Stage& s){s.pay_work("NEW_STEEL",1);});
    construction[8].push_back([](Stage& s){s.capitalize_work("NEW_STEEL",1);});
    w.advance(construction);
    check(w.construction("NEW_STEEL").ready &&
          !w.core().facilities().contains("STEEL_SITE"),
          "proposed industrial site started before construction completion");
    w.advance();
    check(w.construction("NEW_STEEL").commissioned &&
          w.core().facility("STEEL_SITE").capacity==4 &&
          w.site_archetype("STEEL_SITE")->industry=="MANU" &&
          w.core().phase_d_wip("CLIENT")==0,
          "commissioning lost archetype or bypassed real WIP");
}
static void test_farm_with_real_material_and_renewable_crop() {
    World w{4400};auto& c=w.seed_core();
    c.seed_actor("FARMER",50);c.seed_region("R","STATE");
    w.seed_standard_industries();
    w.seed_building_facility("FIELD","FARMER","R",4,
                            "vic3_115.rural.wheat_farms");
    ResourceSite crop;
    crop.id="WHEAT";crop.site="FIELD";crop.owner="FARMER";crop.region="R";
    crop.good="grain";crop.monthly_capacity=4;
    crop.renewable=true;crop.standing_biomass=4;crop.carrying_capacity=6;
    crop.renewal_per_month=1;crop.operational_inputs_per_unit={{"seed_material",1}};
    w.seed_building_resource_site(crop);
    c.seed_stock("FARMER","R","seed_material",3);
    const auto worker=seed_worker(w,3);
    World::Plan p;
    p[2].push_back([worker](Stage& s){s.phase_c().hire(worker,3,"FARMER",1);});
    p[4].push_back([](Stage& s){s.extract_resource("WHEAT",2);});
    w.advance(p);
    check(w.building_resource_capacity("WHEAT").feasible_units==1,
          "crop capacity ignored remaining paid inputs or physical resource flow");
    check(w.core().stock("FARMER","R","grain")==2 &&
          w.core().stock("FARMER","R","seed_material")==1 &&
          w.resource_site("WHEAT").standing_biomass==3,
          "real crop resources/materials not consumed or generated atomically");
    const auto bytes=SnapshotCodec::encode(w);
    check(SnapshotCodec::encode(SnapshotCodec::decode(bytes))==bytes,
          "farm operational input was lost by snapshot codec");
    World::Plan unsupported;
    unsupported[4].push_back([](Stage& s){s.extract_resource("WHEAT",2);});
    check(rejects([&]{w.advance(unsupported);}) &&
          w.core().stock("FARMER","R","seed_material")==1 &&
          w.core().stock("FARMER","R","grain")==2,
          "farm material shortage must rollback all actual production");
}
static void test_actual_geographic_site_conditions() {
    vic25::phasee::World map{4500};
    auto& c=map.seed_core().seed_core();
    c.seed_actor("FARMER",0);c.seed_actor("CARRIER",0);
    c.seed_actor("MINER",0);
    map.seed_province(10,"INLAND","STATE",1000);
    map.seed_province(11,"COAST","STATE",1000);
    check(rejects([&]{
        map.seed_building_in_province("FALSE_PORT","CARRIER",10,2,
                                     "vic3_115.development.port");
    }),"inland port accepted without coastal topology");
    map.seed_coast(11,55);
    map.seed_building_in_province("PORT","CARRIER",11,2,
                                 "vic3_115.development.port");
    check(rejects([&]{
        map.seed_building_in_province("UNOWNED_FIELD","FARMER",10,2,
                                     "vic3_115.rural.wheat_farms");
    }),"unowned farmland treated as a cultivated parcel");
    c.seed_shares("land:INLAND:field1","FARMER",1);
    map.seed_building_in_province("FARM","FARMER",10,2,
                                 "vic3_115.rural.wheat_farms",
                                 "land:INLAND:field1");
    check(rejects([&]{
        map.seed_building_in_province("FALSE_MINE","MINER",10,2,
                                     "vic3_115.rural.iron_mines");
    }),"mineral facility accepted with no established extraction title");
    c.seed_shares("mining_right:INLAND:ore1","MINER",1);
    map.seed_building_in_province("MINE","MINER",10,2,
                                 "vic3_115.rural.iron_mines",
                                 "mining_right:INLAND:ore1");
    check(rejects([&]{
        map.seed_building_in_province("NO_RAIL","CARRIER",10,2,
                                     "vic3_115.development.railway");
    }),"rail hub without physical rail link accepted");
    map.seed_geographic_link("RAIL1",10,11,"rail");
    map.seed_building_in_province("RAIL","CARRIER",10,2,
                                 "vic3_115.development.railway");
    check(map.core().site_archetype("PORT")->industry=="LOGI" &&
          map.core().site_archetype("MINE")->industry=="EXTR",
          "siting eligibility did not create validated physical buildings");
}
static void national_art_amendment_changes_actual_academy_output() {
    using namespace vic25::phasec;
    enum class Rule { none,ethnostate,supremacy,nominal_parent,foreign,local,custom,wrong_parent };
    const auto run=[](Rule rule,Quantity normal,bool bound=true) {
        World w{24000};
        auto& c=w.seed_core();
        c.seed_region("R","STATE");c.seed_actor("STATE",0);
        c.seed_actor("ACADEMY",50);
        c.seed_government("STATE","HEAD","PM",5,3);
        c.seed_p1_constitution("STATE",{P1GovernancePrinciple::monarchy,
            P1PowerDistribution::autocracy,P1LegislatureKind::none,"fixture:constitution"});
        const std::string authority=rule==Rule::foreign?"FOREIGN":"STATE";
        if(rule==Rule::foreign) {
            c.seed_region("OTHER","FOREIGN");c.seed_actor("FOREIGN",0);
            c.seed_government("FOREIGN","FH","FP",5,3);
            c.seed_p1_constitution("FOREIGN",{P1GovernancePrinciple::monarchy,
                P1PowerDistribution::autocracy,P1LegislatureKind::none,"fixture:foreign"});
        }
        if(rule!=Rule::none) {
            P2BaseLaw policy;
            policy.id="SPEECH";policy.country=authority;
            policy.domain=rule==Rule::nominal_parent||rule==Rule::wrong_parent?
                "free_speech":"citizenship";
            policy.base_choice=rule==Rule::nominal_parent?"law_censorship":
                rule==Rule::supremacy?"law_national_supremacy":"law_ethnostate";
            policy.scope="national";policy.legal_basis="fixture:recognized-parent";
            if(rule==Rule::wrong_parent)policy.base_choice="law_protected_speech";
            if(rule==Rule::local||rule==Rule::custom)policy.domain="custom_speech";
            if(rule==Rule::local) {
                policy.tier=P2NormTier::local_ordinance;
                policy.scope="R";
            }
            c.p2_seed_base(policy);
            c.p2_seed_amendment({"amendment_degenerate_art",policy.id,"fixture:art","",
                {{"art-clause",authority,P2ClauseKind::political_association_allowed,1}}});
        }
        w.seed_standard_industries();
        if(bound)w.seed_building_facility("ART","ACADEMY","R",31,
                                        "vic3_115.urban.arts_academy");
        else c.seed_production_facility("ART","ACADEMY","R",31);
        IndustryRecipe recipe;
        recipe.id="ART";recipe.site="ART";recipe.industry_class="SERV";
        recipe.inputs={{"fabric",1},{"dye",1}};recipe.outputs={{"fine_art",normal}};
        recipe.workers_per_batch=1;recipe.nonmarket_waste_per_batch=10;
        if(bound)w.seed_building_recipe(recipe);else w.seed_recipe(recipe);
        c.seed_stock("ACADEMY","R","fabric",1);c.seed_stock("ACADEMY","R","dye",1);
        const auto pop=seed_worker(w,1);
        auto& people=c.seed_population();
        const auto wallet="HH:"+std::to_string(people.slice(pop).key.household);
        c.seed_actor(wallet,0);
        people.hire(pop,1,"ACADEMY","artist",31,vic25::phaseb::JobRequirements{});
        World::Plan plan;
        plan[4].push_back([](Stage& stage){stage.manufacture_daily("ART",1,1,31);});
        plan[5].push_back([wallet](Stage& stage){
            stage.phase_c().wages_under_law("ACADEMY",wallet,"STATE",1,"STATE");
        });
        w.advance_daily(plan,true,false,1,31);
        const auto& actual=w.core();
        check(actual.cash("ACADEMY")==49&&actual.cash(wallet)==1&&
              actual.stock("ACADEMY","R","fabric")==0&&
              actual.stock("ACADEMY","R","dye")==0&&
              w.state().actual_production_runs.back().batches==1&&
              w.state().cumulative_nonmarket_waste.at("ART")==10,
              "academy output multiplier changed real inputs, wages, batches or waste");
        const auto save=vic25::phased::SnapshotCodec::encode(w);
        check(vic25::phased::SnapshotCodec::encode(vic25::phased::SnapshotCodec::decode(save))==save,
              "academy production did not preserve snapshot semantics");
        return actual.stock("ACADEMY","R","fine_art");
    };
    check(run(Rule::none,10)==10,"baseline academy lacks actual output");
    check(run(Rule::ethnostate,10)==9,"national amendment did not reduce academy output by 10%");
    check(run(Rule::supremacy,10)==9,"authored alternative parent lost academy penalty");
    check(run(Rule::ethnostate,1)==1,"one-unit output rolled back or removed paid work");
    for(const auto scope:{Rule::nominal_parent,Rule::foreign,Rule::local,
                         Rule::custom,Rule::wrong_parent})
        check(run(scope,10)==10,"invalid amendment provenance affected the academy");
    check(run(Rule::ethnostate,10,false)==10,"unbound SERV site inherited academy effect");
}

static void tooling_methods_consume_their_own_physical_ingredients() {
    const std::vector<std::vector<Input>> methods{
        {{"wood",3}},{{"wood",3},{"iron",2}},
        {{"wood",3},{"steel",2}},{{"steel",3},{"rubber",1}}
    };
    for(const auto& inputs:methods) {
        World w{4200};auto& c=w.seed_core();
        c.seed_actor("FIRM",50);c.seed_region("R","STATE");
        w.seed_standard_industries();
        w.seed_building_facility("TOOLS","FIRM","R",3,
            "vic3_115.urban.tooling_workshops");
        IndustryRecipe r;
        r.id="METHOD";r.site="TOOLS";r.industry_class="MANU";
        r.inputs=inputs;r.outputs={{"tools",4}};r.workers_per_batch=1;
        auto invalid=r;invalid.inputs={{"steel",2}};
        check(rejects([&]{w.seed_building_recipe(invalid);}),
              "tooling without wood or a complete machined-steel input set");
        invalid.inputs={{"rubber",1}};
        check(rejects([&]{w.seed_building_recipe(invalid);}),
              "rubber alone must not create tools");
        w.seed_building_recipe(r);
        for(const auto& row:inputs)c.seed_stock("FIRM","R",row.good,row.per_unit);
        const auto person=seed_worker(w,1);
        World::Plan hire;
        hire[2].push_back([person](Stage& stage) {
            stage.phase_c().hire(person,1,"FIRM",1);
        });
        w.advance(hire);
        World::Plan manufacture;
        manufacture[4].push_back([](Stage& stage){stage.manufacture("METHOD",1);});
        w.advance(manufacture);
        check(w.core().stock("FIRM","R","tools")==4,
              "selected tooling method did not produce real tools");
        for(const auto& row:inputs)
            check(w.core().stock("FIRM","R",row.good)==0,
                  "tooling did not consume its declared input");
        const auto saved=SnapshotCodec::encode(w);
        check(SnapshotCodec::encode(SnapshotCodec::decode(saved))==saved,
              "tooling methods did not round-trip");
    }
}

static void electrics_recipe_keeps_both_material_contracts() {
    World w{4200};
    auto& core=w.seed_core();
    core.seed_actor("FIRM",50);core.seed_region("R","STATE");
    w.seed_standard_industries();
    w.seed_building_facility("ELECTRICS","FIRM","R",2,
                            "vic3_115.urban.electrics_industries");
    IndustryRecipe recipe;
    recipe.site="ELECTRICS";recipe.id="FOUR_INPUT";recipe.industry_class="MANU";
    recipe.inputs={{"iron",4},{"rubber",4},{"copper",3},{"tools",3}};
    recipe.outputs={{"telephones",12}};recipe.workers_per_batch=1;
    for(const auto* missing:{"iron","rubber","copper","tools"}) {
        auto incomplete=recipe;
        std::erase_if(incomplete.inputs,[&](const auto& input){return input.good==missing;});
        check(rejects([&]{w.seed_building_recipe(incomplete);}),
              "a no-steel telephone method accepted a missing real input");
    }
    auto radio=recipe;
    radio.outputs={{"radios",12}};
    check(rejects([&]{w.seed_building_recipe(radio);}),
          "telephone input alternative changed the existing radio rule");
    w.seed_building_recipe(recipe);
    auto prototype=recipe;
    prototype.id="PROTOTYPE";
    prototype.inputs={{"tools",1},{"steel",1},{"copper",1}};
    prototype.outputs={{"telephones",1}};
    w.seed_building_recipe(prototype);
    radio.id="LEGACY_RADIO";radio.inputs={{"tools",1},{"steel",1}};
    w.seed_building_recipe(radio);
    const auto checkpoint=SnapshotCodec::encode(w);
    check(SnapshotCodec::encode(SnapshotCodec::decode(checkpoint))==checkpoint,
          "new telephone inputs invalidated existing recipes or replay");
}

static void food_industry_distillation_uses_actual_ingredients() {
    World w{4200};
    auto& core=w.seed_core();
    core.seed_region("R","STATE");
    w.seed_standard_industries();
    for(const auto* id:{"BAKERY","POT","PATENT","PATENT_SHORT"}) {
        core.seed_actor(id,50);
        w.seed_building_facility(id,id,"R",3,"vic3_115.urban.food_industries");
        core.seed_stock(id,"R","grain",8);
    }
    core.seed_stock("POT","R","sugar",5);
    core.seed_stock("POT","R","glass",1);
    core.seed_stock("PATENT","R","sugar",5);
    core.seed_stock("PATENT","R","glass",1);
    core.seed_stock("PATENT","R","copper",1);
    core.seed_stock("PATENT_SHORT","R","sugar",5);
    core.seed_stock("PATENT_SHORT","R","glass",1);
    IndustryRecipe bakery;
    bakery.id=bakery.site="BAKERY";bakery.industry_class="MANU";
    bakery.inputs={{"grain",8}};bakery.outputs={{"groceries",9}};
    bakery.workers_per_batch=1;
    auto pot=bakery;
    pot.id=pot.site="POT";
    pot.inputs={{"grain",8},{"sugar",5},{"glass",1}};
    pot.outputs={{"groceries",6},{"liquor",10}};
    for(const auto* missing:{"sugar","glass"}) {
        auto invalid=pot;
        std::erase_if(invalid.inputs,[&](const auto& i){return i.good==missing;});
        check(rejects([&]{w.seed_building_recipe(invalid);}),
              "distillation accepted a recipe without sugar or glass");
    }
    auto missing_sugar_coproduct=bakery;
    missing_sugar_coproduct.id=missing_sugar_coproduct.site="POT";
    missing_sugar_coproduct.byproducts={{"liquor",10}};
    check(rejects([&]{w.seed_building_recipe(missing_sugar_coproduct);}),
          "a liquor coproduct must not bypass distillery material checks");
    auto liquor_only=pot;
    liquor_only.outputs={{"liquor",10}};
    check(rejects([&]{w.seed_building_recipe(liquor_only);}),
          "food-industry stills must retain their grocery output");
    auto false_coproduct=pot;
    false_coproduct.outputs.push_back({"telephones",1});
    check(rejects([&]{w.seed_building_recipe(false_coproduct);}),
          "distillation must not permit unrelated outputs");
    auto patent=pot;
    patent.id=patent.site="PATENT";
    patent.inputs.push_back({"copper",1});
    patent.outputs={{"groceries",5},{"liquor",15}};
    w.seed_building_recipe(bakery);
    w.seed_building_recipe(pot);
    w.seed_building_recipe(patent);
    auto short_patent=patent;
    short_patent.id=short_patent.site="PATENT_SHORT";
    w.seed_building_recipe(short_patent);
    World::Plan hire;
    Id partition=1;
    for(const auto* id:{"BAKERY","POT","PATENT","PATENT_SHORT"}) {
        const auto worker=seed_worker(w,1,partition++);
        hire[2].push_back([id,worker](Stage& s){s.phase_c().hire(worker,1,id,1);});
    }
    w.advance(hire);
    check(w.building_production_capacity("BAKERY").feasible_batches==1 &&
          w.building_production_capacity("POT").feasible_batches==1 &&
          w.building_production_capacity("PATENT").feasible_batches==1 &&
          w.building_production_capacity("PATENT_SHORT").feasible_batches==0,
          "missing copper must limit patent stills but not bakery or pot stills");
    World::Plan production;
    production[4].push_back([](Stage& s){
        s.manufacture("BAKERY",1);
        s.manufacture("POT",1);
        s.manufacture("PATENT",1);
    });
    w.advance(production);
    check(w.core().stock("BAKERY","R","groceries")==9 &&
          w.core().stock("BAKERY","R","liquor")==0 &&
          w.core().stock("POT","R","groceries")==6 &&
          w.core().stock("POT","R","liquor")==10 &&
          w.core().stock("POT","R","sugar")==0 &&
          w.core().stock("POT","R","glass")==0 &&
          w.core().stock("PATENT","R","groceries")==5 &&
          w.core().stock("PATENT","R","liquor")==15 &&
          w.core().stock("PATENT","R","copper")==0 &&
          w.core().stock("PATENT_SHORT","R","grain")==8 &&
          w.core().stock("PATENT_SHORT","R","liquor")==0,
          "bakery and pot stills did not preserve their separate inventory contracts");
    const auto checkpoint=SnapshotCodec::encode(w);
    check(SnapshotCodec::encode(SnapshotCodec::decode(checkpoint))==checkpoint,
          "distillery production and pending shortage did not survive reload");
}

static void actual_methods_and_enacted_law() {
    using namespace vic25::phasec;
    for(const std::string law:{"interventionism","industry_banned","extraction_economy"}) {
        World w{24000};
        auto& c=w.seed_core();
        c.seed_region("R","STATE");c.seed_actor("STATE",0);
        c.seed_actor("MILL",1000);c.seed_actor("MINE",500);
        c.seed_government("STATE","HEAD","PM",5,3);
        c.seed_p1_constitution("STATE",{P1GovernancePrinciple::monarchy,
            P1PowerDistribution::autocracy,P1LegislatureKind::none,"fixture:constitution"});
        P2BaseLaw act;
        act.country="STATE";act.domain="economic_system";act.id="ECON";
        act.base_choice="law_"+law;act.scope="national";act.legal_basis="fixture:constitution";
        c.p2_seed_base(act);
        w.seed_standard_industries();
        w.seed_building_facility("SM","MILL","R",3,"vic3_115.urban.steel_mills");
        w.seed_building_facility("ENG","MILL","R",1,"vic3_115.urban.motor_industries");
        w.seed_building_facility("PAPER","MILL","R",1,"vic3_115.urban.paper_mills");
        for(const auto& m:industry_methods()) {
            if(m.key=="steam_engines"||m.key=="pulp") {
                const auto r=m.recipe(m.key=="pulp"?"PAPER":"ENG");
                w.seed_building_recipe(r);
                check(w.state().permits(w.core(),r,"R")==(m.key=="pulp"||law=="interventionism"),
                      "heavy industry restriction leaked into light industry");
            }
        }
        w.seed_building_facility("IM","MINE","R",12,"vic3_115.rural.iron_mines");
        ResourceSite mine;
        mine.id="ore";mine.site="IM";mine.region="R";mine.owner="MINE";
        mine.good="iron";mine.monthly_capacity=10;
        w.seed_building_resource_site(mine);
        const auto& base=industry_methods().front();
        auto r=base.recipe("SM");
        auto invalid=r;invalid.inputs[0].per_unit=1;
        check(rejects([&]{w.seed_building_recipe(invalid);}),"changed method input was accepted");
        w.seed_building_recipe(r);
        w.seed_technology({"bessemer_process",{},false});
        w.seed_building_recipe(industry_methods().at(1).recipe("SM"));
        c.seed_stock("MILL","R","iron",12);c.seed_stock("MILL","R","coal",6);
        const auto workers=seed_worker(w,10);
        World::Plan hire;
        hire[2].push_back([workers](Stage& s){s.phase_c().hire(workers,10,"MILL",1);});
        w.advance(hire);
        check(w.building_resource_capacity("ore").available_flow==
              (law=="extraction_economy"?11:10),"mine flow did not use enacted law");
        check(!w.building_production_capacity("method/SM/converter").technology_ready,
              "uninstalled method was enabled");
        World::Plan run;
        run[4].push_back([r](Stage& s){s.manufacture(r.id,1);});
        if(law!="interventionism") {
            check(w.building_production_capacity(r.id).feasible_batches==0&&
                  rejects([&]{w.advance(run);})&&w.core().stock("MILL","R","iron")==12,
                  "prohibited method consumed goods");
        } else {
            w.advance(run);
            check(w.core().stock("MILL","R","iron")==4&&w.core().stock("MILL","R","coal")==0&&
                  w.core().stock("MILL","R","steel")==13,"steel lot did not settle");
        }
    }
}
int main() {
    try {
        actual_methods_and_enacted_law();
        test_native_catalog_and_actual_production();
        tooling_methods_consume_their_own_physical_ingredients();
        electrics_recipe_keeps_both_material_contracts();
        food_industry_distillation_uses_actual_ingredients();
        national_art_amendment_changes_actual_academy_output();
        test_construction_and_recipe_before_commission();
        test_farm_with_real_material_and_renewable_crop();
        test_actual_geographic_site_conditions();
        std::cout<<"Vic3 1.15 / VIC2.5 building P0/P1 catalogue, recipe, snapshot PASS\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"Building P0/P1 FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
