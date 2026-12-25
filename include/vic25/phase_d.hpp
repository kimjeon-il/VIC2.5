#pragma once
// Phase D bounded vertical integration with the Phase C atomic staging engine.
// phase-d-cpp/0.1: construction + production recipes + funded research +
// evidence-based knowledge activation + existing-site technique adoption.
// This deliberately does not claim all D-C/I/T acceptance cases are implemented.

#include "vic25/phase_c.hpp"
#include "vic25/building_catalog.hpp"
#include "vic25/building_operating_profiles.hpp"
#include "vic25/day_budget.hpp"
#include "vic25/power_grid.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace vic25::p0 { class DailyGame; }
namespace vic25::phased {
using Money=phasec::Money;
using People=phaseb::People;
using Quantity=vic25::Quantity;
using Id=phaseb::Id;

inline void require(bool p,const char* why) {
    if(!p) throw std::invalid_argument(why);
}
inline std::int64_t product(std::int64_t a,std::int64_t b) {
    require(a>=0 && b>=0,"phase D negative factor");
    return phaseb::mul_checked(a,b);
}
// Check the actual unreserved treasury against an invoice and the cash floor.
inline bool construction_funding_covers(Money cash,Money reserve,Money invoice) {
    return cash>=reserve && cash-reserve>=invoice;
}
enum class KnowledgeLevel : std::uint8_t { unknown, observed, understood, usable };


struct ConstructionProject {
    std::string id, client, contractor, region, material_good, target_site;
    Quantity work_required{},material_per_work{},target_capacity{};
    People workers_per_work{};
    Money cash_price_per_work{};
    Quantity accepted_work{}, paid_work{}, capitalized_work{}, planned_work{};
    Money capitalized_value{};
    bool ready{}, commissioned{};
    std::int64_t ready_month{-1};
    bool permit_required{}, permit_valid{true};
    bool inspection_required{}, inspected{true};
    bool allow_accrued_invoice_commission{};
};
struct WorkPackage {
    std::string id, project, material_good;
    Quantity required_work{}, accepted_work{}, rejected_work{}, planned_work{};
    Quantity material_per_work{};
    People workers_per_work{};
    std::int64_t earliest_month{}, curing_months{}, finished_month{-1};
    std::vector<std::string> predecessors;
};
struct IndustryClass {
    std::string id, parent, description;
};
// An active extraction/harvest site. Underground reserve totals never exist here.
struct ResourceSite {
    std::string id,site,owner,region,good;
    Quantity monthly_capacity{};          // operational flow, NOT an underground stock
    Quantity produced_this_month{}, cumulative_output{}; // actual produced goods
    Quantity standing_biomass{}, renewal_per_month{}, carrying_capacity{}; // renewable ONLY
    People workers_per_unit{1};
    Quantity site_service_per_unit{1};
    std::uint32_t decline_ppm_active_month{}; // activity-based next-month throughput decline
    Quantity decline_remainder{};        // fractional ppm remainder, NOT reserve quantity
    bool renewable{};
    // Real operational consumables, optionally specified by scenario; unlike
    // extraction equipment these goods are actually debited per harvested unit.
    std::vector<Input> operational_inputs_per_unit;
};
struct IndustryRecipe {
    std::string id, site, tech_id, industry_class;
    std::vector<Input> inputs, outputs, byproducts;
    Quantity nonmarket_waste_per_batch{};
    People workers_per_batch{};
    Quantity capacity_per_batch{1};
    bool needs_retrofit{}; // retrofit pipeline remains unsupported by this slice
    bool requires_same_stage_nonstorable_energy{}; // requires a registered local service contract
};
// Complete operating lots in scenario units. One skilled post (when
// needed) belongs to the crew, with no extra labor or payroll created.
struct Method {
    std::string key,building,technology;
    std::vector<Input> ingredients;
    Input product;
    People crew;
    int skill;
    bool steam{},dispatch{};
    std::optional<Input> joint_output{};
    IndustryRecipe recipe(const std::string& site)const {
        IndustryRecipe r;
        r.id="method/"+site+"/"+key;r.site=site;
        r.industry_class=building=="arts_academy"?"SERV":"MANU";
        r.inputs=ingredients;r.outputs={product};r.workers_per_batch=crew;
        if(joint_output)r.outputs.push_back(*joint_output);
        r.tech_id=technology;r.requires_same_stage_nonstorable_energy=dispatch;
        return r;
    }
};
inline const std::vector<Method>& industry_methods() {
    static const std::vector<Method> catalogue{
        {"crucible","steel_mills","",{{"iron",8},{"coal",6}},{"steel",13},10,0},
        {"converter","steel_mills","bessemer_process",{{"iron",12},{"coal",6}},{"steel",18},10,30},
        {"hearth","steel_mills","open_hearth_process",{{"iron",18},{"coal",6}},{"steel",24},10,45},
        {"arc","steel_mills","electric_arc_process",{{"iron",20},{"coal",6},{"electricity",6}},{"steel",30},10,60,false,true},
        {"wooden","tooling_workshops","",{{"wood",3}},{"tools",3},10,0},
        {"forged","tooling_workshops","steelworking",{{"wood",3},{"iron",2}},{"tools",6},10,20},
        {"machined","tooling_workshops","mechanical_tools",{{"wood",3},{"steel",2}},{"tools",8},10,35},
        {"steam","tooling_workshops","watertube_boiler",{{"wood",3},{"steel",2},{"coal",2}},{"tools",8},7,40,true},
        {"rotary","tooling_workshops","rotary_valve_engine",{{"wood",3},{"steel",2},{"coal",3}},{"tools",8},6,50,true},
        {"gripped","tooling_workshops","vulcanization",{{"steel",3},{"rubber",1}},{"tools",11},10,50},
        {"loom","textile_mills","",{{"fabric",8}},{"clothes",9},10,0},
        {"dyeing","textile_mills","lathe",{{"fabric",8},{"dye",1}},{"clothes",12},10,20},
        {"power_loom","textile_mills","mechanized_workshops",{{"fabric",12},{"dye",2},{"tools",1}},{"clothes",20},10,35},
        {"bakery","food_industries","",{{"grain",8}},{"groceries",9},10,0},
        {"sweetened","food_industries","distillation",{{"grain",8},{"sugar",3}},{"groceries",13},10,20},
        {"leavened","food_industries","baking_powder",{{"grain",16},{"sugar",6}},{"groceries",24},10,35},
        {"electric_sewing","textile_mills","electrical_capacitors",{{"fabric",12},{"dye",4},{"tools",2},{"copper",1},{"electricity",2}},{"clothes",28},10,50,false,true},
        {"joinery","furniture_manufacturies","",{{"wood",6},{"fabric",2}},{"furniture",9},10,0},
        {"turned","furniture_manufacturies","lathe",{{"wood",6},{"fabric",2},{"tools",1}},{"furniture",13},10,25},
        {"forest_glass","glassworks","",{{"wood",6}},{"glass",6},10,0},
        {"leaded","glassworks","lathe",{{"wood",4},{"lead",2}},{"glass",8},10,25},
        {"crystal","glassworks","crystal_glass",{{"lead",7}},{"glass",12},10,45},
        {"pulp","paper_mills","",{{"wood",6}},{"paper",8},10,0},
        {"sulfite","paper_mills","mechanical_tools",{{"wood",6},{"sulfur",2}},{"paper",14},10,25},
        {"bleached","paper_mills","chemical_bleaching",{{"wood",6},{"sulfur",2},{"dye",2}},{"paper",20},10,40},
        {"fertilizer","fertilizer_plants","",{{"sulfur",6},{"iron",2}},{"fertilizer",18},10,0},
        {"enriched","fertilizer_plants","improved_fertilizer",{{"sulfur",6},{"iron",6}},{"fertilizer",28},10,40},
        {"synthetic_dyes","synthetics_plants","aniline",{{"sulfur",4},{"fertilizer",6}},{"dye",16},10,35},
        {"rayon","synthetics_plants","art_silk",{{"sulfur",4},{"fertilizer",6},{"wood",2}},{"dye",14},10,50,false,false,Input{"silk",6}},
        {"steam_engines","motor_industries","",{{"steel",6}},{"engines",8},10,0},
        {"electric_engines","motor_industries","electric_railway",{{"steel",8},{"copper",2},{"electricity",4}},{"engines",16},10,50,false,true},
        {"diesel","motor_industries","compression_ignition",{{"steel",10},{"oil",10}},{"engines",24},10,55},
        {"sail","shipyards","",{{"wood",8},{"fabric",4}},{"clippers",8},10,0},
        {"composite","shipyards","screw_frigate",{{"wood",4},{"hardwood",4},{"fabric",4},{"engines",1}},{"clippers",14},10,25},
        {"steamers","shipyards","gantry_cranes",{{"steel",6},{"coal",2},{"engines",2}},{"steamers",13},10,40},
        {"welded","shipyards","arc_welding",{{"steel",6},{"engines",2},{"electricity",6}},{"steamers",16},10,60,false,true},
        {"touring","automotive_industries","combustion_engine",{{"engines",2},{"rubber",1},{"oil",1}},{"automobiles",6},10,40},
        {"mass_motor","automotive_industries","compression_ignition",{{"engines",2},{"rubber",2},{"oil",2}},{"automobiles",10},10,55},
        {"telephone","electrics_industries","telephone",{{"iron",4},{"rubber",4},{"copper",3},{"tools",3}},{"telephones",12},10,45},
        {"broadcast","electrics_industries","radio",{{"iron",4},{"rubber",4},{"copper",3},{"tools",3},{"electricity",10}},{"telephones",8},10,60,false,true,Input{"radios",8}},
        {"studio","arts_academy","",{{"fabric",1},{"dye",1}},{"fine_art",2},4,25},
        {"gallery","arts_academy","photography",{{"fabric",1},{"dye",1},{"paper",2}},{"fine_art",4},4,45},
        // Financial lots for the remaining abstract procurement categories.
        {"small_arms_contract","arms_industries","",{{"steel",2},{"tools",1}},{"small_arms",3},10,0},
        {"artillery_contract","artillery_foundry","",{{"steel",2},{"tools",1}},{"artillery",3},10,0},
        {"ammunition_contract","munition_plants","",{{"lead",2},{"explosives",1}},{"ammunition",3},10,0},
        {"explosives_contract","explosives_factory","",{{"fertilizer",2},{"sulfur",1}},{"explosives",3},10,0}
    };
    return catalogue;
}
inline const Method* production_method(const IndustryRecipe& r) {
    if(!r.id.starts_with("method/"))return nullptr;
    const std::string_view id=r.id;
    const auto prefix=std::string_view("method/").size();
    if(!id.substr(prefix).starts_with(r.site)||id.size()<=prefix+r.site.size()||
       id[prefix+r.site.size()]!='/')return nullptr;
    static const auto by_key=[] {
        std::map<std::string_view,const Method*> index;
        for(const auto& m:industry_methods())index.emplace(m.key,&m);
        return index;
    }();
    const auto it=by_key.find(id.substr(prefix+r.site.size()+1));
    return it==by_key.end()?nullptr:it->second;
}
inline bool method_matches(const std::string& binding,const IndustryRecipe& r) {
    const auto* m=production_method(r);
    if(!m)return !r.id.starts_with("method/");
    const auto same=[](const Input& a,const Input& b) {
        return a.good==b.good&&a.per_unit==b.per_unit;
    };
    return binding=="vic3_115.urban."+m->building&&r.tech_id==m->technology&&
           r.workers_per_batch==m->crew&&r.capacity_per_batch==1&&
           r.requires_same_stage_nonstorable_energy==m->dispatch&&
           !r.needs_retrofit&&r.byproducts.empty()&&r.nonmarket_waste_per_batch==0&&
           r.industry_class==(m->building=="arts_academy"?"SERV":"MANU")&&
           r.outputs.size()==(m->joint_output?2u:1u)&&same(r.outputs.front(),m->product)&&
           (!m->joint_output||same(r.outputs.back(),*m->joint_output))&&
           std::equal(r.inputs.begin(),r.inputs.end(),m->ingredients.begin(),m->ingredients.end(),same);
}
// Check output-specific material requirements for both recipe seeds and saves.
// Optional methods do not alter existing bakery or electrics prototype inputs.
inline bool building_recipe_materials_match(const building::OperatingProfile& spec,
                                       const IndustryRecipe& recipe) {
    if(recipe.id.starts_with("method/"))
        return method_matches(std::string(spec.id),recipe)&&
            std::all_of(recipe.outputs.begin(),recipe.outputs.end(),
                [&](const Input& output){return spec.output_allowed(output.good);});
    const auto has=[&](std::string_view good){
        return std::any_of(recipe.inputs.begin(),recipe.inputs.end(),
            [&](const Input& input){return input.good==good;});
    };
    const auto has_liquor=[](const std::vector<Input>& outputs) {
        return std::any_of(outputs.begin(),outputs.end(),
            [](const Input& output){return output.good=="liquor";});
    };
    if(spec.id=="vic3_115.urban.food_industries"&&
       (has_liquor(recipe.outputs)||has_liquor(recipe.byproducts))) {
        // Distillation shifts part of the grocery output to liquor. It never
        // buys groceries; the declared method can also require copper.
        bool groceries=false;
        for(const auto& output:recipe.outputs) {
            if(!spec.output_allowed(output.good))return false;
            groceries|=output.good=="groceries";
        }
        if(!groceries||!has("sugar")||!has("glass"))return false;
    }
    // Explicit, physically compatible tooling methods. Coefficients and tech
    // adoption still belong to the scenario's registered recipe.
    if(spec.id=="vic3_115.urban.tooling_workshops") {
        if(recipe.outputs.empty()||
           std::any_of(recipe.outputs.begin(),recipe.outputs.end(),
                [&](const Input& row){return !spec.output_allowed(row.good);}))
            return false;
        return has("wood") || (has("steel")&&has("rubber"));
    }
    const bool four_input_telephones=spec.id=="vic3_115.urban.electrics_industries"&&
        recipe.outputs.size()==1&&recipe.outputs.front().good=="telephones"&&
        has("iron")&&has("rubber")&&has("copper");
    for(const auto good:spec.required_input_goods)
        if(!good.empty()&&!(four_input_telephones&&good=="steel")&&!has(good))
            return false;
    return true;
}
// Quote each good once against the complete requirement for one batch or unit.
// Keep first occurrence order for local buying when available cash is tight.
inline std::vector<Input> input_totals(const std::vector<Input>& rows) {
    std::vector<Input> totals;
    totals.reserve(rows.size());
    std::map<std::string_view,std::size_t> index;
    for(const auto& row:rows) {
        const auto [where,first]=index.try_emplace(row.good,totals.size());
        if(first)totals.push_back(row);
        else {
            auto& total=totals[where->second].per_unit;
            total=phaseb::add_checked(total,row.per_unit);
        }
    }
    return totals;
}

inline std::vector<Input> recipe_input_totals(const IndustryRecipe& recipe) {
    auto rows=input_totals(recipe.inputs);
    if(recipe.requires_same_stage_nonstorable_energy)
        std::erase_if(rows,[](const Input& x){return x.good=="electricity";});
    return rows;
}

inline Quantity power_units(const IndustryRecipe& r) {
    if(!r.requires_same_stage_nonstorable_energy)return 0;
    const auto* method=production_method(r);
    if(method&&method->dispatch)
        for(const auto& row:method->ingredients)
            if(row.good=="electricity")return row.per_unit;
    return 0;
}
struct ProductionRun {
    std::string recipe;
    std::int64_t month{};
    Quantity batches{};
};
struct ResearchProject {
    std::string id, holder, sponsor, lab_site, region, material_good, tech_id;
    Quantity material_per_work{}, required_evidence{}, verified_work{}, planned_work{};
    People workers_per_work{};
    Money cash_cost_per_work{};
    Quantity paid_work{};
    bool reviewed{};
};
struct Evidence {
    std::string project;
    std::int64_t month{};
    Quantity units{};
};
struct TechnologyDefinition {
    std::string id;
    std::vector<std::string> prerequisites;
    bool licensed_for_commercial_use{};
};
struct TechnologyLicense {
    std::string id,tech,grantor,grantee;
    Money actual_fee{};
    std::int64_t valid_from{},valid_until{-1};
    bool paid{};
};
struct KnowledgeContact {
    std::string id,source,target,tech;
    Quantity required_instruction{},verified_instruction{},paid_instruction{};
    People teachers_per_work{1};
    Money tuition_per_work{};
    Quantity planned_instruction{};
    bool reviewed{};
};
struct KnowledgePromotion {
    std::string holder, tech;
    KnowledgeLevel next{KnowledgeLevel::usable};
};
struct Adoption {
    std::string site, owner, tech;
};

class World;
class Stage;

struct DomainState {
    std::map<std::string,ConstructionProject> constructions;
    std::map<std::string,WorkPackage> work_packages;
    std::map<std::string,IndustryClass> industry_classes;
    // Site -> immutable archetype identifier; descriptive binding, never a second asset ledger.
    std::map<std::string,std::string> site_archetypes;
    std::map<std::string,ResourceSite> resource_sites;
    std::map<std::string,Quantity> cumulative_nonmarket_waste;
    std::map<std::string,IndustryRecipe> recipes;
    std::vector<ProductionRun> actual_production_runs;
    std::map<std::string,LocalGrid> grids;
    std::vector<PowerDelivery> deliveries;
    std::map<std::string,ResearchProject> researches;
    std::map<std::string,TechnologyDefinition> technologies;
    std::map<std::string,TechnologyLicense> licenses;
    std::map<std::string,KnowledgeContact> contacts;
    std::map<std::pair<std::string,std::string>,KnowledgeLevel> knowledge;
    std::map<std::string,std::string> active_site_tech;
    std::map<std::int64_t,std::vector<KnowledgePromotion>> promotions;
    std::map<std::int64_t,std::vector<Adoption>> pending_adoptions;
    std::vector<Evidence> research_evidence;
    std::vector<std::string> journal;
    std::uint64_t event_sequence{};
    // Phase C's stage10 increments people_.month() before stage11 validation.
    // Keep the original opening month for Phase D stage11 effective dates.
    std::int64_t opening_month{-1};

