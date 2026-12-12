#pragma once
#include <array>
#include <cstdint>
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
// Shared by policy evaluation and candidate previews. A law qualifier
// restricts the target without deriving new powers from a personal trait.
struct PortfolioImpact {
    std::string_view work,law,key,label;
    int delta_ppm;
};
inline constexpr std::array<PortfolioImpact,11> portfolio_impacts{{
    {"education","","state_education_access_add","교육 접근성",25'000},
    {"health","","state_mortality_mult","사망률 보정",-10'000},
    {"interior","","political_movement_radicalism_add","운동 급진성",-10'000},
    {"police","","state_radicalism_increases_","차별에 따른 급진화",-10'000},
    {"labor","worker_protections","building_minimum_wage_mult","최저임금 보정",10'000},
    {"colonies","internal_colonization","state_migration_pull_unincorporated_mult","이주 유인",20'000},
    {"welfare","old_age_pension","state_welfare_payments_add","연금 집행 한도",50'000},
    {"welfare","wage_subsidies","building_minimum_wage_mult","최저임금 보정",10'000},
    {"finance","","office_output","관청 산출",100'000},
    {"foreign","","diplomatic_capacity","외교 행정력 공급",100'000},
    {"defence","","commander_cost","지휘 행정비",-100'000}
}};
inline constexpr int administrator_delta=-100'000,corruption_delta=100'000;
inline const PortfolioImpact* portfolio_impact(const Portfolio& p,std::string_view choice) {
    for(const auto& item:portfolio_impacts)
        if(item.work==p.id&&(item.law.empty()||item.law==choice))return &item;
    return nullptr;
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
        int year,const Portfolio& p) {
    using G=P1GovernancePrinciple;
    const auto& rule=department(p);
    const bool royal=regime==G::monarchy||regime==G::social_monarchy;
    const std::string subject(rule.subject);
    if(royal&&tag=="KOR"&&year>=1894&&year<1910) {
        struct HistoricalName {std::string_view id,early,late;};
        static constexpr std::array<HistoricalName,5> korean{{
            {"foreign","외무아문","외부"},{"finance","탁지아문","탁지부"},
            {"interior","내무아문","내부"},{"education","학무아문","학부"},
            {"defence","군무아문","군부"}
        }};
        for(const auto& historic:korean)if(historic.id==p.id) {
            const std::string name(year==1894?historic.early:historic.late);
            return {name,name+"대신",name+"대신"};
        }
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
