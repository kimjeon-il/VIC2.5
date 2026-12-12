#pragma once
#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "vic25/phase_c_p1.hpp"

namespace vic25::phasec {
// The first seven entries correspond to the institutional (not flat)
// sources in the law catalogue. Core offices use the existing civil service.
struct Portfolio {
    std::string_view id,domain,abolished;
    P1InstitutionKind service;
};
inline constexpr std::array<Portfolio,10> portfolios{{
    {"interior","internal_security","no_home_affairs",P1InstitutionKind::interior},
    {"police","policing","no_police",P1InstitutionKind::policing},
    {"education","education_system","no_schools",P1InstitutionKind::education},
    {"health","health_system","no_health_system",P1InstitutionKind::healthcare},
    {"welfare","welfare","no_social_security",P1InstitutionKind::welfare},
    {"labor","labor_rights","no_workers_rights",P1InstitutionKind::labor},
    {"colonies","colonization","no_colonial_affairs",P1InstitutionKind::colonies},
    {"finance","taxation","",P1InstitutionKind::administration},
    {"foreign","trade_policy","",P1InstitutionKind::administration},
    {"defence","army_model","",P1InstitutionKind::administration}
}};
inline const Portfolio* portfolio(std::string_view id) {
    for(const auto& p:portfolios)if(p.id==id)return &p;
    return nullptr;
}
inline const Portfolio* service_portfolio(P1InstitutionKind kind) {
    if(kind==P1InstitutionKind::administration)return nullptr;
    for(const auto& p:portfolios)if(p.service==kind)return &p;
    return nullptr;
}
struct MinisterProfile {
    std::string specialty,party;
};
struct Cabinet {
    bool separate_appointee{};
    std::map<std::string,MinisterProfile> candidates; // existing political person IDs
    std::map<std::string,std::string> ministers; // portfolio -> person
};
struct Appointment {
    std::string executive,person;
    std::uint64_t revision{};
};
struct MinisterChoice {
    std::string person,party,group;
    int skill{},alignment{},efficiency_ppm{};
    bool allied{};
};
struct MinistryView {
    std::string id,law,holder,pending;
    bool enabled{},can_replace{};
    int efficiency_ppm{},operation_ppm{};
    std::int64_t capacity{},served{};
    std::vector<MinisterChoice> choices;
};
} // namespace vic25::phasec
