#pragma once
#include "vic25/aggregate_trade.hpp"
#include "vic25/aggregate_social.hpp"
namespace vic25::aggregate {

// A day is cleared against yesterday's posted prices. Only funded orders
// enter the book. Short delivery affects the next production run. Nothing
// in this scratch book is an inventory, receivable or persistent contract.
inline Basket construction_recipe_units(Q builders,bool mechanized){
    Basket recipe{};
    if(mechanized){
        recipe[steel]=builders/3;
        recipe[tools]=builders/6;
    }else{
        recipe[wood]=builders/2;
        recipe[fiber]=builders/5;
        recipe[ore]=builders/5;
        recipe[tools]=builders/10;
    }
    return recipe;
}
struct Book {
    std::vector<Basket> needs;
    std::vector<Q> next_cost,received,paid_direct_tax;
    std::array<Basket,construction> inputs{};
    std::array<Q,trade+1> reserve{};
    Basket civil{},civil_requested{},works{},upkeep{};
    Q public_ratio{},builders{},staff{},military{},private_budget{},public_budget{};
};
inline Q cost(const Region& r,const Basket& order){
    Q total=0;
    for(int i=0;i<goods;++i)total+=order[i]*r.market[i].price;
    return total;
}
inline void order(Region& r,Basket& items,Q limit){
    const auto full=cost(r,items);
    for(int i=0;i<goods;++i){
        if(full>limit)items[i]=phaseb::mul_checked(items[i],limit)/full;
        r.market[i].buy+=items[i];
    }
}
// Staffing determines utilisation. Raw material and electricity quantities
// are specified per full level, including when only part of a crew is hired.
inline Basket input_orders(int i,bool advanced,Q workers) {
    const auto& recipe=recipes.at(i);
    const Q staff=jobs_per_level(i,advanced);
    const auto units=[&](Q full){return (full*workers+staff-1)/staff;};
    Basket inputs{};
    if(recipe.need)inputs[recipe.input]=units(recipe.need);
    if(recipe.extra)inputs[recipe.second]=units(recipe.extra);
    if(advanced)inputs[power]=units(24);
    // Routine replacement of worn tools and machine parts is a production
    // input. The tool shop does not order its own product.
    if(i<construction&&i!=workshop&&i!=mine)
        inputs[tools]+=units(advanced?policy::replacement_tools:policy::replacement_tools/2);
    if(advanced&&i!=mill&&i!=workshop)inputs[steel]+=units(policy::machine_parts);
    return inputs;
}
inline Q output_at(int i,bool advanced,Q workers,Q yield_ppm=0,bool preserve_positive_unit=false) {
    const Q volume=recipes.at(i).volume*workers/jobs_per_level(i,advanced);
    const Q normal=advanced?pct(volume,135):volume;
    // The detailed recipe path uses this same bounded fixed-point yield
    // convention, leaving paid materials and staffing unchanged.
    const auto multiplier=std::clamp<Q>(1'000'000+yield_ppm,0,2'000'000);
    const auto adjusted=phaseb::mul_checked(normal,multiplier)/1'000'000;
    return preserve_positive_unit&&multiplier>0&&normal>0?std::max<Q>(1,adjusted):adjusted;
}
inline Q regional_recipe_output(const Rules& law,int k,int i,bool advanced,Q workers){
    return output_at(i,advanced,workers,law.recipe_yield_ppm(k,i),
                     law.colonial_recipe_yield_ppm[k][i]<0);
}
// Future recruits' identities are unknown; the statutory minimum is
// already known and cannot be omitted from the neutral posted payroll.
inline Q posted_pay(const Building& s,int i,bool advanced,Q count,Q minimum){
    Q bill=0;
    for(int role=0;role<grade_count(i);++role)
        bill+=job_target(i,advanced,role,count)*pay_rate(s,i,role,{},minimum);
    return bill;
}
inline Q returns(const Region& r,int i,bool advanced,const Rules& law,int k=0) {
    const auto staff=jobs_per_level(i,advanced);
    const auto& m=r.market[recipes.at(i).product];
    Q sales=regional_recipe_output(law,k,i,advanced,staff)*m.price;
    if(m.sell)sales=pct(sales,std::min<Q>(100,15+ratio(m.sold,m.sell)));
    return sales-posted_pay(r.sites[i],i,advanced,staff,law.minimum_wage)-cost(r,input_orders(i,advanced,staff));
}
// At an existing factory, the same-role incumbents can be priced under
// today's rights before comparing methods. Follow labor's regional row
// order and whole-facility grade limits; newly hired or promoted workers
// keep the neutral statutory estimate, never an inferred identity.
inline Q incumbent_method_payroll(const Region& r,int k,int i,bool advanced,const Rules& law,
                                  const phaseb::World& people){
    const auto& site=r.sites[i];
    const Q total=site.levels*jobs_per_level(i,advanced);
    std::array<Q,3> remaining{};
    for(int grade=0;grade<grade_count(i);++grade)
        remaining[grade]=job_target(i,advanced,grade,total);
    Q bill=0;
    for(const auto& p:r.pop)if(p.id&&p.site==i&&p.role<grade_count(i)&&
           remaining[p.role]&&admitted(law,people,k,p,i,p.role)){
        const Q target=std::min(remaining[p.role],people.slice(p.id).count);
        const Q retained=std::min(target,people.employed(p.id));
        bill+=retained*pay_rate(site,i,p.role,law.social(k,identity(people,p.id)),law.minimum_wage);
        bill+=(target-retained)*pay_rate(site,i,p.role,{},law.minimum_wage);
        remaining[p.role]-=target;
    }
    for(int grade=0;grade<grade_count(i);++grade)
        bill+=remaining[grade]*pay_rate(site,i,grade,{},law.minimum_wage);
    return bill;
}
inline bool best_method(const Region& r,int i,const Rules& law,const phaseb::World* people=nullptr,int k=0) {
    if(!law.mechanized||i==generator||r.market[power].fill<=60||
       r.market[power].sell<=0)return false;
    const auto expected=[&](bool advanced){
        const auto neutral=returns(r,i,advanced,law,k);
        if(!people||!factory(i)||!r.sites[i].levels)return neutral;
        // Preserve the existing per-level physical sales/input forecast.
        // Only replace the repeated neutral payroll with exact retained
        // wages and neutral vacant posts across all levels.
        const auto& site=r.sites[i];
        const auto staff=jobs_per_level(i,advanced);
        return (neutral+posted_pay(site,i,advanced,staff,law.minimum_wage))*site.levels-
            incumbent_method_payroll(r,k,i,advanced,law,*people);
    };
    return expected(true)>expected(false);
}
inline Q investable(const Nation& n){
    // Liquidity is already net of loans. Protect near-term withdrawals.
    return std::min(n.savings,std::max<Q>(0,n.liquidity-12'000-n.savings/5));
}
inline void subscribe(Nation& n,Q amount){
    check(amount>=0&&amount<=investable(n),"insufficient subscription funds");
    n.savings-=amount;n.liquidity-=amount;n.pool+=amount;
}
inline void issue(Firm& f,Q equity) {
    if(!equity)return;
    const Q previous=f.cash;
    f.cash+=equity;
    f.public_pct=f.public_pct*previous/f.cash;
    f.parent_pct=f.parent_pct*previous/f.cash;
    f.worker_pct=f.worker_pct*previous/f.cash;
}
inline void found(Nation& n,Firm& f,Q seed) {
    check(!f.active&&n.pool>=seed,"unfunded business opening");
    const auto generation=f.generation+1;
    n.pool-=seed;f={};f.cash=seed;f.generation=generation;f.active=true;++n.founded;
}
// Reprice known staff under the current law (the previous day's wage
// may be stale). Only unfilled posts use the neutral posted/legal rate;
// the identities of future applicants are not known before recruitment.
inline Q trade_shift_payroll(const Nation& n,const Rules& law,const phaseb::World* people=nullptr){
    const auto& r=n.states[1];const auto& site=r.sites[trade];
    Q remaining=jobs_per_level(trade),bill=0;
    if(people)for(const auto& p:r.pop)if(p.id&&p.site==trade&&remaining){
        const Q count=std::min(remaining,people->employed(p.id));
        const auto rights=law.social(1,identity(*people,p.id));
        bill+=count*pay_rate(site,trade,p.role,rights,law.minimum_wage);
        remaining-=count;
    }
    return bill+remaining*pay_rate(site,trade,0,{},law.minimum_wage);
}
inline Q trade_opportunity(const Nation& n,const Rules& law,const phaseb::World* people=nullptr){
    if(law.closed||law.partner_trade_closed||law.blockade||n.sea.cut)return 0;
    const auto& port_state=n.states[1];
    const Q staff=jobs_per_level(trade);
    const Q capacity=std::min({port_state.ports*210,port_state.ships*180,staff*26});
    const Q freight=1+n.sea.distance/300;
    const auto plan=plan_sea(n,law,capacity,freight,policy::trade_index(n.foreign));
    return plan.revenue(freight)-trade_shift_payroll(n,law,people);
}
inline bool stalled(const Nation& n,const phaseb::World& b,int k,int i){
    const auto& s=n.states[k].sites[i];
    if(i>=construction||s.idle_days||!s.levels||n.observations<policy::review_days||
       n.jobs(b,k,i)||s.owner==state)return false;
    const auto h=n.activity(k,i);
    return !h.made&&h.orders>0;
}
using InvestmentReview=std::array<std::array<const char*,trade+1>,2>;
inline void choose(Nation& n,const Rules& law,const phaseb::World& b,InvestmentReview* review=nullptr) {
    if(n.public_work.site<0&&n.priority>=0&&n.states[n.location].remaining(n.priority)>0)
        n.public_work={n.location,n.priority,state,0};
    if(review)for(auto& row:*review)row.fill(!law.private_share?"policy":n.investment.site>=0?"busy":
        n.observations<7?"history":"capital");
    if(!law.private_share||n.investment.site>=0||n.observations<7)return;
    const Q capital=n.pool+investable(n);
    if(capital<1'200)return;
    Q best=0,seed=0;
    Project selected;
    for(int k=0;k<2;++k) {
        const auto& r=n.states[k];
        const auto available=n.jobless(b,k)+n.jobs(b,k,subsistence);
        for(int i=0;i<=trade;++i){
            const auto& s=r.sites[i];
            const bool rescue=stalled(n,b,k,i);
            const bool idle=s.idle_days>0||rescue;
            const auto reason=[&](const char* code){if(review)(*review)[k][i]=code;};
            reason(s.idle_days&&s.idle_days<14?"cooldown":(!idle&&!r.remaining(i))?"land":"reserved");
            if(i==construction||(i==trade&&(!k||(!idle&&s.levels)))||
               (!idle&&!r.remaining(i))||s.owner==state||(s.idle_days&&s.idle_days<14)||
               (n.public_work.region==k&&n.public_work.site==i)||
               (i<=plantation&&n.public_work.region==k&&n.public_work.site>=0&&
                n.public_work.site<=plantation&&r.remaining(i)<2))continue;
            const bool method=i!=trade&&best_method(r,i,law,nullptr,k);
            const Q staff=jobs_per_level(i,method);
            reason("workers");
            if(!available||(i==trade&&available*2<staff))continue;
            Q gain=0,operating=s.wage*staff;
            if(i==trade){gain=trade_opportunity(n,law,&b);operating=trade_shift_payroll(n,law,&b);}
            else {
                const auto h=n.activity(k,i);
                const auto& q=r.market[recipes[i].product];
                reason("performance");
                if(!idle&&s.levels&&(h.revenue<h.expense||ratio(h.sold,h.made)<85))continue;
                const Q volume=regional_recipe_output(law,k,i,method,staff);
                const Q orders=std::max<Q>(0,h.orders-h.made)/n.observations;
                const Q additional=std::min(volume,orders);
                reason("orders");
                if(!additional)continue;
                reason("capacity");
                if(!idle&&s.levels&&n.jobs(b,k,i)*2<job_capacity(i,s))continue;
                const Q crew=(staff*additional+volume-1)/volume;
                reason("workers");
                if(crew>available&&!idle)continue;
                operating=posted_pay(s,i,method,crew,law.minimum_wage)+cost(r,input_orders(i,method,crew));
                const Q expected=h.sold?(q.price+h.revenue/h.sold)/2:q.price;
                // Orders are local and the quote already includes transport.
                // Applying inland access again would block a local restart.
                gain=additional*expected-operating;
                // Support can cover a loss but cannot make it profitable.
            }
            // Compare incremental earnings per funded unit. Reopening needs
            // working capital but does not buy another building level.
            const Q working=std::max(policy::capital_seed,operating*policy::working_days);
            reason(gain<=0?"margin":rescue&&n.firms[s.owner].cash>=working?"own_funds":"capital");
            if(gain<=0||(idle&&capital<working)||(rescue&&n.firms[s.owner].cash>=working))continue;
            const Q cost_basis=working+(idle?0:work_required*40/(law.mechanized?2:1));
            reason("margin");
            if(!idle&&gain*policy::investment_horizon<cost_basis)continue;
            const Q score=gain*1'000'000/cost_basis;
            reason("rank");
            if(score<=best)continue;
            reason("capital");
            int owner=s.owner;
            if(idle&&(!rescue||n.firms[s.owner].distress||n.firms[s.owner].retained<0)){
                owner=entrant;
                if(owner==s.owner||n.firms[owner].active){
                    owner=-1;
                    for(int j=0;j<companies;++j){
                        const auto& candidate=n.firms[j];
                        if(j==state||j==s.owner||!candidate.active||candidate.distress)continue;
                        if(owner<0||candidate.cash-candidate.debt>n.firms[owner].cash-n.firms[owner].debt)owner=j;
                    }
                    if(owner<0&&rescue)continue;
                    if(owner<0)owner=s.owner; // new generation in a vacant slot
                }
            }else if(!s.levels&&!n.firms[entrant].active&&capital>=12'000)owner=entrant;
            if(!idle&&!n.firms[owner].active&&capital<12'000)continue;
            reason("rank");
            best=score;selected={k,i,owner,0};seed=idle?working:0;
        }
    }
    if(selected.site<0)return;
    if(review){
        (*review)[selected.region][selected.site]=seed?"restart":"expand";
        return;
    }
    if(!seed){n.investment=selected;return;}
    auto& s=n.states[selected.region].sites[selected.site];
    auto& f=n.firms[selected.firm];
    subscribe(n,std::max<Q>(0,seed-n.pool));
    if(f.active){n.pool-=seed;issue(f,seed);}
    else found(n,f,seed);
    if(!s.idle_days&&selected.firm==s.owner)return;
    s.owner=selected.firm;s.idle_days=s.loss_days=s.margin=0;s.efficiency=100;
    ++n.acquisitions;
}
inline void finish(Nation& n,Project& p,bool government,Q work,Q& treasury) {
    if(p.site<0||work<=0)return;
    p.progress+=work;
    if(p.progress<work_required)return;
    auto& r=n.states[p.region];
    if(!r.remaining(p.site)){p={};return;}
    if(p.site==railway)++r.rail;
    else if(p.site==road)++r.roads;
    else if(p.site==port)++r.ports;
    else if(p.site==shipping)++r.ships;
    else {
        auto& s=r.sites[p.site];
        auto& f=n.firms[p.firm];
        if(government&&p.site<construction&&(!s.levels||s.idle_days)){
            // A newly commissioned state factory needs funded working
            // capital just as a private entrant does.
            const Q equity=std::max<Q>(0,4000-f.cash);
            if(treasury<equity){p.progress=work_required-1;return;}
            treasury-=equity;
            f.cash+=equity;
            n.flow.construction_paid+=equity;
        }
        if(!f.active){
            if(n.pool<4000){p.progress=work_required-1;return;}
            found(n,f,policy::capital_seed);
        }
        // Investors also supply working capital when expanding a going
        // concern. These reserves leave the pool before they can fund wages.
        if(!government&&f.active&&s.levels&&n.pool>0&&f.cash<f.cost*10){
            const Q equity=std::min({n.pool,f.cost*10-f.cash,s.wage*jobs_per_level(p.site,s.advanced)*8});
            n.pool-=equity;issue(f,equity);
        }
        if(!s.levels||s.idle_days){s.owner=p.firm;s.idle_days=s.loss_days=0;s.margin=0;s.efficiency=100;}
        else if(government&&s.owner!=state){
            // A state-financed expansion buys a stake, not the entire company.
            auto& owner=n.firms[s.owner];
            owner.public_pct+=std::max<Q>(0,100-owner.public_pct-owner.worker_pct-owner.parent_pct)/(s.levels+1);
        }
        ++s.levels;
    }
    if(government){++n.public_done;if(n.priority==p.site&&p.region==n.location)n.priority=-1;}
    else ++n.completed;
    p={};
}
inline void labor(Nation& n,phaseb::World& b,int k,const Rules& law) {
    auto& r=n.states[k];
    r.sites[subsistence].levels=r.arable-r.used();
    r.vacant=0;
    std::array<Q,subsistence+1> desired{};
    for(int i=0;i<=subsistence;++i) {
        auto& s=r.sites[i];
        auto& f=n.firms[s.owner];
        const bool commercial=i<construction;
        if(commercial&&s.levels&&!s.idle_days&&n.days%7==0){
            s.advanced=best_method(r,i,law,&b,k);
            const auto h=n.activity(k,i);
            if(s.loss_days>=84&&h.revenue<h.expense&&s.levels>1){--s.levels;s.loss_days=0;}
            const Q profit=h.revenue-h.expense;
            const Q change=profit<0?-1:profit>h.expense/5&&ratio(h.sold,h.made)>90&&
                (n.jobs(b,k,i)<job_capacity(i,s)||n.jobless(b,k)<jobs_per_level(i,s.advanced))?1:0;
            s.wage=std::clamp<Q>(s.wage+change,law.minimum_wage,55);
        }
        if(i==subsistence)s.wage=1;
        else if(i==barracks)s.wage=20+n.military*4;
        else if(i==construction)s.wage=30;
        else if(i==office)s.wage=law.civil_wage+law.office_wage_adjustment;
        else if(i>=office)s.wage=law.civil_wage;
        else if(i<=plantation)s.wage=law.serfdom?16:std::max<Q>(s.wage,law.homestead?25:19);
        Q wanted=job_capacity(i,s);
        // The effective statute limits positions before wage and supply orders.
        if((i==school&&!law.school_open)||(i==hospital&&!law.hospital_open))wanted=0;
        if(i==construction&&n.public_work.site<0&&n.investment.site<0)wanted=0;
        if(s.idle_days||((commercial||i==trade)&&!f.active))wanted=0;
        else if(commercial&&s.levels&&n.observations>=7){
            const Q employed=n.jobs(b,k,i);
            const Q step=std::max<Q>(2,(wanted+9)/10);
            if(n.days%7!=0&&!(employed==0&&stalled(n,b,k,i)))wanted=std::min(wanted,employed);
            else{
                const auto h=n.activity(k,i);
                const bool surplus=h.made&&h.orders<h.made&&ratio(h.sold,h.made)<policy::surplus_sales_pct;
                if(surplus||(h.revenue<h.expense&&h.made>h.sold&&s.loss_days>=14)){
                    const Q sold=ratio(h.sold,h.made);
                    wanted=std::min(wanted,std::max<Q>(2,employed-std::min(step,pct(employed,100-sold))));
                }else wanted=std::min(wanted,employed+step);
            }
        }
        desired[i]=wanted;
    }
    // One vacancy plan for the building, shared across all communities.
    std::array<std::array<Q,3>,subsistence+1> vacancies{};
    for(int i=0;i<=subsistence;++i)for(int g=0;g<grade_count(i);++g)
        vacancies[i][g]=job_target(i,r.sites[i].advanced,g,desired[i]);
    const auto initial=r.pop.size();
    for(std::size_t j=0;j<initial;++j){
        auto& p=r.pop[j];
        if(!p.id||p.site>subsistence)continue;
        const int i=p.site;
        auto& free=vacancies[i][p.role];
        const auto size=b.slice(p.id).count;
        const auto d=identity(b,p.id);
        const Q target=admitted(law,b,k,p,i,p.role)?
            std::min(free,size):0;
        free-=target;
        p.pay=pay_rate(r.sites[i],i,p.role,law.social(k,d),law.minimum_wage);
        const auto job=b.job(p.id);
        if(job&&(job->wage_per_month!=p.pay*30||job->occupation!=occupation(i,p.role)))b.release(p.id,job->count);
        if(b.employed(p.id)>target)b.release(p.id,b.employed(p.id)-target);
        if(b.employed(p.id)<target)b.hire(p.id,target-b.employed(p.id),
            std::string(regions[k])+":"+names[i],occupation(i,p.role),p.pay*30,{});
        const auto spare=size-std::max(target,law.protected_people(p.id));
        if(spare>0)relocate(n,b,law,k,j,k,seekers,0,spare,d);
    }
    // A displaced worker needs time to match with a new employer.
    // Keep one regional applicant pool per review, shared across industries.
    const Q searching=r.persons(b,seekers);
    Q applicants=n.observations>=7?(searching+policy::matching_rounds-1)/policy::matching_rounds:searching;
    // Test a candidate before moving them into a skilled occupation.
    for(int grade=2;grade>=0;--grade)for(int i=0;i<=subsistence;++i){
        auto& free=vacancies[i][grade];
        // Let subsistence workers take an actual vacancy without first
        // pooling every household's savings and skills with the unemployed.
        for(int source:{seekers,subsistence}){
            if(!free||source==i)break;
            for(std::size_t j=0;free>0&&j<r.pop.size();++j){
                const auto p=r.pop[j];
                if(!p.id||p.site!=source||!admitted(law,b,k,p,i,grade))continue;
                const auto d=identity(b,p.id);
                const auto slots=source==seekers&&i<construction?std::min(free,applicants):free;
                const Q take=std::min(slots,b.slice(p.id).count-law.protected_people(p.id));
                if(take<=0)continue;
                auto dest=relocate(n,b,law,k,j,k,i,grade,take,d);
                auto& placed=r.pop[dest];
                placed.pay=pay_rate(r.sites[i],i,grade,law.social(k,d),law.minimum_wage);
                b.hire(placed.id,take,std::string(regions[k])+":"+names[i],occupation(i,grade),placed.pay*30,{});
                if(source==seekers&&i<construction)applicants-=take;
                free-=take;
                if(source==subsistence)vacancies[subsistence][0]+=take;
            }
        }
        if(i!=subsistence)r.vacant+=free;
    }
}
inline Q collect(Q income,Q ppm,Q collection){
    return pct(phaseb::mul_checked(income,ppm)/1'000'000,collection);
}
// The stored collection percentage is the previous physical office
// effectiveness; enactments affect what is actually collected today.
// Preserve fractional percentage points until the currency is settled.
inline Q effective_tax_collection_ppm(Q collection,const Rules& law){
    const auto factor=std::clamp<Q>(1'000'000+law.tax_collection_ppm,0,2'000'000);
    return std::clamp<Q>(phaseb::mul_checked(collection*10'000,factor)/1'000'000,0,1'000'000);
}
inline Q collected_amount(Q amount,Q collection,const Rules& law){
    return phaseb::mul_checked(amount,effective_tax_collection_ppm(collection,law))/1'000'000;
}
inline Q collect(Q income,Q ppm,Q collection,const Rules& law){
    return collected_amount(phaseb::mul_checked(income,ppm)/1'000'000,collection,law);
}
inline Q sector_wage_tax(const Rules& law,int i) {
    if(i<0||i>=subsistence)return law.wage_tax;
    const auto factor=std::clamp<Q>(1'000'000+law.wage_tax_sector_ppm[i],0,2'000'000);
    return std::min<Q>(1'000'000,phaseb::mul_checked(law.wage_tax,factor)/1'000'000);
}
inline void wages(Region& r,const phaseb::World& b,int i,Q pay,const Rules& law,Fiscal& out){
    const Q tax=collect(pay,sector_wage_tax(law,i),r.collection,law);
    out.wages_tax+=tax;
    distribute(r,i,pay-tax,[&](auto& p){return b.employed(p.id)*p.pay;},
        [](auto& p,Q amount){p.income+=amount;p.cash+=amount;});
}
inline void finance(Nation& n,Q& treasury,const Rules& rule,Q anticipated) {
    const Q opening_debt=n.debt(), opening_external=n.external, opening_coupon=n.coupon;
    Q new_interest_weight=0,borrowed=0;
    const auto outstanding=n.credit();
    const auto pressure=ratio(outstanding,n.liquidity+outstanding);
    n.crisis=std::max<Q>(0,n.crisis-1);
    n.rate=300+pressure*4+(n.crisis?700:0)+(n.defaulted?500:0);
    n.limit=std::max<Q>(0,150'000+std::min<Q>(n.value_added*3,100'000)-n.crisis*1000);
    // Monthly amortisation uses one blended rate and a rolling principal burden.
    const Q interest=n.debt()?(n.debt()*n.coupon+3'649'999)/3'650'000:0;
    const Q principal=n.days%30==29?(n.debt()+11)/12:0;
    n.due=principal+interest;
    if(treasury<anticipated+n.due&&!n.defaulted) {
        const auto ask=std::min(std::max<Q>(0,n.limit-n.debt()),anticipated+n.due-treasury);
        const Q domestic=std::min(ask,n.liquidity);
        const Q outside=(rule.closed||rule.blockade)?0:std::min({ask-domestic,n.foreign,
            std::max<Q>(0,n.limit/3-n.external)});
        const Q amount=domestic+outside;
        borrowed=amount;
        // The active country's treasury-bond trait affects only the
        // newly contracted sovereign coupons. Existing blended coupons
        // retain their opening lender terms and private/market rates.
        const auto factor=std::clamp<Q>(
            1'000'000+rule.sovereign_interest_relative_ppm,0,2'000'000);
        const auto new_coupon=[&](Q base){
            // Coupon is stored in basis points; statutory points are ppm
            // of annual principal. Keep precision until both effects apply.
            const auto adjusted_base=std::max<Q>(0,phaseb::add_checked(
                phaseb::mul_checked(base,100),rule.sovereign_interest_flat_ppm));
            return phaseb::add_checked(
                phaseb::mul_checked(adjusted_base/1'000'000,factor),
                phaseb::mul_checked(adjusted_base%1'000'000,factor)/1'000'000)/100;
        };
        new_interest_weight=phaseb::add_checked(
            phaseb::mul_checked(domestic,new_coupon(n.rate)),
            phaseb::mul_checked(outside,new_coupon(n.rate+200)));
        n.liquidity-=domestic;n.foreign-=outside;
        n.domestic+=domestic;n.external+=outside;n.flow.raised=amount;treasury+=amount;
    }
    if(treasury<n.due){
        if(!n.defaulted)++n.defaults;
        n.defaulted=true;n.crisis=90;n.flow.unfunded+=n.due-treasury;
    }
    n.flow.interest=std::min(interest,treasury);treasury-=n.flow.interest;
    n.flow.redeemed=std::min(treasury,principal);treasury-=n.flow.redeemed;
    const auto ext_interest=opening_debt?n.flow.interest*opening_external/opening_debt:0;
    const auto ext_paid=opening_debt?n.flow.redeemed*opening_external/opening_debt:0;
    n.foreign+=ext_interest+ext_paid;n.external-=ext_paid;
    n.liquidity+=n.flow.interest-ext_interest+n.flow.redeemed-ext_paid;
    n.domestic-=n.flow.redeemed-ext_paid;
    // Today's principal service belongs to the opening lenders. Weight
    // new borrowing against only the opening principal still outstanding,
    // rather than retaining the coupons on debt already extinguished.
    if(!n.debt())n.coupon=0;
    else if(borrowed)n.coupon=(opening_coupon*(opening_debt-n.flow.redeemed)+new_interest_weight)/n.debt();
    if(!n.debt()||(!n.crisis&&treasury>n.due+anticipated))n.defaulted=false;
}
// Protect a first shift in each viable plant, then fund incremental
// production in descending order of expected return on working capital.
inline void reserve_shifts(Nation& n,const phaseb::World& b,std::array<Book,2>& books,const Rules& law={}){
    struct Shift {int k,i; Q amount,score;};
    std::array<Shift,2*(construction+1)> shifts{};
    std::array<Q,companies> needed{};
    int size=0;
    for(int k=0;k<2;++k)for(int i=0;i<construction;++i){
        const auto& r=n.states[k];const auto& s=r.sites[i];
        const Q jobs=n.jobs(b,k,i);
        if(!jobs)continue;
        const Q cost_now=payroll(r,b,i)+cost(r,input_orders(i,s.advanced,jobs));
        if(!cost_now)continue;
        const auto h=n.activity(k,i);
        const Q volume=regional_recipe_output(law,k,i,s.advanced,jobs);
        const Q sales=std::min(volume,h.orders/std::max<Q>(1,n.observations))*r.market[recipes[i].product].price;
        needed[s.owner]+=cost_now;
        shifts[size++]={k,i,cost_now,sales*1000/cost_now};
    }
    // A paid trade shift draws from the same company credit and reservations
    // as production. Yesterday's settled freight revenue and the shared trade
    // forecast only rank available shifts; they never create cash.
    for(int k=0;k<2;++k){
        const auto& r=n.states[k];const auto& s=r.sites[trade];
        if(s.idle_days||!n.firms[s.owner].active)continue;
        const Q bill=payroll(r,b,trade);
        if(!bill)continue;
        const Q forecast=k?std::max(n.transport_income,
            trade_opportunity(n,law,&b)+trade_shift_payroll(n,law,&b)):0;
        needed[s.owner]+=bill;
        shifts[size++]={k,trade,bill,forecast*1000/bill};
    }
    std::stable_sort(shifts.begin(),shifts.begin()+size,[](const auto& a,const auto& b){return a.score>b.score;});
    for(int owner=0;owner<companies;++owner){
        auto& f=n.firms[owner];
        if(!needed[owner]||!f.active)continue;
        if(needed[owner]>f.cash&&f.limit>f.debt){
            const auto loan=std::min({2*needed[owner]-f.cash,n.liquidity,f.limit-f.debt});
            n.liquidity-=loan;f.debt+=loan;f.cash+=loan;
        }
        auto free=f.cash;
        for(int pass=0;pass<3&&free;++pass)for(int j=0;j<size;++j){
            const auto& shift=shifts[j];
            const auto& s=n.states[shift.k].sites[shift.i];
            if(s.owner!=owner||(pass<2&&shift.score<1000))continue;
            auto& reserved=books[shift.k].reserve[shift.i];
            const auto crew=n.jobs(b,shift.k,shift.i);
            const auto shift_size=jobs_per_level(shift.i,s.advanced);
            const Q target=pass==0?std::min<Q>(crew,std::max<Q>(1,shift_size/10)):pass==1?std::min(crew,shift_size):crew;
            const auto part=std::min(free,(shift.amount*target+crew-1)/crew-reserved);
            reserved+=part;free-=part;
        }
    }
}
inline void produce(Nation& n,phaseb::World& b,Book& book,int k,const Rules& law,bool planned=false){
    auto& r=n.states[k];
    for(int i=0;i<construction;++i){
        auto& s=r.sites[i];auto& f=n.firms[s.owner];
        Q employed=n.jobs(b,k,i);
        const Q bill=payroll(r,b,i);
        const auto& rec=recipes[i];
        const Q required=bill+cost(r,input_orders(i,s.advanced,employed));
        if(!planned&&f.active&&required>f.cash&&f.limit>f.debt){
            const Q loan=std::min({required*2-f.cash,n.liquidity,f.limit-f.debt});
            n.liquidity-=loan;f.debt+=loan;f.cash+=loan;
        }
        const auto budget=planned?book.reserve[i]:f.cash;
        const auto payroll=fund_staff(r,b,i,budget);
        const auto funded=n.jobs(b,k,i);
        f.cash-=payroll;f.cost+=payroll;s.cost=payroll;
        wages(r,b,i,payroll,law,n.flow);
        s.produced=pct(regional_recipe_output(law,k,i,s.advanced,funded),s.efficiency);s.revenue=0;
        r.market[rec.product].sell+=s.produced;
        auto& inputs=book.inputs[i];
        inputs=input_orders(i,s.advanced,funded);
        const Q target=cost(r,inputs);
        order(r,inputs,budget-payroll);
        const Q escrow=cost(r,inputs);
        f.cash-=escrow;
        if(escrow<target)s.efficiency=policy::throughput(s.efficiency,ratio(escrow,target));
    }
    auto& peasants=r.sites[subsistence];
    peasants.produced=phaseb::mul_checked(n.jobs(b,k,subsistence)*2,
        1'000'000+law.subsistence_output_ppm[k])/1'000'000;
    r.market[grain].sell+=peasants.produced;
    auto& trade_site=r.sites[trade];
    trade_site.cost=trade_site.revenue=0;
    auto& traders=n.firms[trade_site.owner];
    if(trade_site.idle_days)return;
    const auto required=payroll(r,b,trade);
    if(!planned&&traders.active&&required>traders.cash&&traders.limit>traders.debt){
        const auto loan=std::min({required*2-traders.cash,n.liquidity,traders.limit-traders.debt});
        n.liquidity-=loan;traders.debt+=loan;traders.cash+=loan;
    }
    const auto salary=fund_staff(r,b,trade,planned?book.reserve[trade]:traders.cash);
    traders.cash-=salary;traders.cost+=salary;
    trade_site.cost=salary; // existing paid shift, not another expense
    wages(r,b,trade,salary,law,n.flow);
}

inline Q wage_support_claim(Q employed,Q covered,Q income){
    if(!covered)return 0;
    const Q covered_income=(income/employed)*covered+(income%employed)*covered/employed;
    return std::max<Q>(0,covered*25-covered_income);
}
// Estimate statutory claims under the funded staffing plan, not the count
// of unrelated dependents. Actual benefits are still settled after payroll;
// constrained funding can change employment and the amount ultimately paid.
inline Q anticipated_welfare(const Nation& n,const phaseb::World& b,int k,const Rules& law){
    const auto& r=n.states[k];
    if(law.welfare==2)return std::min(n.jobless(b,k),r.relief)*6;
    if(law.welfare!=3||!r.relief)return 0;
    // Match the net wage distribution order used by wages(), without
    // moving cash, paying tax or creating any employment.
    std::array<Q,subsistence> gross{},net{},cumulative{},distributed{};
    for(const auto& p:r.pop)if(p.id&&p.site<subsistence)
        gross[p.site]+=b.employed(p.id)*p.pay;
    for(int i=0;i<subsistence;++i)net[i]=gross[i]-collect(gross[i],sector_wage_tax(law,i),r.collection,law);
    Q cap=r.relief,claim=0;
    for(const auto& p:r.pop)if(p.id&&p.site<=subsistence){
        const Q employed=b.employed(p.id),covered=std::min(cap,employed);
        if(!covered)continue;
        Q income=0;
        const int i=p.site;
        if(i<subsistence&&gross[i]){
            cumulative[i]+=employed*p.pay;
            const Q target=phaseb::mul_checked(net[i],cumulative[i])/gross[i];
            income=target-distributed[i];distributed[i]=target;
        }
        // Subsistence sale income is settled after the wage-support phase.
        claim+=wage_support_claim(employed,covered,income);cap-=covered;
        if(!cap)break;
    }
    return claim;
}
// Both the borrowing forecast and funded public shifts use the same
// physical supplies and current regional prices. Forecasts count hired
// staff; settlement counts only staff actually paid from the treasury.
inline Basket civil_supply_order(Q staff,Q schools,Q clinics,Q military,bool war){
    Basket supplies{};
    supplies[wood]=(staff+1)/2+schools;
    supplies[tools]=(staff+1)/2+military*(war?2:1)/4;
    supplies[steel]=military*(war?2:1)/4;
    supplies[clothes]=clinics+military/2;
    supplies[food]=clinics*2;
    return supplies;
}
// Allocate the planned construction shift between only the existing
// queues. With one queue, that queue receives the whole allocation.
inline Q construction_private_share(const Nation& n,const Rules& law){
    return n.investment.site<0?0:n.public_work.site<0?100:law.private_share;
}
inline void services(Nation& n,phaseb::World& b,Book& book,int k,const Rules& law,Q& treasury){
    auto& r=n.states[k];auto& out=n.flow;
    const auto pay=[&](Q amount,Q& category){
        const auto actual=std::min(amount,treasury);
        treasury-=actual;category+=actual;out.unfunded+=amount-actual;
        return actual;
    };
    for(int i=office;i<=barracks;++i){
        const Q total=payroll(r,b,i);
        const auto funded=fund_staff(r,b,i,treasury);
        const auto paid=n.jobs(b,k,i);
        out.unfunded+=total-funded;
        const auto salary=pay(funded,i==barracks?out.army:out.civil);
        wages(r,b,i,salary,law,out);
        if(i==barracks)book.military+=paid;
        else book.staff+=paid;
    }
    // Offices and schools use furnishings and supplies, hospitals use
    // food and linen. An unstaffed facility cannot create these orders.
    const Q schools=n.jobs(b,k,school),clinics=n.jobs(b,k,hospital);
    book.civil=civil_supply_order(book.staff,schools,clinics,book.military,law.war);
    book.civil_requested=book.civil;
    const Q requested=cost(r,book.civil_requested);
    order(r,book.civil,treasury);
    const Q escrow=cost(r,book.civil);treasury-=escrow;
    // Only the unaffordable part is financially unexecuted. An escrowed
    // order that later finds no stock is refunded, not a financing shortfall.
    out.unfunded+=requested-escrow;
    book.public_ratio=ratio(escrow,requested);
    const auto current=n.jobs(b,k,construction);
    const Q desired=current*44;
    const Q private_pct=construction_private_share(n,law);
    const Q seed=n.investment.site>=0&&!n.firms[n.investment.firm].active?4000:0;
    // No crew is hired for a completed plant waiting only for its equity.
    const bool pending_capital=n.public_work.site>=0&&n.public_work.site<construction&&
        (!n.states[n.public_work.region].sites[n.public_work.site].levels||
         n.states[n.public_work.region].sites[n.public_work.site].idle_days)&&
        treasury+n.firms[state].cash<4000;
    book.private_budget=std::min(std::max<Q>(0,n.pool-seed),pct(desired,private_pct));
    book.public_budget=n.public_work.site<0||pending_capital?0:std::min(treasury,pct(desired,100-private_pct));
    const auto funds=book.private_budget+book.public_budget;
    book.builders=funds/44;
    book.works=construction_recipe_units(book.builders,law.mechanized);
    order(r,book.works,book.builders*14);
    // A crew too small to order a single unit cannot start a shift.
    // Leave its funds available instead of spending wages for zero work.
    if(!cost(r,book.works))book.builders=book.private_budget=book.public_budget=0;
    n.pool-=book.private_budget;treasury-=book.public_budget;
    if(book.builders<current)release_workers(r,b,construction,current-book.builders);
    wages(r,b,construction,book.builders*30,law,out);
    // Resolve eligibility after funded shifts; a worker may still occupy
    // a production row even though Phase B released their job today.
    if(law.welfare==2){
        const Q jobless=n.jobless(b,k);
        const Q amount=pay(std::min(jobless,r.relief)*6,out.welfare);
        if(amount){
            Q covered=0,paid=0;
            for(auto& p:r.pop)if(p.id&&p.site<=seekers){
                const Q eligible=b.unemployed_in_slice(p.id);
                if(!eligible)continue;
                covered+=eligible;
                const Q target=phaseb::mul_checked(amount,covered)/jobless;
                p.cash+=target-paid;p.income+=target-paid;paid=target;
            }
            check(paid==amount,"unallocated poor relief");
        }
    } else if(law.welfare==3){
        // Use only the covered share of the group's settled net earnings.
        Q cap=r.relief;
        for(auto& p:r.pop)if(p.id&&p.site<=subsistence){
            const auto employed=b.employed(p.id);
            const Q covered=std::min(cap,employed);
            if(!covered)continue;
            const Q amount=pay(wage_support_claim(employed,covered,p.income),out.welfare);
            p.cash+=amount;p.income+=amount;cap-=covered;
        }
    }
}
// Pay a common rate after both regions have funded payroll and procurement.
// Neither a new loan nor the order of the states can increase a pension.
inline void pensions(Nation& n,const phaseb::World& b,Q& treasury){
    std::array<Q,2> eligible{};
    for(int k=0;k<2;++k){
        const auto& r=n.states[k];
        eligible[k]=std::min(r.persons(b,dependents)/4,r.relief);
    }
    const Q total=eligible[0]+eligible[1];
    if(!total)return;
    const Q rate=std::min<Q>(4,std::max<Q>(0,treasury-n.flow.raised)/total);
    for(int k=0;k<2;++k){
        const Q payment=eligible[k]*rate;
        income(n.states[k],b,dependents,payment);
        treasury-=payment;n.flow.welfare+=payment;
    }
    n.flow.unfunded+=total*(4-rate);
}
// Worn public infrastructure uses goods, never another construction slot.
// Use last settled traffic. Reserve a month of payroll and welfare and
// spread available unborrowed cash over the year before placing orders.
inline void upkeep(Nation& n,std::array<Book,2>& books,Q& treasury,const Rules& law){
    const auto& x=n.flow;
    const Q reserve=30*(x.civil+x.army+x.welfare);
    const Q allowance=std::max<Q>(0,treasury-x.raised-reserve)/365;
    if(!allowance)return;
    const Q road=n.inland.cut?0:n.inland.used;
    const Q sea=(n.sea.cut||law.blockade||law.closed||law.partner_trade_closed)?0:n.sea.used;
    Q requested=0;
    for(int k=0;k<2;++k){
        auto& order=books[k].upkeep;
        const auto& r=n.states[k];
        order[wood]=road/36+(k?sea/30:0);
        order[tools]=road/32+(k?sea/24:0);
        order[steel]=(r.rail?road/24:0)+(k&&r.ports?sea/30:0);
        requested+=cost(r,order);
    }
    if(!requested)return;
    for(int k=0;k<2;++k){
        auto& r=n.states[k];
        auto& basket=books[k].upkeep;
        order(r,basket,cost(r,basket)*std::min(requested,allowance)/requested);
        treasury-=cost(r,basket);
    }
}
// Use yesterday's fill and today's buyer price as relative weights. Round
// once, then give the remainder to the other good. Normalizing by their gcd
// preserves the ratio without multiplying a large population by needless ppm.
inline Q preferred_units(Q units,const Quote& a,const Quote& b,Q price_a,Q price_b){
    Q wa=phaseb::mul_checked(policy::demand_weight(a.fill),price_b);
    Q wb=phaseb::mul_checked(policy::demand_weight(b.fill),price_a);
    const auto common=std::gcd(wa,wb);
    check(common>0,"invalid substitute purchase prices");
    wa/=common;wb/=common;
    const Q total=phaseb::add_checked(wa,wb);
    return phaseb::add_checked(phaseb::mul_checked(units,wa),total/2)/total;
}
inline Q preferred_units(Q units,const Quote& a,const Quote& b){
    return preferred_units(units,a,b,a.price,b.price);
}
// Marginal household purchase price in ppm of the quoted currency unit.
// Preserve seller quotes; actual consumption tax rounding is done on the
// delivered basket, not by this substitution weight.
inline Q household_price_weight(const Region& r,const Rules& law,Good good){
    const Q tax=law.taxable[good]?phaseb::mul_checked(law.goods_tax,effective_tax_collection_ppm(r.collection,law))/1'000'000:0;
    return phaseb::mul_checked(r.market[good].price,1'000'000+tax);
}
inline void support_dependents(Region& r,const phaseb::World& b,Book& book,Q population){
    const auto share=ratio(r.persons(b,dependents),population);
    Q total=0;
    book.received.resize(r.pop.size());
    for(std::size_t j=0;j<r.pop.size();++j){
        auto& p=r.pop[j];
        if(!p.id||p.site==dependents)continue;
        const auto amount=pct(std::max<Q>(0,p.income-book.received[j]),share);
        p.cash-=amount;p.income-=amount;total+=amount;
        book.received[j]=p.income;
    }
    income(r,b,dependents,total);
}
// Preserve the existing two-stage currency rounding for the total
// eligible state population, rather than discarding the fractional
// entitlements at every culture/religion storage row. Keep each old
// whole-unit entitlement; distribute only the aggregate shortfall to
// the largest exact residuals, in stable Phase B id order for ties.
// Entitlements are final before looking at household cash: an unpaid
// rounded unit cannot be shifted to a different taxpayer.
inline std::vector<Q> direct_tax_entitlements(const Region& r,const phaseb::World& b,
                                               const Rules& law,bool land){
    const Q rate=land?law.land_tax:law.capitation;
    if(!rate)return {};
    const Q factor=effective_tax_collection_ppm(r.collection,law);
    std::vector<Q> due(r.pop.size());
    struct Residual {std::size_t index;phaseb::Id id;Q numerator;};
    std::vector<Residual> residuals;
    Q total_raw=0,assigned=0;
    for(std::size_t j=0;j<r.pop.size();++j){
        const auto& p=r.pop[j];
        if(!p.id||(land?!(p.site<=plantation||p.site==subsistence):p.site==dependents))continue;
        const Q raw=phaseb::mul_checked(b.slice(p.id).count,rate);
        total_raw=phaseb::add_checked(total_raw,raw);
        const Q weighted=phaseb::mul_checked(raw/1000,factor);
        assigned=phaseb::add_checked(assigned,due[j]=weighted/1'000'000);
        // Exact remaining claim after BOTH existing truncation steps.
        // Its denominator is 1e9 and it is strictly below two units.
        const Q rem=(weighted%1'000'000)*1000+(raw%1000)*factor;
        if(rem>0)residuals.push_back({j,p.id,rem});
        if(rem>1'000'000'000)residuals.push_back({j,p.id,rem-1'000'000'000});
    }
    const Q wanted=collected_amount(total_raw/1000,r.collection,law)-assigned;
    check(wanted>=0&&static_cast<std::uint64_t>(wanted)<=residuals.size(),"direct tax rounding entitlement");
    if(wanted){
        std::sort(residuals.begin(),residuals.end(),[](const auto& a,const auto& b){
            if(a.numerator!=b.numerator)return a.numerator>b.numerator;
            return a.id<b.id;
        });
        for(Q i=0;i<wanted;++i)++due[residuals[static_cast<std::size_t>(i)].index];
    }
    return due;
}
// The exact fractional consumption-tax claim after the original two
// truncation steps. Orders retain their original affordable tax floor;
// only actual delivered bills with cash headroom may receive extra units.
struct ConsumptionTaxClaim {Q whole{},residual{};};
inline ConsumptionTaxClaim consumption_tax_claim(Q taxable,Q factor,const Rules& law){
    const Q raw=phaseb::mul_checked(taxable,law.goods_tax);
    const Q weighted=phaseb::mul_checked(raw/1'000'000,factor);
    return {weighted/1'000'000,(weighted%1'000'000)*1'000'000+
        (raw%1'000'000)*factor};
}
inline constexpr Q consumption_tax_denominator=1'000'000'000'000LL;
inline void consume(Nation& n,phaseb::World& b,Book& book,int k,const Rules& law) {
    auto& r=n.states[k];
    support_dependents(r,b,book,n.population(b,k));
    book.needs.resize(r.pop.size());book.next_cost.resize(r.pop.size());
    book.paid_direct_tax.assign(r.pop.size(),0);
    const auto poll_due=direct_tax_entitlements(r,b,law,false);
    const auto land_due=direct_tax_entitlements(r,b,law,true);
    // Round the region's demand once per category. Changing the number
    // of cultures must not create a full staple order per tiny group.
    Basket fractions{};
    // 37 is coprime to every basket divisor. Rotate indivisible units.
    fractions.fill(n.days*37);
    Basket buyer_price{};
    for(int g=0;g<goods;++g)buyer_price[g]=household_price_weight(r,law,static_cast<Good>(g));
    for(std::size_t j=0;j<r.pop.size();++j){
        auto& p=r.pop[j];if(!p.id)continue;
        auto& needs=book.needs[j];
        const auto count=b.slice(p.id).count;
        const auto poll=poll_due.empty()?0:std::min(p.cash,poll_due[j]);
        p.cash-=poll;n.flow.poll+=poll;
        book.paid_direct_tax[j]=poll;
        const auto land=land_due.empty()?0:std::min(p.cash,land_due[j]);
        p.cash-=land;n.flow.land+=land;
        book.paid_direct_tax[j]+=land;
        const auto basket=[&](Q standard,Basket& remainder){
            const auto units_for=[&](Good key,Q numerator,Q divisor){
                const Q total=numerator+remainder[key]%divisor;
                remainder[key]=total%divisor;
                return total/divisor;
            };
            Basket items{};
            const auto split=[&](Q units,Good a,Good b){
                const Q first=preferred_units(units,r.market[a],r.market[b],buyer_price[a],buyer_price[b]);
                items[a]+=first;items[b]+=units-first;
            };
            const Q staple=units_for(grain,count*(42+standard),100);
            const auto& g=r.market[grain];
            const auto& f=r.market[fish];
            const auto basic=buyer_price[grain]*policy::demand_weight(f.fill)<
                buyer_price[fish]*policy::demand_weight(g.fill)?grain:fish;
            const auto extra=standard>15?meat:food;
            const Q variety=preferred_units(staple-staple*2/3,r.market[extra],r.market[basic],
                                             buyer_price[extra],buyer_price[basic]);
            items[extra]+=variety;
            split(staple-variety,grain,fish);
            const auto discretionary=count*(standard+std::max<Q>(0,standard-12)*5);
            items[food]+=units_for(food,discretionary,130);
            items[meat]+=units_for(meat,discretionary,170);
            const Q clothing=units_for(clothes,discretionary+count*5,policy::clothing_need);
            if(standard<12)split(clothing,fiber,clothes);
            else items[clothes]+=clothing;
            split(units_for(wood,count,8),wood,oil);
            if(standard>=8)items[power]+=units_for(power,count*std::min<Q>(16,standard),170);
            items[tools]+=units_for(tools,discretionary,policy::equipment_need);
            return items;
        };
        auto preview=fractions;
        needs=basket(p.standard,fractions);
        const auto taxed_cost=[&](const Basket& items){
            Q taxable=0;
            for(int g=0;g<goods;++g)if(law.taxable[g])taxable+=items[g]*r.market[g].price;
            return cost(r,items)+collect(taxable,law.goods_tax,r.collection,law);
        };
        book.next_cost[j]=taxed_cost(basket(p.standard+1,preview));
        p.needs=taxed_cost(needs);
        // Draw on liquid accumulated savings to smooth an income shock.
        // No deposit can be both spent by a POP and lent out today.
        const Q draw=std::min({n.savings,n.liquidity,std::max<Q>(0,p.needs-p.cash)});
        n.savings-=draw;n.liquidity-=draw;p.cash+=draw;
        const auto available=std::min(p.cash,p.needs);
        if(available<p.needs){
            // Buy affordable essentials first, including consumption tax.
            const auto wanted=needs;
            needs={};
            const auto staple=buyer_price[grain]<=buyer_price[fish]?grain:fish;
            for(auto good:{staple,staple==grain?fish:grain,food,wood,oil,fiber,clothes,meat,power,tools}){
                if(!wanted[good])continue;
                Q low=0,high=wanted[good];
                while(low<high){
                    needs[good]=(low+high+1)/2;
                    if(taxed_cost(needs)<=available)low=needs[good];
                    else high=needs[good]-1;
                }
                needs[good]=low;
            }
        }
        order(r,needs,p.cash);
    }
}
struct Allocation {
    Basket buyers{},sellers{};
    Q delivered(const Region& r,const Basket& demand,Q& tax_base,const Rules* law=nullptr,
                Q* real=nullptr,Basket* delivered_units=nullptr) {
        Q amount=0;
        for(int g=0;g<goods;++g)if(demand[g]){
            const auto& q=r.market[g];
            const Q before=buyers[g]*q.taken/q.buy;
            buyers[g]+=demand[g];
            const Q units=buyers[g]*q.taken/q.buy-before;
            amount+=units*q.price;
            if(delivered_units)(*delivered_units)[g]+=units;
            if(real)*real+=units*base[g];
            if(law&&law->taxable[g])tax_base+=units*q.price;
        }
        return amount;
    }
    Q sold(const Region& r,int g,Q produced,Q* quantity=nullptr){
        const auto& q=r.market[g];
        if(!produced)return 0;
        const Q before=sellers[g]*q.sold/q.sell;
        sellers[g]+=produced;
        const auto volume=sellers[g]*q.sold/q.sell-before;
        if(quantity)*quantity=volume;
        return volume*q.price;
    }
};
inline void settle(Nation& n,phaseb::World& b,const Book& book,int k,const Rules& law,Q& treasury,Observation& today){
    auto& r=n.states[k];Allocation allocation;
    Q ignored=0;
    for(int i=0;i<construction;++i){
        auto& s=r.sites[i];auto& f=n.firms[s.owner];
        const Q requested=cost(r,book.inputs[i]);
        const Q paid=allocation.delivered(r,book.inputs[i],ignored);
        Q service=ratio(paid,requested);
        for(int g=0;g<goods;++g)if(book.inputs[i][g])
            service=std::min(service,ratio(r.market[g].taken,r.market[g].buy));
        if(requested)s.efficiency=policy::throughput(s.efficiency,service);
        f.cash+=requested-paid;s.cost+=paid;f.cost+=paid;
        const int good=recipes[i].product;
        const auto& q=r.market[good];
        auto& activity=today.plants[k][i];
        s.revenue=allocation.sold(r,good,s.produced,&activity.sold);
        activity.made=s.produced;
        activity.orders=activity.sold+q.buy-q.taken+q.imports;
        const auto& other=n.states[1-k].market[good];
        if(good!=power&&other.price>=q.price+n.inland.freight){
            // Include unmet orders reachable through still-free capacity.
            // Filled inter-state sales are already in activity.sold.
            activity.orders+=std::min(other.buy-other.taken+other.imports,
                                      n.inland.capacity-n.inland.used);
        }
        activity.expense=s.cost;activity.revenue=s.revenue;
        today.output+=s.produced*base[good];
        f.revenue+=s.revenue;f.cash+=s.revenue;
        s.margin=(6*s.margin+s.revenue-s.cost)/7;
        s.loss_days=s.levels&&s.margin<0?s.loss_days+1:0;
        n.value_added+=s.revenue-paid;
    }
    auto& farm_site=r.sites[subsistence];
    farm_site.revenue=allocation.sold(r,grain,farm_site.produced);
    income(r,b,subsistence,farm_site.revenue);
    n.value_added+=farm_site.revenue;
    today.output+=farm_site.produced*base[grain];
    Basket civil_delivered{};
    const auto procurement=allocation.delivered(r,book.civil,ignored,nullptr,nullptr,&civil_delivered);
    const Q maintenance=allocation.delivered(r,book.upkeep,ignored);
    n.flow.procurement+=procurement+maintenance;
    treasury+=cost(r,book.civil)-procurement+cost(r,book.upkeep)-maintenance;
    // Wood and the civilian share of tools serve offices. Allocate shared
    // tools proportionally within the existing order, without buying again.
    const Q all_tools=book.civil_requested[tools];
    const Q civil_tools=all_tools-book.civil_requested[steel];
    const Q civilian_tool_value=all_tools
        ? civil_delivered[tools]*r.market[tools].price*civil_tools/all_tools : 0;
    const Q office_requested=book.civil_requested[wood]*r.market[wood].price+
        civil_tools*r.market[tools].price;
    const Q office_delivered=civil_delivered[wood]*r.market[wood].price+civilian_tool_value;
    r.civil=pct(n.jobs(b,k,office),office_requested?ratio(office_delivered,office_requested):Q{0});
    // Use actual deliveries of each service's own materials. Keep the
    // single funded order and refund so these goods are never bought twice.
    const auto service_delivery=[&](int first,int second){
        const auto value=[&](const Basket& supplies){
            return supplies[first]*r.market[first].price+supplies[second]*r.market[second].price;
        };
        const Q requested=value(book.civil_requested);
        return requested?ratio(value(civil_delivered),requested):Q{0};
    };
    // Schools share the civilian furnishing order with offices; do not
    // let a barracks' separately intended tools change civilian capacity.
    r.education=pct(n.jobs(b,k,school)*80,office_requested?ratio(office_delivered,office_requested):Q{0});
    r.health=pct(n.jobs(b,k,hospital)*240,service_delivery(food,clothes));
    r.relief=std::min(n.jobs(b,k,office)*40,r.civil*40*(1'000'000+law.welfare_effect[k])/1'000'000);
    const Q next_collection=pct(ratio(r.civil*160*(1'000'000+law.office_bonus)/1'000'000,n.population(b,k)),100-law.waste/10000);
    if(n.study<7)n.innovation+=r.civil*2+r.education/50;
    if(law.discovery&&r.survey<100)r.survey+=r.civil/4;
    Q material_units_at_base=0;
    const Q materials=allocation.delivered(r,book.works,ignored,nullptr,&material_units_at_base);
    const Q funds=book.public_budget+book.private_budget;
    if(funds){
        const Q used=materials+book.builders*30;
        const Q private_cost=used*book.private_budget/funds;
        n.private_paid+=private_cost;n.flow.construction_paid+=used-private_cost;
        treasury+=book.public_budget-(used-private_cost);n.pool+=book.private_budget-private_cost;
        const Q per_crew=law.mechanized?2:1;
        const auto full_recipe=construction_recipe_units(book.builders,law.mechanized);
        Q recipe_quantity_at_base=0;
        for(int g=0;g<goods;++g)recipe_quantity_at_base+=full_recipe[g]*base[g];
        const auto filled_pct=recipe_quantity_at_base?ratio(material_units_at_base,recipe_quantity_at_base):Q{};
        const Q work=pct(book.builders*per_crew,filled_pct)*
            (1'000'000+law.construction_bonus)/1'000'000;
        // Combine the national IG trait and local decree on already
        // funded, physically settled work after administration. The
        // modifier does not change delivered material or escrow.
        const auto regional_rate=std::clamp<Q>(
            1'000'000+law.regional_construction_ppm[k],0,2'000'000);
        n.capacity+=phaseb::add_checked(
            phaseb::mul_checked(work/1'000'000,regional_rate),
            phaseb::mul_checked(work%1'000'000,regional_rate)/1'000'000);
        // Credit the two queues once, after every state's material fills.
    }
    // Record actual household deliveries once, separately from every
    // business/public order above. Preserve the existing two-stage tax
    // rounding for the regional taxable value; allocate only missing
    // units to exact residual claims, with the ordinary stable POP tie.
    struct HouseholdBill {Q goods{},tax{};};
    struct Residual {std::size_t index;phaseb::Id id;Q numerator;};
    std::vector<HouseholdBill> bills(r.pop.size());
    std::vector<Residual> residuals;
    const Q factor=effective_tax_collection_ppm(r.collection,law);
    Q total_taxable=0,assigned=0;
    for(std::size_t i=0;i<r.pop.size();++i){
        const auto& p=r.pop[i];if(!p.id)continue;Q taxable=0;
        auto& bill=bills[i];
        bill.goods=allocation.delivered(r,book.needs[i],taxable,&law,&today.consumption);
        const auto claim=consumption_tax_claim(taxable,factor,law);
        bill.tax=claim.whole;
        total_taxable=phaseb::add_checked(total_taxable,taxable);
        assigned=phaseb::add_checked(assigned,bill.tax);
        if(claim.residual>0)residuals.push_back({i,p.id,claim.residual});
        if(claim.residual>consumption_tax_denominator)
            residuals.push_back({i,p.id,claim.residual-consumption_tax_denominator});
    }
    const Q wanted=collect(total_taxable,law.goods_tax,r.collection,law)-assigned;
    check(wanted>=0&&static_cast<std::uint64_t>(wanted)<=residuals.size(),
          "consumption tax rounding entitlement");
    if(wanted){
        std::sort(residuals.begin(),residuals.end(),[](const auto& a,const auto& b){
            if(a.numerator!=b.numerator)return a.numerator>b.numerator;
            return a.id<b.id;
        });
        Q remaining=wanted;
        for(const auto& residual:residuals){
            if(!remaining)break;
            auto& bill=bills[residual.index];
            // Keep previously affordable orders. A rounded unit requires
            // both a genuine exact residual claim and the buyer's actual
            // remaining cash. If no funded residual can pay, the statutory
            // aggregate amount is not fully collectible; do not invent a
            // payment, debt, overcharge or deferred transfer.
            if(bill.tax>=r.pop[residual.index].cash-bill.goods)continue;
            ++bill.tax;--remaining;
        }
    }
    for(std::size_t i=0;i<r.pop.size();++i) {
        auto& p=r.pop[i];if(!p.id)continue;
        const auto& bill=bills[i];
        // Both daily need cost and expenditure are household gross values.
        // Seller receipts and real consumption remain independent of the tax.
        p.spent=phaseb::add_checked(bill.goods,bill.tax);
        check(p.spent<=p.cash,"household settlement exceeded available cash");
        p.cash-=p.spent;n.flow.consumption+=bill.tax;
        p.week_needs+=p.needs;p.week_spent+=p.spent;p.week_next+=book.next_cost[i];
    }
    r.collection=next_collection;
    for(int g=0;g<goods;++g){
        auto& q=r.market[g];
        check(q.buy==allocation.buyers[g]&&q.sell==allocation.sellers[g],"unsettled market quantity");
    }
}
// Record both regions' orders against the same day's prices before
// publishing quotes for tomorrow.
inline void reprice(const Nation& n,Region& r,const Rules& law){
    const Q impact=std::clamp<Q>(policy::market_weight*10'000+
        law.market_access_price_impact_ppm,0,1'000'000);
    for(int g=0;g<goods;++g){
        auto& q=r.market[g];
        const Q own=price(base[g],q.buy+q.exports,q.sell+q.imports);
        const Q linked=g==power?0:phaseb::mul_checked(r.access,impact)/1'000'000;
        const Q gap=q.buy>q.sell&&g!=power?std::min<Q>(base[g]/2,n.inland.freight):0;
        q.price=std::min((base[g]*175+50)/100,(q.price+own+pct(n.market[g].price-own,linked)+gap+1)/2);
        q.fill=ratio(q.taken,q.buy);
    }
}

inline void households_close(Nation& n,const phaseb::World& b,int k,
                             const std::vector<Q>& paid_direct_tax={}){
    auto& r=n.states[k];
    Q standard=0;
    for(std::size_t j=0;j<r.pop.size();++j){
        auto& p=r.pop[j];if(!p.id)continue;
        const int i=p.site;
        const Q count=b.slice(p.id).count;
        const Q tax=j<paid_direct_tax.size()?paid_direct_tax[j]:0;
        // Cash already reflects the actual debit. Record it once in the
        // separate weekly flow used to forecast household buying power.
        // A paid tax can exceed today's earnings. Carry its signed weekly
        // deficit until the review, rather than forgetting it before payday.
        p.week_income=phaseb::add_checked(phaseb::add_checked(p.week_income,p.income),-tax);
        const Q reserve=std::max(count*50,p.needs*4);
        const Q saving=std::max<Q>(0,p.cash-reserve)/(i==owners?8:30);
        const Q equity=pct(saving,policy::equity_share(n.pool,n.liquidity,n.savings,n.investment.site>=0));
        p.cash-=saving;n.savings+=saving-equity;n.liquidity+=saving-equity;n.pool+=equity;
        p.previous_standard=p.standard;
        if(n.days%7==6){
            const Q power_available=std::max<Q>(0,phaseb::add_checked(p.week_income,p.cash/2));
            if(policy::deficit(power_available,p.week_needs)&&p.cash<count*15)
                p.standard=std::max<Q>(1,p.standard-1);
            else if(p.week_next>0&&policy::can_upgrade(power_available,p.week_next)&&
                    p.cash>=count*10&&p.week_spent>=p.week_needs/2)
                p.standard=std::min<Q>(60,p.standard+1);
            p.week_income=p.week_spent=p.week_needs=p.week_next=0;
        }
        standard+=p.standard*count;
    }
    r.attraction=standard*10/n.population(b,k)+r.vacant/2-n.jobless(b,k)/4;
}
inline void companies_close(Nation& n,phaseb::World& b,const Rules& law,Q& treasury) {
    auto& out=n.flow;
    for(auto& r:n.states){
        auto& s=r.sites[n.focus];auto& f=n.firms[s.owner];
        const auto support=std::min({treasury,n.subsidy-out.subsidies,std::max<Q>(0,s.cost-s.revenue)});
        if(support>0&&f.active&&!s.idle_days){
            f.cash+=support;f.revenue+=support;treasury-=support;out.subsidies+=support;
            if(s.revenue+support>=s.cost)s.loss_days=0;
        }
    }
    auto& farm_owner=n.firms[estates];
    farm_owner.worker_pct=std::min<Q>(100-farm_owner.public_pct-farm_owner.parent_pct,
                                      law.homestead?65:law.serfdom?0:15);
    for(int i=0;i<companies;++i) {
        auto& f=n.firms[i];
        if(!f.active)continue;
        const Q interest=f.debt?(f.debt*n.rate+3'649'999)/3'650'000:0;
        f.interest=std::min(f.cash,interest);n.liquidity+=f.interest;f.cash-=f.interest;f.cost+=f.interest;
        f.profit=f.revenue-f.cost;
        f.retained=phaseb::add_checked(f.retained,f.profit);
        const auto redeem=std::min(f.debt,std::max<Q>(0,f.profit)/3);
        n.liquidity+=redeem;f.cash-=redeem;f.debt-=redeem;
        const bool stressed=interest > f.interest||(f.cash<50&&f.profit<=0&&f.debt>=f.limit);
        f.distress=stressed?f.distress+1:0;
        if(f.distress>=7&&i!=state) {
            const Q recovered=std::min(f.debt,f.cash);
            n.liquidity+=recovered;n.pool+=f.cash-recovered;n.credit_losses+=f.debt-recovered;
            if(f.debt>recovered)n.crisis=std::min<Q>(90,n.crisis+30);
            f.debt=f.cash=0;f.active=false;++n.failed;
            for(auto& child:n.firms)if(child.parent==i){child.parent=-1;child.parent_pct=0;}
            for(auto& r:n.states)for(int j=0;j<=trade;++j)if(r.sites[j].owner==i&&j!=construction) {
                if(r.sites[j].levels&&!r.sites[j].idle_days)r.sites[j].idle_days=1;
                release_workers(r,b,j,b.population());
            }
            if(n.investment.firm==i)n.investment={};
            continue;
        }
        // Losses carry forward. One good day cannot distribute working
        // capital consumed by earlier losses. Retain payroll and input cover.
        if(f.retained<=0||n.days%7!=6)continue;
        const Q surplus=std::min(std::max<Q>(0,f.cash-policy::working_days*f.cost-f.debt),f.retained);
        f.retained-=surplus;
        const Q reinvest=i==state?0:std::min(std::max<Q>(0,(n.investment.site<0?16'000:120'000)-n.pool),
            pct(surplus,i==estates?10:i==commerce?20:30));
        f.dividend=surplus-reinvest;
        f.cash-=surplus;n.pool+=reinvest;
        const Q public_part=pct(f.dividend,f.public_pct);
        out.dividends+=public_part;
        const Q parent=f.parent>=0&&n.firms[f.parent].active?pct(f.dividend,f.parent_pct):0;
        if(parent){
            // Distribution received is available for future dividends.
            // It is neither another product sale nor new value added.
            auto& recipient=n.firms[f.parent];
            recipient.cash+=parent;
            recipient.retained=phaseb::add_checked(recipient.retained,parent);
        }
        const auto private_part=f.dividend-public_part-parent;
        const Q workers=std::min(private_part,pct(f.dividend,f.worker_pct));
        for(int k=0;k<2;++k){
            auto& r=n.states[k];
            const auto distribute=[&](int group,Q total) {
                const auto amount=total*(k+1)/2-total*k/2;
                const auto tax=collect(amount,law.dividend_tax,r.collection,law);
                income(r,b,group,amount-tax);out.dividend_tax+=tax;
            };
            distribute(i==estates?farm:mill,workers);
            distribute(owners,private_part-workers);
        }
    }
}
inline void day(Nation& n,phaseb::World& b,const Rules& law,Q opening) {
    const Q before=phaseb::add_checked(n.money(),opening);
    Observation today;
    for(auto& r:n.states)for(auto& s:r.sites)if(s.idle_days)++s.idle_days;
    n.flow={};n.capacity=0;n.private_paid=0;n.share=law.private_share;
    n.mechanized=law.mechanized;n.prospecting=law.discovery;
    const Q capital_before=n.pool+n.liquidity;
    choose(n,law,b);
    // Moving a deposit into the pool is not spending. Count only the
    // equity that actually reaches an acquired or commissioned business.
    today.investment=capital_before-n.pool-n.liquidity;
    if(n.investment.site>=0&&n.pool<12'000)
        subscribe(n,std::min(investable(n),12'000-n.pool));
    Q treasury=opening,anticipated=0;
    for(int k=0;k<2;++k) {
        auto& r=n.states[k];
        labor(n,b,k,law);
        for(auto& p:r.pop)p.income=0;
        Q staff=0;
        for(int i=office;i<=barracks;++i){
            anticipated+=payroll(r,b,i);
            if(i!=barracks)staff+=n.jobs(b,k,i);
        }
        anticipated+=cost(r,civil_supply_order(staff,n.jobs(b,k,school),
            n.jobs(b,k,hospital),n.jobs(b,k,barracks),law.war));
        anticipated+=anticipated_welfare(n,b,k,law);
        if(n.public_work.site>=0)
            anticipated+=pct(n.jobs(b,k,construction)*44,100-construction_private_share(n,law));
    }
    finance(n,treasury,law,anticipated);
    n.value_added=0;
    for(auto& f:n.firms){
        // Shrink credit gradually when a single day has no sales. It is
        // always drawn from the same liquidity as domestic public debt.
        f.limit=std::min<Q>(120'000,(6*f.limit+f.revenue*(n.crisis?2:10))/7);
        f.cost=f.revenue=f.dividend=f.interest=0;
    }
    std::array<Book,2> books{};
    reserve_shifts(n,b,books,law);
    for(int k=0;k<2;++k){
        auto& r=n.states[k];
        for(auto& m:r.market){
            const auto previous=m;
            m={};m.price=previous.price;m.fill=previous.fill;
        }
        produce(n,b,books[k],k,law,true);
        services(n,b,books[k],k,law,treasury);
    }
    if(law.welfare==1)pensions(n,b,treasury);
    upkeep(n,books,treasury,law);
    for(int k=0;k<2;++k)consume(n,b,books[k],k,law);
    clear(n,law,b);
    for(int k=0;k<2;++k)settle(n,b,books[k],k,law,treasury,today);
    for(auto& r:n.states)reprice(n,r,law);
    const auto works_cost=n.private_paid+n.flow.construction_paid;
    if(works_cost>0){
        const auto private_work=n.capacity*n.private_paid/works_cost;
        // A destination-specific efficiency changes completed project work,
        // not the physical material deliveries, payroll or queue cost share.
        // Agriculture is the farm category; ranches and plantations are
        // separate source groups. Apply only to work already funded.
        const auto project_work=[&](const Project& project,Q work){
            if(project.site!=farm||!law.agricultural_construction_ppm)return work;
            const auto rate=std::clamp<Q>(1'000'000+law.agricultural_construction_ppm,0,2'000'000);
            return phaseb::add_checked(
                phaseb::mul_checked(work/1'000'000,rate),
                phaseb::mul_checked(work%1'000'000,rate)/1'000'000);
        };
        const Q pool_before=n.pool;
        finish(n,n.investment,false,project_work(n.investment,private_work),treasury);
        today.investment+=pool_before-n.pool;
        finish(n,n.public_work,true,project_work(n.public_work,n.capacity-private_work),treasury);
    }
    n.value_added+=n.transport_income+n.flow.civil+n.flow.army;
    companies_close(n,b,law,treasury);
    for(int k=0;k<2;++k){
        support_dependents(n.states[k],b,books[k],n.population(b,k));
        households_close(n,b,k,books[k].paid_direct_tax);
    }
    treasury+=n.flow.receipts();
    today.added=n.value_added;
    today.investment+=n.private_paid;
    today.population=b.population();
    today.jobless=n.jobless(b,0)+n.jobless(b,1);
    today.workforce=today.jobless+b.labor().employed;
    for(int g=0;g<goods;++g){
        today.imports+=n.trade_price(g)*n.market[g].imports;
        today.exports+=n.trade_price(g)*n.market[g].exports;
    }
    n.history[n.days%policy::review_days]=today;
    n.observations=std::min<Q>(n.observations+1,policy::review_days);
    check(treasury==opening+n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed&&
          treasury>=0&&before==n.money()+treasury,"aggregate cash conservation");
    ++n.days;
}
// Keep fractional people on the originating population. At this campaign's
// scale even one compulsory conversion per tiny cell would erase minorities.
inline void population_close(Nation& n,phaseb::World& b,const Rules& law){
    // Rank destinations by regular-job openings relative to employment.
    // Keep the pre-existing absolute score gap solely for the admission cap.
    const std::array<Q,2> legacy{n.states[0].attraction,n.states[1].attraction};
    auto destination_rank=legacy;
    for(int k=0;k<2;++k){
        Q employed=0;
        for(int site=0;site<subsistence;++site)employed+=n.jobs(b,k,site);
        const Q vacancies=n.states[k].vacant;
        const Q vacancy_rate=vacancies<=0?0:vacancies>=employed?150:
            phaseb::mul_checked(vacancies,150)/employed;
        destination_rank[k]+=vacancy_rate-vacancies/2;
    }
    for(int k=0;k<2;++k){
        auto& r=n.states[k];
        std::map<phaseb::Demographic,Q> births;
        Q estates_cash=0;
        for(auto& p:r.pop)if(p.id){
            const auto count=b.slice(p.id).count;
            const auto d=identity(b,p.id);
            const Q birth_rate=phaseb::mul_checked(policy::births(p.standard),
                std::clamp<Q>(1'000'000+law.birth_rate_modifier_ppm,0,2'000'000))/1'000'000;
            p.birth_credit+=count*birth_rate;
            births[d]+=p.birth_credit/1'000'000;p.birth_credit%=1'000'000;
            const auto wealth_rate=law.wealth_health_mortality_ppm[k];
            const auto wealth_mortality=wealth_rate<0?
                -phaseb::mul_checked(-wealth_rate,p.standard):phaseb::mul_checked(wealth_rate,p.standard);
            Q mortality_factor=phaseb::add_checked(law.health[k]+law.flat_national_mortality_ppm,
                wealth_mortality);
            const auto& profession=b.economic(b.slice(p.id).key.economic).profession;
            if(const auto effect=law.child_labor_mortality_ppm.find(profession);
               effect!=law.child_labor_mortality_ppm.end())mortality_factor+=effect->second;
            p.death_credit+=count*policy::mortality(p.standard)*std::max<Q>(0,1'000'000+mortality_factor)/1'000'000;
            const auto lost=std::min({p.death_credit/1'000'000,count-law.protected_people(p.id),
                                      n.population(b,k)-1});
            p.death_credit%=1'000'000;
            if(lost>0){
                b.death(p.id,lost,std::min(lost,b.employed(p.id)),"aggregate mortality");
                n.deaths+=lost;r.deaths+=lost;
                if(count==lost){estates_cash+=p.cash;p={};continue;}
            }
            auto ed=qualifications(b,p.id);
            if((p.site==dependents&&(r.education||law.direct_school_access_ppm[k]))||
               (profession=="peasant"&&law.peasant_school_access_ppm[k]>0)){
                // Existing dependent service reach remains unchanged. The
                // flat legal pathway also reaches real peasant professions.
                const Q access=p.site==dependents?
                    (r.education?phaseb::add_checked(law.education[k],
                        phaseb::mul_checked(law.wealth_school_access_ppm[k],p.standard)):0)+
                        law.direct_school_access_ppm[k]:
                    law.peasant_school_access_ppm[k];
                p.education_credit+=std::max<Q>(0,access);
                if(p.education_credit>=1'000'000){
                    ed.literacy=static_cast<std::uint8_t>(std::min<Q>(100,ed.literacy+p.education_credit/1'000'000));
                    p.education_credit%=1'000'000;
                }
            }
            if(b.employed(p.id)){
                // Existing workplace skill is the aggregate POP
                // qualification path (I-E1). Scale only earned civilian
                // credit; do not alter literacy or award qualifications
                // instantly when a law or decree becomes effective.
                const auto rate=std::clamp<Q>(1'000'000+
                    (p.site==barracks?0:law.qualification_practice_ppm[k]),0,2'000'000);
                p.practice=phaseb::add_checked(p.practice,
                    phaseb::mul_checked(rate,b.employed(p.id))/b.slice(p.id).count);
                if(p.practice>=6'000'000){
                    ed.occupational_skill=static_cast<std::uint8_t>(std::min<Q>(100,ed.occupational_skill+p.practice/6'000'000));
                    p.practice%=6'000'000;
                }
            }
            if(ed!=qualifications(b,p.id))b.group_education(p.id,ed);
        }
        for(const auto& [d,count]:births)if(count>0){
            auto pos=destination(r,b,dependents,0,d);
            auto& young=r.pop[pos];
            if(young.id)b.group_birth(young.id,count);
            else young.id=b.group_newborn(b.demographic_profile(d),economy_for(b,k,dependents,0,{}),
                b.household_profile({regions[k],names[dependents],"aggregate",1}),count);
            n.births+=count;r.births+=count;
        }
        if(estates_cash)for(auto& p:r.pop)if(p.id){p.cash+=estates_cash;break;}
        // Review the existing cells once. Newly moved residents cannot
        // undergo two identity changes in one month.
        std::vector<std::pair<std::size_t,Q>> review;
        for(std::size_t j=0;j<r.pop.size();++j)if(r.pop[j].id)
            review.emplace_back(j,b.slice(r.pop[j].id).count);
        for(auto [j,original]:review){
            auto& p=r.pop[j];
            const auto d=identity(b,p.id);
            const auto rights=law.social(k,d);
            if(!rights.known)continue;
            const auto available=std::max<Q>(0,original-law.protected_people(p.id));
            auto transitions=[&](bool eligible,Q& credit,Q multiplier,Q cap){
                if(!eligible)return Q{0};
                credit+=available*std::clamp<Q>(multiplier,0,5'000'000)/500;
                const Q moved=std::min(cap,credit/1'000'000);
                credit%=1'000'000;
                return moved;
            };
            const Q assimilated=transitions(rights.assimilate&&!rights.homeland&&d.culture!=law.primary,
                p.assimilate_credit,rights.assimilation_ppm+law.assimilation[k],available);
            const Q converted=transitions(rights.convert&&d.religion!=law.faith,
                p.convert_credit,rights.conversion_ppm+law.conversion[k],available-assimilated);
            const int site=p.site,grade=p.role;
            if(assimilated){
                auto target=d;target.culture=law.primary;
                relocate(n,b,law,k,j,k,site,grade,assimilated,target);
                r.assimilated+=assimilated;
            }
            if(converted){
                auto target=d;target.religion=law.faith;
                relocate(n,b,law,k,j,k,site,grade,converted,target);
                r.converted+=converted;
            }
        }
        // Slowly enter or leave the workforce. Migration itself is never
        // an instruction to replace a departed worker with a dependant.
        const Q pop=n.population(b,k);
        const Q gap=pct(pop,law.participation)-(pop-r.persons(b,dependents)-r.persons(b,owners));
        Q remaining=std::min(std::abs(gap),std::max<Q>(1,pop/300));
        for(std::size_t j=0;remaining&&j<r.pop.size();++j){
            const auto p=r.pop[j];
            if(!p.id||p.site!=(gap>0?dependents:seekers))continue;
            const auto count=std::min(remaining,b.slice(p.id).count-law.protected_people(p.id));
            if(count>0){
                relocate(n,b,law,k,j,k,gap>0?seekers:dependents,0,count,identity(b,p.id));
                remaining-=count;
            }
        }
    }
    const int from=destination_rank[0]<destination_rank[1]?0:1;
    auto& src=n.states[from];auto& dst=n.states[1-from];
    if(!law.migration[from]||n.inland.cut||destination_rank[1-from]<=destination_rank[from])return;
    const Q legacy_allowance=(std::max(legacy[0],legacy[1])-std::min(legacy[0],legacy[1]))/2;
    const Q population=n.population(b,from);
    // Destination unemployment reduces the route's monthly allowance before
    // either jobseekers or their dependants draw on that shared allowance.
    const Q receiving_room=std::max<Q>(0,n.inland.capacity/20-n.jobless(b,1-from)/20);
    // Scale the existing base migration demand, not destination ranking,
    // the legacy admission cap, receiving capacity, or legal eligibility.
    const Q migration_demand=phaseb::mul_checked(std::max<Q>(1,population/200),
        1'000'000+law.migration_pull_ppm[1-from])/1'000'000;
    Q remaining=std::min({population-1,migration_demand,legacy_allowance,receiving_room});
    Q job_slots=dst.vacant;
    for(int pass=0;pass<3&&remaining>0;++pass)for(std::size_t j=0;j<src.pop.size()&&remaining>0;++j){
        auto p=src.pop[j];
        if(!p.id||p.site>seekers)continue;
        if(pass==0?p.site!=seekers:pass==1?p.site!=subsistence:p.site>=subsistence)continue;
        if(pass&&job_slots==0)continue;
        const auto d=identity(b,p.id);
        if((law.restricted_peasants&&p.site==subsistence)||(law.serfdom&&d.legal_status=="serf"))continue;
        const auto arrival=law.social(1-from,d);
        if(arrival.known&&arrival.score<30&&arrival.score<law.social(from,d).score+10)continue;
        bool community=false;
        for(const auto& q:dst.pop)if(q.id&&identity(b,q.id).culture==d.culture){community=true;break;}
        Q movers=std::min({remaining,b.slice(p.id).count-law.protected_people(p.id),
                          pass?job_slots:remaining});
        if(!community&&!arrival.homeland)movers/=2;
        if(movers<=0)continue;
        const auto dependants=src.persons(b,dependents);
        Q family=std::min(movers,movers*dependants/std::max<Q>(1,population-dependants));
        movers=std::min(movers,remaining-(remaining>1?std::min(family,remaining/2):0));
        relocate(n,b,law,from,j,1-from,seekers,0,movers,d);
        remaining-=movers;
        job_slots=std::max<Q>(0,job_slots-movers);
        family=std::min(family,remaining);
        for(std::size_t x=0;family&&x<src.pop.size();++x){
            auto& q=src.pop[x];
            if(!q.id||q.site!=dependents||identity(b,q.id)!=d)continue;
            const auto moved=std::min(family,b.slice(q.id).count-law.protected_people(q.id));
            if(moved>0){
                relocate(n,b,law,from,x,1-from,dependents,0,moved,d);
                movers+=moved;family-=moved;remaining-=moved;
            }
        }
        n.migrated+=movers;src.outgoing+=movers;dst.incoming+=movers;
    }
}
} // namespace vic25::aggregate