    [[nodiscard]] bool licensed(const std::string& holder,
                                 const std::string& tech,
                                 std::int64_t effective_month)const {
        auto t=technologies.find(tech);
        if(t==technologies.end() || !t->second.licensed_for_commercial_use)
            return true;
        for(const auto& [id,license]:licenses){
            (void)id;
            if(license.tech==tech && license.grantee==holder&&license.paid &&
               license.valid_from<=effective_month &&
               (license.valid_until<0||license.valid_until>=effective_month))
                return true;
        }
        return false;
    }
    [[nodiscard]] KnowledgeLevel level(const std::string& holder,
                                         const std::string& tech) const {
        auto it=knowledge.find({holder,tech});
        return it==knowledge.end()?KnowledgeLevel::unknown:it->second;
    }
    [[nodiscard]] bool permits(const phasec::IntegratedWorld& c,
            const IndustryRecipe& r,const std::string& region)const {
        const auto binding=site_archetypes.find(r.site);
        const auto* method=production_method(r);
        if(r.id.starts_with("method/")&&(!method||binding==site_archetypes.end()||
            !method_matches(binding->second,r)))return false;
        const bool steel=(binding!=site_archetypes.end()&&
                         binding->second=="vic3_115.urban.steel_mills")||
            std::any_of(r.outputs.begin(),r.outputs.end(),[](const Input& i){return i.good=="steel";});
        const bool heavy=steel||(method&&(
            method->building=="motor_industries"||method->building=="automotive_industries"||
            method->building=="electrics_industries"||method->building=="synthetics_plants"||
            method->building=="fertilizer_plants"||method->building=="explosives_factory"||
            method->building=="munition_plants"));
        if(!heavy&&!(method&&method->steam))return true;
        const auto law=c.p2_selected_law(c.sovereignty(region),"economic_system");
        return law!="industry_banned"&&(!heavy||law!="extraction_economy");
    }
    [[nodiscard]] bool service_connected(const phasec::IntegratedWorld& c,
            const IndustryRecipe& r,const std::string& owner,const std::string& region)const {
        if(!r.requires_same_stage_nonstorable_energy)return true;
        auto it=grids.find(region);
        if(!power_units(r)||it==grids.end())return false;
        const auto& grid=it->second;
        const auto& plant=c.facility(grid.site);
        const auto& tech=generator(grid.technique).technology;
        return plant.owner!=owner&&plant.region==region&&plant.capacity>plant.damaged&&
            !c.firm_bankrupt(plant.owner)&&c.outstanding_worker_wages(plant.owner)==0&&
            (tech.empty()||(level(plant.owner,tech)==KnowledgeLevel::usable&&
                            licensed(plant.owner,tech,c.month())));
    }
    [[nodiscard]] Money power_cost(const IndustryRecipe& r,const std::string& region)const {
        return power_units(r)?product(power_units(r),grids.at(region).rate):0;
    }
    [[nodiscard]] Quantity generator_capacity(const phasec::IntegratedWorld& c,
            const LocalGrid& grid,int day,int days,People committed=0)const {
        const auto& plant=c.facility(grid.site);
        const auto& unit=generator(grid.technique);
        const auto& pop=c.people();
        People labor=0,qualified=0;
        for(const auto& [id,job]:pop.jobs()) {
            if(job.employer!=plant.owner||job.count<=0||job.wage_per_month<=0)continue;
            const auto& key=pop.slice(id).key;
            if(pop.demographic(key.demographic).region!=plant.region)continue;
            labor=phaseb::add_checked(labor,job.count);
            if(pop.education(pop.economic(key.economic).education).occupational_skill>=unit.skill)
                qualified=phaseb::add_checked(qualified,job.count);
        }
        const auto slots=daily_budget::increment(plant.capacity-plant.damaged,day,days);
        return std::max<Quantity>(0,std::min({slots,(labor-committed)/unit.crew,
                                               qualified-committed}));
    }
    [[nodiscard]] bool operable(const phasec::IntegratedWorld& c,
            const IndustryRecipe& r,const std::string& owner,const std::string& region)const {
        if(r.needs_retrofit||!permits(c,r,region)||!service_connected(c,r,owner,region))
            return false;
        if(r.tech_id.empty())return true;
        const auto active=active_site_tech.find(r.site);
        return active!=active_site_tech.end()&&active->second==r.tech_id&&
               level(owner,r.tech_id)==KnowledgeLevel::usable&&licensed(owner,r.tech_id,c.month());
    }
    // Shared labor cannot be offered again to a second line.
    [[nodiscard]] static People qualified_crews(const phasec::IntegratedWorld& c,
            const IndustryRecipe& r,const std::string& owner,People committed=0) {
        const auto* m=production_method(r);
        if(!m||!m->skill)return std::numeric_limits<People>::max();
        People qualified=0;
        const auto& pop=c.people();
        for(const auto& [id,job]:pop.jobs()) {
            if(job.employer!=owner||job.count<=0||
               pop.demographic(pop.slice(id).key.demographic).region!=c.facility(r.site).region)continue;
            const auto& eco=pop.economic(pop.slice(id).key.economic);
            if(pop.education(eco.education).occupational_skill>=m->skill)
                qualified=phaseb::add_checked(qualified,job.count);
        }
        return std::max<People>(0,qualified-committed);
    }
    [[nodiscard]] static bool crew_available(const phasec::IntegratedWorld& c,
            const IndustryRecipe& r,const std::string& owner,const std::string& region) {
        const auto* m=production_method(r);
        if(!m||!m->skill)return true;
        if(c.facilities().contains(r.site)&&qualified_crews(c,r,owner)>0)return true;
        const auto& pop=c.people();
        phaseb::JobRequirements requirements;
        requirements.minimum_skill=static_cast<std::uint8_t>(m->skill);
        People employed=0;
        bool qualified=false;
        for(const auto& [id,row]:pop.slices()) {
            if(pop.demographic(row.key.demographic).region!=region)continue;
            const auto* job=pop.job(id);
            if(job&&job->employer==owner)employed=phaseb::add_checked(employed,job->count);
            if(job||!pop.unemployed_in_slice(id)||!pop.eligible_for(id,requirements))continue;
            const auto& eco=pop.economic(row.key.economic);
            if((eco.profession=="worker"||eco.profession=="unskilled_worker")&&
               c.has_actor("HH:"+std::to_string(row.key.household)))qualified=true;
        }
        return employed<r.workers_per_batch&&qualified;
    }
    [[nodiscard]] Quantity resource_flow_limit(const phasec::IntegratedWorld& c,
            const ResourceSite& src,bool historical_ceiling=false)const {
        const auto binding=site_archetypes.find(src.site);
        if(binding==site_archetypes.end())return src.monthly_capacity;
        const auto* type=building::find(binding->second);
        if(!type)return src.monthly_capacity;
        const auto group=type->throughput_modifier;
        const bool farms=group=="building_group_bg_agriculture_throughput_add"||
                         group=="building_group_bg_plantations_throughput_add";
        if(!farms&&group!="building_group_bg_mining_throughput_add")return src.monthly_capacity;
        // A mid-month repeal cannot invalidate earlier lawful deliveries.
        const auto law=historical_ceiling?std::optional<std::string>{"extraction_economy"}:
            c.p2_selected_law(c.sovereignty(src.region),"economic_system");
        if(law!="extraction_economy"&&!(farms&&law=="industry_banned"))return src.monthly_capacity;
        return phaseb::add_checked(src.monthly_capacity,src.monthly_capacity/10);
    }
    void append(std::int64_t month,const char* kind,const std::string& entity) {
        journal.push_back("D:"+std::to_string(month)+":"+
                          std::to_string(++event_sequence)+":"+kind+":"+entity);
    }
    // Private ownership, a research proposal or a reviewed result awaiting
    // the calendar boundary gives no government an administrative capability.
    void project_administration(phasec::IntegratedWorld& c)const {
        c.project_public_research([&](const std::string& country,const std::string& tech) {
            return technologies.contains(tech)&&level(country,tech)==KnowledgeLevel::usable;
        });
    }
    [[nodiscard]] bool prerequisites_met(const ResearchProject& p)const {
        if(!technologies.contains(p.tech_id))return true;
        for(const auto& tech:technologies.at(p.tech_id).prerequisites)
            if(level(p.holder,tech)<KnowledgeLevel::understood)return false;
        return true;
    }
    void begin_month(phasec::IntegratedWorld& c) {
        opening_month=c.month();
        c.phase_d_enable_shared_resources();
        for(auto& [id,source]:resource_sites) {
            if(!source.renewable && source.produced_this_month>0 &&
               source.decline_ppm_active_month>0) {
                // Throughput decline does not refer to a hidden finite reserve.
                constexpr Quantity scale=1'000'000;
                const auto whole=phaseb::mul_checked(source.monthly_capacity/scale,
                         static_cast<Quantity>(source.decline_ppm_active_month));
                const auto partial=phaseb::add_checked(
                     phaseb::mul_checked(source.monthly_capacity%scale,
                         static_cast<Quantity>(source.decline_ppm_active_month)),
                     source.decline_remainder);
                const auto decrease=phaseb::add_checked(whole,partial/scale);
                require(decrease<=source.monthly_capacity,"invalid resource flow decline");
                source.monthly_capacity-=decrease;
                source.decline_remainder=partial%scale;
                if(decrease>0)append(opening_month,"resource-flow-declined",id);
            }
            source.produced_this_month=0;
        }
        for(auto& [id,p]:constructions){(void)id;p.planned_work=0;}
        for(auto& [id,p]:work_packages){(void)id;p.planned_work=0;}
        for(auto& [id,p]:researches){(void)id;p.planned_work=0;}
        for(auto& [id,p]:contacts){(void)id;p.planned_instruction=0;}
        if(auto it=promotions.find(c.month());it!=promotions.end()) {
            for(const auto& u:it->second) {
                require(!u.holder.empty()&&!u.tech.empty(),"bad knowledge promotion");
                auto& prior=knowledge[{u.holder,u.tech}];
                if(static_cast<int>(u.next)>static_cast<int>(prior))prior=u.next;
                append(c.month(),"knowledge-effective",u.tech);
            }
            promotions.erase(it);
        }
        // Stage0 commissioning follows actual stage11 ready, and uses Phase C's
        // financial WIP and physical/Ownership facility authority.
        for(auto& [id,p]:constructions) {
            if(!p.ready||p.commissioned||p.ready_month>=c.month())continue;
            const Money actual_wip=c.phase_d_wip(p.client);
            require(actual_wip>=p.capitalized_value && p.capitalized_value>0,
                    "commission without financial WIP");
            c.phase_d_commission_facility(p.target_site,p.client,p.region,
                                         p.target_capacity,p.capitalized_value);
            p.commissioned=true;p.ready=false;
            append(c.month(),"facility-commissioned",id);
        }
        if(auto it=pending_adoptions.find(c.month());it!=pending_adoptions.end()) {
            for(const auto& a:it->second) {
                const auto& facility=c.facility(a.site);
                require(facility.owner==a.owner&&facility.capacity>facility.damaged &&
                        level(a.owner,a.tech)==KnowledgeLevel::usable &&
                        licensed(a.owner,a.tech,c.month()),
                        "tech adoption missing knowledge, license or usable asset");
                const bool legal=std::any_of(recipes.begin(),recipes.end(),[&](const auto& pair) {
                    const auto& r=pair.second;
                    return r.site==a.site&&r.tech_id==a.tech&&permits(c,r,facility.region);
                });
                if(!legal) {
                    append(c.month(),"technique-blocked-by-law",a.site);
                    continue;
                }
                active_site_tech[a.site]=a.tech;
                append(c.month(),"technique-effective",a.site);
            }
            pending_adoptions.erase(it);
        }
    }
    // Historical standalone monthly fixtures keep their existing one-month
    // renewable allowance; the actual game never calls this legacy path.
    void regenerate_for_legacy_month() {
        for(auto& [id,source]:resource_sites) {
            if(!source.renewable)continue;
            require(source.carrying_capacity>=source.standing_biomass &&
                    source.renewal_per_month>=0,"invalid renewable pool");
            const auto grown=std::min(
                source.renewal_per_month,
                source.carrying_capacity-source.standing_biomass);
            if(grown<=0)continue;
            source.standing_biomass=phaseb::add_checked(
                source.standing_biomass,grown);
            append(opening_month,"natural-resource-regeneration",id);
        }
    }
    static Quantity renewable_growth_due(
            const ResourceSite& source,int day,int days_in_month) {
        if(!source.renewable||source.renewal_per_month<=0||
           source.standing_biomass>=source.carrying_capacity)return 0;
        return std::min(
            daily_budget::increment(source.renewal_per_month,day,days_in_month),
            source.carrying_capacity-source.standing_biomass);
    }
    [[nodiscard]] bool has_due_renewable_growth(int day,int days_in_month) const {
        return std::any_of(resource_sites.begin(),resource_sites.end(),
            [&](const auto& entry) {
                return renewable_growth_due(entry.second,day,days_in_month)>0;
            });
    }
    // Real renewable inflow becomes available incrementally each day, never
    // as a free whole-month grant at month open. Nonrenewable throughput
    // deterioration remains based on the preceding closed month's activity.
    void regenerate_for_day(int day,int days_in_month) {
        for(auto& [id,source]:resource_sites) {
            if(!source.renewable)continue;
            require(source.carrying_capacity>=source.standing_biomass &&
                    source.renewal_per_month>=0,"invalid renewable pool");
            const auto grown=renewable_growth_due(source,day,days_in_month);
            if(grown<=0)continue;
            source.standing_biomass=phaseb::add_checked(source.standing_biomass,grown);
            append(opening_month,"daily-resource-regeneration",id);
        }
    }
    void check_grid(const phasec::IntegratedWorld& c,const std::string& region,
                    const LocalGrid& grid)const {
        const auto& unit=generator(grid.technique);
        require(site_archetypes.contains(grid.site)&&
                site_archetypes.at(grid.site)=="vic3_115.development.power_plants"&&
                c.facilities().contains(grid.site)&&c.facility(grid.site).region==region&&
                grid.loss_per_run>=0&&grid.loss_per_run<unit.gross&&
                grid.transfer_limit>0&&grid.rate>0&&
                (unit.technology.empty()||technologies.contains(unit.technology)),
                "invalid local power contract");
    }
    void check_deliveries(const phasec::IntegratedWorld& c)const {
        if(grids.empty()&&deliveries.empty()&&
           std::none_of(recipes.begin(),recipes.end(),[](const auto& entry){
               return entry.second.requires_same_stage_nonstorable_energy;
           }))return;
        for(const auto& [region,grid]:grids) {
            check_grid(c,region,grid);
            require(!c.has_market(region,"electricity"),"grid power cannot be warehoused");
        }
        if(!grids.empty())
            for(const auto& [k,q]:c.physical_inventory())
                require(k.good_id!="electricity"||!grids.contains(k.region_id)||q==0,
                        "stored electricity on local grid");
        using Period=std::pair<std::int64_t,std::string>;
        std::map<Period,Quantity> metered,produced;
        std::map<std::string,std::int64_t> last;
        for(const auto& bill:deliveries) {
            const auto& grid=grids.at(bill.region);
            require(!bill.draws.empty()&&bill.month>=0&&bill.month<=c.month()&&bill.day>=0&&
                    (!last.contains(bill.region)||last.at(bill.region)<bill.day),
                    "duplicate or invalid dispatch date");
            last[bill.region]=bill.day;
            Quantity requested=0,delivered=0;
            std::string previous;
            for(const auto& draw:bill.draws) {
                const auto& r=recipes.at(draw.recipe);
                const auto units=power_units(r);
                require(units>0&&previous<draw.recipe&&draw.requested>0&&draw.batches>=0&&
                        draw.batches<=draw.requested&&c.facility(r.site).region==bill.region,
                        "invalid metered order");
                previous=draw.recipe;
                requested=phaseb::add_checked(requested,product(units,draw.requested));
                delivered=phaseb::add_checked(delivered,product(units,draw.batches));
                if(draw.batches) {
                    auto& count=metered[{bill.month,draw.recipe}];
                    count=phaseb::add_checked(count,draw.batches);
                }
            }
            require(requested==bill.requested&&delivered==bill.delivered&&
                    delivered<=grid.transfer_limit&&bill.runs==grid.runs_for(delivered)&&
                    bill.generated==product(bill.runs,generator(grid.technique).gross)&&
                    bill.loss==product(bill.runs,grid.loss_per_run)&&
                    bill.curtailed==bill.generated-bill.loss-delivered&&
                    bill.paid==product(delivered,grid.rate),"unbalanced power service");
        }
        for(const auto& run:actual_production_runs) {
            if(!recipes.at(run.recipe).requires_same_stage_nonstorable_energy)continue;
            auto& count=produced[{run.month,run.recipe}];
            count=phaseb::add_checked(count,run.batches);
        }
        require(metered==produced,"unmetered electric production");
    }
    void finalize(const phasec::IntegratedWorld& c) {
        check_deliveries(c);
        for(auto& [id,p]:constructions) {
            require(p.work_required>0 && p.accepted_work>=0 &&
                    p.accepted_work<=p.work_required && p.paid_work<=p.capitalized_work &&
                    p.capitalized_work<=p.accepted_work,
                    "construction work/finance over-allocation");
            if(!p.allow_accrued_invoice_commission)
                require(p.paid_work==p.capitalized_work,
                        "unpaid construction requires an explicit title/credit policy");
            Quantity package_work=0, package_required=0;
            for(const auto& [package_id,wp]:work_packages) {
                (void)package_id;
                if(wp.project!=id)continue;
                require(wp.required_work>0&&wp.material_per_work>0&&wp.workers_per_work>0&&
                        wp.accepted_work>=0&&wp.accepted_work<=wp.required_work &&
                        wp.rejected_work>=0,
                        "invalid work-package quantities");
                for(const auto& prerequisite:wp.predecessors)
                    require(work_packages.contains(prerequisite) &&
                            work_packages.at(prerequisite).project==id,
                            "missing or cross-project predecessor");
                package_work=phaseb::add_checked(package_work,wp.accepted_work);
                package_required=phaseb::add_checked(package_required,wp.required_work);
            }
            if(package_required)
                require(package_required==p.work_required &&
                        package_work==p.accepted_work,
                        "work-package sum disagrees with project");
            require(p.capitalized_value==product(p.capitalized_work,p.cash_price_per_work),
                    "WIP record does not match certified work");
            if(!p.commissioned && !p.ready && p.accepted_work==p.work_required &&
               p.capitalized_work==p.accepted_work &&
               (!p.permit_required||p.permit_valid) &&
               (!p.inspection_required||p.inspected)) {
                p.ready=true;
                p.ready_month=opening_month;
                append(opening_month,"construction-ready",id);
            }
            if(p.commissioned) {
                const auto& facility=c.facility(p.target_site);
                require(facility.owner==p.client && facility.region==p.region &&
                        facility.capacity==p.target_capacity,
                        "commissioned facility and project differ");
            }
        }
        std::map<std::string,Money> outstanding;
        for(const auto& [id,p]:constructions){
            (void)id;
            if(!p.commissioned)
                outstanding[p.client]=phaseb::add_checked(outstanding[p.client],
                                                           p.capitalized_value);
        }
        for(const auto& [owner,amount]:outstanding)
            require(c.phase_d_wip(owner)>=amount,"unbacked project WIP");
        for(const auto& [id,source]:resource_sites) {
            for(const auto& input:source.operational_inputs_per_unit)
                require(!input.good.empty() && input.per_unit>0,
                        "invalid extraction operating material requirement");
            require(id==source.id && source.monthly_capacity>=0 &&
                    source.produced_this_month>=0 &&
                    source.produced_this_month<=resource_flow_limit(c,source,true) &&
                    source.cumulative_output>=source.produced_this_month &&
                    source.workers_per_unit>0 && source.site_service_per_unit>0 &&
                    source.decline_ppm_active_month<=1'000'000 &&
                    source.decline_remainder>=0 && source.decline_remainder<1'000'000 &&
                    (source.renewable ?
                       (source.carrying_capacity>0 && source.standing_biomass>=0 &&
                        source.carrying_capacity>=source.standing_biomass &&
                        source.renewal_per_month>=0 &&
                        source.decline_ppm_active_month==0 && source.decline_remainder==0)
                       : (source.standing_biomass==0 && source.renewal_per_month==0 &&
                          source.carrying_capacity==0)),
                    "invalid resource site flow/renewable conservation");
        }
        for(const auto& [id,cl]:industry_classes) {
            require(id==cl.id && (cl.parent.empty()||
                    industry_classes.contains(cl.parent)),
                    "unknown industrial taxonomy ancestry");
        }
        for(const auto& [site,id]:site_archetypes) {
            const auto* archetype=building::find(id);
            require(archetype && archetype->site_eligible() &&
                    building::industry_exists(archetype->industry),
                    "invalid Phase D building archetype binding");
            bool known_site=c.facilities().contains(site);
            for(const auto& [project_id,project]:constructions) {
                (void)project_id;
                if(project.target_site==site)known_site=true;
            }
            require(known_site,"building archetype has no real or planned site");
        }
        for(const auto& [id,r]:recipes) {
            (void)id;
            const auto binding=site_archetypes.find(r.site);
            if(binding==site_archetypes.end()) {
                require(!r.id.starts_with("method/"),"unbound industry method");
                continue;
            }
            require(method_matches(binding->second,r),"invalid method in saved production plan");
            const auto* spec=building::profile(binding->second);
            require(spec && spec->operation==building::Operation::recipe &&
                    building::find(binding->second)->industry==r.industry_class,
                    "bound building recipe has wrong industry or activity");
            bool output_valid=false;
            for(const auto& output:r.outputs)
                output_valid|=spec->output_allowed(output.good);
            require(output_valid,"bound recipe produces incorrect goods");
            require(building_recipe_materials_match(*spec,r),
                    "bound recipe has incompatible materials or coproducts");
        }
        for(const auto& [id,resource]:resource_sites) {
            (void)id;
            const auto binding=site_archetypes.find(resource.site);
            if(binding==site_archetypes.end())continue;
            const auto* spec=building::profile(binding->second);
            const bool mineral=spec &&
                (spec->siting==building::Siting::mineral ||
                 spec->siting==building::Siting::oil_site);
            require(spec && spec->operation==building::Operation::resource &&
                    spec->output_allowed(resource.good) &&
                    resource.renewable!=mineral,
                    "bound resource source disagrees with building or land flow");
        }
        for(const auto& [id,v]:cumulative_nonmarket_waste){
            (void)id;require(v>=0,"negative accumulated nonmarket waste");
        }
        for(const auto& [id,tech]:technologies) {
            require(tech.id==id,"technical knowledge identity mismatch");
            for(const auto& prior:tech.prerequisites)
                require(technologies.contains(prior)&&prior!=id,
                        "unknown technology prerequisite");
        }
        for(const auto& [id,license]:licenses) {
            require(license.id==id&&!license.tech.empty() &&
                    license.actual_fee>=0&&
                    (license.valid_until<0||license.valid_until>=license.valid_from),
                    "invalid technology license/term");
        }
        for(const auto& [id,contact]:contacts) {
            require(id==contact.id && contact.required_instruction>0 &&
                    contact.verified_instruction>=0 &&
                    contact.paid_instruction<=contact.verified_instruction,
                    "invalid contact training evidence");
        }
        for(const auto& [id,p]:researches) {
            require(p.verified_work>=0&&p.paid_work<=p.verified_work,
                    "unpaid or negative research evidence");
            Quantity sum=0;
            for(const auto& event:research_evidence)
                if(event.project==id)sum=phaseb::add_checked(sum,event.units);
            require(sum==p.verified_work,"orphaned research progress");
        }
    }
};

// Research-rate law effects reduce the *required funded evidence*; they do
// not mint fictitious scientists, goods, cash or completed research work.
// Speed is evaluated at review time, so repealing a reform also matters.
// A throughput law changes the yields from *verified paid-material and labor
// batches*, not the plant capacity, not the market quote, and not a phantom
// free source. Cumulative rounding makes ten one-unit batches with a +10% law
// yield exactly eleven units, even across separate daily production orders.
inline Quantity law_verified_yield(Quantity before,Quantity produced,
                                  double throughput) {
    require(before>=0&&produced>=0,"negative industry yield units");
    const auto cumulative=phaseb::add_checked(before,produced);
    const long double multiplier=std::clamp(
        1.0L+static_cast<long double>(throughput),0.05L,4.0L);
    const auto adjusted=[&](Quantity n)->Quantity {
        const long double total=std::floor(static_cast<long double>(n)*
                                            multiplier);
        require(total>=0&&total<=static_cast<long double>(
                   std::numeric_limits<Quantity>::max()/4),
                "law throughput overflows physical goods");
        return static_cast<Quantity>(total);
    };
    return adjusted(cumulative)-adjusted(before);
}
// Only an explicit territorial status and a typed recipe may activate
// colonial manufacturing modifiers. Raw ResourceSite extraction is separate.
inline std::int64_t law_unincorporated_recipe_throughput_ppm(
        const DomainState& state,const phasec::IntegratedWorld& c,
        const IndustryRecipe& recipe,const std::string& region) {
    if(c.p1_region_incorporated(region).value_or(true))return 0;
    const auto& country=c.sovereignty(region);
    if(!c.has_government(country)||
       c.p2_selected_law(country,"colonization")!="colonial_exploitation")
        return 0;
    // Only the sovereign's selected colonization law can supply these
    // five sector rates. Same-name custom or local rules are not that law.
    const auto lookup=[](std::string_view sector) {
        return static_cast<std::int64_t>(std::llround(
            phasec::p2_catalog_raw_modifier("law_colonial_exploitation",
                "building_group_bg_"+std::string(sector)+
                "_unincorporated_throughput_add")*1'000'000.0));
    };
    std::string current=recipe.industry_class;
    for(int depth=0;depth<12&&!current.empty();++depth) {
        const auto declared=state.industry_classes.find(current);
        if(declared==state.industry_classes.end())break;
        auto sector=std::string_view(current);
        if(sector.starts_with("bg_"))sector.remove_prefix(3);
        if(sector=="MANU"||sector=="manufacture")sector="manufacturing";
        if(sector=="manufacturing"||sector=="plantations"||sector=="rubber"||
           sector=="logging"||sector=="mining")return lookup(sector);
        current=declared->second.parent;
    }
    return 0;
}
inline std::int64_t law_unincorporated_recipe_throughput_ppm(
        const DomainState& state,const phasec::IntegratedWorld& c,
        const IndustryRecipe& recipe) {
    return law_unincorporated_recipe_throughput_ppm(state,c,recipe,
        c.facility(recipe.site).region);
}
// Single enacted-law projection shared by physical production and investment
// forecasts. The forecast is read-only, including for a not-yet-built site.
struct RecipeYieldRule {
    std::int64_t multiplier{1'000'000};
    bool preserve_positive_unit{};
    [[nodiscard]] Quantity adjusted(Quantity normal) const {
        require(normal>=0,"negative recipe output");
        const auto rounded=phaseb::add_checked(
            phaseb::mul_checked(normal/1'000'000,multiplier),
            phaseb::mul_checked(normal%1'000'000,multiplier)/1'000'000);
        return preserve_positive_unit&&multiplier>0&&normal>0?
            std::max<Quantity>(1,rounded):rounded;
    }
};
inline RecipeYieldRule recipe_yield_rule(const DomainState& state,
        const phasec::IntegratedWorld& c,const IndustryRecipe& r,
        const std::string& region) {
    const auto binding=state.site_archetypes.find(r.site);
    const auto production_group=[&]() -> std::string {
        if(binding!=state.site_archetypes.end()) {
            const auto* archetype=building::find(binding->second);
            if(archetype && archetype->industry==r.industry_class &&
               !archetype->throughput_modifier.empty())
                return std::string(archetype->throughput_modifier);
        }
        const auto& type=r.industry_class;
        if(type=="bg_manufacturing"||type=="manufacturing")
            return "building_group_bg_manufacturing_throughput_add";
        if(type=="bg_agriculture"||type=="agriculture")
            return "building_group_bg_agriculture_throughput_add";
        if(type=="bg_plantations"||type=="plantations")
            return "building_group_bg_plantations_throughput_add";
        if(type=="bg_ranching"||type=="ranching")
            return "building_group_bg_ranching_throughput_add";
        if(type=="bg_mining"||type=="mining")
            return "building_group_bg_mining_throughput_add";
        return "";
    }();
    const auto colonial=law_unincorporated_recipe_throughput_ppm(state,c,r,region);
    const auto arts=binding!=state.site_archetypes.end()&&
        binding->second=="vic3_115.urban.arts_academy"?
        c.p2_art_academy_throughput_ppm(c.sovereignty(region)):0;
    auto bonus=phaseb::add_checked(colonial,arts);
    if(!production_group.empty()) {
        const auto country=c.sovereignty(region);
        if(c.has_government(country)) {
            const bool sourced_agriculture=
                production_group=="building_group_bg_agriculture_throughput_add"||
                production_group=="building_group_bg_plantations_throughput_add"||
                production_group=="building_group_bg_ranching_throughput_add";
            const auto legal=sourced_agriculture?
                c.p2_agricultural_throughput_ppm(country,production_group):
                c.p2_modifier_ppm(country,production_group);
            bonus=phaseb::add_checked(bonus,phaseb::add_checked(
                legal,c.p3_trait_modifier_ppm(country,production_group)));
        }
    }
    const auto multiplier=std::clamp<std::int64_t>(
        phaseb::add_checked(1'000'000,bonus),0,2'000'000);
    return {multiplier,colonial<0||arts<0};
}
// Industry-class parents are explicit Phase D taxonomy: do not assign a
// plantation/farm law to an unknown mine from the name of its output good.
inline double law_industry_throughput(const DomainState& state,
        const phasec::IntegratedWorld& c,const IndustryRecipe& recipe) {
    const auto& facility=c.facility(recipe.site);
    const auto& country=c.sovereignty(facility.region);
    std::string current=recipe.industry_class;
    std::set<std::string> visited;
    double bonus=static_cast<double>(
        law_unincorporated_recipe_throughput_ppm(state,c,recipe))/1'000'000.0;
    for(int depth=0;depth<12&&!current.empty()&&
            visited.insert(current).second;++depth) {
        const auto alias=current=="manufacture"?"manufacturing":
                         current=="mining"?"extraction":
                         current=="art_academy"?"arts":current;
        if(alias=="manufacturing"||alias=="agriculture"||
           alias=="plantations"||alias=="extraction"||
           alias=="ranching"||alias=="logging")
            bonus+=c.p2_region_modifier_value(facility.region,
                "building_group_bg_"+alias+"_throughput_add");
        if(alias=="arts")
            bonus+=c.p2_region_modifier_value(facility.region,
                "building_art_academy_throughput_add");
        const auto parent=state.industry_classes.find(current);
        if(parent==state.industry_classes.end())break;
        current=parent->second.parent;
    }
    return std::clamp(bonus,-0.95,3.0);
}
inline Quantity effective_research_evidence(
        const ResearchProject& p,const DomainState& d,
        const phasec::IntegratedWorld& c) {
    if(p.required_evidence<=0)return p.required_evidence;
    const auto& country=c.sovereignty(p.region);
    if(!c.has_government(country))return p.required_evidence;
    double speed=c.p2_catalog_modifier_value(
        country,"country_tech_research_speed_mult");
    const bool production=std::any_of(d.recipes.begin(),d.recipes.end(),
        [&](const auto& entry){return entry.second.tech_id==p.tech_id;});
    if(production)
        speed+=c.p2_catalog_modifier_value(
            country,"country_production_tech_research_speed_mult");
    const double multiplier=std::clamp(1.0+speed,0.25,4.0);
    return static_cast<Quantity>(std::clamp(
        std::ceil(static_cast<double>(p.required_evidence)/multiplier),
        1.0,static_cast<double>(
            std::numeric_limits<Quantity>::max()/4)));
}

inline Quantity effective_contact_instruction(
        const KnowledgeContact& contact,const DomainState& d,
        const phasec::IntegratedWorld& c) {
    std::string country;
    if(c.has_government(contact.target))country=contact.target;
    else {
        for(const auto& [id,site]:c.facilities()) {
            (void)id;
            if(site.owner!=contact.target)continue;
            std::string sovereign;
            try { sovereign=c.sovereignty(site.region); }
            catch(const std::out_of_range&) { return contact.required_instruction; }
            if(country.empty())country=sovereign;
            else if(country!=sovereign)return contact.required_instruction;
        }
    }
    if(country.empty()||!c.has_government(country))
        return contact.required_instruction;
    // Only enacted national trade/free-speech choices can adjust this
    // recipient's actual instruction, not tariffs or original research.
    constexpr auto spread_key="country_tech_spread_mult";
    const auto source_ppm=[](const std::string& law,std::string_view key) {
        return static_cast<std::int64_t>(std::llround(
            phasec::p2_catalog_raw_modifier(
                phasec::p2_catalog_canonical_choice(law),key)*1'000'000.0));
    };
    std::int64_t speed=0;
    if(const auto trade=c.p2_selected_law(country,"trade_policy");
       trade&&(*trade=="isolationism"||*trade=="canton_system"||*trade=="sakoku"))
        speed=source_ppm(*trade,spread_key);
    if(const auto speech=c.p2_selected_law(country,"free_speech");
       speech&&(*speech=="outlawed_dissent"||*speech=="censorship"||
                 *speech=="protected_speech"))
        speed=phaseb::add_checked(speed,source_ppm(*speech,spread_key));
    if(c.p2_selected_law(country,"economic_system")=="industry_banned"&&
       std::any_of(d.recipes.begin(),d.recipes.end(),[&](const auto& entry){
           const auto& recipe=entry.second;
           return recipe.tech_id==contact.tech&&c.facilities().contains(recipe.site);
       }))
        speed=phaseb::add_checked(speed,source_ppm(
            "industry_banned","country_production_tech_spread_mult"));
    // Active recipient IG attitudes affect knowledge spread just as the
    // separate P0 research-work budget does. Apply once to this real contact.
    speed=phaseb::add_checked(speed,c.p3_trait_modifier_ppm(country,spread_key));
    if(speed==0)return contact.required_instruction;
    constexpr Quantity ppm=1'000'000;
    constexpr auto limit=std::numeric_limits<Quantity>::max()/4;
    const auto multiplier=std::clamp<std::int64_t>(ppm+speed,ppm/4,ppm*4);
    const auto whole=contact.required_instruction/multiplier;
    if(whole>limit/ppm)return limit;
    const auto tail=(contact.required_instruction%multiplier*ppm+multiplier-1)/multiplier;
    return std::clamp(whole*ppm+tail,Quantity{1},limit);
}

class Stage {
    phasec::IntegratedWorld& c_;
    DomainState& d_;
    int phase_;
    void must(int n) const {require(phase_==n,"phase D event in wrong stage");}
    [[nodiscard]] bool industry_financier_allowed(const ConstructionProject& project) const {
        const std::string* sovereign;
        try { sovereign=&c_.sovereignty(project.region); }
        catch(const std::out_of_range&) { return false; }
        // Both industry proposal routes use the host country's enacted law.
        // Command economy funding must come from its registered treasury.
        return c_.p2_selected_law(*sovereign,"economic_system")!="command_economy" ||
            (c_.has_country_treasury(*sovereign) &&
             project.client==c_.country_treasury(*sovereign));
    }
    // The transient order book is owned by DailyGame's atomic day plan.
    const IndustryRecipe* powered_order_{};
    using PowerBook=std::map<std::string,PowerDelivery>;
    using CrewUse=std::map<std::string,People>;
    void reserve_power(PowerBook&,CrewUse&,const std::string&,Quantity,Money,
                       int,int,std::int64_t,const std::set<std::string>&,bool);
    void dispatch_power(const PowerBook&,int,int);
    void settle_power(const PowerBook&);
    // Only the campaign offer dispatcher may enroll this public project.
    friend class vic25::p0::DailyGame;
    const char* public_construction_rejection(const std::string& country,
            const std::string& proposer,const ConstructionProject& project,
            const IndustryRecipe* recipe,Money cash_reserve,bool elected) const {
        must(9);
        if(!c_.has_country_treasury(country)||
           c_.country_treasury(country)!=project.client||
           c_.government(country).prime_minister!=proposer||
           !c_.is_sovereign_region(project.region,country))
            return "unauthorized public construction offer";
        const auto legislature=c_.p1_constitution(country).legislature;
        if(elected ? (c_.country_tax_uses_direct_executive(country)||
                      legislature!=phasec::P1LegislatureKind::unicameral)
                   : (!c_.country_tax_uses_direct_executive(country)||
                      legislature!=phasec::P1LegislatureKind::none))
            return "unauthorized public construction offer";
        if(d_.constructions.contains(project.id)||(recipe&&d_.recipes.contains(recipe->id))||
           c_.facilities().contains(project.target_site)||
           std::any_of(d_.constructions.begin(),d_.constructions.end(),
               [&](const auto& entry){return entry.second.target_site==project.target_site;}))
            return "public construction offer already queued";
        if(!recipe&&std::any_of(d_.recipes.begin(),d_.recipes.end(),
               [&](const auto& entry){return entry.second.site==project.target_site;}))
            return "public freight capacity site already has an operating recipe";
        if(!c_.has_actor(project.contractor)||c_.firm_bankrupt(project.contractor)||
           c_.phase_d_workforce(project.contractor)<project.workers_per_work||
           c_.outstanding_worker_wages(project.contractor)!=0||
           c_.outstanding_worker_wages(project.client)!=0||c_.firm_bankrupt(project.client)||
           (recipe&&!recipe->industry_class.empty()&&!d_.industry_classes.contains(recipe->industry_class)))
            return "public construction lacks a qualified operating contractor";
        const Money cost=product(project.work_required,project.cash_price_per_work);
        const Money free=c_.phase_d_cash_available(project.client);
        if(!construction_funding_covers(free,cash_reserve,cost))
            return "public construction invoice and reserve are unfunded";
        if(recipe) {
            if(!c_.has_market(project.region,recipe->outputs.front().good))
                return "public construction lacks a local output market";
            for(const auto& input:recipe->inputs)
                if(!c_.has_market(project.region,input.good))
                    return "public construction lacks a local recipe input market";
        } else if(!c_.has_market(project.region,project.material_good)) {
            return "public freight construction lacks a local material market";
        }
        auto shortage=std::max<Quantity>(0,project.material_per_work-
            c_.phase_d_material_available(project.contractor,project.region,project.material_good));
        if(shortage>0) {
            if(!c_.has_market(project.region,project.material_good))
                return "public construction material lacks a local quote";
            const auto price=c_.market(project.region,project.material_good).price;
            if(price<=0||shortage>c_.phase_d_cash_available(project.contractor)/price)
                return "public contractor cannot fund its first material purchase";
            const auto sellers=c_.market_seller_index();
            const auto local=sellers.find({project.region,project.material_good});
            if(local!=sellers.end())
                for(const auto& seller:local->second)
                    if(seller!=project.contractor)
                        shortage-=std::min(shortage,c_.phase_d_material_available(
                            seller,project.region,project.material_good));
            if(shortage!=0)return "public construction lacks local saleable material";
        }
        return nullptr;
    }
    void order_public_construction(const std::string& country,
            const std::string& proposer,ConstructionProject project,
            const IndustryRecipe* recipe,Money cash_reserve,bool elected) {
        if(const auto* reason=public_construction_rejection(
                country,proposer,project,recipe,cash_reserve,elected))
            throw std::invalid_argument(reason);
        const auto id=project.id;
        d_.constructions.emplace(id,std::move(project));
        if(recipe)d_.recipes.emplace(recipe->id,*recipe);
        d_.append(c_.month(),"funded-public-construction-order",id);
    }
    void occupy_labor(const std::string& owner,People people) {
        c_.phase_d_use_labor(owner,people);
    }
    void occupy_site(const std::string& site,Quantity units) {
        c_.phase_d_use_facility(site,units);
    }
public:
    Stage(phasec::IntegratedWorld& c,DomainState& d,int stage)
        :c_(c),d_(d),phase_(stage){}
    [[nodiscard]] int phase() const {return phase_;}
    [[nodiscard]] std::int64_t month() const {return d_.opening_month;}
    [[nodiscard]] phasec::IntegratedWorld& phase_c() {return c_;}
    [[nodiscard]] const DomainState& state() const {return d_;}
    void review_public_study() {
        must(9);
        require(c_.aggregate_.has_value(),"no funded aggregate study");
        auto& n=*c_.aggregate_;
        constexpr std::array topics{"education_administration","social_insurance","public_health",
            "mechanization","surveying","modern_policing","colonial_administration"};
        if(n.study<0||n.study>=static_cast<std::int64_t>(topics.size()))return;
        const std::string topic=topics[static_cast<std::size_t>(n.study)];
        Quantity required=1400;
        constexpr std::int64_t scale=1'000'000;
        std::int64_t speed=0;
        // Flat national research speed applies to each aggregate study;
        // mechanization additionally has the existing production-class scope.
        // As in detailed research, spend inverse-scaled evidence once.
        // Do not also scale actual innovation from funded public services.
        if(c_.p2_selected_law("A","education_system")=="terakoya"){
            speed+=static_cast<std::int64_t>(std::llround(
                phasec::p2_catalog_raw_modifier("law_terakoya",
                    "country_tech_research_speed_mult")*scale));
        }
        if(topic=="mechanization"){
            if(c_.p2_selected_law("A","economic_system")=="industry_banned"){
                speed+=static_cast<std::int64_t>(std::llround(
                    phasec::p2_catalog_raw_modifier("law_industry_banned",
                        "country_production_tech_research_speed_mult")*scale));
            }
            // P0 funded lab work already honors this active IG trait. The
            // aggregate study consumes evidence directly, so apply it once.
            speed=phaseb::add_checked(speed,c_.p3_trait_modifier_ppm(
                "A","country_production_tech_research_speed_mult"));
        }
        const auto multiplier=std::clamp<std::int64_t>(scale+speed,scale/4,scale*4);
        required=(required*scale+multiplier-1)/multiplier;
        if(n.innovation<required)return;
        const auto& tech=d_.technologies.at(topic);
        for(const auto& prior:tech.prerequisites)
            if(d_.level("A",prior)!=KnowledgeLevel::usable)return;
        n.innovation-=required;++n.study;
        d_.promotions[d_.opening_month+1].push_back({"A",topic,KnowledgeLevel::usable});
        d_.append(c_.month(),"public-study-next-month",topic);
    }
    void command_once(const std::string& external_id,
                      const std::function<void(Stage&)>& operation) {
        require(!external_id.empty() && static_cast<bool>(operation),
                "invalid Phase D external command");
        c_.command_once("PHASE_D:"+external_id,
            [&](phasec::IntegratedWorld&){operation(*this);});
    }

