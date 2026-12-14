#include "vic25/daily_snapshot.hpp"
#include "vic25/history_play.hpp"
#include "vic25/economy_campaign.hpp"
#include "vic25/aggregate_campaign.hpp"
#include "vic25/p0_daily.hpp"
#include "vic25/play_conflict_status.hpp"
#include <array>
#include <charconv>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace {
using namespace vic25;
namespace fs=std::filesystem;
constexpr auto tutorial="market-v1";
constexpr auto origin="tutorial:market-v1";
constexpr auto country="TUT";
constexpr auto region="TUTORIAL";
constexpr auto producer="MILL";
constexpr auto buyer="PLAYER";
constexpr auto workers="WORKERS";
constexpr auto industry_scenario="industry-v1";
constexpr auto industry_origin="panel:industry-v1:TUT";
constexpr auto works="PUBLIC-WORKS";
constexpr auto mill_recipe="TUTORIAL-FOOD";
constexpr auto mill_site="MILL-SITE";

daily::World tutorial_world(bool industry_trial=false) {
    const auto checkpoint_origin=industry_trial?industry_origin:origin;
    phasegh::World engine{24000};
    auto& geo=engine.seed_geography();
    geo.set_dataset(checkpoint_origin);
    geo.seed_province(1,region,country);
    geo.seed_unit(1,country,"Tutorial district");
    geo.seed_assignment(1,1);
    auto& industry=geo.seed_core();
    auto& core=industry.seed_core();
    core.seed_actor(country,100);
    core.seed_actor(producer,100);
    core.seed_actor(buyer,50);
    core.seed_actor(workers,0);
    if(industry_trial)core.seed_actor(works,0);
    core.seed_government(country,"HEAD","PM",5,3);
    core.seed_market(region,"ore",1,1,10,0);
    core.seed_market(region,"food",10,1,20,0);
    core.seed_stock(producer,region,"ore",industry_trial?8:62);
    core.seed_stock(producer,region,"food",4);
    core.seed_production_facility(mill_site,producer,region,62);
    auto& pop=core.seed_population();
    const auto household=pop.household_profile({region,"mixed","shared",4});
    const auto economy=pop.economic_profile(
        {region,"worker","wage","employee",pop.default_education()});
    const auto demographic=pop.demographic_profile(
        {region,23640,phaseb::Sex::female,"tutorial-culture","tutorial-faith",
         "citizen","free",pop.default_health(),phaseb::Service::civilian});
    pop.hire(pop.seed_population(demographic,economy,household,4),
             4,producer,"worker",31,{});
    phased::IndustryRecipe recipe;
    recipe.id=mill_recipe;recipe.site=mill_site;
    recipe.inputs={{"ore",1}};recipe.outputs={{"food",2}};
    recipe.workers_per_batch=1;recipe.capacity_per_batch=1;
    industry.seed_recipe(recipe);
    return daily::World::adopt(std::move(engine),2025,checkpoint_origin);
}

p0::Policies tutorial_policies(bool industry_trial=false) {
    p0::Policies result;
    // The player is the only household buyer in this exercise.
    result.daily_food_units_per_person=0;
    result.monthly_clothing_units_per_person=0;
    result.manufacturers.push_back({mill_recipe,100,workers,country,1});
    if(industry_trial)result.public_budget.push_back({country,works,2,98});
    return result;
}

constexpr auto trial="tariff-v1";
constexpr auto budget_scenario="budget-v1";
constexpr auto trial_route="TRIAL-ORE";
constexpr auto trial_seller="TRIAL-SELLER";
constexpr auto trial_buyer="TRIAL-IMPORTER";
constexpr auto trial_carrier="TRIAL-CARRIER";
constexpr auto trial_good="ore";

std::string trial_origin(std::string_view tag,bool budget=false) {
    return std::string(budget?"trial:budget-v1:":"trial:tariff-v1:")+std::string(tag);
}
bool budget_world(const daily::World& world) {
    return world.migration_origin().starts_with("trial:budget-v1:");
}
std::array<std::string,2> budget_providers(const std::string& tag) {
    return {"PUBLIC-SERVICE-"+tag,"PUBLIC-PROGRAM-"+tag};
}
phasec::Money program_receipts(const phasec::IntegratedWorld& core,const std::string& tag) {
    const auto providers=budget_providers(tag);
    return phaseb::add_checked(core.firm_finance(providers[0]).receipts,
                               core.firm_finance(providers[1]).receipts);
}
const char* trial_region(std::string_view tag) {return tag=="A"?"DISTRICT-A":"DISTRICT-B";}
std::string_view other_country(std::string_view tag) {return tag=="A"?"B":"A";}
phasegh::Id province(std::string_view tag) {return tag=="A"?1:2;}

