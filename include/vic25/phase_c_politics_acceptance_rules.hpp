#pragma once
#include "vic25/phase_c_politics_identity.hpp"
#include <array>
#include <optional>
#include <string_view>

namespace vic25::phasec {
struct P2AcceptanceLawEffect {
    bool can_vote{};
    std::int32_t political_strength_ppm{1'000'000};
    std::int32_t wage_ppm{1'000'000};
    std::int32_t vote_strength_ppm{1'000'000};
    bool government{true},military{true},assimilate{};
    std::int32_t assimilation_bonus_ppm{};
};

// Citizenship-specific tier terms checked against 1.15.3. The shared P2
// catalogue supplies national percentages and religious law terms separately.
inline std::optional<P2AcceptanceLawEffect> p2_acceptance_law_effect(
        std::string_view law,P2AcceptanceLevel level) {
    using Percentages=std::array<int,5>;
    struct Policy {
        std::string_view id;
        unsigned vote_from,government_from,military_from,assimilate_through;
        Percentages influence,wage,vote,assimilation_bonus;
    };
    static constexpr Policy policies[]{
        {"subjecthood",2,2,1,4, {60,70,80,90,100}, {60,70,80,90,100}, {100,100,75,100,100}, {}},
        {"official_nationality",2,2,1,3, {60,70,80,90,100}, {60,70,80,90,100}, {100,100,75,100,100}, {}},
        {"ethnostate",3,2,1,4, {50,60,70,85,125}, {50,60,75,85,125}, {100,100,100,50,100}, {0,5,15,0,0}},
        {"national_supremacy",2,2,1,4, {60,70,80,90,120}, {60,70,80,90,120}, {100,100,50,75,100}, {0,5,15,0,0}},
        {"racial_segregation",2,2,1,4, {70,80,90,110,110}, {70,80,90,105,115}, {100,100,75,100,100}, {0,5,15,0,0}},
        {"cultural_exclusion",1,1,0,4, {70,80,90,110,110}, {70,80,90,100,105}, {100,75,100,100,100}, {0,5,15,0,0}},
        {"multicultural",0,0,0,4, {100,100,100,100,100}, {80,90,95,100,100}, {100,100,100,100,100}, {}}
    };
    const auto i=static_cast<unsigned>(level);
    if(i>=5)return std::nullopt;
    for(const auto& p:policies)if(p.id==law)
        return P2AcceptanceLawEffect{i>=p.vote_from,p.influence[i]*10'000,
            p.wage[i]*10'000,p.vote[i]*10'000,i>=p.government_from,i>=p.military_from,
            i>0&&i<=p.assimilate_through,p.assimilation_bonus[i]*10'000};
    return std::nullopt;
}
} // namespace vic25::phasec