    // Endogenous enterprise investment reuses an existing fully paid and
    // commissioned construction design. The new project is merely a plan:
    // no factory, labor, money or inventory appears until real work is paid.
    // Permit-sensitive or unsupported high-tech replicas cannot silently
    // acquire regulatory permissions or technology.
    bool propose_firm_expansion(const std::string& template_project,
                                const std::string& template_recipe,
                                const std::string& new_id,
                                Quantity minimum_untapped_cash,
                                Money documented_undrawn_credit=0) {
        must(9);
        require(minimum_untapped_cash>=0 && documented_undrawn_credit>=0,
                "negative project reserve or unapproved credit allowance");
        auto old=d_.constructions.find(template_project);
        auto ri=d_.recipes.find(template_recipe);
        if(old==d_.constructions.end()||ri==d_.recipes.end()||
           !old->second.commissioned||old->second.permit_required||
           old->second.inspection_required||old->second.allow_accrued_invoice_commission||
           (!ri->second.tech_id.empty()&&!production_method(ri->second))||ri->second.needs_retrofit||
           ri->second.site!=old->second.target_site||
           c_.firm_bankrupt(old->second.client)||
           c_.firm_bankrupt(old->second.contractor))return false;
        const auto& model=old->second;
        if(!industry_financier_allowed(model)||
           !d_.operable(c_,ri->second,model.client,model.region)||
           !d_.crew_available(c_,ri->second,model.client,model.region))return false;
        const auto& recipe=ri->second;
        if(model.work_required<=0||model.cash_price_per_work<=0||
           recipe.outputs.empty()||model.material_per_work<=0||
           model.workers_per_work<=0)return false;
        const auto good=recipe.outputs.front().good;
        if(!c_.has_market(model.region,good))return false;
        const auto& quote=c_.market(model.region,good);
        // Demand alone is not enough: the observed sales value of a real
        // production recipe must exceed the quoted actual input costs.
        if(quote.unmet<=0)return false;
        const auto& output=recipe.outputs.front();
        const auto units=recipe_yield_rule(d_,c_,recipe,model.region).adjusted(output.per_unit);
        const Money revenue=product(units,quote.price);
        Money inputs=d_.power_cost(recipe,model.region);
        for(const auto& item:recipe_input_totals(recipe)) {
            if(!c_.has_market(model.region,item.good))return false;
            inputs=phaseb::add_checked(inputs,
                product(item.per_unit,
                        c_.market(model.region,item.good).price));
        }
        if(revenue<=inputs ||
           c_.phase_d_workforce(model.contractor)<model.workers_per_work)
            return false;
        const Money cost=product(model.work_required,model.cash_price_per_work);
        // Stage9 creates only an unfunded construction proposal. A
        // *previously issued* secured credit line may be counted in the
        // opportunity assessment, but the next Stage1 must actually draw it
        // in C/G before any paid construction takes place.
        if(phaseb::add_checked(c_.phase_d_cash_available(model.client),
                               documented_undrawn_credit)<
           phaseb::add_checked(cost,minimum_untapped_cash))
            return false;
        const Quantity stock=c_.phase_d_material_available(
            model.contractor,model.region,model.material_good);
        if(stock<model.material_per_work)return false;
        // The work model is copied, but no old payment, ownership, permit or
        // financed progress is inherited.
        const auto id="AUTO:PROJECT:"+new_id;
        const auto site="AUTO:SITE:"+new_id;
        const auto* selected=production_method(recipe);
        const auto recipe_id=selected?selected->recipe(site).id:"AUTO:RECIPE:"+new_id;
        if(d_.constructions.contains(id)||d_.recipes.contains(recipe_id))
            return false;
        for(const auto& [project_id,p]:d_.constructions) {
            (void)project_id;
            if(!p.commissioned&&p.client==model.client&&
               p.region==model.region&&p.target_site!=model.target_site)
                return false; // one outstanding expansion per region/owner
        }
        auto project=model;
        project.id=id;project.target_site=site;
        project.accepted_work=0;project.paid_work=0;
        project.capitalized_work=0;project.planned_work=0;
        project.capitalized_value=0;project.ready=false;
        project.commissioned=false;project.ready_month=-1;
        project.permit_valid=true;project.inspected=true;
        auto production=recipe;
        production.id=recipe_id;production.site=site;
        d_.constructions.emplace(id,std::move(project));
        d_.recipes.emplace(recipe_id,std::move(production));
        // Replicate compatible plans, never the active technique. A new line
        // must commission and then adopt based on its own price observations.
        if(selected) {
            std::vector<IndustryRecipe> alternatives;
            for(const auto& [key,other]:d_.recipes) {
                (void)key;
                if(other.site!=model.target_site)continue;
                if(const auto* m=production_method(other);m&&m!=selected)
                    alternatives.push_back(m->recipe(site));
            }
            for(auto& alternative:alternatives)d_.recipes.emplace(alternative.id,std::move(alternative));
        }
        if(const auto bound=d_.site_archetypes.find(model.target_site);
           bound!=d_.site_archetypes.end())
            d_.site_archetypes.emplace(site,bound->second);
        d_.append(c_.month(),"endogenous-funded-factory-project",id);
        return true;
    }