std::string public_builder(const std::string& tag) {return "PUBLIC-BUILDER-"+tag;}
std::string public_steel_seller(const std::string& tag) {return "PUBLIC-STEEL-"+tag;}
constexpr phasec::Money steel_campaign_price=24,steel_campaign_invoice=52;
constexpr phaseb::Id steel_builder_worker=209;
p0::PublicConstructionOffer public_offer(const std::string& tag,
        const std::string& region,bool elected=false,bool manufactured_steel=false) {
    p0::PublicConstructionOffer offer;
    auto& p=offer.project;
    p.id="PUBLIC-TOOLS-"+tag;p.target_site="PUBLIC-TOOLS-SITE-"+tag;
    p.client=tag;p.contractor=public_builder(tag);p.region=region;
    p.material_good="steel";p.work_required=1;p.material_per_work=2;
    p.workers_per_work=1;p.cash_price_per_work=manufactured_steel?steel_campaign_invoice:20;
    p.target_capacity=31;
    offer.treasury_cash_reserve=40;offer.elected_appropriation=elected;
    auto& recipe=offer.recipe;
    recipe.id="PUBLIC-TOOLS-METHOD-"+tag;recipe.site=p.target_site;
    recipe.inputs={{"iron",1},{"wood",1}};recipe.outputs={{"tools",1}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    return offer;
}

// An earlier budget checkpoint has neither role and keeps its original
// policies. Never create these actors, markets or stock on a resume.
bool has_public_build_fixture(const daily::World& world,const std::string& tag,
        const std::string& region) {
    const auto& c=world.engine().base().core().core();
    const auto builder=public_builder(tag),supplier=public_steel_seller(tag);
    if(!c.has_actor(builder)&&!c.has_actor(supplier))return false;
    if(!c.has_actor(builder)||!c.has_actor(supplier)||
       c.country_treasury(tag)==builder||c.country_treasury(tag)==supplier||
       !c.has_market(region,"steel")||!c.has_market(region,"tools"))
        throw std::invalid_argument("checkpoint has an incomplete public construction trial");
    return true;
}

void seed_public_build_fixture(phasec::IntegratedWorld& core,const std::string& tag,
        const std::string& region,bool linked_supply=false,bool manufactured_steel=false,
        phasec::Money wood_price=2) {
    const auto builder=public_builder(tag),supplier=public_steel_seller(tag);
    core.seed_actor(builder,1200);core.seed_actor(supplier,manufactured_steel?200:0);
    const auto steel_price=manufactured_steel?steel_campaign_price:3;
    core.seed_market(region,"steel",steel_price,steel_price,steel_price,
                     manufactured_steel?2:0);
    const auto tools_quote=linked_supply?60:20;
    const auto iron_quote=linked_supply?40:4;
    core.seed_market(region,"tools",tools_quote,tools_quote,tools_quote,linked_supply?3:0);
    core.seed_market(region,"iron",iron_quote,iron_quote,iron_quote,linked_supply?32:0);
    core.seed_market(region,"wood",wood_price,wood_price,wood_price,linked_supply?3:0);
    if(!manufactured_steel)core.seed_stock(supplier,region,"steel",2);
    auto& pop=core.seed_population();
    const auto household=pop.household_profile({region,builder,"shared",1});
    const auto economy=pop.economic_profile(
        {region,"worker","wage","employee",pop.default_education()});
    const auto demographic=pop.demographic_profile(
        {region,23640,phaseb::Sex::female,"trial-culture","trial-faith",
         "citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto worker=manufactured_steel?
        pop.seed_population(demographic,economy,household,1,steel_builder_worker):
        pop.seed_population(demographic,economy,household,1);
    core.seed_actor("HH:"+std::to_string(household),0);
    pop.hire(worker,1,builder,"worker",31,{});
}

daily::World trial_world(const std::string& selected,bool budget) {
    using namespace phasec;
    phasegh::World engine{24000};
    auto& geo=engine.seed_geography();
    geo.set_dataset(trial_origin(selected,budget));
    auto& core=geo.seed_core().seed_core();
    for(const std::string tag:{"A","B"}) {
        const auto id=province(tag);
        geo.seed_province(id,trial_region(tag),tag);
        geo.seed_unit(id,tag,trial_region(tag));
        geo.seed_assignment(id,id);
        core.seed_actor(tag,budget?200:100);
        core.seed_government(tag,"HEAD-"+tag,"HEAD-"+tag,5,3);
        core.seed_p1_constitution(tag,{P1GovernancePrinciple::monarchy,
            P1PowerDistribution::autocracy,P1LegislatureKind::none,"trial:constitution"});
        core.seed_cabinet(tag,{});
        if(budget) {
            for(const auto& provider:budget_providers(tag))core.seed_actor(provider,0);
            core.seed_civilian_spending_cap_authority(tag);
        }
        core.p2_seed_base({"TRIAL-CUSTOMS-"+tag,tag,"trial_customs","national",
            "synthetic-import-ceiling","trial:customs-statute",P2NormTier::statute,
            {{"ore-tariff-ceiling",tag,P2ClauseKind::maximum_import_tariff_ppm,
                tag=="A"?200'000:400'000}}});
        const auto price=tag==selected?30:10;
        core.seed_market(trial_region(tag),trial_good,price,price,price,0);
    }
    if(budget)seed_public_build_fixture(core,selected,trial_region(selected));
    core.seed_actor(trial_seller,0);
    core.seed_actor(trial_buyer,3000);
    core.seed_actor(trial_carrier,0);
    const auto exporter=other_country(selected);
    core.seed_stock(trial_seller,trial_region(exporter),trial_good,120);
    const auto from=province(exporter),to=province(selected);
    engine.seed_verified_geographic_link("trial-rail-link",from,to,"rail");
    phasegh::TransportEdge edge;
    edge.id="trial-rail";edge.carrier=trial_carrier;edge.from=from;edge.to=to;
    edge.mode="rail";edge.monthly_capacity=31;edge.freight_per_unit=1;
    edge.transit_days=1;edge.evidence_id="trial:synthetic-rail";
    edge.valid_from_month=24000;edge.valid_through_month=24011;
    engine.seed_transport_edge(edge);
    engine.seed_route({trial_route,trial_seller,trial_buyer,trial_good,from,to,31,1});
    return daily::World::adopt(std::move(engine),2025,trial_origin(selected,budget));
}

p0::Policies trial_policies(const daily::World& world,const std::string& selected,bool budget) {
    p0::Policies result;
    result.daily_food_units_per_person=0;
    result.monthly_clothing_units_per_person=0;
    result.auto_national_budgets_from_actual_services=budget;
    result.player_controlled_countries.insert(selected);
    if(budget)
        for(const std::string tag:{"A","B"}) {
            const auto providers=budget_providers(tag);
            result.public_budget.push_back({tag,providers[0],2,40});
            result.public_budget.push_back({tag,providers[1],3,40});
        }
    if(budget&&has_public_build_fixture(world,selected,trial_region(selected)))
        result.public_construction_offers.push_back(public_offer(selected,trial_region(selected)));
    return result;
}

void verify_trial(const daily::World& world,const std::string& tag,bool budget) {
    const auto& engine=world.engine();
    const auto& routes=engine.commerce().routes;
    const auto it=routes.find(trial_route);
    if(world.migration_origin()!=trial_origin(tag,budget)||
       engine.base().spatial().dataset_hash!=trial_origin(tag,budget)||
       routes.size()!=1||it==routes.end()||
       it->second.origin!=province(other_country(tag))||
       it->second.destination!=province(tag)||
       it->second.buyer!=trial_buyer||it->second.seller!=trial_seller||
       it->second.good!=trial_good)
        throw std::invalid_argument("checkpoint does not belong to the selected trial country");
    if(budget) {
        const auto& core=engine.base().core().core();
        for(const std::string side:{"A","B"}) {
            if(!core.has_country_treasury(side)||core.country_treasury(side)!=side||
               !core.has_civilian_spending_cap_authority(side))
                throw std::invalid_argument("checkpoint does not contain the spending trial authorities");
            for(const auto& provider:budget_providers(side))
                if(!core.has_actor(provider))
                    throw std::invalid_argument("checkpoint does not contain the spending trial providers");
        }
    }
}

void trial_help(bool budget) {
    std::cout<<"Commands: status | step [days] | tariff <percent> | income-tax <percent> | save <new path> | help | quit\n"
             <<"Set the selected country's import duty on ore (whole percent); a lawful order advances one day.\n"
             <<"A lawful income-tax order advances one day and takes effect at the opening of the next month.\n"
             <<"Resume: vic25_play --trial "<<(budget?budget_scenario:trial)
             <<" --country A|B --resume <save>\n";
    if(budget)
        std::cout<<"spending-cap <amount>: schedule a daily public-program limit starting next month.\n"
                 <<"public-build: submit the offered ordinary public project if the trial has one.\n";
}

std::string month_opening(std::int64_t month) {
    const auto date=daily::from_legacy_month(month);
    std::ostringstream out;
    out<<std::setfill('0')<<std::setw(4)<<date.year<<'-'<<std::setw(2)<<date.month<<"-01";
    return out.str();
}

const p0::PublicConstructionOffer* find_public_offer(const p0::DailyGame& game,
                                                     const std::string& tag) {
    for(const auto& offer:game.policies().public_construction_offers)
        if(offer.project.client==tag)return &offer;
    return nullptr;
}

const char* public_construction_state(const phased::ConstructionProject* p) {
    return !p?"available":p->commissioned?"commissioned":p->ready?"paid":"queued";
}

void order_trial_public_build(p0::DailyGame& game,const std::string& tag) {
    const auto* offer=find_public_offer(game,tag);
    if(!offer)throw std::invalid_argument("this trial has no public construction offer");
    const auto& c=game.world().engine().base().core().core();
    game.order_public_construction(tag,c.executive_head(tag),offer->project.id);
}

void trial_status(const p0::DailyGame& game,const std::string& selected) {
    const auto& world=game.world();
    const auto date=world.date();
    const auto& engine=world.engine();
    const auto& c=engine.base().core().core();
    const auto& tariffs=engine.diplomacy().tariffs;
    const auto current=tariffs.find({selected,trial_good});
    const auto pending=c.pending_country_tax(selected);
    const auto cap=c.p2_rule(selected,selected,
        phasec::P2ClauseKind::maximum_import_tariff_ppm).value_or(1'000'000);
    phasec::Money duties=0;
    for(const auto& receipt:engine.commerce().customs)
        if(receipt.importer==selected&&receipt.good==trial_good)
            duties=phaseb::add_checked(duties,receipt.paid);
    std::cout<<"date="<<std::setfill('0')<<std::setw(4)<<date.year<<'-'
             <<std::setw(2)<<date.month<<'-'<<std::setw(2)<<date.day<<std::setfill(' ')
             <<" country="<<selected<<" treasury="<<c.country_fiscal(selected).cash
             <<" max_tariff_ppm="<<cap<<" tariff_ppm="
             <<(current==tariffs.end()?0:current->second.ppm)
             <<" income_tax_ppm="<<c.income_tax_ppm(selected)
             <<" pending_income_tax_ppm="<<(pending?std::to_string(pending->second):"-")
             <<" pending_income_tax_date="<<(pending?month_opening(pending->first):"-")
             <<" paid_duty="<<duties
             <<" delivered_ore="<<c.stock(trial_buyer,trial_region(selected),trial_good)
             <<" native_commit="<<engine.commit_id();
    if(budget_world(world)) {
        const auto limit=c.civilian_spending_cap(selected);
        const auto change=c.pending_civilian_spending_cap(selected);
        std::cout<<" civilian_spending_cap="<<(limit?std::to_string(*limit):"-")
                 <<" pending_civilian_spending_cap="<<(change?std::to_string(change->second):"-")
                 <<" pending_civilian_spending_date="<<(change?month_opening(change->first):"-")
                 <<" public_program_paid="<<program_receipts(c,selected);
    }
    if(const auto* offer=find_public_offer(game,selected)) {
        const auto& p=offer->project;
        const auto& projects=engine.base().core().state().constructions;
        const auto started=projects.find(p.id);
        std::cout<<" public_build_state="<<public_construction_state(
                       started==projects.end()?nullptr:&started->second)
                 <<" public_build_invoice="<<phaseb::mul_checked(p.work_required,p.cash_price_per_work)
                 <<" public_build_steel="<<phaseb::mul_checked(p.work_required,p.material_per_work)
                 <<" public_build_paid_work="<<(started==projects.end()?0:started->second.paid_work);
    }
    std::cout<<'\n';
}

void help() {
    std::cout<<"Commands: status | step [days] | buy <food units> | save <new path> | help | quit\n"
             <<"A successful buy advances one day; stock and wallet apply at the live daily price.\n";
}

void status(const p0::DailyGame& game) {
    const auto& world=game.world();
    const auto date=world.date();
    const auto& core=world.engine().base().core().core();
    std::cout<<"date="<<std::setfill('0')<<std::setw(4)<<date.year<<'-'
             <<std::setw(2)<<date.month<<'-'<<std::setw(2)<<date.day<<std::setfill(' ')
             <<" population="<<core.people().population()
             <<" treasury="<<core.country_fiscal(country).cash
             <<" food_price="<<core.market(region,"food").price
             <<" producer_food="<<core.stock(producer,region,"food")
             <<" producer_ore="<<core.stock(producer,region,"ore")
             <<" buyer_cash="<<core.cash(buyer)
             <<" buyer_food="<<core.stock(buyer,region,"food")
             <<" native_commit="<<world.engine().commit_id()<<'\n';
}

int command_number(std::string_view value,int minimum,int maximum) {
    int result{};
    const auto end=value.data()+value.size();
    const auto [last,err]=std::from_chars(value.data(),end,result);
    if(err!=std::errc{}||last!=end||result<minimum||result>maximum)
        throw std::invalid_argument(minimum==0?"enter a whole percent from 0 to 100":
            "enter a positive whole number within the command limit");
    return result;
}

// Player tax rates use the same exact integer ppm as the fiscal ledger.
int income_tax_percent_ppm(std::string_view value) {
    constexpr auto error="enter an income tax percent from 0 to 100, with up to four decimal places";
    const auto dot=value.find('.');
    const auto whole=value.substr(0,dot);
    const auto fraction=dot==value.npos?std::string_view{}:value.substr(dot+1);
    const auto digits=[](std::string_view part) {
        return std::all_of(part.begin(),part.end(),[](char c){return c>='0'&&c<='9';});
    };
    if(whole.empty()||whole.size()>3||!digits(whole)||
       (dot!=value.npos&&(fraction.empty()||fraction.size()>4||!digits(fraction))))
        throw std::invalid_argument(error);
    int ppm=0;
    for(char c:whole)ppm=ppm*10+(c-'0');
    ppm*=10'000;
    int place=1'000;
    for(char c:fraction) {
        ppm+=(c-'0')*place;
        place/=10;
    }
    if(ppm>1'000'000)throw std::invalid_argument(error);
    return ppm;
}

std::string_view trim(std::string_view value) {
    const auto first=value.find_first_not_of(" \t\r");
    if(first==std::string_view::npos)return {};
    return value.substr(first,value.find_last_not_of(" \t\r")-first+1);
}

// A hard link publishes the complete checkpoint in one no-replace operation.
// On a filesystem without hard-link support, fail safely instead of replacing
// a path or leaving a partial destination. The native codec owns the bytes.
template<class WriteVerified>
void publish_new_checkpoint(const fs::path& destination,WriteVerified write_verified) {
    if(destination.empty()||fs::exists(fs::symlink_status(destination)))
        throw std::invalid_argument("refusing to overwrite an existing save (or empty path)");
    auto stage=destination;
    stage+=".vic25-saving";
    if(!fs::create_directory(stage))throw std::runtime_error("save staging path already exists");
    const auto pending=stage/"checkpoint";
    const auto cleanup=[&]() {
        std::error_code ignored;
        auto unfinished=pending;
        unfinished+=".uncommitted";
        fs::remove(unfinished,ignored);
        fs::remove(pending,ignored);
        fs::remove(stage,ignored);
    };
    try {
        write_verified(pending);
        fs::create_hard_link(pending,destination);
    }catch(...) {
        cleanup();
        throw;
    }
    cleanup();
}

void save_new(const daily::World& world,const fs::path& destination) {
    publish_new_checkpoint(destination,[&](const fs::path& pending) {
        daily::SnapshotCodec::save(world,pending);
        if(daily::SnapshotCodec::encode(daily::SnapshotCodec::load(pending))!=
           daily::SnapshotCodec::encode(world))
            throw std::runtime_error("save verification failed before publication");
    });
}

void save_history(const daily::World& world,std::string_view selected,const fs::path& destination,
                  const history_play::ScenarioSettings& works={}) {
    if(selected.empty()&&!works.freight&&works.food_owners.empty()&&works.job_markets.empty()) {
        save_new(world,destination);
        return;
    }
    publish_new_checkpoint(destination,[&](const fs::path& pending) {
        const auto bytes=history_play::encode(world,selected,works);
        std::ofstream out(pending,std::ios::binary|std::ios::trunc);
        out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        out.close();
        if(!out)throw std::runtime_error("historical checkpoint write failed");
        const auto check=history_play::load(pending);
        if(check.selected!=selected||check.works!=works||
           daily::SnapshotCodec::encode(check.world)!=daily::SnapshotCodec::encode(world))
            throw std::runtime_error("historical checkpoint verification failed before publication");
    });
}

phasegh::World::Plan tariff_order(const p0::DailyGame& game,const std::string& tag,
        std::string good,int percent,std::string_view command_prefix) {
    const auto ppm=percent*10'000;
    const auto key=std::string(command_prefix)+std::to_string(game.world().day_index());
    phasegh::World::Plan order;
    order[0].push_back([tag,good=std::move(good),ppm,key](phasegh::Stage& stage){
        stage.adopt_tariff_daily(key,tag,good,ppm,
            stage.phase_c().executive_head(tag));
    });
    return order;
}

void set_trial_tariff(p0::DailyGame& game,const std::string& tag,int percent) {
    game.advance_day(tariff_order(game,tag,trial_good,percent,"TRIAL-TARIFF:"));
}

void propose_direct_income_tax(p0::DailyGame& game,const std::string& tag,int ppm) {
    phasegh::World::Plan order;
    order[9].push_back([tag,ppm](phasegh::Stage& stage){
        auto& c=stage.phase_c();
        // This command is for a direct executive government. Never invent a
        // parliamentary vote; the same native authority and limits apply.
        c.propose_tax_law(tag,c.executive_head(tag),{},ppm);
    });
    game.advance_day(order);
}

void propose_trial_spending_cap(p0::DailyGame& game,const std::string& tag,phasec::Money cap) {
    if(!budget_world(game.world()))
        throw std::invalid_argument("this trial has no public spending order");
    phasegh::World::Plan order;
    order[9].push_back([tag,cap](phasegh::Stage& stage){
        auto& c=stage.phase_c();
        c.propose_civilian_spending_cap(tag,c.executive_head(tag),cap);
    });
    game.advance_day(order);
}

daily::World load_panel_checkpoint(const fs::path& resume) {
    if(!fs::is_regular_file(resume)||fs::file_size(resume)>850'000'000)
        throw std::invalid_argument("resume must use a regular file within the native save limit");
    return daily::SnapshotCodec::load(resume);
}

daily::World open_trial(const std::string& tag,const std::optional<fs::path>& resume,bool budget=false) {
    auto world=resume?load_panel_checkpoint(*resume):trial_world(tag,budget);
    verify_trial(world,tag,budget);
    return world;
}

daily::World open_industry(const std::optional<fs::path>& resume) {
    auto world=resume?load_panel_checkpoint(*resume):tutorial_world(true);
    const auto& base=world.engine().base();
    const auto& industry=base.core();
    const auto& core=industry.core();
    if(world.migration_origin()!=industry_origin||base.spatial().dataset_hash!=industry_origin||
       !core.has_country_treasury(country)||!core.has_actor(works)||
       core.country_treasury(country)==works||
       !industry.state().recipes.contains(mill_recipe)||
       industry.state().recipes.at(mill_recipe).site!=mill_site||
       !core.facilities().contains(mill_site)||core.facility(mill_site).owner!=producer||
       core.facility(mill_site).region!=region)
        throw std::invalid_argument("checkpoint does not belong to the industry trial");
    return world;
}

std::string json_string(std::string_view value) {
    std::string result="\"";
    constexpr auto hex="0123456789abcdef";
    for(unsigned char ch:value) {
        if(ch=='"'||ch=='\\') {result+='\\';result+=static_cast<char>(ch);}
        else if(ch<32) {
            result+="\\u00";result+=hex[ch>>4];result+=hex[ch&15];
        } else result+=static_cast<char>(ch);
    }
    return result+'"';
}

// This fixture exercises one actual electoral and statutory chain. It
// intentionally does not change the authority of the trade/budget trials.
constexpr auto law_trial="law-v1";
constexpr auto law_origin="panel:law-v1:A";
constexpr auto education_trial="education-v1";
constexpr auto education_origin="panel:education-v1:A";
constexpr auto education_remote_origin="panel:education-v1:remote:A";
constexpr auto education_school="EDU-SCHOOL";
constexpr auto education_home="EDU-DISTRICT";
constexpr auto education_compare="EDU-COMPARISON";
constexpr auto education_bill="LAW-SCHOOL-BILL";
constexpr auto law_region="LAW-DISTRICT";
constexpr auto campaign_scenario="campaign-v1";
constexpr auto legacy_campaign_origin="panel:campaign-v1";
constexpr auto campaign_procurement_origin="panel:campaign-procurement-v2";
constexpr auto campaign_ore_inventory_origin="panel:campaign-ore-inventory-v3";
constexpr auto campaign_timber_balance_origin="panel:campaign-timber-v4";
constexpr auto campaign_elected_budget_origin="panel:campaign-elected-budget-v5";
constexpr auto campaign_ore_tariff_origin="panel:campaign-ore-tariff-v6";
constexpr auto campaign_ore_pact_origin="panel:campaign-ore-pact-v7";
constexpr auto campaign_ore_pact="CAMPAIGN-ORE-EXEMPTION";
constexpr auto campaign_ore_pact_clause="CAMPAIGN-B-ORE-DUTY-EXEMPTION";
bool is_ore_pact_campaign(const daily::World& world) {
    return world.migration_origin()==campaign_ore_pact_origin;
}
bool is_ore_tariff_campaign(const daily::World& world) {
    return world.migration_origin()==campaign_ore_tariff_origin||is_ore_pact_campaign(world);
}
bool campaign_can_decree_foreign_policy(const phasegh::World& engine,
                                       const std::string& country) {
    const auto& core=engine.base().core().core();
    const auto& protection=engine.diplomacy().protectorates;
    return !core.executive_head(country).empty()&&
        std::none_of(protection.begin(),protection.end(),[&](const auto& entry) {
            const auto& link=entry.second;
            return link.active&&link.dependent==country&&link.exclusive_foreign_policy;
        });
}
constexpr phasec::Money campaign_public_program_limit=2;
bool is_elected_budget_campaign(const daily::World& world) {
    return world.migration_origin()==campaign_elected_budget_origin||
           is_ore_tariff_campaign(world);
}
constexpr phasec::Money campaign_balanced_wood_price=4;
constexpr Quantity campaign_balanced_regrowth=8;
constexpr phaseb::Id campaign_workshop_worker=210;
bool is_balanced_timber(const daily::World& world) {
    return world.migration_origin()==campaign_timber_balance_origin||is_elected_budget_campaign(world);
}
constexpr auto legacy_supply_recovery_origin="panel:campaign-supply-v1";
constexpr auto supply_recovery_origin="panel:campaign-supply-tariff-v2";
bool can_order_campaign_ore_tariff(const daily::World& world) {
    return is_ore_tariff_campaign(world)||world.migration_origin()==supply_recovery_origin;
}
constexpr auto steel_chain_origin="panel:campaign-steel-v1";
constexpr auto steel_coal_owner="CAMPAIGN-COAL-OWNER";
constexpr auto steel_coal_site="CAMPAIGN-COAL-MINE";
constexpr auto steel_coal_source="CAMPAIGN-COAL-SEAM";
constexpr auto steel_mill_site="CAMPAIGN-STEEL-MILL";
constexpr auto steel_mill_method="CAMPAIGN-STEEL-METHOD";
constexpr phasec::Money steel_coal_price=4;
constexpr phaseb::Id steel_coal_worker=207,steel_mill_worker=208;
constexpr auto campaign_region_b="CAMPAIGN-PEER-DISTRICT";
constexpr auto campaign_chamber_b="CAMPAIGN-PEER-ASSEMBLY";
constexpr auto campaign_employer_b="CAMPAIGN-PEER-EMPLOYER";
constexpr auto campaign_program_a="CAMPAIGN-A-PROVIDER";
constexpr auto campaign_program_b="CAMPAIGN-B-PROVIDER";
constexpr auto campaign_seller="CAMPAIGN-ORE-SELLER";
constexpr auto campaign_buyer="CAMPAIGN-ORE-BUYER";
constexpr auto campaign_carrier="CAMPAIGN-CARRIER";
constexpr auto campaign_route="CAMPAIGN-ORE-ROUTE";
constexpr auto campaign_edge="CAMPAIGN-RAIL";
constexpr auto recovery_edge="CAMPAIGN-RELIEF-ROAD";
constexpr auto recovery_carrier="CAMPAIGN-ROAD-CARRIER";
constexpr phaseb::Id recovery_artisan=205;
constexpr phaseb::Id campaign_worker_b=201;
constexpr phaseb::Id campaign_factory_worker=202;
constexpr auto campaign_smelter="CAMPAIGN-IRON-SITE";
constexpr auto campaign_iron_method="CAMPAIGN-IRON-METHOD";
constexpr auto campaign_wood_seller="CAMPAIGN-WOOD-SELLER";
constexpr auto campaign_tool_buyer="CAMPAIGN-FITTINGS-WORKSHOP";
constexpr auto campaign_tool_buyer_site="CAMPAIGN-FITTINGS-SITE";
constexpr auto campaign_tool_buyer_recipe="CAMPAIGN-FITTINGS-METHOD";
constexpr auto campaign_fittings="wooden_fittings";
constexpr auto campaign_logger_site="CAMPAIGN-LOGGER-SITE";
constexpr auto campaign_forest="CAMPAIGN-FOREST";
constexpr auto campaign_mill_site="CAMPAIGN-SAWMILL";
constexpr auto campaign_mill_method="CAMPAIGN-SAWING";
constexpr phaseb::Id campaign_logger_worker=203,campaign_mill_worker=204;
constexpr phaseb::Id recovery_smelter_worker=206;
constexpr auto campaign_boards="sawn_boards";
constexpr auto campaign_board_vendor="CAMPAIGN-BOARD-VENDOR";
constexpr phasec::Money campaign_board_price=20;


bool has_campaign_supply(const daily::World& world) {
    const auto& d=world.engine().base().core();
    const auto& c=d.core();
    if(!c.has_actor(campaign_wood_seller)&&
       !c.facilities().contains(campaign_smelter)&&
       !d.state().recipes.contains(campaign_iron_method))return false;
    const auto facility=c.facilities().find(campaign_smelter);
    const auto recipe=d.state().recipes.find(campaign_iron_method);
    if(!c.has_actor(campaign_wood_seller)||facility==c.facilities().end()||
       facility->second.owner!=campaign_buyer||facility->second.region!=law_region||
       recipe==d.state().recipes.end()||recipe->second.site!=campaign_smelter)
        throw std::invalid_argument("checkpoint has an incomplete campaign supply chain");
    return true;
}

bool has_campaign_workshop(const daily::World& world) {
    const auto& domain=world.engine().base().core();
    const auto& core=domain.core();
    const bool buyer=core.has_actor(campaign_tool_buyer);
    const auto site=core.facilities().find(campaign_tool_buyer_site);
    const auto recipe=domain.state().recipes.find(campaign_tool_buyer_recipe);
    if(!buyer&&site==core.facilities().end()&&recipe==domain.state().recipes.end())return false;
    const auto exactly=[](const phased::Input& input,const char* good) {
        return input.good==good&&input.per_unit==1;
    };
    if(!buyer||site==core.facilities().end()||site->second.owner!=campaign_tool_buyer||
       site->second.region!=law_region||recipe==domain.state().recipes.end()||
       !has_campaign_supply(world))
        throw std::invalid_argument("checkpoint has an incomplete campaign workshop");
    const auto& method=recipe->second;
    if(method.site!=campaign_tool_buyer_site||method.inputs.size()!=2||
       !exactly(method.inputs[0],"tools")||!exactly(method.inputs[1],campaign_boards)||
       method.outputs.size()!=1||!exactly(method.outputs.front(),campaign_fittings)||
       !method.byproducts.empty()||
       !core.has_market(law_region,"tools")||!core.has_market(law_region,campaign_boards)||
       !core.has_market(law_region,campaign_fittings))
        throw std::invalid_argument("checkpoint has a mismatched campaign workshop");
    return true;
}

enum class LegislativeTrial { wage, education, education_remote, campaign, supply_recovery, steel_chain };
bool campaign_trial(LegislativeTrial trial) {
    return trial==LegislativeTrial::campaign||trial==LegislativeTrial::supply_recovery||
           trial==LegislativeTrial::steel_chain;
}
bool is_steel_campaign(const daily::World& world) {
    return world.migration_origin()==steel_chain_origin;
}
bool is_supply_recovery(const daily::World& world) {
    return world.migration_origin()==supply_recovery_origin||
           world.migration_origin()==legacy_supply_recovery_origin;
}
const char* legislative_origin(LegislativeTrial trial) {
    switch(trial) {
        case LegislativeTrial::wage:return law_origin;
        case LegislativeTrial::education:return education_origin;
        case LegislativeTrial::education_remote:return education_remote_origin;
        case LegislativeTrial::campaign:return campaign_ore_pact_origin;
        case LegislativeTrial::supply_recovery:return supply_recovery_origin;
        case LegislativeTrial::steel_chain:return steel_chain_origin;
    }
    throw std::logic_error("unknown legislative trial");
}
std::optional<LegislativeTrial> legislative_trial(std::string_view choice) {
    if(choice=="LAW-A")return LegislativeTrial::wage;
    if(choice=="CAMPAIGN-A")return LegislativeTrial::campaign;
    if(choice=="SUPPLY-A")return LegislativeTrial::supply_recovery;
    if(choice=="STEEL-A")return LegislativeTrial::steel_chain;
    if(choice=="EDU-A")return LegislativeTrial::education;
    if(choice=="EDU-REMOTE-A")return LegislativeTrial::education_remote;
    return std::nullopt;
}
constexpr auto law_chamber="LAW-ASSEMBLY";
constexpr auto law_bill="LAW-WAGE-BILL";
constexpr auto law_domain="trial_wage_floor";
constexpr auto law_choice="statutory-contract-minimum";
constexpr auto law_backers="WAGE-ASSOCIATION";
constexpr auto law_employer="LAW-EMPLOYER";
constexpr std::array<phaseb::Id,2> law_worker_partitions{101,102};
constexpr phaseb::Id law_voter_partition=103;
constexpr phasec::Money opening_contract_wage=31, proposed_floor=62;

constexpr auto campaign_retail_household="campaign-wage-fitting-buyer";
constexpr phasec::Money campaign_fitting_price=90;

phaseb::Id law_slice(const phasec::IntegratedWorld& c,phaseb::Id partition,
            std::string_view region=law_region) {
    for(const auto& [id,slice]:c.people().slices())
        if(slice.key.partition==partition&&
           c.people().demographic(slice.key.demographic).region==region)
            return id;
    throw std::invalid_argument("expected legislative trial cohort is missing");
}

std::string trial_worker_wallet(const phasec::IntegratedWorld& c,phaseb::Id worker) {
    return "HH:"+std::to_string(c.people().slice(worker).key.household);
}

// A separate small economy: yesterday's private earnings can finance
// today's expansion without changing the shared campaign or its saves.
constexpr auto expansion_scenario="expansion-v1";
constexpr auto expansion_origin="panel:expansion-v1:A";
constexpr auto expansion_region="MILL-DISTRICT";
constexpr auto expansion_maker="PRIVATE-MILL";
constexpr auto expansion_builder="PRIVATE-BUILDER";
constexpr auto expansion_site="OPENING-MILL";
constexpr auto expansion_method="GRAIN-MILLING";
constexpr auto expansion_template="OPENING-MILL-TEMPLATE";
constexpr phaseb::Id expansion_recruit=301;

bool is_expansion_world(const daily::World& world) {
    return world.migration_origin()==expansion_origin;
}

daily::World expansion_world() {
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    geo.set_dataset(expansion_origin);
    geo.seed_province(1,expansion_region,"A");
    geo.seed_unit(1,"A",expansion_region);geo.seed_assignment(1,1);
    auto& industry=geo.seed_core();
    auto& c=industry.seed_core();
    c.seed_actor("A",0);
    c.seed_actor(expansion_maker,30);
    c.seed_actor(expansion_builder,1000);
    c.seed_government("A","MILL-HEAD","MILL-PM",5,3);
    c.p1_mark_player_country("A",true);
    c.seed_market(expansion_region,"food",25,25,25);
    c.seed_market(expansion_region,"grain",1,1,1);
    c.seed_market(expansion_region,"steel",1,1,1);
    c.seed_production_facility(expansion_site,expansion_maker,expansion_region,31);
    c.seed_stock(expansion_maker,expansion_region,"grain",31);
    c.seed_stock(expansion_builder,expansion_region,"steel",8);
    auto& pop=c.seed_population();
    const auto economic=pop.economic_profile({expansion_region,"worker","wage","employee",
                                              pop.default_education()});
    const auto demographic=pop.demographic_profile({expansion_region,23700,phaseb::Sex::female,
        "trial-culture","trial-faith","citizen","free",pop.default_health(),
        phaseb::Service::civilian});
    auto add_worker=[&](const std::string& owner,const std::string& family,
                        phasec::Money daily_wage,phaseb::Id partition) {
        const auto home=pop.household_profile({expansion_region,family,"shared",1});
        const auto resident=pop.seed_population(demographic,economic,home,1,partition);
        c.seed_actor("HH:"+std::to_string(home),0);
        if(daily_wage)pop.hire(resident,1,owner,"worker",daily_wage*31,{});
    };
    add_worker(expansion_maker,"mill-worker",10,302);
    add_worker(expansion_maker,"idle-recruit",0,expansion_recruit);
    add_worker(expansion_builder,"contractor-worker",60,303);
    add_worker(expansion_builder,"contractor-helper",10,304);
    // Describe the already operating mill. Normal enterprise AI decides
    // when it can pay for the next one; no work or funds are granted later.
    phased::ConstructionProject original;
    original.id=expansion_template;original.client=expansion_maker;
    original.contractor=expansion_builder;original.region=expansion_region;
    original.target_site=expansion_site;original.material_good="steel";
    original.work_required=original.material_per_work=original.workers_per_work=1;
    original.cash_price_per_work=30;original.target_capacity=31;
    original.accepted_work=original.paid_work=original.capitalized_work=1;
    original.capitalized_value=30;original.commissioned=true;
    industry.seed_construction(original);
    phased::IndustryRecipe recipe;
    recipe.id=expansion_method;recipe.site=expansion_site;
    recipe.inputs={{"grain",1}};recipe.outputs={{"food",1}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    industry.seed_recipe(recipe);
    return daily::World::adopt(std::move(engine),54,expansion_origin);
}

daily::World open_expansion(const std::optional<fs::path>& resume) {
    auto world=resume?load_panel_checkpoint(*resume):expansion_world();
    const auto& base=world.engine().base();
    const auto& industry=base.core();
    const auto& c=industry.core();
    if(!is_expansion_world(world)||base.spatial().dataset_hash!=expansion_origin||
       !c.has_country_treasury("A")||!c.has_actor(expansion_maker)||
       !c.has_actor(expansion_builder)||!c.facilities().contains(expansion_site)||
       c.facility(expansion_site).owner!=expansion_maker||
       c.facility(expansion_site).region!=expansion_region||
       !industry.state().constructions.contains(expansion_template)||
       !industry.state().recipes.contains(expansion_method)||
       industry.state().recipes.at(expansion_method).site!=expansion_site||
       !c.has_actor(trial_worker_wallet(c,law_slice(c,expansion_recruit,expansion_region))))
        throw std::invalid_argument("checkpoint does not belong to the private expansion trial");
    return world;
}

p0::Policies expansion_policies() {
    p0::Policies p;
    p.daily_food_units_per_person=3;
    p.monthly_clothing_units_per_person=0;
    p.allow_endogenous_input_procurement=false;
    p.allow_endogenous_investment_credit=false;
    p.allow_collateralized_enterprise_credit=false;
    return p;
}

void expansion_status(std::ostringstream& out,const daily::World& world) {
    const auto& industry=world.engine().base().core();
    const auto& c=industry.core();
    const auto& domain=industry.state();
    phasec::Money paid=0;
    Quantity capacity=0,batches=0;
    for(const auto& [id,project]:domain.constructions) {
        if(id==expansion_template||project.client!=expansion_maker||
           project.region!=expansion_region)continue;
        paid=phaseb::add_checked(paid,project.capitalized_value);
        if(!project.commissioned)continue;
        capacity=phaseb::add_checked(capacity,c.facility(project.target_site).capacity);
        for(const auto& run:domain.actual_production_runs)
            if(domain.recipes.at(run.recipe).site==project.target_site)
                batches=phaseb::add_checked(batches,run.batches);
    }
    const auto worker=law_slice(c,expansion_recruit,expansion_region);
    const auto* job=c.people().job(worker);
    out<<",\"scenario\":"<<json_string(expansion_scenario)
       <<",\"private_expansion\":{\"maker_cash\":"<<c.cash(expansion_maker)
       <<",\"sales_receipts\":"<<c.firm_finance(expansion_maker).receipts
       <<",\"builder_cash\":"<<c.cash(expansion_builder)
       <<",\"builder_steel\":"<<c.stock(expansion_builder,expansion_region,"steel")
       <<",\"paid_construction\":"<<paid
       <<",\"commissioned_capacity\":"<<capacity
       <<",\"new_worker_cash\":"<<c.cash(trial_worker_wallet(c,worker))
       <<",\"new_worker_employed\":"<<(job&&job->employer==expansion_maker?"true":"false")
       <<",\"expansion_batches\":"<<batches
       <<",\"food_stock\":"<<c.stock(expansion_maker,expansion_region,"food")<<"}}";
}

// The two markets deliberately do not share goods, payroll or transport.
// Only household contract pay differs; both use the same native basket.
bool economy_world(const daily::World& w) {
    return w.migration_origin()==economy::origin;
}
bool national_world(const daily::World& w) {
    return w.migration_origin()==aggregate::origin&&w.engine().base().core().core().national_economy().has_value();
}
daily::World open_economy(const std::optional<fs::path>& resume,bool detailed) {
    auto w=resume?load_panel_checkpoint(*resume):detailed?economy::start():aggregate::start();
    if(!detailed&&national_world(w)&&w.engine().base().spatial().dataset_hash==aggregate::origin)return w;
    const auto& base=w.engine().base();
    const auto& c=base.core().core();
    if(!economy_world(w)||base.spatial().dataset_hash!=economy::origin||
       !c.has_country_treasury("A")||!c.has_actor("SAVINGS")||!c.has_actor("CIVIL"))
        throw std::invalid_argument("expected integrated economy checkpoint");
    for(const auto* site:economy::outputs)
        if(!c.facilities().contains(site)||!c.has_market(economy::district,site))
            throw std::invalid_argument("missing industrial market or site");
    return w;
}
std::string day_label(std::int64_t day);

const phasec::P2Bill* society_bill(const phasec::IntegratedWorld& c,const std::string& domain){
    const phasec::P2Bill* latest=nullptr;
    for(const auto& [id,bill]:c.p2_bills()){
        if(id.starts_with("A:society:")&&bill.country=="A"&&bill.proposed_base.domain==domain&&
           (!latest||bill.introduced_day>latest->introduced_day))latest=&bill;
    }
    return latest;
}
std::string society_restriction(const phasec::IntegratedWorld& c,const phased::DomainState& state,
                                 const phasec::SocialStatute& law,std::int64_t today){
    const std::string choice=law.choice;
    if(c.p2_selected_law("A",law.domain)==choice)return "current";
    if(law.study&&state.level("A",law.study)!=phased::KnowledgeLevel::usable)return law.study;
    const auto slavery=c.p2_selected_law("A","slavery").value_or("");
    if((choice=="multicultural"&&slavery!="slavery_banned")||
       (choice=="cultural_exclusion"&&slavery!="slavery_banned"&&
        slavery!="debt_slavery"&&slavery!="colonial_slavery"))return "slavery";
    if(choice=="subjecthood"){
        const auto system=c.p1_constitution("A").governance;
        using G=phasec::P1GovernancePrinciple;
        if(system!=G::monarchy&&system!=G::theocracy&&system!=G::chiefdom&&system!=G::colonial_administration)
            return "government";
    }
    const auto& conflicts=phasec::politics::catalogue().disallowed;
    for(const auto& [id,other]:c.p2_laws()){
        if(other.country!="A"||!c.p2_is_active_base(id)||other.domain==law.domain)continue;
        const auto active=phasec::politics::bare_law(other.base_choice);
        if((conflicts.contains(active)&&conflicts.at(active).contains(choice))||
           (conflicts.contains(choice)&&conflicts.at(choice).contains(active)))return active;
    }
    for(const auto& [id,bill]:c.p2_bills()){
        if(bill.country!="A"||bill.proposed_base.domain!=law.domain||
           bill.status!=phasec::P2BillStatus::rejected||
           phasec::politics::bare_law(bill.proposed_base.base_choice)!=choice)continue;
        const auto process=c.p2_enactments().find(id);
        if(process!=c.p2_enactments().end()&&process->second.last_review_day+730>today)
            return "retry:"+day_label(process->second.last_review_day+730);
    }
    return {};
}
void society_law_status(std::ostringstream& out,const phasec::IntegratedWorld& c,const daily::World& w){
    using phasec::P2BillStatus;
    out<<R"(,"social_laws":{)";
    bool comma=false;
    for(const std::string domain:{"citizenship","church_and_state","migration"}){
        if(comma)out<<',';
        comma=true;
        out<<json_string(domain)<<R"(:{"current":)"<<json_string(c.p2_selected_law("A",domain).value_or(""))
           <<R"(,"options":{)";
        bool first=true;
        for(const auto& law:phasec::social_statutes)if(domain==law.domain){
            if(!first)out<<',';
            first=false;
            out<<json_string(law.choice)<<':'<<json_string(society_restriction(
                c,w.engine().base().core().state(),law,w.day_index()));
        }
        out<<'}';
        const auto* bill=society_bill(c,domain);
        if(bill){
            const auto& review=c.p2_enactments().at(bill->id);
            const auto phase=bill->status==P2BillStatus::submitted?(review.ready?"ready":"submitted"):
                bill->status==P2BillStatus::approved?"approved":
                bill->status==P2BillStatus::promulgated?"promulgated":
                bill->status==P2BillStatus::effective?"effective":"rejected";
            out<<R"(,"phase":)"<<json_string(phase)
               <<R"(,"proposal":)"<<json_string(phasec::politics::bare_law(bill->proposed_base.base_choice))
               <<R"(,"stage":)"<<int(review.phase)<<R"(,"setbacks":)"<<review.setbacks
               <<R"(,"next_review":)"<<(review.next_review_day<0?"null":json_string(day_label(review.next_review_day)))
               <<R"(,"effective_date":)"<<(bill->effective_day<0?"null":json_string(day_label(bill->effective_day)));
        }else out<<R"(,"phase":"available")";
        out<<'}';
    }
    out<<'}';
}
void write_society(std::ostringstream& out,const phasec::IntegratedWorld& c,const aggregate::Nation& n){
    namespace ag=aggregate;
    const auto& b=c.people();
    out<<R"(,"society":[)";
    bool comma=false;
    for(int k=0;k<2;++k){
        const auto& r=n.states[k];
        const auto education=ag::ratio(r.education,std::max<ag::Q>(1,r.persons(b,ag::dependents)/2));
        const auto health=ag::ratio(r.health,n.population(b,k));
        for(const auto& p:r.pop)if(p.id){
            const int i=p.site;
            const auto& row=b.slice(p.id);
            const auto& dem=b.demographic(row.key.demographic);
            const auto& ed=b.education(b.economic(row.key.economic).education);
            const auto rights=c.p2_social_rights("A",p.id);
            const auto opinion=c.p3_attitudes().find(p.id);
            const auto radical=opinion==c.p3_attitudes().end()?0:opinion->second.radical_ppm;
            const auto loyal=opinion==c.p3_attitudes().end()?0:opinion->second.loyal_ppm;
            const std::array jobs{"농민","농민","농민","노동자","노동자","노동자","노동자",
                "노동자","노동자","노동자","노동자","기술자","노동자","사무원","관료",
                "공공 교육직","의료직","병사","자급농","구직자","자본가","부양인구"};
            auto profession=ag::factory(i)&&p.role?(p.role==1?"기계공":"기술자"):
                i==ag::owners&&p.role?"귀족":jobs[i];
            const char* layer=i==ag::owners?"상층":i==ag::dependents?"부양":
                (i<=ag::plantation||i==ag::generator||p.role==2||(i>=ag::trade&&i<=ag::hospital))?"중층":"하층";
            if(comma)out<<',';
            comma=true;
            out<<R"({"region":)"<<json_string(ag::regions[k])<<R"(,"site":)"<<json_string(ag::names[i])
               <<R"(,"profession":)"<<json_string(profession)<<R"(,"stratum":)"<<json_string(layer)
               <<R"(,"culture":)"<<json_string(dem.culture=="valley"?"내륙":dem.culture=="coastal"?"해안":dem.culture)
               <<R"(,"religion":)"<<json_string(dem.religion=="local"?"강 신앙":dem.religion=="tide"?"바다 신앙":
                   dem.religion=="atheist"?"무신론":dem.religion)
               <<R"(,"people":)"<<row.count<<R"(,"employed":)"<<b.employed(p.id)
               <<R"(,"unemployed":)"<<b.unemployed_in_slice(p.id)<<R"(,"dependents":)"<<(i==ag::dependents?row.count:0)
               <<R"(,"income":)"<<p.income<<R"(,"standard":)"<<p.standard<<R"(,"literacy":)"<<int(ed.literacy)
               <<R"(,"skill":)"<<int(ed.occupational_skill)<<R"(,"score":)"<<rights.score
               <<R"(,"primary":)"<<rights.primary<<R"(,"state_faith":)"<<rights.state_faith
               <<R"(,"assimilate":)"<<rights.assimilate<<R"(,"convert":)"<<rights.convert
               <<R"(,"spent":)"<<p.spent<<R"(,"needs":)"<<p.needs
               <<R"(,"standard_change":)"<<(p.standard-p.previous_standard)
               <<R"(,"homeland":)"<<rights.homeland<<R"(,"voting":)"<<c.p2_citizenship_vote_allowed("A",p.id)
               <<R"(,"government":)"<<rights.government<<R"(,"wage_pct":)"<<rights.wage_ppm/10000
               <<R"(,"radical":)"<<radical/10000.0<<R"(,"loyal":)"<<loyal/10000.0
               <<R"(,"education":)"<<education<<R"(,"health":)"<<health
               <<R"(,"births":)"<<r.births<<R"(,"deaths":)"<<r.deaths
               <<R"(,"incoming":)"<<r.incoming<<R"(,"outgoing":)"<<r.outgoing
               <<R"(,"assimilated":)"<<r.assimilated<<R"(,"converted":)"<<r.converted<<'}';
        }
    }
    out<<']';
}
void national_status(std::ostringstream& out,const phasec::IntegratedWorld& c,const daily::World& w) {
    namespace ag=aggregate;
    const auto& n=c.national_economy().value();
    const auto& b=c.people();
    const auto& x=n.flow;
    const auto level=c.country_wage_tax_level("A").value_or(phasec::WageTaxLevel::medium);
    const auto taxation=c.p2_selected_law("A","taxation").value_or("");
    out<<R"(,"scenario":)"<<json_string(ag::scenario)
       <<R"(,"income_tax_ppm":)"<<c.income_tax_ppm("A")
       <<R"(,"pending_income_tax_ppm":null,"income_tax_level":)"<<json_string(
           phasec::wage_tax_level_names.at(static_cast<std::size_t>(level)))
       <<R"(,"government_wage_level":)"<<json_string(phasec::government_wage_level_names.at(
           static_cast<std::size_t>(c.country_government_wage_level("A"))))
       <<R"(,"wage_tax_rates_ppm":{)";
    for(std::size_t i=0;i<5;++i){
        if(i)out<<',';
        out<<json_string(phasec::wage_tax_level_names[i])<<':'
           <<phasec::canonical_wage_tax_ppm(taxation,static_cast<phasec::WageTaxLevel>(i)).value_or(0);
    }
    out<<'}';
    const auto goods=c.p1_consumption_tax_choices("A");
            if(!goods.empty()) {
                out<<",\"consumption_tax\":{\"rate_ppm\":"<<c.p1_consumption_tax_rate("A")
                   <<",\"authority_available\":"<<c.p1_authority_budget("A").available
                   <<",\"goods\":[";
                bool comma_good=false;
                for(const auto& [good,option]:goods) {
                    if(comma_good)out<<',';
                    comma_good=true;
                    out<<"{\"good\":"<<json_string(good)<<",\"cost\":"<<option.cost
                       <<",\"active\":"<<(option.active?"true":"false")
                       <<",\"can_add\":"<<(option.can_add?"true":"false")<<'}';
                }

                out<<"]}";
            }
    out<<R"(,"national":{"law":)"<<json_string(c.p2_selected_law("A","economic_system").value_or(""))
       <<R"(,"population":)"<<b.population()<<R"(,"employed":)"<<b.labor().employed
       <<R"(,"unemployed":)"<<n.jobless(b,0)+n.jobless(b,1)
       <<R"(,"administration":)"<<c.p1_bureaucracy("A").office_output
       <<R"(,"defaulted":)"<<(n.defaulted?"true":"false")
       <<R"(,"gold_reference":)"<<(n.observations?ag::policy::gold_reference(n.average_added()):0)
       <<R"(,"average_added":)"<<n.average_added()
       <<R"(,"acquisitions":)"<<n.acquisitions<<R"(,"foreign":)"<<n.foreign
       <<R"(,"partner_index":)"<<n.partner_index
       <<R"(,"pool":)"<<n.pool<<R"(,"liquidity":)"<<n.liquidity<<R"(,"domestic":)"<<n.domestic
       <<R"(,"external":)"<<n.external<<R"(,"rate":)"<<n.rate<<R"(,"coupon":)"<<n.coupon
       <<R"(,"due":)"<<n.due<<R"(,"limit":)"<<n.limit<<R"(,"crisis":)"<<n.crisis
       <<R"(,"days":)"<<n.days<<R"(,"defaults":)"<<n.defaults<<R"(,"failed":)"<<n.failed
       <<R"(,"founded":)"<<n.founded<<R"(,"completed":)"<<n.completed<<R"(,"public_done":)"<<n.public_done
       <<R"(,"capacity":)"<<n.capacity<<R"(,"share":)"<<n.share<<R"(,"private_paid":)"<<n.private_paid
       <<R"(,"births":)"<<n.births<<R"(,"deaths":)"<<n.deaths<<R"(,"migrated":)"<<n.migrated
       <<R"(,"innovation":)"<<n.innovation<<R"(,"study":)"<<n.study<<R"(,"savings":)"<<n.savings
       <<R"(,"credit_losses":)"<<n.credit_losses<<R"(,"duty":)"<<n.duty<<R"(,"military":)"<<n.military
       <<R"(,"subsidy":)"<<n.subsidy<<R"(,"value_added":)"<<n.value_added<<R"(,"transport_income":)"<<n.transport_income
       <<R"(,"priority":)"<<n.priority<<R"(,"location":)"<<n.location<<R"(,"focus":)"<<n.focus
       <<R"(,"blockaded":)"<<n.blockaded<<R"(,"mechanized":)"<<n.mechanized<<R"(,"prospecting":)"<<n.prospecting
       <<R"(,"fiscal":{"income":)"<<x.receipts()<<R"(,"expenses":)"<<x.expenses()
       <<R"(,"wages_tax":)"<<x.wages_tax<<R"(,"dividend_tax":)"<<x.dividend_tax<<R"(,"consumption":)"<<x.consumption
       <<R"(,"poll":)"<<x.poll<<R"(,"land":)"<<x.land<<R"(,"tariff":)"<<x.tariff
       <<R"(,"dividends":)"<<x.dividends<<R"(,"civil":)"<<x.civil<<R"(,"army":)"<<x.army
       <<R"(,"welfare":)"<<x.welfare<<R"(,"procurement":)"<<x.procurement<<R"(,"construction_paid":)"<<x.construction_paid
       <<R"(,"interest":)"<<x.interest<<R"(,"subsidies":)"<<x.subsidies<<R"(,"raised":)"<<x.raised
       <<R"(,"redeemed":)"<<x.redeemed<<R"(,"unfunded":)"<<x.unfunded<<'}';
    ag::InvestmentReview review{};
    auto forecast=n;
    const auto rules=phasegh::domestic_rules(c,n,w.engine().base().core().state(),false);
    ag::choose(forecast,rules,b,&review);
    write_society(out,c,n);
    society_law_status(out,c,w);
    out<<R"(,"trend":[)";
    for(ag::Q d=n.observations;d>0;--d){
        const auto& h=n.recent(d-1);
        if(d<n.observations)out<<',';
        out<<R"({"day":)"<<n.days-d+1<<R"(,"output":)"<<h.output
           <<R"(,"consumption":)"<<h.consumption<<R"(,"population":)"<<h.population
           <<R"(,"workforce":)"<<h.workforce<<R"(,"jobless":)"<<h.jobless
           <<R"(,"investment":)"<<h.investment<<R"(,"imports":)"<<h.imports
           <<R"(,"exports":)"<<h.exports<<R"(,"added":)"<<h.added<<'}';
    }
    out<<']';
    auto project=[&](const char* name,const ag::Project& p){
        out<<','<<json_string(name)<<R"(:{"region":)"<<json_string(ag::regions[p.region])
           <<R"(,"company":)"<<json_string(ag::firm_names[p.firm])
           <<R"(,"kind":)"<<json_string(p.site<0?"none":p.site==ag::railway?"railway":p.site==ag::road?"road":
              p.site==ag::shipping?"shipping":p.site==ag::port?"port":ag::names.at(p.site))
           <<R"(,"work":)"<<p.progress<<R"(,"total":)"<<ag::work_required<<'}';
    };
    project("investment",n.investment);project("public",n.public_work);
    auto route=[&](const char* name,const ag::Route& t){
        out<<','<<json_string(name)<<R"(:{"distance":)"<<t.distance
       <<R"(,"capacity":)"<<t.capacity<<R"(,"wanted":)"<<t.wanted<<R"(,"used":)"<<t.used
       <<R"(,"freight":)"<<t.freight<<R"(,"cut":)"<<t.cut<<'}';
    };
    route("inland",n.inland);route("sea",n.sea);
    const auto quotes=[&](const auto& market) {
        out<<R"(,"market":{)";
        for(int i=0;i<ag::goods;++i){
            if(i)out<<',';
            const auto& q=market[i];
            out<<json_string(ag::labels[i])<<R"(:{"base":)"<<ag::base[i]
       <<R"(,"price":)"<<q.price<<R"(,"buy":)"<<q.buy<<R"(,"sell":)"<<q.sell
       <<R"(,"taken":)"<<q.taken<<R"(,"sold":)"<<q.sold<<R"(,"fill":)"<<q.fill
       <<R"(,"imports":)"<<q.imports<<R"(,"exports":)"<<q.exports<<'}';
        }
        out<<'}';
    };
    quotes(n.market);
    out<<R"(,"firms":{)";
    for(int i=0;i<ag::companies;++i){
        if(i)out<<',';
        const auto& f=n.firms[i];
        out<<json_string(ag::firm_names[i])<<R"(:{"active":)"<<(f.active?"true":"false")
           <<R"(,"parent":)"<<json_string(f.parent<0?"":ag::firm_names[f.parent])
       <<R"(,"generation":)"<<f.generation<<R"(,"public_pct":)"<<f.public_pct<<R"(,"parent_pct":)"<<f.parent_pct
       <<R"(,"worker_pct":)"<<f.worker_pct<<R"(,"cash":)"<<f.cash<<R"(,"debt":)"<<f.debt
       <<R"(,"revenue":)"<<f.revenue<<R"(,"cost":)"<<f.cost<<R"(,"profit":)"<<f.profit
       <<R"(,"interest":)"<<f.interest<<R"(,"dividend":)"<<f.dividend<<R"(,"distress":)"<<f.distress
       <<R"(,"limit":)"<<f.limit
           <<R"(,"shares":{)";
        for(int g=0;g<ag::goods;++g){
            if(g)out<<',';
            out<<json_string(ag::labels[g])<<':'<<n.concentration(i,g);
        }
        out<<"}}";
    }
    out<<R"(},"regions":{)";
    for(int k=0;k<2;++k){
        if(k)out<<',';
        const auto& r=n.states[k];
        out<<json_string(ag::regions[k])<<R"(:{"population":)"<<n.population(b,k)
           <<R"(,"unemployed":)"<<n.jobless(b,k)<<R"(,"used":)"<<r.used()
       <<R"(,"arable":)"<<r.arable<<R"(,"timber":)"<<r.timber<<R"(,"iron":)"<<r.iron
       <<R"(,"petroleum":)"<<r.petroleum<<R"(,"fishing":)"<<r.fishing<<R"(,"survey":)"<<r.survey
       <<R"(,"rail":)"<<r.rail<<R"(,"roads":)"<<r.roads<<R"(,"ports":)"<<r.ports
       <<R"(,"ships":)"<<r.ships<<R"(,"access":)"<<r.access<<R"(,"collection":)"<<r.collection
       <<R"(,"civil":)"<<r.civil<<R"(,"education":)"<<r.education<<R"(,"health":)"<<r.health
       <<R"(,"relief":)"<<r.relief<<R"(,"vacant":)"<<r.vacant<<R"(,"attraction":)"<<r.attraction;
        quotes(r.market);
        out<<R"(,"groups":{)";
        for(int i=0;i<ag::groups;++i){
            ag::Q count=0,wealth=0,cash=0,income=0,spent=0,needs=0,literacy=0,skill=0,radical=0;
            std::string culture,religion;
            for(const auto& p:r.pop)if(p.id&&p.site==i){
                const auto& row=b.slice(p.id);
                const auto& dem=b.demographic(row.key.demographic);
                const auto& ed=b.education(b.economic(row.key.economic).education);
                if(!count){culture=dem.culture;religion=dem.religion;}
                if(culture!=dem.culture)culture="mixed";
                if(religion!=dem.religion)religion="mixed";
                count+=row.count;wealth+=row.count*p.standard;cash+=p.cash;income+=p.income;spent+=p.spent;needs+=p.needs;
                literacy+=ed.literacy*row.count;skill+=ed.occupational_skill*row.count;
                if(c.p3_attitudes().contains(p.id))radical+=c.p3_attitudes().at(p.id).radical_ppm*row.count;
            }
            const auto divisor=std::max<ag::Q>(1,count);
            if(i)out<<',';
            out<<json_string(ag::names[i])<<R"(:{"count":)"<<count<<R"(,"jobs":)"<<n.jobs(b,k,i)
               <<R"(,"culture":)"<<json_string(culture)<<R"(,"religion":)"<<json_string(religion)
               <<R"(,"occupation":)"<<json_string(ag::professions[i])
               <<R"(,"radical_ppm":)"<<radical/divisor<<R"(,"literacy":)"<<literacy/divisor
               <<R"(,"skill":)"<<skill/divisor<<R"(,"standard":)"<<wealth/divisor
               <<R"(,"cash":)"<<cash<<R"(,"income":)"<<income<<R"(,"spent":)"<<spent<<R"(,"needs":)"<<needs;
            if(i<=ag::subsistence){
                const auto& s=r.sites[i];
                if(i<ag::construction){
                    const auto& firm=n.firms[s.owner];
                    const auto h=n.activity(k,i);
                    const char* status=!s.levels?"absent":s.idle_days?"idle":!n.days?"opening":
                        n.jobs(b,k,i)?(s.efficiency<100?"inputs":"running"):
                        !h.orders?"orders":!n.jobless(b,k)&&!n.jobs(b,k,ag::subsistence)?"workers":
                        firm.cash+std::min(n.liquidity,std::max<ag::Q>(0,firm.limit-firm.debt))<s.wage?"capital":
                        ag::stalled(n,b,k,i)?"stalled":"hiring";
                    out<<R"(,"operation":)"<<json_string(status)<<R"(,"investment_review":)"<<json_string(review[k][i]);
                }
                out<<R"(,"owner":)"<<json_string(ag::firm_names[s.owner])
       <<R"(,"levels":)"<<s.levels<<R"(,"jobs_per_level":)"<<ag::jobs_per_level(i,s.advanced)
       <<R"(,"idle_days":)"<<s.idle_days
       <<R"(,"job_capacity":)"<<(s.idle_days?0:ag::job_capacity(i,s))<<R"(,"factory":)"<<ag::factory(i)
       <<R"(,"wage":)"<<s.wage<<R"(,"revenue":)"<<s.revenue
       <<R"(,"cost":)"<<s.cost<<R"(,"advanced":)"<<s.advanced<<R"(,"efficiency":)"<<s.efficiency
       <<R"(,"produced":)"<<s.produced;
            }
            out<<'}';
        }
        out<<"}}";
    }
    out<<"}}}";
}
void economy_status(std::ostringstream& out,const daily::World& w) {
    const auto& d=w.engine().base().core();
    const auto& c=d.core();
    const auto& ds=d.state();
    const auto pending=c.pending_country_tax("A");
    const auto& annex=ds.constructions.at("BAKERY-ANNEX");
    phaseb::People unemployed=0,employed=0,observed=0,improved=0;
    std::int64_t welfare=0;
    for(const auto& [id,slice]:c.people().slices()) {
        employed=phaseb::add_checked(employed,c.people().employed(id));
        unemployed=phaseb::add_checked(unemployed,c.people().unemployed_in_slice(id));
        const auto it=c.living_conditions().find(slice.key.household);
        if(it==c.living_conditions().end()||it->second.realized_bp<0)continue;
        observed=phaseb::add_checked(observed,slice.count);
        if(it->second.grade>0)improved=phaseb::add_checked(improved,slice.count);
        welfare=phaseb::add_checked(welfare,phaseb::mul_checked(slice.count,it->second.realized_bp));
    }
    out<<R"(,"scenario":)"<<json_string(economy::scenario)
       <<R"(,"income_tax_ppm":)"<<c.income_tax_ppm("A")
       <<R"(,"pending_income_tax_ppm":)"<<(pending?std::to_string(pending->second):"null")
       <<R"(,"pending_income_tax_date":)"<<(pending?json_string(month_opening(pending->first)):"null")
       <<R"(,"economy":{"employed":)"<<employed<<R"(,"unemployed":)"<<unemployed
       <<R"(,"observed":)"<<observed<<R"(,"upgraded":)"<<improved
       <<R"(,"living_bp":)"<<(observed?std::to_string(welfare/observed):"null")
       <<R"(,"due":)"<<c.sovereign_service_due("A",w.day_index())
       <<R"(,"arrears":)"<<c.country_fiscal("A").unpaid_coupons
       <<R"(,"bond":)"<<c.sovereign_bond_principal("A")
       <<R"(,"public_paid":)"<<c.cash("CIVIL")
       <<R"(,"office_output":)"<<c.p1_bureaucracy("A").office_output
       <<R"(,"paper":)"<<c.stock("A",economy::district,"paper")
       <<R"(,"annex_paid":)"<<annex.paid_work
       <<R"(,"annex_total":)"<<annex.work_required
       <<R"(,"annex_open":)"<<(annex.commissioned?"true":"false")
       <<R"(,"law":)"<<json_string(c.p2_selected_law("A","economic_system").value_or(""))
       <<R"(,"power":)";
    const auto grid=ds.grids.find(economy::district);
    if(grid==ds.grids.end())out<<"null";
    else {
        phased::PowerDelivery last;
        Quantity total=0,fees=0,shortfall=0;
        for(const auto& meter:ds.deliveries) {
            if(meter.region!=economy::district)continue;
            if(meter.day==w.day_index()-1)last=meter;
            total=phaseb::add_checked(total,meter.delivered);
            fees=phaseb::add_checked(fees,meter.paid);
            shortfall=phaseb::add_checked(shortfall,meter.requested-meter.delivered);
        }
        out<<R"({"limit":)"<<grid->second.transfer_limit
           <<R"(,"rate":)"<<grid->second.rate
           <<R"(,"requested":)"<<last.requested<<R"(,"generated":)"<<last.generated
           <<R"(,"loss":)"<<last.loss<<R"(,"curtailed":)"<<last.curtailed
           <<R"(,"delivered":)"<<last.delivered<<R"(,"paid":)"<<last.paid
           <<R"(,"shortfall":)"<<last.requested-last.delivered
           <<R"(,"total_delivered":)"<<total<<R"(,"total_paid":)"<<fees
           <<R"(,"total_shortfall":)"<<shortfall<<'}';
    }
    out<<R"(,"lines":{)";
    std::map<std::string,Quantity> lots;
    std::map<std::string,std::string> latest;
    for(const auto& run:ds.actual_production_runs) {
        const auto& recipe=ds.recipes.at(run.recipe);
        const auto& product=recipe.outputs.front().good;
        lots[product]=phaseb::add_checked(lots[product],run.batches);
        const auto* m=phased::production_method(recipe);
        latest[product]=m?m->key:recipe.id;
    }
    bool first=true;
    auto lines=std::vector<const char*>(economy::outputs.begin(),economy::outputs.end());
    if(c.facilities().contains("engines"))lines.push_back("engines");
    for(const auto* site:lines) {
        const auto& f=c.facility(site);
        const auto& quote=c.market(f.region,site);
        if(!first)out<<',';
        first=false;
        out<<json_string(site)<<R"(:{"batches":)"<<lots[site]
           <<R"(,"method":)"<<json_string(latest[site])
           <<R"(,"stock":)"<<c.stock(f.owner,f.region,site)
           <<R"(,"price":)"<<quote.price<<R"(,"unmet":)"<<quote.unmet
           <<R"(,"wage_debt":)"<<c.outstanding_worker_wages(f.owner)<<'}';
    }
    out<<"}}}";
}

constexpr auto staples_origin="panel:staples-v1:A";
constexpr auto staples_scenario="staples-v1";
constexpr auto staples_household_class="budget-comparison-household";
struct StaplesCase {
    const char* key;
    const char* region;
    phaseb::Id district, household_partition;
    phasec::Money contract_wage;
};
constexpr std::array<StaplesCase,2> staples_cases{{
    {"necessities_only","ESSENTIALS-DISTRICT",1,401,50*31},
    {"with_discretionary","WIDER-BASKET-DISTRICT",2,402,84*31},
}};
struct StaplesGood {
    const char* key;
    const char* good;
    const char* input;
    const char* archetype;
    phasec::Money price;
};
constexpr std::array<StaplesGood,3> staples_goods{{
    {"groceries","groceries","grain","vic3_115.urban.food_industries",20},
    {"clothes","clothes","fabric","vic3_115.urban.textile_mills",25},
    {"fittings",campaign_fittings,campaign_boards,nullptr,30},
}};

bool is_staples_world(const daily::World& world) {
    return world.migration_origin()==staples_origin;
}
std::string staples_id(const StaplesCase& trial,std::string_view role) {
    return std::string(role)+':'+trial.region;
}
std::string staples_seller(const StaplesCase& trial,const StaplesGood& good) {
    return staples_id(trial,std::string("FIRM:")+good.key);
}

daily::World staples_world() {
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    geo.set_dataset(staples_origin);
    for(const auto& trial:staples_cases) {
        geo.seed_province(trial.district,trial.region,"A");
        geo.seed_unit(trial.district,"A",trial.region);
        geo.seed_assignment(trial.district,trial.district);
    }
    auto& industry=geo.seed_core();
    auto& c=industry.seed_core();
    c.seed_actor("A",0);
    c.seed_government("A","STAPLES-HEAD","STAPLES-PM",5,3);
    c.p1_mark_player_country("A",true);
    industry.seed_standard_industries();
    auto& pop=c.seed_population();
    for(const auto& trial:staples_cases) {
        const auto worker=pop.economic_profile(
            {trial.region,"worker","wage","employee",pop.default_education()});
        const auto consumer=pop.economic_profile(
            {trial.region,"worker","wage",staples_household_class,pop.default_education()});
        const auto demo=pop.demographic_profile({trial.region,23700,phaseb::Sex::female,
            "trial-culture","trial-faith","citizen","free",pop.default_health(),
            phaseb::Service::civilian});
        const auto add_worker=[&](const std::string& role,const std::string& employer,
                                  phaseb::Id profile,phasec::Money pay,
                                  phaseb::Id partition) {
            const auto home=pop.household_profile({trial.region,role,"shared",1});
            const auto resident=pop.seed_population(demo,profile,home,1,partition);
            c.seed_actor("HH:"+std::to_string(home),0);
            pop.hire(resident,1,employer,"worker",pay,{});
        };
        const auto employer=staples_id(trial,"EMPLOYER");
        c.seed_actor(employer,3000);
        add_worker("comparison-household",employer,consumer,trial.contract_wage,
                   trial.household_partition);
        c.seed_market(trial.region,"tools",1,1,1);
        phaseb::Id producer_partition=trial.household_partition*10;
        for(const auto& good:staples_goods) {
            const auto seller=staples_seller(trial,good);
            const auto site=staples_id(trial,std::string("SITE:")+good.key);
            c.seed_actor(seller,200);
            c.seed_market(trial.region,good.good,good.price,good.price,good.price);
            c.seed_market(trial.region,good.input,1,1,1);
            c.seed_stock(seller,trial.region,good.input,8);
            add_worker(good.key,seller,worker,31,++producer_partition);
            phased::IndustryRecipe method;
            method.id=staples_id(trial,good.key);method.site=site;
            method.inputs={{good.input,1}};method.outputs={{good.good,1}};
            method.workers_per_batch=method.capacity_per_batch=1;
            if(good.archetype) {
                geo.seed_building_in_province(site,seller,trial.district,31,good.archetype);
                method.industry_class="MANU";
                industry.seed_building_recipe(method);
            } else {
                c.seed_stock(seller,trial.region,"tools",8);
                c.seed_production_facility(site,seller,trial.region,31);
                method.inputs.push_back({"tools",1});
                industry.seed_recipe(method);
            }
        }
    }
    return daily::World::adopt(std::move(engine),93,staples_origin);
}

daily::World open_staples(const std::optional<fs::path>& resume) {
    auto world=resume?load_panel_checkpoint(*resume):staples_world();
    const auto& base=world.engine().base();
    const auto& industry=base.core();
    const auto& c=industry.core();
    if(!is_staples_world(world)||base.spatial().dataset_hash!=staples_origin||
       !c.has_country_treasury("A"))
        throw std::invalid_argument("checkpoint does not belong to the staple household trial");
    for(const auto& trial:staples_cases) {
        const auto household=law_slice(c,trial.household_partition,trial.region);
        const auto& pop=c.people().slice(household);
        if(pop.count!=1||c.people().economic(pop.key.economic).labor_class!=staples_household_class||
           !c.has_actor(trial_worker_wallet(c,household)))
            throw std::invalid_argument("checkpoint lacks the matched household");
        for(const auto& good:staples_goods) {
            const auto seller=staples_seller(trial,good);
            const auto method=industry.state().recipes.find(staples_id(trial,good.key));
            if(!c.has_actor(seller)||method==industry.state().recipes.end()||
               !c.facilities().contains(method->second.site)||
               c.facility(method->second.site).owner!=seller||
               c.facility(method->second.site).region!=trial.region||
               !c.has_market(trial.region,good.good))
                throw std::invalid_argument("checkpoint lacks a matched local supplier");
            const auto& quote=c.market(trial.region,good.good);
            if(quote.price!=good.price||quote.floor!=good.price||quote.ceiling!=good.price)
                throw std::invalid_argument("checkpoint lacks the fixed matched market quote");
        }
    }
    return world;
}

p0::Policies staples_policies() {
    p0::Policies p;
    p.daily_food_units_per_person=p.monthly_clothing_units_per_person=0;
    p.allow_endogenous_staffing=false;
    p.allow_endogenous_factory_expansion=false;
    p.allow_endogenous_input_procurement=false;
    p.allow_endogenous_investment_credit=false;
    p.allow_collateralized_enterprise_credit=false;
    p.household_basket={
        {"groceries",staples_household_class,31,0},
        {"clothes",staples_household_class,31,1},
        {campaign_fittings,staples_household_class,31,2}
    };
    return p;
}

void staples_status(std::ostringstream& out,const daily::World& world) {
    const auto& industry=world.engine().base().core();
    const auto& c=industry.core();
    std::map<std::string,Quantity> batches;
    for(const auto& run:industry.state().actual_production_runs)
        batches[run.recipe]=phaseb::add_checked(batches[run.recipe],run.batches);
    out<<R"(,"scenario":)"<<json_string(staples_scenario)
       <<R"(,"household_staples":{)";
    bool first=true;
    for(const auto& trial:staples_cases) {
        if(!first)out<<',';
        first=false;
        const auto household=law_slice(c,trial.household_partition,trial.region);
        const auto wallet=trial_worker_wallet(c,household);
        // The only household cash inflow is paid wages, and its only
        // non-tax cash outflows are the three isolated seller receipts.
        // Reconcile settled net earnings, not gross wage claims in C revenue.
        const auto cash=c.cash(wallet);
        auto net_wages=cash;
        std::array<phasec::Money,staples_goods.size()> receipts{};
        for(std::size_t i=0;i<staples_goods.size();++i) {
            receipts[i]=c.firm_finance(staples_seller(trial,staples_goods[i])).receipts;
            net_wages=phaseb::add_checked(net_wages,receipts[i]);
        }
        out<<json_string(trial.key)<<R"(:{"wage_received":)"<<net_wages
           <<R"(,"cash":)"<<cash;
        for(std::size_t i=0;i<staples_goods.size();++i) {
            const auto& good=staples_goods[i];
            const auto seller=staples_seller(trial,good);
            const auto field=[&](std::string_view suffix,auto value) {
                out<<','<<json_string(std::string(good.key)+std::string(suffix))<<':'<<value;
            };
            field("_bought",receipts[i]/good.price);
            field("_receipts",receipts[i]);
            field("_stock",c.stock(seller,trial.region,good.good));
            field("_made",batches[staples_id(trial,good.key)]);
            const auto input_key=good.archetype?good.input:"boards";
            out<<','<<json_string(std::string(input_key)+"_stock")<<':'
               <<c.stock(seller,trial.region,good.input);
            if(!good.archetype)
                out<<R"(,"tools_stock":)"<<c.stock(seller,trial.region,"tools");
        }
        out<<'}';
    }
    out<<"}}";
}

std::optional<p0::Buyer> campaign_household_order(const daily::World& world) {
    const auto& c=world.engine().base().core().core();
    const auto resident=law_slice(c,law_worker_partitions.front());
    const auto& slice=c.people().slice(resident);
    const auto& house=c.people().household(slice.key.household);
    if(house.composition!=campaign_retail_household)return std::nullopt;
    const auto wallet=trial_worker_wallet(c,resident);
    if(!has_campaign_workshop(world)||house.region!=law_region||!c.has_actor(wallet))
        throw std::invalid_argument("checkpoint lacks the authored fitting buyer");
    const auto& quote=c.market(law_region,campaign_fittings);
    if(quote.price!=campaign_fitting_price||quote.floor!=campaign_fitting_price||
       quote.ceiling!=campaign_fitting_price)
        throw std::invalid_argument("checkpoint lacks the fixed campaign retail quote");
    return p0::Buyer{resident,wallet,campaign_tool_buyer,law_region,campaign_fittings,1};
}

bool has_campaign_board_vendor(const daily::World& world) {
    const auto& c=world.engine().base().core().core();
    if(!c.has_actor(campaign_board_vendor))return false;
    if(!campaign_household_order(world))
        throw std::invalid_argument("checkpoint has a board vendor without its campaign workshop");
    const auto& quote=c.market(law_region,campaign_boards);
    if(quote.price!=campaign_board_price||quote.floor!=campaign_board_price||
       quote.ceiling!=campaign_board_price)
        throw std::invalid_argument("checkpoint lacks the fixed campaign board quote");
    return true;
}

bool has_campaign_timber(const daily::World& world) {
    const auto& d=world.engine().base().core();
    const auto& c=d.core();
    const auto source=d.state().resource_sites.find(campaign_forest);
    const auto method=d.state().recipes.find(campaign_mill_method);
    const auto logger=c.facilities().find(campaign_logger_site);
    const auto mill=c.facilities().find(campaign_mill_site);
    if(source==d.state().resource_sites.end()&&method==d.state().recipes.end()&&
       logger==c.facilities().end()&&mill==c.facilities().end())return false;
    if(source==d.state().resource_sites.end()||method==d.state().recipes.end()||
       logger==c.facilities().end()||mill==c.facilities().end()||
       !has_campaign_board_vendor(world)||!c.has_market(law_region,"wood"))
        throw std::invalid_argument("checkpoint has an incomplete native timber chain");
    const auto& forest=source->second;
    const auto& saw=method->second;
    const auto& quote=c.market(law_region,"wood");
    const auto price=is_balanced_timber(world)?campaign_balanced_wood_price:2;
    if(forest.site!=campaign_logger_site||forest.owner!=campaign_wood_seller||
       forest.region!=law_region||forest.good!="wood"||!forest.renewable||
       logger->second.owner!=campaign_wood_seller||logger->second.region!=law_region||
       mill->second.owner!=campaign_board_vendor||mill->second.region!=law_region||
       saw.site!=campaign_mill_site||saw.inputs.size()!=1||saw.outputs.size()!=1||
       saw.inputs.front().good!="wood"||saw.inputs.front().per_unit!=1||
       saw.outputs.front().good!=campaign_boards||saw.outputs.front().per_unit!=1||
       !saw.byproducts.empty()||quote.price!=price||quote.floor!=price||quote.ceiling!=price)
        throw std::invalid_argument("checkpoint has a mismatched native timber chain");
    return true;
}

p0::Policies law_policies(const daily::World& world,LegislativeTrial trial) {
    p0::Policies p;
    p.daily_food_units_per_person=0;
    p.monthly_clothing_units_per_person=0;
    p.allow_endogenous_staffing=false;
    p.player_controlled_countries.insert("A");
    if(campaign_trial(trial)) {
        p.public_budget.push_back({"A",campaign_program_a,campaign_public_program_limit,0});
        p.public_budget.push_back({"B",campaign_program_b,100,0});
        p.allow_endogenous_debt_repayment=false;
        p.autonomous_tax_step_ppm=10'000;
        // v7 offers only this fixed commercial package. Reuse the existing
        // conservative autonomous response, anchored to B's actual office
        // on opening or restore; H checks it live at ratification as well.
        if(is_ore_pact_campaign(world)&&campaign_can_decree_foreign_policy(world.engine(),"B")) {
            const auto& b=world.engine().base().core().core();
            p.treaty_ratifications.push_back({"B",b.executive_head("B"),0,false,false,false,true});
        }
        p.allow_endogenous_staffing=has_campaign_supply(world);
        const bool buffered_ore=world.migration_origin()==campaign_ore_inventory_origin||
                                is_balanced_timber(world);
        p.gate_local_input_procurement_by_production=
            buffered_ore||world.migration_origin()==campaign_procurement_origin;
        if(buffered_ore)p.standing_route_stock_targets.emplace(campaign_route,2);
        if(p.allow_endogenous_staffing)
            p.staffing.push_back({campaign_buyer,law_region,1,31,true});
        if(has_campaign_workshop(world))
            p.staffing.push_back({campaign_tool_buyer,law_region,1,31,true});
        if(const auto order=campaign_household_order(world))
            p.buyers.push_back(*order);
        if(is_supply_recovery(world)) {
            const auto& c=world.engine().base().core().core();
            const auto artisan=law_slice(c,recovery_artisan);
            p.buyers.push_back({artisan,trial_worker_wallet(c,artisan),
                                campaign_buyer,law_region,"iron",1});
        }
        if(has_campaign_timber(world)) {
            p.staffing.push_back({campaign_wood_seller,law_region,1,31,true});
            p.staffing.push_back({campaign_board_vendor,law_region,1,31,true});
        } else (void)has_campaign_board_vendor(world);
        if(has_public_build_fixture(world,"A",law_region))
            p.public_construction_offers.push_back(
                public_offer("A",law_region,true,is_steel_campaign(world)));
    }
    return p;
}

daily::World law_world(LegislativeTrial trial) {
    using namespace phasec;
    phasegh::World engine(24000);
    auto& geo=engine.seed_geography();
    const bool campaign=campaign_trial(trial);
    const bool recovery=trial==LegislativeTrial::supply_recovery;
    const bool steel_chain=trial==LegislativeTrial::steel_chain;
    const bool balanced_timber=trial==LegislativeTrial::campaign;
    const bool education=trial==LegislativeTrial::education||
                         trial==LegislativeTrial::education_remote;
    geo.set_dataset(legislative_origin(trial));
    geo.seed_province(1,law_region,"A");geo.seed_unit(1,"A",law_region);
    geo.seed_assignment(1,1);
    if(education) {
        geo.seed_province(2,education_home,"A");geo.seed_assignment(2,1);
        geo.seed_province(3,education_compare,"A");geo.seed_assignment(3,1);
    }
    if(campaign) {
        geo.seed_province(2,campaign_region_b,"B");geo.seed_unit(2,"B",campaign_region_b);
        geo.seed_assignment(2,2);
        // A verified road also needs physical adjacency of these two
        // already-authored abstract districts.
        if(recovery)geo.seed_border(1,2);
    }
    auto& industry=geo.seed_core();
    auto& c=industry.seed_core();
    c.seed_actor("A",campaign?100:0);c.seed_actor(law_employer,campaign?80'000:1'000);
    c.seed_government("A","LAW-HEAD","LAW-PM",5,3);
    c.seed_p1_constitution("A",{P1GovernancePrinciple::parliamentary_republic,
        P1PowerDistribution::universal_vote,P1LegislatureKind::unicameral,
        "trial:elected-legislature"});
    if(trial==LegislativeTrial::campaign)
        c.seed_elected_civilian_spending_cap_authority("A");
    c.p1_mark_player_country("A",true);
    c.p4_register_party({"WORKERS","A","",700'000,true,true});
    c.p4_register_party({"OTHER","A","",300'000,true,true});
    const auto election=daily::to_day_index({2000,1,2});
    c.p4_seed_general_election("A",law_chamber,"trial:actual-ballot",election,1'000'000);
    c.seed_interest_group(law_backers);
    c.p3_seed_group({"A",law_backers,"","","",P3GroupType::custom,0,0});
    c.p4_set_official_affiliation("A",law_backers,"WORKERS",daily::to_day_index({2000,1,1}));
    c.seed_p1_coalition("A",{{law_backers},{"WORKERS"},false});
    c.p3_seed_movement({education?"SCHOOL-REFORM":"WAGE-REFORM","A",
        education?"education_system":law_domain,education?"public_schools":law_choice,
        education?law_region:"",
        P3MovementGoal::legal_reform,{law_backers},{},900'000,100'000,true});

    auto& pop=c.seed_population();
    const auto e=pop.economic_profile({law_region,"worker","wage","employee",
                                        pop.default_education()});
    const auto demo=pop.demographic_profile({law_region,23700,phaseb::Sex::female,
        "trial-culture","trial-faith","citizen","free",pop.default_health(),
        phaseb::Service::civilian});
    if(!education)for(const auto id:law_worker_partitions) {
        const auto composition=campaign&&id==law_worker_partitions.front()?
            std::string(campaign_retail_household):"worker-"+std::to_string(id);
        const auto h=pop.household_profile({law_region,composition,"shared",1});
        // The campaign has no wage-trial manual hiring command. Leave its
        // comparison cohort inactive so the operating factory recruits from
        // its one funded, eligible vacancy cohort instead.
        const auto profile=campaign&&id!=law_worker_partitions.front()?
            pop.economic_profile({law_region,"not_assigned","inactive","ineligible",
                                  pop.default_education()}):e;
        const auto worker=pop.seed_population(demo,profile,h,1,id);
        if(campaign&&id==law_worker_partitions.front())
            pop.hire(worker,1,law_employer,"worker",3100,{});
        c.seed_actor("HH:"+std::to_string(h),0);
    }
    const auto political_household=pop.household_profile({law_region,"electorate","shared",1000});
    const auto electorate=pop.seed_population(demo,e,political_household,1000,law_voter_partition);
    if(campaign) {
        c.seed_actor("B",0);c.seed_actor(campaign_employer_b,80'000);
        c.seed_actor(campaign_program_a,0);c.seed_actor(campaign_program_b,0);
        c.seed_government("B","PEER-HEAD","PEER-PM",5,3);
        c.seed_p1_constitution("B",{P1GovernancePrinciple::parliamentary_republic,
            P1PowerDistribution::universal_vote,P1LegislatureKind::unicameral,
            "campaign:peer-parliament"});
        c.p4_register_party({"B-MAJORITY","B","",800'000,true,true});
        c.p4_register_party({"B-OTHER","B","",200'000,true,true});
        c.p4_seed_general_election("B",campaign_chamber_b,"campaign:peer-election",election,1'000'000);
        const auto h=pop.household_profile({campaign_region_b,"peer-employees","shared",1});
        const auto emp=pop.economic_profile({campaign_region_b,"worker","wage","employee",
                                             pop.default_education()});
        const auto person=pop.demographic_profile({campaign_region_b,23700,phaseb::Sex::female,
            "trial-culture","trial-faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
        const auto worker=pop.seed_population(person,emp,h,1,campaign_worker_b);
        pop.hire(worker,1,campaign_employer_b,"worker",3100,{});
        c.seed_actor("HH:"+std::to_string(h),0);
        const auto voters=pop.household_profile({campaign_region_b,"peer-electorate","shared",1000});
        const auto peers=pop.seed_population(person,emp,voters,1000);
        phasec::seed_campaign_cabinet(c,"B",peers,"B-MAJORITY","B-OTHER");

        c.seed_actor(campaign_seller,0);c.seed_actor(campaign_carrier,0);
        c.seed_actor(campaign_buyer,40'000);
        // The detour's 19 freight + 10 for ore leaves room for a
        // reduced tariff, but full duty exceeds both the local ore bid
        // and the smelter's iron receipts net of the worker's wage.
        const phasec::Money ore_quote=recovery?36:30;
        c.seed_market(law_region,"ore",ore_quote,ore_quote,ore_quote);
        c.seed_market(campaign_region_b,"ore",10,10,10);
        c.seed_stock(campaign_seller,campaign_region_b,"ore",4000);
        engine.seed_verified_geographic_link(campaign_edge,2,1,"rail");
        phasegh::TransportEdge rail;
        rail.id=campaign_edge;rail.carrier=campaign_carrier;rail.from=2;rail.to=1;
        rail.mode="rail";rail.monthly_capacity=62;rail.freight_per_unit=2;rail.transit_days=1;
        rail.evidence_id="campaign:synthetic-shared-rail";rail.valid_from_month=24000;
        rail.valid_through_month=recovery?24000:24119;
        if(recovery)rail.monthly_capacity=31;
        engine.seed_transport_edge(rail);
        engine.seed_route({campaign_route,campaign_seller,campaign_buyer,"ore",2,1,62,1});
        if(recovery) {
            // Both endpoints are already present in the shared trial.
            // Only the alternate route has a new verified synthetic
            // connection. Nothing stocks the A smelter during the gap.
            c.seed_actor(recovery_carrier,0);
            engine.seed_verified_geographic_link(recovery_edge,2,1,"road");
            auto road=rail;
            road.id=recovery_edge;road.carrier=recovery_carrier;road.mode="road";
            road.freight_per_unit=19;road.transit_days=3;
            road.evidence_id="campaign:supply-recovery-road";
            road.valid_from_month=24002;road.valid_through_month=24119;
            engine.seed_transport_edge(road);
            const auto home=pop.household_profile({law_region,"independent-blacksmith","shared",1});
            const auto artisan=pop.seed_population(demo,e,home,1,recovery_artisan);
            c.seed_actor("HH:"+std::to_string(home),0);
            // Independent metal demand has cash from ordinary payroll even
            // through the shock, rather than being made to return on cue.
            pop.hire(artisan,1,law_employer,"worker",1550,{});
        }
        seed_public_build_fixture(c,"A",law_region,true,steel_chain,
                                  balanced_timber?campaign_balanced_wood_price:2);
        if(steel_chain) {
            // A catalog-bound coal mine and steel mill operate in the
            // existing A district. There is no finished steel at opening.
            industry.seed_standard_industries();
            c.seed_actor(steel_coal_owner,100);
            c.seed_market(law_region,"coal",steel_coal_price,steel_coal_price,
                          steel_coal_price,1);
            const auto title=std::string("mining_right:")+law_region+":coal";
            c.seed_shares(title,steel_coal_owner,1);
            geo.seed_building_in_province(steel_coal_site,steel_coal_owner,1,31,
                                          "vic3_115.rural.coal_mines",title);
            phased::ResourceSite coal;
            coal.id=steel_coal_source;coal.site=steel_coal_site;
            coal.owner=steel_coal_owner;coal.region=law_region;coal.good="coal";
            coal.monthly_capacity=31;
            industry.seed_building_resource_site(coal);
            const auto mill_owner=public_steel_seller("A");
            geo.seed_building_in_province(steel_mill_site,mill_owner,1,31,
                                          "vic3_115.urban.steel_mills");
            phased::IndustryRecipe steel;
            steel.id=steel_mill_method;steel.site=steel_mill_site;steel.industry_class="MANU";
            steel.inputs={{"iron",1},{"coal",1}};steel.outputs={{"steel",2}};
            steel.workers_per_batch=steel.capacity_per_batch=1;
            industry.seed_building_recipe(steel);
            for(const auto& [label,employer,partition]:
                std::array<std::tuple<std::string,std::string,phaseb::Id>,2>{{
                    {"coal-miner",steel_coal_owner,steel_coal_worker},
                    {"steelworker",mill_owner,steel_mill_worker},
                }}) {
                const auto home=pop.household_profile({law_region,label,"shared",1});
                const auto resident=pop.seed_population(demo,e,home,1,partition);
                c.seed_actor("HH:"+std::to_string(home),0);
                pop.hire(resident,1,employer,"worker",31,{});
            }
        }
        // Funded employment and forest biomass, but no pre-harvested wood.
        c.seed_actor(campaign_wood_seller,32);
        c.seed_production_facility(campaign_logger_site,campaign_wood_seller,law_region,31);
        phased::ResourceSite forest;
        forest.id=campaign_forest;forest.site=campaign_logger_site;
        forest.owner=campaign_wood_seller;forest.region=law_region;forest.good="wood";
        forest.monthly_capacity=31;forest.renewable=true;
        forest.standing_biomass=forest.carrying_capacity=12;
        forest.renewal_per_month=balanced_timber?campaign_balanced_regrowth:3;
        industry.seed_resource_site(forest);
        const auto logger_home=pop.household_profile({law_region,"logger-worker","shared",1});
        const auto logger_worker=pop.seed_population(demo,e,logger_home,1,campaign_logger_worker);
        c.seed_actor("HH:"+std::to_string(logger_home),0);
        pop.hire(logger_worker,1,campaign_wood_seller,"worker",31,{});
        c.seed_production_facility(campaign_smelter,campaign_buyer,law_region,31);
        phased::IndustryRecipe iron;
        iron.id=campaign_iron_method;iron.site=campaign_smelter;
        iron.inputs={{"ore",1}};iron.outputs={{"iron",1}};
        iron.workers_per_batch=iron.capacity_per_batch=1;
        industry.seed_recipe(iron);
        const auto smelter_home=pop.household_profile({law_region,"smelter-worker","shared",1});
        const auto smelter_worker=recovery?
            pop.seed_population(demo,e,smelter_home,1,recovery_smelter_worker):
            pop.seed_population(demo,e,smelter_home,1);
        c.seed_actor("HH:"+std::to_string(smelter_home),0);
        pop.hire(smelter_worker,1,campaign_buyer,"worker",31,{});
        const auto factory_home=pop.household_profile({law_region,"factory-workforce","shared",1});
        pop.seed_population(demo,e,factory_home,1,campaign_factory_worker);
        c.seed_actor("HH:"+std::to_string(factory_home),0);

        // One independent shop, one local board, and enough own cash for
        // one tool plus its operating wages. It never starts with any tools.
        c.seed_actor(campaign_tool_buyer,85);
        c.seed_market(law_region,campaign_boards,campaign_board_price,
                      campaign_board_price,campaign_board_price,2);
        c.seed_actor(campaign_board_vendor,24);
        c.seed_production_facility(campaign_mill_site,campaign_board_vendor,law_region,31);
        phased::IndustryRecipe saw;
        saw.id=campaign_mill_method;saw.site=campaign_mill_site;
        saw.inputs={{"wood",1}};saw.outputs={{campaign_boards,1}};
        saw.workers_per_batch=saw.capacity_per_batch=1;
        industry.seed_recipe(saw);
        const auto mill_home=pop.household_profile({law_region,"sawmill-worker","shared",1});
        const auto mill_worker=pop.seed_population(demo,e,mill_home,1,campaign_mill_worker);
        c.seed_actor("HH:"+std::to_string(mill_home),0);
        pop.hire(mill_worker,1,campaign_board_vendor,"worker",31,{});
        c.seed_stock(campaign_board_vendor,law_region,campaign_boards,1);
        c.seed_market(law_region,campaign_fittings,campaign_fitting_price,
                      campaign_fitting_price,campaign_fitting_price,1);
        c.seed_stock(campaign_tool_buyer,law_region,campaign_boards,1);
        c.seed_production_facility(campaign_tool_buyer_site,campaign_tool_buyer,law_region,31);
        phased::IndustryRecipe fittings;
        fittings.id=campaign_tool_buyer_recipe;fittings.site=campaign_tool_buyer_site;
        fittings.inputs={{"tools",1},{campaign_boards,1}};
        fittings.outputs={{campaign_fittings,1}};
        fittings.workers_per_batch=fittings.capacity_per_batch=1;
        industry.seed_recipe(fittings);
        const auto shop_home=pop.household_profile({law_region,"workshop-worker","shared",1});
        const auto shop_worker=balanced_timber?
            pop.seed_population(demo,e,shop_home,1,campaign_workshop_worker):
            pop.seed_population(demo,e,shop_home,1);
        c.seed_actor("HH:"+std::to_string(shop_home),0);
        pop.hire(shop_worker,1,campaign_tool_buyer,"worker",31,{});
    }
    if(education) {
        // Compare schooling access with identical take-home payroll. The
        // education trial's control differs in incorporation, not wage tax.
        c.seed_country_income_tax("A",0);
        c.p1_set_incorporation(education_home,true);
        c.p1_set_incorporation(education_compare,false);
        c.p2_seed_base({"EDU-OPENING-LAW","A","education_system","national",
            "no_schools","trial:opening-school-statute"});
        c.seed_public_institution(education_school,law_employer,education_home,"paper",50,5);
        c.seed_p1_institution("A",education_school,P1InstitutionKind::education,2);
        for(const auto* region:{education_home,education_compare}) {
            const auto child_home=pop.household_profile({region,"children","shared",10'000});
            const auto youth=pop.economic_profile({region,"not_assigned","inactive",
                                                   "ineligible",pop.default_education()});
            // Avoid assuming the bill's future start month: each region has
            // comparable primary-age cohorts with one for each birth month.
            for(int birth=23904;birth<23916;++birth) {
                const auto d=pop.demographic_profile({region,birth,phaseb::Sex::female,
                    "trial-culture","trial-faith","citizen","free",pop.default_health(),
                    phaseb::Service::civilian});
                pop.seed_population(d,youth,child_home,10'000);
            }
        }
        const auto* workplace=trial==LegislativeTrial::education_remote?
            education_compare:education_home;
        const auto staff_home=pop.household_profile({workplace,"school-staff","shared",2});
        const auto staff_profile=pop.economic_profile({workplace,"worker","wage",
                                                      "employee",pop.default_education()});
        const auto mature=pop.demographic_profile({workplace,23700,phaseb::Sex::female,
            "trial-culture","trial-faith","citizen","free",pop.default_health(),
            phaseb::Service::civilian});
        const auto staff=pop.seed_population(mature,staff_profile,staff_home,2);
        pop.hire(staff,2,law_employer,"worker",31,{});
        c.seed_actor("HH:"+std::to_string(staff_home),0);
        phaseb::DemographyRules rates;
        rates.fertility_ppm=rates.infant_death_ppm=rates.child_death_ppm=0;
        rates.adult_death_ppm=rates.senior_death_ppm=rates.very_old_death_ppm=0;
        rates.illness_incidence_ppm=rates.accident_ppm=rates.training_ppm=0;
        rates.secondary_access_ppm=rates.tertiary_access_ppm=rates.adult_literacy_access_ppm=0;
        rates.primary_access_ppm=310'000;
        c.enable_demography(rates);
    }
    phasec::seed_campaign_cabinet(c,"A",electorate,"WORKERS","OTHER",law_backers);
    return daily::World::adopt(std::move(engine),31,legislative_origin(trial));
}

bool is_education_world(const daily::World& w) {
    return w.migration_origin()==education_origin||w.migration_origin()==education_remote_origin;
}
bool is_campaign_world(const daily::World& w) {
    return w.migration_origin()==legacy_campaign_origin||
           w.migration_origin()==campaign_procurement_origin||
           w.migration_origin()==campaign_ore_inventory_origin||
           is_balanced_timber(w)||is_supply_recovery(w)||is_steel_campaign(w);
}
bool is_law_world(const daily::World& w) {
    return w.migration_origin()==law_origin||is_education_world(w)||is_campaign_world(w);
}


daily::World open_law(const std::optional<fs::path>& resume,LegislativeTrial trial) {
    auto w=resume?load_panel_checkpoint(*resume):law_world(trial);
    const auto& c=w.engine().base().core().core();
    const auto valid_worker=[&](auto partition) {
        const auto id=law_slice(c,partition);
        return c.people().slice(id).count==1&&c.has_actor(trial_worker_wallet(c,id));
    };
    // Preserve the rule set materialized by an existing ordinary campaign
    // checkpoint. Do not migrate its origin or reprovision its supply chain.
    const auto& origin=w.migration_origin();
    const bool origin_matches=origin==legislative_origin(trial)||
        (trial==LegislativeTrial::supply_recovery&&origin==legacy_supply_recovery_origin)||
        (trial==LegislativeTrial::campaign&&
         (origin==legacy_campaign_origin||origin==campaign_procurement_origin||
          origin==campaign_ore_inventory_origin||origin==campaign_timber_balance_origin||
          origin==campaign_elected_budget_origin||origin==campaign_ore_tariff_origin));
    if(!origin_matches||w.engine().base().spatial().dataset_hash!=origin||
       !c.has_country_treasury("A")||!c.has_actor(law_employer)||
       c.p1_constitution("A").legislature!=phasec::P1LegislatureKind::unicameral||
       !c.p4_contests().contains(law_chamber)||c.p4_contest(law_chamber).country!="A"||
       c.people().slice(law_slice(c,law_voter_partition)).count!=1000||
       (!is_education_world(w)&&
        !std::all_of(law_worker_partitions.begin(),law_worker_partitions.end(),valid_worker))||
       (is_education_world(w)&&!c.public_institutions().contains(education_school)))
        throw std::invalid_argument("checkpoint does not belong to the elected law trial");
    if(is_campaign_world(w)) {
        const auto& routes=w.engine().commerce().routes;
        const auto route=routes.find(campaign_route);
        if(!c.has_country_treasury("B")||!c.p1_is_player_country("A")||
           c.p1_is_player_country("B")||!c.p4_contests().contains(campaign_chamber_b)||
           c.p4_contest(campaign_chamber_b).country!="B"||route==routes.end()||
           route->second.origin!=2||route->second.destination!=1||
           route->second.seller!=campaign_seller||route->second.buyer!=campaign_buyer||
           route->second.good!="ore"||!c.has_actor(campaign_carrier)||
           !c.has_actor(campaign_program_a)||!c.has_actor(campaign_program_b)||
           !c.has_actor(trial_worker_wallet(c,law_slice(c,campaign_worker_b,campaign_region_b))))
            throw std::invalid_argument("checkpoint lacks the shared campaign institutions");
        if(is_elected_budget_campaign(w)&&
           (!c.has_elected_civilian_spending_cap_authority("A")||
             c.has_elected_civilian_spending_cap_authority("B")))
            throw std::invalid_argument("checkpoint lacks the player-only elected spending authority");
        if(is_ore_pact_campaign(w)) {
            const auto& treaties=w.engine().diplomacy().treaties;
            const auto pact=treaties.find(campaign_ore_pact);
            if(pact!=treaties.end()) {
                const auto& existing=pact->second;
                if(existing.parties!=std::set<std::string>{"A","B"}||existing.clauses.size()!=1)
                    throw std::invalid_argument("checkpoint has an unexpected ore treaty package");
                const auto& term=existing.clauses.front();
                if(term.id!=campaign_ore_pact_clause||term.kind!=phasegh::ClauseKind::tariff_exemption||
                   term.obligor!="A"||term.beneficiary!="B"||term.good!=trial_good||
                   term.amount!=0||term.expires!=-1)
                    throw std::invalid_argument("checkpoint has an unexpected ore exemption term");
            }
        }
        if(is_balanced_timber(w)&&(!has_campaign_timber(w)||!valid_worker(campaign_workshop_worker)))
            throw std::invalid_argument("checkpoint lacks the balanced timber campaign's labor and facilities");
        if(is_supply_recovery(w)) {
            const auto& edges=w.engine().commerce().transport_edges;
            const auto road=edges.find(recovery_edge),rail=edges.find(campaign_edge);
            if(road==edges.end()||rail==edges.end()||
               road->second.from!=2||road->second.to!=1||
               road->second.mode!="road"||road->second.carrier!=recovery_carrier||
               road->second.transit_days!=3||!c.has_actor(recovery_carrier)||
               !valid_worker(recovery_artisan)||!valid_worker(recovery_smelter_worker))
                throw std::invalid_argument("checkpoint lacks the recovery route or artisan");
        }
        if(is_steel_campaign(w)) {
            const auto& d=w.engine().base().core();
            const auto& stocks=d.state().resource_sites;
            const auto source=stocks.find(steel_coal_source);
            const auto& recipes=d.state().recipes;
            const auto method=recipes.find(steel_mill_method);
            if(source==stocks.end()||source->second.owner!=steel_coal_owner||
               source->second.good!="coal"||source->second.site!=steel_coal_site||
               source->second.region!=law_region||
               method==recipes.end()||method->second.site!=steel_mill_site||
               !has_public_build_fixture(w,"A",law_region)||
               !c.has_actor(steel_coal_owner)||!c.facilities().contains(steel_mill_site)||
               !valid_worker(steel_coal_worker)||!valid_worker(steel_mill_worker)||
               !valid_worker(steel_builder_worker))
                throw std::invalid_argument("checkpoint lacks its coal mine or steel mill");
        }
    }
    return w;
}

void supply_recovery_status(std::ostringstream& out,const daily::World& world) {
    const auto& engine=world.engine();
    const auto& industry=engine.base().core();
    const auto& c=industry.core();
    const auto& trade=engine.commerce();
    const auto date=world.date();
    const auto month=static_cast<phasegh::Month>(date.year)*12+date.month-1;
    const auto operating=[month](const phasegh::TransportEdge& e) {
        return e.enabled&&e.valid_from_month<=month&&month<=e.valid_through_month;
    };
    const auto& rail=trade.transport_edges.at(campaign_edge);
    const auto& road=trade.transport_edges.at(recovery_edge);
    Quantity road_ore=0,iron=0;
    for(const auto& [id,cargo]:trade.daily_shipments)
        if(cargo.buyer==campaign_buyer&&cargo.good=="ore"&&
           cargo.destination==law_region&&!cargo.path_edges.empty()&&
           cargo.path_edges.front()==recovery_edge)
            road_ore=phaseb::add_checked(road_ore,cargo.quantity);
    for(const auto& run:industry.state().actual_production_runs)
        if(run.recipe==campaign_iron_method)
            iron=phaseb::add_checked(iron,run.batches);
    const auto cash=[&](phaseb::Id partition) {
        return c.cash(trial_worker_wallet(c,law_slice(c,partition)));
    };
    out<<R"(,"supply_recovery":{"route":)"
       <<json_string(operating(rail)?"rail":operating(road)?"road":"closed")
       <<R"(,"road_in_transit_ore":)"<<road_ore
       <<R"(,"road_freight_paid":)"<<c.cash(recovery_carrier)
       <<R"(,"smelter_receipts":)"<<c.firm_finance(campaign_buyer).receipts
       <<R"(,"iron_batches":)"<<iron
       <<R"(,"ore_stock":)"<<c.stock(campaign_buyer,law_region,"ore")
       <<R"(,"artisan_cash":)"<<cash(recovery_artisan)
       <<R"(,"smelter_worker_cash":)"<<cash(recovery_smelter_worker)<<'}';
}

void steel_chain_status(std::ostringstream& out,const daily::World& world) {
    const auto& industry=world.engine().base().core();
    const auto& d=industry.state();
    const auto& c=industry.core();
    const auto mill=public_steel_seller("A");
    const auto& recipe=d.recipes.at(steel_mill_method);
    Quantity batches=0;
    for(const auto& run:d.actual_production_runs)
        if(run.recipe==recipe.id)batches=phaseb::add_checked(batches,run.batches);
    const auto work=[&](std::string_view good,const std::vector<phased::Input>& goods) {
        Quantity used=0;
        for(const auto& row:goods)
            if(row.good==good)used=phaseb::add_checked(used,row.per_unit);
        return phaseb::mul_checked(batches,used);
    };
    const auto worker_cash=[&](phaseb::Id partition) {
        return c.cash(trial_worker_wallet(c,law_slice(c,partition)));
    };
    out<<R"(,"steel_chain":{"coal_mined":)"<<d.resource_sites.at(steel_coal_source).cumulative_output
       <<R"(,"coal_stock":)"<<c.stock(steel_coal_owner,law_region,"coal")
       <<R"(,"coal_receipts":)"<<c.firm_finance(steel_coal_owner).receipts
       <<R"(,"coal_miner_cash":)"<<worker_cash(steel_coal_worker)
       <<R"(,"mill_coal_stock":)"<<c.stock(mill,law_region,"coal")
       <<R"(,"mill_iron_stock":)"<<c.stock(mill,law_region,"iron")
       <<R"(,"mill_coal_used":)"<<work("coal",recipe.inputs)
       <<R"(,"mill_iron_used":)"<<work("iron",recipe.inputs)
       <<R"(,"mill_worker_cash":)"<<worker_cash(steel_mill_worker)
       <<R"(,"builder_worker_cash":)"<<worker_cash(steel_builder_worker)
       <<R"(,"steel_batches":)"<<batches
       <<R"(,"steel_produced":)"<<work("steel",recipe.outputs)
       <<R"(,"steel_stock":)"<<c.stock(mill,law_region,"steel")
       <<R"(,"steel_receipts":)"<<c.firm_finance(mill).receipts<<'}';
}

void campaign_supply_status(std::ostringstream& out,const daily::World& world) {
    if(!has_campaign_supply(world))return;
    const auto& domain=world.engine().base().core();
    const auto& c=domain.core();
    const auto& factory=public_offer("A",law_region,true);
    const auto& factory_id=factory.project.target_site;
    Quantity iron_batches=0,tools_batches=0,tool_buyer_batches=0,mill_batches=0;
    for(const auto& run:domain.state().actual_production_runs) {
        if(run.recipe==campaign_iron_method)
            iron_batches=phaseb::add_checked(iron_batches,run.batches);
        else if(run.recipe==factory.recipe.id)
            tools_batches=phaseb::add_checked(tools_batches,run.batches);
        else if(run.recipe==campaign_tool_buyer_recipe)
            tool_buyer_batches=phaseb::add_checked(tool_buyer_batches,run.batches);
        else if(run.recipe==campaign_mill_method)
            mill_batches=phaseb::add_checked(mill_batches,run.batches);
    }
    const auto known_material=[&](const std::string& good) {
        if(c.stock("A",law_region,good)>0)return true;
        return std::any_of(c.physical_inventory().begin(),c.physical_inventory().end(),
            [&](const auto& item) {
                const auto& key=item.first;
                return key.region_id==law_region&&key.good_id==good&&
                       item.second>0&&c.has_actor(key.holder_id);
            });
    };
    const auto reason=!c.facilities().contains(factory_id)?"construction":
                      c.phase_d_workforce("A")<=0?"staff":
                      !known_material("iron")?"iron":!known_material("wood")?"wood":"none";
    const auto worker=law_slice(c,campaign_factory_worker);
    out<<R"(,"supply_chain":{"ore_stock":)"<<c.stock(campaign_buyer,law_region,"ore")
       <<R"(,"iron_stock":)"<<c.stock(campaign_buyer,law_region,"iron")
       <<R"(,"factory_iron_stock":)"<<c.stock("A",law_region,"iron")
       <<R"(,"factory_wood_stock":)"<<c.stock("A",law_region,"wood")
       <<R"(,"tools_stock":)"<<c.stock("A",law_region,"tools")
       <<R"(,"wood_seller_stock":)"<<c.stock(campaign_wood_seller,law_region,"wood")
       <<R"(,"wood_seller_cash":)"<<c.cash(campaign_wood_seller)
       <<R"(,"smelter_cash":)"<<c.cash(campaign_buyer)
       <<R"(,"smelter_receipts":)"<<c.firm_finance(campaign_buyer).receipts
       <<R"(,"factory_worker_cash":)"<<c.cash(trial_worker_wallet(c,worker))
       <<R"(,"iron_batches":)"<<iron_batches<<R"(,"tools_batches":)"<<tools_batches
       <<R"(,"tools_waiting_for":)"<<json_string(reason);
    if(has_campaign_workshop(world)) {
        const auto shop_tools=c.stock(campaign_tool_buyer,law_region,"tools");
        // The authored shop starts with no tools and can only buy this
        // maker's output. Its sole recipe consumes one tool per actual run.
        out<<R"(,"tools_sold":)"<<phaseb::add_checked(shop_tools,tool_buyer_batches)
           <<R"(,"tool_buyer_cash":)"<<c.cash(campaign_tool_buyer)
           <<R"(,"tool_buyer_tools_stock":)"<<shop_tools
           <<R"(,"tool_buyer_output_stock":)"<<c.stock(campaign_tool_buyer,law_region,campaign_fittings)
           <<R"(,"tool_buyer_batches":)"<<tool_buyer_batches;
        if(campaign_household_order(world)) {
            // This shop makes only fittings and the authored household is
            // their sole buyer. Actual receipts at the immutable unit quote
            // give the count even after Stage7 consumed the delivered stock.
            const auto receipts=c.firm_finance(campaign_tool_buyer).receipts;
            out<<R"(,"household_fittings_bought":)"<<receipts/campaign_fitting_price
               <<R"(,"fittings_sales_receipts":)"<<receipts;
        }
        if(has_campaign_board_vendor(world)) {
            const auto board_stock=c.stock(campaign_tool_buyer,law_region,campaign_boards);
            // The workshop starts with one board, buys its only replacements
            // from this mill, and consumes one per fitting. Raw timber resale
            // is not a board receipt; report only the reconciled board units.
            const auto board_receipts=has_campaign_timber(world)?
                phaseb::mul_checked(phaseb::add_checked(board_stock,tool_buyer_batches)-1,
                                    campaign_board_price):
                c.firm_finance(campaign_board_vendor).receipts;
            out<<R"(,"board_vendor_stock":)"<<c.stock(campaign_board_vendor,law_region,campaign_boards)
               <<R"(,"board_vendor_receipts":)"<<board_receipts
               <<R"(,"workshop_board_stock":)"<<board_stock;
        }
    }
    if(has_campaign_timber(world)) {
        // No opening wood and the named logger is the only wood source.
        // Each mill/tool batch used one unit; the rest is current paid
        // stock, net of any resale rather than a gross market history.
        const auto paid_wages=[&](phaseb::Id partition) {
            return c.cash(trial_worker_wallet(c,law_slice(c,partition)));
        };
        out<<R"(,"logs_harvested":)"<<domain.state().resource_sites.at(campaign_forest).cumulative_output
           <<R"(,"logger_receipts":)"<<c.firm_finance(campaign_wood_seller).receipts
           <<R"(,"logger_worker_cash":)"<<paid_wages(campaign_logger_worker)
           <<R"(,"mill_worker_cash":)"<<paid_wages(campaign_mill_worker)
           <<R"(,"mill_boards_produced":)"<<mill_batches
           <<R"(,"mill_wood_bought":)"<<phaseb::add_checked(mill_batches,c.stock(campaign_board_vendor,law_region,"wood"))
           <<R"(,"toolworks_wood_bought":)"<<phaseb::add_checked(tools_batches,c.stock("A",law_region,"wood"));
        if(is_balanced_timber(world)) {
            const auto logger=c.firm_finance(campaign_wood_seller);
            const auto mill=c.firm_finance(campaign_board_vendor);
            const auto workshop=c.firm_finance(campaign_tool_buyer);
            const auto& forest=domain.state().resource_sites.at(campaign_forest);
            out<<R"(,"wood_price":)"<<c.market(law_region,"wood").price
               <<R"(,"forest_biomass":)"<<forest.standing_biomass
               <<R"(,"mill_cash":)"<<mill.cash
               <<R"(,"workshop_worker_cash":)"<<paid_wages(campaign_workshop_worker)
               <<R"(,"logger_wage_arrears":)"<<logger.outstanding_wages
               <<R"(,"mill_wage_arrears":)"<<mill.outstanding_wages
               <<R"(,"workshop_wage_arrears":)"<<workshop.outstanding_wages
               <<R"(,"timber_private_loans":)"<<phaseb::add_checked(logger.outstanding_bank_loan,
                    phaseb::add_checked(mill.outstanding_bank_loan,workshop.outstanding_bank_loan));
        }
    }
    out<<'}';
}

std::string day_label(std::int64_t day) {
    const auto date=daily::from_day_index(day);
    std::ostringstream out;
    out<<std::setfill('0')<<std::setw(4)<<date.year<<'-'<<std::setw(2)<<date.month
       <<'-'<<std::setw(2)<<date.day;
    return out.str();
}

void law_status(std::ostringstream& out,const phasec::IntegratedWorld& c,bool education,
                const char* scenario=nullptr) {
    using phasec::P2BillStatus;
    const auto* bill_id=education?education_bill:law_bill;
    const auto bill=c.p2_bills().find(bill_id);
    const auto process=c.p2_enactments().find(bill_id);
    const auto result=c.country_elections().find("A");
    const auto phase=[&] {
        if(bill==c.p2_bills().end())return "available";
        switch(bill->second.status) {
            case P2BillStatus::submitted:return "submitted";
            case P2BillStatus::approved:return "approved";
            case P2BillStatus::promulgated:return "promulgated";
            case P2BillStatus::effective:return "effective";
            case P2BillStatus::rejected:return "rejected";
        }
        return "rejected";
    }();
    const bool ready=bill!=c.p2_bills().end()&&
        bill->second.status==P2BillStatus::submitted&&c.p2_enactment_ready(bill_id)&&
        !c.p4_parliament_dissolved("A")&&result!=c.country_elections().end();
    const auto next=process==c.p2_enactments().end()?-1:process->second.next_review_day;
    const auto effective=bill==c.p2_bills().end()?-1:bill->second.effective_day;
    out<<",\"scenario\":"<<json_string(scenario?scenario:education?education_trial:law_trial);
    if(!education)
        out<<",\"minimum_monthly_contract_wage\":"<<c.p2_rule("A","A",
            phasec::P2ClauseKind::minimum_monthly_contract_wage).value_or(0)
           <<",\"employer_cash\":"<<c.cash(law_employer);
    out       <<",\"law_bill\":{\"phase\":"<<json_string(phase)
       <<",\"vote_ready\":"<<(ready?"true":"false")
       <<",\"next_review\":"<<(next<0?"null":json_string(day_label(next)))
       <<",\"effective_date\":"<<(effective<0?"null":json_string(day_label(effective)))
       <<",\"threshold\":"<<c.government("A").quorum<<",\"seats\":[";
    bool first=true;
    if(result!=c.country_elections().end())
        for(const auto& [party,seats]:result->second.seats) {
            if(!first)out<<',';
            first=false;
            out<<"{\"party\":"<<json_string(party)<<",\"seats\":"<<seats<<'}';
        }
    out<<"]}";
    if(education) {
        People primary=0,comparison=0;
        phasec::Money staff_cash=0;
        std::set<std::string> staff_wallets;
        for(const auto& [id,row]:c.people().slices()) {
            const auto& pop=c.people();
            const auto& d=pop.demographic(row.key.demographic);
            if(d.birth_month>=23904&&d.birth_month<23916&&
               pop.education(pop.economic(row.key.economic).education).school>=phaseb::School::primary) {
                if(d.region==education_home)primary+=row.count;
                else if(d.region==education_compare)comparison+=row.count;
            }
            if(const auto* job=pop.job(id);job&&job->employer==law_employer)
                staff_wallets.insert(trial_worker_wallet(c,id));
        }
        for(const auto& wallet:staff_wallets)staff_cash+=c.cash(wallet);
        const auto capacity=c.p1_institution_capacity(education_school);
        out<<",\"education\":{\"usable_slots\":"<<capacity.usable_slots
           <<",\"access_ppm\":"<<c.regional_effect_ppm("A",phasec::P1InstitutionKind::education,
                                                        "state_education_access_add",education_home)
           <<",\"comparison_access_ppm\":"<<c.regional_effect_ppm("A",phasec::P1InstitutionKind::education,
                                                        "state_education_access_add",education_compare)
           <<",\"local_staff\":"<<capacity.employed_staff
           <<",\"school_primary\":"<<primary<<",\"comparison_primary\":"<<comparison
           <<",\"operator_cash\":"<<c.cash(law_employer)<<",\"staff_cash\":"<<staff_cash<<"}}";
        return;
    }
    out<<",\"workers\":[";
    first=true;
    for(const auto partition:law_worker_partitions) {
        const auto worker=law_slice(c,partition);
        if(!first)out<<',';
        first=false;
        const auto* job=c.people().job(worker);
        out<<"{\"contract_wage\":"<<(job?std::to_string(job->wage_per_month):"null")
           <<",\"cash\":"<<c.cash(trial_worker_wallet(c,worker))<<'}';
    }
    out<<"]}";
}

void advance_panel_day(p0::DailyGame& game,phasegh::World::Plan plan={}) {
    // Opening association is authored scenario setup using actual POP
    // membership. A player bill never creates or changes its own supporters.
    const bool opening=game.world().date()==daily::Date{2000,1,1};
    if(opening&&is_campaign_world(game.world())) {
        // Opening scenario financing, not a future AI policy decision. The
        // ordinary B provider spends the real deposit under the same budget.
        plan[1].insert(plan[1].begin(),[](phasegh::Stage& stage) {
            stage.phase_c().borrow_country_budget_from_bank("B",100);
        });
    }
    if(opening&&is_law_world(game.world()))
        plan[9].insert(plan[9].begin(),[](phasegh::Stage& stage) {
            auto& c=stage.phase_c();
            const auto cohort=law_slice(c,law_voter_partition);
            c.join_interest_group(cohort,law_backers,c.people().slice(cohort).count);
        });
    game.advance_day(plan);
}

void propose_campaign_ore_pact(p0::DailyGame& game) {
    phasegh::World::Plan plan;
    plan[9].push_back([](phasegh::Stage& stage) {
        phasegh::TreatyClause exemption;
        exemption.id=campaign_ore_pact_clause;
        exemption.kind=phasegh::ClauseKind::tariff_exemption;
        exemption.obligor="A";exemption.beneficiary="B";exemption.good=trial_good;
        stage.propose_treaty_package(campaign_ore_pact,{"A","B"},{exemption},
                                    "A",stage.phase_c().executive_head("A"));
    });
    advance_panel_day(game,std::move(plan));
}

void law_action(p0::DailyGame& game,std::string_view command,std::string_view arg) {
    if(!is_law_world(game.world()))
        throw std::invalid_argument("this command requires the elected law trial");
    phasegh::World::Plan plan;
    const auto today=game.world().day_index();
    const bool education=is_education_world(game.world());
    if(command=="law-hire") {
        if(education||is_campaign_world(game.world()))
            throw std::invalid_argument("law-hire is a wage trial fixture only");
        if(!arg.empty())throw std::invalid_argument("law-hire takes no arguments");
        // Protocol regression fixture only, not a strategy control.
        const auto& opening=game.world().engine().base().core().core();
        const auto found=std::find_if(law_worker_partitions.begin(),law_worker_partitions.end(),
            [&](auto partition){return opening.people().job(law_slice(opening,partition))==nullptr;});
        if(found==law_worker_partitions.end())
            throw std::invalid_argument("all fixture workers have jobs");
        const auto worker=law_slice(opening,*found);
        const auto date=game.world().date();
        const int days=daily::days_in_month(date.year,date.month);
        plan[2].push_back([worker,date,days](phasegh::Stage& stage) {
            auto& c=stage.phase_c();
            const auto floor=c.p2_rule("A","A",
                phasec::P2ClauseKind::minimum_monthly_contract_wage).value_or(0);
            const auto wage=std::max(opening_contract_wage,floor);
            const auto due=daily_budget::increment(wage,date.day,days);
            if(due<=0||c.phase_d_cash_available(law_employer)<due)
                throw std::invalid_argument("fixture employer cannot fund the new contract");
            c.hire(worker,1,law_employer,wage);
        });
        // P0 Stage5 discovers today's new contracts and settles them once.
    } else {
        if((command=="bill-approve")==arg.empty()||arg.find_first_of(" \t")!=arg.npos)
            throw std::invalid_argument("bill approval requires one elected party");
        plan[9].push_back([command=std::string(command),arg=std::string(arg),today,education](phasegh::Stage& stage) {
            using namespace phasec;
            auto& c=stage.phase_c();
            if(!c.country_elections().contains("A")||c.p4_parliament_dissolved("A"))
                throw std::invalid_argument("the elected legislature is not in office");
            const auto* bill_id=education?education_bill:law_bill;
            if(command=="bill-introduce") {
                P2Bill proposal;
                proposal.id=bill_id;proposal.country="A";
                proposal.proposer=c.executive_head("A");
                proposal.legal_basis="trial:ordinary-parliamentary-bill";
                if(education)
                    proposal.proposed_base={"EDU-PUBLIC-STATUTE","A","education_system",
                        "national","public_schools","trial:public-school-statute"};
                else proposal.proposed_base={"LAW-WAGE-STATUTE","A",law_domain,"national",law_choice,
                    "trial:minimum-monthly-contract-wage",P2NormTier::statute,
                    {{"contract-minimum","A",P2ClauseKind::minimum_monthly_contract_wage,proposed_floor}}};
                c.p2_submit_bill(std::move(proposal),today);
            } else if(command=="bill-approve") {
                c.p2_approve_bill(bill_id,{arg});
            } else {
                c.p2_promulgate_bill(bill_id,c.state_head("A"),today);
            }
        });
    }
    advance_panel_day(game,std::move(plan));
}

void public_build_status(std::ostringstream& out,const p0::DailyGame& game,
        const std::string& tag,bool vote_allowed) {
    const auto& engine=game.world().engine();
    const auto& core=engine.base().core().core();
    if(const auto* offer=find_public_offer(game,tag)) {
        const auto& p=offer->project;
        const auto& projects=engine.base().core().state().constructions;
        const auto it=projects.find(p.id);
        const auto* started=it==projects.end()?nullptr:&it->second;
        const auto capacity=started&&started->commissioned
            ?core.facility(p.target_site).capacity:0;
        const auto steel=phaseb::mul_checked(p.work_required,p.material_per_work);
        out<<",\"public_construction\":{\"state\":"
           <<json_string(public_construction_state(started))
           <<",\"invoice\":"<<phaseb::mul_checked(p.work_required,p.cash_price_per_work)
           <<",\"treasury_reserve\":"<<offer->treasury_cash_reserve
           <<",\"steel_required\":"<<steel
           <<",\"steel_purchase_cost\":"<<phaseb::mul_checked(
                steel,core.market(p.region,p.material_good).price)
           <<",\"contractor_steel\":"<<core.stock(p.contractor,p.region,p.material_good)
           <<",\"supplier_receipts\":"<<core.firm_finance(public_steel_seller(tag)).receipts
           <<",\"contractor_receipts\":"<<core.firm_finance(p.contractor).receipts
           <<",\"paid_work\":"<<(started?started->paid_work:0)
           <<",\"invoice_paid\":"<<phaseb::mul_checked(started?started->paid_work:0,
                    p.cash_price_per_work)
           <<",\"commissioned_capacity\":"<<capacity;
        if(offer->elected_appropriation) {
            const bool approved=game.has_public_construction_budget(tag,p.id);
            out<<",\"budget_approval\":"<<json_string(approved?"approved":"available")
               <<",\"budget_vote_allowed\":"<<(!approved&&vote_allowed?"true":"false");
        }
        out<<'}';
    }
}

void campaign_ore_pact_status(std::ostringstream& out,const phasegh::World& engine,
                              const std::string& tag) {
    const auto& treaties=engine.diplomacy().treaties;
    const auto found=treaties.find(campaign_ore_pact);
    const auto* pact=found==treaties.end()?nullptr:&found->second;
    const bool a=pact&&pact->ratifications.contains("A");
    const bool b=pact&&pact->ratifications.contains("B");
    const bool can_propose=!pact&&tag=="A"&&campaign_can_decree_foreign_policy(engine,tag);
    out<<R"(,"ore_trade_pact":{"state":)"
       <<json_string(!pact?"available":pact->active?"active":a&&b?"ratified":"proposed")
       <<R"(,"can_propose":)"<<(can_propose?"true":"false")
       <<R"(,"a_ratified":)"<<(a?"true":"false")
       <<R"(,"b_ratified":)"<<(b?"true":"false")
       <<R"(,"effective_date":)"<<(a&&b?json_string(month_opening(pact->effective_month)):"null")
       <<'}';
}

void current_conflict_status(std::ostringstream& out,const phasegh::DiplomacyState& diplomacy,
                             const std::string& tag) {
    out<<",\"wars\":[";
    bool first=true;
    for(const auto& [opponent,state]:play_status::current_conflicts(diplomacy,tag)) {
        if(!first)out<<',';
        first=false;
        out<<"{\"opponent\":"<<json_string(opponent)
           <<",\"state\":"<<json_string(state)<<'}';
    }
    out<<']';
}

void fiscal_status(std::ostringstream& out,const phasec::CountryFiscalView& fiscal,
                   const phasegh::TradeState& trade) {
    out<<",\"treasury\":"<<fiscal.cash
       <<",\"revenue\":"<<fiscal.realized_revenue
       <<",\"expenditure\":"<<fiscal.realized_expenditure
       <<",\"debt\":"<<fiscal.total_debt();
    if(const auto& observed=fiscal.recent_seven_days)
        out<<",\"recent_operating_flow\":{\"days\":7,\"revenue\":"<<observed->revenue
           <<",\"expenditure\":"<<observed->expenditure<<'}';
    if(fiscal.unpaid_treasury_wages>0)
        out<<",\"unpaid_treasury_wages\":"<<fiscal.unpaid_treasury_wages;
    if(fiscal.unpaid_bank_interest>0)
        out<<",\"unpaid_bank_interest\":"<<fiscal.unpaid_bank_interest;
    if(fiscal.consumption_tax_revenue>0)
        out<<",\"consumption_tax_revenue\":"<<fiscal.consumption_tax_revenue;
    if(fiscal.dividend_tax_revenue>0)
        out<<",\"dividend_tax_revenue\":"<<fiscal.dividend_tax_revenue;
    if(fiscal.minting_revenue>0)
        out<<",\"minting_revenue\":"<<fiscal.minting_revenue;
    if(fiscal.weekly_base_minting>0)
        out<<",\"weekly_base_minting\":"<<fiscal.weekly_base_minting;
    // Customs already credits C's ordinary revenue account. The existing
    // paid receipts only break out that total; they never add to it.
    phasec::Money tariff_revenue=0;
    for(const auto& receipt:trade.customs)
        if(receipt.importer==fiscal.country&&receipt.treasury==fiscal.treasury)
            tariff_revenue=phaseb::add_checked(tariff_revenue,receipt.paid);
    if(tariff_revenue>0)out<<",\"tariff_revenue\":"<<tariff_revenue;
}

void politics_status(std::ostringstream& out,const daily::World& w,const std::string& tag) {
    const auto& c=w.engine().base().core().core();
    if(!c.has_cabinet(tag))return;
    const auto& order=c.p1_constitution(tag);
    const auto& g=c.government(tag);
    const auto& coalition=c.p1_coalition(tag);
    const auto court=c.p1_judiciary_view(tag);
    const auto legislature=c.p1_legislative_powers(tag);
    const bool player=!(is_campaign_world(w)&&tag!="A");
    const auto flag=[](bool b){return b?"true":"false";};
    out<<R"(,"politics":{"government":)"<<static_cast<int>(order.governance)
       <<R"(,"power":)"<<static_cast<int>(order.power)
       <<R"(,"legislature":)"<<static_cast<int>(order.legislature)
       <<R"(,"veto":)"<<static_cast<int>(legislature.veto)
       <<R"(,"judiciary":)"<<(court.defined_by_law?static_cast<int>(court.kind):-1)
       <<R"(,"head":)"<<json_string(c.state_head(tag))
       <<R"(,"executive":)"<<json_string(c.executive_head(tag))
       <<R"(,"separate":)"<<flag(c.separate_executive(tag))
       <<R"(,"caretaker":)"<<flag(coalition.caretaker)
       <<R"(,"can_confirm":)"<<flag(player&&c.can_confirm_cabinet(tag,w.day_index()))
       <<R"(,"read_only":)"<<flag(!player)
       <<R"(,"confidence":)"<<flag(c.p1_authority(tag).assembly_confidence_required)
       <<R"(,"legitimacy":)"<<c.p1_legitimacy(tag).score
       <<R"(,"dissolved":)"<<flag(c.p4_parliament_dissolved(tag))
       <<R"(,"competition":)"<<static_cast<int>(c.p4_competition(tag).pattern)
       <<R"(,"quorum":)"<<g.quorum<<R"(,"total":)"<<g.chamber_seats;
    const auto seats=[&](const auto& counts){
        bool first=true;
        for(const auto& [id,n]:counts) {
            if(!first)out<<',';
            first=false;
            out<<json_string(id)<<':'<<n;
        }
    };
    out<<R"(,"ruling":[)";
    bool first=true;
    for(const auto& party:coalition.ruling_parties) {
        if(!first)out<<',';
        first=false;
        out<<json_string(party);
    }
    out<<R"(],"seats":{)";
    if(c.country_elections().contains(tag))seats(c.country_election(tag).seats);
    out<<R"(},"polls":[)";
    first=true;
    for(const auto& [id,poll]:c.p4_contests()) {
        if(poll.country!=tag||!poll.active)continue;
        if(!first)out<<',';
        first=false;
        out<<R"({"office":)"<<static_cast<int>(poll.office)
           <<R"(,"method":)"<<static_cast<int>(poll.method)
           <<R"(,"term":)"<<poll.term_months<<R"(,"date":)"<<json_string(day_label(poll.next_poll_day))
           <<R"(,"seats":{)";
        if(c.p4_nonparliament_results().contains(id))seats(c.p4_nonparliament_results().at(id).seats);
        out<<"}}";
    }
    out<<R"(],"ministries":{)";
    first=true;
    for(const auto& p:phasec::portfolios) {
        const auto v=c.ministry(tag,std::string(p.id));
        if(!first)out<<',';
        first=false;
        const auto* history=c.career(v.holder);
        const auto tenure=history&&history->days.contains(v.id)?history->days.at(v.id):0;
        out<<json_string(v.id)<<R"(:{"law":)"<<json_string(v.law)
           <<R"(,"tenure":)"<<tenure
           <<R"(,"enabled":)"<<flag(v.enabled)<<R"(,"holder":)"<<json_string(v.holder)
           <<R"(,"pending":)"<<json_string(v.pending)
           <<R"(,"can_replace":)"<<flag(player&&v.can_replace)
           <<R"(,"name":)"<<json_string(v.name.ministry)
           <<R"(,"title":)"<<json_string(v.name.title)
           <<R"(,"short_title":)"<<json_string(v.name.short_title)
           <<R"(,"work":)"<<flag(v.has_work)<<R"(,"law_ok":)"<<flag(v.law_ok)
           <<R"(,"researched":)"<<flag(v.researched)<<R"(,"study":)"<<json_string(v.study)
           <<R"(,"parent":)"<<json_string(v.parent)<<R"(,"owner":)"<<json_string(v.owner)
           <<R"(,"duties":)"<<json_string(v.duties)<<R"(,"organization":)"<<json_string(v.organization)
           <<R"(,"can_organize":)"<<flag(player&&v.can_organize)
           <<R"(,"traits":)"<<json_string(v.traits)<<R"(,"effects":)"<<json_string(v.effects)
           <<R"(,"eligible":)"<<v.eligible<<R"(,"operation":)"<<v.operation_ppm
           <<R"(,"served":)"<<v.served<<R"(,"capacity":)"<<v.capacity
           <<R"(,"choices":[)";
        bool comma=false;
        for(const auto& person:v.choices) {
            const auto& profile=c.p1_characters().at(person.person);
            if(comma)out<<',';
            comma=true;
            out<<R"({"id":)"<<json_string(person.person)<<R"(,"party":)"<<json_string(person.party)
               <<R"(,"group":)"<<json_string(person.group)<<R"(,"traits":)"<<json_string(person.traits)
               <<R"(,"ideology":)"<<json_string(profile.ideology)
               <<R"(,"popularity":)"<<profile.popularity_ppm
               <<R"(,"aligned":)"<<person.alignment<<R"(,"allied":)"<<flag(person.allied)
               <<R"(,"effects":)"<<json_string(person.effects)
               <<R"(,"legitimacy_delta":)"<<person.legitimacy_delta<<'}';
        }
        out<<"]}";
    }
    out<<"}}";
}

std::string panel_status(const p0::DailyGame& game,const std::string& tag) {
    const auto& world=game.world();
    const auto& engine=world.engine();
    const auto& core=engine.base().core().core();
    const auto fiscal=core.country_fiscal(tag);
    const auto date=world.date();
    std::ostringstream out;
    out<<"{\"country\":"<<json_string(tag)<<",\"date\":\""
       <<std::setfill('0')<<std::setw(4)<<date.year<<'-'<<std::setw(2)<<date.month
       <<'-'<<std::setw(2)<<date.day<<"\""
       <<",\"commit\":"<<engine.commit_id();
    fiscal_status(out,fiscal,engine.commerce());
    politics_status(out,world,tag);
    if(national_world(world)){
        national_status(out,core,world);
        return out.str();
    }
    if(economy_world(world)) {
        economy_status(out,world);
        return out.str();
    }
    if(is_staples_world(world)) {
        staples_status(out,world);
        return out.str();
    }
    if(is_expansion_world(world)) {
        expansion_status(out,world);
        return out.str();
    }
    if(is_campaign_world(world)) {
        const std::string other(other_country(tag));
        const auto sibling=core.country_fiscal(other);
        const auto pending=core.pending_country_tax(tag);
        const auto sibling_pending=core.pending_country_tax(other);
        const auto ready=[&] {
            if(tag!="A"||core.p4_parliament_dissolved("A"))return false;
            const auto actual=core.country_elections().find("A");
            if(actual==core.country_elections().end())return false;
            const auto quorum=core.government("A").quorum;
            return std::any_of(actual->second.seats.begin(),actual->second.seats.end(),
                [&](const auto& party){return party.second>=quorum;});
        }();
        Quantity transit=0;
        for(const auto& [id,cargo]:engine.commerce().daily_shipments)
            if(cargo.buyer==campaign_buyer&&cargo.destination==law_region&&cargo.good=="ore")
                transit=phaseb::add_checked(transit,cargo.quantity);
        const auto household_cash=[&](const std::string& nation) {
            const auto id=nation=="A"?law_slice(core,law_worker_partitions.front()):
                                      law_slice(core,campaign_worker_b,campaign_region_b);
            return core.cash(trial_worker_wallet(core,id));
        };
        out<<",\"player_country\":\"A\",\"can_act\":"<<(tag=="A"?"true":"false")
           <<",\"campaign_tax_allowed\":"<<(ready&&!pending?"true":"false")
           <<",\"income_tax_ppm\":"<<fiscal.income_tax_ppm
           <<",\"pending_income_tax_ppm\":"<<(pending?std::to_string(pending->second):"null")
           <<",\"pending_income_tax_date\":"<<(pending?json_string(month_opening(pending->first)):"null")
           <<",\"household_cash\":"<<household_cash(tag)
           <<",\"peer_country\":"<<json_string(other)
           <<",\"peer_is_player\":"<<(core.p1_is_player_country(other)?"true":"false")
           <<",\"peer_treasury\":"<<sibling.cash<<",\"peer_revenue\":"<<sibling.realized_revenue
           <<",\"peer_debt\":"<<sibling.total_debt()
           <<",\"peer_household_cash\":"<<household_cash(other)
           <<",\"peer_income_tax_ppm\":"<<sibling.income_tax_ppm
           <<",\"peer_pending_income_tax_ppm\":"
           <<(sibling_pending?std::to_string(sibling_pending->second):"null")
           <<",\"peer_pending_income_tax_date\":"
           <<(sibling_pending?json_string(month_opening(sibling_pending->first)):"null")
           <<",\"public_program_paid\":"<<core.cash(tag=="A"?campaign_program_a:campaign_program_b)
           <<",\"peer_public_program_paid\":"<<core.cash(other=="A"?campaign_program_a:campaign_program_b)
           <<",\"delivered_ore\":"<<core.stock(campaign_buyer,law_region,"ore")
           <<",\"in_transit_ore\":"<<transit
           <<",\"supplier_cash\":"<<core.cash(campaign_seller)
           <<",\"carrier_cash\":"<<core.cash(campaign_carrier);
        if(is_supply_recovery(world))supply_recovery_status(out,world);
        if(is_steel_campaign(world))steel_chain_status(out,world);
        if(is_ore_pact_campaign(world)) {
            campaign_ore_pact_status(out,engine,tag);
            current_conflict_status(out,engine.diplomacy(),tag);
        }
        if(tag=="A") {
            if(can_order_campaign_ore_tariff(world)) {
                const auto& diplomacy=engine.diplomacy();
                const auto rate=diplomacy.tariffs.find({tag,trial_good});
                const auto cap=core.p2_rule(tag,tag,
                    phasec::P2ClauseKind::maximum_import_tariff_ppm).value_or(1'000'000);
                phasec::Money duty=0;
                for(const auto& receipt:engine.commerce().customs)
                    if(receipt.importer==tag&&receipt.good==trial_good)
                        duty=phaseb::add_checked(duty,receipt.paid);
                const bool can_decree=campaign_can_decree_foreign_policy(engine,tag);
                out<<",\"campaign_ore_tariff_allowed\":"<<(can_decree?"true":"false")
                   <<",\"tariff_ppm\":"<<(rate==diplomacy.tariffs.end()?0:rate->second.ppm)
                   <<",\"max_tariff_ppm\":"<<cap<<",\"paid_duty\":"<<duty;
            }
            if(is_elected_budget_campaign(world)&&core.has_elected_civilian_spending_cap_authority(tag)) {
                const auto cap=core.civilian_spending_cap(tag);
                const auto reserved=core.pending_civilian_spending_cap(tag);
                out<<",\"campaign_spending_cap_allowed\":"<<(ready&&!reserved?"true":"false")
                   <<",\"campaign_spending_cap_max\":"<<campaign_public_program_limit
                   <<",\"civilian_spending_cap\":"<<(cap?std::to_string(*cap):"null")
                   <<",\"pending_civilian_spending_cap\":"<<(reserved?std::to_string(reserved->second):"null")
                   <<",\"pending_civilian_spending_date\":"
                   <<(reserved?json_string(month_opening(reserved->first)):"null");
            }
            campaign_supply_status(out,world);
            public_build_status(out,game,tag,ready);
            law_status(out,core,false,campaign_scenario);
        }
        else out<<",\"scenario\":"<<json_string(campaign_scenario)<<'}';
        return out.str();
    }
    if(is_law_world(world)) {
        law_status(out,core,is_education_world(world));
        return out.str();
    }
    if(tag==country) {
        const auto& industry=engine.base().core().state();
        Quantity per_batch=0,batches=0;
        for(const auto& input:industry.recipes.at(mill_recipe).inputs)
            if(input.good=="ore")per_batch=phaseb::add_checked(per_batch,input.per_unit);
        for(const auto& run:industry.actual_production_runs)
            if(run.recipe==mill_recipe)batches=phaseb::add_checked(batches,run.batches);
        if(per_batch<=0)throw std::invalid_argument("industry trial requires an ore input");
        const auto ore=core.stock(producer,region,"ore");
        out<<",\"scenario\":"<<json_string(industry_scenario)
           <<",\"ore_stock\":"<<ore<<",\"ore_per_batch\":"<<per_batch
           <<",\"food_stock\":"<<core.stock(producer,region,"food")
           <<",\"production_batches\":"<<batches
           <<",\"ore_insufficient\":"<<(ore<per_batch?"true":"false")
           <<",\"public_works_cash\":"<<core.cash(works)<<'}';
        return out.str();
    }
    if(budget_world(world)) {
        const auto cap=core.civilian_spending_cap(tag);
        const auto change=core.pending_civilian_spending_cap(tag);
        out<<",\"scenario\":"<<json_string(budget_scenario)
           <<",\"civilian_spending_cap\":"<<(cap?std::to_string(*cap):"null")
           <<",\"pending_civilian_spending_cap\":"<<(change?std::to_string(change->second):"null")
           <<",\"pending_civilian_spending_date\":"<<(change?json_string(month_opening(change->first)):"null")
           <<",\"public_program_paid\":"<<program_receipts(core,tag)
           <<",\"peer_public_program_paid\":"<<program_receipts(core,std::string(other_country(tag)));
        public_build_status(out,game,tag,false);

    }
    const auto& commerce=engine.commerce();
    const auto& tariffs=engine.diplomacy().tariffs;
    const auto region=trial_region(tag);
    const auto cap=core.p2_rule(tag,tag,
        phasec::P2ClauseKind::maximum_import_tariff_ppm).value_or(1'000'000);
    const auto rate=tariffs.find({tag,trial_good});
    const auto pending=core.pending_country_tax(tag);
    const auto law=core.p2_laws().find("TRIAL-CUSTOMS-"+tag);
    const auto law_label=law!=core.p2_laws().end()&&core.p2_is_active_base(law->first)
        ?law->first:"";
    phasec::Money duty=0;
    for(const auto& receipt:commerce.customs)
        if(receipt.importer==tag&&receipt.good==trial_good)
            duty=phaseb::add_checked(duty,receipt.paid);
    Quantity transit=0;
    for(const auto& [id,cargo]:commerce.daily_shipments)
        if(cargo.buyer==trial_buyer&&cargo.destination==region&&cargo.good==trial_good)
            transit=phaseb::add_checked(transit,cargo.quantity);
    out<<",\"tariff_ppm\":"<<(rate==tariffs.end()?0:rate->second.ppm)
       <<",\"max_tariff_ppm\":"<<cap
       <<",\"income_tax_ppm\":"<<fiscal.income_tax_ppm
       <<",\"pending_income_tax_ppm\":"<<(pending?std::to_string(pending->second):"null")
       <<",\"pending_income_tax_date\":"<<(pending?json_string(month_opening(pending->first)):"null")
       <<",\"law\":"<<json_string(law_label)
       <<",\"ore_price\":"<<core.market(region,trial_good).price
       <<",\"paid_duty\":"<<duty
       <<",\"delivered_ore\":"<<core.stock(trial_buyer,region,trial_good)
       <<",\"in_transit_ore\":"<<transit;
    current_conflict_status(out,engine.diplomacy(),tag);
    out<<'}';
    return out.str();
}

std::pair<std::string_view,std::string_view> panel_token(std::string_view line) {
    const auto split=line.find_first_of(" \t");
    return {line.substr(0,split),split==line.npos?std::string_view{}:trim(line.substr(split+1))};
}

// Both Play stdin protocols carry checkpoint paths as UTF-8.
fs::path checkpoint_path_utf8(std::string_view value) {
    if(value.empty()||value.find('\0')!=value.npos)
        throw std::invalid_argument("enter a nonempty checkpoint path");
    return fs::path(std::u8string(value.begin(),value.end()));
}

p0::Policies history_policies(const daily::World& world,const history_play::ScenarioSettings& works) {
    p0::Policies result;
    // Most historical starts only supply food. Extra demand comes only from
    // authored trial populations, not from missing campaign markets.
    result.monthly_clothing_units_per_person=0;
    const auto& industry=world.engine().base().core().state();
    if(std::any_of(industry.recipes.begin(),industry.recipes.end(),
        [](const auto& entry){return history_play::copper_trial_recipe(entry.second);}))
        result.household_basket.push_back({"telephones",history_start::copper_trial_household_class,31,2});
    for(const auto& [id,reserve]:works.food_owners)
        result.registered_dividend_reserves.emplace(history_start::food_seller(id),reserve);
    for(const auto& [id,market]:works.job_markets)
        result.job_migration_markets.emplace(world.engine().base().province(id).region,market);
    // Historic job-market starts observe local living conditions. Preserve
    // an older checkpoint which predates the extension and has no samples.
    result.adaptive_households=!works.job_markets.empty()&&
        (world.engine().commit_id()==0||
         !world.engine().base().core().core().living_conditions().empty());
    if(works.freight) {
        const auto& f=*works.freight;
        const auto& geo=world.engine().base();
        phased::ConstructionProject project;
        project.id=f.project();
        project.target_site=f.site();
        project.client=geo.core().core().country_treasury(f.sponsor);
        project.contractor=f.builder();
        project.region=geo.province(f.source).region;
        project.material_good=history_start::freight_material;
        project.work_required=f.work;
        project.material_per_work=project.workers_per_work=1;
        project.cash_price_per_work=f.invoice;
        project.target_capacity=f.monthly_capacity;
        result.public_construction_offers.push_back({project,{},f.reserve,false,"infrastructure",f.edge()});
        result.public_construction_priorities[f.sponsor]={"infrastructure"};
        result.public_construction_daily_caps[f.sponsor]=works.daily_cap;
    }
    return result;
}

bool history_direct_tax(const phasec::IntegratedWorld& core,const std::string& country) {
    return !country.empty()&&core.has_country_treasury(country)&&
           core.country_tax_uses_direct_executive(country);
}

std::string history_panel_status(const p0::DailyGame& game,const std::string& selected,
                                 const history_play::Countries& countries,const history_play::ScenarioSettings& works) {
    const auto& world=game.world();
    const auto date=world.date();
    std::ostringstream out;
    out<<"{\"country\":"<<(selected.empty()?"null":json_string(selected))
       <<",\"date\":\""<<std::setfill('0')<<std::setw(4)<<date.year<<'-'<<std::setw(2)<<date.month
       <<'-'<<std::setw(2)<<date.day<<"\",\"history\":{\"dataset\":"
       <<json_string(world.engine().base().spatial().dataset_hash)<<",\"countries\":[";
    bool comma=false;
    for(const auto& [tag,territory]:countries) {
        (void)territory;
        if(comma)out<<',';
        out<<json_string(tag);
        comma=true;
    }
    out<<"],\"territory\":";
    if(selected.empty())out<<"null";
    else {
        const auto& entry=countries.at(selected);
        out<<"{\"land\":"<<entry.land<<",\"administrations\":"<<entry.administrations
           <<",\"coastal\":"<<entry.coastal<<'}';
    }
    out<<",\"economy\":";
    const auto food=selected.empty()?history_play::FoodOverview{}:
        history_play::food_overview(world,selected);
    if(food.covered_provinces==0)out<<"null";
    else {
        out<<"{\"covered_provinces\":"<<food.covered_provinces
           <<",\"people\":"<<food.people<<",\"household_cash\":"<<food.household_cash
           <<",\"food_stock\":"<<food.food_stock<<",\"seller_cash\":"<<food.seller_cash;
        if(food.mills>0)out<<",\"mills\":"<<food.mills<<",\"grain_stock\":"<<food.grain_stock
                          <<",\"mill_output_this_month\":"<<food.mill_output_this_month;
        if(food.grain_in_transit>0)out<<",\"grain_in_transit\":"<<food.grain_in_transit;
        if(food.farms.sites)
            out<<",\"grain_farm\":{\"sites\":"<<food.farms.sites
               <<",\"harvested\":"<<food.farms.harvested<<",\"saleable\":"<<food.farms.saleable
               <<",\"cash\":"<<food.farms.cash<<'}';
        if(const auto copper=history_play::copper_trial_overview(world,selected))
            out<<",\"copper_telephone\":{\"copper_extracted\":"<<copper->copper_extracted
               <<",\"copper_sale_receipts\":"<<copper->copper_receipts
               <<",\"telephones_made\":"<<copper->telephones_made
               <<",\"telephone_sale_receipts\":"<<copper->telephone_receipts<<'}';
        if(food.prices)
            out<<",\"local_food_prices\":{\"minimum\":"<<food.prices->minimum
               <<",\"maximum\":"<<food.prices->maximum
               <<",\"purchase_gap\":"<<food.prices->purchase_gap<<'}';
        out<<'}';
    }
    out<<'}';
    const auto& core=world.engine().base().core().core();
    if(core.has_country_treasury(selected)) {
        if(core.has_government(selected)) {
            const auto administration=core.p1_bureaucracy(selected);
            if(core.p1_has_office(selected))
                out<<",\"government_office_output\":"<<administration.office_output;
            out<<",\"national_administration\":";
            if(!administration.capacity.complete)out<<"null";
            else {
                out<<"{\"generated\":"<<administration.capacity.generated
                   <<",\"committed\":"<<administration.capacity.committed
                   <<",\"balance\":"<<administration.capacity.balance
                   <<",\"direct_tax_waste_ppm\":"<<administration.tax_waste_ppm<<'}';
            }
        }
        const auto fiscal=core.country_fiscal(selected);
        fiscal_status(out,fiscal,world.engine().commerce());
        if(history_direct_tax(core,selected)) {
            if(core.p1_has_office(selected)) {
                const auto index=static_cast<std::size_t>(core.country_government_wage_level(selected));
                out<<",\"government_wage_level\":"<<json_string(phasec::government_wage_level_names.at(index))
                   <<",\"government_wage_modifier_ppm\":"<<phasec::government_wage_modifier_ppm.at(index)
                   <<",\"government_wage_available_authority\":"<<core.p1_authority_budget(selected).available
                   <<",\"government_wage_prestige_modifier_ppm\":"<<phasec::government_wage_prestige_modifier_ppm.at(index);
            }
            const auto law=core.p2_taxation_choice(selected);
            if(!law.empty()) {
                out<<",\"taxation_law\":"<<json_string(law)
                   <<",\"wage_tax_rates_ppm\":{";
                bool comma_rate=false;
                for(std::size_t i=0;i<phasec::wage_tax_level_names.size();++i) {
                    const auto rate=phasec::canonical_wage_tax_ppm(
                        law,static_cast<phasec::WageTaxLevel>(i));
                    if(!rate)continue;
                    if(comma_rate)out<<',';
                    comma_rate=true;
                    out<<json_string(phasec::wage_tax_level_names[i])<<':'<<*rate;
                }
                out<<'}';
            }
            if(const auto level=core.country_wage_tax_level(selected))
                out<<",\"income_tax_level\":"<<json_string(
                    phasec::wage_tax_level_names.at(static_cast<std::size_t>(*level)));
            const auto goods=core.p1_consumption_tax_choices(selected);
            if(!goods.empty()) {
                out<<",\"consumption_tax\":{\"rate_ppm\":"<<core.p1_consumption_tax_rate(selected)
                   <<",\"authority_available\":"<<core.p1_authority_budget(selected).available
                   <<",\"goods\":[";
                bool comma_good=false;
                for(const auto& [good,option]:goods) {
                    if(comma_good)out<<',';
                    comma_good=true;
                    out<<"{\"good\":"<<json_string(good)<<",\"cost\":"<<option.cost
                       <<",\"active\":"<<(option.active?"true":"false")
                       <<",\"can_add\":"<<(option.can_add?"true":"false")<<'}';
                }
                out<<"]}";
            }
            const auto pending=core.pending_country_tax(selected);
            out<<",\"income_tax_ppm\":"<<fiscal.income_tax_ppm
               <<",\"pending_income_tax_ppm\":"<<(pending?std::to_string(pending->second):"null")
               <<",\"pending_income_tax_date\":"<<(pending?json_string(month_opening(pending->first)):"null");
        }
    }
    if(works.freight&&works.freight->sponsor==selected&&history_direct_tax(core,selected)) {
        const auto& spec=*works.freight;
        const auto& projects=world.engine().base().core().state().constructions;
        const auto p=projects.find(spec.project());
        const bool ordered=p!=projects.end();
        const bool settled=ordered&&p->second.paid_work>=p->second.work_required;
        const auto invoice=phased::product(ordered?1:spec.work,spec.invoice);
        const bool funding_ready=settled||phased::construction_funding_covers(
            core.phase_d_cash_available(core.country_treasury(selected)),
            spec.reserve,invoice);
        out<<",\"public_works\":{\"daily_cap\":"<<works.daily_cap
           <<",\"invoice_per_work\":"<<spec.invoice
           <<",\"funding_ready\":"<<(funding_ready?"true":"false")
           <<",\"invoice_paid\":"<<phased::product(ordered?p->second.paid_work:0,spec.invoice)
           <<",\"required_work\":"<<spec.work
           <<",\"ordered\":"<<(p!=projects.end()?"true":"false")
           <<",\"paid_work\":"<<(p!=projects.end()?p->second.paid_work:0)
           <<",\"commissioned\":"<<(p!=projects.end()&&p->second.commissioned?"true":"false")<<'}';
    }
    const auto& tariffs=world.engine().diplomacy().tariffs;
    const auto grain=tariffs.find({selected,history_start::grain_good});
    if(history_direct_tax(core,selected)&&grain!=tariffs.end()) {
        phasec::Money paid=0;
        for(const auto& receipt:world.engine().commerce().customs)
            if(receipt.importer==selected&&receipt.good==history_start::grain_good)
                paid=phaseb::add_checked(paid,receipt.paid);
        out<<",\"grain_trade\":{\"tariff_ppm\":"<<grain->second.ppm
           <<",\"duties_paid\":"<<paid<<'}';
    }
    return out.str()+"}";
}

void run_panel() {
    struct Session {
        std::string tag;
        p0::DailyGame game;
        history_play::Countries history{};
        history_play::ScenarioSettings works{};
    };
    std::unique_ptr<Session> session;
    std::string last_status="null";
    constexpr std::size_t max_line=32768;
    std::string input;
    for(;;) {
        input.clear();
        bool too_long=false;
        int ch;
        while((ch=std::cin.get())!=EOF&&ch!='\n') {
            if(input.size()<max_line)input+=static_cast<char>(ch);
            else too_long=true;
        }
        if(ch==EOF&&input.empty())break;
        bool quit=false;
        try {
            if(too_long)throw std::invalid_argument("panel command exceeds line limit");
            const auto [command,arg]=panel_token(trim(input));
            if(command=="quit"&&arg.empty())quit=true;
            else if(command=="status"&&arg.empty()) {}
            else if(command=="history-open"||command=="history-load") {
                const auto path=checkpoint_path_utf8(arg);
                auto opened=command=="history-open"?history_play::open(path):
                    history_play::load(path);
                auto countries=history_play::country_catalog(opened.world);
                auto policy=history_policies(opened.world,opened.works);
                auto replacement=std::make_unique<Session>(Session{std::move(opened.selected),
                    p0::DailyGame(std::move(opened.world),std::move(policy)),std::move(countries),
                    std::move(opened.works)});
                last_status=history_panel_status(replacement->game,replacement->tag,replacement->history,replacement->works);
                session=std::move(replacement);
            } else if(session&&!session->history.empty()&&command!="new"&&command!="load") {
                if(command=="choose-country") {
                    const std::string tag(arg);
                    if(!session->history.contains(tag))throw std::invalid_argument("unknown historical country");
                    last_status=history_panel_status(session->game,tag,session->history,session->works);
                    session->tag=tag;
                } else if(command=="step") {
                    if(session->tag.empty())throw std::invalid_argument("choose a historical country first");
                    const auto days=command_number(arg,1,366);
                    try {
                        for(int i=0;i<days;++i)session->game.advance_day();
                    } catch(...) {
                        last_status=history_panel_status(session->game,session->tag,session->history,session->works);
                        throw;
                    }
                    last_status=history_panel_status(session->game,session->tag,session->history,session->works);
                } else if(command=="tariff") {
                    const auto& engine=session->game.world().engine();
                    const auto& core=engine.base().core().core();
                    if(!history_direct_tax(core,session->tag)||
                       !engine.diplomacy().tariffs.contains({session->tag,history_start::grain_good}))
                        throw std::invalid_argument("no editable grain tariff for the selected country");
                    session->game.advance_day(tariff_order(session->game,session->tag,
                        history_start::grain_good,command_number(arg,0,100),"HISTORY-GRAIN-TARIFF:"));
                    last_status=history_panel_status(session->game,session->tag,session->history,session->works);
                } else if(command=="income-tax") {
                    const auto& core=session->game.world().engine().base().core().core();
                    if(!history_direct_tax(core,session->tag))
                        throw std::invalid_argument("no modeled fiscal government for the selected country");
                    propose_direct_income_tax(session->game,session->tag,income_tax_percent_ppm(arg));
                    last_status=history_panel_status(session->game,session->tag,session->history,session->works);
                } else if(command=="tax-level") {
                    const auto& core=session->game.world().engine().base().core().core();
                    if(!history_direct_tax(core,session->tag))
                        throw std::invalid_argument("no modeled fiscal government for the selected country");
                    const auto level=phasec::parse_wage_tax_level(arg);
                    if(!level)throw std::invalid_argument("unknown wage tax level");
                    const auto tag=session->tag;
                    const auto proposer=core.executive_head(tag);
                    phasegh::World::Plan order;
                    order[9].push_back([tag,proposer,level=*level](phasegh::Stage& stage) {
                        stage.phase_c().set_executive_wage_tax_level(tag,proposer,level);
                    });
                    session->game.advance_day(order);
                    last_status=history_panel_status(session->game,session->tag,session->history,session->works);
                } else if(command=="government-wages") {
                    const auto& core=session->game.world().engine().base().core().core();
                    const auto tag=session->tag;
                    if(!history_direct_tax(core,tag)||!core.p1_has_office(tag))
                        throw std::invalid_argument("no editable public payroll for the selected country");
                    const auto level=phasec::parse_government_wage_level(arg);
                    if(!level||core.country_government_wage_level(tag)==*level)
                        throw std::invalid_argument("invalid or unchanged government wage level");
                    const auto proposer=core.executive_head(tag);
                    phasegh::World::Plan order;
                    order[9].push_back([tag,proposer,level=*level](phasegh::Stage& stage) {
                        stage.phase_c().set_executive_government_wage_level(tag,proposer,level);
                    });
                    session->game.advance_day(order);
                    last_status=history_panel_status(session->game,tag,session->history,session->works);
                } else if(command=="consumption-tax") {
                    const auto [action,key]=panel_token(arg);
                    const auto& core=session->game.world().engine().base().core().core();
                    if(!history_direct_tax(core,session->tag)||(action!="add"&&action!="remove"))
                        throw std::invalid_argument("no valid consumption tax order for selected government");
                    const std::string good(key),tag=session->tag;
                    const auto goods=core.p1_consumption_tax_choices(tag);
                    if(!goods.contains(good)||(action=="add"?!goods.at(good).can_add:!goods.at(good).active))
                        throw std::invalid_argument("consumption tax is unavailable for the selected good");
                    const auto proposer=core.executive_head(tag);
                    const auto today=session->game.world().day_index();
                    phasegh::World::Plan order;
                    order[9].push_back([tag,proposer,good,add=action=="add",today](phasegh::Stage& stage) {
                        stage.phase_c().set_executive_consumption_tax(tag,proposer,good,add,today);
                    });
                    session->game.advance_day(order);
                    last_status=history_panel_status(session->game,tag,session->history,session->works);
                } else if(command=="public-works") {
                    const auto& core=session->game.world().engine().base().core().core();
                    if(!session->works.freight||session->works.freight->sponsor!=session->tag||
                       !history_direct_tax(core,session->tag))
                        throw std::invalid_argument("no editable public works for the selected country");
                    const auto cap=command_number(arg,0,1'000'000);
                    session->game.set_public_construction_daily_cap(session->tag,cap);
                    session->works.daily_cap=cap;
                    last_status=history_panel_status(session->game,session->tag,session->history,session->works);
                } else if(command=="save") {
                    if(session->tag.empty())throw std::invalid_argument("choose a historical country first");
                    save_history(session->game.world(),session->tag,checkpoint_path_utf8(arg),session->works);
                } else throw std::invalid_argument("historical preview supports country selection, step and save only");
            } else if(command=="inspect"&&(arg=="A"||arg=="B")) {
                if(!session||!is_campaign_world(session->game.world()))
                    throw std::invalid_argument("inspection is available only in the shared campaign");
                last_status=panel_status(session->game,std::string(arg));
                session->tag=arg;
            } else if(command=="new"||command=="load") {
                const auto [choice,path]=panel_token(arg);
                const bool budget=choice=="BUDGET-A"||choice=="BUDGET-B";
                const auto law=legislative_trial(choice);
                const bool expansion=choice=="EXPANSION-A";
                const bool staples=choice=="STAPLES-A";
                const bool detailed=choice=="DETAILED-A";
                const bool industrial=choice=="ECONOMY-A"||detailed;
                const auto tag=industrial||law||expansion||staples?std::string_view("A"):budget?choice.substr(7):choice;
                if((tag!="A"&&tag!="B"&&tag!=country)||(command=="new"&&!path.empty()))
                    throw std::invalid_argument("select A, B, TUT, BUDGET-A, BUDGET-B, LAW-A, EDU-A, CAMPAIGN-A, SUPPLY-A, EXPANSION-A, STAPLES-A, ECONOMY-A, DETAILED-A or STEEL-A");
                const auto resume=command=="load"?std::optional{checkpoint_path_utf8(path)}:std::nullopt;
                const bool industry=tag==country;
                auto next=industrial?open_economy(resume,detailed):staples?open_staples(resume):expansion?open_expansion(resume):law?open_law(resume,*law):industry?open_industry(resume):
                    open_trial(std::string(tag),resume,budget);
                auto policy=national_world(next)?p0::Policies{}:industrial?economy::policies():staples?staples_policies():expansion?expansion_policies():law?law_policies(next,*law):industry?tutorial_policies(true):
                    trial_policies(next,std::string(tag),budget);
                auto replacement=std::make_unique<Session>(Session{std::string(tag),
                    p0::DailyGame(std::move(next),std::move(policy))});
                last_status=panel_status(replacement->game,replacement->tag);
                session=std::move(replacement);
            } else if(session&&national_world(session->game.world())&&command!="step"&&command!="save"&&
                      command!="minister"&&command!="confirm-cabinet"&&command!="form-ministry"&&command!="merge-ministry"){
                phasegh::World::Plan order;
                const auto actor=session->game.world().engine().base().core().core().executive_head("A");
                if(command=="society-introduce"||command=="society-approve"||command=="society-promulgate"){
                    const auto& w=session->game.world();
                    const auto& core=w.engine().base().core().core();
                    const auto [group,name]=panel_token(arg);
                    const std::string domain(group);
                    if(!core.p1_authority("A").direct_executive||core.p1_authority("A").legislature_exists)
                        throw std::invalid_argument("this government requires parliamentary procedure");
                    const auto today=w.day_index();
                    if(command=="society-introduce"){
                        const auto* statute=phasec::social_statute(group,name);
                        if(!statute)throw std::invalid_argument("unknown social law");
                        const auto blocked=society_restriction(core,w.engine().base().core().state(),*statute,today);
                        if(!blocked.empty())throw std::invalid_argument("unavailable social law: "+blocked);
                        order[9].push_back([domain,choice=std::string(name),actor,today](phasegh::Stage& s){
                            phasec::P2Bill bill;
                            bill.id="A:society:"+domain+":"+std::to_string(today);
                            bill.country="A";bill.proposer=actor;bill.legal_basis="valley:charter";
                            bill.proposed_base={bill.id+":law","A",domain,"national","law_"+choice,"valley:charter"};
                            s.phase_c().p2_submit_bill(std::move(bill),today);
                        });
                    }else{
                        const auto* bill=society_bill(core,domain);
                        if(!bill||!name.empty())throw std::invalid_argument("expected a pending social bill domain");
                        order[9].push_back([id=bill->id,approve=command=="society-approve",today](phasegh::Stage& s){
                            auto& c=s.phase_c();
                            if(approve)c.p2_approve_bill(id,{});
                            else c.p2_promulgate_bill(id,c.state_head("A"),today);
                        });
                    }
                }else if(command=="consumption-tax"){
                    const auto [action,key]=panel_token(arg);
                    if(action!="add"&&action!="remove")throw std::invalid_argument("invalid consumption tax order");
                    const auto today=session->game.world().day_index();
                    order[9].push_back([actor,good=std::string(key),add=action=="add",today](phasegh::Stage& s){
                        s.phase_c().set_executive_consumption_tax("A",actor,good,add,today);
                    });
                }else if(command=="tax-level"){
                    const auto level=phasec::parse_wage_tax_level(arg);
                    if(!level)throw std::invalid_argument("invalid tax level");
                    order[9].push_back([actor,level](phasegh::Stage& s){
                        s.phase_c().set_executive_wage_tax_level("A",actor,*level);
                    });
                }else if(command=="government-wages"){
                    const auto level=phasec::parse_government_wage_level(arg);
                    if(!level)throw std::invalid_argument("invalid wage level");
                    order[9].push_back([actor,level](phasegh::Stage& s){
                        s.phase_c().set_executive_government_wage_level("A",actor,*level);
                    });
                }else{
                    int value=-1,region=0;
                    if(command=="priority"||command=="focus"){
                        const auto [site,where]=panel_token(arg);
                        if(where=="PORT")region=1;
                        else if(!where.empty()&&where!="VALLEY")throw std::invalid_argument("unknown state");
                        if(site=="railway")value=aggregate::railway;
                        else if(site=="road")value=aggregate::road;
                        else if(site=="port")value=aggregate::port;
                        else if(site=="shipping")value=aggregate::shipping;
                        else if(site!="none"){
                            const auto& sites=aggregate::names;
                            auto it=std::find(sites.begin(),sites.end(),site);
                            if(it==sites.end())throw std::invalid_argument("unknown priority");
                            value=static_cast<int>(it-sites.begin());
                        }
                    }else value=command_number(arg,0,500);
                    order[9].push_back([actor,cmd=std::string(command),value,region](phasegh::Stage& s){
                        s.phase_c().economic_order(actor,cmd,value,region);
                    });
                }
                advance_panel_day(session->game,std::move(order));
                last_status=panel_status(session->game,session->tag);
            } else if(command=="minister"||command=="confirm-cabinet"||command=="form-ministry"||command=="merge-ministry") {
                if(!session)throw std::invalid_argument("start or load a trial first");
                const auto tag=session->tag;
                const auto& w=session->game.world();
                const auto& core=w.engine().base().core().core();
                if(!core.has_cabinet(tag)||(is_campaign_world(w)&&tag!="A"))
                    throw std::invalid_argument("no editable cabinet for this country");
                const auto today=w.day_index();
                const auto actor=core.executive_head(tag);
                phasegh::World::Plan order;
                if(command=="form-ministry"||command=="merge-ministry") {
                    order[9].push_back([tag,actor,today,office=std::string(arg),form=command=="form-ministry"]
                                       (phasegh::Stage& s){
                        s.phase_c().order_department(tag,actor,office,form,today);
                    });
                } else if(command=="minister") {
                    const auto [name,id]=panel_token(arg);
                    if(name.empty()||id.empty()||id.find(' ')!=std::string_view::npos)
                        throw std::invalid_argument("minister requires office and candidate");
                    order[9].push_back([tag,actor,today,office=std::string(name),person=std::string(id)]
                                       (phasegh::Stage& s){
                        s.phase_c().appoint_minister(tag,actor,office,person,today);
                    });
                } else {
                    if(!arg.empty()||!core.can_confirm_cabinet(tag,today))
                        throw std::invalid_argument("no recorded majority for caretaker cabinet");
                    order[9].push_back([tag,actor,today](phasegh::Stage& s) {
                        auto& c=s.phase_c();
                        auto coalition=c.p1_coalition(tag);
                        coalition.caretaker=false;
                        c.schedule_p1_cabinet_daily(tag,c.state_head(tag),actor,std::move(coalition),
                                                    today+1,"panel:recorded-majority");
                    });
                }
                advance_panel_day(session->game,std::move(order));
                last_status=panel_status(session->game,tag);
            } else if(command=="ore-pact"&&arg.empty()) {
                if(!session||!is_ore_pact_campaign(session->game.world()))
                    throw std::invalid_argument("the ore pact is available only in the current shared campaign");
                if(session->tag!="A")throw std::invalid_argument("the inspected peer is read-only");
                propose_campaign_ore_pact(session->game);
                last_status=panel_status(session->game,session->tag);
            } else if(command=="bill-introduce"||command=="bill-approve"||
                      command=="bill-promulgate"||command=="law-hire") {
                if(!session)throw std::invalid_argument("start or load a trial first");
                if(is_campaign_world(session->game.world())&&session->tag!="A")
                    throw std::invalid_argument("the inspected peer is read-only");
                law_action(session->game,command,arg);
                last_status=panel_status(session->game,session->tag);
            } else if(command=="step"||command=="tariff"||command=="income-tax"||command=="spending-cap"||command=="public-build"||command=="public-build-budget"||command=="save") {
                if(!session)throw std::invalid_argument("start or load a trial first");
                if(economy_world(session->game.world())&&command!="step"&&command!="save"&&command!="income-tax")
                    throw std::invalid_argument("integrated economy supports income-tax, step and save");
                if(is_staples_world(session->game.world())&&command!="step"&&command!="save")
                    throw std::invalid_argument("the staple household trial runs autonomously; use step or save");
                if(is_expansion_world(session->game.world())&&command!="step"&&command!="save")
                    throw std::invalid_argument("private expansion runs autonomously; use step or save");
                if(command=="step") {
                    const auto days=command_number(arg,1,366);
                    try {
                        for(int i=0;i<days;++i)advance_panel_day(session->game);
                    } catch(...) {
                        // Keep any earlier successful daily commits visible
                        // even if a later day in this command is rejected.
                        last_status=panel_status(session->game,session->tag);
                        throw;
                    }
                } else if(command=="tariff"&&can_order_campaign_ore_tariff(session->game.world())) {
                    if(session->tag!="A")
                        throw std::invalid_argument("the inspected peer is read-only");
                    advance_panel_day(session->game,tariff_order(session->game,session->tag,trial_good,
                        command_number(arg,0,100),"CAMPAIGN-ORE-TARIFF:"));
                } else if(command=="tariff") {
                    if(is_law_world(session->game.world()))
                        throw std::invalid_argument("the elected law trial has no direct tariff order");
                    if(session->tag==country)
                        throw std::invalid_argument("the industry trial has no tariff order");
                    set_trial_tariff(session->game,session->tag,command_number(arg,0,100));
                } else if(command=="income-tax"&&is_campaign_world(session->game.world())) {
                    if(session->tag!="A")
                        throw std::invalid_argument("the inspected peer is read-only");
                    const auto [rate,party]=panel_token(arg);
                    if(party.empty()||party.find_first_of(" \t")!=party.npos)
                        throw std::invalid_argument("campaign income-tax requires one elected party");
                    const auto ppm=income_tax_percent_ppm(rate);
                    phasegh::World::Plan order;
                    order[9].push_back([ppm,party=std::string(party)](phasegh::Stage& stage) {
                        auto& c=stage.phase_c();
                        c.propose_tax_law("A",c.executive_head("A"),{party},ppm);
                    });
                    advance_panel_day(session->game,std::move(order));
                } else if(command=="income-tax") {
                    if(is_law_world(session->game.world()))
                        throw std::invalid_argument("the elected law trial has no direct income-tax order");
                    if(session->tag==country)
                        throw std::invalid_argument("the industry trial has no income-tax order");
                    propose_direct_income_tax(session->game,session->tag,income_tax_percent_ppm(arg));
                } else if(command=="spending-cap"&&is_elected_budget_campaign(session->game.world())) {
                    if(session->tag!="A")
                        throw std::invalid_argument("the inspected peer is read-only");
                    const auto [amount,party]=panel_token(arg);
                    if(party.empty()||party.find_first_of(" \t")!=party.npos)
                        throw std::invalid_argument("campaign spending-cap requires one elected party");
                    const auto cap=command_number(amount,0,campaign_public_program_limit);
                    phasegh::World::Plan order;
                    order[9].push_back([cap,party=std::string(party)](phasegh::Stage& stage) {
                        auto& c=stage.phase_c();
                        c.propose_elected_civilian_spending_cap("A",c.executive_head("A"),
                                                               {party},cap);
                    });
                    advance_panel_day(session->game,std::move(order));
                } else if(command=="spending-cap") {
                    propose_trial_spending_cap(session->game,session->tag,command_number(arg,0,1'000'000));
                } else if(command=="public-build-budget") {
                    if(!is_campaign_world(session->game.world())||session->tag!="A")
                        throw std::invalid_argument("construction budgets are only for the player in the shared campaign");
                    if(arg.empty()||arg.find_first_of(" \t")!=arg.npos)
                        throw std::invalid_argument("construction budget requires one elected party");
                    const auto* offer=find_public_offer(session->game,session->tag);
                    if(!offer)throw std::invalid_argument("this checkpoint has no public construction offer");
                    const auto& c=session->game.world().engine().base().core().core();
                    session->game.approve_public_construction_budget(session->tag,
                        c.executive_head(session->tag),offer->project.id,{std::string(arg)});
                } else if(command=="public-build") {
                    if(is_campaign_world(session->game.world())&&session->tag!="A")
                        throw std::invalid_argument("the inspected peer is read-only");
                    if(!arg.empty())throw std::invalid_argument("public-build takes no arguments");
                    order_trial_public_build(session->game,session->tag);
                } else save_new(session->game.world(),checkpoint_path_utf8(arg));
            } else throw std::invalid_argument("unknown or malformed panel command");
            if(session&&session->history.empty()&&(command=="step"||command=="tariff"||command=="income-tax"||command=="spending-cap"||command=="public-build"||command=="public-build-budget"))
                last_status=panel_status(session->game,session->tag);
            const auto reply="{\"ok\":true,\"status\":"+last_status+'}';
            std::cout<<reply<<std::endl;
        } catch(const fs::filesystem_error&) {
            // Avoid writing locale-dependent native path/error bytes into UTF-8 JSON.
            const auto reply="{\"ok\":false,\"error\":\"checkpoint filesystem operation failed\",\"status\":"
                +last_status+'}';
            std::cout<<reply<<std::endl;
        } catch(const std::exception& e) {
            const auto reply="{\"ok\":false,\"error\":"+json_string(e.what())
                +",\"status\":"+last_status+'}';
            std::cout<<reply<<std::endl;
        }
        if(quit||ch==EOF)break;
    }
}

void buy(p0::DailyGame& game,int quantity) {
    phasegh::World::Plan order;
    order[7].push_back([quantity](phasegh::Stage& stage) {
        const auto filled=stage.phase_c().clear_household_market(
            buyer,region,"food",quantity,{producer});
        if(filled!=quantity)
            throw std::runtime_error("order could not be filled from current cash and stock");
    });
    game.advance_day(order);
}

void history_status(const daily::World& world) {
    const auto date=world.date();
    const auto& spatial=world.engine().base().spatial();
    std::cout<<"History "<<spatial.dataset_hash<<" | "
             <<std::setfill('0')<<std::setw(4)<<date.year<<'-'
             <<std::setw(2)<<date.month<<'-'<<std::setw(2)<<date.day
             <<std::setfill(' ')<<" | land provinces "<<spatial.provinces.size()<<'\n';
}

void history_ids(const std::set<phasee::Id>& ids) {
    if(ids.empty())std::cout<<" -";
    else for(const auto id:ids)std::cout<<' '<<id;
}

void history_water(const daily::World& world,std::string_view argument) {
    const auto id=history_start::positive(argument,"enter a positive water zone ID");
    const auto& zones=world.engine().base().spatial().water_zones;
    const auto found=zones.find(id);
    if(found==zones.end())throw std::invalid_argument("unknown water zone (legacy saves may lack a registry)");
    const auto& zone=found->second;
    std::cout<<"Water "<<id<<" | "<<(zone.kind==phasee::WaterKind::ocean?"ocean":"lake")
             <<" | ocean neighbors";
    history_ids(zone.ocean_neighbors);
    std::cout<<'\n';
}

void history_province(const daily::World& world,std::string_view argument) {
    const auto id=history_start::positive(argument,"enter a positive province ID");
    const auto& geo=world.engine().base();
    if(!geo.spatial().provinces.contains(id))
        throw std::invalid_argument("unknown land province");
    const auto& province=geo.province(id);
    const auto& administration=geo.spatial().units.at(geo.leaf(id));
    std::cout<<"Province "<<id<<" | country "<<geo.sovereign(id)
             <<" | administration "<<administration.name;
    std::cout<<" | neighbors";history_ids(province.neighbors);
    std::cout<<" | coasts";history_ids(province.coastal_seas);
    std::cout<<'\n';
}

void run(p0::DailyGame game,const std::optional<std::string>& selected={},bool history=false,std::string_view history_country={},
         const history_play::ScenarioSettings& works={}) {
    const auto show_help=[&] {
        if(history)std::cout<<"Commands: status | province <ID> | water <ID> | step [days] | save <new path> | help | quit\n";
        else if(selected)trial_help(budget_world(game.world()));
        else help();
    };
    const auto show_status=[&] {
        if(history)history_status(game.world());
        else if(selected)trial_status(game,*selected);
        else status(game);
    };
    if(history)
        std::cout<<"VIC2.5 historical preview (only explicitly supplied local markets; no campaign transport)\n";
    else if(selected)
        std::cout<<"VIC2.5 "<<(budget_world(game.world())?budget_scenario:trial)
                 <<": synthetic two-country trial (not a historical campaign)\n";
    else std::cout<<"VIC2.5 market-v1: synthetic market tutorial (not a historical campaign)\n";
    show_help();
    show_status();
    for(std::string input;std::getline(std::cin,input);) {
        const auto line=trim(input);
        if(line.empty())continue;
        const auto separator=line.find_first_of(" \t");
        const auto command=line.substr(0,separator);
        const auto arg=separator==std::string_view::npos?std::string_view{}:
                       trim(line.substr(separator+1));
        try {
            if(command=="quit"&&arg.empty())break;
            if(command=="help"&&arg.empty())show_help();
            else if(command=="status"&&arg.empty())show_status();
            else if(command=="step") {
                const int days=arg.empty()?1:command_number(arg,1,366);
                for(int i=0;i<days;++i)game.advance_day();
                show_status();
            } else if(history&&command=="province"&&!arg.empty()) {
                history_province(game.world(),arg);
            } else if(history&&command=="water"&&!arg.empty()) {
                history_water(game.world(),arg);
            } else if(!history&&!selected&&command=="buy"&&!arg.empty()) {
                buy(game,command_number(arg,1,1'000'000));
                show_status();
            } else if(selected&&command=="tariff"&&!arg.empty()) {
                set_trial_tariff(game,*selected,command_number(arg,0,100));
                std::cout<<"Tariff set within the current legal ceiling. Duty is collected only on actual trade.\n";
                show_status();
            } else if(selected&&command=="income-tax"&&!arg.empty()) {
                propose_direct_income_tax(game,*selected,income_tax_percent_ppm(arg));
                std::cout<<"Income-tax change scheduled for the opening of the next month.\n";
                show_status();
            } else if(selected&&command=="spending-cap"&&!arg.empty()) {
                propose_trial_spending_cap(game,*selected,command_number(arg,0,1'000'000));
                show_status();
            } else if(selected&&command=="public-build"&&arg.empty()) {
                order_trial_public_build(game,*selected);
                show_status();
            } else if(command=="save"&&!arg.empty()) {
                if(history)save_history(game.world(),history_country,checkpoint_path_utf8(arg),works);
                else save_new(game.world(),checkpoint_path_utf8(arg));
                std::cout<<"saved\n";
            } else throw std::invalid_argument("unknown or malformed command; type help");
        }catch(const std::exception& e) {
            std::cerr<<"Error: "<<e.what()<<'\n';
        }
    }
}
} // namespace

int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--panel-stdio") {run_panel(); return 0;}
        std::optional<fs::path> resume,history_file,history_save;
        bool explicit_tutorial=false,explicit_trial=false,budget=false;
        std::optional<std::string> selected;
        for(int i=1;i<argc;++i) {
            const std::string_view flag(argv[i]);
            if(flag=="--help"&&argc==2) {
                std::cout<<"Usage: vic25_play [--tutorial market-v1 [--resume <save>]]\n"
                           "       vic25_play --trial tariff-v1|budget-v1 --country A|B [--resume <save>]\n"
                           "       vic25_play --history <start-file> | --resume-history <save>\n";
                help();
                return 0;
            }
            if(flag=="--tutorial"&&!explicit_tutorial&&i+1<argc) {
                explicit_tutorial=true;
                if(std::string_view(argv[++i])!=tutorial)
                    throw std::invalid_argument("unknown tutorial; choose market-v1");
            } else if(flag=="--trial"&&!explicit_trial&&i+1<argc) {
                explicit_trial=true;
                const std::string_view name(argv[++i]);
                budget=name==budget_scenario;
                if(name!=trial&&!budget)
                    throw std::invalid_argument("unknown trial; choose tariff-v1 or budget-v1");
            } else if(flag=="--country"&&!selected&&i+1<argc) {
                selected=argv[++i];
                if(*selected!="A"&&*selected!="B")
                    throw std::invalid_argument("choose trial country A or B");
            } else if(flag=="--history"&&!history_file&&i+1<argc) {
                history_file=argv[++i];
            } else if(flag=="--resume-history"&&!history_save&&i+1<argc) {
                history_save=argv[++i];
            } else if(flag=="--resume"&&!resume&&i+1<argc) {
                resume=argv[++i];
            } else throw std::invalid_argument("invalid launch argument; use --help");
        }
        if(history_file||history_save) {
            if((history_file&&history_save)||explicit_tutorial||explicit_trial||selected||resume)
                throw std::invalid_argument("historical start, resume, tutorial and trial modes are mutually exclusive");
            auto opened=history_file?history_play::open(*history_file):
                history_play::load(*history_save);
            auto policy=history_policies(opened.world,opened.works);
            run(p0::DailyGame(std::move(opened.world),std::move(policy)),{},true,opened.selected,opened.works);
            return 0;
        }
        if(explicit_trial!=selected.has_value()||(explicit_trial&&explicit_tutorial))
            throw std::invalid_argument("choose --trial tariff-v1 or budget-v1 with --country A|B separately from --tutorial");
        if(resume&&!explicit_tutorial&&!explicit_trial)
            throw std::invalid_argument("resume requires --tutorial market-v1");
        if(resume&&(!fs::is_regular_file(*resume)||fs::file_size(*resume)>850'000'000))
            throw std::invalid_argument("resume must use a regular file within the native save limit");
        if(selected) {
            auto world=open_trial(*selected,resume,budget);
            auto policies=trial_policies(world,*selected,budget);
            run(p0::DailyGame(std::move(world),std::move(policies)),selected);
            return 0;
        }
        auto world=resume?daily::SnapshotCodec::load(*resume):tutorial_world();
        if(world.migration_origin()!=origin)
            throw std::invalid_argument("checkpoint does not belong to market-v1");
        run(p0::DailyGame(std::move(world),tutorial_policies()));
        return 0;
    }catch(const std::exception& e) {
        std::cerr<<"Launch failed: "<<e.what()<<'\n';
        return 1;
    }
}
