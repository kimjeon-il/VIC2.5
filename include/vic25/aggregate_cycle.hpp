#pragma once
#include "vic25/aggregate_economy.hpp"
namespace vic25::aggregate {

// A day is cleared against yesterday's posted prices. Only funded orders
// enter the book. Short delivery affects the next production run. Nothing
// in this scratch book is an inventory, receivable or persistent contract.
struct Book {
    std::array<Basket,groups> needs{};
    std::array<Q,groups> next_cost{};
    std::array<Basket,construction> inputs{};
    Basket civil{},works{};
    Q public_ratio{},builders{},staff{},military{},private_budget{},public_budget{};
};
inline void move(phaseb::World& b,Cohort& from,Cohort& to,Q count) {
    if(count<=0)return;
    const Q money=phaseb::mul_checked(from.cash,count)/b.slice(from.id).count;
    b.group_move(from.id,to.id,count);
    from.cash-=money;to.cash+=money;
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
inline void choose(Nation& n,const Rules& law,const phaseb::World& b) {
    if(n.public_work.site<0&&n.priority>=0&&n.states[n.location].remaining(n.priority)>0)
        n.public_work={n.location,n.priority,state,0};
    if(!law.private_share||n.investment.site>=0||n.pool<1'200)return;
    Q best=0;
    for(int k=0;k<2;++k) {
        const auto& r=n.states[k];
        const auto available=n.jobless(b,k)+n.jobs(b,k,subsistence);
        for(int i=0;i<construction;++i){
            const auto& s=r.sites[i];
            if(!r.remaining(i)||s.owner==state||(n.public_work.region==k&&n.public_work.site==i)||
               (i<=plantation&&n.public_work.region==k&&n.public_work.site>=0&&n.public_work.site<=plantation&&
                r.remaining(i)<2))continue;
            const auto& q=r.market[recipes[i].product];
            if(!q.buy||q.sell>=q.buy+q.exports)continue;
            if(s.levels&&s.margin<0)continue;
            const bool method=s.levels?s.advanced:best_method(r,i,law);
            if(available*2<jobs_per_level(i,method))continue;
            const auto score=pct(returns(r,i,method),r.access)+
                (i==n.focus?n.subsidy:0)-s.loss_days*5;
            if(score<=best)continue;
            auto owner=s.owner;
            if(!s.levels&&!n.firms[entrant].active&&n.pool>=12'000)owner=entrant;
            if(!n.firms[owner].active&&n.pool<12'000)continue;
            best=score;n.investment={k,i,owner,0};
        }
    }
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
        if(government&&p.site<construction&&!s.levels){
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
            const auto generation=f.generation+1;
            n.pool-=4000;f={};f.cash=4000;f.generation=generation;f.active=true;++n.founded;
        }
        // Investors also supply working capital when expanding a going
        // concern. These reserves leave the pool before they can fund wages.
        if(!government&&f.active&&s.levels&&n.pool>0&&f.cash<f.cost*10){
            const Q equity=std::min({n.pool,f.cost*10-f.cash,s.wage*jobs_per_level(p.site,s.advanced)*8});
            n.pool-=equity;f.cash+=equity;
            const auto previous=std::max<Q>(1,f.cash-equity);
            f.public_pct=f.public_pct*previous/f.cash;
            f.parent_pct=f.parent_pct*previous/f.cash;
            f.worker_pct=f.worker_pct*previous/f.cash;
        }
        if(!s.levels){s.owner=p.firm;s.loss_days=0;s.margin=0;s.efficiency=100;}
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
        if(commercial&&s.levels&&n.days%7==0){
            s.advanced=best_method(r,i,law);
            if(s.loss_days>=28&&s.levels>1){--s.levels;s.loss_days=0;}
            const Q payroll=n.jobs(b,k,i)*s.wage;
            const auto change=s.margin<0?-std::clamp<Q>(-s.margin*2/std::max<Q>(1,payroll),1,4):
                s.margin>payroll/10&&n.jobs(b,k,i)<job_capacity(i,s)?1:0;
            s.wage=std::clamp<Q>(s.wage+change,law.minimum_wage,55);
        }
        if(i==subsistence)s.wage=1;
        else if(i==barracks)s.wage=20+n.military*4;
        else if(i==construction)s.wage=30;
        else if(i>=office)s.wage=law.civil_wage;
        else if(i<=plantation)s.wage=law.serfdom?16:std::max<Q>(s.wage,law.homestead?25:19);
        Q wanted=job_capacity(i,s);
        if(i==construction&&n.public_work.site<0&&n.investment.site<0)wanted=0;
        if(commercial&&!f.active)wanted=0;
        else if(commercial&&s.loss_days>=4&&s.produced>0) {
            const auto& q=r.market[recipes[i].product];
            const auto share=ratio(q.sold,q.sell);
            const Q replacement=n.jobs(b,k,i)*share/100;
            wanted=std::min(wanted,std::max<Q>(2,replacement+1));
        }
        if(i==trade&&!f.active)wanted=0;
        if(i>=mill&&i!=subsistence){
            const auto& ed=b.education(b.economic(b.slice(p.id).key.economic).education);
            wanted=pct(wanted,std::min<Q>(100,ed.literacy+ed.occupational_skill));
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
    book.civil[wood]=(book.staff+3)/4;
    book.civil[tools]=(book.staff+7)/8+book.military*(law.war?2:1)/4;
    book.civil[steel]=book.military*(law.war?2:1)/4;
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
        !n.states[n.public_work.region].sites[n.public_work.site].levels&&
        treasury+n.firms[state].cash<4000;
    book.private_budget=std::min(std::max<Q>(0,n.pool-seed),pct(desired,private_pct));
    book.public_budget=n.public_work.site<0||pending_capital?0:std::min(treasury,pct(desired,100-private_pct));
    const auto funds=book.private_budget+book.public_budget;
    n.pool-=book.private_budget;treasury-=book.public_budget;
    book.builders=funds/44;
    if(book.builders<current)b.release(r.pop[construction].id,current-book.builders);
    wages(r,construction,book.builders*30,law,out);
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
        const Q staple=(count*(42+standard)+99)/100;
        const auto cheap=[&](Good a,Good alternative){
            return r.market[a].price*(100+r.market[alternative].fill)<
                   r.market[alternative].price*(100+r.market[a].fill)?a:alternative;
        };
        const auto basic=cheap(grain,fish);
        items[basic]+=staple*2/3;
        items[cheap(basic,standard>15?meat:food)]+=staple-staple*2/3;
        const auto discretionary=count*(standard+std::max<Q>(0,standard-15)*5);
        items[food]+=discretionary/130;
        items[meat]+=discretionary/170;
        items[standard<12?cheap(fiber,clothes):clothes]+=(discretionary+count*5)/145;
        items[cheap(wood,oil)]+=count/8;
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
inline Q price(Q center,Q buy,Q sell){
    return policy::quote(center,buy,sell);
}
inline void clear(Nation& n,const Rules& law,const phaseb::World& b){
    auto& a=n.states[0];auto& z=n.states[1];
    auto& route=n.inland;auto& sea=n.sea;
    route.wanted=route.used=sea.wanted=sea.used=0;
    route.capacity=route.cut?0:100*std::min(a.roads,z.roads)+
        (a.rail+z.rail)*260+20*(a.roads+z.roads);
    sea.capacity=sea.cut||law.closed||law.blockade?0:std::min({z.ships*180,z.ports*210,n.jobs(b,1,trade)*26});
    n.blockaded=sea.cut||law.blockade;
    n.transport_income=0;
    sea.freight=1+sea.distance/300;
    for(int g=0;g<goods;++g){
        auto& x=a.market[g];auto& y=z.market[g];
        x.taken=x.sold=std::min(x.buy,x.sell);y.taken=y.sold=std::min(y.buy,y.sell);
        if(g==power)continue;
        route.wanted+=std::min(x.sell-x.sold,y.buy-y.taken)+std::min(y.sell-y.sold,x.buy-x.taken);
    }
    const Q access=route.cut?0:ratio(route.capacity,route.wanted);
    route.freight=1+route.distance/(a.rail+z.rail?210:90)+(100-access)/20;
    a.access=access;z.access=access;
    for(int g=0;g<goods;++g){
        auto& x=a.market[g];auto& y=z.market[g];
        auto& m=n.market[g];m={};m.buy=x.buy+y.buy;m.sell=x.sell+y.sell;
        if(g!=power){
            auto& src=x.sell>x.buy?x:y;
            auto& dst=x.sell>x.buy?y:x;
            const auto gap=dst.price-src.price;
            if(gap>=route.freight){
                const auto moved=std::min({src.sell-src.sold,dst.buy-dst.taken,route.capacity-route.used});
                route.used+=moved;dst.taken+=moved;src.sold+=moved;
                n.transport_income+=moved*gap;
            }
            // A finite partner market, with the same cash backing imports,
            // exports and foreign credit. Local electricity never enters it.
            const Q quote=partner_price(g);
            const Q duty=law.free[g]?0:(quote*law.trade_rate+99)/100;
            const Q room=law.embargo[g]?0:sea.capacity-sea.used;
            if(y.price>quote+sea.freight+duty){
                sea.wanted+=y.buy-y.taken;
                y.imports=std::min(y.buy-y.taken,room);y.taken+=y.imports;
                n.foreign+=quote*y.imports;n.transport_income+=y.imports*(y.price-quote-duty);
            }else if(quote>y.price+sea.freight+duty){
                sea.wanted+=y.sell-y.sold;
                y.exports=std::min({y.sell-y.sold,room,n.foreign/quote});y.sold+=y.exports;
                n.foreign-=quote*y.exports;n.transport_income+=y.exports*(quote-y.price-duty);
            }
            m.imports=y.imports;m.exports=y.exports;sea.used+=y.imports+y.exports;
            n.flow.tariff+=duty*(y.imports+y.exports);
        }
        m.sold=x.sold+y.sold;m.taken=x.taken+y.taken;
        check(m.sold+m.imports==m.taken+m.exports,"duplicate aggregate delivery");
        m.fill=ratio(m.taken,m.buy);
        m.price=price(base[g],m.buy+m.exports,m.sell+m.imports);
    }
    auto& carrier=n.firms[commerce];
    if(carrier.active){carrier.cash+=n.transport_income;carrier.revenue+=n.transport_income;}
    else n.states[1].pop[trade].cash+=n.transport_income;
}
struct Allocation {
    Basket buyers{},sellers{};
    Q delivered(const Region& r,const Basket& demand,Q& tax_base,const Rules* law=nullptr) {
        Q amount=0;
        for(int g=0;g<goods;++g)if(demand[g]){
            const auto& q=r.market[g];
            const Q before=buyers[g]*q.taken/q.buy;
            buyers[g]+=demand[g];
            const Q units=buyers[g]*q.taken/q.buy-before;
            amount+=units*q.price;
            if(law&&law->taxable[g])tax_base+=units*q.price;
        }
        return amount;
    }
    Q sold(const Region& r,int g,Q produced){
        const auto& q=r.market[g];
        if(!produced)return 0;
        const Q before=sellers[g]*q.sold/q.sell;
        sellers[g]+=produced;
        return (sellers[g]*q.sold/q.sell-before)*q.price;
    }
};
inline void settle(Nation& n,phaseb::World& b,const Book& book,int k,const Rules& law,Q& treasury){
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
        s.revenue=allocation.sold(r,recipes[i].product,s.produced);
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
    const auto procurement=allocation.delivered(r,book.civil,ignored);
    n.flow.procurement+=procurement;treasury+=cost(r,book.civil)-procurement;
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
    Q standard=0;
    for(int i=0;i<groups;++i) {
        auto& p=r.pop[i];Q taxable=0;
        p.spent=allocation.delivered(r,book.needs[i],taxable,&law);
        const auto tax=collect(taxable,law.goods_tax,r.collection);
        p.cash-=p.spent+tax;n.flow.consumption+=tax;
        const auto count=b.slice(p.id).count;
        const auto saving=std::max<Q>(0,p.cash-count*50)/(i==owners?8:30);
        // Subscribe part of new saving as equity. A subscription cannot be lent again.
        const Q equity=pct(saving,policy::equity_share(n.pool));
        p.cash-=saving;n.savings+=saving-equity;n.liquidity+=saving-equity;n.pool+=equity;
        if(n.days%7==6){
            // Political hardship uses actual consumption. Wealth also considers
            // a fortnight of cash reserves, smoothing a single failed order.
            const Q purchasing_power=p.income+p.cash/14;
            if(policy::deficit(purchasing_power,p.needs)&&p.cash<count*15)
                p.standard=std::max<Q>(1,p.standard-1);
            else if(policy::can_upgrade(purchasing_power,book.next_cost[i])&&
                    p.cash>=count*10&&p.spent+tax>=p.needs/2&&book.next_cost[i]>0)
                p.standard=std::min<Q>(60,p.standard+1);
        }
        standard+=p.standard*count;
    }
    r.collection=next_collection;
    r.attraction=standard*10/n.population(b,k)+r.vacant/2-n.jobless(b,k)/4;
    for(int g=0;g<goods;++g){
        auto& q=r.market[g];
        check(q.buy==allocation.buyers[g]&&q.sell==allocation.sellers[g],"unsettled market quantity");
        const Q own=price(base[g],q.buy+q.exports,q.sell+q.imports);
        const Q linked=g==power?0:pct(r.access,policy::market_weight);
        const Q gap=q.buy>q.sell&&g!=power?std::min<Q>(base[g]/2,n.inland.freight):0;
        q.price=std::min((base[g]*175+50)/100,(q.price+own+pct(n.market[g].price-own,linked)+gap+1)/2);
        q.fill=ratio(q.taken,q.buy);
    }
}

inline void companies_close(Nation& n,phaseb::World& b,const Rules& law,Q& treasury) {
    auto& out=n.flow;
    for(auto& r:n.states){
        auto& s=r.sites[n.focus];auto& f=n.firms[s.owner];
        const auto support=std::min({treasury,n.subsidy-out.subsidies,std::max<Q>(0,s.cost-s.revenue)});
        if(support>0&&f.active){
            f.cash+=support;f.revenue+=support;treasury-=support;out.subsidies+=support;
            if(s.revenue+support>=s.cost)s.loss_days=0;
        }
    }
    auto& farm_owner=n.firms[estates];
    farm_owner.worker_pct=law.homestead?65:law.serfdom?0:15;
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
            for(auto& r:n.states)for(int j=0;j<=trade;++j)if(r.sites[j].owner==i&&j!=construction) {
                r.sites[j].levels=0;
                auto id=r.pop[j].id;
                if(b.employed(id))b.release(id,b.employed(id));
            }
            if(n.investment.firm==i)n.investment={};
            continue;
        }
        // Losses carry forward. One good day cannot distribute working
        // capital consumed by earlier losses. Retain payroll and input cover.
        if(f.retained<=0||f.profit<=0||n.days%7!=6)continue;
        const Q surplus=std::min(std::max<Q>(0,f.cash-6*f.cost-f.debt),f.retained);
        f.retained-=surplus;
        const Q reinvest=i==state?0:pct(surplus,i==estates?10:i==commerce?20:30);
        f.dividend=surplus-reinvest;
        f.cash-=surplus;n.pool+=reinvest;
        const Q public_part=pct(f.dividend,f.public_pct);
        out.dividends+=public_part;
        const Q parent=f.parent>=0&&n.firms[f.parent].active?pct(f.dividend,f.parent_pct):0;
        if(parent)n.firms[f.parent].cash+=parent;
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
    // Only liquid, unencumbered savings become capital on an approved project.
    if(n.investment.site>=0&&n.pool<12'000&&n.liquidity>n.credit()){
        const Q invested=std::min({n.savings,(n.liquidity-n.credit())/10,12'000-n.pool});
        n.pool+=invested;n.liquidity-=invested;n.savings-=invested;
    }
    n.flow={};n.capacity=0;n.private_paid=0;n.share=law.private_share;
    n.mechanized=law.mechanized;n.prospecting=law.discovery;
    choose(n,law,b);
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
        for(auto& m:r.market){const Q previous=m.price;m={};m.price=previous;}
        produce(n,b,books[k],k,law);
        services(n,b,books[k],k,law,treasury);
    }
    if(law.welfare==1)pensions(n,b,treasury);
    for(int k=0;k<2;++k)consume(n,b,books[k],k,law);
    clear(n,law,b);
    for(int k=0;k<2;++k)settle(n,b,books[k],k,law,treasury);
    const auto works_cost=n.private_paid+n.flow.construction_paid;
    if(works_cost>0){
        const auto private_work=n.capacity*n.private_paid/works_cost;
        finish(n,n.investment,false,private_work,treasury);
        finish(n,n.public_work,true,n.capacity-private_work,treasury);
    }
    n.value_added+=n.transport_income+n.flow.civil+n.flow.army;
    companies_close(n,b,law,treasury);
    treasury+=n.flow.receipts();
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
