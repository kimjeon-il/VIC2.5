#pragma once
#include "vic25/aggregate_economy.hpp"
namespace vic25::aggregate {
inline phaseb::Education qualifications(const phaseb::World& b,phaseb::Id id){
    return b.education(b.economic(b.slice(id).key.economic).education);
}
inline phaseb::Demographic identity(const phaseb::World& b,phaseb::Id id){
    return b.demographic(b.slice(id).key.demographic);
}
inline std::size_t destination(Region& r,const phaseb::World& b,int site,int grade,
                               const phaseb::Demographic& d){
    std::size_t empty=r.pop.size();
    for(std::size_t j=0;j<r.pop.size();++j){
        auto& p=r.pop[j];
        if(!p.id){
            if(j>=groups&&empty==r.pop.size())empty=j;
        }else if(p.site==site&&p.role==grade&&identity(b,p.id)==d)return j;
    }
    if(!r.pop[site].id)empty=site;
    if(empty==r.pop.size())r.pop.emplace_back();
    auto& p=r.pop[empty];p={};p.site=site;p.role=grade;
    return empty;
}
inline phaseb::Id economy_for(phaseb::World& b,int k,int i,int grade,phaseb::Education ed){
    return b.economic_profile({regions[k],occupation(i,grade),i>=owners?"inactive":"wage",
        i>=owners?"inactive":"employee",b.education_profile(ed)});
}
// An empty slot carries no Phase B ID. Match an actual destination before
// moving money, education, political memory and partial demographic credits.
inline std::size_t relocate(Nation& n,phaseb::World& b,const Rules& law,int k,std::size_t j,
                            int target,int site,int grade,Q count,phaseb::Demographic d){
    auto& src=n.states[k];auto& dst=n.states[target];
    auto old=src.pop[j];
    const auto size=b.slice(old.id).count;
    check(count>0&&count<=size-law.protected_people(old.id),"reserved resident moved");
    d.region=regions[target];
    const auto pos=destination(dst,b,site,grade,d);
    auto& to=dst.pop[pos];
    auto& from=src.pop[j];
    const auto prior=to.id?b.slice(to.id).count:0;
    const auto incoming=qualifications(b,old.id);
    const auto combine=[&](Q left,Q right){return (left*prior+right*count+(prior+count)/2)/(prior+count);};
    auto education=prior?qualifications(b,to.id):incoming;
    auto e=prior?b.slice(to.id).key.economic:economy_for(b,target,site,grade,incoming);
    const auto h=b.household_profile({regions[target],names[site],"aggregate",1});
    const auto origin=identity(b,old.id);
    const bool changed=origin.culture!=d.culture||origin.religion!=d.religion;
    check(origin.citizenship==d.citizenship&&origin.legal_status==d.legal_status,"status changed during transfer");
    auto& slot=to.id;
    const Q moving_jobs=std::max<Q>(0,count-(size-b.employed(old.id)));
    if(moving_jobs)b.release(old.id,moving_jobs);
    const auto next=b.transfer(old.id,count,b.demographic_profile(d),e,h,
        target!=k?phaseb::EventKind::migration:phaseb::EventKind::occupation,0,
        changed?"lawful identity transition":target!=k?"household migration":"occupational mobility");
    check(!slot||slot==next,"multiple headcount owners");
    slot=next;
    education.literacy=static_cast<std::uint8_t>(combine(education.literacy,incoming.literacy));
    education.occupational_skill=static_cast<std::uint8_t>(combine(education.occupational_skill,incoming.occupational_skill));
    if(prior)b.group_education(slot,education);
    to.standard=combine(to.standard,old.standard);
    to.previous_standard=combine(to.previous_standard,old.previous_standard);
    to.practice=combine(to.practice,old.practice);
    to.education_credit=combine(to.education_credit,old.education_credit);
    for(auto field:{&Cohort::cash,&Cohort::income,&Cohort::spent,&Cohort::needs,&Cohort::week_income,
                    &Cohort::week_needs,&Cohort::week_spent,&Cohort::week_next,
                    &Cohort::birth_credit,&Cohort::death_credit,
                    &Cohort::assimilate_credit,&Cohort::convert_credit}){
        const Q value=old.*field;
        // Only the weekly net budget can be negative; the population
        // transfer splits both surplus and deficit without creating cash.
        const Q share=field==&Cohort::week_income&&value<0
            ?-phaseb::mul_checked(-value,count)/size
            :phaseb::mul_checked(value,count)/size;
        from.*field-=share;to.*field+=share;
    }
    if(law.transfer_opinion)law.transfer_opinion(old.id,next,count,size,prior);
    if(size==count)from={};
    if(moving_jobs&&changed&&site<=subsistence){
        const auto rights=law.social(target,d);
        if((site!=office||rights.government)&&(site!=barracks||rights.military)){
            const auto* job=b.job(slot);
            const Q wage=job?job->wage_per_month:std::max<Q>(1,old.pay)*30;
            to.pay=wage/30;
            b.hire(slot,moving_jobs,std::string(regions[target])+":"+names[site],
                   occupation(site,grade),wage,{});
        }
    }
    return pos;
}
inline int grade_count(int i){return factory(i)?3:1;}
inline Q job_target(int i,bool advanced,int grade,Q total){
    if(!factory(i))return total;
    const Q engineers=advanced?(total+5)/10:0;
    const Q machinists=(total+(advanced?2:4))/(advanced?4:9);
    return grade==2?engineers:grade==1?machinists:total-engineers-machinists;
}
inline bool qualified(const phaseb::Education& ed,int i,int grade){
    if((factory(i)&&grade==2)||i==generator||i==school||i==hospital)
        return ed.literacy>=40&&ed.occupational_skill>=15;
    if((factory(i)&&grade==1)||i==office||i==trade)
        return ed.literacy>=25&&ed.occupational_skill>=10;
    return true;
}
inline Q pay_rate(const Building& s,int i,int role,const phasec::P2SocialRights& rights,Q minimum){
    if(i==subsistence||i==construction)return s.wage;
    // The posted manufacturing wage is the base for each occupational premium.
    const Q premium=factory(i)?(role==2?140:role==1?115:100):100;
    return std::max<Q>(i<construction||i==trade?std::max<Q>(1,minimum):1,(s.wage*premium*rights.wage_ppm+50'000'000)/100'000'000);
}
inline bool admitted(const Rules& law,const phaseb::World& b,int k,const Cohort& p,int i,int role){
    const auto rights=law.social(k,identity(b,p.id));
    return (i!=office||rights.government)&&(i!=barracks||rights.military)&&
           qualified(qualifications(b,p.id),i,role);
}
inline void release_workers(Region& r,phaseb::World& b,int i,Q count){
    for(auto& p:r.pop)if(p.id&&p.site==i&&count>0){
        const auto fired=std::min(count,b.employed(p.id));
        if(fired)b.release(p.id,fired);
        count-=fired;
    }
}
inline Q payroll(const Region& r,const phaseb::World& b,int i){
    Q cost=0;
    for(const auto& p:r.pop)if(p.id&&p.site==i)cost+=b.employed(p.id)*p.pay;
    return cost;
}
inline Q fund_staff(Region& r,phaseb::World& b,int i,Q available){
    Q bill=0;
    for(auto& p:r.pop)if(p.id&&p.site==i&&b.employed(p.id)){
        const auto rate=std::max<Q>(1,p.pay);
        const Q employed=b.employed(p.id),paid=std::min(employed,(available-bill)/rate);
        if(paid<employed)b.release(p.id,employed-paid);
        bill+=rate*paid;
    }
    return bill;
}
template<class Weight,class Fn>
inline void distribute(Region& r,int site,Q amount,Weight weight,Fn receive){
    Q total=0;
    for(auto& p:r.pop)if(p.id&&p.site==site)total+=weight(p);
    check(total||!amount,"payment has no recipient");
    if(!total)return;
    Q cumulative=0,paid=0;
    for(auto& p:r.pop)if(p.id&&p.site==site){
        cumulative+=weight(p);
        const auto target=phaseb::mul_checked(amount,cumulative)/total;
        receive(p,target-paid);paid=target;
    }
}
inline void income(Region& r,const phaseb::World& b,int site,Q amount){
    if(!amount)return;
    if(!r.persons(b,site))site=r.persons(b,owners)?owners:dependents;
    distribute(r,site,amount,[&](auto& p){return b.slice(p.id).count;},
        [](auto& p,Q value){p.cash+=value;p.income+=value;});
}
} // namespace vic25::aggregate
