#pragma once
#include "vic25/phase_gh.hpp"
#include "vic25/aggregate_cycle.hpp"

namespace vic25::phasegh {
// The own-account output limit is restricted to a verified unincorporated
// region under the aggregate country's currently effective exploitation law.
inline aggregate::Q colonial_subsistence_output_ppm(const phasec::IntegratedWorld& c,
                                                     const std::string& region){
    if(!c.is_sovereign_region(region,"A")||
       c.p1_region_incorporated(region)!=std::optional<bool>{false}||
       c.p2_selected_law("A","colonization")!="colonial_exploitation")return 0;
    return static_cast<aggregate::Q>(std::llround(
        phasec::p2_catalog_raw_modifier("law_colonial_exploitation",
            "building_unincorporated_subsistence_output_mult")*1'000'000.0));
}
// Aggregate paid goods sites have explicit recipe families. The detailed
// raw ResourceSite path and unmodeled service throughput remain separate.
inline aggregate::Q colonial_recipe_throughput_ppm(const phasec::IntegratedWorld& c,
                                                   const std::string& region,int site){
    if(site<0||site>=aggregate::construction||!c.is_sovereign_region(region,"A")||
       c.p1_region_incorporated(region)!=std::optional<bool>{false})return 0;
    const auto choice=c.p2_selected_law("A","colonization");
    aggregate::Q sector_rate=0;
    if(choice=="colonial_exploitation"){
        const auto sector=aggregate::factory(site)?"manufacturing":
            site==aggregate::plantation?"plantations":site==aggregate::logging?"logging":
            site==aggregate::mine||site==aggregate::well?"mining":"";
        if(*sector)sector_rate=static_cast<aggregate::Q>(std::llround(
            phasec::p2_catalog_raw_modifier("law_colonial_exploitation",
                "building_group_bg_"+std::string(sector)+"_unincorporated_throughput_add")*1'000'000.0));
    }
    // The compatible active amendment adds one flat direct modifier, not
    // a second production or payment pass.
    return phaseb::add_checked(sector_rate,c.p2_colonial_outsourcing_throughput_ppm("A"));
}
// Direct base-law and active national Homestead amendment attraction apply
// only to an actual receiving region known to be unincorporated. This mirrors
// the detailed demographic model's canonical direct migration modifiers.
inline aggregate::Q colonial_migration_pull_ppm(const phasec::IntegratedWorld& c,
                                                 const std::string& region){
    if(!c.is_sovereign_region(region,"A")||
       c.p1_region_incorporated(region)!=std::optional<bool>{false})return 0;
    const auto choice=c.p2_selected_law("A","colonization");
    const auto colonization=choice=="frontier_colonization"||choice=="colonial_resettlement"?
        static_cast<aggregate::Q>(std::llround(
            phasec::p2_catalog_raw_modifier(phasec::p2_catalog_canonical_choice(*choice),
                "state_migration_pull_unincorporated_mult")*1'000'000.0)):0;
    return phaseb::add_checked(colonization,c.p2_homestead_migration_pull_ppm("A"));
}
inline aggregate::Rules domestic_rules(const phasec::IntegratedWorld& c,const aggregate::Nation& n,
                                       const phased::DomainState& knowledge,bool population_only){
    const auto law=[&](const char* key){return c.p2_selected_law("A",key).value_or("");};
    const auto taxation=law("taxation"),welfare=law("welfare"),system=law("economic_system");
    const auto level=c.country_wage_tax_level("A").value_or(phasec::WageTaxLevel::medium);
    aggregate::Rules rules;
    rules.wage_tax=c.income_tax_ppm("A");
    rules.tax_collection_ppm=c.p2_tax_collection_ppm("A");
    const auto wage_sector=[&](const char* key){
        return phaseb::add_checked(c.p2_modifier_ppm("A",key),
                                   c.p3_trait_modifier_ppm("A",key));
    };
    const auto manufacturing_tax=wage_sector("building_group_bg_manufacturing_tax_mult");
    for(int i=aggregate::mill;i<=aggregate::bakery;++i)
        rules.wage_tax_sector_ppm[i]=manufacturing_tax;
    rules.wage_tax_sector_ppm[aggregate::farm]=wage_sector("building_group_bg_agriculture_tax_mult");
    rules.wage_tax_sector_ppm[aggregate::ranch]=wage_sector("building_group_bg_ranching_tax_mult");
    rules.wage_tax_sector_ppm[aggregate::plantation]=wage_sector("building_group_bg_plantations_tax_mult");
    rules.dividend_tax=phasec::canonical_dividend_tax_ppm(taxation,level);
    rules.goods_tax=phasec::canonical_consumption_tax_ppm(taxation,level);
    for(const auto& [key,item]:c.p1_consumption_tax_choices("A"))if(item.active)
        for(int g=0;g<aggregate::goods;++g)if(key==aggregate::labels[g])rules.taxable[g]=true;
    const auto rate=aggregate::policy::head_tax.at(static_cast<std::size_t>(level));
    rules.capitation=taxation=="per_capita_based_taxation"?rate:0;
    rules.land_tax=taxation=="land_based_taxation"?rate:rules.capitation/2;
    const auto civil_modifier=phasec::government_wage_modifier_ppm[
        static_cast<std::size_t>(c.country_government_wage_level("A"))];
    rules.civil_wage=32+civil_modifier*32/1'000'000;
    // Reuse the statutory scope of actual administrative offices. Keep
    // other civil services and the independent military wage unchanged.
    const auto office_modifier=std::clamp<std::int64_t>(
        civil_modifier+c.p2_government_office_wage_modifier_ppm("A"),-1'000'000,1'000'000);
    rules.office_wage_adjustment=32+office_modifier*32/1'000'000-rules.civil_wage;
    rules.homestead=law("land_reform")=="homesteading"||law("land_reform")=="peasant_proprietorship";
    rules.serfdom=law("land_reform")=="serfdom";
    rules.private_share=aggregate::policy::private_allocation(system);
    // Direct 1.15 national economic-law effect; route capacity stays independent.
    if(const auto m=phasec::politics::catalogue().modifier(
            system,"state_market_access_price_impact");m&&!m->boolean)
        rules.market_access_price_impact_ppm=m->value_ppm;
    // Match the explicit paid recipe classifications. These laws alter
    // actual yield, not the input basket or the number of paid workers.
    for(const auto& [site,key]:std::array{
            std::pair{aggregate::farm,"building_group_bg_agriculture_throughput_add"},
            std::pair{aggregate::plantation,"building_group_bg_plantations_throughput_add"},
            std::pair{aggregate::ranch,"building_group_bg_ranching_throughput_add"}})
        rules.agricultural_yield_ppm[site]=phaseb::add_checked(
            c.p2_agricultural_throughput_ppm("A",key),
            c.p3_trait_modifier_ppm("A",key));
    // Only actual manufacturing recipe slots use the trade-union yield
    // rate. Power, extraction, construction and services are excluded.
    const auto manufacturing=c.p3_trait_modifier_ppm("A",
        "building_group_bg_manufacturing_throughput_add");
    for(int site=aggregate::mill;site<aggregate::construction;++site)
        if(aggregate::factory(site))
            rules.agricultural_yield_ppm[site]=phaseb::add_checked(
                rules.agricultural_yield_ppm[site],manufacturing);
    // Phase D explicitly aliases mining to extraction. Both iron mines
    // and oil rigs carry the mining group in the building catalogue;
    // logging and fishing are separate. Reuse the paid-yield convention
    // without changing staffing, input baskets or the agricultural law.
    if(system=="extraction_economy"){
        static const auto extraction=static_cast<aggregate::Q>(std::llround(
            phasec::p2_catalog_raw_modifier("law_extraction_economy",
                "building_group_bg_extraction_throughput_add")*1'000'000.0));
        rules.agricultural_yield_ppm[aggregate::mine]=extraction;
        rules.agricultural_yield_ppm[aggregate::well]=extraction;
    }
    rules.welfare=welfare=="old_age_pension"?1:welfare=="poor_laws"?2:welfare=="wage_subsidies"?3:0;
    // The aggregate campaign is the sole demographic authority here.
    // Combine the canonical active law and actual domestic IG effect once.
    if(population_only){
        if(const auto rights=c.p2_selected_law("A","rights_of_women"))
            rules.birth_rate_modifier_ppm=static_cast<aggregate::Q>(std::llround(
                phasec::p2_catalog_raw_modifier(phasec::p2_catalog_canonical_choice(*rights),
                                               "state_birth_rate_mult")*1'000'000.0));
        rules.birth_rate_modifier_ppm=phaseb::add_checked(
            rules.birth_rate_modifier_ppm,c.p3_trait_modifier_ppm("A","state_birth_rate_mult"));
    }
    // Retain this campaign's existing 39% no-rights workforce baseline
    // and its default without an enacted law. The sourced direct effect
    // is additive on the working-adult ratio, not an ordinal law ranking.
    if(const auto rights=c.p2_selected_law("A","rights_of_women"))
        rules.participation=39+static_cast<aggregate::Q>(std::llround(
            phasec::p2_catalog_raw_modifier(phasec::p2_catalog_canonical_choice(*rights),
                                           "state_working_adult_ratio_add")*100.0));
    const auto children=law("childrens_rights");
    // The aggregate month-end is the only demographic authority here.
    // Match the canonical child-labor occupation modifiers to the exact
    // singular Phase B profession IDs, as detailed demography does.
    if(population_only&&(children=="child_labor_allowed"||children=="restricted_child_labor")){
        const auto canonical=phasec::p2_catalog_canonical_choice(children);
        for(const auto& [profession,key]:std::array{
                std::pair{"laborer","state_laborers_mortality_mult"},
                std::pair{"machinist","state_machinists_mortality_mult"},
                std::pair{"farmer","state_farmers_mortality_mult"},
                std::pair{"peasant","state_peasants_mortality_mult"}}){
            const auto modifier=static_cast<aggregate::Q>(std::llround(
                phasec::p2_catalog_raw_modifier(canonical,key)*1'000'000.0));
            if(modifier)rules.child_labor_mortality_ppm.emplace(profession,modifier);
        }
    }
    if(children=="child_labor_allowed")rules.participation+=2;
    if(children=="compulsory_primary_school")rules.participation-=2;
    // The aggregate month-end owns workforce participation. Apply actual
    // domestic organized labor's additive ratio once to the same target
    // as active labor laws; the detailed hiring path remains separate.
    if(population_only)
        rules.participation=std::clamp<aggregate::Q>(
            rules.participation+c.p3_trait_modifier_ppm(
                "A","state_working_adult_ratio_add")/10'000,0,100);
    rules.faith=law("church_and_state")=="state_atheism"?"atheist":"local";
    rules.anchors=c.resident_anchors();
    if(population_only)
        rules.flat_national_mortality_ppm=c.p2_flat_national_mortality_ppm("A");
    rules.restricted_peasants=rules.serfdom;
    for(const auto& [id,row]:c.people().slices()){
        const auto& d=c.people().demographic(row.key.demographic);
        for(int k=0;k<2;++k){
            aggregate::Rules::Identity key{k,d.culture,d.religion};
            if(!rules.rights.contains(key))
                rules.rights.emplace(key,c.p2_social_rights("A",id,aggregate::regions[k]));
        }
    }
    rules.school_open=law("education_system")!="no_schools";
    rules.hospital_open=law("health_system")!="no_health_system";
    rules.minimum_wage=law("labor_rights")=="worker_protections"?29:15;
    const auto trade_policy=law("trade_policy");
    rules.trade_rate=trade_policy=="free_trade"?0:n.duty;
    rules.import_tariff_cap=std::clamp<aggregate::Q>(c.p2_rule("A","A",
        phasec::P2ClauseKind::maximum_import_tariff_ppm).value_or(500'000)/10'000,0,50);
    if(const auto limit=phasec::politics::catalogue().modifier(trade_policy,"state_tariff_export_add"))
        rules.export_tariff_cap=std::clamp<aggregate::Q>(limit->value_ppm/10'000,0,50);
    rules.closed=trade_policy=="isolationism"||trade_policy=="sakoku";
    const auto admin=c.p1_bureaucracy("A");
    rules.waste=admin.tax_waste_ppm;
    rules.construction_bonus=admin.construction_bonus_ppm;
    rules.agricultural_construction_ppm=c.p2_agricultural_construction_ppm("A");
    rules.sovereign_interest_relative_ppm=c.p3_trait_modifier_ppm(
        "A","country_loan_interest_rate_mult");
    const auto [sovereign_points,sovereign_relative]=c.p2_sovereign_amendment_rates();
    if(const auto it=sovereign_points.find("A");it!=sovereign_points.end())
        rules.sovereign_interest_flat_ppm=it->second;
    if(const auto it=sovereign_relative.find("A");it!=sovereign_relative.end())
        rules.sovereign_interest_relative_ppm=phaseb::add_checked(
            rules.sovereign_interest_relative_ppm,it->second);
    // The selected national base law qualifies for new sovereign coupons,
    // not the general private/market rate or outstanding fixed coupons.
    if(law("economic_system")=="laissez_faire")
        rules.sovereign_interest_relative_ppm=phaseb::add_checked(
            rules.sovereign_interest_relative_ppm,static_cast<aggregate::Q>(std::llround(
                phasec::p2_catalog_raw_modifier("law_laissez_faire",
                    "country_loan_interest_rate_mult")*1'000'000.0)));

    if(c.is_sovereign_region(aggregate::regions[0],"A")&&
       c.is_sovereign_region(aggregate::regions[1],"A"))
        rules.inland_infrastructure_ppm=c.p3_trait_modifier_ppm(
            "A","state_infrastructure_mult");

    rules.office_bonus=c.finance_office_bonus_ppm("A");
    rules.mechanized=knowledge.level("A","mechanization")==phased::KnowledgeLevel::usable;
    rules.discovery=knowledge.level("A","surveying")==phased::KnowledgeLevel::usable;
    using K=phasec::P1InstitutionKind;
    for(int k=0;k<2;++k){
        const auto region=aggregate::regions[k];
        if(c.is_sovereign_region(region,"A"))
            rules.regional_construction_ppm[k]=phaseb::add_checked(
                c.p1_local_decree_ppm("A",region,"state_construction_mult"),
                c.p3_trait_modifier_ppm("A","state_construction_mult"));
        rules.subsistence_output_ppm[k]=colonial_subsistence_output_ppm(c,region);
        for(int i=0;i<aggregate::construction;++i)
            rules.colonial_recipe_yield_ppm[k][i]=colonial_recipe_throughput_ppm(c,region,i);
        rules.education[k]=c.regional_effect_ppm("A",K::education,"state_education_access_add",region);
        rules.wealth_school_access_ppm[k]=c.regional_effect_ppm("A",K::education,
            "state_education_access_wealth_add",region);
        rules.health[k]=c.regional_effect_ppm("A",K::healthcare,"state_mortality_mult",region);
        rules.wealth_health_mortality_ppm[k]=c.regional_effect_ppm("A",K::healthcare,
            "state_mortality_wealth_mult",region);
        rules.welfare_effect[k]=c.regional_effect_ppm("A",K::welfare,"state_welfare_payments_add",region);
        if(population_only){
            // Direct qualification-growth effects do not grant education,
            // change hiring eligibility, or require a school to be open.
            if(c.is_sovereign_region(region,"A")){
                const auto association=law("labour_associations");
                const auto guild=association=="guild_system"?
                    static_cast<aggregate::Q>(std::llround(
                        phasec::p2_catalog_raw_modifier("law_guild_system",
                            "state_pop_qualifications_mult")*1'000'000.0)):0;
                rules.qualification_practice_ppm[k]=phaseb::add_checked(guild,
                    c.p1_local_decree_ppm("A",region,"state_pop_qualifications_mult"));
            }
            rules.migration_pull_ppm[k]=colonial_migration_pull_ppm(c,region);
            // National amendment and actual domestic IG attraction are
            // receiving-state rates, never additional legal admission rights.
            if(c.is_sovereign_region(region,"A"))
                rules.migration_pull_ppm[k]=phaseb::add_checked(
                    rules.migration_pull_ppm[k],phaseb::add_checked(
                    c.p2_nativist_migration_pull_ppm("A"),
                    c.p3_trait_modifier_ppm("A","state_migration_pull_mult")));
            // Terakoya is a flat education access modifier, not an institutional
            // service multiplier. Apply it only under the active law in an
            // actual sovereign receiving region; do not scale it by school slots.
            if(law("education_system")=="terakoya"&&c.is_sovereign_region(region,"A"))
                rules.direct_school_access_ppm[k]=static_cast<aggregate::Q>(std::llround(
                    phasec::p2_catalog_raw_modifier("law_terakoya","state_education_access_add")*1'000'000.0));
            // Actual domestic IG schooling effects are flat like the
            // detailed demographic path, not institutional reach. A negative
            // rate reduces new access only; it never removes earned literacy.
            if(c.is_sovereign_region(region,"A"))
                rules.direct_school_access_ppm[k]=phaseb::add_checked(
                    rules.direct_school_access_ppm[k],
                    c.p3_trait_modifier_ppm("A","state_education_access_add"));
            // The detailed demographic engine also adds the flat peasant-specific
            // national laws to the same jurisdiction's schooling rate. Reuse
            // those canonical rows in the aggregate's existing peasant cells.
            if(rules.school_open&&c.is_sovereign_region(region,"A")){
                // Active regional social-mobility decrees are direct education
                // access effects, not institution reach or national modifiers.
                rules.direct_school_access_ppm[k]=phaseb::add_checked(
                    rules.direct_school_access_ppm[k],
                    c.p1_local_decree_ppm("A",region,"state_education_access_add"));
                auto access=rules.direct_school_access_ppm[k];
                for(const auto* domain:{"education_system","economic_system"})
                    if(const auto choice=c.p2_selected_law("A",domain))
                        access=phaseb::add_checked(access,static_cast<aggregate::Q>(std::llround(
                            phasec::p2_catalog_raw_modifier(phasec::p2_catalog_canonical_choice(*choice),
                                "state_peasants_education_access_add")*1'000'000.0)));
                rules.peasant_school_access_ppm[k]=access;
            }
            rules.assimilation[k]=c.regional_effect_ppm("A",K::education,"state_assimilation_mult",region);
            rules.conversion[k]=c.regional_effect_ppm("A",K::education,"state_conversion_mult",region);
            for(const auto& p:n.states[k].pop)if(p.id&&p.site<=aggregate::seekers){
                if(c.p2_migration_permitted(p.id,aggregate::regions[1-k]))rules.migration[k]=true;
                else if(p.site==aggregate::subsistence)rules.restricted_peasants=true;
            }
        }
    }
    return rules;
}

// Called inside the same staged transaction as the cabinet, foreign policy
// and Phase B. No secondary economic tick on load or month rollover.
inline void Stage::national_cycle(bool population_only) {
    auto& c=phase_c();
    require(phase_==(population_only?10:8)&&c.aggregate_,"invalid national cycle");
    auto& n=*c.aggregate_;
    auto rules=domestic_rules(c,n,phase_d().state(),population_only);
    rules.transfer_opinion=[&](phaseb::Id from,phaseb::Id to,aggregate::Q count,aggregate::Q before,aggregate::Q prior){
        auto& opinions=c.p3_attitudes_;
        if(auto it=opinions.find(from);it!=opinions.end()){
            auto old=it->second;
            auto& next=opinions[to];
            if(!prior)next=old;
            else{
                const auto blend=[&](int a,int b){return static_cast<int>((prior*a+count*b)/(prior+count));};
                next.radical_ppm=blend(next.radical_ppm,old.radical_ppm);
                next.loyal_ppm=blend(next.loyal_ppm,old.loyal_ppm);
                next.engagement_ppm=blend(next.engagement_ppm,old.engagement_ppm);
            }
            next.slice=to;
            if(count==before)opinions.erase(it);
        }
        for(auto it=c.membership_.lower_bound({from,{}});it!=c.membership_.end()&&it->first.first==from;){
            const auto share=it->second*count/before;
            if(share)c.membership_[{to,it->first.second}]+=share;
            it->second-=share;
            if(!it->second)it=c.membership_.erase(it);else ++it;
        }
    };
    if(population_only){aggregate::population_close(n,c.people_,rules);return;}
    // An isolated counterpart cannot accept ordinary new commodity orders.
    // This is not a blockade or a prohibition on borrowing/paid old cargo.
    rules.partner_trade_closed=!commercial_trade_allowed("A","B");
    for(const auto& [id,war]:diplomacy_.wars){
        (void)id;
        if(!war.active||war.armistice||(war.attacker!="A"&&war.defender!="A"))continue;
        rules.war=true;
        if(war.attacker=="B"||war.defender=="B")rules.closed=true;
    }
    for(const auto& [id,edge]:trade_.transport_edges){
        (void)id;
        if((edge.from==2||edge.to==2)&&naval_blockaded_edge(edge))rules.blockade=true;
    }
    for(const auto& [id,pact]:diplomacy_.treaties){
        (void)id;
        if(!pact.active)continue;
        for(const auto& clause:pact.clauses){
            if(!((clause.obligor=="A"&&clause.beneficiary=="B")||
                 (clause.obligor=="B"&&clause.beneficiary=="A"))||
               clause.effective>c.month()||(clause.expires>=0&&clause.expires<c.month()))continue;
            for(int g=0;g<aggregate::goods;++g)if(clause.good.empty()||clause.good==aggregate::labels[g]){
                if(clause.kind==ClauseKind::trade_embargo)rules.embargo[g]=true;
            }
        }
    }
    // The existing reciprocal exemption predicate also understands
    // daily ratified treaties and legacy single-good treaty records.
    // Do not maintain a conflicting second legal projection.
    for(int g=0;g<aggregate::goods;++g)
        rules.free[g]=exempt("A","B",aggregate::labels[g]);
    // Use the same ratified monthly quota ledger as detailed trade. The
    // aggregate market settles accepted shipments here, not stage-1 requests.
    for(int g=0;g<aggregate::goods;++g){
        rules.import_quota[g]=remaining_trade_quota("B","A",aggregate::labels[g],rules.import_quota[g]);
        rules.export_quota[g]=remaining_trade_quota("A","B",aggregate::labels[g],rules.export_quota[g]);
    }
    const auto& treasury=c.country_treasury("A");
    aggregate::day(n,c.people_,rules,c.cash(treasury));
    for(int g=0;g<aggregate::goods;++g){
        if(n.market[g].imports)
            record_trade_quota_usage("B","A",aggregate::labels[g],n.market[g].imports);
        if(n.market[g].exports)
            record_trade_quota_usage("A","B",aggregate::labels[g],n.market[g].exports);
    }
    // Only the aggregate boundary with the treasury is journaled. Fiscal
    // income excludes new debt, and principal never enters spending.
    const auto& x=n.flow;
    const auto key=[&](const std::string& actor,const std::string& name,AccountType type){
        const auto account=c.account(actor,name);
        if(!c.money_.has_account(account))c.money_.add_account(account,actor,type);
        return account;
    };
    std::vector<Posting> rows;
    const auto transfer=[&](const std::string& from,const std::string& to,
                            const std::string& debit,const std::string& credit,Money amount){
        if(!amount)return;
        rows.push_back({c.account(from,"cash"),0,amount});rows.push_back({debit,amount,0});
        rows.push_back({c.account(to,"cash"),amount,0});rows.push_back({credit,0,amount});
    };
    const auto liability=key(treasury,"national_debt",AccountType::liability);
    const auto asset=key("SECTOR","national_credit",AccountType::asset);
    transfer("SECTOR",treasury,asset,liability,x.raised);
    transfer(treasury,"SECTOR",liability,asset,x.redeemed);
    const auto revenue=[&](const char* name,Money amount){
        transfer("SECTOR",treasury,c.account("SECTOR","expense"),key(treasury,name,AccountType::revenue),amount);
    };
    revenue("revenue",x.receipts()-x.consumption-x.dividend_tax);
    revenue("consumption_tax_revenue",x.consumption);
    revenue("dividend_tax_revenue",x.dividend_tax);
    transfer(treasury,"SECTOR",c.account(treasury,"expense"),c.account("SECTOR","revenue"),x.expenses());
    if(!rows.empty())c.money_.post({c.unique("national"),"daily national clearing",std::move(rows)});
    require(c.cash("SECTOR")==n.money()&&-c.money_.balance(liability)==n.debt(),"unbalanced national settlement");
}
} // namespace vic25::phasegh
