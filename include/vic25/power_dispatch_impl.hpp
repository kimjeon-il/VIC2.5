#pragma once
namespace vic25::phased {
// Buy only material already in this region. Reserving inputs at stage 3
// prevents a later order from spending the same inventory or cash twice.
inline void Stage::reserve_power(PowerBook& book,CrewUse& busy,const std::string& id,
        Quantity requested,Money wage,int day,int days,std::int64_t today,
        const std::set<std::string>& unpaid,bool procure) {
    must(3);
    const auto& r=d_.recipes.at(id);
    const auto& f=c_.facility(r.site);
    require(requested>0&&power_units(r)>0&&d_.operable(c_,r,f.owner,f.region),
            "invalid powered lot");
    const auto& grid=d_.grids.at(f.region);
    const auto& plant=c_.facility(grid.site);
    const auto& unit=generator(grid.technique);
    auto& bill=book[f.region];
    bill.region=f.region;
    bill.month=d_.opening_month;
    bill.day=today;
    const Quantity units=power_units(r);
    bill.requested=phaseb::add_checked(bill.requested,product(units,requested));
    bill.draws.push_back({id,requested,0});
    if(unpaid.contains(plant.owner)||unpaid.contains(f.owner))return;

    const auto fee=product(grid.rate,units);
    const Money cost=phaseb::add_checked(fee,product(wage,r.workers_per_batch));
    const auto labor=c_.phase_d_workforce(f.owner)-busy[f.owner];
    Quantity lots=std::min({requested,(grid.transfer_limit-bill.delivered)/units,
        c_.phase_d_cash_available(f.owner)/cost,labor/r.workers_per_batch,
        d_.qualified_crews(c_,r,f.owner,busy[f.owner])});
    const auto materials=recipe_input_totals(r);
    for(const auto& row:materials)
        lots=std::min(lots,c_.phase_d_material_available(f.owner,f.region,row.good)/row.per_unit);
    if(lots<=0)return;

    auto runs=std::min(grid.runs_for(phaseb::add_checked(bill.delivered,product(lots,units))),
        d_.generator_capacity(c_,grid,day,days,busy[plant.owner]-product(bill.runs,unit.crew)));
    const auto ticket="D-GRID:"+id;
    for(const auto& row:unit.materials) {
        const auto available=[&] {
            return c_.phase_d_material_available(plant.owner,f.region,row.good);
        };
        auto gap=product(runs-bill.runs,row.per_unit)-available();
        if(gap>0&&procure&&c_.has_market(f.region,row.good)) {
            const Money price=c_.market(f.region,row.good).price;
            std::set<std::string> sellers;
            for(const auto& [key,stock]:c_.physical_inventory())
                if(stock>0&&key.region_id==f.region&&key.good_id==row.good&&
                   key.holder_id!=plant.owner&&key.holder_id!=f.owner&&c_.has_actor(key.holder_id))
                    sellers.insert(key.holder_id);
            for(const auto& seller:sellers) {
                const auto qty=std::min({gap,c_.phase_d_cash_available(plant.owner)/price,
                    c_.phase_d_material_available(seller,f.region,row.good)});
                if(qty<=0)continue;
                c_.trade(seller,plant.owner,f.region,row.good,qty,price);
                gap-=qty;
                if(!gap)break;
            }
        }
        runs=std::min(runs,phaseb::add_checked(bill.runs,available()/row.per_unit));
    }
    lots=std::min(lots,(product(runs,grid.net())-bill.delivered)/units);
    if(lots<=0)return;
    bill.draws.back().batches=lots;
    bill.delivered=phaseb::add_checked(bill.delivered,product(lots,units));
    const auto extra=grid.runs_for(bill.delivered)-bill.runs;
    if(extra>0) {
        for(const auto& row:unit.materials)
            c_.phase_d_reserve_material(plant.owner,f.region,row.good,"D-GEN:"+grid.site,
                                        product(extra,row.per_unit));
        busy[plant.owner]=phaseb::add_checked(busy[plant.owner],product(extra,unit.crew));
        bill.runs+=extra;
    }
    for(const auto& row:materials)
        c_.phase_d_reserve_material(f.owner,f.region,row.good,ticket,product(lots,row.per_unit));
    c_.resources_.reserve_cash(f.owner,ticket,product(lots,fee),c_.cash(f.owner));
    busy[f.owner]=phaseb::add_checked(busy[f.owner],product(lots,r.workers_per_batch));
    bill.generated=product(bill.runs,unit.gross);
    bill.loss=product(bill.runs,grid.loss_per_run);
    bill.curtailed=bill.generated-bill.loss-bill.delivered;
    bill.paid=product(bill.delivered,grid.rate);
}

inline void Stage::dispatch_power(const PowerBook& book,int day,int days) {
    must(4);
    for(const auto& [region,bill]:book) {
        if(!bill.delivered)continue;
        const auto& grid=d_.grids.at(region);
        const auto& plant=c_.facility(grid.site);
        const auto& unit=generator(grid.technique);
        occupy_site(grid.site,bill.runs);
        occupy_labor(plant.owner,product(unit.crew,bill.runs));
        std::vector<std::pair<std::string,Quantity>> fuel;
        for(const auto& row:unit.materials) {
            const auto amount=product(bill.runs,row.per_unit);
            c_.phase_d_use_reserved_material(plant.owner,region,row.good,"D-GEN:"+grid.site,amount);
            fuel.emplace_back(row.good,amount);
        }
        c_.p1_observe_value_added("phase-d-power",region,fuel,{},bill.paid);
    }
    for(const auto& [region,bill]:book)
        for(const auto& draw:bill.draws) {
            if(!draw.batches)continue;
            const auto& r=d_.recipes.at(draw.recipe);
            const auto& f=c_.facility(r.site);
            for(const auto& row:recipe_input_totals(r))
                c_.resources_.release_goods({f.owner,region,row.good},"D-GRID:"+r.id,
                                            product(draw.batches,row.per_unit));
            powered_order_=&r;
            manufacture_daily(r.id,draw.batches,day,days);
            powered_order_=nullptr;
        }
}

inline void Stage::settle_power(const PowerBook& book) {
    must(5);
    for(const auto& [region,bill]:book) {
        const auto& plant=c_.facility(d_.grids.at(region).site);
        for(const auto& draw:bill.draws) {
            if(!draw.batches)continue;
            const auto& r=d_.recipes.at(draw.recipe);
            const auto& buyer=c_.facility(r.site).owner;
            const auto charge=product(d_.power_cost(r,region),draw.batches);
            c_.phase_d_release_cash(buyer,"D-GRID:"+r.id,charge);
            c_.pay(buyer,plant.owner,charge);
        }
        d_.deliveries.push_back(bill);
        d_.append(d_.opening_month,"daily-power-meter",region);
    }
}
} // namespace vic25::phased