    // A campaign industry blueprint may enter a region without a previously
    // commissioned factory of this type. The blueprint is a recipe/contract,
    // never free production capacity. The firm, if new, is capitalized from
    // its real founder only after all nonmutating feasibility checks pass.
    bool propose_industry_entry(ConstructionProject project,
                                IndustryRecipe recipe,
                                const std::string& founder,
                                Money new_firm_equity,
                                Money investor_reserve=0) {
        must(9);
        if(project.id.empty()||project.client.empty()||
           project.contractor.empty()||project.region.empty()||
           project.material_good.empty()||project.target_site.empty()||
           recipe.id.empty()||recipe.site!=project.target_site||
           recipe.outputs.empty()||recipe.inputs.empty()||
           recipe.workers_per_batch<=0||recipe.capacity_per_batch<=0||
           recipe.needs_retrofit||
           recipe.requires_same_stage_nonstorable_energy||
           (!recipe.industry_class.empty()&&
              !d_.industry_classes.contains(recipe.industry_class))||
           !recipe.tech_id.empty()||project.permit_required||
           project.inspection_required||project.allow_accrued_invoice_commission||
           project.work_required<=0||project.material_per_work<=0||
           project.workers_per_work<=0||project.cash_price_per_work<=0||
           project.target_capacity<=0||investor_reserve<0||
           project.ready||project.commissioned||
           project.accepted_work!=0||project.paid_work!=0||
           project.capitalized_work!=0||project.capitalized_value!=0||
           d_.constructions.contains(project.id)||
           d_.recipes.contains(recipe.id)||c_.facilities().contains(project.target_site)||
           !c_.has_actor(project.contractor)||
           c_.firm_bankrupt(project.contractor)||
           !c_.has_market(project.region,recipe.outputs.front().good)||
           c_.phase_d_workforce(project.contractor)<project.workers_per_work||
           c_.phase_d_material_available(project.contractor,project.region,
                  project.material_good)<project.material_per_work)
            return false;
        if(!industry_financier_allowed(project)||!d_.permits(c_,recipe,project.region))return false;
        // No template bypass: every ingredient must be quoted and every
        // recipe must have nonnegative physical material inputs.
        Money inputs=0;
        for(const auto& item:recipe.inputs) {
            if(item.good.empty()||item.per_unit<=0||
               !c_.has_market(project.region,item.good))return false;
            inputs=phaseb::add_checked(inputs,
                product(item.per_unit,c_.market(project.region,item.good).price));
        }
        const auto& output=recipe.outputs.front();
        if(output.good.empty()||output.per_unit<=0)return false;
        const auto quote=c_.market(project.region,output.good);
        if(quote.unmet<=0||
           product(output.per_unit,quote.price)<=inputs)return false;
        for(const auto& item:recipe.outputs)
            if(item.good.empty()||item.per_unit<=0)return false;
        for(const auto& item:recipe.byproducts)
            if(item.good.empty()||item.per_unit<=0)return false;
        for(const auto& [id,existing]:d_.constructions) {
            (void)id;
            if(existing.commissioned||existing.region!=project.region)continue;
            for(const auto& [rid,other_recipe]:d_.recipes) {
                (void)rid;
                if(other_recipe.site==existing.target_site&&
                   !other_recipe.outputs.empty()&&
                   other_recipe.outputs.front().good==output.good)
                    return false; // one unresolved supply investment per market
            }
        }
        const Money project_cost=product(project.work_required,
                                         project.cash_price_per_work);
        const bool new_firm=!c_.has_actor(project.client);
        if(new_firm) {
            if(founder.empty()||!c_.has_actor(founder)||
               c_.firm_bankrupt(founder)||founder==project.client||
               new_firm_equity<project_cost||
               c_.phase_d_cash_available(founder)<
                   phaseb::add_checked(new_firm_equity,investor_reserve))
                return false;
        } else {
            if(new_firm_equity!=0||c_.firm_bankrupt(project.client)||
               c_.phase_d_cash_available(project.client)<
                   phaseb::add_checked(project_cost,investor_reserve))
                return false;
        }
        // A successful entry moves existing deposits; there is no instant
        // building or phantom share wealth. Stage0 commissioning still
        // requires actual certified, paid construction and financial WIP.
        if(new_firm)c_.phase_time_found_firm(
            project.client,founder,new_firm_equity);
        project.planned_work=0;
        project.ready_month=-1;
        const auto project_id=project.id;
        const auto recipe_id=recipe.id;
        d_.constructions.emplace(project_id,std::move(project));
        d_.recipes.emplace(recipe_id,std::move(recipe));
        d_.append(c_.month(),"economy-funded-new-industry-project",project_id);
        return true;
    }

