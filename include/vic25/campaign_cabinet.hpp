#pragma once
#include "vic25/phase_c.hpp"

namespace vic25::phasec {
// Fictional opening roster for the playable trials only. Anchor each role
// to a different existing adult. Loading a save never invokes this helper.
inline void seed_campaign_cabinet(IntegratedWorld& c,const std::string& tag,
        phaseb::Id residents,const std::string& majority={},
        const std::string& other={},const std::string& group={}) {
    std::map<std::string,MinisterProfile> roster;
    const auto count=std::min<People>(12,c.people().slice(residents).count);
    for(int i=0;i<count;++i) {
        const auto id=tag+"-C"+std::to_string(i+1);
        c.seed_person_anchor(id,residents);
        PoliticalCharacter person;
        person.country=tag;person.person_id=id;
        person.roles=static_cast<std::uint8_t>(PoliticalRole::civil_officer);
        const bool reform=i%3!=1;
        if(reform)person.interest_group=group;
        person.ideology=reform?"reform":"traditional";
        person.popularity_ppm=(6-i)*25'000;
        person.law_preferences={{"education_system",reform?"public_schools":"religious_schools"},
            {"taxation",reform?"proportional_taxation":"per_capita_based_taxation"},
            {"welfare",reform?"old_age_pension":"poor_laws"}};
        c.p1_register_political_character(std::move(person));
        roster.emplace(id,MinisterProfile{
            i<static_cast<int>(portfolios.size())?std::string(portfolios[i].id):"",
            reform?majority:other});
    }
    c.seed_cabinet(tag,std::move(roster));
    if(count>=11)c.seed_character_trait(tag+"-C11","administrator");
    if(count>=12)c.seed_character_trait(tag+"-C12","corrupt");
}
} // namespace vic25::phasec
