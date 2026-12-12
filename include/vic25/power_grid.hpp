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
    std::vector<Input> materials;
};
inline const Generator& generator(const std::string& key) {
    static const Generator options[]{
        {"early","",6,2,{{"coal",2},{"engines",1},{"copper",1}}},
        {"turbine","steam_turbine",11,2,{{"coal",3},{"engines",2},{"copper",1}}},
        {"oil","oil_turbine",17,2,{{"oil",4},{"engines",2},{"copper",1}}}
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