    // Only a commissioned industry site without a separate extraction
    // concession, active laboratory contract or unfinished development may
    // change hands through a simple cash sale. All others require their
    // dedicated legal transfer process, not silent ownership substitution.
    bool liquidate_commissioned_factory(const std::string& site,
                                       const std::string& buyer,Money price) {
        must(7);
        if(price<=0||!c_.has_actor(buyer)||!d_.constructions.size())return false;
        const auto& facility=c_.facility(site);
        if(!c_.firm_bankrupt(facility.owner)||
           buyer==facility.owner||c_.firm_bankrupt(buyer))return false;
        std::string project_id;
        for(const auto& [id,project]:d_.constructions) {
            if(project.target_site!=site)continue;
            if(!project.commissioned||!project_id.empty())
                return false;
            project_id=id;
        }
        if(project_id.empty())return false;
        for(const auto& [id,source]:d_.resource_sites) {
            (void)id;
            if(source.site==site)return false;
        }
        for(const auto& [id,research]:d_.researches) {
            (void)id;
            if(research.lab_site==site&&!research.reviewed)return false;
        }
        if(c_.phase_d_cash_available(buyer)<price)return false;
        c_.sell_bankrupt_facility(site,buyer,price);
        d_.constructions.at(project_id).client=buyer;
        d_.append(c_.month(),"cash-real-factory-liquidation",site);
        return true;
    }

