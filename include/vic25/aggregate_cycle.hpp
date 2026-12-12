#pragma once
#include "vic25/aggregate_trade.hpp"
namespace vic25::aggregate {

// A day is cleared against yesterday's posted prices. Only funded orders
// enter the book. Short delivery affects the next production run. Nothing
// in this scratch book is an inventory, receivable or persistent contract.
struct Book {
    std::array<Basket,groups> needs{};
    std::array<Q,groups> next_cost{};
    std::array<Basket,construction> inputs{};
    Basket civil{},works{},upkeep{};
    Q public_ratio{},builders{},staff{},military{},private_budget{},public_budget{};
};
inline void move(phaseb::World& b,Cohort& from,Cohort& to,Q count) {
    if(count<=0)return;
    const auto size=b.slice(from.id).count;
    b.group_move(from.id,to.id,count);
    for(auto field:{&Cohort::cash,&Cohort::week_income,&Cohort::week_needs,&Cohort::week_spent,&Cohort::week_next}){
        const Q share=phaseb::mul_checked(from.*field,count)/size;
        from.*field-=share;to.*field+=share;
    }
}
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
    return inputs;
}
inline Q output_at(int i,bool advanced,Q workers) {
    const Q volume=recipes.at(i).volume*workers/jobs_per_level(i,advanced);
    return advanced?pct(volume,135):volume;
}
inline Q returns(const Region& r,int i,bool advanced) {
    const auto staff=jobs_per_level(i,advanced);
    const auto& m=r.market[recipes.at(i).product];
    Q sales=output_at(i,advanced,staff)*m.price;
    if(m.sell)sales=pct(sales,std::min<Q>(100,15+ratio(m.sold,m.sell)));
    return sales-r.sites[i].wage*staff-cost(r,input_orders(i,advanced,staff));
}
inline bool best_method(const Region& r,int i,const Rules& law) {
    return law.mechanized&&i!=generator&&r.market[power].fill>60&&
           (!factory(i)||r.market[power].sell>0)&&returns(r,i,true)>returns(r,i,false);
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
inline Q trade_opportunity(const Nation& n,const Rules& law){
    if(law.closed||law.blockade||n.sea.cut)return 0;
    const auto& port_state=n.states[1];
    Q units=0;
    for(int g=0;g<goods;++g){
        if(law.embargo[g]||g==power)continue;
        const auto& q=port_state.market[g];
        const auto price=n.trade_price(g);
        const Q hurdle=n.sea.freight+(law.free[g]?0:(price*law.trade_rate+99)/100);
        if(q.price>price+hurdle)units+=q.buy-q.taken;
        if(price>q.price+hurdle)units+=std::min(q.sell-q.sold,n.foreign/price);
    }
    return std::min({units,port_state.ports*210,port_state.ships*180,jobs_per_level(trade)*26})*
        n.sea.freight-jobs_per_level(trade)*port_state.sites[trade].wage;
}
inline void choose(Nation& n,const Rules& law,const phaseb::World& b) {
    if(n.public_work.site<0&&n.priority>=0&&n.states[n.location].remaining(n.priority)>0)
        n.public_work={n.location,n.priority,state,0};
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
            const bool idle=s.idle_days>0;
            if(i==construction||(i==trade&&(!k||(!idle&&s.levels)))||
               (!idle&&!r.remaining(i))||s.owner==state||(idle&&s.idle_days<14)||
               (n.public_work.region==k&&n.public_work.site==i)||
               (i<=plantation&&n.public_work.region==k&&n.public_work.site>=0&&
                n.public_work.site<=plantation&&r.remaining(i)<2))continue;
            const bool method=i!=trade&&best_method(r,i,law);
            const Q staff=jobs_per_level(i,method);
            if(available*2<staff)continue;
            Q gain=0,operating=s.wage*staff;
            if(i==trade)gain=trade_opportunity(n,law);
            else {
                const auto h=n.activity(k,i);
                const auto& q=r.market[recipes[i].product];
                if(!idle&&s.levels&&(h.revenue<h.expense||ratio(h.sold,h.made)<85))continue;
                const Q volume=output_at(i,method,staff);
                const Q orders=std::max<Q>(0,h.orders-h.made)/n.observations;
                const Q additional=std::min(volume,orders);
                if(additional*4<volume)continue;
                if(!idle&&s.levels&&n.jobs(b,k,i)*2<job_capacity(i,s))continue;
                const Q crew=(staff*additional+volume-1)/volume;
                operating=crew*s.wage+cost(r,input_orders(i,method,crew));
                const Q expected=h.sold?(q.price+h.revenue/h.sold)/2:q.price;
                // Orders are local and the quote already includes transport.
                // Applying inland access again would block a local restart.
                gain=additional*expected-operating;
                // Support can cover a loss but cannot make it profitable.
            }
            // Compare incremental earnings per funded unit. Reopening needs
            // working capital but does not buy another building level.
            const Q working=std::max(policy::capital_seed,operating*policy::working_days);
            if(gain<=0||(idle&&capital<working))continue;
            const Q cost_basis=working+(idle?0:work_required*40/(law.mechanized?2:1));
            const Q score=gain*1'000'000/cost_basis;
            if(score<=best)continue;
            int owner=s.owner;
            if(idle){
                owner=entrant;
                if(owner==s.owner||n.firms[owner].active){
                    owner=-1;
                    for(int j=0;j<companies;++j){
                        const auto& candidate=n.firms[j];
                        if(j==state||j==s.owner||!candidate.active||candidate.distress)continue;
                        if(owner<0||candidate.cash-candidate.debt>n.firms[owner].cash-n.firms[owner].debt)owner=j;
                    }
                    if(owner<0)owner=s.owner; // new generation in a vacant slot
                }
            }else if(!s.levels&&!n.firms[entrant].active&&capital>=12'000)owner=entrant;
            if(!idle&&!n.firms[owner].active&&capital<12'000)continue;
            best=score;selected={k,i,owner,0};seed=idle?working:0;
        }
    }
    if(selected.site<0)return;
    if(!seed){n.investment=selected;return;}
    auto& s=n.states[selected.region].sites[selected.site];
    auto& f=n.firms[selected.firm];
    subscribe(n,std::max<Q>(0,seed-n.pool));
    if(f.active){n.pool-=seed;issue(f,seed);}
    else found(n,f,seed);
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
    auto& idle=r.pop[seekers];
    auto& children=r.pop[dependents];
    const Q actual=n.population(b,k)-b.slice(children.id).count-b.slice(r.pop[owners].id).count;
    const Q delta=pct(n.population(b,k),law.participation)-actual;
    if(delta>0)move(b,children,idle,std::min(delta,b.slice(children.id).count-1));
    else move(b,idle,children,std::min(-delta,b.slice(idle.id).count-1));
    r.sites[subsistence].levels=r.arable-r.used();
    r.vacant=0;
    std::array<Q,subsistence+1> desired{};
    for(int i=0;i<=subsistence;++i) {
        auto& s=r.sites[i];
        auto& p=r.pop[i];
        auto& f=n.firms[s.owner];
        const bool commercial=i<construction;
        if(commercial&&s.levels&&!s.idle_days&&n.days%7==0){
            s.advanced=best_method(r,i,law);
            const auto h=n.activity(k,i);
            if(s.loss_days>=84&&h.revenue<h.expense&&s.levels>1){--s.levels;s.loss_days=0;}
            const Q profit=h.revenue-h.expense;
            const Q change=profit<0?-1:profit>h.expense/5&&ratio(h.sold,h.made)>90?1:0;
            s.wage=std::clamp<Q>(s.wage+change,law.minimum_wage,55);
        }
        if(i==subsistence)s.wage=1;
        else if(i==barracks)s.wage=20+n.military*4;
        else if(i==construction)s.wage=30;
        else if(i>=office)s.wage=law.civil_wage;
        else if(i<=plantation)s.wage=law.serfdom?16:std::max<Q>(s.wage,law.homestead?25:19);
        Q wanted=job_capacity(i,s);
        if(i==construction&&n.public_work.site<0&&n.investment.site<0)wanted=0;
        if(s.idle_days||((commercial||i==trade)&&!f.active))wanted=0;
        else if(commercial&&s.levels&&n.observations>=7){
            const Q employed=n.jobs(b,k,i);
            const Q step=std::max<Q>(2,(wanted+9)/10);
            if(n.days%7!=0)wanted=std::min(wanted,employed);
            else{
                const auto h=n.activity(k,i);
                if(h.revenue<h.expense&&h.made>h.sold&&s.loss_days>=14){
                    const Q sold=ratio(h.sold,h.made);
                    wanted=std::min(wanted,std::max<Q>(2,employed-std::min(step,pct(employed,100-sold))));
                }else wanted=std::min(wanted,employed+step);
            }
        }
        if(i>=mill&&i!=subsistence){
            const auto& ed=b.education(b.economic(b.slice(p.id).key.economic).education);
            wanted=std::min(wanted,pct(job_capacity(i,s),std::min<Q>(100,ed.literacy+ed.occupational_skill)));
        }
        desired[i]=wanted;
        const auto* job=b.job(p.id);
        if(job&&job->wage_per_month!=s.wage*30)b.release(p.id,job->count);
        else if(job&&job->count>wanted)b.release(p.id,job->count-wanted);
        // Peasants on unused land can take offers before returning to subsistence.
        if(i==subsistence&&b.employed(p.id)&&b.slice(idle.id).count<jobs_per_level(construction))
            b.release(p.id,b.employed(p.id));
        const auto keep=std::max<Q>(1,i==subsistence?b.employed(p.id):wanted);
        move(b,p,idle,b.slice(p.id).count-keep);
    }
    for(int i=0;i<=subsistence;++i){
        auto& p=r.pop[i];
        const auto& s=r.sites[i];
        move(b,idle,p,std::min(desired[i]-b.slice(p.id).count,b.slice(idle.id).count-1));
        const Q target=std::min(desired[i],b.slice(p.id).count);
        if(target>b.employed(p.id))b.hire(p.id,target-b.employed(p.id),
            std::string(regions[k])+":"+names[i],professions[i],s.wage*30,{});
        if(i!=subsistence)r.vacant+=desired[i]-target;
    }
}
inline Q collect(Q income,Q ppm,Q collection){
    return pct(phaseb::mul_checked(income,ppm)/1'000'000,collection);
}
inline void wages(Region& r,int i,Q pay,const Rules& law,Fiscal& out){
    auto& p=r.pop[i];
    Q tax=collect(pay,law.wage_tax,r.collection);
    out.wages_tax+=tax;
    p.income+=pay-tax;p.cash+=pay-tax;
}
inline void finance(Nation& n,Q& treasury,const Rules& rule,Q anticipated) {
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
        if(amount)n.coupon=(n.coupon*n.debt()+domestic*n.rate+outside*(n.rate+200))/(amount+n.debt());
        n.liquidity-=domestic;n.foreign-=outside;
        n.domestic+=domestic;n.external+=outside;n.flow.raised=amount;treasury+=amount;
    }
    if(treasury<n.due){
        if(!n.defaulted)++n.defaults;
        n.defaulted=true;n.crisis=90;n.flow.unfunded+=n.due-treasury;
    }
    n.flow.interest=std::min(interest,treasury);treasury-=n.flow.interest;
    n.flow.redeemed=std::min(treasury,principal);treasury-=n.flow.redeemed;
    const auto ext_interest=n.debt()?n.flow.interest*n.external/n.debt():0;
    const auto ext_paid=n.debt()?n.flow.redeemed*n.external/n.debt():0;
    n.foreign+=ext_interest+ext_paid;n.external-=ext_paid;
    n.liquidity+=n.flow.interest-ext_interest+n.flow.redeemed-ext_paid;
    n.domestic-=n.flow.redeemed-ext_paid;
    if(!n.debt()||(!n.crisis&&treasury>n.due+anticipated))n.defaulted=false;
}
inline void produce(Nation& n,phaseb::World& b,Book& book,int k,const Rules& law){
    auto& r=n.states[k];
    for(int i=0;i<construction;++i){
        auto& s=r.sites[i];auto& f=n.firms[s.owner];
        Q employed=n.jobs(b,k,i);
        const Q bill=employed*s.wage;
        const auto& rec=recipes[i];
        const Q required=bill+cost(r,input_orders(i,s.advanced,employed));
        if(f.active&&required>f.cash&&f.limit>f.debt){
            const Q loan=std::min({required*2-f.cash,n.liquidity,f.limit-f.debt});
            n.liquidity-=loan;f.debt+=loan;f.cash+=loan;
        }
        const Q funded=std::min(employed,f.cash/s.wage);
        if(funded<employed)b.release(r.pop[i].id,employed-funded);
        const auto payroll=funded*s.wage;
        f.cash-=payroll;f.cost+=payroll;s.cost=payroll;
        wages(r,i,payroll,law,n.flow);
        s.produced=pct(output_at(i,s.advanced,funded),s.efficiency);s.revenue=0;
        r.market[rec.product].sell+=s.produced;
        auto& inputs=book.inputs[i];
        inputs=input_orders(i,s.advanced,funded);
        const Q target=cost(r,inputs);
        order(r,inputs,f.cash);
        const Q escrow=cost(r,inputs);
        f.cash-=escrow;
        if(escrow<target)s.efficiency=policy::throughput(s.efficiency,ratio(escrow,target));
    }
    auto& peasants=r.sites[subsistence];
    peasants.produced=n.jobs(b,k,subsistence)*2;
    r.market[grain].sell+=peasants.produced;
    auto& traders=n.firms[r.sites[trade].owner];
    if(r.sites[trade].idle_days)return;
    const Q workers=n.jobs(b,k,trade),funded=std::min(workers,traders.cash/r.sites[trade].wage);
    if(funded<workers)b.release(r.pop[trade].id,workers-funded);
    const Q salary=funded*r.sites[trade].wage;
    traders.cash-=salary;traders.cost+=salary;
    wages(r,trade,salary,law,n.flow);
}

