#include "vic25/p0_daily.hpp"
#include "vic25/daily_snapshot.hpp"
#include <optional>
#include <stdexcept>
#include <string>
using namespace vic25;
static void verify(bool ok,const char* why) {
    if(!ok)throw std::runtime_error(why);
}
static phasegh::World commerce_fixture(bool future=false,int future_start=24001,
        bool fixed_quotes=false,bool producer=false,
        phasec::Money freight=2,phasec::Money cash=1000,
        bool costly_remote_payroll=false, const std::string& good="ore",
        bool domestic=false, bool separate_treasury=false,
        std::optional<phasec::Money> buyer_freight={}, bool independent=true) {
    phasegh::World gh(24000);
    auto& e=gh.seed_geography();
    e.seed_province(1,"SOURCE","A");
    e.seed_province(2,"PORT",domestic?"A":"B");
    e.seed_border(1,2);
    e.seed_unit(11,"A","A-admin");
    e.seed_unit(22,domestic?"A":"B","PORT-admin");
    e.seed_assignment(1,11);
    e.seed_assignment(2,22);
    auto& c=e.seed_core().seed_core();
    for(const auto& actor:{"A",separate_treasury?"TB":"B","SELLER","TRADER","CARRIER"})
        c.seed_actor(actor,std::string(actor)=="TRADER"?cash:0);
    c.seed_government("A","HEAD_A","PM_A",5,3);
    if(!domestic)c.seed_government("B","HEAD_B","PM_B",5,3);
    if(separate_treasury)c.seed_country_treasury("B","TB");
    c.seed_market("SOURCE",good,10,fixed_quotes?10:1,fixed_quotes?10:100,0);
    const phasec::Money port_ore=producer?9:30;
    c.seed_market("PORT",good,port_ore,fixed_quotes?port_ore:1,
                  fixed_quotes?port_ore:100,producer?0:8);
    c.seed_stock("SELLER","SOURCE",good,20);
    gh.seed_verified_geographic_link("test-rail-link",1,2,"rail");
    phasegh::TransportEdge edge;
    edge.id="documented-freight";edge.carrier="CARRIER";
    edge.from=1;edge.to=2;edge.mode="rail";
    edge.monthly_capacity=62;edge.freight_per_unit=freight;
    edge.transit_days=2;edge.evidence_id="fixture-rate-and-rail-document";
    edge.valid_from_month=future?future_start:23999;
    edge.valid_through_month=24012;
    if(independent)gh.seed_transport_edge(edge);
    if(buyer_freight) {
        edge.id="buyer-operated-freight";
        edge.carrier="TRADER";
        edge.freight_per_unit=*buyer_freight;
        gh.seed_transport_edge(edge);
    }
    // This cheaper synthetic/legacy link is *not* historical service proof.
    // The merchant must find the dated sourced rail alternative instead.
    phasegh::TransportEdge fictional;
    fictional.id="legacy-month-only";fictional.carrier="CARRIER";
    fictional.from=1;fictional.to=2;fictional.mode="legacy";
    fictional.monthly_capacity=100;fictional.freight_per_unit=0;
    fictional.transit_days=1;
    if(!separate_treasury&&!buyer_freight)gh.seed_transport_edge(fictional);
    if(producer) {
        auto& d=e.seed_core();
        c.seed_market("PORT","fuel",6,1,100,0);
        c.seed_market("PORT","tools",35,1,100,2);
        c.seed_stock("TRADER","PORT","fuel",2);
        c.seed_production_facility("WORKS","TRADER","PORT",31);
        phased::IndustryRecipe recipe;
        recipe.id="MAKE_TOOLS";recipe.site="WORKS";
        recipe.inputs={{"ore",1},{"fuel",2},{"ore",1}};
        recipe.outputs={{"tools",2}};
        recipe.workers_per_batch=recipe.capacity_per_batch=1;
        d.seed_recipe(recipe);
        auto& pop=c.seed_population();
        const auto h=pop.household_profile({"PORT","mixed","shared",1});
        const auto economy=pop.economic_profile({"PORT","worker","wage","employee",
                                               pop.default_education()});
        const auto dem=pop.demographic_profile({"PORT",23700,phaseb::Sex::female,
            "culture","faith","citizen","free",pop.default_health(),
            phaseb::Service::civilian});
        const auto worker=pop.seed_population(dem,economy,h,1);
        c.seed_actor("HH:"+std::to_string(h),0);
        pop.hire(worker,1,"TRADER","worker",93,phaseb::JobRequirements{});
        if(costly_remote_payroll) {
            const auto remote_h=pop.household_profile({"SOURCE","mixed","shared",1});
            const auto remote_economy=pop.economic_profile({"SOURCE","worker","wage",
                                                           "employee",pop.default_education()});
            const auto remote_dem=pop.demographic_profile({"SOURCE",23700,phaseb::Sex::female,
                "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
            const auto remote_worker=pop.seed_population(remote_dem,remote_economy,remote_h,1);
            c.seed_actor("HH:"+std::to_string(remote_h),0);
            pop.hire(remote_worker,1,"TRADER","worker",1240,phaseb::JobRequirements{});
        }
    }
    gh.validate();
    return gh;
}
static p0::Policies merchant_policy() {
    p0::Policies p;
    p.monthly_clothing_units_per_person=0;
    p.merchant_offices.push_back({"TRADER","PORT",8,0,50'000});
    return p;
}
static void merchant_discovers_seller_goods_and_path() {
    auto options=merchant_policy();
    p0::DailyGame game(daily::World::adopt(commerce_fixture(),6),options);
    verify(game.world().engine().commerce().routes.empty(),
           "merchant fixture must have no registered route");
    game.advance_day();
    const auto& c=game.world().engine().base().core().core();
    const auto& trades=game.world().engine().commerce();
    verify(trades.fills.size()==1 &&
           trades.fills.front().physical_path.size()==1 &&
           trades.fills.front().physical_path.front()=="documented-freight" &&
           trades.fills.front().route_id.starts_with("G:DISCOVERY:"),
           "merchant did not discover its own genuine service");
    verify(trades.fills.front().quantity==2 &&
           c.stock("SELLER","SOURCE","ore")==18 &&
           c.cash("TRADER")==976 &&
           c.cash("SELLER")==20 &&
           c.cash("CARRIER")==4,
           "merchant trade did not use physical assets, price or freight");
    const auto saved=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(saved),options);
    for(int i=0;i<2;++i){game.advance_day();replay.advance_day();}
    verify(daily::SnapshotCodec::encode(game.world())==
           daily::SnapshotCodec::encode(replay.world()),
           "merchant shipments did not survive deterministic save/replay");
    verify(game.world().engine().base().core().core().stock(
        "TRADER","PORT","ore")>=2,"real cargo never reached buyer");
}
static void gold_international_orders_do_not_settle(bool standing) {
    for(const bool domestic:{true,false}) {
        auto fixture=commerce_fixture(false,24001,false,false,2,1000,
                                      false,"gold",domestic);
        if(standing)fixture.seed_route(
            {"standing-gold","SELLER","TRADER","gold",1,2,31,1,0});
        p0::DailyGame game(daily::World::adopt(std::move(fixture),6),
                           standing?p0::Policies{}:merchant_policy());
        game.advance_day();
        const auto& gh=game.world().engine();
        const auto& c=gh.base().core().core();
        const auto& fills=gh.commerce().fills;
        if(domestic) {
            verify(fills.size()==1 && c.stock("SELLER","SOURCE","gold")<20,
                   "domestic gold commerce must still dispatch physical goods");
        } else {
            verify(fills.empty() && gh.commerce().daily_shipments.empty() &&
                   c.stock("SELLER","SOURCE","gold")==20 &&
                   c.cash("TRADER")==1000 && c.cash("SELLER")==0 &&
                   c.cash("CARRIER")==0,standing?
                   "standing order settled international gold trade":
                   "merchant discovery settled international gold trade");
        }
    }
}
static void enacted_import_tariff_uses_vanilla_ceiling() {
    using namespace phasec;
    for(const auto* law:{"law_mercantilism","law_protectionism",
                        "law_canton_system","law_sakoku"}) {
        auto gh=commerce_fixture();
        auto& core=gh.seed_geography().seed_core().seed_core();
        core.seed_p1_constitution("B",{P1GovernancePrinciple::monarchy,
            P1PowerDistribution::autocracy,P1LegislatureKind::none,
            "test:tariff constitution"});
        core.p2_seed_base({"B-TRADE","B","trade_policy","national",law,
                           "test:enacted trade law"});
        p0::DailyGame game(daily::World::adopt(std::move(gh),6),
                           merchant_policy());
        const auto apply=[&](std::int64_t ppm) {
            phasegh::World::Plan plan;
            plan[0].push_back([ppm](phasegh::Stage& stage) {
                stage.adopt_tariff_daily("B-IMPORT-DUTY","B","ore",ppm,"PM_B");
            });
            game.advance_day(plan);
        };
        const auto saved=daily::SnapshotCodec::encode(game.world());
        bool rejected=false;
        try {apply(510'000);}
        catch(const std::exception& e) {
            rejected=std::string(e.what()).find(
                "P2 current tariff law forbids excessive import duties")!=std::string::npos;
        }
        if(!rejected||daily::SnapshotCodec::encode(game.world())!=saved)
            throw std::runtime_error(std::string(law)+
                " accepted a tariff above the 50 percent ceiling or changed the save");
        apply(500'000);
        const auto& engine=game.world().engine();
        verify(engine.diplomacy().tariffs.at({"B","ore"}).ppm==500'000 &&
               engine.commerce().customs.size()==1 &&
               engine.commerce().customs.front().paid==10 &&
               engine.base().core().core().cash("B")==10,
               "lawful maximum duty did not reach the importer treasury");
    }
}
static void standing_import_pays_bound_treasury() {
    using namespace phasec;
    auto gh=commerce_fixture(false,24001,true,false,2,1000,
                             false,"ore",false,true);
    auto& core=gh.seed_geography().seed_core().seed_core();
    core.seed_p1_constitution("B",{P1GovernancePrinciple::monarchy,
        P1PowerDistribution::autocracy,P1LegislatureKind::none,
        "test:tariff constitution"});
    core.p2_seed_base({"B-TRADE","B","trade_policy","national","law_protectionism",
                       "test:enacted trade law"});
    gh.seed_route({"standing-ore","SELLER","TRADER","ore",1,2,31,1,0});
    p0::DailyGame game(daily::World::adopt(std::move(gh),6),p0::Policies{});
    phasegh::World::Plan plan;
    plan[0].push_back([](phasegh::Stage& stage) {
        stage.adopt_tariff_daily("B-IMPORT-DUTY","B","ore",500'000,"PM_B");
    });
    game.advance_day(plan);
    const auto& engine=game.world().engine();
    const auto& c=engine.base().core().core();
    const auto& trade=engine.commerce();
    if(trade.fills.size()!=1 || trade.customs.size()!=1 ||
       c.cash("TRADER")!=983 || c.cash("SELLER")!=10 ||
       c.cash("CARRIER")!=2 || c.cash("TB")!=5)
        throw std::runtime_error("standing import settlement: fills="+
            std::to_string(trade.fills.size())+", receipts="+
            std::to_string(trade.customs.size())+", buyer="+
            std::to_string(c.cash("TRADER"))+", seller="+
            std::to_string(c.cash("SELLER"))+", carrier="+
            std::to_string(c.cash("CARRIER"))+", treasury="+
            std::to_string(c.cash("TB")));
    verify(trade.fills.front().physical_path==
               std::vector<std::string>{"documented-freight"},
           "standing import did not use the documented rail route");
    const auto& duty=trade.customs.front();
    verify(duty.importer=="B" && duty.treasury=="TB" && duty.good=="ore" &&
           duty.taxable_value==10 && duty.assessed==5 && duty.paid==5 &&
           duty.cleared_quantity==1,
           "standing import receipt has wrong importer, treasury, or amounts");
}
static void buy_without_unsupported_origin_freight(
        bool standing, bool independent, phasec::Money buyer_freight) {
    auto gh=commerce_fixture(false,24001,true,false,2,1000,
                             false,"ore",false,false,buyer_freight,independent);
    if(standing)gh.seed_route({"standing-ore","SELLER","TRADER","ore",1,2,31,1,0});
    p0::DailyGame game(daily::World::adopt(std::move(gh),6),
                       standing?p0::Policies{}:merchant_policy());
    game.advance_day();
    const auto& engine=game.world().engine();
    const auto& trade=engine.commerce();
    const auto& c=engine.base().core().core();
    if(!independent&&buyer_freight>0) {
        verify(trade.fills.empty() && trade.daily_shipments.empty() &&
               c.stock("SELLER","SOURCE","ore")==20 &&
               c.cash("TRADER")==1000 && c.cash("SELLER")==0 &&
               c.cash("CARRIER")==0,
               "unsupported first hop must not reserve stock or spend cash");
        return;
    }
    const bool external=buyer_freight>0;
    const auto quantity=standing?1:2;
    const auto charge=external?2*quantity:0;
    verify(trade.fills.size()==1 && trade.daily_shipments.size()==1,
           standing?"standing order missed eligible freight":
                    "merchant discovery missed eligible freight");
    const auto& fill=trade.fills.front();
    verify(fill.physical_path==std::vector<std::string>{
               external?"documented-freight":"buyer-operated-freight"} &&
           fill.quantity==quantity && c.stock("SELLER","SOURCE","ore")==20-quantity &&
           c.cash("TRADER")==1000-10*quantity-charge &&
           c.cash("SELLER")==10*quantity && c.cash("CARRIER")==charge,
           "route or first-hop settlement is wrong");
}
static void two_leg_freight_uses_payable_cash(
        bool standing,bool self_haul,phasec::Money cash,bool dispatch_expected) {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    for(const auto& [id,region,country]:
        std::vector<std::tuple<phaseb::Id,std::string,std::string>>{
            {1,"SOURCE","A"},{2,"HUB","A"},{3,"PORT","B"}}) {
        geo.seed_province(id,region,country);
        geo.seed_unit(id,country,"DISTRICT-"+region);
        geo.seed_assignment(id,id);
    }
    geo.seed_border(1,2);geo.seed_border(2,3);
    auto& seed=geo.seed_core().seed_core();
    for(const std::string actor:{"A","B","SELLER","TRADER","FIRST","SECOND"})
        seed.seed_actor(actor,actor=="TRADER"?cash:0);
    seed.seed_government("A","HEAD_A","PM_A",5,3);
    seed.seed_government("B","HEAD_B","PM_B",5,3);
    seed.seed_market("SOURCE","ore",10,10,10,0);
    seed.seed_market("PORT","ore",30,30,30,1);
    seed.seed_stock("SELLER","SOURCE","ore",1);
    gh.seed_verified_geographic_link("source-hub",1,2,"rail");
    gh.seed_verified_geographic_link("hub-port",2,3,"rail");
    gh.seed_transport_edge({"FIRST","FIRST",1,2,31,2,0,true,1,"rail",
                            "fixture:dated-service",24000,24001});
    gh.seed_transport_edge({"SECOND",self_haul?"TRADER":"SECOND",2,3,31,7,0,
                            true,1,"rail","fixture:dated-service",24000,24001});
    if(standing)gh.seed_route({"standing-ore","SELLER","TRADER","ore",1,3,31,1,0});
    const auto policies=standing?p0::Policies{}:merchant_policy();
    p0::DailyGame game(daily::World::adopt(std::move(gh),57),policies);
    const auto& engine=game.world().engine();
    const auto& t=engine.commerce();
    const auto& c=engine.base().core().core();
    game.advance_day();
    if(!dispatch_expected) {
        verify(t.fills.empty() && t.daily_shipments.empty() && c.cash("TRADER")==cash &&
               c.stock("SELLER","SOURCE","ore")==1,
               "an unaffordable paid second leg dispatched");
        return;
    }
    verify(t.fills.size()==1 && t.daily_shipments.size()==1 &&
           t.fills.front().physical_path==std::vector<std::string>{"FIRST","SECOND"} &&
           c.cash("TRADER")==cash-12 && c.cash("SELLER")==10 &&
           c.cash("FIRST")==2 && c.cash("SECOND")==0,
           standing?"standing route did not dispatch with enough payable cash":
                    "merchant did not dispatch with enough payable cash");
    const auto snapshot=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(snapshot),policies);
    for(int i=0;i<2;++i){game.advance_day();replay.advance_day();}
    verify(t.fills.size()==1 && t.daily_shipments.empty() &&
           c.stock("TRADER","PORT","ore")==1 &&
           c.cash("TRADER")==cash-12-(self_haul?0:7) &&
           c.cash("SECOND")== (self_haul?0:7) &&
           daily::SnapshotCodec::encode(game.world())==
               daily::SnapshotCodec::encode(replay.world()),
           "hub arrival, cash conservation or replay was wrong");
}
static void expired_hub_leg_considers_payable_replacement(
        bool self_service,bool external_service,phasec::Money cash,
        const char* expected_service) {
    phasegh::World gh(24000);
    auto& geo=gh.seed_geography();
    for(const auto& [id,region,country]:
        std::vector<std::tuple<phaseb::Id,std::string,std::string>>{
            {1,"SOURCE","A"},{2,"HUB","A"},{3,"PORT","B"}}) {
        geo.seed_province(id,region,country);
        geo.seed_unit(id,country,"DISTRICT-"+region);
        geo.seed_assignment(id,id);
    }
    geo.seed_border(1,2);geo.seed_border(2,3);
    auto& seed=geo.seed_core().seed_core();
    for(const std::string actor:{"A","B","SELLER","TRADER","FIRST","SECOND"})
        seed.seed_actor(actor,actor=="TRADER"?cash:0);
    seed.seed_government("A","HEAD_A","PM_A",5,3);
    seed.seed_government("B","HEAD_B","PM_B",5,3);
    seed.seed_market("SOURCE","ore",10,10,10,0);
    seed.seed_market("PORT","ore",30,30,30,1);
    seed.seed_stock("SELLER","SOURCE","ore",1);
    gh.seed_verified_geographic_link("source-hub",1,2,"rail");
    gh.seed_verified_geographic_link("hub-port",2,3,"rail");
    gh.seed_transport_edge({"FIRST","FIRST",1,2,31,2,0,true,31,"rail",
                            "fixture:origin-service",24000,24000});
    gh.seed_transport_edge({"OLD","SECOND",2,3,31,1,0,true,1,"rail",
                            "fixture:expiring-service",24000,24000});
    if(self_service)
        gh.seed_transport_edge({"SELF","TRADER",2,3,31,7,0,true,1,"rail",
                                "fixture:self-operated-service",24001,24001});
    if(external_service)
        gh.seed_transport_edge({"EXTERNAL","SECOND",2,3,31,4,0,true,1,"rail",
                                "fixture:external-service",24001,24001});
    gh.seed_route({"standing-ore","SELLER","TRADER","ore",1,3,31,1,0});
    p0::DailyGame game(daily::World::adopt(std::move(gh),61),{});
    const auto& engine=game.world().engine();
    const auto& t=engine.commerce();
    const auto& c=engine.base().core().core();
    game.advance_day();
    verify(t.fills.size()==1 && t.daily_shipments.size()==1 &&
           t.fills.front().physical_path==std::vector<std::string>{"FIRST","OLD"} &&
           c.cash("TRADER")==cash-12 && c.cash("FIRST")==2 && c.cash("SELLER")==10,
           "original paid route did not depart before the hub service expires");
    const auto id=t.fills.front().execution_id;
    while(game.world().date()<daily::Date{2000,2,1})game.advance_day();
    p0::DailyGame replay(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),{});
    game.advance_day();replay.advance_day();
    if(expected_service) {
        const auto& cargo=t.daily_shipments.at(id);
        verify(!cargo.at_hub && cargo.path_edges==
                   std::vector<std::string>{"FIRST",expected_service},
               "stranded cargo did not choose its payable replacement service");
    }
    game.advance_day();replay.advance_day();
    if(expected_service) {
        const phasec::Money charge=std::string(expected_service)=="EXTERNAL"?4:0;
        verify(t.daily_shipments.empty() && c.stock("TRADER","PORT","ore")==1 &&
               c.cash("TRADER")==cash-12-charge && c.cash("SECOND")==charge,
               "replacement must deliver and settle only the actual cash fare");
    } else {
        verify(t.daily_shipments.at(id).at_hub &&
               c.stock("TRANSIT:HUB:"+id,"HUB","ore")==1 &&
               c.stock("TRADER","PORT","ore")==0 &&
               c.cash("TRADER")==cash-12 && c.cash("SECOND")==0,
               "unaffordable replacement must preserve cash and the real hub lot");
    }
    verify(daily::SnapshotCodec::encode(game.world())==
               daily::SnapshotCodec::encode(replay.world()),
           "replacement choice and settlement must replay");
}
static void no_historical_service_no_trade() {
    p0::DailyGame game(daily::World::adopt(commerce_fixture(true),5),
                       merchant_policy());
    game.advance_day();
    verify(game.world().engine().commerce().fills.empty() &&
           game.world().engine().base().core().core().stock(
               "SELLER","SOURCE","ore")==20,
           "future railway service traded before its documented start");
}
static void producer_imports_for_final_sales_not_ore_resale(
        bool future,phasec::Money freight,phasec::Money cash,bool should_trade,
        bool costly_remote_payroll=false) {
    p0::Policies options;
    options.daily_food_units_per_person=0;
    options.monthly_clothing_units_per_person=0;
    options.allow_endogenous_investment_credit=false;
    options.allow_collateralized_enterprise_credit=false;
    p0::DailyGame game(daily::World::adopt(
        commerce_fixture(future,24001,false,true,freight,cash,costly_remote_payroll),
        6),options);
    game.advance_day();
    auto core=[&]() -> const phasec::IntegratedWorld& {
        return game.world().engine().base().core().core();
    };
    auto fills=[&]() -> const std::vector<phasegh::TradeFill>& {
        return game.world().engine().commerce().fills;
    };
    verify(fills().size()==(should_trade?1u:0u),
           "production need did not discover only an affordable profitable dated input shipment");
    verify(core().stock("TRADER","PORT","ore")==0 &&
           core().stock("TRADER","PORT","tools")==0,
           "discovery teleported inputs or manufactured before arrival");
    if(!should_trade) {
        verify(core().stock("SELLER","SOURCE","ore")==20 &&
               core().cash("SELLER")==0 && core().cash("CARRIER")==0,
               "rejected shipment changed actual stock or paid a seller");
        return;
    }
    verify(fills().front().quantity==2 &&
           fills().front().physical_path==std::vector<std::string>{"documented-freight"} &&
           fills().front().route_id.starts_with("G:DISCOVERY:") &&
           core().cash("SELLER")==20 && core().cash("CARRIER")==4 &&
           core().stock("SELLER","SOURCE","ore")==18,
           "production discovery bypassed actual G fulfillment or payment");
    const auto snapshot=daily::SnapshotCodec::encode(game.world());
    p0::DailyGame replay(daily::SnapshotCodec::decode(snapshot),options);
    game.advance_day();
    replay.advance_day();
    verify(fills().size()==1 && core().stock("TRADER","PORT","ore")==0 &&
           core().stock("TRADER","PORT","tools")==0,
           "in-flight input was duplicated or used before arrival");
    game.advance_day();
    replay.advance_day();
    verify(daily::SnapshotCodec::encode(game.world())==
           daily::SnapshotCodec::encode(replay.world()),
           "in-transit input roll-forward diverged after loading");
    verify(fills().size()==1 && core().stock("TRADER","PORT","ore")==0 &&
           core().stock("TRADER","PORT","tools")==2,
           "factory did not consume physically arrived ore in ordinary production");
}
static void earned_wage_arrears_take_priority_over_input_imports() {
    p0::Policies quiet;
    quiet.daily_food_units_per_person=0;
    quiet.monthly_clothing_units_per_person=0;
    quiet.allow_endogenous_investment_credit=false;
    quiet.allow_collateralized_enterprise_credit=false;
    quiet.allow_endogenous_input_procurement=false;
    p0::DailyGame earlier(daily::World::adopt(
        commerce_fixture(false,24001,false,true),6),quiet);
    phasegh::World::Plan additional;
    additional[5].push_back([today=earlier.world().day_index()](phasegh::Stage& stage) {
        auto& c=stage.phase_c();
        const auto worker=c.people().jobs().begin()->first;
        const auto h=c.people().slice(worker).key.household;
        c.phase_time_accrue_contract_wage(
            "earned-previous-day","TRADER","HH:"+std::to_string(h),"B","",40,today);
    });
    earlier.advance_day(additional);
    verify(earlier.world().engine().base().core().core()
               .outstanding_worker_wages("TRADER")==40,
           "wage-priority fixture did not accrue a real prior-day claim");
    quiet.allow_endogenous_input_procurement=true;
    p0::DailyGame later(earlier.world(),quiet);
    later.advance_day();
    const auto& c=later.world().engine().base().core().core();
    verify(later.world().engine().commerce().fills.empty() &&
           c.outstanding_worker_wages("TRADER")==0 &&
           c.stock("SELLER","SOURCE","ore")==20,
           "import bypassed an outstanding earned wage claim");
}
static void bank_credit_uses_actual_profit_and_balance_sheet() {
    phasec::IntegratedWorld c(24000);
    c.seed_actor("FIRM",50);
    c.seed_actor("BUYER",950);
    c.seed_region("R","A");
    c.seed_market("R","ore",10,1,100,0);
    c.seed_stock("FIRM","R","ore",20);
    c.seed_annual_bank_interest_ppm(100'000);
    const phasec::IntegratedWorld::BankCreditRule rule{};
    verify(!c.assess_investment_credit("FIRM",rule).eligible,
           "a firm with no actual sales received an unsecured AI loan");
    phasec::IntegratedWorld::Plan first;
    first[7].push_back([](phasec::IntegratedWorld& live) {
        live.trade("FIRM","BUYER","R","ore",5,10);
    });
    c.advance(first);
    const auto offer=c.assess_investment_credit("FIRM",rule);
    verify(offer.eligible&&offer.firm_available==25,
           "bank did not evaluate real recorded sales and risk limits");
    phasec::IntegratedWorld::Plan second;
    second[1].push_back([rule](phasec::IntegratedWorld& live) {
        verify(live.lend_investment_credit("FIRM",50,rule)==25,
               "unsecured borrowing bypassed the bank's actual credit ceiling");
        verify(live.lend_investment_credit("FIRM",50,rule)==0,
               "legacy monthly clearing bypassed its one Stage1 draw allowance");
    });
    second[8].push_back([](phasec::IntegratedWorld& live) {
        live.repay("FIRM",10);
    });
    c.advance(second);
    verify(c.outstanding_loan("FIRM")==15 &&
           c.financial().balance("BANK:loan")==15 &&
           c.cash("FIRM")==115,
           "bank loan and repayment did not reconcile real deposits");
    c.validate();
}

static void bank_investment_credit_has_one_per_firm_daily_draw_allowance() {
    using Core=phasec::IntegratedWorld;
    phasegh::World opening(24000);
    auto& geo=opening.seed_geography();
    geo.seed_unit(1,"A","Credit district");
    geo.seed_province(1,"R","A");geo.seed_assignment(1,1);
    auto& c=geo.seed_core().seed_core();
    c.seed_actor("FIRM",50);c.seed_actor("PEER",50);c.seed_actor("BUYER",900);
    c.seed_market("R","ore",10,1,100,0);
    c.seed_stock("FIRM","R","ore",20);c.seed_stock("PEER","R","ore",20);
    c.seed_annual_bank_interest_ppm(100'000);
    auto world=daily::World::adopt(std::move(opening),23);
    phasegh::World::Plan receipts;
    receipts[7].push_back([](phasegh::Stage& stage) {
        auto& live=stage.phase_c();
        live.trade("FIRM","BUYER","R","ore",5,10);
        live.trade("PEER","BUYER","R","ore",5,10);
    });
    world.advance_day(receipts);
    phasegh::World::Plan fragmented;
    fragmented[1].push_back([](phasegh::Stage& stage) {
        auto& live=stage.phase_c();
        const Core::BankCreditRule rule{};
        verify(live.lend_investment_credit("FIRM",0,rule)==0&&
               live.lend_investment_credit("FIRM",10,rule)==10&&
               live.assess_investment_credit("FIRM",rule).firm_available==15,
               "first actual daily investment draw did not reduce its remaining quote");
        auto stricter=rule;
        stricter.max_daily_draw_to_revenue_ppm=200'000;
        verify(live.lend_investment_credit("FIRM",50,stricter)==0,
               "a stricter rule did not reduce remaining daily headroom");
    });
    fragmented[1].push_back([](phasegh::Stage& stage) {
        auto& live=stage.phase_c();
        const Core::BankCreditRule rule{};
        auto looser=rule;
        looser.max_daily_draw_to_revenue_ppm=1'000'000;
        verify(live.lend_investment_credit("FIRM",50,looser)==15&&
               live.lend_investment_credit("FIRM",50,looser)==0&&
               live.lend_investment_credit("PEER",50,rule)==25,
               "separate requests bypassed the daily limit or shared it across firms");
    });
    const auto before=daily::SnapshotCodec::encode(world);
    auto discarded=fragmented;
    discarded[11].push_back([](phasegh::Stage&) {
        throw std::runtime_error("discard requested after actual bank draws");
    });
    bool rejected=false;
    try {world.advance_day(discarded);}
    catch(const std::runtime_error& e) {
        rejected=std::string_view(e.what())=="discard requested after actual bank draws";
        if(!rejected)throw;
    }
    verify(rejected&&daily::SnapshotCodec::encode(world)==before,
           "aborted day leaked actual credit or its daily allowance");
    world.advance_day(fragmented);
    const auto& first=world.engine().base().core().core();
    verify(first.outstanding_loan("FIRM")==25&&first.outstanding_loan("PEER")==25&&
           first.financial().balance("BANK:loan")==50&&
           first.cash("FIRM")==125&&first.cash("PEER")==125,
           "same-day credit allowance did not reconcile bank and firm balances");
    auto restored=daily::SnapshotCodec::decode(daily::SnapshotCodec::encode(world));
    phasegh::World::Plan next;
    next[1].push_back([](phasegh::Stage& stage) {
        auto& live=stage.phase_c();
        const Core::BankCreditRule rule{};
        verify(live.lend_investment_credit("FIRM",50,rule)==25&&
               live.lend_investment_credit("FIRM",1,rule)==0,
               "new date did not restore allowance or preserve total debt cap");
    });
    world.advance_day(next);restored.advance_day(next);
    const auto& final=world.engine().base().core().core();
    verify(final.outstanding_loan("FIRM")==50&&final.outstanding_loan("PEER")==25&&
           final.financial().balance("BANK:loan")==75&&
           final.financial().balance("BANK:deposit")==-1075&&
           final.cash("FIRM")==150&&final.cash("PEER")==125&&
           daily::SnapshotCodec::encode(world)==daily::SnapshotCodec::encode(restored),
           "next-date loan totals or save/replay lost daily draw isolation");
}

static void factory_freight_wages_and_fifty_day_replay(bool route_available) {
    auto gh=commerce_fixture(!route_available,24012,true);
    auto& d=gh.seed_geography().seed_core();
    auto& c=d.seed_core();
    c.seed_actor("FACTORY",10000);
    // Fixed quotes isolate physical and financial accounting from repricing.
    c.seed_market("PORT","food",25,25,25,0);
    c.seed_production_facility("MILL","FACTORY","PORT",62);
    phased::IndustryRecipe recipe;
    recipe.id="MILL_RECIPE";recipe.site="MILL";
    recipe.inputs={{"ore",1}};recipe.outputs={{"food",3}};
    recipe.workers_per_batch=1;recipe.capacity_per_batch=1;
    d.seed_recipe(recipe);
    auto& pop=c.seed_population();
    const auto h=pop.household_profile({"PORT","mixed","shared",1});
    const auto e=pop.economic_profile({"PORT","worker","wage","employee",
                                       pop.default_education()});
    const auto dem=pop.demographic_profile({"PORT",23700,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto worker=pop.seed_population(dem,e,h,1);
    const auto wallet="HH:"+std::to_string(h);
    c.seed_actor(wallet,0);
    pop.hire(worker,1,"FACTORY","worker",930,phaseb::JobRequirements{});
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    policy.allow_endogenous_investment_credit=false;
    policy.allow_collateralized_enterprise_credit=false;
    p0::DailyGame game(daily::World::adopt(std::move(gh),6),policy);
    const auto cash_total=[&](const auto& live) {
        return live.cash("A")+live.cash("B")+live.cash("SELLER")+
               live.cash("TRADER")+live.cash("CARRIER")+live.cash("FACTORY")+
               live.cash(wallet);
    };
    const auto& opening=game.world().engine().base().core().core();
    const auto initial_cash=cash_total(opening);
    std::optional<p0::DailyGame> replay;
    for(int tick=1;tick<=50;++tick) {
        game.advance_day();
        const auto& engine=game.world().engine();
        const auto& core=engine.base().core().core();
        const auto& commerce=engine.commerce();
        Quantity batches=0,ore=0,food=0;
        for(const auto& run:engine.base().core().state().actual_production_runs)
            if(run.recipe==recipe.id)batches+=run.batches;
        for(const auto& [key,qty]:core.physical_inventory()) {
            if(key.good_id=="ore")ore+=qty; // includes physical C transit once
            if(key.good_id=="food")food+=qty;
        }
        const auto food_sales=core.firm_finance("FACTORY").receipts;
        verify(food_sales%25==0 && food+food_sales/25==3*batches,
               "factory food stock or real customer purchases did not reconcile");
        verify(cash_total(core)==initial_cash,"closed scenario created or lost deposits");
        verify(ore+batches==20,"ore stock including transit did not reconcile with production");
        if(tick<=2)
            verify(batches==0 && food_sales==0,"factory consumed ore before dated arrival");
        if(tick==1 && route_available) {
            verify(commerce.routes.empty()&&commerce.fills.size()==1&&
                   commerce.fills.front().route_id.starts_with("G:DISCOVERY:")&&
                   commerce.fills.front().physical_path==std::vector<std::string>{"documented-freight"}&&
                   commerce.fills.front().quantity==2&&commerce.daily_shipments.size()==1&&
                   commerce.daily_shipments.begin()->second.buyer=="FACTORY"&&
                   core.cash("SELLER")==20&&core.cash("CARRIER")==4&&core.cash(wallet)>0,
                   "autonomous factory did not actually dispatch and pay for freight and labor");
            const auto saved=daily::SnapshotCodec::encode(game.world());
            replay.emplace(daily::SnapshotCodec::decode(saved),policy);
            verify(daily::SnapshotCodec::encode(replay->world())==saved,
                   "in-transit freight checkpoint changed when restored");
        } else if(replay) {
            replay->advance_day();
            verify(daily::SnapshotCodec::encode(replay->world())==
                   daily::SnapshotCodec::encode(game.world()),
                   "factory freight/payroll/consumption replay diverged");
        }
        if(tick==3 && route_available)
            verify(batches>0&&food_sales>0,
                   "arrived ore did not turn into goods bought by the paid household");
        if(!route_available)
            verify(commerce.fills.empty()&&batches==0&&food_sales==0&&
                   core.stock("SELLER","SOURCE","ore")==20,
                   "factory produced or moved ore without an active documented service");
    }
}

// Unlike the grain tariff demonstration, this closed control has a paid
// return flow. Each workshop buys the other's input and sells its own
// workers food. No external household income, bank draws or cash top-ups.
static void reciprocal_staples_recycle_working_capital(bool reverse_service) {
    constexpr phasec::Money input_price=4;
    constexpr phasec::Money firm_opening_cash=12;
    constexpr phasec::Money household_opening_cash=4;
    phasegh::World opening(24000);
    auto& geo=opening.seed_geography();
    geo.seed_province(1,"FIELD","A");
    geo.seed_province(2,"MILL","B");
    geo.seed_border(1,2);
    geo.seed_unit(11,"A","Field");
    geo.seed_unit(22,"B","Mill");
    geo.seed_assignment(1,11);
    geo.seed_assignment(2,22);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    for(const std::string country:{"A","B"}) {
        c.seed_actor(country,0);
        c.seed_government(country,"HEAD_"+country,"PM_"+country,5,3);
        c.seed_country_treasury(country,country);
        // Existing tax-test cases cover withheld wages. Keep this cash loop
        // closed: there is no authored fiscal expenditure returning taxes.
        c.seed_country_income_tax(country,0);
    }
    c.seed_actor("CARRIER",0);
    auto& pop=c.seed_population();
    const auto plant=[&](const std::string& region,const std::string& firm,
                         const std::string& input,const std::string& output) {
        c.seed_actor(firm,firm_opening_cash);
        c.seed_market(region,"food",1,1,1,6);
        c.seed_market(region,input,input_price,input_price,input_price,0);
        c.seed_market(region,output,input_price,input_price,input_price,1);
        c.seed_stock(firm,region,input,1); // a single opening batch per plant
        const auto h=pop.household_profile({region,"mixed","shared",1});
        const auto e=pop.economic_profile({region,"worker","wage","employee",
                                          pop.default_education()});
        const auto dem=pop.demographic_profile({region,23700,phaseb::Sex::female,
            "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
        const auto worker=pop.seed_population(dem,e,h,1);
        const auto wallet="HH:"+std::to_string(h);
        c.seed_actor(wallet,household_opening_cash);
        pop.hire(worker,1,firm,"worker",30,phaseb::JobRequirements{});
        c.seed_production_facility(firm+"-PLANT",firm,region,31);
        phased::IndustryRecipe r;
        r.id=firm+"-RECIPE";
        r.site=firm+"-PLANT";
        r.inputs={{input,1}};
        r.outputs={{"food",6},{output,1}};
        r.workers_per_batch=1;
        d.seed_recipe(r);
        return wallet;
    };
    const auto field_worker=plant("FIELD","FARM","tools","grain");
    const auto mill_worker=plant("MILL","MILLER","grain","tools");
    const auto road=[&](int from,int to,const std::string& id) {
        opening.seed_verified_geographic_link(id,from,to,"road");
        phasegh::TransportEdge edge;
        edge.id=id;
        edge.carrier="CARRIER";
        edge.from=from;
        edge.to=to;
        edge.mode="road";
        edge.monthly_capacity=31;
        edge.transit_days=1;
        edge.evidence_id=id;
        edge.valid_from_month=23999;
        edge.valid_through_month=24012;
        // No charge in this closed accounting control; the other freight
        // tests verify real positive freight and its payee.
        opening.seed_transport_edge(edge);
    };
    road(1,2,"grain-road");
    if(reverse_service)road(2,1,"tool-road");
    p0::Policies policy;
    policy.monthly_clothing_units_per_person=0;
    policy.allow_endogenous_investment_credit=false;
    policy.allow_collateralized_enterprise_credit=false;
    p0::DailyGame game(daily::World::adopt(std::move(opening),1),policy);
    std::optional<p0::DailyGame> replay;
    std::size_t previous_fills=0;
    phasec::Money previous_receipts=0;
    for(int tick=1;tick<=120;++tick) {
        game.advance_day();
        const auto& engine=game.world().engine();
        const auto& core=engine.base().core().core();
        const auto& trade=engine.commerce();
        verify(core.cash("FARM")+core.cash("MILLER")+core.cash(field_worker)+
               core.cash(mill_worker)+core.cash("A")+core.cash("B")+core.cash("CARRIER")==
               2*(firm_opening_cash+household_opening_cash),
               "reciprocal production changed the closed economy's cash supply");
        if(tick==2&&reverse_service) {
            verify(trade.daily_shipments.size()==2 &&
                   core.stock("FARM","FIELD","tools")==0 &&
                   core.stock("MILLER","MILL","grain")==0,
                   "paid reciprocal freight did not dispatch or was used before arrival");
            const auto saved=daily::SnapshotCodec::encode(game.world());
            replay.emplace(daily::SnapshotCodec::decode(saved),policy);
        } else if(replay) {
            replay->advance_day();
        }
        if(reverse_service) {
            verify(core.cash("FARM")>=firm_opening_cash-2 &&
                   core.cash("MILLER")>=firm_opening_cash-2 &&
                   core.outstanding_worker_wages("FARM")==0 &&
                   core.outstanding_worker_wages("MILLER")==0 &&
                   core.outstanding_loan("FARM")==0 &&
                   core.outstanding_loan("MILLER")==0,
                   "a solvent reciprocal chain exhausted its own working capital");
            if(tick%30==0) {
                const auto receipts=core.firm_finance("FARM").receipts;
                verify(trade.fills.size()>=previous_fills+6 &&
                       receipts>=previous_receipts+25 &&
                       core.firm_finance("MILLER").receipts==receipts,
                       "both plants must keep settling food and return trade each period");
                verify(daily::SnapshotCodec::encode(game.world())==
                       daily::SnapshotCodec::encode(replay->world()),
                       "reciprocal trade diverged after reload with cargo in transit");
                previous_fills=trade.fills.size();
                previous_receipts=receipts;
            }
        }
    }
    const auto& engine=game.world().engine();
    const auto& c_end=engine.base().core().core();
    const auto& fills=engine.commerce().fills;
    std::size_t forward=0,reverse=0;
    for(const auto& fill:fills) {
        verify(fill.shipped&&fill.quantity==1&&fill.goods_value==input_price&&
               fill.duty_paid==0&&fill.freight_paid==0,
               "return-flow accounting must use the settled trade");
        if(fill.seller_country=="A"&&fill.buyer_country=="B"&&
           fill.physical_path==std::vector<std::string>{"grain-road"})++forward;
        else if(fill.seller_country=="B"&&fill.buyer_country=="A"&&
                fill.physical_path==std::vector<std::string>{"tool-road"})++reverse;
        else verify(false,"unexpected flow changed the closed trade test");
    }
    if(reverse_service)
        verify(forward>=18&&forward==reverse,
               "two-way earned cash did not continue over all four test periods");
    else
        verify(forward==1&&reverse==0&&
               (c_end.outstanding_worker_wages("FARM")>0||
                c_end.firm_bankrupt("FARM"))&&
               (c_end.outstanding_worker_wages("MILLER")>0||
                c_end.firm_bankrupt("MILLER")),
               "removing the return road failed to expose an unfunded one-way chain");
}

static void repeated_recipe_inputs_share_a_single_procurement_target(bool enough) {
    phasegh::World opening(24000);
    auto& geo=opening.seed_geography();
    geo.seed_unit(1,"A","Procurement fixture");
    geo.seed_province(1,"R","A");geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",0);c.seed_actor("FIRM",100);c.seed_actor("SELLER",0);
    c.seed_market("R","ore",2,2,2,0);c.seed_market("R","tools",20,20,20,2);
    c.seed_stock("SELLER","R","ore",enough?6:2);
    c.seed_production_facility("SHOP","FIRM","R",31);
    auto& pop=c.seed_population();
    const auto hh=pop.household_profile({"R","fixture","shared",1});
    const auto econ=pop.economic_profile({"R","worker","wage","employee",pop.default_education()});
    const auto demo=pop.demographic_profile({"R",23640,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto worker=pop.seed_population(demo,econ,hh,1);
    pop.hire(worker,1,"FIRM","worker",0,{});
    phased::IndustryRecipe recipe;
    recipe.id="TOOLS";recipe.site="SHOP";
    recipe.inputs={{"ore",1},{"ore",2}};recipe.outputs={{"tools",1}};
    recipe.workers_per_batch=recipe.capacity_per_batch=1;
    d.seed_recipe(recipe);
    p0::Policies policies;
    policies.daily_food_units_per_person=0;
    policies.monthly_clothing_units_per_person=0;
    policies.allow_endogenous_staffing=false;
    p0::DailyGame game(daily::World::adopt(std::move(opening),17),policies);
    phasegh::World::Plan audit;
    audit[3].push_back([enough](phasegh::Stage& stage) {
        const auto& c=stage.phase_c();
        verify(c.stock("FIRM","R","ore")== (enough?3:2)&&
               c.cash("SELLER")== (enough?6:4),
               "same-day local procurement did not reserve the total repeated input");
    });
    auto replay=p0::DailyGame(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),policies);
    game.advance_day(audit);replay.advance_day(audit);
    const auto& c1=game.world().engine().base().core().core();
    verify(c1.stock("FIRM","R","tools")== (enough?1:0)&&
           c1.stock("FIRM","R","ore")== (enough?3:2)&&
           c1.stock("SELLER","R","ore")==0&&c1.cash("SELLER")== (enough?12:4)&&
           c1.cash("FIRM")== (enough?88:96)&&c1.financial().balanced()&&
           daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
           "end-of-day stock did not refill one real batch or replay exactly");
}

static void repeated_extraction_inputs_use_one_real_stock(bool enough) {
    phasegh::World opening(24000);
    auto& geo=opening.seed_geography();
    geo.seed_unit(1,"A","Extraction fixture");
    geo.seed_province(1,"R","A");geo.seed_assignment(1,1);
    auto& d=geo.seed_core();
    auto& c=d.seed_core();
    c.seed_actor("A",0);c.seed_actor("MINER",100);
    c.seed_market("R","tools",2,2,2,0);c.seed_market("R","coal",20,20,20,2);
    c.seed_stock("MINER","R","tools",enough?3:2);
    d.seed_building_facility("MINE","MINER","R",31,"vic3_115.rural.coal_mines");
    auto& pop=c.seed_population();
    const auto hh=pop.household_profile({"R","fixture","shared",1});
    const auto eco=pop.economic_profile({"R","worker","wage","employee",pop.default_education()});
    const auto demo=pop.demographic_profile({"R",23640,phaseb::Sex::female,
        "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
    const auto worker=pop.seed_population(demo,eco,hh,1);
    pop.hire(worker,1,"MINER","miner",0,{});
    phased::ResourceSite source;
    source.id="COAL";source.site="MINE";source.owner="MINER";source.region="R";
    source.good="coal";source.monthly_capacity=31;
    source.operational_inputs_per_unit={{"tools",1},{"tools",2}};
    d.seed_building_resource_site(source);
    const auto capacity=d.building_resource_capacity("COAL");

    p0::Policies policies;
    policies.daily_food_units_per_person=0;
    policies.monthly_clothing_units_per_person=0;
    policies.allow_endogenous_staffing=false;
    p0::DailyGame game(daily::World::adopt(std::move(opening),17),policies);
    auto replay=p0::DailyGame(daily::SnapshotCodec::decode(
        daily::SnapshotCodec::encode(game.world())),policies);
    game.advance_day();replay.advance_day();
    const auto& played=game.world().engine().base().core();
    const auto& ledger=played.core();
    verify(capacity.consumable_units==(enough?1:0)&&
           capacity.feasible_units==(enough?1:0),
           "resource capacity counted the same tools more than once");
    verify(played.resource_site("COAL").cumulative_output==(enough?1:0)&&
           ledger.stock("MINER","R","coal")==(enough?1:0)&&
           ledger.stock("MINER","R","tools")==(enough?0:2)&&
           ledger.cash("MINER")==100&&ledger.financial().balanced()&&
           daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
           "extraction must value and consume the complete tools requirement exactly once");
}

static void construction_buys_only_funded_local_steel() {
    enum class Mode { funded, weak_cash, remote, household, competing, dual_roles, weak_client, blocked_head };
    std::string failures;
    for(const auto mode:{Mode::funded,Mode::weak_cash,Mode::remote,Mode::household,Mode::competing,
                         Mode::dual_roles,Mode::weak_client,Mode::blocked_head}) try {
        const std::string supply_region=mode==Mode::remote?"FAR":"R";
        phasegh::World opening(24000);
        auto& geo=opening.seed_geography();
        geo.seed_unit(1,"A","Construction fixture");
        geo.seed_province(1,"R","A");geo.seed_assignment(1,1);
        geo.seed_province(2,"FAR","A");geo.seed_assignment(2,1);
        auto& d=geo.seed_core();
        auto& c=d.seed_core();
        c.seed_actor("A",0);c.seed_actor("MILLER",0);
        c.seed_government("A","HEAD","PM",5,3);
        const phasec::Money opening_cash=mode==Mode::weak_cash?19:(mode==Mode::dual_roles?30:20);
        const phasec::Money client_cash=mode==Mode::weak_client?9:(mode==Mode::blocked_head?10:50);
        c.seed_actor("BUILDER",opening_cash);c.seed_actor("CLIENT",client_cash);
        c.seed_market("R","steel",20,20,20,2);
        c.seed_market("R","tools",20,20,20,0);
        if(supply_region!="R")c.seed_market(supply_region,"steel",20,20,20,2);
        c.seed_market(supply_region,"coal",2,2,2,0);
        c.seed_market(supply_region,"iron",2,2,2,0);
        const auto hire=[&](const std::string& region,const std::string& owner,
                            phaseb::People count=1) {
            auto& pop=c.seed_population();
            const auto hh=pop.household_profile({region,owner,"shared",count});
            const auto eco=pop.economic_profile({region,"worker","wage","employee",pop.default_education()});
            const auto demo=pop.demographic_profile({region,23640,phaseb::Sex::female,
                "culture","faith","citizen","free",pop.default_health(),phaseb::Service::civilian});
            const auto id=pop.seed_population(demo,eco,hh,count);
            pop.hire(id,count,owner,"worker",0,{});
            return "HH:"+std::to_string(hh);
        };
        const auto hh=hire("R","BUILDER",mode==Mode::competing?2:1);
        d.seed_standard_industries();
        if(mode==Mode::household) {
            c.seed_actor(hh,0);c.seed_stock(hh,"R","steel",1);
        } else if(mode==Mode::blocked_head) {
            c.seed_market("R","wood",5,5,5,0);
            c.seed_stock("MILLER","R","wood",1);
        } else if(mode!=Mode::competing) {
            (void)hire(supply_region,"MILLER");
            c.seed_stock("MILLER",supply_region,"iron",1);
            c.seed_stock("MILLER",supply_region,"coal",1);
            d.seed_building_facility("MILL","MILLER",supply_region,31,
                                     "vic3_115.urban.steel_mills");
            phased::IndustryRecipe steel;
            steel.id="SMELT";steel.site="MILL";steel.industry_class="MANU";
            steel.inputs={{"iron",1},{"coal",1}};steel.outputs={{"steel",1}};
            steel.workers_per_batch=1;
            d.seed_building_recipe(steel);
        }
        phased::ConstructionProject p;
        p.id="PROJECT";p.client="CLIENT";p.contractor="BUILDER";p.region="R";
        p.target_site="READY-PLANT";p.material_good="steel";
        p.work_required=p.material_per_work=p.workers_per_work=1;
        p.target_capacity=31;p.cash_price_per_work=10;
        d.seed_building_construction(p,"vic3_115.urban.tooling_workshops");
        if(mode==Mode::competing||mode==Mode::dual_roles||mode==Mode::blocked_head) {
            if(mode==Mode::competing)c.seed_stock("BUILDER","R","steel",1);
            else if(mode==Mode::blocked_head)p.material_good="wood";
            else {
                c.seed_actor("BUILDER-TWO",0);
                (void)hire("R","BUILDER-TWO");
                p.client="BUILDER";p.contractor="BUILDER-TWO";
                p.work_required=2;
                c.seed_stock("BUILDER-TWO","R","steel",2);
            }
            p.id="SECOND";p.target_site="SECOND-PLANT";
            d.seed_building_construction(p,"vic3_115.urban.tooling_workshops");
        }
        p0::Policies rules;
        rules.daily_food_units_per_person=0;rules.monthly_clothing_units_per_person=0;
        rules.allow_endogenous_staffing=false;
        rules.investments.push_back({"PROJECT","tools",0,1,1});
        if(mode==Mode::competing||mode==Mode::dual_roles||mode==Mode::blocked_head)
            rules.investments.push_back({"SECOND","tools",0,1,1});
        p0::DailyGame game(daily::World::adopt(std::move(opening),17),rules);
        const auto read=[&]() -> const phased::World& { return game.world().engine().base().core(); };
        phasegh::World::Plan inspect;
        if(mode==Mode::competing)
            inspect[3].push_back([](phasegh::Stage& stage){
                const auto& live=stage.phase_c();
                verify(live.stock("BUILDER","R","steel")==1 &&
                       live.phase_d_material_available("BUILDER","R","steel")==0,
                       "existing local procurement must not divert held construction steel");
            });
        game.advance_day(inspect);
        if(mode==Mode::competing) {
            verify(read().construction("PROJECT").paid_work==1 &&
                   read().construction("SECOND").paid_work==0 &&
                   read().core().stock("BUILDER","R","steel")==0 &&
                   read().core().financial().balanced(),
                   "ordered construction must not overbook the same steel");
            continue;
        }
        if(mode==Mode::blocked_head) {
            verify(read().core().stock("BUILDER","R","wood")==1 &&
                   read().core().cash("MILLER")==5 &&
                   read().construction("SECOND").paid_work==0,
                   "unobtainable first project blocked the next funded wood project");
            game.advance_day();
            verify(read().construction("PROJECT").paid_work==0 &&
                   read().construction("SECOND").paid_work==1 &&
                   read().core().cash("CLIENT")==0 &&
                   read().core().stock("BUILDER","R","wood")==0,
                   "available wood must fund only the second project's actual work");
            continue;
        }
        if(mode==Mode::dual_roles) {
            verify(read().construction("SECOND").paid_work==1 &&
                   read().core().stock("BUILDER-TWO","R","steel")==1 &&
                   read().core().cash("BUILDER")==20 &&
                   read().core().stock("MILLER","R","steel")==1,
                   "restock must leave the buyer's cash for another real stocked project");
            game.advance_day();
            verify(read().construction("SECOND").paid_work==2 &&
                   read().core().cash("BUILDER")==10 &&
                   read().core().cash("BUILDER-TWO")==20 &&
                   read().construction("PROJECT").paid_work==0,
                   "protected stocked project did not receive its real second invoice");
            continue;
        }
        if(mode!=Mode::household)
            verify(read().realized_batches("MANU",24000,24000)==1 &&
                   read().core().stock("MILLER",supply_region,"iron")==0 &&
                   read().core().stock("MILLER",supply_region,"coal")==0,
                   "real iron and coal must produce the construction steel");
        const bool funded=mode==Mode::funded;
        verify(read().core().stock("BUILDER","R","steel")==(funded?1:0) &&
               read().core().cash("BUILDER")==opening_cash-(funded?20:0) &&
               read().core().cash("MILLER")==(funded?20:0) &&
               read().core().cash("CLIENT")==client_cash &&
               read().construction("PROJECT").paid_work==0,
               "funded project must purchase local steel without assigning same-day work");
        auto replay=p0::DailyGame(daily::SnapshotCodec::decode(
            daily::SnapshotCodec::encode(game.world())),rules);
        game.advance_day();replay.advance_day();
        verify(read().construction("PROJECT").paid_work==(funded?1:0) &&
               read().core().stock("BUILDER","R","steel")==0 &&
               read().core().cash("CLIENT")== client_cash-(funded?10:0) &&
               read().core().cash("BUILDER")==opening_cash-(funded?10:0) &&
               read().core().financial().balanced() &&
               daily::SnapshotCodec::encode(game.world())==daily::SnapshotCodec::encode(replay.world()),
               "paid construction must consume only actually purchased steel and replay");
        game.advance_day();
        verify(read().construction("PROJECT").commissioned==funded &&
               read().core().facilities().contains("READY-PLANT")==funded,
               "only physically completed and paid project may commission");
    } catch(const std::exception& e) {
        failures+=std::to_string(static_cast<int>(mode))+": "+e.what()+"; ";
    }
    verify(failures.empty(),failures.c_str());
}

int main() {
    expired_hub_leg_considers_payable_replacement(false,true,16,"EXTERNAL");
    expired_hub_leg_considers_payable_replacement(false,true,13,nullptr);
    expired_hub_leg_considers_payable_replacement(true,false,13,"SELF");
    expired_hub_leg_considers_payable_replacement(true,true,13,"SELF");
    expired_hub_leg_considers_payable_replacement(true,true,16,"SELF");
    for(const bool standing:{true,false}) {
        const auto funded=standing?12:16;
        two_leg_freight_uses_payable_cash(standing,true,funded,true);
        two_leg_freight_uses_payable_cash(standing,false,funded,false);
        two_leg_freight_uses_payable_cash(standing,false,26,true);
    }
    for(bool standing:{true,false}) {
        buy_without_unsupported_origin_freight(standing,true,1);
        buy_without_unsupported_origin_freight(standing,false,1);
        buy_without_unsupported_origin_freight(standing,true,0);
    }
    standing_import_pays_bound_treasury();
    enacted_import_tariff_uses_vanilla_ceiling();
    gold_international_orders_do_not_settle(false);
    gold_international_orders_do_not_settle(true);
    construction_buys_only_funded_local_steel();
    repeated_extraction_inputs_use_one_real_stock(false);
    repeated_extraction_inputs_use_one_real_stock(true);
    repeated_recipe_inputs_share_a_single_procurement_target(true);
    repeated_recipe_inputs_share_a_single_procurement_target(false);
    factory_freight_wages_and_fifty_day_replay(true);
    factory_freight_wages_and_fifty_day_replay(false);
    reciprocal_staples_recycle_working_capital(true);
    reciprocal_staples_recycle_working_capital(false);
    merchant_discovers_seller_goods_and_path();
    no_historical_service_no_trade();
    producer_imports_for_final_sales_not_ore_resale(false,2,1000,true);
    producer_imports_for_final_sales_not_ore_resale(true,2,1000,false);
    producer_imports_for_final_sales_not_ore_resale(false,18,1000,false);
    producer_imports_for_final_sales_not_ore_resale(false,2,5,false);
    producer_imports_for_final_sales_not_ore_resale(false,2,1000,false,true);
    earned_wage_arrears_take_priority_over_input_imports();
    bank_investment_credit_has_one_per_firm_daily_draw_allowance();
    bank_credit_uses_actual_profit_and_balance_sheet();
}