    // Cash reservation is now owned by the SAME Phase C authority used by
    // legacy payments, wages, transactions and Phase D activity planning.
    // Payments must actually settle before capitalisation or validation.
    void plan_work(const std::string& project,Quantity units,bool hold_material=false) {
        must(1);
        auto& p=d_.constructions.at(project);
        require(units>0 && p.accepted_work+units<=p.work_required &&
                !p.ready&&!p.commissioned &&
                (!p.permit_required||p.permit_valid),
                "invalid construction plan, permit or physical scope");
        if(!p.allow_accrued_invoice_commission)
            c_.phase_d_reserve_cash(p.client,"construction:"+project,
                                     product(units,p.cash_price_per_work));
        if(hold_material)
            c_.phase_d_reserve_material(p.contractor,p.region,p.material_good,
                         "construction:"+project,product(units,p.material_per_work));
        p.planned_work=phaseb::add_checked(p.planned_work,units);
    }
    void plan_package(const std::string& id,Quantity attempt_units) {
        must(1);
        auto& wp=d_.work_packages.at(id);
        auto& p=d_.constructions.at(wp.project);
        require(attempt_units>0 &&
                wp.accepted_work+wp.planned_work+attempt_units<=wp.required_work &&
                d_.opening_month>=wp.earliest_month &&
                (!p.permit_required||p.permit_valid),
                "cannot schedule unauthorized or overfilled work package");
        for(const auto& pred:wp.predecessors){
            const auto& other=d_.work_packages.at(pred);
            require(other.accepted_work==other.required_work &&
                    other.finished_month>=0 &&
                    other.finished_month+other.curing_months<=d_.opening_month,
                    "work-package predecessor not complete or cured");
        }
        plan_work(wp.project,attempt_units);
        wp.planned_work=phaseb::add_checked(wp.planned_work,attempt_units);
    }
    void perform_package(const std::string& id,Quantity attempted,Quantity rejected=0) {
        must(4);
        auto& wp=d_.work_packages.at(id);
        auto& p=d_.constructions.at(wp.project);
        require(attempted>0 && rejected>=0 && rejected<=attempted &&
                attempted<=wp.planned_work && attempted<=p.planned_work &&
                wp.accepted_work+attempted-rejected<=wp.required_work,
                "invalid construction work-package attempt");
        for(const auto& pred:wp.predecessors){
            const auto& other=d_.work_packages.at(pred);
            require(other.accepted_work==other.required_work &&
                    other.finished_month+other.curing_months<=d_.opening_month,
                    "physical predecessor/cure not complete");
        }
        const auto required_material=product(attempted,wp.material_per_work);
        require(c_.phase_d_material_available(p.contractor,p.region,wp.material_good)>=required_material,
                "undelivered work-package material");
        occupy_labor(p.contractor,product(attempted,wp.workers_per_work));
        c_.phase_d_use_material(p.contractor,p.region,wp.material_good,required_material);
        wp.planned_work-=attempted; p.planned_work-=attempted;
        wp.rejected_work=phaseb::add_checked(wp.rejected_work,rejected);
        const auto accepted=attempted-rejected;
        wp.accepted_work=phaseb::add_checked(wp.accepted_work,accepted);
        p.accepted_work=phaseb::add_checked(p.accepted_work,accepted);
        if(wp.accepted_work==wp.required_work)wp.finished_month=d_.opening_month;
        d_.append(d_.opening_month,rejected?"construction-quality-rework":"construction-package-accepted",id);
    }
    void approve_inspection(const std::string& project){
        must(7);
        auto& p=d_.constructions.at(project);
        require(p.accepted_work==p.work_required &&
                (!p.permit_required||p.permit_valid) &&
                !p.commissioned,"cannot inspect unfinished or unauthorized project");
        p.inspected=true;
        d_.append(d_.opening_month,"construction-inspection",project);
    }
    void perform_work(const std::string& project,Quantity units,bool held_material=false) {
        must(4);
        auto& p=d_.constructions.at(project);
        for(const auto& [id,wp]:d_.work_packages) {
            (void)id;
            require(wp.project!=project,"packaged projects must use actual WorkPackage work");
        }
        require(units>0 && p.planned_work>=units &&
                p.accepted_work+units<=p.work_required,"construction plan exhausted");
        const auto real_stock=product(units,p.material_per_work);
        const auto staff=product(units,p.workers_per_work);
        require(c_.stock(p.contractor,p.region,p.material_good)>=real_stock,
                "construction requires delivered material");
        occupy_labor(p.contractor,staff);
        if(held_material)
            c_.phase_d_use_reserved_material(p.contractor,p.region,p.material_good,
                                            "construction:"+project,real_stock);
        else c_.phase_d_use_material(p.contractor,p.region,p.material_good,real_stock);
        p.accepted_work=phaseb::add_checked(p.accepted_work,units);
        p.planned_work-=units;
        d_.append(c_.month(),"actual-construction-work",project);
    }
    void pay_work(const std::string& project,Quantity units) {
        must(5);
        auto& p=d_.constructions.at(project);
        require(units>0&&p.paid_work+units<=p.accepted_work,
                "cannot pay uncertified construction units");
        const auto amount=product(units,p.cash_price_per_work);
        c_.phase_d_release_cash(p.client,"construction:"+project,amount);
        c_.pay(p.client,p.contractor,amount);
        p.paid_work=phaseb::add_checked(p.paid_work,units);
        // Construction GDP is recorded exactly when the original
        // contractor's actual money receipt has settled. A work invoice
        // settled later is not GDP again.
        c_.phase_d_record_paid_construction_value(
            project,p.region,p.material_good,
            product(units,p.material_per_work),amount);
        d_.append(c_.month(),"work-paid",project);
    }
    void accrue_work_invoice(const std::string& project,Quantity units) {
        must(8);
        auto& p=d_.constructions.at(project);
        require(p.allow_accrued_invoice_commission && units>0 &&
                p.capitalized_work+units<=p.accepted_work,
                "unpaid invoicing requires explicit credit and certified work");
        const auto amount=product(units,p.cash_price_per_work);
        c_.phase_d_accrue_certified_work(p.client,p.contractor,amount);
        p.capitalized_work=phaseb::add_checked(p.capitalized_work,units);
        p.capitalized_value=phaseb::add_checked(p.capitalized_value,amount);
        d_.append(d_.opening_month,"contractor-claim-accrued",project);
    }
    void settle_work_invoice(const std::string& project,Quantity units) {
        must(8);
        auto& p=d_.constructions.at(project);
        require(units>0 && p.paid_work+units<=p.capitalized_work,
                "unbacked contractor invoice settlement");
        const auto amount=product(units,p.cash_price_per_work);
        c_.phase_d_settle_certified_work(p.client,p.contractor,amount);
        p.paid_work=phaseb::add_checked(p.paid_work,units);
        d_.append(d_.opening_month,"contractor-claim-settled",project);
    }
    void capitalize_work(const std::string& project,Quantity units) {
        must(8);
        auto& p=d_.constructions.at(project);
        require(units>0&&p.capitalized_work+units<=p.paid_work,
                "construction capitalized without paid verified work");
        const auto amount=product(units,p.cash_price_per_work);
        c_.phase_d_capitalize_paid_cost(p.client,amount);
        p.capitalized_work=phaseb::add_checked(p.capitalized_work,units);
        p.capitalized_value=phaseb::add_checked(p.capitalized_value,amount);
        d_.append(c_.month(),"capitalized-wip",project);
    }
    void extract_resource(const std::string& id,Quantity units){
        must(4);
        auto& source=d_.resource_sites.at(id);
        const auto flow=d_.resource_flow_limit(c_,source);
        require(units>0 && source.produced_this_month<=flow &&
                units<=flow-source.produced_this_month,
                "extraction exceeds current monthly operational flow");
        require(!source.renewable || units<=source.standing_biomass,
                "harvest exceeds current renewable biomass");
        const auto& site=c_.facility(source.site);
        require(site.owner==source.owner&&site.region==source.region,
                "extraction has no effective owned extraction site");
        const auto inputs=input_totals(source.operational_inputs_per_unit);
        for(const auto& input:inputs)
            require(c_.stock(source.owner,source.region,input.good)>=
                    product(units,input.per_unit),
                    "extraction missing real operating goods");
        occupy_labor(source.owner,product(units,source.workers_per_unit));
        occupy_site(source.site,product(units,source.site_service_per_unit));
        std::vector<std::pair<std::string,Quantity>> consumed;
        for(const auto& input:inputs) {
            consumed.emplace_back(input.good,product(units,input.per_unit));
            c_.phase_d_use_material(source.owner,source.region,input.good,consumed.back().second);
        }
        c_.phase_d_emit_extraction(source.owner,source.region,source.good,units,id,consumed);
        source.produced_this_month=phaseb::add_checked(source.produced_this_month,units);
        source.cumulative_output=phaseb::add_checked(source.cumulative_output,units);
        if(source.renewable)source.standing_biomass-=units;
        d_.append(d_.opening_month,"resource-extracted",id);
    }
    // Native resource extraction is bounded by both the source's observed
    // monthly flow and the shared physical facility's prorated capacity.
    // Neither is an underground total reserve or a hidden depletion stock.
    void extract_resource_daily(const std::string& id,Quantity units,
                                std::int32_t day,std::int32_t days_in_month){
        must(4);
        require(day>0&&days_in_month>=28&&days_in_month<=31&&
                day<=days_in_month&&units>0,"D_DAILY_INVALID_EXTRACTION_DATE");
        const auto& source=d_.resource_sites.at(id);
        const auto& site=c_.facility(source.site);
        require(site.capacity>=site.damaged,"D_DAILY_DAMAGED_EXTRACTION_SITE");
        const auto prorate=[&](Quantity cap){
            return phaseb::add_checked(
                phaseb::mul_checked(cap/days_in_month,day),
                phaseb::mul_checked(cap%days_in_month,day)/days_in_month);
        };
        const Quantity source_limit=prorate(d_.resource_flow_limit(c_,source));
        require(source.produced_this_month<=source_limit&&
                units<=source_limit-source.produced_this_month,
                "D_DAILY_RESOURCE_FLOW_BUDGET_EXCEEDED");
        Quantity used_site=0;
        for(const auto& run:d_.actual_production_runs) {
            if(run.month!=d_.opening_month)continue;
            const auto& recipe=d_.recipes.at(run.recipe);
            if(recipe.site==source.site)
                used_site=phaseb::add_checked(used_site,
                    phaseb::mul_checked(run.batches,recipe.capacity_per_batch));
        }
        for(const auto& [site_id,other]:d_.resource_sites) {
            (void)site_id;
            if(other.site==source.site)
                used_site=phaseb::add_checked(used_site,
                    phaseb::mul_checked(other.produced_this_month,
                                        other.site_service_per_unit));
        }
        for(const auto& evidence:d_.research_evidence) {
            if(evidence.month!=d_.opening_month)continue;
            if(d_.researches.at(evidence.project).lab_site==source.site)
                used_site=phaseb::add_checked(used_site,evidence.units);
        }
        const Quantity cap=prorate(site.capacity-site.damaged);
        const Quantity needed=phaseb::mul_checked(units,source.site_service_per_unit);
        require(used_site<=cap&&needed<=cap-used_site,
                "D_DAILY_SHARED_SITE_FLOW_EXCEEDED");
        extract_resource(id,units);
    }
    void manufacture(const std::string& recipe,Quantity batches) {
        must(4);
        const auto& r=d_.recipes.at(recipe);
        const auto& f=c_.facility(r.site);
        require(!r.requires_same_stage_nonstorable_energy||powered_order_==&r,
                "electric lot requires simultaneous dispatch");
        require(batches>0 && !f.owner.empty() && d_.operable(c_,r,f.owner,f.region),
                "manufacture requires a lawful, installed and serviceable technique");
        require(batches<=d_.qualified_crews(c_,r,f.owner,c_.phase_d_shared_labor_used(f.owner)),
                "insufficient qualified crew");
        const auto capacity=product(batches,r.capacity_per_batch);
        const auto workers=product(batches,r.workers_per_batch);
        const auto materials=recipe_input_totals(r);
        for(const auto& x:materials)
            require(c_.stock(f.owner,f.region,x.good)>=product(batches,x.per_unit),
                    "production ingredient not delivered");
        occupy_labor(f.owner,workers);
        occupy_site(r.site,capacity);
        std::vector<std::pair<std::string,Quantity>> inputs,outputs;
        for(const auto& x:materials)inputs.emplace_back(x.good,product(batches,x.per_unit));
        const auto yield_rule=recipe_yield_rule(d_,c_,r,f.region);
        const auto adjusted=[&](Quantity per_unit)->Quantity {
            return yield_rule.adjusted(product(batches,per_unit));
        };
        for(const auto& x:r.outputs)outputs.emplace_back(x.good,adjusted(x.per_unit));
        for(const auto& x:r.byproducts)
            outputs.emplace_back(x.good,adjusted(x.per_unit));
        c_.phase_d_transform(f.owner,f.region,inputs,outputs,workers);
        if(r.requires_same_stage_nonstorable_energy) {
            auto& cost=c_.p1_value_added_.back().intermediate_input;
            cost=phaseb::add_checked(cost,product(batches,d_.power_cost(r,f.region)));
        }
        d_.cumulative_nonmarket_waste[recipe]=phaseb::add_checked(
            d_.cumulative_nonmarket_waste[recipe],
            product(batches,r.nonmarket_waste_per_batch));
        d_.actual_production_runs.push_back({recipe,d_.opening_month,batches});
        d_.append(d_.opening_month,"industry-production",recipe);
    }
    // A legacy ProductionFacility.capacity is month-scoped. Native daily
    // manufacturing must not silently grant that capacity every single day.
    // Unused quota is carried inside the same month by comparing cumulative
    // real completed batches against the proportional day-of-month budget.
    void manufacture_daily(const std::string& recipe,Quantity batches,
                           std::int32_t day,std::int32_t days_in_month) {
        must(4);
        require(day>0&&days_in_month>=28&&days_in_month<=31 &&
                day<=days_in_month&&batches>0,
                "D_DAILY_INVALID_PRODUCTION_DATE");
        const auto& spec=d_.recipes.at(recipe);
        const auto& asset=c_.facility(spec.site);
        require(asset.capacity>=asset.damaged,"D_DAILY_DAMAGED_CAPACITY");
        const Quantity monthly=asset.capacity-asset.damaged;
        const Quantity allowed=phaseb::add_checked(
            phaseb::mul_checked(monthly/days_in_month,static_cast<Quantity>(day)),
            phaseb::mul_checked(monthly%days_in_month,
                                static_cast<Quantity>(day))/days_in_month);
        Quantity used=0;
        for(const auto& run:d_.actual_production_runs) {
            if(run.month!=d_.opening_month)continue;
            const auto& previous=d_.recipes.at(run.recipe);
            if(previous.site==spec.site)
                used=phaseb::add_checked(used,
                    phaseb::mul_checked(run.batches,previous.capacity_per_batch));
        }
        for(const auto& [resource_id,source]:d_.resource_sites) {
            (void)resource_id;
            if(source.site==spec.site)
                used=phaseb::add_checked(used,
                     phaseb::mul_checked(source.produced_this_month,
                                         source.site_service_per_unit));
        }
        for(const auto& evidence:d_.research_evidence) {
            if(evidence.month!=d_.opening_month)continue;
            if(d_.researches.at(evidence.project).lab_site==spec.site)
                used=phaseb::add_checked(used,evidence.units);
        }
        const Quantity required=phaseb::mul_checked(batches,spec.capacity_per_batch);
        require(used<=allowed&&required<=allowed-used,
                "D_DAILY_MONTHLY_FACILITY_BUDGET_EXCEEDED");
        manufacture(recipe,batches);
    }