inline void services(Nation& n,phaseb::World& b,Book& book,int k,const Rules& law,Q& treasury){
    auto& r=n.states[k];auto& out=n.flow;
    const auto pay=[&](Q amount,Q& category){
        const auto actual=std::min(amount,treasury);
        treasury-=actual;category+=actual;out.unfunded+=amount-actual;
        return actual;
    };
    for(int i=office;i<=barracks;++i){
        const auto id=r.pop[i].id;
        Q num=b.employed(id),rate=r.sites[i].wage;
        const Q paid=std::min(num,treasury/rate);
        if(num>paid)b.release(id,num-paid);
        out.unfunded+=(num-paid)*rate;
        const auto salary=pay(paid*rate,i==barracks?out.army:out.civil);
        wages(r,i,salary,law,out);
        if(i==barracks)book.military+=paid;
        else book.staff+=paid;
    }
    // Offices and schools use furnishings and supplies, hospitals use
    // food and linen. An unstaffed facility cannot create these orders.
    const Q schools=n.jobs(b,k,school),clinics=n.jobs(b,k,hospital);
    book.civil[wood]=(book.staff+1)/2+schools;
    book.civil[tools]=(book.staff+1)/2+book.military*(law.war?2:1)/4;
    book.civil[steel]=book.military*(law.war?2:1)/4;
    book.civil[clothes]=clinics+book.military/2;
    book.civil[food]=clinics*2;
    const Q requested=cost(r,book.civil);
    order(r,book.civil,treasury);
    const Q escrow=cost(r,book.civil);treasury-=escrow;
    book.public_ratio=ratio(escrow,requested);
    if(law.welfare==2){
        auto& p=r.pop[seekers];
        const auto amount=pay(std::min(n.jobless(b,k),r.relief)*6,out.welfare);
        p.cash+=amount;p.income+=amount;
    } else if(law.welfare==3){
        Q cap=r.relief;
        for(int i=0;i<=subsistence;++i){
            auto& p=r.pop[i];
            const auto count=std::min(cap,b.employed(p.id));
            const Q amount=pay(std::max<Q>(0,count*25-p.income),out.welfare);
            p.cash+=amount;p.income+=amount;cap-=count;
        }
    }
    const auto current=n.jobs(b,k,construction);
    const Q desired=current*44;
    const Q private_pct=n.investment.site<0?0:n.public_work.site<0?100:law.private_share;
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
    if(law.mechanized){
        book.works[steel]=book.builders/3;
        book.works[tools]=book.builders/6;
    }else{
        book.works[wood]=book.builders/2;
        book.works[fiber]=book.builders/5;
        book.works[ore]=book.builders/5;
        book.works[tools]=book.builders/10;
    }
    order(r,book.works,book.builders*14);
    // A crew too small to order a single unit cannot start a shift.
    // Leave its funds available instead of spending wages for zero work.
    if(!cost(r,book.works))book.builders=book.private_budget=book.public_budget=0;
    n.pool-=book.private_budget;treasury-=book.public_budget;
    if(book.builders<current)b.release(r.pop[construction].id,current-book.builders);
    wages(r,construction,book.builders*30,law,out);
}
// Pay a common rate after both regions have funded payroll and procurement.
// Neither a new loan nor the order of the states can increase a pension.
inline void pensions(Nation& n,const phaseb::World& b,Q& treasury){
    std::array<Q,2> eligible{};
    for(int k=0;k<2;++k){
        const auto& r=n.states[k];
        eligible[k]=std::min(b.slice(r.pop[dependents].id).count/4,r.relief);
    }
    const Q total=eligible[0]+eligible[1];
    if(!total)return;
    const Q rate=std::min<Q>(4,std::max<Q>(0,treasury-n.flow.raised)/total);
    for(int k=0;k<2;++k){
        const Q payment=eligible[k]*rate;
        auto& p=n.states[k].pop[dependents];
        p.cash+=payment;p.income+=payment;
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
    const Q sea=(n.sea.cut||law.blockade||law.closed)?0:n.sea.used;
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
// Use yesterday's fill and today's price as relative weights. Round once,
// then give the remainder to the other good so a small POP cannot buy twice.
inline Q preferred_units(Q units,const Quote& a,const Quote& b){
    const Q wa=policy::demand_weight(a.fill)*b.price,wb=policy::demand_weight(b.fill)*a.price;
    return (units*wa+(wa+wb)/2)/(wa+wb);
}
inline void consume(Nation& n,phaseb::World& b,Book& book,int k,const Rules& law) {
    auto& r=n.states[k];
    // The dependants' share is a transfer within the regional population.
    auto& children=r.pop[dependents];
    const auto share=ratio(b.slice(children.id).count,n.population(b,k));
    for(int i=0;i<groups;++i){
        auto& p=r.pop[i];auto& needs=book.needs[i];
        const auto count=b.slice(p.id).count;
        if(i!=dependents){
            const Q maintenance=pct(p.income,share);
            p.cash-=maintenance;children.cash+=maintenance;children.income+=maintenance;p.income-=maintenance;
        }
        const auto poll=law.capitation&&i!=dependents?std::min(p.cash,pct(count*law.capitation/1000,r.collection)):0;
        p.cash-=poll;n.flow.poll+=poll;
        if(law.land_tax&&(i<=plantation||i==subsistence)){
            const auto land=std::min(p.cash,pct(count*law.land_tax/1000,r.collection));
            p.cash-=land;n.flow.land+=land;
        }
        const auto basket=[&](Q standard){
            Basket items{};
            const auto split=[&](Q units,Good a,Good b){
                const Q first=preferred_units(units,r.market[a],r.market[b]);
                items[a]+=first;items[b]+=units-first;
            };
            const Q staple=(count*(42+standard)+99)/100;
            const auto& g=r.market[grain];
            const auto& f=r.market[fish];
            const auto& basic=g.price*policy::demand_weight(f.fill)<f.price*policy::demand_weight(g.fill)?g:f;
            const auto extra=standard>15?meat:food;
            const Q variety=preferred_units(staple-staple*2/3,r.market[extra],basic);
            items[extra]+=variety;
            split(staple-variety,grain,fish);
            const auto discretionary=count*(standard+std::max<Q>(0,standard-15)*5);
            items[food]+=discretionary/130;
            items[meat]+=discretionary/170;
            const Q clothing=(discretionary+count*5)/145;
            if(standard<12)split(clothing,fiber,clothes);
            else items[clothes]+=clothing;
            split(count/8,wood,oil);
            if(standard>=8)items[power]+=count*std::min<Q>(16,standard)/170;
            items[tools]+=discretionary/300;
            return items;
        };
        needs=basket(p.standard);
        const auto taxed_cost=[&](const Basket& items){
            Q taxable=0;
            for(int g=0;g<goods;++g)if(law.taxable[g])taxable+=items[g]*r.market[g].price;
            return cost(r,items)+collect(taxable,law.goods_tax,r.collection);
        };
        book.next_cost[i]=taxed_cost(basket(p.standard+1));
        p.needs=taxed_cost(needs);
        // Draw on liquid accumulated savings to smooth an income shock.
        // No deposit can be both spent by a POP and lent out today.
        const Q draw=std::min({n.savings,n.liquidity,std::max<Q>(0,p.needs-p.cash)});
        n.savings-=draw;n.liquidity-=draw;p.cash+=draw;
        const auto available=std::min(p.cash,p.needs);
        if(available<p.needs)for(auto& item:needs)item=item*available/p.needs;
        order(r,needs,p.cash);
    }
}
struct Allocation {
    Basket buyers{},sellers{};
    Q delivered(const Region& r,const Basket& demand,Q& tax_base,const Rules* law=nullptr,Q* real=nullptr) {
        Q amount=0;
        for(int g=0;g<goods;++g)if(demand[g]){
            const auto& q=r.market[g];
            const Q before=buyers[g]*q.taken/q.buy;
            buyers[g]+=demand[g];
            const Q units=buyers[g]*q.taken/q.buy-before;
            amount+=units*q.price;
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
    auto& peasants=r.pop[subsistence];
    peasants.income+=farm_site.revenue;peasants.cash+=farm_site.revenue;
    n.value_added+=farm_site.revenue;
    today.output+=farm_site.produced*base[grain];
    const auto procurement=allocation.delivered(r,book.civil,ignored);
    const Q maintenance=allocation.delivered(r,book.upkeep,ignored);
    n.flow.procurement+=procurement+maintenance;
    treasury+=cost(r,book.civil)-procurement+cost(r,book.upkeep)-maintenance;
    const auto operation=pct(book.public_ratio,ratio(procurement,cost(r,book.civil)));
    r.civil=pct(n.jobs(b,k,office),operation);
    r.education=pct(n.jobs(b,k,school)*80,operation);
    r.health=pct(n.jobs(b,k,hospital)*240,operation);
    r.relief=std::min(n.jobs(b,k,office)*40,r.civil*40*(1'000'000+law.welfare_effect[k])/1'000'000);
    const Q next_collection=pct(ratio(r.civil*160*(1'000'000+law.office_bonus)/1'000'000,n.population(b,k)),100-law.waste/10000);
    if(n.study<7)n.innovation+=r.civil*2+r.education/50;
    if(law.discovery&&r.survey<100)r.survey+=r.civil/4;
    const Q materials=allocation.delivered(r,book.works,ignored);
    const Q funds=book.public_budget+book.private_budget;
    if(funds){
        const Q used=materials+book.builders*30;
        const Q private_cost=used*book.private_budget/funds;
        n.private_paid+=private_cost;n.flow.construction_paid+=used-private_cost;
        treasury+=book.public_budget-(used-private_cost);n.pool+=book.private_budget-private_cost;
        const Q per_crew=law.mechanized?2:1;
        const Q work=pct(book.builders*per_crew,ratio(materials,book.builders*12))*
            (1'000'000+law.construction_bonus)/1'000'000;
        n.capacity+=work;
        // Credit the two queues once, after every state's material fills.
    }
    for(int i=0;i<groups;++i) {
        auto& p=r.pop[i];Q taxable=0;
        p.spent=allocation.delivered(r,book.needs[i],taxable,&law,&today.consumption);
        const auto tax=collect(taxable,law.goods_tax,r.collection);
        p.cash-=p.spent+tax;n.flow.consumption+=tax;
        p.week_needs+=p.needs;p.week_spent+=p.spent+tax;p.week_next+=book.next_cost[i];
    }
    r.collection=next_collection;
    for(int g=0;g<goods;++g){
        auto& q=r.market[g];
        check(q.buy==allocation.buyers[g]&&q.sell==allocation.sellers[g],"unsettled market quantity");
    }
}
// Record both regions' orders against the same day's prices before
// publishing quotes for tomorrow.
inline void reprice(const Nation& n,Region& r){
    for(int g=0;g<goods;++g){
        auto& q=r.market[g];
        const Q own=price(base[g],q.buy+q.exports,q.sell+q.imports);
        const Q linked=g==power?0:pct(r.access,policy::market_weight);
        const Q gap=q.buy>q.sell&&g!=power?std::min<Q>(base[g]/2,n.inland.freight):0;
        q.price=std::min((base[g]*175+50)/100,(q.price+own+pct(n.market[g].price-own,linked)+gap+1)/2);
        q.fill=ratio(q.taken,q.buy);
    }
}

inline void households_close(Nation& n,const phaseb::World& b,int k){
    auto& r=n.states[k];
    Q standard=0;
    for(int i=0;i<groups;++i){
        auto& p=r.pop[i];
        const Q count=b.slice(p.id).count;
        p.week_income+=p.income; // includes today's net distribution
        const Q reserve=std::max(count*50,p.needs*4);
        const Q saving=std::max<Q>(0,p.cash-reserve)/(i==owners?8:30);
        const Q equity=pct(saving,policy::equity_share(n.pool,n.liquidity,n.savings,n.investment.site>=0));
        p.cash-=saving;n.savings+=saving-equity;n.liquidity+=saving-equity;n.pool+=equity;
        if(n.days%7==6){
            const Q power_available=p.week_income+p.cash/2;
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
                auto id=r.pop[j].id;
                if(b.employed(id))b.release(id,b.employed(id));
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
                const auto tax=collect(amount,law.dividend_tax,r.collection);
                r.pop[group].cash+=amount-tax;r.pop[group].income+=amount-tax;out.dividend_tax+=tax;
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
        for(int i=office;i<=barracks;++i)anticipated+=n.jobs(b,k,i)*(r.sites[i].wage+9);
        if(law.welfare>1)anticipated+=b.slice(r.pop[dependents].id).count;
        if(n.public_work.site>=0)anticipated+=pct(n.jobs(b,k,construction)*44,100-law.private_share);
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
    for(int k=0;k<2;++k){
        auto& r=n.states[k];
        for(auto& m:r.market){
            const auto previous=m;
            m={};m.price=previous.price;m.fill=previous.fill;
        }
        produce(n,b,books[k],k,law);
        services(n,b,books[k],k,law,treasury);
    }
    if(law.welfare==1)pensions(n,b,treasury);
    upkeep(n,books,treasury,law);
    for(int k=0;k<2;++k)consume(n,b,books[k],k,law);
    clear(n,law,b);
    for(int k=0;k<2;++k)settle(n,b,books[k],k,law,treasury,today);
    for(auto& r:n.states)reprice(n,r);
    const auto works_cost=n.private_paid+n.flow.construction_paid;
    if(works_cost>0){
        const auto private_work=n.capacity*n.private_paid/works_cost;
        const Q pool_before=n.pool;
        finish(n,n.investment,false,private_work,treasury);
        today.investment+=pool_before-n.pool;
        finish(n,n.public_work,true,n.capacity-private_work,treasury);
    }
    n.value_added+=n.transport_income+n.flow.civil+n.flow.army;
    companies_close(n,b,law,treasury);
    for(int k=0;k<2;++k)households_close(n,b,k);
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
inline void population_close(Nation& n,phaseb::World& b,const Rules& law){
    for(int k=0;k<2;++k){
        auto& r=n.states[k];auto& young=r.pop[dependents];
        for(int i=0;i<groups;++i){
            auto& p=r.pop[i];
            const auto count=b.slice(p.id).count;
            const Q births=count*policy::births(p.standard);
            young.birth_credit+=births;
            p.death_credit+=count*policy::mortality(p.standard)*std::max<Q>(0,1'000'000+law.health[k])/1'000'000;
            const auto lost=std::min(p.death_credit/1'000'000,std::max<Q>(0,count-(i==office?12:1)));
            p.death_credit%=1'000'000;
            if(lost){
                b.death(p.id,lost,std::min(lost,b.employed(p.id)),"aggregate mortality");
                n.deaths+=lost;
            }
            p.education_credit+=std::max<Q>(0,law.education[k]);
            if(p.education_credit>=1'000'000){p.education_credit%=1'000'000;b.group_train(p.id);}
        }
        if(const auto born=young.birth_credit/1'000'000){
            b.group_birth(young.id,born);n.births+=born;young.birth_credit%=1'000'000;
        }
    }
    const int from=n.states[0].attraction<n.states[1].attraction?0:1;
    auto& src=n.states[from];auto& dst=n.states[1-from];
    if(law.migration[from]&&dst.attraction>src.attraction&&!n.inland.cut){
        const auto moving=std::min({b.slice(src.pop[seekers].id).count-1,
                                    (dst.attraction-src.attraction)/2,n.inland.capacity/20});
        move(b,src.pop[seekers],dst.pop[seekers],moving);n.migrated+=moving;
    }
}
} // namespace vic25::aggregate
