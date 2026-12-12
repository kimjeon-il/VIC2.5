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
constexpr Amount equity_share(Amount pool){
    return pool<60'000?75:pool<180'000?50:25;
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
