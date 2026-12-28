#pragma once
#include "vic25/phase_b.hpp"
#include "vic25/economic_policy.hpp"
#include "vic25/phase_c_p1.hpp"
#include <set>
#include <functional>
#include "vic25/phase_c_politics_identity.hpp"
#include <array>
#include <vector>
#include <algorithm>
#include <string>
#include <numeric>
#include <optional>
#include <limits>
#include <stdexcept>

namespace vic25::aggregate {
using Q=std::int64_t;
inline constexpr auto origin="panel:aggregate-economy-v1:A";
inline constexpr auto scenario="aggregate-economy-v1";
inline constexpr std::array regions{"VALLEY","PORT"};
enum Good { grain,fish,meat,fiber,wood,ore,oil,steel,tools,clothes,food,power,goods };
inline constexpr std::array labels{"grain","fish","meat","fiber","wood","ore","oil","steel","tools","clothes","food","power"};
inline constexpr std::array<Q,goods> base{10,10,15,10,10,20,20,25,20,15,15,15};
enum Site { farm,ranch,plantation,logging,mine,well,fishery,mill,workshop,textile,bakery,
            generator,construction,trade,office,school,hospital,barracks,subsistence,seekers,owners,dependents,groups };
inline constexpr std::array names{"farm","ranch","plantation","logging","mine","well","fishery","mill",
    "workshop","textile","bakery","generator","construction","trade","office","school","hospital",
    "barracks","subsistence","seekers","owners","dependents"};
inline constexpr std::array professions{"farmer","rancher","planter","logger","miner","driller","fisher",
    "steelworker","machinist","weaver","baker","engineer","builder","merchant","bureaucrat",
    "civil_servant","medical_staff","soldier","peasant","worker","capitalist","dependent"};
enum Company { estates,industrial,consumer,utility,commerce,entrant,state,companies };
inline constexpr std::array firm_names{"Rural","Iron","Union","Grid","Exchange","Pioneer","Public"};
inline constexpr std::array default_owners{estates,estates,estates,estates,industrial,industrial,estates,
    industrial,industrial,consumer,consumer,utility,industrial,commerce,state,state,state,state,estates};
struct Recipe {Good product; Q volume; Good input=goods; Q need=0; Good second=goods; Q extra=0;};
inline constexpr std::array<Recipe,12> recipes{{
    {grain,160},{meat,105,grain,22},{fiber,115},{wood,136},{ore,135,tools,7},
    {oil,95,tools,10},{fish,120},{steel,88,ore,43,wood,15},{tools,80,steel,19},
    {clothes,115,fiber,43},{food,148,grain,73},{power,185,wood,33}
}};
inline constexpr int railway=groups,port=groups+1,road=groups+2,shipping=groups+3;
inline constexpr Q partner_price(int g){
    return base[g]+(g==ore?-2:g==clothes||g==tools||g==steel?7:0);
}
inline constexpr bool factory(int i){return i>=mill&&i<=bakery;}
inline constexpr Q jobs_per_level(int i,bool advanced=false){
    if(i==mill)return policy::steel_mill.jobs(advanced);
    if(i==workshop)return policy::tool_shop.jobs(advanced);
    if(i==textile)return policy::textile_mill.jobs(advanced);
    if(i==bakery)return policy::food_plant.jobs(advanced);
    if(i==subsistence)return 12;
    if(i==trade)return 12;
    if(i>=office)return i==office?16:10;
    return 32;
}
inline constexpr Q work_required=1200;
inline Q pct(Q x,Q rate){
    if(x==std::numeric_limits<Q>::min())throw std::overflow_error("invalid percentage basis");
    return x<0?-phaseb::mul_checked(-x,rate)/100:phaseb::mul_checked(x,rate)/100;
}
inline Q ratio(Q part,Q total){return total?std::clamp<Q>(part*100/total,0,100):100;}
inline void check(bool ok,const char* what){if(!ok)throw std::logic_error(what);}
using Basket=std::array<Q,goods>;
struct Quote {
    Q buy{},sell{},price{},fill{100},sold{},taken{},imports{},exports{};
};
struct Cohort {
    phaseb::Id id{};
    // spent and needs are actual and desired gross household purchase costs,
    // inclusive of assessed consumption tax. Seller receipts are separate.
    Q cash{},standard{12},income{},spent{},needs{},birth_credit{},death_credit{},education_credit{};
    Q week_income{},week_spent{},week_needs{},week_next{};
    int site{},role{}; // workplace and occupational grade, never headcounts
    Q assimilate_credit{},convert_credit{},practice{},previous_standard{12};
    Q pay{};
};
struct Building {
    int owner{};
    Q levels{},wage{26},revenue{},cost{},margin{},loss_days{},produced{},efficiency{100};
    bool advanced{};
    Q idle_days{}; // positive while a failed business awaits acquisition
};
inline Q job_capacity(int i,const Building& s){
    return s.levels*jobs_per_level(i,s.advanced);
}
struct Region {
    // The original slots remain addressable in old snapshots. An empty
    // slot has no population. Additional combinations are created on demand.
    std::vector<Cohort> pop=std::vector<Cohort>(groups);
    Q births{},deaths{},incoming{},outgoing{},assimilated{},converted{};
    Q persons(const phaseb::World& b,int site)const{
        Q total=0;
        for(const auto& p:pop)if(p.id&&p.site==site)total+=b.slice(p.id).count;
        return total;
    }
    std::array<Building,subsistence+1> sites{};
    std::array<Quote,goods> market{};
    Q arable{},timber{},iron{},petroleum{},fishing{},survey{},rail{},roads{1},ports{},ships{};
    Q access{100},collection{90},civil{},education{},health{},relief{},vacant{},attraction{};
    Q used()const{return sites[farm].levels+sites[ranch].levels+sites[plantation].levels;}
    Q remaining(int i)const {
        if(i<=plantation)return arable-used();
        if(i==mine)return iron-sites[i].levels;
        if(i==well)return (survey>=100?petroleum:0)-sites[i].levels;
        if(i==logging)return timber-sites[i].levels;
        if(i==fishery)return fishing-sites[i].levels;
        return 1000-(i<subsistence?sites[i].levels:i==railway?rail:i==port?ports:i==road?roads:ships);
    }
};
inline Q slots(const Region& r,phasec::P1InstitutionKind kind,bool nominal=false) {
    using K=phasec::P1InstitutionKind;
    if(kind==K::education)return nominal?r.sites[school].levels*800:r.education;
    if(kind==K::healthcare)return nominal?r.sites[hospital].levels*2400:r.health;
    if(kind==K::welfare)return nominal?r.sites[office].levels*640:r.relief;
    return 0;
}
struct Firm {
    Q cash{},debt{},revenue{},cost{},profit{},retained{},dividend{},interest{},limit{},distress{},generation{};
    // Remainder goes to the capital-owning class.
    int parent{-1};
    Q public_pct{},worker_pct{},parent_pct{};
    bool active{};
};
struct Project {
    int region{},site{-1},firm{};
    Q progress{};
};
struct Route {
    Q distance{},capacity{},wanted{},used{},freight{};
    bool cut{};
};
struct Fiscal {
    Q wages_tax{},dividend_tax{},consumption{},poll{},land{},tariff{},dividends{};
    Q civil{},army{},welfare{},procurement{},construction_paid{},interest{},subsidies{};
    Q raised{},redeemed{},unfunded{};
    Q receipts()const{return wages_tax+dividend_tax+consumption+poll+land+tariff+dividends;}
    Q expenses()const{return civil+army+welfare+procurement+construction_paid+interest+subsidies;}
};
struct Activity {
    Q made{},sold{},orders{},revenue{},expense{};
    void add(const Activity& v){
        made+=v.made;sold+=v.sold;orders+=v.orders;revenue+=v.revenue;expense+=v.expense;
    }
};
struct Observation {
    // Constant opening prices for goods, actual partner payments for trade.
    Q output{},consumption{},added{},population{},workforce{},jobless{},investment{},imports{},exports{};
    std::array<std::array<Activity,construction>,2> plants{};
};
struct Nation {
    // Keep the regional books out of every legacy World stack frame.
    std::vector<Region> states=std::vector<Region>(regions.size());
    std::array<Firm,companies> firms{};
    std::array<Quote,goods> market{};
    Route inland{180},sea{460};
    Project investment{},public_work{};
    std::vector<Observation> history=std::vector<Observation>(policy::review_days);
    Q observations{},acquisitions{},partner_index{100};
    Q trade_price(int g)const{return std::max<Q>(1,(partner_price(g)*partner_index+50)/100);}
    const Observation& recent(Q ago=0)const{
        check(ago>=0&&ago<observations,"unobserved economic day");
        return history.at(static_cast<std::size_t>((days-1-ago)%policy::review_days));
    }
    Activity activity(int k,int i)const{
        Activity x;
        for(Q d=0;d<observations;++d)x.add(recent(d).plants.at(k).at(i));
        return x;
    }
    Q average_added()const{
        Q total=0;
        for(Q d=0;d<observations;++d)total+=recent(d).added;
        return observations?total/observations:value_added;
    }
    Fiscal flow{};
    Q pool{},liquidity{},foreign{},domestic{},external{},rate{400},coupon{},due{},limit{},crisis{};
    Q days{},defaults{},failed{},founded{},completed{},public_done{},capacity{},share{},private_paid{};
    Q population_at_start{},births{},deaths{},migrated{},innovation{},study{},savings{},credit_losses{};
    Q duty{5},military{2},subsidy{},value_added{},transport_income{};
    int priority{railway},location{},focus{mill};
    bool defaulted{},blockaded{},mechanized{},prospecting{};
    Q money()const {
        Q n=phaseb::add_checked(phaseb::add_checked(pool,liquidity),foreign);
        for(const auto& f:firms)n=phaseb::add_checked(n,f.cash);
        for(const auto& r:states)for(const auto& p:r.pop)n=phaseb::add_checked(n,p.cash);
        return n;
    }
    Q debt()const{return domestic+external;}
    Q credit()const{
        Q total=domestic;
        for(const auto& f:firms)total+=f.debt;
        return total;
    }
    Q population(const phaseb::World& b,int r)const{
        Q n=0;
        for(const auto& p:states[r].pop)if(p.id)n+=b.slice(p.id).count;
        return n;
    }
    Q jobs(const phaseb::World& b,int r,int i)const{
        Q count=0;
        for(const auto& p:states[r].pop)if(p.id&&p.site==i)count+=b.employed(p.id);
        return count;
    }
    Q jobless(const phaseb::World& b,int r)const {
        Q n=0;
        for(const auto& p:states[r].pop)if(p.id&&p.site<=seekers)n+=b.unemployed_in_slice(p.id);
        return n;
    }
    Q concentration(int firm,int good)const {
        Q total=0,owned=0;
        for(const auto& r:states)for(int i=0;i<construction;++i)if(recipes[i].product==good){
            total+=r.sites[i].produced;
            if(r.sites[i].owner==firm)owned+=r.sites[i].produced;
        }
        return total?ratio(owned,total):0;
    }
    void validate(const phaseb::World& b,Q balance)const;
};
inline std::string occupation(int i,int role){
    if(factory(i))return role==2?"engineer":role==1?"machinist":"laborer";
    if(i==logging||i==well||i==mine||i==construction||i==fishery)return "laborer";
    if(i==ranch||i==plantation)return "farmer";
    if(i==trade)return "clerk";
    if(i==owners&&role==1)return "aristocrat";
    return professions[i];
}
struct Rules {
    using Identity=std::tuple<int,std::string,std::string>;
    std::map<Identity,phasec::P2SocialRights> rights;
    std::map<phaseb::Id,Q> anchors;
    std::function<void(phaseb::Id,phaseb::Id,Q,Q,Q)> transfer_opinion;
    std::array<Q,2> assimilation{},conversion{};
    std::string primary{"valley"},faith{"local"};
    bool restricted_peasants{},school_open{true},hospital_open{true};
    phasec::P2SocialRights social(int k,const phaseb::Demographic& d)const{
        if(auto it=rights.find({k,d.culture,d.religion});it!=rights.end())return it->second;
        return {};
    }
    Q protected_people(phaseb::Id id)const{
        const auto it=anchors.find(id);return it==anchors.end()?0:it->second;
    }
    Q wage_tax{},dividend_tax{},goods_tax{},civil_wage{},office_wage_adjustment{},waste{},office_bonus{},construction_bonus{};
    std::array<Q,subsistence> wage_tax_sector_ppm{}; // actual industry-specific withholding adjustment
    Q participation{45},private_share{50},welfare{},minimum_wage{},trade_rate{};
    Q agricultural_construction_ppm{}; // paid work on agricultural construction destinations only
    Q market_access_price_impact_ppm{}; // additive statutory points on the market price weight
    Q birth_rate_modifier_ppm{};
    Q flat_national_mortality_ppm{};
    std::map<std::string,Q> child_labor_mortality_ppm;
    // A single player-selected rate is limited separately for incoming and
    // outgoing goods by the active law. Preserve the nominal order on law changes.
    Q import_tariff_cap{50},export_tariff_cap{50};
    Q tariff_rate(bool outward)const{
        return std::min(trade_rate,outward?export_tariff_cap:import_tariff_cap);
    }
    std::array<Q,2> education{},health{},welfare_effect{};
    std::array<Q,2> qualification_practice_ppm{}; // civilian worked-person occupational qualification growth
    std::array<Q,2> direct_school_access_ppm{}; // flat lawful access, independent of paid school reach
    std::array<Q,2> peasant_school_access_ppm{}; // flat access for actual peasant profession
    std::array<Q,2> wealth_health_mortality_ppm{}; // institutional mortality modifier per existing wealth level
    std::array<Q,2> wealth_school_access_ppm{}; // institutional access per existing wealth level
    std::array<Q,2> subsistence_output_ppm{};
    Q sovereign_interest_relative_ppm{}; // new sovereign coupons, not private loan rates
    Q sovereign_interest_flat_ppm{}; // annual rate points, before relative rate
    Q tax_collection_ppm{}; // national collection modifier, not office staffing capacity
    Q inland_infrastructure_ppm{}; // actual domestic route throughput modifier
    std::array<Q,2> regional_construction_ppm{}; // actual scoped paid-work modifier
    std::array<Q,2> migration_pull_ppm{}; // receiving-state legal demand factor
    std::array<bool,2> migration{};
    Q capitation{},land_tax{};
    bool homestead{},serfdom{},closed{},partner_trade_closed{},war{},blockade{},mechanized{},discovery{};
    std::array<bool,goods> embargo{},free{},taxable{};
    std::array<Q,construction> agricultural_yield_ppm{};
    std::array<std::array<Q,construction>,2> colonial_recipe_yield_ppm{};
    Q recipe_yield_ppm(int k,int site)const {
        return agricultural_yield_ppm[site]+colonial_recipe_yield_ppm[k][site];
    }
    static constexpr Basket unlimited_trade(){
        Basket limits{};limits.fill(std::numeric_limits<Q>::max());return limits;
    }
    Basket import_quota=unlimited_trade(),export_quota=unlimited_trade();
};
inline void Nation::validate(const phaseb::World& b,Q balance)const {
    check(balance==money()&&balance>=0&&balance<=1'000'000'000'000LL,"aggregate funding mismatch");
    check(population_at_start>0&&births>=0&&deaths>=0&&deaths<=1'000'000'000&&births<=1'000'000'000&&
          phaseb::add_checked(population_at_start,births)-deaths==b.population()&&b.population()<=100'000'000,
          "aggregate population drift");
    check(savings>=0&&liquidity>=0&&pool>=0&&foreign>=0&&domestic>=0&&external>=0&&
          domestic<=1'000'000'000LL&&external<=1'000'000'000LL&&duty>=0&&duty<=50&&military>=0&&military<=4&&
          subsidy>=0&&subsidy<=500&&focus>=0&&focus<construction&&
          (priority==-1||(priority>=0&&priority<=shipping&&!(priority>=subsistence&&priority<railway)))&&
          location>=0&&location<2&&rate>=0&&rate<=5000&&coupon>=0&&coupon<=5000,
          "invalid national policy or credit");
    check(history.size()==policy::review_days&&observations>=0&&observations<=policy::review_days&&
          observations<=days&&partner_index>=45&&partner_index<=185&&acquisitions>=0&&acquisitions<=days,
          "invalid economy observation window");
    for(const auto& h:history){
        constexpr Q bound=10'000'000'000'000LL;
        for(auto v:{h.output,h.consumption,h.population,h.workforce,h.jobless,h.investment,h.imports,h.exports})
            check(v>=0&&v<=bound,"invalid economic series");
        check(h.added>=-bound&&h.added<=bound&&h.jobless<=h.workforce&&h.workforce<=h.population,
              "invalid economic totals");
        for(const auto& row:h.plants)for(const auto& v:row)
            check(v.made>=v.sold&&v.sold>=0&&v.made<=1'000'000&&v.orders>=0&&v.orders<=bound&&
                  v.expense>=0&&v.expense<=bound&&v.revenue>=0&&v.revenue<=bound,"invalid plant history");
    }
    check(states.size()==regions.size()&&days>=0&&days<=100'000'000&&study>=0&&study<=7&&
          innovation>=0&&innovation<=10'000'000&&crisis>=0&&crisis<=90,"invalid economic calendar");
    std::set<phaseb::Id> ids;
    for(int k=0;k<2;++k){
        const auto& r=states[k];
        for(const auto& site:r.sites)check(site.levels>=0&&site.levels<=1000,"invalid building count");
        for(auto cap:{r.timber,r.iron,r.petroleum,r.fishing})check(cap>=0&&cap<=1000,"invalid potential");
        check(r.used()<=r.arable&&r.arable>=0&&r.arable<=1000&&r.rail>=0&&r.rail<=1000&&
              r.ports>=0&&r.ports<=1000&&r.ships>=0&&r.ships<=1000&&r.roads>=0&&r.roads<=1000&&
              r.collection>=0&&r.collection<=100&&r.access>=0&&r.access<=100,"invalid aggregate state");
        check(r.pop.size()>=groups&&r.pop.size()<=100000&&r.births>=0&&r.deaths>=0&&
              r.incoming>=0&&r.outgoing>=0&&r.assimilated>=0&&r.converted>=0,"invalid social statistics");
        for(const auto& p:r.pop){
            if(!p.id){check(!p.cash,"cash in empty POP");continue;}
            const int i=p.site;
            check(i>=0&&i<groups&&p.role>=0&&p.role<=2&&p.pay>=0&&p.pay<100000&&
                  p.assimilate_credit>=0&&p.convert_credit>=0&&p.practice>=0,"invalid job or social carry");
            const auto& s=b.slice(p.id);
            constexpr Q weekly_bound=100'000'000'000'000LL;
            check(p.week_income>=-weekly_bound&&p.week_income<=weekly_bound,"invalid weekly net income");
            for(auto v:{p.week_spent,p.week_needs,p.week_next})
                check(v>=0&&v<=weekly_bound,"invalid weekly budget");
            // Two fractional entitlements may sum to a whole unit on
            // any day. Settle the carry only at the next month close.
            for(auto value:{p.birth_credit,p.death_credit,p.education_credit,p.practice,
                            p.assimilate_credit,p.convert_credit})
                check(value>=0&&value<=1'000'000'000LL,"invalid social carry");
            check(b.grouped(p.id)&&
                  ids.insert(p.id).second&&b.demographic(s.key.demographic).region==regions[k]&&
                  (b.economic(s.key.economic).profession==professions[i]||
                   b.economic(s.key.economic).profession==occupation(i,p.role))&&p.cash>=0&&p.standard>=1&&p.standard<=60,
                  "invalid POP binding");
        }
        for(int i=0;i<=subsistence;++i){
            const auto& s=r.sites[i];
            check(s.idle_days>=0&&s.idle_days<=days&&(!s.idle_days||
                 (s.levels>0&&i<=trade&&i!=construction&&!jobs(b,k,i))),"invalid idle business");
            check(s.owner>=0&&s.owner<companies&&s.margin>=-1'000'000'000&&s.margin<=1'000'000'000&&
                  s.loss_days>=0&&s.loss_days<=days&&s.produced>=0&&s.produced<=1'000'000&&
                  s.wage>=1&&s.wage<=1000&&s.efficiency>=0&&s.efficiency<=100&&r.remaining(i)>=0,
                  "invalid aggregate building");
        }
        for(int i=0;i<goods;++i){
            const auto& q=r.market[i];
            check(q.price>=1&&q.price<=base[i]*3&&q.fill>=0&&q.fill<=100&&q.buy>=q.taken&&q.sell>=q.sold&&
                  q.sold>=0&&q.taken>=0,"invalid aggregate quote");
        }
    }
    check(ids.size()==b.slices().size(),"unbound aggregate POP");
    for(int g=0;g<goods;++g){
        const auto& q=market[g];const auto& a=states[0].market[g];const auto& z=states[1].market[g];
        check(q.buy==phaseb::add_checked(a.buy,z.buy)&&q.sell==phaseb::add_checked(a.sell,z.sell)&&
              q.taken==phaseb::add_checked(a.taken,z.taken)&&q.sold==phaseb::add_checked(a.sold,z.sold)&&
              q.exports>=0&&q.imports>=0&&q.imports==z.imports&&q.exports==z.exports&&
              phaseb::add_checked(q.taken,q.exports)==phaseb::add_checked(q.sold,q.imports)&&
              (g!=power||(!q.imports&&!q.exports&&a.taken==a.sold&&z.taken==z.sold)),
              "national and local orders disagree");
    }
    for(const auto& f:firms)
        check(f.cash>=0&&f.debt>=0&&f.debt<=1'000'000'000LL&&f.parent>=-1&&f.parent<companies&&
              f.public_pct>=0&&f.parent_pct>=0&&f.worker_pct>=0&&f.parent_pct+f.public_pct+f.worker_pct<=100&&
              (!f.parent_pct||f.parent>=0),"invalid corporate financing");
    for(const auto& p:{investment,public_work})
        check(p.region>=0&&p.region<2&&p.site>=-1&&p.site<=shipping&&
              (p.site<subsistence||p.site>=railway)&&p.firm>=0&&p.firm<companies&&
              p.progress>=0&&p.progress<work_required,"invalid aggregate project");
    for(const auto& route:{inland,sea})check(route.distance>=0&&route.distance<=10000&&
        route.used>=0&&route.used<=route.capacity,"invalid route capacity");
}
} // namespace vic25::aggregate
