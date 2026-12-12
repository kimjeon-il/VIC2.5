#pragma once
namespace vic25::phasec {
inline std::map<std::string,People> IntegratedWorld::service_population(
        const std::string& country,P1InstitutionKind kind)const {
    using K=P1InstitutionKind;
    std::map<std::string,People> result;
    const auto welfare=kind==K::welfare?p2_selected_law(country,"welfare"):std::nullopt;
    for(const auto& [id,row]:people_.slices()) {
        const auto& region=people_.demographic(row.key.demographic).region;
        const auto owner=sovereignty_.find(region);
        if(owner==sovereignty_.end()||owner->second!=country||
           p1_region_incorporated(region)!=std::optional<bool>{kind!=K::colonies})continue;
        const auto& job=people_.economic(row.key.economic);
        const auto age=people_.age_months_slice(id);
        if(kind==K::education) {
            using S=phaseb::School;
            const auto school=people_.education(job.education).school;
            if(!((school==S::none&&age>=8*12&&age<65*12)||
                 (school==S::primary&&age>=13*12&&age<30*12)||
                 (school==S::secondary&&age>=18*12&&age<27*12)))continue;
        }
        if(welfare=="old_age_pension"&&job.labor_class!="retired")continue;
        if((kind==K::labor||welfare=="wage_subsidies")&&job.labor_class!="employee")continue;
        if(welfare=="poor_laws"&&people_.employed(id)>0)continue;
        result[region]=phaseb::add_checked(result[region],row.count);
    }
    return result;
}
inline People IntegratedWorld::service_targets(const std::string& country,
        P1InstitutionKind kind,const std::string& region)const {
    People total=0;
    for(const auto& [area,count]:service_population(country,kind))
        if(region.empty()||region==area)total=phaseb::add_checked(total,count);
    return total;
}
// A single ungraded source amount for every institutional catalogue row.
// Flat national modifiers keep their existing, separate legal path.
inline std::int64_t IntegratedWorld::service_effect(const std::string& country,
        const Portfolio& p,std::string_view key,int reach)const {
    if(!reach||!policy_active(country,p))return 0;
    const auto law=p2_selected_law(country,std::string(p.domain));
    if(!law)return 0;
    static const auto amounts=[] {
        std::map<std::pair<std::string_view,std::string_view>,std::int64_t> data;
        for(const auto& row:p2_catalog_115().modifiers)
            if(row.institution&&!row.boolean&&!row.sponsor)
                data[{row.source_id,row.key}]+=static_cast<std::int64_t>(std::llround(row.value*1'000'000.0));
        return data;
    }();
    const auto source=p2_catalog_canonical_choice(*law);
    const auto row=amounts.find({source,key});
    std::int64_t base=row==amounts.end()?0:row->second;
    const auto id=official(country,p);
    if(has_trait(id,department(p).trait)) {
        if(p.id=="education"&&key=="state_education_access_add")base+=25'000;
        if(p.id=="health"&&key=="state_mortality_mult")base-=10'000;
        if(p.id=="interior"&&key=="political_movement_radicalism_add")base-=10'000;
        if(p.id=="police"&&key.starts_with("state_radicalism_increases_"))base-=10'000;
        if(p.id=="labor"&&key=="building_minimum_wage_mult"&&base)base+=10'000;
        if(p.id=="colonies"&&key=="state_migration_pull_unincorporated_mult"&&base)base+=20'000;
        if(p.id=="welfare"&&*law=="old_age_pension"&&key=="state_welfare_payments_add")base+=50'000;
        if(p.id=="welfare"&&*law=="wage_subsidies"&&key=="building_minimum_wage_mult"&&base)base+=10'000;
    }
    return base>=0?p4_scaled(base,reach,1'000'000):-p4_scaled(-base,reach,1'000'000);
}
inline std::int64_t IntegratedWorld::institutional_effect_ppm(
        const std::string& country,P1InstitutionKind kind,std::string_view key)const {
    const auto* p=service_portfolio(kind);
    if(!p||!has_cabinet(country)||!policy_active(country,*p))return 0;
    const auto base=service_effect(country,*p,key,1'000'000);
    if(!base)return 0;
    const auto reach=service_operation(country,kind);
    return base>=0?p4_scaled(base,reach,1'000'000):-p4_scaled(-base,reach,1'000'000);
}
inline std::int64_t IntegratedWorld::regional_effect_ppm(const std::string& country,
        P1InstitutionKind kind,std::string_view key,const std::string& region)const {
    const auto* p=service_portfolio(kind);
    if(!p||!has_cabinet(country)||!policy_active(country,*p))return 0;
    People capacity=0;
    for(const auto& [id,link]:p1_institutions_) {
        if(link.country==country&&link.kind==kind&&public_institutions_.at(id).region==region)
            capacity=phaseb::add_checked(capacity,p1_institution_capacity(id).usable_slots);
    }
    if(!capacity)return 0;
    const auto n=service_targets(country,kind,region);
    return n?service_effect(country,*p,key,static_cast<int>(p4_scaled(
        1'000'000,std::min(capacity,n),n))):0;
}
} // namespace vic25::phasec
