#pragma once
// Included only by phase_gh.hpp, AFTER class Stage and World definitions.
// These methods never own a second Money/Inventory ledger.

namespace vic25::phasegh {

inline Quantity Stage::effective_edge_capacity(
        const TransportEdge& edge)const {
    const auto& geo=spatial_.spatial();
    const auto loc=geo.provinces.find(edge.from);
    if(loc==geo.provinces.end())return edge.monthly_capacity;
    const auto& core=spatial_.phase_c();
    Quantity base=edge.monthly_capacity;
    if(!edge.capacity_site.empty()) {
        const auto site=core.facilities().find(edge.capacity_site);
        const auto dest=geo.provinces.find(edge.to);
        if(site!=core.facilities().end()&&
           (site->second.region==loc->second.region||
            (dest!=geo.provinces.end()&&site->second.region==dest->second.region))) {
            const auto installed=site->second.capacity-site->second.damaged;
            base=phaseb::add_checked(base,std::min(installed,
                std::numeric_limits<Quantity>::max()-base));
        }
    }
    const auto& country=core.sovereignty(loc->second.region);
    if(!core.has_government(country))return base;
    const auto delta=phaseb::add_checked(
        core.p2_modifier_ppm(country,"state_infrastructure_mult"),
        core.p3_trait_modifier_ppm(country,"state_infrastructure_mult"));
    const auto multiplier=std::clamp<std::int64_t>(
        1'000'000+delta,0,2'000'000);
    // Fixed-point division first: no compiler-specific 128-bit integer and
    // saturation only when extra real throughput exceeds signed 64-bit.
    const Quantity div=base/1'000'000;
    if(div>0&&multiplier>std::numeric_limits<Quantity>::max()/div)
        return std::numeric_limits<Quantity>::max();
    const Quantity high=div*multiplier;
    const Quantity low=phaseb::mul_checked(base%1'000'000,
                                          multiplier)/1'000'000;
    if(high>std::numeric_limits<Quantity>::max()-low)
        return std::numeric_limits<Quantity>::max();
    return phaseb::add_checked(high,low);
}
inline Money Stage::military_procurement_price(
        const std::string& country,const std::string& buyer,
        const std::string& good,Money quoted)const {
    static const std::set<std::string> military{
        "small_arms","rifle","rifles","ammunition","artillery",
        "warships","ironclads","man_o_wars","frigates","tanks",
        "aeroplanes","airplanes","military_supplies"};
    if(quoted<=0||!military.contains(good))return quoted;
    const auto& core=spatial_.phase_c();
    if(!core.has_government(country)||
       !core.has_country_treasury(country)||
       core.country_treasury(country)!=buyer)return quoted;
    // Use only the two canonical effects from a genuinely selected army
    // model. The general law projection can include custom-domain
    // lookalikes, which cannot set the national purchase price.
    constexpr auto key="country_military_goods_cost_mult";
    std::int64_t legal=0;
    if(const auto law=core.p2_selected_law(country,"army_model");
       law&&(*law=="peasant_levies"||*law=="warrior_caste"))
        legal=static_cast<std::int64_t>(std::llround(
            phasec::p2_catalog_raw_modifier("law_"+*law,key)*1'000'000.0));
    const auto adjustment=phaseb::add_checked(
        legal,core.p3_trait_modifier_ppm(country,key));
    const auto ppm=std::clamp<std::int64_t>(
        1'000'000+adjustment,0,2'000'000);
    // The charged amount is still funded by actual buyer cash at Stage 1
    // and is received by an existing seller at Stage 7.
    return phaseb::add_checked(
        phaseb::mul_checked(quoted/1'000'000,ppm),
        phaseb::mul_checked(quoted%1'000'000,ppm)/1'000'000);
}
inline std::optional<PathQuote> Stage::quote_path(
        Id from,Id to,Month month,const std::string& buyer) const {
    const std::function<Quantity(const TransportEdge&)> cap=
        [this](const TransportEdge& e) {
            return effective_edge_capacity(e);
        };
    // Stage1 authorizes newly booked departures; existing booked/sailing
    // cargo is not canceled. Unbooked hub departures recheck in Stage7.
    const std::function<bool(const TransportEdge&)> available=
        [this](const TransportEdge& e) {return !naval_blockaded_edge(e);};
    return quote_daily_freight_path(
        trade_,from,to,month,day_of_month_,days_in_month_,
        nullptr,day_of_month_>0,nullptr,&cap,false,1,
        day_of_month_>0?&available:nullptr,&buyer);
}
inline void Stage::create_trade_contract(TradeContract c) {
    at(9);
    require(!c.id.empty()&&!c.seller.empty()&&!c.buyer.empty()&&
            c.seller!=c.buyer&&!c.good.empty()&&!c.currency.empty()&&
            c.origin>0&&c.destination>0&&c.contracted>0&&c.unit_price>0&&
            c.monthly_limit>0&&c.expires>=phase_c().month()+1&&
            c.effective<=c.expires&&!trade_.contracts.contains(c.id)&&
            spatial_.spatial().provinces.contains(c.origin)&&
            spatial_.spatial().provinces.contains(c.destination),
            "G_ERR_INVALID_CONTRACT");
    const auto& geo=spatial_.spatial();
    auto& core=phase_c();
    const auto& seller_country=core.sovereignty(geo.provinces.at(c.origin).region);
    const auto& buyer_country=core.sovereignty(geo.provinces.at(c.destination).region);
    require(commercial_trade_allowed(seller_country,buyer_country),
            "G_ERR_TRADE_PROHIBITED_BY_ISOLATIONISM");
    require(commercial_good_trade_allowed(seller_country,buyer_country,c.good),
            "G_ERR_GOOD_NOT_INTERNATIONALLY_TRADEABLE");
    // Both legal counterparties must own real C financial identities.
    (void)phase_c().cash(c.seller);
    (void)phase_c().cash(c.buyer);
    c.effective=std::max(c.effective,phase_c().month()+1);
    trade_.contracts.emplace(c.id,std::move(c));
    ++trade_.revision;
}
inline void Stage::offer_trade_credit(CreditFacility credit) {
    at(9);
    require(!credit.id.empty()&&!credit.borrower.empty()&&
            !credit.pledge_region.empty()&&!credit.pledge_good.empty()&&
            credit.pledged_goods>0&&credit.limit>0&&credit.drawn==0&&
            !trade_.credit.contains(credit.id),"G_ERR_INVALID_CREDIT");
    (void)phase_c().cash(credit.borrower);
    const auto stock=phase_c().stock(credit.borrower,
                                     credit.pledge_region,credit.pledge_good);
    const auto price=phase_c().market(credit.pledge_region,
                                      credit.pledge_good).price;
    const Money value=phaseb::mul_checked(credit.pledged_goods,price);
    require(credit.limit<=value,"G_ERR_UNSECURED_CREDIT");
    Quantity pledged=0;
    for(const auto& [id,old]:trade_.credit) {
        (void)id;
        if(old.active&&old.borrower==credit.borrower&&
           old.pledge_region==credit.pledge_region&&
           old.pledge_good==credit.pledge_good)
           pledged=phaseb::add_checked(pledged,old.pledged_goods);
    }
    require(credit.pledged_goods<=stock-pledged,
            "G_ERR_COLLATERAL_DOUBLE_PLEDGE");
    credit.effective=phase_c().month()+1;
    trade_.credit.emplace(credit.id,std::move(credit));
    ++trade_.revision;
}
inline void Stage::reserve_collateral() {
    at(1);
    for(const auto& [id,line]:trade_.credit) {
        if(!line.active||line.effective>phase_c().month()||line.drawn==0)
            continue;
        phase_c().phase_d_reserve_material(line.borrower,line.pledge_region,
           line.pledge_good,"G-COLLATERAL:"+id,line.pledged_goods);
    }
}
inline bool Stage::trade_credit_collateral_available(
        const std::string& id,Quantity keep_free) {
    at(1);
    const auto& line=trade_.credit.at(id);
    const auto free=phase_c().phase_d_material_available(
        line.borrower,line.pledge_region,line.pledge_good);
    // Opening drawn lines and first draws already reserve their full
    // pledged lots. An extension of the same line does not pledge it again.
    const Quantity additional=line.drawn==0?line.pledged_goods:0;
    return keep_free>=0&&free>=additional&&free-additional>=keep_free;
}
inline void Stage::draw_trade_credit(const std::string& id,Money amount) {
    at(1);
    auto& line=trade_.credit.at(id);
    require(line.active&&line.effective<=phase_c().month()&&amount>0&&
            line.drawn<=line.limit && amount<=line.limit-line.drawn,
            "G_ERR_CREDIT_LIMIT");
    require(trade_credit_collateral_available(id),"G_ERR_MISSING_COLLATERAL");
    require(!phase_c().bank_insolvent(),"bank insolvent or borrower invalid");
    // Commit the existing inventory ticket before posting C's real loan and
    // deposit. A different draw or production plan sees only free stock.
    auto& c=phase_c();
    if(line.drawn==0)
        c.phase_g_lend_with_new_collateral(line.borrower,line.pledge_region,
            line.pledge_good,id,line.pledged_goods,amount);
    else
        c.lend(line.borrower,amount);
    line.drawn=phaseb::add_checked(line.drawn,amount);
    ++trade_.revision;
}
inline void Stage::repay_trade_credit(const std::string& id,Money amount) {
    at(8);
    auto& line=trade_.credit.at(id);
    require(line.active&&amount>0&&amount<=line.drawn,
            "G_ERR_INVALID_CREDIT_REPAYMENT");
    phase_c().repay(line.borrower,amount);
    line.drawn-=amount;
    ++trade_.revision;
}
inline void Stage::insure_cargo(CargoInsurance policy) {
    at(9);
    require(!policy.id.empty()&&!policy.shipment_id.empty()&&
            !policy.insurer.empty()&&!policy.beneficiary.empty()&&
            policy.insurer!=policy.beneficiary&&policy.premium>0&&
            policy.maximum_claim>0&&policy.insured_quantity>0&&
            !trade_.insurance.contains(policy.id),"G_ERR_INVALID_INSURANCE");
    (void)phase_c().cash(policy.insurer);
    (void)phase_c().cash(policy.beneficiary);
    trade_.insurance.emplace(policy.id,std::move(policy));
    ++trade_.revision;
}
inline void Stage::register_arrived_losses() {
    at(0);
    for(auto& [id,policy]:trade_.insurance) {
        (void)id;
        if(!policy.premium_paid||policy.claim_registered)continue;
        // Daily F cargo is finalized by the actual arrival event, which
        // carries the dated loss proof. Legacy G deliveries stay monthly.
        if(trade_.executed.contains("DAY:"+policy.shipment_id))continue;
        const auto& ship=phase_c().phase_g_shipment(policy.shipment_id);
        if(!ship.delivered)continue;
        require(ship.quantity>=policy.insured_quantity&&ship.loss<=ship.quantity,
                "G_ERR_INVALID_INSURANCE_EXPOSURE");
        policy.claim_due=phaseb::mul_checked(policy.maximum_claim,
                       std::min(ship.loss,policy.insured_quantity))/
                       policy.insured_quantity;
        policy.claim_registered=true;
        ++trade_.revision;
    }
}
inline void Stage::pay_insurance_premiums() {
    at(7);
    for(auto& [id,policy]:trade_.insurance) {
        (void)id;
        if(policy.premium_paid||policy.claim_registered||
           (!trade_.executed.contains(policy.shipment_id)&&
            !trade_.executed.contains("DAY:"+policy.shipment_id)))
            continue;
        // The insurer receives actual money; coverage is a legal promise,
        // never a free cash asset for the beneficiary.
        phase_c().pay(policy.beneficiary,policy.insurer,policy.premium);
        policy.premium_paid=true;
        ++trade_.revision;
    }
}
inline void Stage::settle_insurance_claims() {
    at(5);
    for(auto& [id,policy]:trade_.insurance) {
        (void)id;
        if(!policy.claim_registered||policy.claim_paid>=policy.claim_due)
            continue;
        const Money amount=std::min(policy.claim_due-policy.claim_paid,
                                     phase_c().phase_d_cash_available(policy.insurer));
        if(amount<=0)continue; // valid insurance arrears, not a fictitious payment
        phase_c().pay(policy.insurer,policy.beneficiary,amount);
        policy.claim_paid=phaseb::add_checked(policy.claim_paid,amount);
        ++trade_.revision;
    }
}
inline void Stage::exchange_currencies(const std::string& a,
                const std::string& b,const std::string& sold,Money sold_amount,
                const std::string& bought,Money bought_amount) {
    at(7);
    phase_c().exchange_fx(a,b,sold,sold_amount,bought,bought_amount);
}

} // namespace vic25::phasegh
