#pragma once
#include "vic25/aggregate_economy.hpp"

namespace vic25::aggregate {
inline Q price(Q center,Q buy,Q sell){
    return policy::quote(center,buy,sell);
}
// Weighted proportional allocations with deterministic remainder handling.
inline Basket shipping_slots(const Basket& requested,const Basket& margin,Q capacity){
    Basket result{};
    Q remaining=capacity;
    while(remaining>0){
        Q weight=0;
        for(int g=0;g<goods;++g)weight+=(requested[g]-result[g])*margin[g];
        if(!weight)break;
        const Q available=remaining;
        int best=-1;Q largest=-1;
        for(int g=0;g<goods;++g){
            const Q need=requested[g]-result[g];
            if(!need)continue;
            const Q quota=phaseb::mul_checked(available,need*margin[g]);
            const Q units=std::min(need,quota/weight);
            result[g]+=units;remaining-=units;
            if(need>units&&quota%weight>largest){largest=quota%weight;best=g;}
        }
        if(remaining&&best>=0){++result[best];--remaining;}
    }
    return result;
}
// Forecast and settle the same remaining trade orders, freight, tariffs,
// credit cap and integer berths. This calculation never mutates the ledger.
struct SeaPlan {
    Basket imports{},purchases{},duties{},premium{};
    Q wanted{},paid{};
    Q revenue(Q freight)const {
        Q result=0;
        for(int g=0;g<goods;++g)result+=(imports[g]+purchases[g])*(freight+premium[g]);
        return result;
    }
};
inline SeaPlan plan_sea(const Nation& n,const Rules& law,Q capacity,Q freight,Q price_index){
    const auto quoted=[&](int g){return std::max<Q>(1,(partner_price(g)*price_index+50)/100);};
    Basket inbound{},outbound{},premium{},duties{},request{};
    Q wanted=0;
    for(int g=0;g<goods;++g){
        if(g==power||law.embargo[g])continue;
        const auto& y=n.states[1].market[g];
        const Q quote=quoted(g);
        const Q spread=y.price-quote;
        duties[g]=law.free[g]?0:(quote*law.tariff_rate(spread<0)+99)/100;
        const Q hurdle=freight+duties[g];
        if(spread>hurdle)inbound[g]=std::min(y.buy-y.taken,law.import_quota[g]);
        if(-spread>hurdle)outbound[g]=std::min(y.sell-y.sold,law.export_quota[g]);
        request[g]=inbound[g]+outbound[g];
        if(request[g])premium[g]=(spread>0?spread:-spread)-hurdle;
        wanted+=request[g];
    }
    const auto slots=shipping_slots(request,premium,capacity);
    const Q opening=n.foreign;
    Q proceeds=0,ask=0;
    for(int g=0;g<goods;++g){
        if(inbound[g])proceeds+=slots[g]*quoted(g);
        if(outbound[g])ask+=slots[g]*quoted(g);
    }
    // The price-taking partner buys with today's receipts and a share
    // of its remaining cash. Unspent funds still back foreign credit.
    const Q budget=proceeds+std::min(opening,std::max<Q>(50,opening/180));
    Basket purchases{};
    Q paid=0,space=capacity;
    for(int g=0;g<goods;++g)if(outbound[g]){
        purchases[g]=ask>budget?phaseb::mul_checked(slots[g],budget)/ask:slots[g];
        paid+=purchases[g]*quoted(g);space-=purchases[g];
    }
    // Redistribute both integer remainders and berths freed by the cash cap.
    for(int pass=0;pass<goods;++pass){
        int best=-1;
        for(int g=0;g<goods;++g)if(purchases[g]<(outbound[g]?slots[g]:0)&&
            quoted(g)<=budget-paid&&(best<0||premium[g]>premium[best]))best=g;
        if(best<0)break;
        const Q units=std::min(slots[best]-purchases[best],(budget-paid)/quoted(best));
        purchases[best]+=units;space-=units;paid+=units*quoted(best);
    }
    Basket excess=inbound;
    for(int g=0;g<goods;++g)if(inbound[g]){excess[g]-=slots[g];space-=slots[g];}
    auto imports=shipping_slots(excess,premium,space);
    for(int g=0;g<goods;++g)if(inbound[g])imports[g]+=slots[g];
    return {imports,purchases,duties,premium,wanted,paid};
}

inline void clear(Nation& n,const Rules& law,const phaseb::World& b){
    auto& a=n.states[0];auto& z=n.states[1];
    auto& route=n.inland;auto& sea=n.sea;
    route.wanted=route.used=sea.wanted=sea.used=0;
    const Q base_capacity=route.cut?0:100*std::min(a.roads,z.roads)+
        (a.rail+z.rail)*260+20*(a.roads+z.roads);
    // Match actual domestic route throughput to the same active rural
    // interest-group modifier used by the detailed transport path.
    // A cut route has zero base and remains cut; no capacity is invented.
    const auto rate=std::clamp<Q>(1'000'000+law.inland_infrastructure_ppm,0,2'000'000);
    route.capacity=phaseb::add_checked(
        phaseb::mul_checked(base_capacity/1'000'000,rate),
        phaseb::mul_checked(base_capacity%1'000'000,rate)/1'000'000);
    sea.capacity=sea.cut||law.closed||law.partner_trade_closed||law.blockade?0:std::min({z.ships*180,z.ports*210,n.jobs(b,1,trade)*26});
    n.blockaded=sea.cut||law.blockade;
    n.transport_income=0;
    sea.freight=1+sea.distance/300;
    for(int g=0;g<goods;++g){
        auto& x=a.market[g];auto& y=z.market[g];
        x.taken=x.sold=std::min(x.buy,x.sell);y.taken=y.sold=std::min(y.buy,y.sell);
        if(g==power)continue;
        route.wanted+=std::min(x.sell-x.sold,y.buy-y.taken)+std::min(y.sell-y.sold,x.buy-x.taken);
    }
    const Q access=route.capacity==0?0:ratio(route.capacity,route.wanted);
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
        }
    }
    // Clear both sides from the same set of remaining, funded orders.
    // A trader cannot re-export an import or spend an unsettled export.
    n.partner_index=policy::trade_index(n.foreign);
    const auto plan=plan_sea(n,law,sea.capacity,sea.freight,n.partner_index);
    const auto& imports=plan.imports;
    const auto& purchases=plan.purchases;
    const auto& duties=plan.duties;
    const auto& premium=plan.premium;
    const Q opening=n.foreign,paid=plan.paid;
    sea.wanted=plan.wanted;
    Q incoming=0;
    for(int g=0;g<goods;++g){
        auto& x=a.market[g];auto& y=z.market[g];auto& m=n.market[g];
        y.imports=imports[g];y.exports=purchases[g];
        y.taken+=y.imports;y.sold+=y.exports;
        incoming+=y.imports*n.trade_price(g);
        m.imports=y.imports;m.exports=y.exports;
        const auto units=y.imports+y.exports;
        sea.used+=units;
        n.flow.tariff+=duties[g]*units;
        n.transport_income+=units*(sea.freight+premium[g]);
        m.sold=x.sold+y.sold;m.taken=x.taken+y.taken;
        check(m.sold+m.imports==m.taken+m.exports,"duplicate aggregate delivery");
        m.fill=ratio(m.taken,m.buy);
        m.price=price(base[g],m.buy+m.exports,m.sell+m.imports);
    }
    check(paid<=opening+incoming&&sea.used<=sea.capacity,"unfunded international trade");
    n.foreign=opening+incoming-paid;
    auto& trade_site=z.sites[trade];
    auto& carrier=n.firms[trade_site.owner];
    trade_site.revenue=0;
    if(carrier.active&&!trade_site.idle_days){
        carrier.cash+=n.transport_income;carrier.revenue+=n.transport_income;
        trade_site.revenue=n.transport_income; // the same credited receipt
    }
    else if(n.transport_income){
        // Road haulage still settles when the seaborne centre closes.
        for(auto& p:z.pop)if(p.id){p.cash+=n.transport_income;p.income+=n.transport_income;break;}
    }
}
} // namespace vic25::aggregate