    // One actual market-priced asset purchase by the national treasury.
    // The physical facility, commissioned construction title and C security
    // ownership move together; stock, workers and money remain in C.
    bool nationalize_commissioned_factory(const std::string& site) {
        must(7);
        const auto& asset=c_.facility(site);
        const auto& country=c_.sovereignty(asset.region);
        if(!c_.has_country_treasury(country)||
           c_.p2_factory_nationalization_ppm(
               country,"country_disable_nationalization_bool")>0)return false;
        const auto& treasury=c_.country_treasury(country);
        if(asset.owner==treasury||c_.firm_bankrupt(asset.owner))return false;
        std::string project_id;
        for(const auto& [id,p]:d_.constructions)
            if(p.target_site==site) {
                if(!p.commissioned||!project_id.empty())return false;
                project_id=id;
            }
        if(project_id.empty())return false;
        for(const auto& [id,resource]:d_.resource_sites) {
            (void)id;
            if(resource.site==site)return false;
        }
        for(const auto& [id,research]:d_.researches) {
            (void)id;
            if(research.lab_site==site&&!research.reviewed)return false;
        }
        const auto& p=d_.constructions.at(project_id);
        if(p.capitalized_value<=0)return false;
        // Keep the documented VIC2.5 product (including the modeled
        // investment-return price factor), rounding only once at the end.
        // This does not implement the original investment-pool destination.
        constexpr Money ppm=1'000'000;
        constexpr Money square=ppm*ppm;
        constexpr Money limit=std::numeric_limits<Money>::max()/4;
        const auto factor=[&](std::string_view key) {
            return std::clamp<Money>(ppm+c_.p2_factory_nationalization_ppm(
                country,key),100'000,4*ppm);
        };
        const Money product_ppm=phaseb::mul_checked(
            factor("building_nationalization_cost_mult"),
            factor("building_nationalization_investment_return_add"));
        // For book=q*ppm+r and factor product=u*ppm+v, the exact
        // quotient is q*u + (q*v+r*u)/ppm + r*v/ppm^2. Split each
        // cross term before summing; no wide/platform-dependent type.
        const Money q=p.capitalized_value/ppm,r=p.capitalized_value%ppm;
        const Money u=product_ppm/ppm,v=product_ppm%ppm;
        if(u&&q>limit/u)return false;
        Money price=phaseb::mul_checked(q,u);
        const Money cross1=phaseb::mul_checked(q,v);
        const Money cross2=phaseb::mul_checked(r,u);
        const Money residual=(cross1%ppm+cross2%ppm)*ppm+r*v;
        const Money tail=cross1/ppm+cross2/ppm+
                         residual/square+(residual%square!=0);
        if(tail>limit-price)return false;
        price+=tail;
        if(price<=0)return false;
        const bool can_pay=c_.phase_d_cash_available(treasury)>=price;
        const bool compensation_required=c_.p2_factory_nationalization_ppm(
            country,"country_disable_nationalization_without_compensation_bool")>0;
        if(!can_pay&&compensation_required)return false;
        if(can_pay)
            c_.phase_d_transfer_factory_paid(
                site,treasury,price,p.capitalized_value);
        else
            c_.phase_d_transfer_factory_uncompensated(
                site,treasury,p.capitalized_value);
        d_.constructions.at(project_id).client=treasury;
        d_.append(c_.month(),can_pay?
            "lawfully-compensated-factory-nationalization":
            "uncompensated-nationalization-subject-to-current-law",site);
        return true;
    }
    void plan_research(const std::string& project,Quantity units) {
        must(1);
        auto& p=d_.researches.at(project);
        require(units>0 && !p.reviewed,"invalid research plan");
        c_.phase_d_reserve_cash(p.sponsor,"research:"+project,
                                 product(units,p.cash_cost_per_work));
        p.planned_work=phaseb::add_checked(p.planned_work,units);
    }
    void perform_research(const std::string& project,Quantity units) {
        must(4);
        auto& p=d_.researches.at(project);
        require(units>0 && p.planned_work>=units && !p.reviewed,
                "research lacks accepted plan");
        const auto& lab=c_.facility(p.lab_site);
        require(lab.owner==p.holder && lab.region==p.region,
                "research lab not owned by actual performer");
        const auto material=product(units,p.material_per_work);
        require(c_.stock(p.holder,p.region,p.material_good)>=material,
                "research inputs not actually delivered");
        occupy_labor(p.holder,product(units,p.workers_per_work));
        occupy_site(p.lab_site,units);
        c_.phase_d_use_material(p.holder,p.region,p.material_good,material);
        p.verified_work=phaseb::add_checked(p.verified_work,units);
        p.planned_work-=units;
        d_.research_evidence.push_back({project,c_.month(),units});
        d_.append(c_.month(),"verified-research-work",project);
    }
    void perform_research_daily(const std::string& project,Quantity units,
                                std::int32_t day,std::int32_t days_in_month) {
        must(4);
        require(day>0&&days_in_month>=28&&days_in_month<=31&&
                day<=days_in_month&&units>0,"D_DAILY_INVALID_RESEARCH_DATE");
        const auto& p=d_.researches.at(project);
        const auto& site=c_.facility(p.lab_site);
        require(site.capacity>=site.damaged,"D_DAILY_DAMAGED_RESEARCH_LAB");
        const Quantity monthly=site.capacity-site.damaged;
        const Quantity cap=phaseb::add_checked(
               phaseb::mul_checked(monthly/days_in_month,day),
               phaseb::mul_checked(monthly%days_in_month,day)/days_in_month);
        Quantity used=0;
        for(const auto& run:d_.actual_production_runs) {
            if(run.month!=d_.opening_month)continue;
            const auto& recipe=d_.recipes.at(run.recipe);
            if(recipe.site==p.lab_site)
                used=phaseb::add_checked(used,
                     phaseb::mul_checked(run.batches,recipe.capacity_per_batch));
        }
        for(const auto& [source_id,source]:d_.resource_sites) {
            (void)source_id;
            if(source.site==p.lab_site)
                used=phaseb::add_checked(used,
                     phaseb::mul_checked(source.produced_this_month,
                                         source.site_service_per_unit));
        }
        for(const auto& evidence:d_.research_evidence) {
            if(evidence.month!=d_.opening_month)continue;
            if(d_.researches.at(evidence.project).lab_site==p.lab_site)
                used=phaseb::add_checked(used,evidence.units);
        }
        require(used<=cap&&units<=cap-used,
                "D_DAILY_RESEARCH_MONTHLY_LAB_BUDGET");
        perform_research(project,units);
    }
    void cancel_unperformed_daily_research(const std::string& project,
                                           Quantity units) {
        must(5);
        auto& p=d_.researches.at(project);
        require(units>0&&p.planned_work>=units&&!p.reviewed,
                "daily research cancellation must match unperformed work");
        c_.phase_d_release_cash(p.sponsor,"research:"+project,
                                product(units,p.cash_cost_per_work));
        p.planned_work-=units;
    }
    void pay_research(const std::string& project,Quantity units) {
        must(5);
        auto& p=d_.researches.at(project);
        require(units>0 && p.paid_work+units<=p.verified_work,
                "cannot finance nonexistent research");
        const auto amount=product(units,p.cash_cost_per_work);
        c_.phase_d_release_cash(p.sponsor,"research:"+project,amount);
        c_.pay(p.sponsor,p.holder,amount);
        p.paid_work=phaseb::add_checked(p.paid_work,units);
        d_.append(c_.month(),"paid-research",project);
    }
    void review_research(const std::string& project) {
        must(9);
        auto& p=d_.researches.at(project);
        require(!p.reviewed && p.required_evidence>0 &&
                p.verified_work>=p.required_evidence &&
                p.paid_work>=p.required_evidence,
                "research lacks paid validated evidence");
        if(d_.technologies.contains(p.tech_id)){
            for(const auto& prereq:d_.technologies.at(p.tech_id).prerequisites)
                require(static_cast<int>(d_.level(p.holder,prereq))>=
                        static_cast<int>(KnowledgeLevel::understood),
                        "research lacks technical prerequisites");
        }
        p.reviewed=true;
        d_.promotions[d_.opening_month+1].push_back({p.holder,p.tech_id,KnowledgeLevel::usable});
        // A commissioned administrative result also belongs to the funding
        // sovereign, effective on exactly the same boundary as the lab.
        if(std::any_of(phasec::departments.begin(),phasec::departments.end(),
            [&](const auto& rule){return rule.technology==p.tech_id;})) {
            for(const auto& [country,government]:c_.governments()) {
                (void)government;
                if(c_.has_cabinet(country)&&country!=p.holder&&c_.has_country_treasury(country)&&
                   c_.country_treasury(country)==p.sponsor)
                    d_.promotions[d_.opening_month+1].push_back({country,p.tech_id,KnowledgeLevel::usable});
            }
        }
        d_.append(c_.month(),"knowledge-review-next-month",project);
    }
    void purchase_license(const std::string& id) {
        must(7);
        auto& license=d_.licenses.at(id);
        require(!license.paid && license.valid_from<=d_.opening_month+1 &&
                (license.valid_until<0||license.valid_until>=d_.opening_month+1),
                "invalid license availability or repeated payment");
        require(c_.shares("PATENT:"+license.tech,license.grantor)>0,
                "technology licensor has no documented patent right");
        if(license.actual_fee)
            c_.pay(license.grantee,license.grantor,license.actual_fee);
        license.paid=true;
        d_.append(d_.opening_month,"lawful-tech-license-purchased",id);
    }
    void plan_contact(const std::string& id,Quantity units){
        must(1);
        auto& contact=d_.contacts.at(id);
        const auto required=effective_contact_instruction(contact,d_,c_);
        require(!contact.reviewed&&units>0&&contact.verified_instruction<=required&&
                contact.planned_instruction<=required-contact.verified_instruction&&
                units<=required-contact.verified_instruction-contact.planned_instruction,
                "invalid knowledge transfer plan");
        if(contact.tuition_per_work)
            c_.phase_d_reserve_cash(contact.target,"contact:"+id,
                                    product(units,contact.tuition_per_work));
        contact.planned_instruction=phaseb::add_checked(contact.planned_instruction,units);
    }
    void instruct_contact(const std::string& id,Quantity units){
        must(4);
        auto& contact=d_.contacts.at(id);
        require(units>0&&units<=contact.planned_instruction &&
                d_.level(contact.source,contact.tech)==KnowledgeLevel::usable,
                "knowledge transfer requires actual knowledgeable teacher/contact");
        occupy_labor(contact.source,product(units,contact.teachers_per_work));
        contact.verified_instruction=phaseb::add_checked(contact.verified_instruction,units);
        contact.planned_instruction-=units;
        d_.append(d_.opening_month,"actual-knowledge-instruction",id);
    }
    void pay_contact(const std::string& id,Quantity units){
        must(5);
        auto& contact=d_.contacts.at(id);
        require(units>0&&contact.paid_instruction+units<=contact.verified_instruction,
                "unverified knowledge instruction cannot be paid");
        const Money fee=product(units,contact.tuition_per_work);
        if(fee){
            c_.phase_d_release_cash(contact.target,"contact:"+id,fee);
            c_.pay(contact.target,contact.source,fee);
        }
        contact.paid_instruction=phaseb::add_checked(contact.paid_instruction,units);
        d_.append(d_.opening_month,"actual-knowledge-instruction-paid",id);
    }
    void review_contact(const std::string& id){
        must(9);
        auto& contact=d_.contacts.at(id);
        const auto required=effective_contact_instruction(contact,d_,c_);
        require(!contact.reviewed&&contact.verified_instruction>=required&&
                contact.paid_instruction>=required,
                "knowledge transfer lacks real instruction or legitimate payment");
        contact.reviewed=true;
        d_.promotions[d_.opening_month+1].push_back({
            contact.target,contact.tech,KnowledgeLevel::understood});
        d_.append(d_.opening_month,"verified-knowledge-transfer-next-month",id);
    }
    void propose_adoption(const std::string& site,const std::string& tech) {
        must(9);
        const auto& f=c_.facility(site);
        require(d_.level(f.owner,tech)==KnowledgeLevel::usable &&
                d_.licensed(f.owner,tech,d_.opening_month+1) &&
                f.capacity>f.damaged,
                "facility lacks usable knowledge, lawful license or assets");
        bool compatible=false;
        for(const auto& [id,r]:d_.recipes) {
            (void)id;
            if(r.site==site && r.tech_id==tech && !r.needs_retrofit &&
               d_.service_connected(c_,r,f.owner,f.region) && d_.permits(c_,r,f.region))compatible=true;
        }
        require(compatible,"no compatible commissioned recipe for adoption");
        for(const auto& [month,targets]:d_.pending_adoptions)
            for(const auto& p:targets)
                require(p.site!=site,"duplicate pending adoption");
        d_.pending_adoptions[c_.month()+1].push_back({site,f.owner,tech});
        d_.append(c_.month(),"tech-adoption-next-month",site);
    }
};

class World {
    friend struct SnapshotCodec;
public:
    using Task=std::function<void(Stage&)>;
    using Plan=std::array<std::vector<Task>,12>;
private:
    phasec::IntegratedWorld core_;
    DomainState domain_;
public:
    explicit World(std::int64_t starting_month=24000):core_(starting_month){}
    static World from_legacy_phase_c(phasec::IntegratedWorld legacy) {
        World result(legacy.month());
        result.core_=std::move(legacy);
        result.validate();
        return result;
    }
    phasec::AdvanceReport advance_daily(const phasec::IntegratedWorld::Plan& commands) {
        World staged=*this;
        const auto report=staged.core_.advance_daily(commands);
        staged.validate();
        *this=std::move(staged);
        return report;
    }
    // Run Phase D real construction and manufacturing tasks against the
    // same stage-valid Phase C financial/inventory/POP world each day.
    // begin_month() must NOT run here: it renews natural pools and resets
    // monthly throughput. Those effects still happen only at MonthClose.
    phasec::AdvanceReport advance_daily(const Plan& tasks,
                                         bool first_calendar_day=false,
                                         bool final_calendar_day=false,
                                         int day_of_month=0,
                                         int days_in_month=0) {
        DomainState next=domain_;
        phasec::IntegratedWorld::Plan bridge;
        for(int i=0;i<12;++i) {
            bridge[static_cast<std::size_t>(i)].push_back([&,i](phasec::IntegratedWorld& live) {
                if(i==0) {
                    if(first_calendar_day) {
                        live.phase_time_begin_calendar_month();
                        next.begin_month(live); // resource season, tech, financing
                    } else {
                        next.opening_month=live.month();
                        live.phase_d_enable_shared_resources();
                    }
                    next.project_administration(live);
                    if(day_of_month>0)
                        next.regenerate_for_day(day_of_month,days_in_month);
                    for(auto& [id,project]:next.constructions) {
                        if(!project.ready || project.commissioned)continue;
                        const auto cost=project.capitalized_value;
                        require(cost>0,"daily commissioning lacks financial WIP");
                        live.phase_d_commission_facility(project.target_site,
                                project.client,project.region,
                                project.target_capacity,cost);
                        project.commissioned=true;
                        project.ready=false;
                        next.append(live.month(),"daily-facility-commissioned",id);
                    }
                }
                Stage stage{live,next,i};
                for(const auto& callback:tasks[static_cast<std::size_t>(i)])
                    callback(stage);
                // Native calendar laws effective today precede tax orders.
                // The approved rate still settles before any payroll.
                if(i==0&&first_calendar_day)
                    live.phase_time_apply_calendar_month_tax_orders();
                if(i==11) {
                    next.finalize(live);
                    live.phase_d_daily_finish_resources();
                }
            });
        }
        static_assert(std::is_nothrow_move_assignable_v<DomainState>);
        const auto report=core_.advance_daily(bridge,final_calendar_day);
        domain_=std::move(next);
        return report;
    }
    [[nodiscard]] bool has_due_renewable_growth(int day,int days_in_month) const {
        return domain_.has_due_renewable_growth(day,days_in_month);
    }
    [[nodiscard]] bool has_ready_daily_commission()const {
        for(const auto& [id,project]:domain_.constructions) {
            (void)id;
            if(project.ready&&!project.commissioned)return true;
        }
        return false;
    }
    [[nodiscard]] const phasec::IntegratedWorld& core() const {return core_;}
    phasec::IntegratedWorld& seed_core() {
        require(core_.commit_id()==0,"cannot seed Phase C after first committed month");
        return core_;
    }
    void seed_construction(ConstructionProject p) {
        require(core_.commit_id()==0&&!p.id.empty()&&!p.target_site.empty()&&
                !domain_.constructions.contains(p.id)&&p.work_required>0 &&
                p.material_per_work>0 && p.workers_per_work>0 &&
                p.cash_price_per_work>0 && p.target_capacity>0 &&
                !p.client.empty()&&!p.contractor.empty()&&!p.region.empty(),
                "invalid construction seed");
        domain_.constructions.emplace(p.id,std::move(p));
    }
    void seed_work_package(WorkPackage wp) {
        require(core_.commit_id()==0 && !wp.id.empty() &&
                !domain_.work_packages.contains(wp.id) &&
                domain_.constructions.contains(wp.project) &&
                wp.required_work>0 && wp.material_per_work>0 && wp.workers_per_work>0 &&
                !wp.material_good.empty() && wp.curing_months>=0,
                "invalid work package seed");
        for(const auto& pred:wp.predecessors)
            require(domain_.work_packages.contains(pred) &&
                    domain_.work_packages.at(pred).project==wp.project,
                    "work-package predecessors must be seeded in DAG order");
        domain_.work_packages.emplace(wp.id,std::move(wp));
    }
    void seed_industry_class(IndustryClass cl){
        require(core_.commit_id()==0 && !cl.id.empty() &&
                !domain_.industry_classes.contains(cl.id) &&
                (cl.parent.empty()||domain_.industry_classes.contains(cl.parent)),
                "invalid industry taxonomy parent or ID");
        domain_.industry_classes.emplace(cl.id,std::move(cl));
    }
    // P0: the 13-category industry taxonomy is static configuration, not
    // 13 businesses or 13 stock ledgers.
    void seed_standard_industries() {
        require(core_.commit_id()==0,"industry catalog seed after simulation start");
        for(const auto& item:building::industries) {
            const std::string id(item.id);
            if(const auto found=domain_.industry_classes.find(id);
               found!=domain_.industry_classes.end()) {
                require(found->second.parent.empty(),
                        "existing industry conflicts with standard root taxonomy");
                continue;
            }
            seed_industry_class({id,"",std::string(item.name_ko)});
        }
    }
    // P1: attach a physical business archetype to an already seeded facility.
    // All ownership, staff, cash, equipment and output remain in C/D ledgers.
    void bind_building_site(const std::string& site,const std::string& archetype_id) {
        require(core_.commit_id()==0 && !site.empty() &&
                core_.facilities().contains(site) &&
                !domain_.site_archetypes.contains(site),
                "missing or duplicate physical building site");
        const auto* archetype=building::find(archetype_id);
        require(archetype && archetype->site_eligible() &&
                building::industry_exists(archetype->industry),
                "nonphysical or unknown building archetype");
        domain_.site_archetypes.emplace(site,archetype_id);
    }
    void seed_building_facility(const std::string& site,
                                const std::string& owner,
                                const std::string& region,Quantity capacity,
                                const std::string& archetype_id) {
        require(core_.commit_id()==0 && !domain_.site_archetypes.contains(site),
                "building seed after start or duplicate site");
        const auto* archetype=building::find(archetype_id);
        require(archetype && archetype->site_eligible() &&
                building::industry_exists(archetype->industry),
                "cannot materialize a nonphysical building type");
        (void)core_.sovereignty(region); // actual known state location, not a phantom region
        core_.seed_production_facility(site,owner,region,capacity);
        domain_.site_archetypes.emplace(site,archetype_id);
    }
    // A project is only a proposed, funded-in-stages facility. Completion
    // still requires the original construction, material, wage and WIP flow.
    void seed_building_construction(ConstructionProject p,
                                    const std::string& archetype_id) {
        require(core_.commit_id()==0 && !p.target_site.empty() &&
                !core_.facilities().contains(p.target_site) &&
                !domain_.site_archetypes.contains(p.target_site),
                "building construction target already occupied");
        const auto* archetype=building::find(archetype_id);
        require(archetype && archetype->site_eligible() &&
                building::industry_exists(archetype->industry),
                "nonphysical building construction archetype");
        for(const auto& [id,old]:domain_.constructions) {
            (void)id;
            require(old.target_site!=p.target_site,"duplicate construction target");
        }
        (void)core_.sovereignty(p.region);
        require(core_.has_actor(p.client) && core_.has_actor(p.contractor),
                "construction requires real investor and contractor actors");
        const auto site=p.target_site;
        seed_construction(std::move(p));
        domain_.site_archetypes.emplace(site,archetype_id);
    }
    void seed_power_grid(const std::string& region,LocalGrid grid) {
        require(core_.commit_id()==0&&!domain_.grids.contains(region),"grid after start or duplicate");
        domain_.check_grid(core_,region,grid);
        domain_.grids.emplace(region,std::move(grid));
    }
    void seed_building_recipe(IndustryRecipe recipe) {
        require(core_.commit_id()==0 && !recipe.site.empty(),
                "invalid building recipe seed time or site");
        const auto it=domain_.site_archetypes.find(recipe.site);
        require(it!=domain_.site_archetypes.end(),"recipe has no building site binding");
        const auto* archetype=building::find(it->second);
        const auto* spec=building::profile(it->second);
        require(archetype && spec && spec->operation==building::Operation::recipe &&
                recipe.industry_class==archetype->industry &&
                domain_.industry_classes.contains(recipe.industry_class),
                "recipe incompatible with building class");
        if(!archetype->representative_good.empty())
            require(std::any_of(recipe.outputs.begin(),recipe.outputs.end(),
                [&](const Input& good) {
                    return good.good==archetype->representative_good;
                }),"recipe does not supply representative building output");
        // Baseline commodity requirements are expressed as good IDs only.
        // The scenario must provide actual quantities, labor and asset service
        // units; it cannot get free goods from a building level or template.
        bool valid_output=false;
        for(const auto& good:recipe.outputs)
            valid_output|=spec->output_allowed(good.good);
        require(valid_output,"recipe output incompatible with physical building");
        require(method_matches(it->second,recipe)&&building_recipe_materials_match(*spec,recipe),
                "recipe has incompatible materials or coproducts");
        if(!recipe.tech_id.empty())
            require(domain_.technologies.contains(recipe.tech_id),
                    "recipe technology unknown in local research catalog");
        seed_recipe(std::move(recipe));
    }
    // Mines, logging and fishing may use actual ResourceSite flow instead of
    // a manufacturing transformation. The resource is not underground stock.
    void seed_building_resource_site(ResourceSite source) {
        require(core_.commit_id()==0 && !source.site.empty(),
                "invalid building extraction seed");
        const auto it=domain_.site_archetypes.find(source.site);
        require(it!=domain_.site_archetypes.end(),"unbound extraction site");
        const auto* archetype=building::find(it->second);
        const auto* spec=building::profile(it->second);
        require(archetype && spec &&
                spec->operation==building::Operation::resource &&
                spec->output_allowed(source.good) &&
                (spec->siting==building::Siting::mineral ||
                 spec->siting==building::Siting::oil_site ?
                  !source.renewable : source.renewable),
                "resource, goods or renewable flow incompatible with building type");
        // A farm/forest/fishing site must have an observed renewable pool;
        // mine/oil sites instead use an operational flow, not reserve totals.
        for(const auto& input:source.operational_inputs_per_unit)
            require(!input.good.empty() && input.per_unit>0,
                    "resource operating goods need actual material quantities");
        seed_resource_site(std::move(source));
    }
    [[nodiscard]] const building::Archetype* site_archetype(
            const std::string& site) const {
        const auto it=domain_.site_archetypes.find(site);
        return it==domain_.site_archetypes.end()?nullptr:building::find(it->second);
    }
    struct ProductionCapacityView {
        Quantity equipment_batches{},labor_batches{},input_batches{},feasible_batches{};
        bool commissioned{}, technology_ready{};
    };
    // Forecast from the *same* existing physical site, POP workforce and
    // actual delivered inventory; this is not a second capacity ledger.
    [[nodiscard]] ProductionCapacityView building_production_capacity(
            const std::string& recipe_id,int day=0,int days=0) const {
        const auto& r=domain_.recipes.at(recipe_id);
        ProductionCapacityView v;
        const auto facility_it=core_.facilities().find(r.site);
        if(facility_it==core_.facilities().end())return v;
        const auto& f=facility_it->second;
        v.commissioned=true;
        v.technology_ready=r.tech_id.empty() ||
            (domain_.active_site_tech.contains(r.site) &&
             domain_.active_site_tech.at(r.site)==r.tech_id);
        if(!domain_.operable(core_,r,f.owner,f.region)||f.capacity<=f.damaged)
            return v;
        Quantity consumed=0;
        for(const auto& run:domain_.actual_production_runs) {
            if(run.month!=core_.month())continue;
            const auto& completed=domain_.recipes.at(run.recipe);
            if(completed.site==r.site)
                consumed=phaseb::add_checked(consumed,
                    product(run.batches,completed.capacity_per_batch));
        }
        for(const auto& [id,source]:domain_.resource_sites) {
            (void)id;
            if(source.site==r.site)
                consumed=phaseb::add_checked(consumed,
                    product(source.produced_this_month,source.site_service_per_unit));
        }
        for(const auto& evidence:domain_.research_evidence)
            if(evidence.month==core_.month() &&
               domain_.researches.at(evidence.project).lab_site==r.site)
                consumed=phaseb::add_checked(consumed,evidence.units);
        const Quantity available=consumed>=f.capacity-f.damaged?
            0:f.capacity-f.damaged-consumed;
        v.equipment_batches=available/r.capacity_per_batch;
        v.labor_batches=std::min(core_.phase_d_workforce(f.owner)/r.workers_per_batch,
                                 domain_.qualified_crews(core_,r,f.owner));
        v.input_batches=v.equipment_batches;
        for(const auto& input:recipe_input_totals(r))
            v.input_batches=std::min(v.input_batches,
                 core_.stock(f.owner,f.region,input.good)/input.per_unit);
        v.feasible_batches=std::min({v.equipment_batches,
                                    v.labor_batches,v.input_batches});
        if(r.requires_same_stage_nonstorable_energy) {
            // A monthly-only query cannot promise a same-day service.
            if(day==0){v.feasible_batches=0;return v;}
            const auto& grid=domain_.grids.at(f.region);
            const auto slots=domain_.generator_capacity(core_,grid,day,days);
            const auto fuel=plan_fuel(core_,grid,f.owner,slots,false);
            v.feasible_batches=std::min({v.feasible_batches,
                std::min(product(fuel.runs,grid.net()),grid.transfer_limit)/power_units(r),
                core_.phase_d_cash_available(f.owner)/domain_.power_cost(r,f.region),
                daily_budget::remaining(f.capacity-f.damaged,consumed,day,days)/r.capacity_per_batch});
        }
        return v;
    }
    struct ResourceCapacityView {
        Quantity available_flow{},available_biomass{},equipment_units{};
        Quantity labor_units{},consumable_units{},feasible_units{};
    };
    [[nodiscard]] ResourceCapacityView building_resource_capacity(
            const std::string& source_id) const {
        const auto& source=domain_.resource_sites.at(source_id);
        ResourceCapacityView v;
        const auto facility_it=core_.facilities().find(source.site);
        if(facility_it==core_.facilities().end())return v;
        const auto& f=facility_it->second;
        if(f.owner!=source.owner || f.region!=source.region ||
           f.capacity<=f.damaged || domain_.resource_flow_limit(core_,source)<=source.produced_this_month)
            return v;
        v.available_flow=domain_.resource_flow_limit(core_,source)-source.produced_this_month;
        v.available_biomass=source.renewable?source.standing_biomass:v.available_flow;
        Quantity used=0;
        for(const auto& run:domain_.actual_production_runs) {
            if(run.month!=core_.month())continue;
            const auto& r=domain_.recipes.at(run.recipe);
            if(r.site==source.site)
                used=phaseb::add_checked(used,
                                        product(run.batches,r.capacity_per_batch));
        }
        for(const auto& [id,other]:domain_.resource_sites) {
            (void)id;
            if(other.site==source.site)
                used=phaseb::add_checked(used,
                  product(other.produced_this_month,other.site_service_per_unit));
        }
        for(const auto& evidence:domain_.research_evidence)
            if(evidence.month==core_.month() &&
               domain_.researches.at(evidence.project).lab_site==source.site)
                used=phaseb::add_checked(used,evidence.units);
        const Quantity facility_available=used>=f.capacity-f.damaged?
             0:f.capacity-f.damaged-used;
        v.equipment_units=facility_available/source.site_service_per_unit;
        v.labor_units=core_.phase_d_workforce(source.owner)/source.workers_per_unit;
        v.consumable_units=v.available_flow;
        for(const auto& input:input_totals(source.operational_inputs_per_unit))
            v.consumable_units=std::min(v.consumable_units,
                core_.stock(source.owner,source.region,input.good)/input.per_unit);
        v.feasible_units=std::min({v.available_flow,v.available_biomass,
                                   v.equipment_units,v.labor_units,v.consumable_units});
        return v;
    }
    [[nodiscard]] const building::OperatingProfile* site_operating_profile(
            const std::string& site) const {
        const auto it=domain_.site_archetypes.find(site);
        return it==domain_.site_archetypes.end()?nullptr:building::profile(it->second);
    }
    void seed_resource_site(ResourceSite source){
        require(core_.commit_id()==0&&!source.id.empty() &&
                !domain_.resource_sites.contains(source.id) &&
                !source.owner.empty()&&!source.region.empty()&&!source.good.empty() &&
                source.monthly_capacity>0 && source.produced_this_month==0 &&
                source.cumulative_output==0 &&
                source.workers_per_unit>0 && source.site_service_per_unit>0 &&
                source.decline_ppm_active_month<=1'000'000 &&
                source.decline_remainder==0 &&
                (source.renewable ?
                    (source.carrying_capacity>0 && source.standing_biomass>=0 &&
                     source.carrying_capacity>=source.standing_biomass &&
                     source.renewal_per_month>=0 && source.decline_ppm_active_month==0)
                    : (source.standing_biomass==0 && source.renewal_per_month==0 &&
                       source.carrying_capacity==0)),
                "invalid operational resource site seed");
        const auto& facility=core_.facility(source.site);
        require(facility.owner==source.owner && facility.region==source.region,
                "resource source not served by owned physical extraction site");
        domain_.resource_sites.emplace(source.id,std::move(source));
    }
    void seed_recipe(IndustryRecipe r) {
        require(core_.commit_id()==0&&!r.id.empty()&&!r.site.empty()&&
                !domain_.recipes.contains(r.id) && r.workers_per_batch>0 &&
                r.capacity_per_batch>0&&!r.inputs.empty()&&!r.outputs.empty(),
                "invalid production recipe seed");
        for(const auto& x:r.inputs)
            require(!x.good.empty()&&x.per_unit>0,"invalid production input");
        for(const auto& x:r.outputs)
            require(!x.good.empty()&&x.per_unit>0,"invalid production output");
        for(const auto& x:r.byproducts)
            require(!x.good.empty()&&x.per_unit>0,"invalid co-product");
        require(r.nonmarket_waste_per_batch>=0 &&
                (r.industry_class.empty()||domain_.industry_classes.contains(r.industry_class)),
                "invalid industry taxonomy or waste coefficient");
        domain_.recipes.emplace(r.id,std::move(r));
    }
    void seed_research(ResearchProject p) {
        require(core_.commit_id()==0&&!p.id.empty()&&!p.holder.empty()&&
                !p.sponsor.empty()&&!p.tech_id.empty()&&!p.lab_site.empty()&&
                !p.region.empty()&&!p.material_good.empty() &&
                p.material_per_work>0&&p.required_evidence>0 &&
                p.workers_per_work>0&&p.cash_cost_per_work>0 &&
                !domain_.researches.contains(p.id),"invalid research seed");
        domain_.researches.emplace(p.id,std::move(p));
    }
    void seed_administrative_studies() {
        seed_technology({"modern_administration",{},false});
        seed_technology({"statistics",{"modern_administration"},false});
        for(const auto& d:phasec::departments) {
            if(d.technology.empty()||d.id=="welfare")continue;
            seed_technology({std::string(d.technology),{"modern_administration"},false});
        }
        seed_technology({"social_insurance",{"modern_administration","statistics","labor_administration"},false});
    }
    void seed_technology(TechnologyDefinition t){
        require(core_.commit_id()==0&&!t.id.empty()&&
                !domain_.technologies.contains(t.id),"invalid technology definition");
        for(const auto& prior:t.prerequisites)
            require(domain_.technologies.contains(prior)&&prior!=t.id,
                    "technical prerequisites must be seeded in topological order");
        domain_.technologies.emplace(t.id,std::move(t));
    }
    void seed_license(TechnologyLicense license){
        require(core_.commit_id()==0&&!license.id.empty() &&
                !domain_.licenses.contains(license.id) &&
                !license.tech.empty() && license.actual_fee>=0 &&
                !license.grantor.empty()&&!license.grantee.empty() &&
                license.grantor!=license.grantee &&
                (license.valid_until<0||license.valid_until>=license.valid_from),
                "invalid historical/license seed");
        domain_.licenses.emplace(license.id,std::move(license));
    }
    void seed_contact(KnowledgeContact contact){
        require(core_.commit_id()==0 && !contact.id.empty() &&
                !domain_.contacts.contains(contact.id) &&
                !contact.source.empty()&&!contact.target.empty() &&
                contact.source!=contact.target && !contact.tech.empty() &&
                contact.required_instruction>0&&contact.teachers_per_work>0 &&
                contact.tuition_per_work>=0,
                "invalid knowledge contact");
        domain_.contacts.emplace(contact.id,std::move(contact));
    }
    void seed_knowledge(std::string holder,std::string tech,KnowledgeLevel level) {
        require(core_.commit_id()==0&&!holder.empty()&&!tech.empty() &&
                level!=KnowledgeLevel::unknown &&
                !domain_.knowledge.contains({holder,tech}),
                "invalid initial historical knowledge");
        domain_.knowledge.emplace(std::make_pair(std::move(holder),std::move(tech)),level);
        domain_.project_administration(core_);
    }
    [[nodiscard]] const DomainState& state() const {return domain_;}
    [[nodiscard]] KnowledgeLevel knowledge(const std::string& holder,
                                           const std::string& tech) const {
        return domain_.level(holder,tech);
    }
    [[nodiscard]] const ConstructionProject& construction(const std::string& id)const {
        return domain_.constructions.at(id);
    }
    [[nodiscard]] Quantity realized_batches(const std::string& industry_class,
                                               std::int64_t from_month,
                                               std::int64_t through_month)const{
        require(from_month<=through_month,"invalid industry statistic period");
        Quantity total=0;
        for(const auto& event:domain_.actual_production_runs){
            if(event.month<from_month||event.month>through_month)continue;
            if(domain_.recipes.at(event.recipe).industry_class!=industry_class)continue;
            total=phaseb::add_checked(total,event.batches);
        }
        return total;
    }
    [[nodiscard]] const ResourceSite& resource_site(const std::string& id)const{
        return domain_.resource_sites.at(id);
    }
    [[nodiscard]] Quantity nonmarket_waste(const std::string& recipe)const{
        auto it=domain_.cumulative_nonmarket_waste.find(recipe);
        return it==domain_.cumulative_nonmarket_waste.end()?0:it->second;
    }
    [[nodiscard]] const WorkPackage& work_package(const std::string& id) const {
        return domain_.work_packages.at(id);
    }
    [[nodiscard]] const KnowledgeContact& contact(const std::string& id)const{
        return domain_.contacts.at(id);
    }
    [[nodiscard]] const TechnologyLicense& license(const std::string& id)const{
        return domain_.licenses.at(id);
    }
    [[nodiscard]] const ResearchProject& research(const std::string& id)const {
        return domain_.researches.at(id);
    }
    [[nodiscard]] std::int64_t month() const {return core_.month();}
    [[nodiscard]] std::uint64_t commit_id() const {return core_.commit_id();}
    void validate()const {core_.validate(); domain_validation();}
private:
    void domain_validation()const {
        // Reuse the same checks without publishing a commit.
        DomainState copy=domain_;
        copy.finalize(core_);
    }
public:
    phasec::AdvanceReport advance(const Plan& plan={}) {
        // Both the domain state and Phase C's internal snapshot are staged.
        // No mutable Phase D state escapes when C throws in any of stages 0..11.
        DomainState next=domain_;
        phasec::IntegratedWorld::Plan bridge;
        for(int i=0;i<12;++i) {
            bridge[static_cast<std::size_t>(i)].push_back([&,i](phasec::IntegratedWorld& live) {
                if(i==0) {
                    next.begin_month(live);
                    next.project_administration(live);
                    next.regenerate_for_legacy_month();
                }
                Stage stage{live,next,i};
                for(const auto& task:plan[static_cast<std::size_t>(i)])task(stage);
                if(i==11)next.finalize(live);
            });
        }
        // Phase C::advance already clones and atomically commits the complete
        // core. Avoid an additional full POP copy: at 1m sparse slices it
        // triples peak population RAM without adding rollback safety.
        static_assert(std::is_nothrow_move_assignable_v<DomainState>,
                      "Phase D domain commit must never throw after Phase C commit");
        const auto report=core_.advance(bridge);
        domain_=std::move(next);
        return report;
    }
};
} // namespace vic25::phased

#include "vic25/power_dispatch_impl.hpp"
