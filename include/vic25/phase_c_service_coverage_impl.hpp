#pragma once
namespace vic25::phasec {
inline std::map<std::string,People> IntegratedWorld::service_population(
        const std::string& country,P1InstitutionKind kind)const {
    using K=P1InstitutionKind;
    std::map<std::string,People> result;
    if(aggregate_&&country=="A") {
        for(int k=0;k<2;++k){
            const auto& r=aggregate_->states[k];
            const auto inactive=r.persons(people_,aggregate::dependents);
            auto n=aggregate_->population(people_,k);
            if(kind==K::welfare){
                const auto law=p2_selected_law(country,"welfare");
                n=law=="old_age_pension"?inactive/4:law=="poor_laws"?aggregate_->jobless(people_,k):
                   law=="wage_subsidies"?n-inactive-aggregate_->jobless(people_,k)-
                        r.persons(people_,aggregate::owners):0;
            } else if(kind==K::education)n=inactive/2;
            else if(kind==K::labor)n-=inactive;
            else if(kind==K::colonies)n=0;
            if(n>0)result[aggregate::regions[k]]=n;
        }
        return result;
    }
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
        const auto eligible=welfare=="poor_laws"?row.count-people_.employed(id):row.count;
        if(eligible>0)result[region]=phaseb::add_checked(result[region],eligible);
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
    if(const auto* effect=portfolio_impact(p,*law);
       effect&&has_trait(id,department(p).trait)&&
       (key==effect->key||(p.id=="police"&&key.starts_with(effect->key))))
        base+=effect->delta_ppm;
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
    // Aggregate school, medical and welfare operations remain physical paid services.
    // Their regional institutional law bonuses, like the detailed path,
    // affect only verified incorporated territory of the sovereign.
    if(aggregate_&&country=="A"&&
       (kind==P1InstitutionKind::education||kind==P1InstitutionKind::healthcare||
        kind==P1InstitutionKind::welfare)&&
       (!is_sovereign_region(region,country)||
        p1_region_incorporated(region)!=std::optional<bool>{true}))return 0;
    const auto* p=service_portfolio(kind);
    if(!p||!has_cabinet(country)||!policy_active(country,*p))return 0;
    People capacity=0;
    if(aggregate_&&country=="A")for(int i=0;i<2;++i)
        if(aggregate::regions[i]==region)capacity=aggregate::slots(aggregate_->states[i],kind);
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
