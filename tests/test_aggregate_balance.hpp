#pragma once

namespace balance_test {
namespace ag=vic25::aggregate;
using Q=ag::Q;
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
    }
};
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
    first.report("economy",1,n,treasury);
    for(int y=2;y<=30;++y){
        Annual a;
        for(int m=1;m<=12;++m){
            for(int day=1;day<=daily::days_in_month(1999+y,m);++day){
                ag::day(n,b,rules,treasury);
                treasury+=n.flow.receipts()-n.flow.expenses()+n.flow.raised-n.flow.redeemed;
                a.add(n);
                check(n.money()+treasury==total&&treasury>=0&&
                      b.population()==n.population_at_start+n.births-n.deaths,"projection conservation");
            }
            ag::population_close(n,b,rules);
            n.validate(b,total-treasury);
        }
        if(y<=10||y%5==0)a.report("economy",y,n,treasury);
    }
}
} // namespace balance_test
