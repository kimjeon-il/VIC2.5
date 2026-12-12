#pragma once
#include <array>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <stdexcept>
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
struct DepartmentOrder {
    std::string executive;
    std::uint64_t revision{};
    bool establish{};
};
struct Career {
    std::set<std::string> traits;
    std::map<std::string,std::int64_t> days;
};
struct OfficeName {
    std::string ministry,title,short_title;
};
struct DepartmentRule {
    std::string_view id,parent,technology,study,subject,trait,trait_name;
};
inline constexpr std::array<DepartmentRule,10> departments{{
    {"interior","","","","내무","mediator","조정가"},
    {"police","interior","modern_policing","근대 경찰행정","경찰","legalist","법률가"},
    {"education","interior","education_administration","교육행정","교육","educator","교육자"},
    {"health","interior","public_health","공중보건","보건","physician","공중보건 전문가"},
    {"welfare","interior","social_insurance","사회보험","사회","reformer","사회개혁가"},
    {"labor","interior","labor_administration","노동행정","노동","labor_advocate","노동 전문가"},
    {"colonies","foreign","colonial_administration","식민행정","식민","colonial_officer","식민 행정관"},
    {"finance","","","","재무","accountant","재정 전문가"},
    {"foreign","","","","외교","diplomat","외교가"},
    {"defence","","","","국방","organizer","조직가"}
}};
inline const DepartmentRule& department(const Portfolio& p) {
    for(const auto& d:departments)if(d.id==p.id)return d;
    throw std::invalid_argument("invalid department");
}
inline std::string trait_label(std::string_view id) {
    for(const auto& d:departments)if(id==d.trait)return std::string(d.trait_name);
    if(id=="administrator")return "능숙한 행정가";
    if(id=="corrupt")return "부패함";
    if(id=="negotiator")return "협상가";
    return {};
}
// Subjects and offices are independent of their localized display names.
inline OfficeName office_name(std::string_view tag,P1GovernancePrinciple regime,
        int year,const Portfolio& p,bool combined_health=false) {
    using G=P1GovernancePrinciple;
    const auto& rule=department(p);
    const bool royal=regime==G::monarchy||regime==G::social_monarchy;
    const std::string subject=combined_health?"보건복지":std::string(rule.subject);
    if(royal&&tag=="KOR"&&year>=1894&&year<1910) {
        const std::string stem=p.id=="foreign"?"외":p.id=="finance"?"탁지":
            p.id=="interior"?"내":p.id=="education"?"학":p.id=="defence"?"군":subject;
        const std::string name=year==1894?(p.id=="foreign"?"외무":subject)+"아문":stem+"부";
        return {name,name+"대신",name+"대신"};
    }
    if(royal&&tag=="JAP"&&year>=1885) {
        const std::string stem=p.id=="foreign"?"외무":p.id=="finance"&&year<2001?"대장":
            p.id=="education"?"문부":subject;
        return {stem+"성",stem+"대신",stem+"대신"};
    }
    if(regime==G::council_republic)
        return {subject+"인민위원부",subject+"인민위원",subject+"위원"};
    if(regime==G::corporate_state)
        return {subject+"국",subject+"국장",subject+"국장"};
    return {subject+"부",subject+"부장관",subject+"장관"};
}
struct MinisterChoice {
    std::string person,party,group;
    int alignment{},legitimacy_delta{};
    std::string traits,effects;
    bool allied{};
};
struct MinistryView {
    std::string id,law,holder,pending;
    bool enabled{},can_replace{};
    int operation_ppm{};
    bool has_work{},law_ok{},researched{},can_organize{};
    OfficeName name;
    std::string parent,owner,study,organization,traits,effects,duties;
    std::int64_t eligible{};
    std::int64_t capacity{},served{};
    std::vector<MinisterChoice> choices;
};
} // namespace vic25::phasec
