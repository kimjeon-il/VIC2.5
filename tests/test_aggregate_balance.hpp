#pragma once
#include <sstream>

namespace balance_test {
namespace ag=vic25::aggregate;
using Q=ag::Q;
inline void check_history(const ag::Nation& n,const phaseb::World& b,bool legacy=false){
    using namespace phasec::persistence_detail;
    for(int version:{1,2,3,4}){
        if(!legacy&&version<4)continue;
        std::stringstream bytes;
        BinaryWriter out{bytes,version};out(n);
        BinaryReader in{bytes,version};
        ag::Nation decoded;in(decoded);
        decoded.validate(b,n.money());
        check(bytes.peek()==std::char_traits<char>::eof()&&decoded.days==n.days&&
              decoded.pool==n.pool&&decoded.debt()==n.debt()&&decoded.savings==n.savings&&
              decoded.observations==(version>=3?n.observations:0),"incompatible economic history");
        if(version>=3&&n.observations)check(decoded.average_added()==n.average_added()&&
              decoded.recent().consumption==n.recent().consumption,"trend snapshot");
        if(legacy){
            auto people=b;
            ag::Rules laws; laws.civil_wage=32;laws.minimum_wage=15;
            ag::day(decoded,people,laws,100'000);
            const auto& flow=decoded.flow;
            decoded.validate(people,n.money()+flow.expenses()-flow.receipts()-flow.raised+flow.redeemed);
            check(people.population()==b.population()&&decoded.days==n.days+1,"legacy population did not resume");
        }
    }
}
inline void check_recovery(const daily::World& fixture){
    const auto& c=fixture.engine().base().core().core();
    auto base=*c.national_economy();
    const auto& pop=c.people();
    check_history(base,pop);
    // With the old one-pass settlement, exporting an earlier product could
    // never draw on an import of a later one when foreign cash started at zero.
    auto trial=[&](bool blocked){
        auto n=base;n.foreign=0;n.flow={};
        for(auto& r:n.states)for(auto& item:r.market)item={};
        n.inland.cut=true;
        auto& quotes=n.states[1].market;
        quotes[ag::grain].sell=150;quotes[ag::grain].price=1;
        quotes[ag::steel].buy=150;quotes[ag::steel].price=40;
        ag::Rules law;
        law.blockade=blocked;
        ag::clear(n,law,pop);
        return n;
    };
    auto open=trial(false);
    check(!trial(true).sea.used&&open.market[ag::grain].exports>0&&
          open.market[ag::steel].imports>0&&open.foreign==open.market[ag::steel].imports*open.trade_price(ag::steel)-
          open.market[ag::grain].exports*open.trade_price(ag::grain),"two-sided trade or blockade");
    ag::Basket orders{},margin{};
    orders[1]=orders[2]=orders[3]=250;
    margin[1]=margin[2]=1;margin[3]=2;
    const auto granted=ag::shipping_slots(orders,margin,200);
    check(granted[1]==50&&granted[2]==50&&granted[3]==100,"proportional shipping");
    {
        ag::Quote a,basic;
        a.price=basic.price=10;
        check(ag::preferred_units(100,a,basic)==50,"substitutes at equal cost");
        a.price=11;
        check(ag::preferred_units(100,a,basic)==48,"a small price change shifted the whole basket");
        a.price=10;a.fill=0;
        check(ag::preferred_units(100,a,basic)==17,"substitution ignored unavailable goods");
        for(Q units:{1,3,101}){
            const auto first=ag::preferred_units(units,a,basic);
            check(first>=0&&first<=units,"invalid small basket");
        }
        auto n=base;
        auto b=pop;
        for(auto& r:n.states){
            for(auto& q:r.market)q.price=10;
            r.market[ag::grain].fill=100;
            r.market[ag::fish].fill=0;
        }
        ag::Rules law;law.civil_wage=32;law.minimum_wage=15;
        ag::day(n,b,law,c.cash("A"));
        for(int k=0;k<2;++k){
            const auto& r=n.states[k];
            check(r.market[ag::fish].buy>0&&r.market[ag::grain].buy>r.market[ag::fish].buy,
                  "households ignored the previous fill rate at equal prices");
            for(int i=0;i<ag::construction;++i){
                const auto& q=r.market[ag::recipes[i].product];
                const auto& h=n.recent().plants[k][i];
                check(h.orders==h.sold+q.buy-q.taken+q.imports,
                      "tomorrow's price affected today's reachable demand");
            }
        }
    }
    for(int site:{ag::textile,ag::trade}){
        auto n=base;
        auto b=pop;
        auto& s=n.states[1].sites[site];
        const int old=s.owner;
        const Q levels=s.levels;
        auto& f=n.firms[old];f.cash=f.limit=f.revenue=0;f.distress=6;
        ag::Q treasury=0;
        ag::Rules law;law.civil_wage=32;law.minimum_wage=15;
        ag::companies_close(n,b,law,treasury);
        check(!f.active&&s.idle_days&&s.levels==levels&&!n.jobs(b,1,site),"bankruptcy destroyed idle capacity");
        n.days=n.observations=28;
        n.investment={};n.public_work={};n.priority=-1;
        n.sea.cut=false;n.sea.freight=2;
        for(auto& r:n.states)for(auto& quote:r.market){quote={};quote.price=10;}
        for(auto& record:n.history)record={};
        auto& market=n.states[1].market;
        if(site==ag::trade){
            market[ag::steel].price=42;market[ag::steel].buy=400;
        }else{
            market[ag::clothes].price=26;
            for(auto& record:n.history)record.plants[1][site].orders=300;
        }
        s.idle_days=14;
        if(site==ag::textile){
            auto loss=n;
            loss.focus=site;loss.subsidy=500;
            loss.states[1].market[ag::clothes].price=10;
            ag::choose(loss,law,b);
            check(!loss.acquisitions,"loss coverage counted as profit");
        }
        if(site==ag::trade){n.pool=ag::policy::capital_seed;n.savings=0;}
        const auto before=n.money();
        auto short_funds=n;
        short_funds.pool=site==ag::trade?ag::policy::capital_seed-1:0;
        short_funds.savings=0;
        ag::choose(short_funds,law,b);
        check(!short_funds.acquisitions,"unfunded takeover");
        ag::choose(n,law,b);
        check(n.acquisitions==1&&n.money()==before&&s.levels==levels&&s.owner!=old&&
              n.firms[s.owner].active&&!s.idle_days,
              site==ag::trade?"funded trade centre takeover":"funded local factory takeover");
        ag::labor(n,b,1,law);
        check(n.jobs(b,1,site)>0,"no hiring after takeover");
    }
    {
        // Credit is withdrawn during distress. A repaid principal is
        // available to lend again, with no change in combined cash.
        ag::Nation bank;
        bank.liquidity=14'000;bank.savings=10'000;
        check(!ag::investable(bank),"household buffer could be pledged to a project");
        bank.liquidity+=500;
        ag::Q treasury=0;
        ag::Rules domestic;domestic.closed=true;
        ag::finance(bank,treasury,domestic,15'000);
        check(treasury==14'500&&!bank.liquidity&&!ag::investable(bank),"double use of domestic liquidity");
        bank.days=29;bank.flow={};bank.crisis=30;
        ag::finance(bank,treasury,domestic,0);
        check(bank.rate>=1000&&bank.flow.redeemed&&bank.liquidity==bank.flow.redeemed+bank.flow.interest&&
              treasury+bank.liquidity==14'500,"debt service did not restore liquidity");
    }
    {
        // Real household consumption and the next wealth tier include
        // distributed profit only after corporate expenses and tax.
        auto n=base;
        n.days=6;n.flow={};n.pool=120'000;
        for(auto& f:n.firms)f.active=false;
        auto& firm=n.firms[ag::industrial];
        firm={};firm.active=true;firm.revenue=10'000;firm.cash=10'000;
        auto b=pop;
        auto& p=n.states[0].pop[ag::owners];
        p.cash=500;p.standard=12;p.week_income=0;p.income=0;
        p.week_next=4'000;p.week_needs=p.week_spent=3'000;
        ag::Q treasury=0;
        ag::companies_close(n,b,{},treasury);
        ag::households_close(n,b,0);
        check(firm.dividend==10'000&&p.standard==13&&!p.week_income,"distribution missed weekly review");
    }
    {
        auto n=base;
        auto b=pop;
        n.days=6;n.flow={};n.pool=120'000;
        n.firms={};
        auto& parent=n.firms[ag::industrial];
        auto& child=n.firms[ag::consumer];
        parent.active=child.active=true;
        child.parent=ag::industrial;child.parent_pct=15;
        child.revenue=child.cash=10'000;
        const Q before=n.money();
        Q treasury=0;
        ag::companies_close(n,b,{},treasury);
        check(parent.cash==1'500&&parent.retained==1'500&&!parent.revenue&&!parent.profit,
              "parent distribution retained as sales or unavailable for dividends");
        n.days+=7;child.revenue=0;
        ag::companies_close(n,b,{},treasury);
        check(parent.dividend==1'500&&!parent.cash&&!parent.retained&&n.money()==before,
              "parent distribution was trapped or double counted");
    }
    {
        const auto build=[&](Q funds){
            auto n=base;
            auto b=pop;
            n.pool=funds;n.public_work={};n.flow={};
            n.investment={0,ag::mill,ag::industrial,0};
            n.states[0].market[ag::steel].price=25;
            ag::Rules law;law.mechanized=true;law.civil_wage=32;law.minimum_wage=15;
            ag::labor(n,b,0,law);
            ag::Book book;
            Q treasury=100'000;
            ag::services(n,b,book,0,law,treasury);
            check(n.jobs(b,0,ag::construction)==book.builders&&
                  n.pool+book.private_budget==funds,"construction payroll without funding");
            return std::array<Q,3>{book.builders,book.works[ag::steel],n.pool};
        };
        check(build(88)==std::array<Q,3>{0,0,88}&&build(132)==std::array<Q,3>{3,1,0},
              "tiny construction order paid wages with no materials");
    }
    {
        auto maintenance=[&](Q raised,bool cut){
            auto n=base;
            n.inland.used=280;n.sea.used=190;
            n.inland.cut=n.sea.cut=cut;
            n.flow={};n.flow.civil=1000;n.flow.raised=raised;
            std::array<ag::Book,2> books{};
            Q cash=395'000;
            ag::upkeep(n,books,cash,{});
            const Q orders=ag::cost(n.states[0],books[0].upkeep)+ag::cost(n.states[1],books[1].upkeep);
            check(orders==395'000-cash&&orders<=1000,"unfunded maintenance");
            return orders;
        };
        check(maintenance(0,false)>0&&!maintenance(365'000,false)&&!maintenance(0,true),
              "infrastructure purchases require traffic and free treasury");
    }
    {
        auto n=base;
        auto b=pop;
        auto& site=n.states[1].sites[ag::mill];
        const auto levels=site.levels;
        const auto staff=n.jobs(b,1,ag::mill);
        n.days=n.observations=28;
        site.loss_days=15;
        ag::Rules law;law.civil_wage=32;law.minimum_wage=15;
        for(auto& day:n.history)day.plants[1][ag::mill]={200,40,80,200,800};
        ag::labor(n,b,1,law);
        const auto reduced=n.jobs(b,1,ag::mill);
        n.days+=7;
        for(auto& day:n.history)day.plants[1][ag::mill]={180,180,220,900,600};
        ag::labor(n,b,1,law);
        check(reduced>0&&reduced<staff&&n.jobs(b,1,ag::mill)>reduced&&site.levels==levels,
              "temporary oversupply did not permit gradual recovery");
    }
    // An unprofitable expansion must not consume the pool.
    base.days=base.observations=28;base.priority=-1;base.public_work={};base.investment={};
    for(auto& record:base.history){
        record={};
        record.plants[1][ag::mill]={200,80,300,500,700};
    }
    ag::choose(base,{},pop);
    check(base.investment.site<0,"oversupply still attracted investment");
}
struct Annual {
    Q volume{},consumed{},people{},jobless{},workforce{},invested{},imports{},exports{},days{},stopped{};
    void add(const ag::Nation& n) {
        const auto& h=n.recent();
        ++days;volume+=h.output;consumed+=h.consumption;people+=h.population;
        jobless+=h.jobless;workforce+=h.workforce;invested+=h.investment;
        imports+=h.imports;exports+=h.exports;
        if(!h.output)++stopped;
    }
    Q per_capita()const{return people?consumed*10000/people:0;}
    void report(const char* scenario,int year,const ag::Nation& n,Q treasury)const{
        std::cerr<<"balance "<<scenario<<" year "<<year<<" real "<<volume/days
            <<" consumption "<<per_capita()<<" unemployment_bp "<<jobless*10000/workforce
            <<" daily_investment "<<invested/days<<" imports "<<imports/days<<" exports "<<exports/days
            <<" treasury "<<treasury<<" pool "<<n.pool<<" bank "<<n.liquidity<<" foreign "<<n.foreign
            <<" debt "<<n.debt()<<" defaults "<<n.defaults<<" failures "<<n.failed<<" acquired "<<n.acquisitions
            <<" completed "<<n.completed<<" pop "<<people/days<<" stopped "<<stopped<<'\n';
        if(year==10||year==30)
            std::cerr<<"society "<<scenario<<" year "<<year<<" births "<<n.births
                <<" deaths "<<n.deaths<<" migrated "<<n.migrated
                <<" assimilated "<<n.states[0].assimilated+n.states[1].assimilated
                <<" converted "<<n.states[0].converted+n.states[1].converted<<'\n';
    }
};
struct Tail {
    Annual sum;
    int investment_years{};
    std::array<std::array<int,ag::construction>,2> dormant{};
    void observe(const ag::Nation& n,const phaseb::World& b){
        for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
            auto& streak=dormant[k][i];
            const auto& r=n.states[k];
            const auto& s=r.sites[i];
            if(!s.levels||s.produced||n.jobs(b,k,i)||!n.observations){streak=0;continue;}
            const auto history=n.activity(k,i);
            const auto& owner=n.firms[s.owner];
            const auto crew=ag::jobs_per_level(i,s.advanced);
            const auto units=std::min(history.orders/n.observations,ag::output_at(i,s.advanced,crew));
            const auto bill=ag::posted_pay(s,i,s.advanced,crew,1)+ag::cost(r,ag::input_orders(i,s.advanced,crew));
            const auto funds=owner.cash+std::min(n.liquidity,std::max<Q>(0,owner.limit-owner.debt));
            if(units*r.market[ag::recipes[i].product].price>bill&&
               n.jobless(b,k)+n.jobs(b,k,ag::subsistence)>=crew&&
               (funds>=bill||n.pool+ag::investable(n)>=std::max(ag::policy::capital_seed,bill*ag::policy::working_days)))++streak;
            else streak=0;
            check(streak<365,"profitable funded plant went without jobs for a year");
        }
    }
    void record(const Annual& a){
        sum.people+=a.people;sum.consumed+=a.consumed;sum.jobless+=a.jobless;
        sum.workforce+=a.workforce;investment_years+=a.invested>0;
    }
    void report(const char* mode,const Annual& first,const ag::Nation& n)const{
        check(sum.people>0&&sum.workforce>0&&first.per_capita()>0,"missing balance observations");
        std::cerr<<"tail "<<mode<<" consumption_bp "<<sum.per_capita()*10000/first.per_capita()
                 <<" unemployment_bp "<<sum.jobless*10000/sum.workforce
                 <<" real_per_person "<<sum.per_capita()<<" investment_years "<<investment_years<<" defaults "<<n.defaults<<'\n';
        check(sum.jobless*100>=5*sum.workforce&&sum.jobless*100<=15*sum.workforce,
              "late employment outside the acceptance range");
        check(sum.consumed*first.people*100>=95*first.consumed*sum.people,
              "late real consumption below the opening standard");
        check(!n.defaults&&investment_years>=3,"late investment or debt service failed");
    }
};
inline void diagnose(const ag::Nation& n,const phaseb::World& b,const char* mode,int y){
    for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
        const auto& s=n.states[k].sites[i];
        const auto& f=n.firms[s.owner];
        const auto h=n.activity(k,i);
        if(s.levels&&!n.jobs(b,k,i)&&h.orders)
            std::cerr<<"empty "<<mode<<" "<<y<<" "<<ag::regions[k]<<" "<<ag::names[i]
                     <<" orders "<<h.orders<<" made "<<h.made<<" firm "<<s.owner<<" cash "<<f.cash
                     <<" credit "<<f.limit-f.debt<<" idle "<<s.idle_days<<" jobless "<<n.jobless(b,k)<<'\n';
    }
}
// Compare two lawful opening brackets on the same industry and population.
inline void check_tax_choice(){
    const auto run=[](phasec::WageTaxLevel level){
        ag::Opening opening;opening.taxes=level;
        auto game=ag::start(opening);
        Q wages=0,consumed=0;
        for(int i=0;i<90;++i){
            game.advance_day();
            const auto& c=game.engine().base().core().core();
            const auto& n=c.national_economy().value();
            check(c.country_wage_tax_level("A")==level,"campaign overwrote player tax choice");
            wages+=n.flow.wages_tax;consumed+=n.recent().consumption;
        }
        auto cash=game.engine().base().core().core().cash("A");
        std::cerr<<"tax variant "<<static_cast<int>(level)<<" wages tax "<<wages
                 <<" treasury "<<cash<<" real consumption "<<consumed<<'\n';
        return std::array<Q,3>{wages,cash,consumed};
    };
    const auto low=run(phasec::WageTaxLevel::low);
    const auto high=run(phasec::WageTaxLevel::high);
    check(high[0]>low[0]&&high[1]>low[1]&&high[2]!=low[2],"tax incidence missing");
}
// Starting with the actual first campaign year, keep its enacted laws and
// applied research fixed while the economic engine runs through year 30.
inline void project(const daily::World& world,Annual first){
    const auto& d=world.engine().base().core();
    const auto& c=d.core();
    auto n=*c.national_economy();
    auto b=c.people();
    Q treasury=c.cash("A");
    const Q total=treasury+n.money();
    const auto rules=phasegh::domestic_rules(c,n,d.state(),true);
    Tail tail;
    first.report("economy",1,n,treasury);
    for(int y=2;y<=30;++y){
        Annual a;
        for(int m=1;m<=12;++m){
            for(int day=1;day<=daily::days_in_month(1999+y,m);++day){
                ag::day(n,b,rules,treasury);
                treasury+=n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
                a.add(n);tail.observe(n,b);
                check(n.money()+treasury==total&&treasury>=0&&
                      b.population()==n.population_at_start+n.births-n.deaths,"projection conservation");
            }
            ag::population_close(n,b,rules);
            n.validate(b,total-treasury);
        }
        check(!a.stopped,"economic projection stopped producing");
        a.report("economy",y,n,treasury);
        diagnose(n,b,"economy",y);
        if(y>=26)tail.record(a);
        if(y==30)tail.report("economy",first,n);
        if(y==30){
            std::cerr<<"closing private project "<<n.investment.site<<" progress "<<n.investment.progress
                <<" savings "<<n.savings<<" available "<<ag::investable(n)<<'\n';
            for(int k=0;k<2;++k)for(int i=0;i<ag::construction;++i){
                const auto& r=n.states[k];
                const auto& s=r.sites[i];
                const auto h=n.activity(k,i);
                std::cerr<<"closing plant "<<ag::regions[k]<<" "<<ag::names[i]
                    <<" jobs "<<n.jobs(b,k,i)<<" capacity "<<ag::job_capacity(i,s)
                    <<" levels_left "<<r.remaining(i)<<" idle "<<s.idle_days
                    <<" price "<<r.market[ag::recipes[i].product].price<<" wage "<<s.wage
                    <<" made "<<h.made<<" sold "<<h.sold<<" orders "<<h.orders
                    <<" operating_profit "<<h.revenue-h.expense<<'\n';
            }
        }
    }
}
} // namespace balance_test
