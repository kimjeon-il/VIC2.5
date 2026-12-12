#pragma once
#include "vic25/aggregate_cycle.hpp"

// Exercise the same labour and month-end code as the campaign with small
// populations. No UI, politics tick or long campaign is needed here.
namespace society_test {
namespace ag=vic25::aggregate;
using Q=ag::Q;
struct Fixture {
    ag::Nation n;
    vic25::phaseb::World b{24'000};
    ag::Rules law;
    Fixture(){
        law.civil_wage=32;law.minimum_wage=15;
        for(auto& r:n.states)for(int g=0;g<ag::goods;++g)r.market[g].price=ag::base[g];
    }
    vic25::phaseb::Id seed(int k,int site,Q count,bool coastal,bool trained=true){
        auto& r=n.states[k];
        vic25::phaseb::Demographic d{ag::regions[k],23'640,vic25::phaseb::Sex::female,
            coastal?"coastal":"valley",coastal?"tide":"local","citizen","free",
            b.default_health(),vic25::phaseb::Service::civilian};
        vic25::phaseb::Education ed;
        ed.literacy=trained?50:10;ed.occupational_skill=trained?30:5;
        auto& p=r.pop[ag::destination(r,b,site,0,d)];
        const auto home=b.household_profile({ag::regions[k],ag::names[site],"aggregate",1});
        p.id=b.seed_population(b.demographic_profile(d),ag::economy_for(b,k,site,0,ed),home,count);
        p.cash=count*50;p.week_income=count*11;
        n.population_at_start+=count;
        return p.id;
    }
    Q count(int k,int site,const char* culture,const char* religion)const{
        Q sum=0;
        for(const auto& p:n.states[k].pop)if(p.id&&p.site==site){
            const auto d=ag::identity(b,p.id);
            if(d.culture==culture&&d.religion==religion)sum+=b.slice(p.id).count;
        }
        return sum;
    }
    void verify()const{
        ag::check(b.validate()&&b.population()==n.population_at_start,
                  "social transition changed the population or orphaned employment");
        Q carried=0;
        for(const auto& r:n.states)for(const auto& p:r.pop)if(p.id){
            const auto d=ag::identity(b,p.id);
            ag::check(d.citizenship=="citizen"&&d.legal_status=="free","implicit legal change");
            ag::check(p.cash==50*b.slice(p.id).count&&p.week_income==11*b.slice(p.id).count,
                      "household finances did not follow the moving residents");
            carried+=p.week_income;
        }
        ag::check(carried==11*n.population_at_start,"lost weekly income during a POP transfer");
        n.validate(b,50*n.population_at_start);
    }
};

inline void vacancies(){
    Fixture f;
    auto& r=f.n.states[0];
    const auto untrained=f.seed(0,ag::seekers,40,false,false);
    const auto skilled=f.seed(0,ag::seekers,40,true);
    f.seed(1,ag::dependents,5,false);
    bool denied=false;
    try{f.b.group_move(untrained,skilled,1);}catch(const std::exception&){denied=true;}
    ag::check(denied&&f.b.slice(untrained).count==40&&f.b.slice(skilled).count==40,
              "routine mobility changed culture or religion");
    // Keep a chosen method between weekly reviews. Both communities
    // compete for the same crew. Only the trained group can fill skilled posts.
    f.n.days=1;
    auto& mill=r.sites[ag::mill];
    mill.levels=1;mill.advanced=true;mill.owner=ag::industrial;
    f.n.firms[ag::industrial].active=true;
    r.sites[ag::office].levels=1;
    auto& rights=f.law.rights[{0,"coastal","tide"}];
    rights.known=true;rights.government=false;
    ag::labor(f.n,f.b,0,f.law);
    const auto capacity=ag::job_capacity(ag::mill,mill);
    {
        auto limited=f;
        auto& state=limited.n.states[0];
        const auto budget=ag::payroll(state,limited.b,ag::mill);
        const Q paid=ag::fund_production(state,limited.b,ag::mill,budget);
        const Q active=limited.n.jobs(limited.b,0,ag::mill);
        ag::check(active>0&&active<capacity&&paid+ag::cost(state,ag::input_orders(ag::mill,true,active))<=budget,
                  "crew hired with no cash left for its inputs");
    }
    ag::check(f.n.jobs(f.b,0,ag::mill)==capacity&&!f.n.jobs(f.b,0,ag::office),
              "vacancy shared twice or government restriction ignored");
    std::array<Q,3> hired{};
    Q bill=0;
    for(const auto& p:r.pop)if(p.id&&p.site==ag::mill){
        const auto* job=f.b.job(p.id);
        const auto d=ag::identity(f.b,p.id);
        ag::check(job&&job->occupation==ag::occupation(ag::mill,p.role)&&
                  job->wage_per_month==30*p.pay,"occupation or wage diverged from Phase B");
        if(p.role)ag::check(d.culture=="coastal"&&d.religion=="tide",
                            "unqualified candidate was promoted during hiring");
        hired.at(p.role)+=job->count;
        bill+=job->count*job->wage_per_month/30;
    }
    ag::check(hired[0]&&hired[1]&&hired[2]&&ag::payroll(r,f.b,ag::mill)==bill&&
              ag::crew_cost(mill,ag::mill,true,capacity)==bill,
              "automated crew lacks grades or payroll");
    rights.government=true;
    ag::labor(f.n,f.b,0,f.law);
    ag::check(f.n.jobs(f.b,0,ag::office)>0&&f.n.jobs(f.b,0,ag::mill)==capacity,
              "eligible applicants missed reopened public posts");
    f.verify();
    auto& payer=f.n.firms[ag::industrial];
    payer.cash=bill;
    const auto funded=f.n.money();
    f.law.wage_tax=150'000;
    payer.cash-=bill;
    ag::wages(r,f.b,ag::mill,bill,f.law,f.n.flow);
    Q paid=0;
    for(const auto& p:r.pop)if(p.id&&p.site==ag::mill)paid+=p.income;
    ag::check(f.n.flow.wages_tax>0&&paid+f.n.flow.wages_tax==bill&&
              f.n.money()+f.n.flow.wages_tax==funded,"mixed payroll lost wages or taxed twice");
}

inline void shared_employer(){
    Fixture f;
    f.n.days=1;
    auto& firm=f.n.firms[ag::estates];
    firm.active=true;firm.cash=0;firm.limit=0;
    for(int k=0;k<2;++k){
        auto& field=f.n.states[k].sites[ag::farm];
        field.levels=1;
        f.n.states[k].arable=1;
        f.seed(k,ag::farm,ag::job_capacity(ag::farm,field),false);
        ag::labor(f.n,f.b,k,f.law);
    }
    firm.cash=ag::payroll(f.n.states[0],f.b,ag::farm);
    const auto cash=f.n.money();
    auto funding=ag::production_funding(f.n,f.b);
    for(int k=0;k<2;++k){
        ag::Book book;
        ag::produce(f.n,f.b,book,k,f.law,funding);
    }
    ag::check(f.n.jobs(f.b,0,ag::farm)>0&&f.n.jobs(f.b,1,ag::farm)>0&&cash==f.n.money(),
              "first region exhausted the employer's payroll or introduced cash");
}

inline void household_demand(){
    auto demand=[](bool split){
        Fixture f;
        f.seed(0,ag::seekers,split?5:10,false);
        if(split)f.seed(0,ag::seekers,5,true);
        ag::Book book;
        ag::consume(f.n,f.b,book,0,f.law);
        Q units=0;
        for(auto& q:f.n.states[0].market)units+=q.buy;
        return units;
    };
    Fixture poor;
    poor.seed(0,ag::seekers,2,false);
    auto& group=poor.n.states[0].pop[ag::seekers];
    group.cash=10;group.standard=30;
    ag::Book purchases;
    ag::consume(poor.n,poor.b,purchases,0,poor.law);
    const auto& basket=purchases.needs[ag::seekers];
    ag::check(ag::cost(poor.n.states[0],basket)==10&&basket[ag::grain]+basket[ag::fish]==1,
              "small household lost an affordable staple after its budget cut");
    ag::check(demand(true)==demand(false)&&demand(false)>0,
              "splitting one community changed total household demand");
}

inline void subsistence_jobs(){
    Fixture f;
    f.n.days=1;
    auto& r=f.n.states[0];
    r.arable=2;
    auto peasants=f.seed(0,ag::subsistence,24,false);
    f.seed(1,ag::dependents,5,false);
    ag::labor(f.n,f.b,0,f.law);
    ag::labor(f.n,f.b,0,f.law);
    ag::check(r.pop[ag::subsistence].id==peasants&&f.b.employed(peasants)==24,
              "households changed jobs without a vacancy");
    r.sites[ag::office].levels=1;
    ag::labor(f.n,f.b,0,f.law);
    ag::check(f.n.jobs(f.b,0,ag::office)==16&&f.b.employed(peasants)==8,
              "subsistence workers failed to fill qualified vacancies");
    f.verify();
}

inline void identities(){
    Fixture f;
    f.law.participation=100;
    for(int k=0;k<2;++k){
        const auto id=f.seed(k,ag::office,12,true);
        f.law.anchors[id]=10;
        auto& rights=f.law.rights[{k,"coastal","tide"}];
        rights.known=true;rights.assimilate=true;rights.convert=k==0;rights.homeland=k==1;
        auto& r=f.n.states[k];
        r.sites[ag::office].levels=1;
        ag::labor(f.n,f.b,k,f.law);
        auto& p=r.pop[ag::office];
        p.assimilate_credit=p.convert_credit=999'000;
        p.practice=5'000'000;
    }
    ag::population_close(f.n,f.b,f.law);
    const auto& valley=f.n.states[0];
    const auto& port=f.n.states[1];
    ag::check(valley.assimilated==1&&valley.converted==1&&
              f.count(0,ag::office,"valley","tide")==1&&
              f.count(0,ag::office,"coastal","local")==1&&
              f.count(0,ag::office,"coastal","tide")==10&&
              !f.count(0,ag::office,"valley","local"),
              "monthly transitions reused a resident or lost a protected identity");
    ag::check(!port.assimilated&&!port.converted&&
              f.count(1,ag::office,"coastal","tide")==12,
              "homeland or conversion restrictions were ignored");
    for(int k=0;k<2;++k){
        ag::check(f.n.jobs(f.b,k,ag::office)==12,"identity change lost employment");
        for(const auto& p:f.n.states[k].pop)if(p.id)
            ag::check(ag::qualifications(f.b,p.id).occupational_skill==31,
                      "on-the-job training was duplicated or lost");
    }
    f.verify();
}

inline void schooling(){
    Fixture f;
    f.law.participation=0;
    const auto served=f.seed(0,ag::dependents,12,true);
    const auto unserved=f.seed(1,ag::dependents,12,true);
    f.law.education={500'000,500'000};
    f.n.states[0].education=12;
    ag::population_close(f.n,f.b,f.law);
    ag::check(ag::qualifications(f.b,served).literacy==50,"fractional schooling rounded too early");
    ag::population_close(f.n,f.b,f.law);
    ag::check(ag::qualifications(f.b,served).literacy==51&&
              ag::qualifications(f.b,unserved).literacy==50&&
              ag::qualifications(f.b,served).occupational_skill==30,
              "local education effect applied to an unserved region or occupation");
    f.verify();
}

inline void migration(){
    Fixture base;
    base.law.participation=50;
    base.law.migration[0]=true;
    base.seed(0,ag::seekers,210,true);
    base.seed(0,ag::dependents,210,true);
    base.seed(1,ag::seekers,10,false);
    base.seed(1,ag::dependents,10,false);
    base.n.inland.capacity=40;
    base.n.states[1].attraction=20;
    auto& destination=base.law.rights[{1,"coastal","tide"}];
    destination.known=true;destination.score=80;destination.homeland=true;
    for(int mode=0;mode<3;++mode){
        auto f=base;
        if(mode==1)f.n.inland.cut=true;
        if(mode==2)f.law.migration[0]=false;
        ag::population_close(f.n,f.b,f.law);
        const Q moved=mode==0?2:0;
        ag::check(f.n.migrated==moved&&f.n.states[0].outgoing==moved&&
                  f.n.states[1].incoming==moved&&f.n.population(f.b,0)==420-moved&&
                  f.n.population(f.b,1)==20+moved,"migration crossed a closed route or lost people");
        for(int site:{ag::seekers,ag::dependents})
            ag::check(f.count(1,site,"coastal","tide")==moved/2&&
                      f.count(0,site,"coastal","tide")==210-moved/2,
                      "worker and dependants did not retain their identities");
        f.verify();
    }
}
} // namespace society_test

static void check_aggregate_society(){
    society_test::vacancies();
    society_test::shared_employer();
    society_test::household_demand();
    society_test::subsistence_jobs();
    society_test::identities();
    society_test::schooling();
    society_test::migration();
}
