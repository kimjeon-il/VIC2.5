#pragma once
#include "vic25/phase_c.hpp"
#include "vic25/day_budget.hpp"

namespace vic25::phased {
struct Input { std::string good; Quantity per_unit{}; };

// All quantities are indivisible scenario units. Only the material rows
// below enter the inventory. Generation and delivery exist for one day.
struct Generator {
    std::string key,technology;
    Quantity gross;
    phaseb::People crew;
    int skill;
    std::vector<Input> materials;
};
inline const Generator& generator(const std::string& key) {
    static const Generator options[]{
        {"early","",6,2,10,{{"coal",2},{"engines",1},{"copper",1}}},
        {"turbine","steam_turbine",11,2,30,{{"coal",3},{"engines",2},{"copper",1}}},
        {"oil","oil_turbine",17,2,45,{{"oil",4},{"engines",2},{"copper",1}}}
    };
    for(const auto& g:options)if(g.key==key)return g;
    throw std::invalid_argument("unknown generation technique");
}
struct LocalGrid {
    std::string site,technique;
    Quantity transfer_limit{},loss_per_run{};
    phasec::Money rate{};
    [[nodiscard]] Quantity net()const{return generator(technique).gross-loss_per_run;}
    [[nodiscard]] Quantity runs_for(Quantity units)const {
        return units/net()+(units%net()!=0);
    }
};
struct FuelPurchase {
    std::string seller,good;
    Quantity amount{};
    phasec::Money price{};
};
struct FuelPlan {
    Quantity runs{};
    std::vector<FuelPurchase> purchases;
};

// Use the same whole-run feasibility test for a quote and a firm order.
// A failed order must not leave a partially bought bundle on the books.
inline FuelPlan plan_fuel(const phasec::IntegratedWorld& c,const LocalGrid& grid,
        const std::string& buyer,Quantity limit,bool procure) {
    const auto& f=c.facility(grid.site);
    const auto& inputs=generator(grid.technique).materials;
    FuelPlan plan;
    if(limit<=0)return plan;
    using Sellers=std::map<std::string,Quantity>;
    std::map<std::string,Sellers> offers;
    if(procure) {
        for(const auto& [key,stock]:c.physical_inventory()) {
            if(stock<=0||key.region_id!=f.region||key.holder_id==f.owner||
               key.holder_id==buyer||!c.has_actor(key.holder_id))continue;
            if(std::any_of(inputs.begin(),inputs.end(),[&](const Input& row) {
                    return key.good_id==row.good;
                }))
                offers[key.good_id][key.holder_id]=c.phase_d_material_available(
                    key.holder_id,f.region,key.good_id);
        }
    }
    const auto fits=[&](Quantity runs,bool commit) {
        auto cash=c.phase_d_cash_available(f.owner);
        for(const auto& row:inputs) {
            auto gap=phaseb::mul_checked(runs,row.per_unit)-
                     c.phase_d_material_available(f.owner,f.region,row.good);
            if(gap<=0)continue;
            if(!procure||!c.has_market(f.region,row.good)||!offers.contains(row.good))
                return false;
            const auto price=c.market(f.region,row.good).price;
            if(gap>cash/price)return false;
            cash-=phaseb::mul_checked(gap,price);
            for(const auto& [seller,qty]:offers.at(row.good)) {
                if(qty<=0)continue;
                const auto take=std::min(gap,qty);
                if(commit)plan.purchases.push_back({seller,row.good,take,price});
                gap-=take;
                if(!gap)break;
            }
            if(gap)return false;
        }
        return true;
    };
    while(plan.runs<limit) {
        const auto mid=limit-(limit-plan.runs)/2;
        if(fits(mid,false))plan.runs=mid;
        else limit=mid-1;
    }
    if(plan.runs&&procure)fits(plan.runs,true);
    return plan;
}

struct PowerDraw {
    std::string recipe;
    Quantity requested{},batches{}; // whole production lots
};
struct PowerDelivery {
    std::string region;
    std::int64_t month{},day{};
    Quantity runs{},generated{},loss{},curtailed{},requested{},delivered{};
    phasec::Money paid{};
    std::vector<PowerDraw> draws;
};
} // namespace vic25::phased
