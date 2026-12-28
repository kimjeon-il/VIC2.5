#pragma once
#include "vic25/aggregate_cycle.hpp"
#include "vic25/phase_c_snapshot.hpp"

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
    ag::check(hired[0]&&hired[1]&&hired[2]&&ag::payroll(r,f.b,ag::mill)==bill,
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

inline void household_orders(){
    auto purchases=[](bool split){
        Fixture f;
        f.seed(0,ag::seekers,split?5:10,false);
        if(split)f.seed(0,ag::seekers,5,true);
        Q volume=0;
        for(int day=0;day<300;++day){
            f.n.days=day;
            ag::Book book;
            auto& r=f.n.states[0];
            for(auto& q:r.market)q.buy=0;
            ag::consume(f.n,f.b,book,0,f.law);
            for(auto& q:r.market)volume+=q.buy;
        }
        return volume;
    };
    ag::check(purchases(true)==purchases(false),"split households changed total physical needs");
    Fixture f;
    f.seed(0,ag::seekers,2,false);
    auto& r=f.n.states[0];
    auto& p=r.pop[ag::seekers];p.cash=10;p.standard=30;
    ag::Book book;
    ag::consume(f.n,f.b,book,0,f.law);
    const auto& basket=book.needs[ag::seekers];
    ag::check(ag::cost(r,basket)==10&&basket[ag::grain]+basket[ag::fish]==1,
              "small household could not buy an affordable staple");
}
inline void cross_region_pay(){
    Fixture f;
    f.n.days=28;
    auto& owner=f.n.firms[ag::estates];
    owner.active=true;owner.cash=0;owner.limit=0;
    for(int k=0;k<2;++k){
        auto& r=f.n.states[k];
        auto& s=r.sites[ag::farm];
        s.levels=r.arable=2;
        f.seed(k,ag::farm,ag::job_capacity(ag::farm,s),false);
        for(auto& h:f.n.history)h.plants[k][ag::farm].orders=500;
        ag::labor(f.n,f.b,k,f.law);
    }
    f.n.observations=28;
    owner.cash=ag::payroll(f.n.states[0],f.b,ag::farm);
    const auto cash=f.n.money();
    std::array<ag::Book,2> books{};
    ag::reserve_shifts(f.n,f.b,books);
    for(int k=0;k<2;++k)ag::produce(f.n,f.b,books[k],k,f.law,true);
    ag::check(f.n.jobs(f.b,0,ag::farm)>0&&f.n.jobs(f.b,1,ag::farm)>0&&
              cash==f.n.money()+ag::cost(f.n.states[0],books[0].inputs[ag::farm])+
                                 ag::cost(f.n.states[1],books[1].inputs[ag::farm]),
              "one plant consumed the entire firm's payroll");
}

inline void applications(){
    Fixture f;
    f.n.days=f.n.observations=28;
    f.seed(0,ag::seekers,12,false);
    f.seed(1,ag::dependents,1,false);
    auto& r=f.n.states[0];r.arable=12;
    f.n.firms[ag::estates].active=true;
    r.sites[ag::farm].levels=r.sites[ag::ranch].levels=6;
    ag::labor(f.n,f.b,0,f.law);
    ag::check(f.n.jobs(f.b,0,ag::farm)+f.n.jobs(f.b,0,ag::ranch)==
              (12+ag::policy::matching_rounds-1)/ag::policy::matching_rounds,
              "each employer drew its own copy of the regional applicants");
    f.verify();
}

inline void restart(){
    Fixture f;
    auto& n=f.n;
    n.days=n.observations=ag::policy::review_days;
    n.priority=-1;n.pool=60'000;
    auto& r=n.states[1];
    auto& plant=r.sites[ag::textile];
    plant.owner=ag::consumer;plant.levels=2;
    n.firms[ag::consumer].active=true;
    f.seed(1,ag::seekers,100,false);
    f.seed(0,ag::dependents,1,false);
    for(auto& record:n.history)record.plants[1][ag::textile].orders=130;
    r.market[ag::clothes].price=26;
    ag::check(ag::stalled(n,f.b,1,ag::textile),"stalled plant missed");
    auto empty=n;empty.pool=0;
    ag::choose(empty,f.law,f.b);
    ag::check(!empty.firms[ag::consumer].cash,"unfunded restart");
    auto takeover=n;
    takeover.firms[ag::consumer].retained=-100;
    const auto before=n.money();
    ag::choose(takeover,f.law,f.b);
    ag::check(takeover.acquisitions==1&&takeover.money()==before&&
              takeover.states[1].sites[ag::textile].owner!=ag::consumer,"stalled plant not acquired");
    ag::choose(n,f.law,f.b);
    ag::check(n.money()==before&&n.firms[ag::consumer].cash>0&&!n.acquisitions&&
              n.investment.site<0&&plant.levels==2,"recapitalization counted as expansion");
    ag::labor(n,f.b,1,f.law);
    ag::check(n.jobs(f.b,1,ag::textile)>0,"funded plant failed to rehire");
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

// Hold attraction and the origin population fixed so these cases can only
// differ in receiving room. Dependants spend the same allowance as workers.
inline void monthly_receiving_limit(){
    for(const auto& scenario:std::array<std::array<Q,2>,3>{{{10,8},{80,4},{160,0}}}){
        const auto [jobless,expected]=scenario;
        Fixture f;
        f.law.participation=50;
        f.law.migration[0]=true;
        f.seed(0,ag::seekers,800,true);
        f.seed(0,ag::dependents,800,true);
        f.seed(1,ag::seekers,jobless,false);
        f.seed(1,ag::dependents,jobless,false);
        // Keep births and deaths below one per resident group this month.
        // Otherwise the opening headcounts would not be the migration inputs.
        for(auto& r:f.n.states)for(auto& p:r.pop)if(p.id)p.standard=25;
        f.n.inland.capacity=160;
        auto& dst=f.n.states[1];
        dst.attraction=40;dst.vacant=100;
        auto& rights=f.law.rights[{1,"coastal","tide"}];
        rights.known=true;rights.score=80;rights.homeland=true;
        ag::check(f.n.jobless(f.b,1)==jobless,"incorrect destination unemployment fixture");
        ag::population_close(f.n,f.b,f.law);
        ag::check(!f.n.births&&!f.n.deaths,"receiving fixture has demographic turnover");
        ag::check(dst.incoming==expected&&f.n.migrated==expected&&
                  f.n.population(f.b,0)==1'600-expected&&f.n.population(f.b,1)==2*jobless+expected,
                  "month-end receiving limit did not respond to destination unemployment");
        for(const int site:{ag::seekers,ag::dependents})
            ag::check(f.count(1,site,"coastal","tide")==expected/2,
                      "receiving limit did not count accompanying dependants");
        f.verify();
    }
}
// Use the actual cash received by employed residents, not posted pay or
// income of workers outside the covered share of their group.
inline void public_service_inputs_are_local_to_each_service(){
    const auto run=[](bool education_supplies,bool medical_supplies){
        Fixture f;
        auto& r=f.n.states[0];
        for(int site:{ag::school,ag::hospital}){
            const auto id=f.seed(0,site,2,false);
            for(auto& p:r.pop)if(p.id==id)p.pay=32;
            f.b.hire(id,2,std::string(ag::regions[0])+":"+ag::names[site],
                     ag::occupation(site,0),30*32,{});
        }
        Q treasury=10'000;
        ag::Book book;
        ag::services(f.n,f.b,book,0,f.law,treasury);
        ag::check(f.n.jobs(f.b,0,ag::school)==2&&f.n.jobs(f.b,0,ag::hospital)==2&&
                  book.civil[ag::wood]&&book.civil[ag::tools]&&
                  book.civil[ag::food]&&book.civil[ag::clothes],
                  "public procurement fixture did not fund both service teams");
        book.needs.resize(r.pop.size());
        book.next_cost.resize(r.pop.size());
        Q delivered=0;
        for(int g=0;g<ag::goods;++g){
            const bool medical=g==ag::food||g==ag::clothes;
            auto& q=r.market[g];
            q.taken=(medical?medical_supplies:education_supplies)?q.buy:0;
            delivered+=q.taken*q.price;
        }
        ag::Observation today;
        ag::settle(f.n,f.b,book,0,f.law,treasury,today);
        ag::check(f.n.flow.procurement==delivered&&treasury==10'000-f.n.flow.civil-delivered,
                  "public procurement did not refund undelivered goods");
        return std::array<Q,2>{r.education,r.health};
    };
    ag::check(run(true,true)==std::array<Q,2>{160,480}&&
              run(false,false)==std::array<Q,2>{0,0},
              "public procurement control did not span full and zero delivery");
    const auto schools=run(true,false);
    const auto hospitals=run(false,true);
    ag::check(schools==std::array<Q,2>{160,0}&&hospitals==std::array<Q,2>{0,480},
              "school and hospital capacity responded to the other service's supplies");
}

inline void public_school_does_not_use_military_supplies(){
    const auto run=[](Q soldiers,bool full){
        Fixture f;
        auto& r=f.n.states[0];
        for(int site:{ag::school,ag::hospital,ag::barracks}){
            const Q workers=site==ag::barracks?soldiers:2;
            if(!workers)continue;
            const auto id=f.seed(0,site,workers,false);
            for(auto& p:r.pop)if(p.id==id)p.pay=32;
            f.b.hire(id,workers,std::string(ag::regions[0])+":"+ag::names[site],
                     ag::occupation(site,0),30*32,{});
        }
        Q treasury=100'000;
        ag::Book book;
        ag::services(f.n,f.b,book,0,f.law,treasury);
        ag::check(f.n.jobs(f.b,0,ag::school)==2&&f.n.jobs(f.b,0,ag::hospital)==2&&
                  book.military==soldiers,"military attribution fixture");
        book.needs.resize(r.pop.size());
        book.next_cost.resize(r.pop.size());
        Q delivered=0;
        for(int g=0;g<ag::goods;++g){
            auto& q=r.market[g];
            q.taken=(full||g==ag::tools||g==ag::clothes)?q.buy:0;
            delivered+=q.taken*q.price;
        }
        ag::Observation today;
        ag::settle(f.n,f.b,book,0,f.law,treasury,today);
        ag::check(f.n.flow.procurement==delivered&&
                  treasury==100'000-f.n.flow.civil-f.n.flow.army-delivered,
                  "military procurement debits or refunds disagreed with delivery");
        return r.education;
    };
    ag::check(run(0,true)==160&&run(80,true)==160,
              "fully supplied school capacity changed with barracks demand");
    ag::check(run(0,false)==80&&run(80,false)==80,
              "military tools increased education despite unchanged civilian supplies");
}

inline void public_office_uses_its_own_supplies(){
    const auto run=[](bool staffed,bool office_supplies,bool other_supplies){
        Fixture f;
        auto& r=f.n.states[0];
        for(int site:{ag::office,ag::hospital,ag::barracks}){
            if(site==ag::office&&!staffed)continue;
            const Q workers=site==ag::barracks?8:2;
            const auto id=f.seed(0,site,workers,false);
            for(auto& p:r.pop)if(p.id==id)p.pay=32;
            f.b.hire(id,workers,std::string(ag::regions[0])+":"+ag::names[site],
                     ag::occupation(site,0),30*32,{});
        }
        Q treasury=10'000;
        ag::Book book;
        ag::services(f.n,f.b,book,0,f.law,treasury);
        ag::check(f.n.jobs(f.b,0,ag::office)==(staffed?2:0)&&
                  book.civil[ag::wood]&&book.civil[ag::tools]&&book.civil[ag::steel]&&
                  book.civil[ag::food]&&book.civil[ag::clothes],
                  "office procurement fixture did not isolate the funded supplies");
        book.needs.resize(r.pop.size());
        book.next_cost.resize(r.pop.size());
        Q delivered=0;
        for(int g=0;g<ag::goods;++g){
            const bool office_good=g==ag::wood||g==ag::tools;
            auto& q=r.market[g];
            q.taken=(office_good?office_supplies:other_supplies)?q.buy:0;
            delivered+=q.taken*q.price;
        }
        ag::Observation today;
        ag::settle(f.n,f.b,book,0,f.law,treasury,today);
        ag::check(f.n.flow.procurement==delivered&&
                  treasury==10'000-f.n.flow.civil-f.n.flow.army-delivered,
                  "office procurement debits or refunds disagreed with delivered goods");
        return r.civil;
    };
    ag::check(run(true,true,true)==2&&run(true,false,false)==0&&run(false,true,true)==0,
              "office procurement controls did not span full, empty and unstaffed operation");
    const auto unrelated_only=run(true,false,true);
    const auto office_only=run(true,true,false);
    ag::check(unrelated_only==0&&office_only==2,
              "office operation depended on unrelated clinic or barracks supplies");
}

inline void poor_relief_reaches_actual_jobless(){
    const auto run=[](bool enabled,bool have_seekers,bool canceled_shift,Q cap=20,Q opening_cash=10'000){
        Fixture f;
        auto& r=f.n.states[0];
        const int site=canceled_shift?ag::construction:ag::farm;
        const auto workers=f.seed(0,site,10,false);
        const auto owners=f.seed(0,ag::owners,5,false);
        const auto seekers=have_seekers?f.seed(0,ag::seekers,8,false):0;
        f.b.hire(workers,canceled_shift?10:8,std::string(ag::regions[0])+":"+ag::names[site],
                 ag::occupation(site,0),30*32,{});
        f.law.welfare=enabled?2:0;
        r.relief=cap;
        Q treasury=opening_cash;
        ag::Book book;
        ag::services(f.n,f.b,book,0,f.law,treasury);
        const auto expected_jobless=(canceled_shift?10:2)+(have_seekers?8:0);
        ag::check(f.n.jobless(f.b,0)==expected_jobless,
                  "poor relief fixture did not create the expected jobless households");
        const auto receipt=[&](vic25::phaseb::Id id){
            if(id)for(const auto& cell:r.pop)if(cell.id==id){
                ag::check(cell.cash==50*f.b.slice(id).count+cell.income,
                          "poor relief missed household cash");
                return cell.income;
            }
            return Q{0};
        };
        const Q claim=enabled?std::min<Q>(cap,expected_jobless)*6:0;
        ag::check(treasury+f.n.flow.welfare==opening_cash&&
                  f.n.flow.welfare==std::min(claim,opening_cash)&&
                  f.n.flow.unfunded==claim-f.n.flow.welfare,
                  "poor relief ledger did not respect its cap or record the unfunded claim");
        return std::array<Q,4>{receipt(workers),receipt(seekers),receipt(owners),f.n.flow.welfare};
    };
    ag::check(run(false,true,false)==std::array<Q,4>{0,0,0,0},
              "poor relief paid while the law was not active");
    const auto mixed=run(true,true,false);
    const auto fallback=run(true,false,false);
    const auto released=run(true,false,true);
    ag::check(mixed==std::array<Q,4>{12,48,0,60}&&
              fallback==std::array<Q,4>{12,0,0,12}&&released==std::array<Q,4>{60,0,0,60},
              "poor relief ignored actual joblessness or paid property owners");
    ag::check(run(true,true,false,3)==std::array<Q,4>{3,15,0,18}&&
              run(true,true,false,20,13)==std::array<Q,4>{2,11,0,13}&&
              run(true,true,false,20,0)==std::array<Q,4>{0,0,0,0},
              "limited relief did not reach jobless families without losing cash");
}

inline void wage_support_after_payroll(){
    const auto support=[](int site,Q workers,Q paid,Q covered,bool enabled){
        Fixture f;
        auto& r=f.n.states[0];
        const auto id=f.seed(0,site,workers,false);
        for(auto& p:r.pop)if(p.id==id)p.pay=site==ag::construction?30:paid/workers;
        f.b.hire(id,workers,std::string(ag::regions[0])+":"+ag::names[site],
                 ag::occupation(site,0),30*(site==ag::construction?30:paid/workers),{});
        f.law.welfare=enabled?3:0;
        r.relief=covered;
        ag::Book book;
        if(site==ag::construction){
            f.n.firms[ag::industrial].active=true;
            f.n.investment={0,ag::mill,ag::industrial,0};
            f.n.pool=workers*44;
        } else {
            ag::wages(r,f.b,site,paid,f.law,f.n.flow);
        }
        Q treasury=10'000;
        ag::services(f.n,f.b,book,0,f.law,treasury);
        if(site==ag::construction)
            ag::check(book.builders==workers&&book.private_budget==workers*44,
                      "wage support fixture did not fund the construction shift");
        Q cash=0,income=0;
        for(const auto& p:r.pop)if(p.id==id){cash=p.cash;income=p.income;}
        const auto benefit=f.n.flow.welfare;
        ag::check(cash==50*workers+income&&income==paid+benefit&&treasury==10'000-benefit,
                  "wage support did not match the household receipt and treasury debit");
        return benefit;
    };
    ag::check(!support(ag::construction,10,300,10,false)&&!support(ag::farm,100,1'000,10,false),
              "wage support paid without the law");
    const auto build=support(ag::construction,10,300,10,true);
    const auto partial=support(ag::farm,100,1'000,10,true);
    ag::check(support(ag::farm,10,200,10,true)==50,"fully covered low-wage group missed its support");
    ag::check(!build&&partial==150,
              "wage support used pre-payroll income or counted uncovered workers' earnings");
}
inline void weekly_disposable_income_includes_direct_taxes(){
    auto run=[](Q poll, Q land,Q wage=1'000,Q opening_week=1'100){
        Fixture f;
        const auto rural=f.seed(0,ag::farm,100,false);
        const auto urban=f.seed(0,ag::mill,100,true);
        auto& r=f.n.states[0];
        r.collection=100;
        f.law.capitation=poll;
        f.law.land_tax=land;
        for(auto& p:r.pop)if(p.id){
            p.cash+=1'000;
            p.income=wage; // same settled net wage before these direct taxes
            p.week_income=opening_week;
        }
        const Q before=f.n.money();
        ag::Book book;
        ag::consume(f.n,f.b,book,0,f.law);
        const Q collected=f.n.flow.poll+f.n.flow.land;
        ag::check(f.n.flow.poll==(poll?200:0)&&f.n.flow.land==(land?100:0)&&
                  f.n.money()+collected==before,
                  "direct tax fixture did not collect the intended tax bases");
        ag::households_close(f.n,f.b,0,book.paid_direct_tax);
        ag::check(f.n.money()+collected==before,
                  "weekly household recording lost cash or changed government receipts");
        std::array<Q,2> delta{};
        for(const auto& p:r.pop)if(p.id==rural||p.id==urban)
            delta[p.id==urban?1:0]=p.week_income-opening_week;
        return delta;
    };
    const auto no_tax=run(0,0);
    const auto poll=run(1'000,0);
    const auto land=run(0,1'000);
    const auto prior_income=run(1'000,0,0,1'100);
    const auto savings_only=run(1'000,0,0,0);
    ag::check(no_tax==std::array<Q,2>{1'000,1'000}&&
              poll==std::array<Q,2>{900,900}&&land==std::array<Q,2>{900,1'000}&&
              prior_income==std::array<Q,2>{-100,-100}&&savings_only==std::array<Q,2>{-100,-100},
              "paid poll or land tax was absent from weekly disposable income");
}
// An actual direct-tax payment must remain in the weekly net balance
// even when it precedes that week's earnings.
inline void weekly_disposable_income_preserves_tax_before_earnings(){
    const auto run=[](bool tax_first){
        Fixture f;
        const auto id=f.seed(0,ag::farm,10,false);
        auto& r=f.n.states[0];
        auto& p=r.pop[ag::farm];
        ag::check(p.id==id,"weekly household fixture identity");
        r.collection=100;
        f.law.capitation=1'000;
        p.cash=10;
        p.standard=12;
        p.week_income=0;
        p.week_needs=p.week_next=140;
        p.week_spent=70;
        Q collected=0;
        for(int day:{0,6}){
            f.n.days=day;
            p.income=0;
            const bool tax_day=(day==0)==tax_first;
            ag::Book book;
            if(tax_day){
                const auto before=f.n.money();
                ag::consume(f.n,f.b,book,0,f.law);
                collected=f.n.flow.poll;
                ag::check(collected==10&&f.n.money()+collected==before&&
                    book.paid_direct_tax[ag::farm]==10,"actual direct-tax debit");
            }else{
                p.cash+=100;
                p.income=100;
            }
            // Identical weekly expenditure and current need; no saving.
            p.needs=140;
            const auto before=f.n.money();
            ag::households_close(f.n,f.b,0,book.paid_direct_tax);
            ag::check(f.n.money()==before,"weekly review changed money");
        }
        ag::check(collected==10&&p.cash==100&&p.week_income==0,
                  "weekly comparison changed actual cash, tax or reset");
        return p.standard;
    };
    const auto tax_first=run(true);
    const auto income_first=run(false);
    ag::check(tax_first==12&&income_first==12,
              "paid direct tax vanished when it preceded weekly income");
}
inline void negative_weekly_balance_survives_transfer_and_snapshot(){
    Fixture f;
    const auto id=f.seed(0,ag::farm,10,false);
    auto& p=f.n.states[0].pop[ag::farm];
    p.week_income=-101;
    const auto cash=f.n.money();
    f.n.validate(f.b,cash);
    const auto d=ag::identity(f.b,id);
    const auto pos=ag::relocate(f.n,f.b,f.law,0,ag::farm,1,ag::seekers,0,3,d);
    auto& other=f.n.states[1].pop[pos];
    ag::check(p.week_income==-71&&other.week_income==-30&&f.n.money()==cash,
              "negative weekly income was lost during a fractional transfer");
    f.n.validate(f.b,cash);
    // Exercise the real aggregate cohort binary save fields (existing v4 layout).
    std::ostringstream bytes;
    vic25::phasec::persistence_detail::BinaryWriter writer{bytes};
    writer(other);
    ag::Cohort decoded;
    std::istringstream input(bytes.str());
    vic25::phasec::persistence_detail::BinaryReader reader{input};
    reader(decoded);
    std::ostringstream second;
    vic25::phasec::persistence_detail::BinaryWriter writer2{second};
    writer2(decoded);
    ag::check(decoded.week_income==-30&&bytes.str()==second.str(),
              "signed weekly balance changed in native snapshot codec");
    ag::relocate(f.n,f.b,f.law,1,pos,0,ag::farm,0,3,d);
    ag::check(p.week_income==-101&&f.n.money()==cash&&f.b.population()==10,
              "negative weekly balance did not conserve on cohort merge");
    f.n.validate(f.b,cash);
}
} // namespace society_test

static void check_aggregate_society(){
    society_test::weekly_disposable_income_includes_direct_taxes();
    society_test::weekly_disposable_income_preserves_tax_before_earnings();
    society_test::negative_weekly_balance_survives_transfer_and_snapshot();
    society_test::vacancies();
    society_test::household_orders();
    society_test::cross_region_pay();
    society_test::restart();
    society_test::applications();
    society_test::subsistence_jobs();
    society_test::identities();
    society_test::schooling();
    society_test::migration();
    society_test::monthly_receiving_limit();
    society_test::wage_support_after_payroll();
    society_test::poor_relief_reaches_actual_jobless();
    society_test::public_service_inputs_are_local_to_each_service();
    society_test::public_school_does_not_use_military_supplies();
    society_test::public_office_uses_its_own_supplies();
}
