#pragma once
#include "vic25/aggregate_campaign.hpp"
#include <iostream>
static const aggregate::Nation& economy_of(const daily::World& w) {
    return w.engine().base().core().core().national_economy().value();
}
static void check_aggregate(){
    namespace ag=vic25::aggregate;
    check(ag::policy::private_allocation("laissez_faire")==75&&
          ag::policy::private_allocation("interventionism")==50&&
          ag::policy::private_allocation("traditionalism")==25,"law allocations");
    check(ag::price(20,20,10)==35&&ag::price(20,10,20)==5&&ag::price(20,0,0)==20&&
          ag::policy::throughput(100,0)==25&&ag::policy::throughput(95,40)==94,"price or shortage");
    auto world=aggregate::start();
    const auto& opening=world.engine().base().core().core();
    const auto cash=opening.cash("A")+opening.cash("SECTOR");
    const auto population=opening.people().population();
    std::string checkpoint;
    for(int d=1;d<=366;++d){
        world.advance_day();
        const auto& c=world.engine().base().core().core();
        const auto& n=economy_of(world);
        check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money(),"lost sector cash");
        check(c.people().population()==population+n.births-n.deaths,"lost population");
        check(c.physical_inventory().empty()&&c.facilities().empty(),"detailed path ran");
        check(c.p3_attitudes().size()==c.people().slices().size(),"POP political projection");
        ag::Q imports=0;
        for(int i=0;i<ag::goods;++i)imports+=n.market[i].imports*ag::partner_price(i);
        check(world.engine().trade_influence("B","A").bilateral_imports==imports,
              "unsettled foreign exposure");
        check(n.market[ag::power].imports==0&&n.market[ag::power].exports==0,"nonlocal electricity");
        if(d==1){
            check(n.states[0].health==0&&n.states[1].health>0&&n.states[0].education>0,
                  "public services need local staff and supplies");
            check(n.states[0].sites[ag::subsistence].levels==n.states[0].arable-n.states[0].used(),
                  "subsistence must only use free land");
        }
        if(d==47)checkpoint=daily::SnapshotCodec::encode(world);
        if(d==53){
            auto copy=daily::SnapshotCodec::decode(checkpoint);
            for(int i=0;i<6;++i)copy.advance_day();
            check(daily::SnapshotCodec::encode(copy)==daily::SnapshotCodec::encode(world),"aggregate replay");
        }
        if(d==1||d==30||d==62||d==90||d==180||d==366){
            for(int i=0;i<aggregate::companies;++i){
                const auto& f=n.firms[i];
                if(f.generation)std::cerr<<"  "<<aggregate::firm_names[i]<<" cash "<<f.cash
                    <<" profit "<<f.profit<<" debt "<<f.debt<<" dividend "<<f.dividend<<'\n';
            }
            std::cerr<<"national day "<<d<<" foreign "<<n.foreign<<" bank "<<n.liquidity<<" cash "<<c.cash("A")<<" debt "<<n.debt()<<" default "<<n.defaults
                     <<" output "<<n.value_added<<" private "<<n.completed<<" public "<<n.public_done
                     <<" firms "<<n.founded<<" failures "<<n.failed<<" tech "<<n.study
                     <<" unemployment "<<n.jobless(c.people(),0)+n.jobless(c.people(),1)
                     <<" trade "<<n.sea.used<<" freight "<<n.inland.used<<" pool "<<n.pool
                     <<" income "<<n.flow.receipts()<<" costs "<<n.flow.expenses()<<'\n';
        }
    }
    const auto& end=economy_of(world);
    {
        ag::Nation test;
        test.public_work={0,ag::mill,ag::state,0};
        test.firms[ag::state].active=true;
        ag::Q grant=5000;
        ag::finish(test,test.public_work,true,ag::work_required,grant);
        check(test.firms[ag::state].cash==4000&&grant==1000&&
              test.flow.construction_paid==4000&&test.states[0].sites[ag::mill].levels==1,
              "public plant needs funded operating capital");
    }
    check(end.firms[ag::industrial].generation&&end.debt()==world.engine().base().core().core().country_fiscal("A").total_debt(),
          "national debt mismatch");
    auto fixture=ag::start();
    fixture.advance_day();
    const auto& b=fixture.engine().base().core().core().people();
    {
        auto pensions=economy_of(fixture);
        pensions.flow={};
        pensions.flow.raised=100;
        ag::Q available=110;
        pensions.states[0].relief=2;pensions.states[1].relief=3;
        const auto first=pensions.states[0].pop[ag::dependents].cash;
        const auto second=pensions.states[1].pop[ag::dependents].cash;
        ag::pensions(pensions,b,available);
        check(available==100&&pensions.flow.welfare==10&&pensions.flow.unfunded==10&&
              pensions.states[0].pop[ag::dependents].cash-first==4&&
              pensions.states[1].pop[ag::dependents].cash-second==6,"loan-funded or uneven pensions");
        ag::Opening lean;lean.cash=0;
        auto pension=ag::start(lean);
        lean.welfare="no_social_security";
        auto control=ag::start(lean);
        pension.advance_day();control.advance_day();
        check(!economy_of(pension).flow.welfare&&economy_of(pension).flow.raised>0&&
              economy_of(pension).flow.raised==economy_of(control).flow.raised,
              "pension demand raised borrowing");
    }
    const auto route_test=[&](bool rail,bool closed,bool blockade){
        auto n=economy_of(fixture);
        for(auto& r:n.states)for(auto& q:r.market)q={};
        n.states[0].market[ag::ore].sell=500;
        n.states[0].market[ag::ore].price=10;
        n.states[1].market[ag::ore].buy=500;
        n.states[1].market[ag::ore].price=35;
        n.inland.cut=closed;
        n.states[0].rail=rail?2:0;
        ag::Rules rules;
        rules.blockade=blockade;
        ag::clear(n,rules,b);
        return n;
    };
    const auto road=route_test(false,false,true);
    const auto rail=route_test(true,false,true);
    const auto sea=route_test(false,true,false);
    const auto isolated=route_test(false,true,true);
    check(rail.inland.used>road.inland.used&&rail.inland.freight<road.inland.freight&&
          rail.states[1].access>road.states[1].access&&sea.sea.used>0&&
          !isolated.market[ag::ore].taken&&!isolated.sea.used,"capacity or blockade bypass");
    {
        ag::Opening rural;rural.taxation="land_based_taxation";rural.land="homesteading";
        rural.economic_system="laissez_faire";rural.welfare="no_social_security";
        auto contrasting=ag::start(rural);
        contrasting.advance_day();
        const auto& other=economy_of(contrasting);
        check(other.flow.land>0&&!other.flow.poll&&!other.flow.wages_tax&&!other.flow.welfare&&
              other.share==75&&other.firms[ag::estates].worker_pct==65,"policy or land-tax base");
        const auto before=daily::SnapshotCodec::encode(contrasting);
        phasegh::World::Plan bad;
        bad[9].push_back([](phasegh::Stage& s){s.phase_c().economic_order("HEAD","tariff",51);});
        bool rejected=false;
        try{contrasting.advance_day(bad);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected&&daily::SnapshotCodec::encode(contrasting)==before,"national day rollback");
    }
    ag::Opening failure;failure.failure=true;
    failure.scarcity=true;failure.blockade=true;failure.disconnected=true;
    auto shocked=ag::start(failure);
    for(int i=0;i<8;++i)shocked.advance_day();
    const auto& shock=economy_of(shocked);
    check(shock.failed>0&&!shock.firms[ag::consumer].active&&
          shock.jobless(shocked.engine().base().core().core().people(),1)>0&&
          shock.states[1].sites[ag::mill].efficiency<100,"industrial shock failed");
    ag::Nation borrower;
    borrower.liquidity=10000;borrower.foreign=30000;
    ag::Q treasury=0;
    ag::finance(borrower,treasury,{},27000);
    check(treasury==27000&&borrower.domestic==10000&&borrower.external==17000&&
          !borrower.defaulted&&!borrower.flow.receipts(),"credit funding or tax double count");
    borrower.days=29;borrower.flow={};treasury=0;
    ag::Rules blocked;blocked.blockade=true;
    ag::finance(borrower,treasury,blocked,0);
    check(borrower.defaulted&&borrower.crisis&&borrower.due>0&&borrower.flow.unfunded>0,
          "unserviceable national debt");
    check(end.defaults==0&&end.value_added>0&&end.days==366&&end.completed>end.public_done&&end.public_done&&end.births&&end.deaths&&
          end.mechanized&&end.prospecting&&end.states[0].survey>=100,"missing national activity");
    for(int d=367;d<=1096;++d){
        world.advance_day();
        const auto& c=world.engine().base().core().core();
        const auto& n=economy_of(world);
        check(c.cash("A")+c.cash("SECTOR")==cash&&c.cash("SECTOR")==n.money()&&
              c.people().population()==population+n.births-n.deaths,"long-run accounting");
        if(d==731||d==1096)
            std::cerr<<"national day "<<d<<" foreign "<<n.foreign<<" bank "<<n.liquidity
                     <<" cash "<<c.cash("A")<<" debt "<<n.debt()<<" default "<<n.defaults
                     <<" output "<<n.value_added<<" private "<<n.completed<<" public "<<n.public_done
                     <<" failures "<<n.failed<<" unemployment "<<n.jobless(c.people(),0)+n.jobless(c.people(),1)
                     <<" pool "<<n.pool<<" income "<<n.flow.receipts()<<" costs "<<n.flow.expenses()<<'\n';
    }
}
