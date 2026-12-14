#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

// Default campaign policy. Input units are percentages, except for the
// monthly population rates (per million) and tax bases (per thousand).
namespace vic25::aggregate::policy {
using Amount=std::int64_t;
constexpr Amount private_allocation(std::string_view law){
    if(law=="traditionalism")return 25;
    if(law=="laissez_faire")return 75;
    if(law=="command_economy")return 10;
    if(law=="cooperative_ownership")return 35;
    return 50;
}
constexpr std::array<Amount,5> head_tax{400,550,700,850,1000};
// VIC2.5 workers per building level, independent of opening population.
// Full utilisation still means one complete recipe in either method.
struct FactoryStaff {
    Amount basic,automated;
    constexpr Amount jobs(bool powered)const{return powered?automated:basic;}
};
constexpr FactoryStaff steel_mill{28,18},tool_shop{26,14},textile_mill{28,16},food_plant{24,16};
constexpr Amount price_limit=75,market_weight=75;
constexpr Amount quote(Amount base,Amount buy,Amount sell){
    const auto thin=std::min(buy,sell);
    const auto gap=std::max(buy,sell)-thin;
    const auto movement=gap==0?0:gap>=thin?price_limit:price_limit*gap/thin;
    return std::max<Amount>(1,(base*(100+(buy>=sell?movement:-movement))+50)/100);
}
constexpr Amount throughput(Amount previous,Amount fill) {
    if(!fill)return 25;
    if(fill<50)return std::clamp<Amount>(previous-1,50,95);
    return std::min<Amount>(100,previous+1);
}
// The treasury is the gold reserve. Annualise current value added for a
// guideline only. A second balance would create spendable cash twice.
constexpr Amount gold_reference(Amount daily_value){
    return std::max<Amount>(1000,73*std::clamp<Amount>(daily_value,0,1'000'000'000'000LL));
}
constexpr int review_days=28;
// Regional applicants per recruitment round, expressed as a divisor.
constexpr Amount matching_rounds=3;
// Equipment per staffed level and divisors for household demand.
constexpr Amount replacement_tools=2,machine_parts=1;
constexpr Amount equipment_need=180,clothing_need=120;
constexpr Amount surplus_sales_pct=50,investment_horizon=730;
// Keep a small share of demand visible to potential new suppliers even
// after a complete stockout. A full order book weighs five times as much.
constexpr Amount demand_weight(Amount fill){return 25+fill;}
constexpr Amount capital_seed=4'000;
constexpr Amount working_days=7;
constexpr Amount trade_float=900'000;
constexpr Amount equity_share(Amount pool,Amount liquidity,Amount savings,bool project){
    if(pool>=120'000)return 0;
    if(pool<16'000)return project?40:15;
    if(!project||liquidity<12'000+savings/5)return 0;
    return pool<40'000?60:25;
}
// A cash-poor overseas market offers its goods more cheaply. Repricing
// changes the terms of new orders only, never the existing cash balance.
constexpr Amount trade_index(Amount funds){
    if(funds<trade_float/2)return 45+55*funds/(trade_float/2);
    if(funds>trade_float)return 100+std::min<Amount>(85,(funds-trade_float)/5'000);
    return 100;
}
constexpr Amount births(Amount wealth){
    return 4500-260*std::clamp<Amount>(wealth-10,0,15);
}
constexpr Amount mortality(Amount wealth){
    if(wealth<=5)return 5500-200*wealth;
    if(wealth<=15)return 4500-338*(wealth-5);
    return 1120-67*std::min<Amount>(10,wealth-15);
}
constexpr bool can_upgrade(Amount income,Amount next_cost){
    return income*100>=next_cost*102;
}
constexpr bool deficit(Amount income,Amount current_cost){
    return income*100<current_cost*98;
}
} // namespace vic25::aggregate::policy
