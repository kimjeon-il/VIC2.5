#pragma once
#include "vic25/aggregate_campaign.hpp"
#include <iostream>
static const aggregate::Nation& economy_of(const daily::World& w) {
    return w.engine().base().core().core().national_economy().value();
}
static void check_aggregate(){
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
        if(d==47)checkpoint=daily::SnapshotCodec::encode(world);
        if(d==53){
            auto copy=daily::SnapshotCodec::decode(checkpoint);
            for(int i=0;i<6;++i)copy.advance_day();
            check(daily::SnapshotCodec::encode(copy)==daily::SnapshotCodec::encode(world),"aggregate replay");
        }
        if(d==1||d==30||d==62||d==90||d==180||d==366){
            std::cerr<<"national day "<<d<<" cash "<<c.cash("A")<<" debt "<<n.debt()<<" default "<<n.defaults
                     <<" output "<<n.value_added<<" private "<<n.completed<<" public "<<n.public_done
                     <<" firms "<<n.founded<<" failures "<<n.failed<<" tech "<<n.study
                     <<" unemployment "<<n.jobless(c.people(),0)+n.jobless(c.people(),1)
                     <<" imports "<<n.sea.used<<" freight "<<n.inland.used<<" pool "<<n.pool
                     <<" income "<<n.flow.receipts()<<" costs "<<n.flow.expenses()<<'\n';
        }
    }
    const auto& end=economy_of(world);
    check(end.days==366&&end.completed&&end.public_done&&end.births&&end.deaths,"missing national activity");
}
