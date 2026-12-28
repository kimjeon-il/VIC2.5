#pragma once
#include "vic25/phase_f.hpp"
#include "vic25/phase_h_front_ai.hpp"
#include "vic25/phase_h_theater_ai.hpp"
#include "vic25/p2_enterprise_ai.hpp"
#include "vic25/day_budget.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace vic25::p0 {

// P0 is an opt-in policy layer over the existing day coordinator. It creates no
// alternate money, inventory, population, diplomatic influence or battle ledger.
// All consequences are ordinary Phase C/D/E/G/H staged events.
using Money=phasec::Money;
using Quantity=vic25::Quantity;
using People=phaseb::People;
using Id=phaseb::Id;

inline Quantity minimum(Quantity a,Quantity b) { return std::min(a,b); }
inline Quantity proportional(Quantity n,std::int32_t day,std::int32_t days) {
    if(n<=0||day<=0||days<28||days>31||day>days)return 0;
    return daily_budget::cumulative(n,day,days);
}
inline Quantity daily_increment(Quantity n,int day,int days) {
    if(n<=0||day<=0||days<28||days>31||day>days)return 0;
    return daily_budget::increment(n,day,days);
}
inline Money times(Money a,Money b) {return phaseb::mul_checked(a,b);}

// A site has one physical capacity across manufacturing, mining and research.
// All three owner policies must see the same already-used monthly allowance.
inline Quantity used_site_capacity(const phased::DomainState& domain,
                                   const std::string& site,std::int64_t month) {
    Quantity used=0;
    for(const auto& run:domain.actual_production_runs) {
        if(run.month!=month)continue;
        const auto& recipe=domain.recipes.at(run.recipe);
        if(recipe.site==site)
            used=phaseb::add_checked(used,
                times(run.batches,recipe.capacity_per_batch));
    }
    for(const auto& [id,source]:domain.resource_sites) {
        (void)id;
        if(source.site==site)
            used=phaseb::add_checked(used,
                times(source.produced_this_month,source.site_service_per_unit));
    }
    for(const auto& evidence:domain.research_evidence) {
        if(evidence.month!=month)continue;
        if(domain.researches.at(evidence.project).lab_site==site)
            used=phaseb::add_checked(used,evidence.units);
    }
    return used;
}

struct Staffing {
    std::string employer,region;
    People wanted{};
    Money monthly_wage{};
    bool require_payroll_wallet{}; // autonomous only; old explicit jobs unchanged
    std::uint8_t minimum_crew_skill{};
    People skilled_posts{};
};
struct Manufacturer {
    std::string recipe;
    Quantity target_inventory{};
    // Optional actual payroll; zero means a legacy employer already pays.
    std::string employee_wallet,treasury_wallet;
    Money wage_per_worker_per_day{};
};
// Autonomous owner supply target: real resource-site output, not a fictional
// world resource stock. Wages, when configured, use the original C ledger.
struct Extractor {
    std::string resource_site;
    Quantity target_inventory{};
    Money wage_per_unit{};
    std::string employee_wallet,treasury_wallet;
};
struct ResearchPolicy {
    std::string project;
    Quantity maximum_daily_work{1};
    // Evidence-backed discipline: military, production, society, or spread.
    // An unclassified project cannot receive a fictional specialty bonus.
    std::string discipline;
};
struct Buyer {
    Id population_slice{};
    std::string household_actor,seller,region,good;
    Quantity units_per_person_per_day{1};
};
// Scenario-defined demand, not a new stock ledger. Priority 0 is essential;
// optional labor_class matches the existing Phase B economic classification.
struct HouseholdBasketRule {
    std::string good, labor_class;
    Quantity units_per_person_per_month{};
    int priority{2};
    bool flexible_heating{}; // explicit fuel-equivalent lots for this scenario
};
// Real owner repair decision, with a strict daily labor/material budget.
// Autonomous credit principal repayment uses the canonical C bank ledger;
 // no separate debt balance or generated repayment funds.
struct DebtService {
    std::string borrower;
    Money minimum_cash_reserve{},max_daily_principal{};
};
struct FacilityMaintenance {
    std::string facility,building_good;
    Quantity max_daily_restoration{1},material_per_unit{1};
    People workers_per_unit{1};
    Money wage_per_worker_per_day{};
    std::string employee_wallet,treasury_wallet;
};
struct Investment {
    std::string construction_project,output_good;
    Money reserve_cash{},minimum_output_price{};
    Quantity maximum_daily_work{1};
};
// A scenario authorizes an ordinary project for an existing public client.
struct PublicConstructionOffer {
    phased::ConstructionProject project;
    phased::IndustryRecipe recipe;
    Money treasury_cash_reserve{};
    bool elected_appropriation{};
    std::string priority_category; // empty: manual scenario offer
    std::string freight_edge; // nonempty: passive route facility, no goods recipe

    [[nodiscard]] const phased::IndustryRecipe* operating_recipe() const {
        return freight_edge.empty()?&recipe:nullptr;
    }
    [[nodiscard]] bool has_capacity_binding(const phasegh::TradeState& trade,
            const phasee::SpatialState& geo) const {
        if(freight_edge.empty())return true;
        const auto edge=trade.transport_edges.find(freight_edge);
        if(edge==trade.transport_edges.end()||edge->second.capacity_site!=project.target_site)
            return false;
        const auto endpoint=[&](auto id) {
            const auto prov=geo.provinces.find(id);
            return prov!=geo.provinces.end()&&prov->second.region==project.region;
        };
        return endpoint(edge->second.from)||endpoint(edge->second.to);
    }
};
// A campaign-supplied blueprint can create a new company and a new type of
// factory even when that region has no commissioned template to copy. The
// project and recipe are saved in D only when an actual funded project starts.
struct IndustryOpportunity {
    std::string id,founder;
    phased::ConstructionProject project;
    phased::IndustryRecipe recipe;
    Money new_firm_equity{},investor_cash_reserve{};
};
struct PoliticalReaction {
    Id population_slice{};
    std::string region,interest_group;
    People max_new_members_per_day{1};
    People max_protesters_per_day{1};
};
// National ballot targets use the country-specific Phase C/E election
// registry. Elections of multiple countries can occur on the same date
// without sharing a seat or voter-count ledger.
struct Election {
    std::string country,incumbent_party,reform_party;
    std::int32_t year{},month{1},day{1};
    People turnout_ppm{900'000};
};
// Player/campaign cabinet choice takes effect the following real day.
struct ParliamentNoConfidence {
    std::string country;
    std::vector<std::string> supporting_parties;
    daily::Date decision_date{};
};
struct GovernmentFormation {
    std::string country, incumbent_head, new_prime, legal_basis;
    std::vector<std::string> ruling_groups, ruling_parties;
    std::int32_t year{},month{1},day{1};
    bool caretaker{};
};
struct ParliamentDissolution {
    std::string contest_id,incumbent_head,legal_basis;
    daily::Date decision_date{},early_poll_date{};
};
struct ElectionTermReform {
    phasec::P4TermAmendment amendment;
    std::string proposer;
    std::vector<std::string> supporting_parties;
    daily::Date decision_date{};
};
enum class LegislativeAction :std::uint8_t {
    introduce, approve, promulgate, approve_upper,
    sign, veto, override_veto, withdraw
};
struct LegislativeOrder {
    daily::Date date{};
    LegislativeAction action{LegislativeAction::introduce};
    phasec::P2Bill bill; // populated for introduction only
    std::string bill_id,head;
    std::vector<std::string> supporting_parties;
    std::vector<std::string> upper_supporting_parties;
};
enum class PoliticalOrderKind : std::uint8_t {
    activate_mandate, cancel_mandate, event_decision, register_lobby
};
struct PoliticalOrder {
    daily::Date date{};
    PoliticalOrderKind kind{PoliticalOrderKind::activate_mandate};
    phasec::P1PoliticalMandate mandate;
    std::string mandate_id,event_id;
    phasec::P1PoliticalEventDecision choice{
        phasec::P1PoliticalEventDecision::acknowledge};
    phasec::P1Lobby lobby;
};
struct CountryAI {
    std::string country,prime_minister,domestic_region,good,domestic_seller;
    Money protect_below_price{};
    Quantity surplus_stock_threshold{};
    std::int64_t protective_tariff_ppm{100'000};
};
// Government strategy rules are scenario inputs, not independent diplomacy,
 // funds or population state. Actual negotiations/dues use existing H/C ledgers.
struct CrisisMandate {
    std::string country,prime_minister;
    Money maximum_cash_settlement{};
    bool accept_claim_withdrawal{true};
    bool mediate_neutral_crises{false};
};
struct OrganizationDuesMandate {
    std::string country,prime_minister,organization;
};
// H autonomous ratification is conditional on real fiscal resources and
// observed treaty obligations; an AI must not invent or sign unknown clauses.
struct TreatyDecisionMandate {
    std::string country,prime_minister;
    Money maximum_new_fiscal_obligation{};
    bool allow_trade_constraints{};
    bool allow_military_commitments{};
    bool allow_territorial_cession{};
    // A scenario may assign a standing AI policy to the office. Named
    // personal mandates retain the original strict incumbent check.
    bool follow_executive{};
};
struct CouncilMemberRule {
    std::string country,prime_minister;
    Money minimum_free_treasury_for_yes{};
};
struct CouncilDecisionMandate {
    std::string organization,decision_id,subject,proposer,prime_minister;
    std::vector<CouncilMemberRule> member_rules;
};
struct SovereignFinancing {
    std::string country,investor;
    Money target_treasury_liquidity{},investor_reserve{};
    Money max_daily_bond_issue{},max_total_bond_principal{};
    int annual_coupon_ppm{};
    std::int64_t maturity_days{};
};
struct PublicBudgetProgram {
    std::string country,recipient;
    Money daily_spending_limit{},treasury_cash_reserve{};
};
// Opt-in scenario currency units per already retired person per day.
// Not a historical calibration or a conversion of the catalog's welfare-rate modifier.
struct OldAgePensionProgram {
    std::string country;
    Money daily_per_retired_person{};
};

// These bids represent real agents willing to buy bankrupt property. Assets
// are transferred only with actual existing C cash, never at an invented price.
// One national cash budget and bounded competitive bond auction. Quotes are
// actual buyer mandates; an unclaimed issue cannot create treasury deposits.
struct NationalBudgetEnvelope {
    std::string country;
    Money reserve_cash{},maximum_daily_spending{},target_cash{};
    Money maximum_daily_new_bonds{},maximum_total_bond_principal{};
    int minimum_coupon_ppm{},maximum_coupon_ppm{};
    std::int64_t maturity_days{};
    bool offer_to_operating_firms{true};
    bool finance_real_public_services{true};
};
struct BondBuyerOrder {
    std::string country,buyer;
    Money max_daily_subscription{},cash_reserve{};
    int minimum_coupon_ppm{};
};
struct BondSecondaryAsk {
    std::string order_id,bond_id,seller;
    Money face_units{};
    int minimum_price_ppm{1'000'000};
};
struct BondSecondaryBid {
    std::string order_id,bond_id,buyer;
    Money max_face_units{};
    int maximum_price_ppm{1'000'000};
};
struct LiquidationStockBid {
    std::string firm,buyer,region,good;
    Quantity maximum_daily_units{};
    Money maximum_unit_price{};
};
struct LiquidationFactoryBid {
    std::string site,buyer;
    Money actual_bid_price{};
};
struct Engagement {
    std::string attacker,defender,region;
    Id attacker_slice{},defender_slice{};
    // Scenario terrain is a bounded, explicit input, NOT fabricated GIS data.
    std::int64_t defender_terrain_ppm{1'000'000};
};

struct Policies {
    std::vector<Staffing> staffing;
    std::vector<Manufacturer> manufacturers;
    std::vector<Extractor> extractors;
    std::vector<ResearchPolicy> researches;
    std::vector<FacilityMaintenance> maintenance;
    std::vector<DebtService> debt_service;
    std::vector<Buyer> buyers;
    std::vector<Investment> investments;
    std::vector<PoliticalReaction> political_reactions;
    std::vector<Election> elections;
    std::vector<CountryAI> countries;
    std::vector<CrisisMandate> crisis_mandates;
    std::vector<OrganizationDuesMandate> organization_dues;
    std::vector<TreatyDecisionMandate> treaty_ratifications;
    std::vector<CouncilDecisionMandate> council_decisions;
    std::vector<phasef::FreightLane> freight_lanes;
    std::vector<Engagement> engagements;
    // Optional AI defaults follow the original aggregate-initialization
    // fields, preserving the source layout of old campaign policy fixtures.
    int autonomous_tax_step_ppm{5'000};
    int autonomous_tax_ceiling_ppm{300'000};
    Quantity daily_food_units_per_person{1};
    Quantity monthly_clothing_units_per_person{1};
    std::vector<SovereignFinancing> sovereign_financing;
    std::vector<PublicBudgetProgram> public_budget;
    bool allow_endogenous_factory_expansion{true};
    Money autonomous_factory_cash_reserve{};
    bool allow_endogenous_crisis_wars{true};
    bool allow_operational_battle_ai{true};
    bool allow_autonomous_war_peace{true};
    std::vector<LiquidationStockBid> liquidation_stock_bids;
    std::vector<LiquidationFactoryBid> liquidation_factory_bids;
    bool retire_bank_debt_after_wages{true};
    bool allow_market_liquidation_of_real_stock{true};
    bool allow_autonomous_army_resupply{true};
    bool auto_national_budgets_from_actual_services{true};
    std::vector<NationalBudgetEnvelope> national_budget_envelopes;
    std::vector<BondBuyerOrder> bond_buyer_orders;
    std::vector<BondSecondaryAsk> bond_secondary_asks;
    std::vector<BondSecondaryBid> bond_secondary_bids;
    bool allow_autonomous_recipe_comparison{true};
    // Optional secured G contracts are scenario inputs. Ordinary C bank
    // investment loans, repayments and outstanding G obligations are separate.
    bool allow_collateralized_enterprise_credit{false};
    std::vector<GovernmentFormation> government_formations; // append-only
    std::vector<ParliamentNoConfidence> no_confidence_votes;
    std::vector<ParliamentDissolution> dissolutions;
    std::vector<ElectionTermReform> election_term_reforms;
    std::vector<LegislativeOrder> legislative_orders; // append-only
    std::set<std::string> player_controlled_countries; // never autonomously governed
    std::vector<PoliticalOrder> political_orders; // date-scoped lawful P1 commands
    // Optional demand classes and autonomous hiring; old campaign aggregates
    // remain source compatible because new fields are append-only.
    std::vector<HouseholdBasketRule> household_basket;
    bool observe_household_need_settlements{false};
    bool allow_endogenous_staffing{true};
    Money staffing_cash_reserve{};
    bool allow_endogenous_investment_credit{true};
    bool allow_endogenous_debt_repayment{true};
    bool allow_endogenous_input_procurement{true};
    phasec::IntegratedWorld::BankCreditRule bank_credit_rule{};
    std::vector<phasegh::MerchantOffice> merchant_offices;
    std::vector<IndustryOpportunity> industry_opportunities;
    // Per-country military programmes are persistent Phase C strategic policy.
    // P0 only executes lawful procurement/training/personnel orders each day.
    bool allow_autonomous_peacetime_military_ai{true};
    // All theater decisions are delegated; manual ground battles remain
    // optional scenario overrides, not required user micro-management.
    bool allow_autonomous_naval_air_ai{true};
    std::vector<PublicConstructionOffer> public_construction_offers;
    std::vector<OldAgePensionProgram> old_age_pensions;
    // New ordinary campaigns opt in without changing older saved policies.
    bool gate_local_input_procurement_by_production{false};
    // Optional native-day target for an existing standing trade route.
    std::map<std::string,Quantity> standing_route_stock_targets;
    // Per-country ceiling for paid public construction work, separate from
    // operating services. Omission preserves existing scenario behavior.
    std::map<std::string,Money> public_construction_daily_caps;
    std::map<std::string,std::vector<std::string>> public_construction_priorities;
    // Opening reserve supplied by a scenario for each eligible private
    // company. Old scenarios remain unchanged without this native policy.
    std::map<std::string,Money> registered_dividend_reserves;
    std::map<std::string,std::string> job_migration_markets;
    bool adaptive_households{false};
    void validate() const {
        for(const auto& [region,market]:job_migration_markets)
            if(region.empty()||market.empty())
                throw std::invalid_argument("invalid job migration market assignment");
        for(const auto& [firm,reserve]:registered_dividend_reserves)
            if(firm.empty()||reserve<0)
                throw std::invalid_argument("invalid registered company dividend reserve");
        for(const auto& [country,priorities]:public_construction_priorities) {
            if(country.empty())throw std::invalid_argument("P0_INVALID_PUBLIC_CONSTRUCTION_PRIORITIES");
            std::set<std::string> seen;
            for(const auto& category:priorities)
                if(category.empty()||!seen.insert(category).second)
                    throw std::invalid_argument("P0_INVALID_PUBLIC_CONSTRUCTION_PRIORITIES");
        }
        for(const auto& [country,cap]:public_construction_daily_caps)
            if(country.empty()||cap<0)
                throw std::invalid_argument("P0_INVALID_PUBLIC_CONSTRUCTION_DAILY_CAP");
        if(autonomous_tax_step_ppm<0||autonomous_tax_step_ppm>1'000'000||
           autonomous_tax_ceiling_ppm<0||
           autonomous_tax_ceiling_ppm>1'000'000||
           daily_food_units_per_person<0||
           monthly_clothing_units_per_person<0 ||
           autonomous_factory_cash_reserve<0||staffing_cash_reserve<0)
            throw std::invalid_argument("P0_INVALID_AUTONOMOUS_FISCAL_RULE");
        for(const auto& [route,target]:standing_route_stock_targets)
            if(route.empty()||target<=0)
                throw std::invalid_argument("P0_INVALID_STANDING_ROUTE_TARGET");
        std::set<std::pair<std::string,std::string>> seen_merchant_offices;
        for(const auto& merchant:merchant_offices)
            if(merchant.trader.empty()||merchant.market_region.empty()||
               merchant.maximum_daily_units<=0||
               merchant.minimum_cash_reserve<0||
               merchant.minimum_margin_ppm<0||
               merchant.minimum_margin_ppm>1'000'000||
               !seen_merchant_offices.insert({
                  merchant.trader,merchant.market_region}).second)
                throw std::invalid_argument("P0_INVALID_MERCHANT_OFFICE");
        std::set<std::string> unique_industry_opportunities;
        for(const auto& opportunity:industry_opportunities) {
            const auto& p=opportunity.project;
            const auto& r=opportunity.recipe;
            if(opportunity.id.empty()||opportunity.id.find(':')!=std::string::npos||
               !unique_industry_opportunities.insert(opportunity.id).second||
               p.region.empty()||p.contractor.empty()||
               p.material_good.empty()||p.work_required<=0||
               p.cash_price_per_work<=0||p.material_per_work<=0||
               p.workers_per_work<=0||p.target_capacity<=0||
               r.inputs.empty()||r.outputs.empty()||
               opportunity.new_firm_equity<0||
               opportunity.investor_cash_reserve<0||
               (opportunity.new_firm_equity>0&&opportunity.founder.empty())||
               (opportunity.new_firm_equity==0&&p.client.empty()))
                throw std::invalid_argument("P0_INVALID_INDUSTRY_OPPORTUNITY");
        }
        std::set<std::string> offer_ids;
        std::map<std::string,bool> offer_treasuries;
        std::set<std::string> offer_sites,offer_recipes;
        for(const auto& offer:public_construction_offers) {
            const auto& p=offer.project;
            const auto& r=offer.recipe;
            const bool categorized=!offer.priority_category.empty()&&!offer.elected_appropriation;
            const auto [treasury,fresh]=offer_treasuries.try_emplace(p.client,categorized);
            const auto invalid=[](const auto& item){return item.good.empty()||item.per_unit<=0;};
            const bool has_recipe=offer.operating_recipe()!=nullptr;
            const bool invalid_operation=has_recipe?
                (r.id.empty()||r.site!=p.target_site||r.inputs.empty()||r.outputs.empty()||
                 r.workers_per_batch<=0||r.capacity_per_batch<=0||!r.tech_id.empty()||
                 r.needs_retrofit||r.requires_same_stage_nonstorable_energy||
                 std::any_of(r.inputs.begin(),r.inputs.end(),invalid)||
                 std::any_of(r.outputs.begin(),r.outputs.end(),invalid)||
                 std::any_of(r.byproducts.begin(),r.byproducts.end(),invalid)||
                 !offer_recipes.insert(r.id).second):
                (offer.elected_appropriation||!r.id.empty()||!r.site.empty()||
                 !r.inputs.empty()||!r.outputs.empty()||!r.byproducts.empty());
            if(p.id.empty()||p.id.starts_with("AUTO:")||p.client.empty()||
               p.contractor.empty()||p.contractor==p.client||p.region.empty()||
               p.material_good.empty()||p.target_site.empty()||
               !offer_ids.insert(p.id).second||
               (offer.elected_appropriation&&!offer.priority_category.empty())||
               (!fresh&&!(treasury->second&&categorized))||
               !offer_sites.insert(p.target_site).second||invalid_operation||
               p.work_required<=0||p.material_per_work<=0||p.workers_per_work<=0||
               p.target_capacity<=0||p.cash_price_per_work<=0||
               p.work_required>std::numeric_limits<Money>::max()/p.cash_price_per_work||
               p.permit_required||p.inspection_required||p.allow_accrued_invoice_commission||
               p.ready||p.commissioned||p.ready_month!=-1||p.planned_work!=0||
               p.accepted_work!=0||p.paid_work!=0||p.capitalized_work!=0||p.capitalized_value!=0||
               offer.treasury_cash_reserve<0||
               std::any_of(investments.begin(),investments.end(),[&](const auto& investment) {
                   return investment.construction_project==p.id;
               }))
                throw std::invalid_argument("P0_INVALID_PUBLIC_CONSTRUCTION_OFFER");
        }
        std::set<std::pair<std::string,std::string>> unique_needs;
        for(const auto& rule:household_basket)
            if(rule.good.empty()||rule.units_per_person_per_month<0||
               rule.priority<0||rule.priority>5||
               (rule.flexible_heating&&rule.good!="coal"&&rule.good!="wood")||
               !unique_needs.insert({rule.good,rule.labor_class}).second)
                throw std::invalid_argument("P0_INVALID_HOUSEHOLD_BASKET");
        std::set<std::string> seen_firms,seen_projects,seen_countries;
        std::set<std::string> financed_countries;
        for(const auto& b:sovereign_financing)
            if(b.country.empty()||b.investor.empty()||
               !financed_countries.insert(b.country).second||
               b.target_treasury_liquidity<0||b.investor_reserve<0||
               b.max_daily_bond_issue<=0||b.max_total_bond_principal<=0||
               b.annual_coupon_ppm<0||b.annual_coupon_ppm>1'000'000||
               b.maturity_days<=0)
                throw std::invalid_argument("P0_INVALID_SOVEREIGN_FINANCING");
        std::set<std::string> pension_countries;
        for(const auto& p:old_age_pensions)
            if(p.country.empty()||p.daily_per_retired_person<=0||
               !pension_countries.insert(p.country).second)
                throw std::invalid_argument("P0_INVALID_OLD_AGE_PENSION");
        std::set<std::pair<std::string,std::string>> budget_programs;
        for(const auto& p:public_budget)
            if(p.country.empty()||p.recipient.empty()||
               p.daily_spending_limit<=0||p.treasury_cash_reserve<0||
               !budget_programs.insert({p.country,p.recipient}).second)
                throw std::invalid_argument("P0_INVALID_PUBLIC_PROGRAM");
        std::set<std::tuple<std::string,std::string,std::string,std::string>>
            unique_liquidation_lots;
        for(const auto& b:liquidation_stock_bids)
            if(b.firm.empty()||b.buyer.empty()||b.firm==b.buyer||
               b.region.empty()||b.good.empty()||b.maximum_daily_units<=0||
               b.maximum_unit_price<=0||
               !unique_liquidation_lots.insert(
                    {b.firm,b.buyer,b.region,b.good}).second)
                throw std::invalid_argument("P0_INVALID_LIQUIDATION_GOODS_BID");
        std::set<std::string> unique_liquidation_sites;
        for(const auto& b:liquidation_factory_bids)
            if(b.site.empty()||b.buyer.empty()||b.actual_bid_price<=0||
               !unique_liquidation_sites.insert(b.site).second)
                throw std::invalid_argument("P0_INVALID_LIQUIDATION_SITE_BID");
        std::set<std::string> unique_national_budgets;
        for(const auto& b:national_budget_envelopes)
            if(b.country.empty()||
               financed_countries.contains(b.country)||
               !unique_national_budgets.insert(b.country).second||
               b.reserve_cash<0||b.maximum_daily_spending<0||
               b.target_cash<0||b.maximum_daily_new_bonds<=0||
               b.maximum_total_bond_principal<=0||
               b.minimum_coupon_ppm<0||b.maximum_coupon_ppm<0||
               b.minimum_coupon_ppm>b.maximum_coupon_ppm||
               b.maximum_coupon_ppm>1'000'000||b.maturity_days<=0)
                throw std::invalid_argument("P0_INVALID_NATIONAL_BUDGET");
        std::set<std::pair<std::string,std::string>> unique_bond_orders;
        for(const auto& order:bond_buyer_orders)
            if(order.country.empty()||order.buyer.empty()||
               order.max_daily_subscription<=0||order.cash_reserve<0||
               order.minimum_coupon_ppm<0||order.minimum_coupon_ppm>1'000'000||
               !unique_bond_orders.insert({order.country,order.buyer}).second)
                throw std::invalid_argument("P0_INVALID_BOND_MARKET_ORDER");
        std::set<std::string> seen_bond_secondary_orders;
        for(const auto& order:bond_secondary_asks)
            if(order.order_id.empty()||
               order.order_id.find(':')!=std::string::npos||
               !seen_bond_secondary_orders.insert("ASK:"+order.order_id).second||
               order.bond_id.empty()||order.seller.empty()||
               order.face_units<=0||order.minimum_price_ppm<=0||
               order.minimum_price_ppm>5'000'000)
                throw std::invalid_argument("P0_INVALID_SECONDARY_ASK");
        for(const auto& order:bond_secondary_bids)
            if(order.order_id.empty()||
               order.order_id.find(':')!=std::string::npos||
               !seen_bond_secondary_orders.insert("BID:"+order.order_id).second||
               order.bond_id.empty()||order.buyer.empty()||
               order.max_face_units<=0||order.maximum_price_ppm<=0||
               order.maximum_price_ppm>5'000'000)
                throw std::invalid_argument("P0_INVALID_SECONDARY_BID");
        std::set<std::pair<Id,std::string>> seen_pop_goods;
        std::set<std::string> engaged;
        for(const auto& f:manufacturers)
            if(f.recipe.empty() || f.target_inventory<0 ||
               f.wage_per_worker_per_day<0 || !seen_firms.insert(f.recipe).second ||
               (f.wage_per_worker_per_day>0 &&
                (f.employee_wallet.empty()||f.treasury_wallet.empty())))
                throw std::invalid_argument("P0_INVALID_MANUFACTURER");
        std::set<std::string> extraction_ids;
        for(const auto& e:extractors)
            if(e.resource_site.empty()||e.target_inventory<=0||
               e.wage_per_unit<0||
               (e.wage_per_unit>0&&
                (e.employee_wallet.empty()||e.treasury_wallet.empty()))||
               !extraction_ids.insert(e.resource_site).second)
                throw std::invalid_argument("P0_INVALID_EXTRACTOR");
        std::set<std::string> research_ids;
        for(const auto& r:researches)
            if(r.project.empty()||r.maximum_daily_work<=0||
               !research_ids.insert(r.project).second)
                throw std::invalid_argument("P0_INVALID_RESEARCH_POLICY");
        for(const auto& s:staffing)
            if(s.employer.empty()||s.region.empty()||s.wanted<0||s.monthly_wage<0||
               s.skilled_posts<0||s.skilled_posts>s.wanted||s.minimum_crew_skill>100)
                throw std::invalid_argument("P0_INVALID_STAFFING");
        std::set<std::string> maintained_sites;
        for(const auto& m:maintenance)
            if(m.facility.empty()||m.building_good.empty()||
               m.max_daily_restoration<=0||m.material_per_unit<=0||
               m.workers_per_unit<=0||m.wage_per_worker_per_day<0||
               (m.wage_per_worker_per_day>0&&
                (m.employee_wallet.empty()||m.treasury_wallet.empty()))||
               !maintained_sites.insert(m.facility).second)
                throw std::invalid_argument("P0_INVALID_MAINTENANCE_POLICY");
        std::set<std::string> debt_borrowers;
        for(const auto& credit:debt_service)
            if(credit.borrower.empty()||credit.minimum_cash_reserve<0||
               credit.max_daily_principal<=0||
               !debt_borrowers.insert(credit.borrower).second)
                throw std::invalid_argument("P0_INVALID_DEBT_SERVICE");
        for(const auto& b:buyers)
            if(!b.population_slice||b.household_actor.empty()||b.seller.empty()||
               b.region.empty()||b.good.empty()||b.units_per_person_per_day<=0||
               !seen_pop_goods.insert({b.population_slice,b.good}).second)
                throw std::invalid_argument("P0_INVALID_BUYER");
        for(const auto& i:investments)
            if(i.construction_project.empty()||i.output_good.empty()||
               i.reserve_cash<0||i.minimum_output_price<=0||
               i.maximum_daily_work<=0||!seen_projects.insert(i.construction_project).second)
                throw std::invalid_argument("P0_INVALID_INVESTMENT");
        for(const auto& p:political_reactions)
            if(!p.population_slice||p.region.empty()||p.interest_group.empty()||
               p.max_new_members_per_day<0||p.max_protesters_per_day<0)
                throw std::invalid_argument("P0_INVALID_POLITICS");
        std::set<std::tuple<std::string,int,int>> election_months;
        std::set<std::tuple<std::string,int,int,int>> government_decision_days;
        for(const auto& change:government_formations) {
            if(change.country.empty()||change.incumbent_head.empty()||
               change.new_prime.empty()||change.legal_basis.empty()||
               !government_decision_days.insert({change.country,change.year,
                                                 change.month,change.day}).second)
                throw std::invalid_argument("P0_INVALID_P1_GOVERNMENT_FORMATION");
            (void)daily::to_day_index({change.year,change.month,change.day});
        }
        std::set<std::pair<std::string,daily::DayIndex>> dissolution_decisions;
        for(const auto& action:dissolutions) {
            if(action.contest_id.empty()||action.incumbent_head.empty()||
               action.legal_basis.empty()||
               daily::to_day_index(action.early_poll_date)<=
                   daily::to_day_index(action.decision_date)||
               !dissolution_decisions.insert({
                   action.contest_id,daily::to_day_index(action.decision_date)
               }).second)
                throw std::invalid_argument("P0_INVALID_P4_DISSOLUTION");
        }
        std::set<std::string> reform_targets;
        for(const auto& reform:election_term_reforms)
            if(reform.proposer.empty()||
               reform.amendment.contest_id.empty()||
               !reform_targets.insert(reform.amendment.contest_id).second||
               reform.amendment.effective_day<=
                   daily::to_day_index(reform.decision_date))
                throw std::invalid_argument("P0_INVALID_P4_TERM_REFORM");
        std::set<std::pair<daily::DayIndex,std::string>> confidence_motions;
        for(const auto& motion:no_confidence_votes) {
            if(motion.country.empty()||motion.supporting_parties.empty()||
               !confidence_motions.insert(
                   {daily::to_day_index(motion.decision_date),motion.country}).second)
                throw std::invalid_argument("P0_INVALID_NO_CONFIDENCE_MOTION");
        }
        std::set<std::tuple<daily::DayIndex,std::string,LegislativeAction>>
            p2_legislative_events;
        for(const auto& order:legislative_orders) {
            const auto day=daily::to_day_index(order.date);
            const auto bill_id=(order.action==LegislativeAction::introduce)?
                order.bill.id:order.bill_id;
            if(bill_id.empty()||
               static_cast<unsigned>(order.action)>
                   static_cast<unsigned>(LegislativeAction::withdraw)||
               !p2_legislative_events.insert({day,bill_id,order.action}).second||
               (order.action==LegislativeAction::introduce&&
                (order.bill.proposer.empty()||order.bill.country.empty()))||
               ((order.action==LegislativeAction::promulgate||
                 order.action==LegislativeAction::sign||
                 order.action==LegislativeAction::veto)&&order.head.empty())||
               (order.action==LegislativeAction::override_veto&&
                 order.supporting_parties.empty()))
                throw std::invalid_argument("P0_INVALID_P2_LEGISLATIVE_ORDER");
        }
        for(const auto& e:elections)
            if(e.country.empty()||e.incumbent_party.empty()||e.reform_party.empty()||
               e.incumbent_party==e.reform_party||e.year<1||e.year>9999||
               e.month<1||e.month>12||e.day<1||
               e.day>daily::days_in_month(e.year,e.month)||
               e.turnout_ppm<0||e.turnout_ppm>1'000'000||
               !election_months.insert({e.country,e.year,e.month}).second)
                throw std::invalid_argument("P0_INVALID_COUNTRY_ELECTION");
        for(const auto& c:countries)
            if(c.country.empty()||c.prime_minister.empty()||
               c.domestic_region.empty()||c.good.empty()||
               c.domestic_seller.empty()||c.protect_below_price<=0||
               c.protective_tariff_ppm<0||c.protective_tariff_ppm>1'000'000||
               !seen_countries.insert(c.country+":"+c.good).second)
                throw std::invalid_argument("P0_INVALID_COUNTRY_AI");
        std::set<std::string> crisis_countries;
        for(const auto& mandate:crisis_mandates)
            if(mandate.country.empty()||mandate.prime_minister.empty()||
               mandate.maximum_cash_settlement<0||
               !crisis_countries.insert(mandate.country).second)
                throw std::invalid_argument("P0_INVALID_CRISIS_MANDATE");
        std::set<std::pair<std::string,std::string>> dues_members;
        for(const auto& mandate:organization_dues)
            if(mandate.country.empty()||mandate.prime_minister.empty()||
               mandate.organization.empty()||
               !dues_members.insert({mandate.organization,mandate.country}).second)
                throw std::invalid_argument("P0_INVALID_DUES_MANDATE");
        std::set<std::string> treaty_countries;
        for(const auto& m:treaty_ratifications)
            if(m.country.empty()||m.prime_minister.empty()||
               m.maximum_new_fiscal_obligation<0||
               !treaty_countries.insert(m.country).second)
                throw std::invalid_argument("P0_INVALID_TREATY_DECISION");
        std::set<std::pair<std::string,std::string>> council_ids;
        for(const auto& m:council_decisions) {
            if(m.organization.empty()||m.decision_id.empty()||
               m.subject.empty()||m.proposer.empty()||
               m.prime_minister.empty()||m.member_rules.empty()||
               !council_ids.insert({m.organization,m.decision_id}).second)
                throw std::invalid_argument("P0_INVALID_COUNCIL_DECISION");
            std::set<std::string> members;
            for(const auto& member:m.member_rules)
                if(member.country.empty()||member.prime_minister.empty()||
                   member.minimum_free_treasury_for_yes<0||
                   !members.insert(member.country).second)
                    throw std::invalid_argument("P0_INVALID_COUNCIL_MEMBER");
            if(!members.contains(m.proposer))
                throw std::invalid_argument("P0_MISSING_COUNCIL_PROPOSER");
        }
        std::set<std::string> freight_ids;
        for(const auto& f:freight_lanes) {
            phasef::validate(f);
            if(!freight_ids.insert(f.id).second)
                throw std::invalid_argument("P0_DUPLICATE_AUTONOMOUS_FREIGHT");
        }
        for(const auto& b:engagements) {
            if(b.attacker.empty()||b.defender.empty()||
               b.attacker==b.defender||b.region.empty()||
               !b.attacker_slice||!b.defender_slice||
               b.attacker_slice==b.defender_slice||
               b.defender_terrain_ppm<500'000||
               b.defender_terrain_ppm>2'000'000||
               !engaged.insert(b.attacker).second||
               !engaged.insert(b.defender).second)
                throw std::invalid_argument("P0_INVALID_ENGAGEMENT");
        }
    }
};

// Market names are physical goods, not aliases in the inventory ledger.
inline bool staple_food(std::string_view good) {
    return good=="food"||good=="groceries";
}
inline bool staple_clothing(std::string_view good) {
    return good=="clothing"||good=="clothes";
}
inline const char* default_staple(const phasec::IntegratedWorld* markets,
                                  const std::string& region,
                                  const char* legacy,const char* industry) {
    // Market registration is fixed after seeding. Do not switch the
    // default between production forecasts and purchases when stock moves.
    if(markets && !markets->has_market(region,legacy) &&
                  markets->has_market(region,industry))return industry;
    return legacy;
}
// Forecast and actual purchase use precisely the same real POP demand rules.
// An explicit basket or buyer replaces the default of its staple family only
// for the matching cohort. Configured orders still keep their exact good IDs.
using HouseholdNeedKey=std::tuple<std::string,Id,std::string>;
struct HouseholdNeedAmount {
    int priority{};
    Quantity quantity{};
    Quantity flexible_food{},fabric_allowance{},flexible_heat{};
};
inline const char* preferred_basic_food(const phasec::IntegratedWorld* markets,
                                       const std::string& region) {
    if(markets && markets->has_market(region,"food") &&
                  markets->has_market(region,"groceries") &&
                  markets->household_purchase_unit_quote(region,"groceries")<
                  markets->household_purchase_unit_quote(region,"food"))return "groceries";
    return default_staple(markets,region,"food","groceries");
}
inline const char* other_basic_food(std::string_view good) {
    return good=="food"?"groceries":"food";
}
inline Quantity available_household_offer(
    const phasec::IntegratedWorld& c,
    const phasec::IntegratedWorld::MarketSellerIndex& sellers,
    const std::string& region,const std::string& good,Quantity limit) {
    const auto it=sellers.find({region,good});
    if(it==sellers.end())return 0;
    Quantity available=0;
    for(const auto& seller:it->second) {
        available+=std::min(limit-available,
            c.phase_d_material_available(seller,region,good));
        if(available==limit)break;
    }
    return available;
}
inline std::map<HouseholdNeedKey,HouseholdNeedAmount>
household_daily_needs(
    const phaseb::World& people,int day,int days,
    Quantity food_per_day,Quantity clothing_per_month,
    const std::vector<HouseholdBasketRule>& basket,
    const std::set<std::pair<Id,std::string>>& explicit_goods={},
    const phasec::IntegratedWorld* markets=nullptr,bool adaptive=false) {
    std::map<HouseholdNeedKey,HouseholdNeedAmount> needs;
    // Consolidate applicable slices of a household before daily integer
    // division. Partitioning a population must not reduce its fabric cap.
    std::map<HouseholdNeedKey,Quantity> flexible_clothing_monthly;
    std::map<std::string,std::pair<const char*,const char*>> staple_choices;
    for(const auto& [slice_id,pop]:people.slices()) {
        if(pop.count<=0)continue;
        const auto& demo=people.demographic(pop.key.demographic);
        const auto& econ=people.economic(pop.key.economic);
        const auto add=[&](const std::string& good,Quantity units,int priority,bool flexible=false) {
            if(units<=0||explicit_goods.contains({slice_id,good}))return;
            auto& need=needs[{demo.region,pop.key.household,good}];
            if(need.quantity==0)need.priority=priority;
            else need.priority=std::min(need.priority,priority);
            need.quantity=phaseb::add_checked(need.quantity,units);
            if(flexible)need.flexible_food=phaseb::add_checked(need.flexible_food,units);
        };
        bool custom_food=explicit_goods.contains({slice_id,"food"})||
                         explicit_goods.contains({slice_id,"groceries"});
        bool custom_clothing=explicit_goods.contains({slice_id,"clothing"})||
                             explicit_goods.contains({slice_id,"clothes"});
        for(const auto& rule:basket) {
            if(!rule.labor_class.empty()&&rule.labor_class!=econ.labor_class)
                continue;
            // A class-specific rule overrides its universal fallback.
            if(rule.labor_class.empty()&&
               std::any_of(basket.begin(),basket.end(),
                   [&](const HouseholdBasketRule& specific) {
                       return specific.good==rule.good &&
                              !specific.labor_class.empty() &&
                              specific.labor_class==econ.labor_class;
                   }))continue;
            if(staple_food(rule.good))custom_food=true;
            if(staple_clothing(rule.good))custom_clothing=true;
            const auto amount=daily_increment(
                times(pop.count,rule.units_per_person_per_month),day,days);
            if(rule.flexible_heating&&markets&&amount>0&&
               !explicit_goods.contains({slice_id,"coal"})&&
               !explicit_goods.contains({slice_id,"wood"})&&
               markets->has_market(demo.region,"coal")&&markets->has_market(demo.region,"wood")) {
                const std::string fuel=markets->household_purchase_unit_quote(demo.region,"wood")<
                    markets->household_purchase_unit_quote(demo.region,"coal")?"wood":"coal";
                add(fuel,amount,rule.priority);
                auto& flexible=needs[{demo.region,pop.key.household,fuel}].flexible_heat;
                flexible=phaseb::add_checked(flexible,amount);
            } else add(rule.good,amount,rule.priority);
        }
        if(adaptive&&markets&&markets->has_market(demo.region,"furniture")&&
           std::none_of(basket.begin(),basket.end(),[&](const auto& rule) {
               return rule.good=="furniture"&&
                   (rule.labor_class.empty()||rule.labor_class==econ.labor_class);
           }))
            add("furniture",times(pop.count,markets->household_grade(pop.key.household)),3);
        if(!custom_food||!custom_clothing) {
            const auto [it,added]=staple_choices.try_emplace(demo.region);
            if(added)it->second={
                preferred_basic_food(markets,demo.region),
                default_staple(markets,demo.region,"clothing","clothes")};
            if(!custom_food)add(it->second.first,times(pop.count,food_per_day),0,true);
            if(!custom_clothing&&clothing_per_month>0) {
                const auto monthly=times(pop.count,clothing_per_month);
                if(markets&&markets->has_market(demo.region,"fabric")&&
                            !markets->has_market(demo.region,"clothing")) {
                    auto& total=flexible_clothing_monthly[
                        {demo.region,pop.key.household,"clothes"}];
                    total=phaseb::add_checked(total,monthly);
                } else {
                    add(it->second.second,daily_increment(monthly,day,days),1);
                }
            }
        }
    }
    for(const auto& [key,monthly]:flexible_clothing_monthly) {
        const auto due=daily_increment(monthly,day,days);
        if(due<=0)continue;
        const auto before=proportional(monthly,day-1,days);
        const auto through=phaseb::add_checked(before,due);
        auto& need=needs[key];
        need.priority=need.quantity==0?1:std::min(need.priority,1);
        need.quantity=phaseb::add_checked(need.quantity,due);
        // Every other ordinary clothing unit can be covered by fabric.
        // Integer fractions have no separate stock, debt, or save fields.
        need.fabric_allowance=through/2-before/2;
    }
    return needs;
}

inline Money regional_monthly_wage(const phasec::IntegratedWorld& c,
                                  const std::string& region,
                                  Quantity food_per_day,int days) {
    std::vector<Money> observed;
    for(const auto& [slice,job]:c.people().jobs()) {
        if(job.count<=0||job.wage_per_month<=0)continue;
        const auto& pop=c.people().slice(slice);
        if(c.people().demographic(pop.key.demographic).region==region)
            observed.push_back(job.wage_per_month);
    }
    Money wage=0;
    if(!observed.empty()) {
        std::sort(observed.begin(),observed.end());
        wage=observed[observed.size()/2];
    } else if(food_per_day>0) {
        // No invented historical wage: a transparent subsistence-price proxy
        // is used only when the region actually has a quoted food market.
        const auto* good=default_staple(&c,region,"food","groceries");
        if(c.has_market(region,good))
            wage=times(times(c.market(region,good).price,food_per_day),days);
    }
    return wage;
}

// Contract wage is an economic cost even when payroll is scheduled outside
// the manufacture command. Conservative highest rate prevents firms from
// treating unpaid or omitted payroll as zero-cost labor.
inline Money actual_daily_worker_wage(const phasec::IntegratedWorld& c,
                                      const std::string& employer,
                                      int day,int days) {
    Money highest=0;
    for(const auto& [slice,job]:c.people().jobs()) {
        (void)slice;
        if(job.employer!=employer||job.count<=0||
           job.wage_per_month<=0)continue;
        highest=std::max(highest,
                         daily_increment(job.wage_per_month,day,days));
    }
    return highest;
}

// Use the exact daily share of the nominal monthly contract when deciding
// if ordinary local operations can cover their costs. No booked payroll
// changes: the contract still settles in actual integer cash each day.
inline Money highest_monthly_contract_wage(const phasec::IntegratedWorld& c,
                                            const std::string& employer) {
    Money highest=0;
    for(const auto& [slice,job]:c.people().jobs()) {
        (void)slice;
        if(job.employer==employer&&job.count>0)
            highest=std::max(highest,job.wage_per_month);
    }
    return highest;
}
// Inputs and revenue are posted in integer currency. Subtracting the
// floor of the aggregate exact wage share from revenue - 1 is equivalent
// to requiring a strictly positive margin; the cash reserve is separate.
inline Money projected_operating_input_budget(Money revenue,People workers,
        Money explicit_daily_wage,Money monthly_contract_wage,int days) {
    if(revenue<=0)return -1;
    const Money budget=revenue-1;
    if(workers<=0)return budget;
    if(explicit_daily_wage>0) {
        if(explicit_daily_wage>budget/workers)return -1;
        return budget-times(workers,explicit_daily_wage);
    }
    const Money whole=monthly_contract_wage/days;
    const Money remainder=monthly_contract_wage%days;
    if(whole>budget/workers)return -1;
    // Divide before multiplying so extreme valid monthly totals cannot overflow.
    const Money fraction=times(workers/days,remainder)+
                         times(workers%days,remainder)/days;
    return budget-times(workers,whole)-fraction;
}

inline bool positive_projected_operating_margin(Money revenue,Money inputs,
        People workers,Money explicit_daily_wage,Money monthly_contract_wage,int days) {
    if(revenue<=inputs)return false;
    return inputs<=projected_operating_input_budget(
        revenue,workers,explicit_daily_wage,monthly_contract_wage,days);
}

// Stage5 rounds the whole slice's monthly payroll, not each worker.
inline std::pair<People,Money> funded_cohort_expansion(
        People incumbents,People requested,Money monthly,int day,int days,Money room) {
    if(monthly<=0||requested<=0)return {requested,0};
    requested=std::min(requested,std::numeric_limits<Money>::max()/monthly-incumbents);
    const Money before=daily_increment(times(incumbents,monthly),day,days);
    const auto increase=[&](People extra) {
        return daily_increment(times(incumbents+extra,monthly),day,days)-before;
    };
    if(const auto full=increase(requested);full<=room)
        return {requested,std::max<Money>(0,full)};
    if(monthly%days==0) {
        const Money unit=monthly/days;
        const People count=room/unit;
        return {count,times(count,unit)};
    }
    // Rounded daily increments need not be monotonic by headcount. Adding
    // a full calendar month's worth of workers always increases today's
    // pay by exactly monthly, so solve each of at most 31 residue classes.
    People count=0;
    for(People first=1;first<=std::min<People>(requested,days);++first) {
        const Money cost=increase(first);
        if(cost>room)continue;
        const People limit=(requested-first)/days;
        People blocks=cost>=0?std::min(limit,(room-cost)/monthly):
                              std::min(limit,room/monthly);
        if(cost<0&&blocks<limit&&room%monthly>=monthly+cost)++blocks;
        count=std::max(count,first+blocks*days);
    }
    return {count,std::max<Money>(0,increase(count))};
}

inline void hire_available(phasec::IntegratedWorld& c,const Staffing& p,
                           std::optional<std::set<Id>>& migrant_arrivals,
                           int day,int days,Money* payroll_room) {
    if(c.firm_bankrupt(p.employer))return;
    // Count actual employment contracts in this region, NOT effective workers:
    // a strike is lost production for a day, not a vacant permanent job.
    People contracted=0,trained=0;
    const auto qualified=[&](Id id) {
        const auto& eco=c.people().economic(c.people().slice(id).key.economic);
        return c.people().education(eco.education).occupational_skill>=p.minimum_crew_skill;
    };
    for(const auto& [slice,job]:c.people().jobs()) {
        if(job.employer!=p.employer)continue;
        const auto& row=c.people().slice(slice);
        if(c.people().demographic(row.key.demographic).region==p.region) {
            contracted=phaseb::add_checked(contracted,job.count);
            if(p.skilled_posts&&qualified(slice))trained=phaseb::add_checked(trained,job.count);
        }
    }
    People need=p.wanted-contracted;
    if(need<=0)return;
    // Fill skilled posts first without mutating a slice's education.
    People specialists=std::min(need,std::max<People>(0,p.skilled_posts-trained));
    const bool priority=specialists>0;
    for(int pass=priority?0:1;pass<=1;++pass)
    for(const auto& [id,s]:c.people().slices()) {
        if(pass==0&&specialists==0)break;
        if(pass==0&&!qualified(id))continue;
        if(pass==1&&specialists>0)return;
        if(need<=0)break;
        const auto& demo=c.people().demographic(s.key.demographic);
        if(demo.region!=p.region)continue;
        const auto* current_job=c.people().job(id);
        if(current_job && (current_job->employer!=p.employer ||
           current_job->occupation!="worker" ||
           current_job->wage_per_month!=p.monthly_wage))continue;
        if(p.require_payroll_wallet &&
           !c.has_actor("HH:"+std::to_string(s.key.household))) {
            // A recorded arrival may earn its first wage without a wallet.
            // Stage 5 opens it for a real claim; unseeded local POPs still
            // follow the normal rule. Use the persisted POP event journal.
            if(!migrant_arrivals) {
                migrant_arrivals.emplace();
                for(const auto& move:c.people().events())
                    if(move.kind==phaseb::EventKind::migration&&move.from!=move.to)
                        migrant_arrivals->insert(move.to);
            }
            if(!migrant_arrivals->contains(id))continue;
        }
        const auto& econ=c.people().economic(s.key.economic);
        if(econ.livelihood=="inactive"||
           (econ.profession!="worker"&&econ.profession!="unskilled_worker"))continue;
        if(!c.people().eligible_for(id,phaseb::JobRequirements{}))continue;
        const People existing=c.people().employed(id);
        People n=std::min(s.count-existing,pass==0?specialists:need);
        if(n<=0)continue;
        Money cost=0;
        if(payroll_room) {
            const Money monthly=c.hire_contract_monthly_wage(id,p.monthly_wage);
            if(current_job&&monthly!=current_job->wage_per_month)continue;
            std::tie(n,cost)=funded_cohort_expansion(existing,n,monthly,day,days,*payroll_room);
        }
        if(n>0) {
            c.hire(id,n,p.employer,p.monthly_wage);
            if(payroll_room)*payroll_room-=cost;
            if(pass==0)specialists-=n;
            need-=n;
        }
    }
    if(need<=0||!c.has_government(c.sovereignty(p.region))||
       c.p3_trait_modifier_ppm(c.sovereignty(p.region),
                              "state_working_adult_ratio_add")<=0)return;
    // The positive working-adult-ratio trait draws from existing unemployed
    // adult nonworkers only if an actual open vacancy remains. The source
    // headcount is split in Phase B; no fictional labor units are minted.
    std::vector<Id> inactive;
    for(const auto& [id,row]:c.people().slices()) {
        if(c.people().demographic(row.key.demographic).region!=p.region)
            continue;
        if(p.require_payroll_wallet &&
           !c.has_actor("HH:"+std::to_string(row.key.household)))continue;
        if(c.people().economic(row.key.economic).livelihood=="inactive")
            inactive.push_back(id);
    }
    for(const auto id:inactive) {
        if(need<=0)break;
        People wanted=need;
        Money unit_cost=0;
        if(payroll_room) {
            // Activation creates a fresh slice; its final size can be
            // smaller than requested. This ceiling is safe for any size.
            const Money monthly=c.hire_contract_monthly_wage(id,p.monthly_wage);
            unit_cost=monthly/days+(monthly%days!=0);
            if(unit_cost>0)wanted=std::min<People>(wanted,*payroll_room/unit_cost);
        }
        const auto [worker,count]=c.p3_activate_working_adults(id,wanted);
        if(worker==0||count<=0)continue;
        c.hire(worker,count,p.employer,p.monthly_wage);
        if(payroll_room)*payroll_room-=times(count,unit_cost);
        need-=count;
    }
}

// The current local gap uses unreserved material, not raw stock or cargo
// en route. The calling stage still owns its procurement decision and timing.
inline Quantity local_material_shortfall(const phasec::IntegratedWorld& c,
        const std::string& buyer,const std::string& region,
        const std::string& good,Quantity target) {
    const Quantity available=c.phase_d_material_available(buyer,region,good);
    return target>available?target-available:0;
}

// A price is not a completed sale. Attribute extra output to the marked
// market only up to its inventory gap or recorded solvent unmet orders,
// less this firm's existing stock. The primary stock policy is unchanged.
inline Money projected_operating_revenue(const phasec::IntegratedWorld& c,
        const phasec::ProductionFacility& f,const phased::IndustryRecipe& r,
        std::int64_t today,Quantity batches=1,
        const phased::DomainState* domain=nullptr) {
    const auto yield=domain?phased::recipe_yield_rule(*domain,c,r,f.region):
                            phased::RecipeYieldRule{};
    const auto& primary=r.outputs.front();
    Money revenue=times(yield.adjusted(times(primary.per_unit,batches)),
                        c.market(f.region,primary.good).price);
    if(r.outputs.size()==1)return revenue;
    std::map<std::string_view,Quantity> remaining;
    for(std::size_t i=1;i<r.outputs.size();++i) {
        const auto& extra=r.outputs[i];
        if(extra.good==primary.good||!c.has_market(f.region,extra.good))continue;
        const auto& quote=c.market(f.region,extra.good);
        auto it=remaining.find(extra.good);
        if(it==remaining.end()) {
            const auto wanted=std::max({quote.target_stock,quote.unmet,
                c.previous_daily_solvent_unmet(f.region,extra.good,today)});
            const auto held=c.stock(f.owner,f.region,extra.good);
            it=remaining.emplace(extra.good,wanted>held?wanted-held:0).first;
        }
        const auto units=yield.multiplier==1'000'000?
            (batches>it->second/extra.per_unit?it->second:times(batches,extra.per_unit)):
            std::min(it->second,yield.adjusted(times(batches,extra.per_unit)));
        revenue=phaseb::add_checked(revenue,times(units,quote.price));
        it->second-=units;
    }
    return revenue;
}

// Extra sales flatten as the one market gap is filled. With linear input
// and wage costs, a profitable aggregate volume is a prefix of the feasible
// volumes. Keep the largest volume with a positive margin, not one gap per
// batch. Ordinary single-output recipes retain their single-batch fast path.
inline Quantity profitable_operating_batches(const phasec::IntegratedWorld& c,
        const phasec::ProductionFacility& f,const phased::IndustryRecipe& r,
        std::int64_t today,Quantity limit,Money input_cost,
        Money daily_wage,Money monthly_wage,int days,
        const phased::DomainState* domain=nullptr) {
    if(limit<=0)return 0;
    const auto covers_costs=[&](Quantity batches) {
        return positive_projected_operating_margin(
            projected_operating_revenue(c,f,r,today,batches,domain),
            times(input_cost,batches),times(r.workers_per_batch,batches),
            daily_wage,monthly_wage,days);
    };
    // Legal yield rounding can make profitable volumes non-monotonic.
    // Verify the actual proposed aggregate rather than assume that one
    // profitable (or unprofitable) batch proves the same for every volume.
    if(domain&&phased::recipe_yield_rule(*domain,c,r,f.region).multiplier!=1'000'000) {
        for(Quantity candidate=limit;candidate>0;candidate/=2)
            if(covers_costs(candidate))return candidate;
        return 0;
    }
    if(!covers_costs(1))return 0;
    if(limit==1||r.outputs.size()==1||covers_costs(limit))return limit;
    Quantity low=1,high=limit;
    while(high-low>1) {
        const Quantity mid=low+(high-low)/2;
        if(covers_costs(mid))low=mid;
        else high=mid;
    }
    return low;
}

inline int staple_coverage_bp(const daily::StapleFoodCoverage& coverage) {
    if(coverage.fulfilled>=coverage.required)return 10'000;
    // Four exact decimal places without overflowing Quantity or float rounding.
    Quantity remainder=coverage.fulfilled;
    int score=0;
    for(int digit=0;digit<4;++digit) {
        score*=10;
        Quantity r=0;
        for(int i=0;i<10;++i) {
            if(r>=coverage.required-remainder) {
                r-=coverage.required-remainder;
                ++score;
            } else r+=remainder;
        }
        remainder=r;
    }
    return score;
}

struct OperatingMigrationFactory {
    Manufacturer policy;
    Money monthly_wage{};
};
inline std::map<std::string,People> project_operating_factory_slots(
        phasegh::Stage& gh,const std::vector<OperatingMigrationFactory>& factories,
        daily::Date next,Money payroll_reserve) {
    auto& c=gh.phase_c();
    auto& d=gh.phase_d();
    const auto& domain=d.state();
    const int dim=daily::days_in_month(next.year,next.month);
    const auto today_month=d.month();
    const auto ceiling_wage=[dim](Money monthly) {
        return monthly/dim+(monthly%dim!=0?1:0);
    };
    using FirmRegion=std::pair<std::string,std::string>;
    std::map<FirmRegion,std::pair<People,Money>> desired;
    std::map<std::string,Money> payroll;
    std::map<std::tuple<std::string,std::string,std::string>,Quantity> input_assigned;
    std::set<std::string> backed_sites;
    for(const auto& factory:factories) {
        const auto& r=domain.recipes.at(factory.policy.recipe);
        const auto& f=c.facility(r.site);
        if(backed_sites.contains(r.site)||c.firm_bankrupt(f.owner)||
           f.capacity<=f.damaged||r.needs_retrofit||
           f.owner==c.sovereignty(f.region))continue;
        if(!domain.operable(c,r,f.owner,f.region)||
           domain.qualified_crews(c,r,f.owner)==0)continue;
        const auto& country=c.sovereignty(f.region);
        if((c.has_government(country)&&(!c.has_country_treasury(country)||
                                        f.owner==c.country_treasury(country)))||
           (!c.has_government(country)&&(c.has_any_government()||!c.has_actor(country))))
            continue;
        const auto& output=r.outputs.front();
        const auto shortfall=factory.policy.target_inventory-c.stock(f.owner,f.region,output.good);
        const auto allowed=proportional(f.capacity-f.damaged,next.day,dim);
        const auto used=daily::legacy_month(next)==today_month?
                        used_site_capacity(domain,r.site,today_month):0;
        if(shortfall<=0||allowed<=used)continue;
        Quantity batches=std::min((allowed-used)/r.capacity_per_batch,
            shortfall/output.per_unit+(shortfall%output.per_unit!=0?1:0));
        if(batches<=0)continue;
        const auto inputs=phased::recipe_input_totals(r);
        Money unit_input_cost=domain.power_cost(r,f.region);
        for(const auto& material:inputs) {
            auto& assigned=input_assigned[{f.owner,f.region,material.good}];
            const auto present=c.phase_d_material_available(f.owner,f.region,material.good)-assigned;
            batches=std::min(batches,present/material.per_unit);
            unit_input_cost=phaseb::add_checked(unit_input_cost,times(
                c.market(f.region,material.good).price,material.per_unit));
        }
        const Money wage=ceiling_wage(factory.monthly_wage);
        if(wage<=0||batches<=0)continue;
        batches=profitable_operating_batches(c,f,r,daily::to_day_index(next),
            batches,unit_input_cost,wage,0,dim,&domain);
        if(batches<=0)continue;
        backed_sites.insert(r.site);
        for(const auto& material:inputs)
            input_assigned[{f.owner,f.region,material.good}]+=
                times(batches,material.per_unit);
        auto& [capacity,pay]=desired[{f.owner,f.region}];
        capacity=phaseb::add_checked(capacity,times(batches,r.workers_per_batch));
        pay=std::max(pay,wage);
        const Money free=std::max<Money>(0,c.phase_d_cash_available(f.owner)-
                                     c.outstanding_worker_wages(f.owner));
        payroll.try_emplace(f.owner,std::max<Money>(0,free-payroll_reserve));
    }
    for(const auto& [id,job]:c.people().jobs()) {
        const auto cash=payroll.find(job.employer);
        if(cash==payroll.end())continue;
        const auto& row=c.people().slice(id);
        const auto& region=c.people().demographic(row.key.demographic).region;
        if(auto vacancy=desired.find({job.employer,region});vacancy!=desired.end())
            vacancy->second.first=std::max<People>(0,vacancy->second.first-job.count);
        const Money wage=ceiling_wage(job.wage_per_month);
        if(wage>0)cash->second-=job.count>cash->second/wage?
                                  cash->second:times(job.count,wage);
    }
    std::map<std::string,People> slots;
    for(const auto& [key,request]:desired) {
        const auto& [owner,region]=key;
        const auto& [count,wage]=request;
        auto& room=payroll.at(owner);
        const auto funded=std::min(count,room/wage);
        if(funded<=0)continue;
        room-=times(funded,wage);
        slots[region]=phaseb::add_checked(slots[region],funded);
    }
    return slots;
}

inline Quantity available_production(const phased::Stage& d,
                                      const phasec::IntegratedWorld& c,
                                      const Manufacturer& policy,
                                      int day,int days,std::int64_t today) {
    const auto& state=d.state();
    const auto& r=state.recipes.at(policy.recipe);
    const auto& f=c.facility(r.site);
    if(f.capacity<=f.damaged||r.outputs.empty()||
       r.needs_retrofit)
        return 0;
    if(!state.operable(c,r,f.owner,f.region))return 0;
    const auto& primary=r.outputs.front();
    if(c.stock(f.owner,f.region,primary.good)>=policy.target_inventory)return 0;
    const auto inputs=phased::recipe_input_totals(r);
    Money cost_per_batch=state.power_cost(r,f.region);
    for(const auto& input:inputs) {
        const auto& iq=c.market(f.region,input.good);
        cost_per_batch=phaseb::add_checked(cost_per_batch,times(input.per_unit,iq.price));
    }
    const Quantity stock_shortfall=policy.target_inventory-c.stock(f.owner,f.region,primary.good);
    Quantity batches=stock_shortfall/primary.per_unit+
        (stock_shortfall%primary.per_unit!=0?1:0);
    const Quantity used=used_site_capacity(state,r.site,d.month());
    const Quantity allowed=proportional(f.capacity-f.damaged,day,days);
    if(allowed<=used)return 0;
    batches=std::min(batches,(allowed-used)/r.capacity_per_batch);
    People labor=c.phase_d_workforce(f.owner)-c.phase_d_shared_labor_used(f.owner);
    if(labor<=0)return 0;
    batches=std::min({batches,labor/r.workers_per_batch,
        state.qualified_crews(c,r,f.owner,c.phase_d_shared_labor_used(f.owner))});
    for(const auto& input:inputs)
        batches=std::min(batches,c.phase_d_material_available(f.owner,f.region,input.good)/input.per_unit);
    if(policy.wage_per_worker_per_day>0)
        batches=std::min(batches,c.phase_d_cash_available(f.owner)/
            times(r.workers_per_batch,policy.wage_per_worker_per_day));
    // An explicit scenario wage overrides the ordinary contract projection.
    const Money scheduled=policy.wage_per_worker_per_day;
    return profitable_operating_batches(c,f,r,today,batches,cost_per_batch,
        scheduled,scheduled>0?0:highest_monthly_contract_wage(c,f.owner),days,&state);
}

inline phasec::CombatLoss tactical_losses(People victim,
                          People enemy_combat_capacity,
                          std::int64_t terrain_ppm,bool victim_attacking) {
    // Bounded P0 damage proxy; the C readiness query owns force inputs.
    Quantity impact=enemy_combat_capacity/5;
    if(impact==0&&enemy_combat_capacity>0)impact=1;
    const auto terrain=static_cast<Quantity>(terrain_ppm);
    impact=victim_attacking ?
           (impact/1'000'000)*terrain+
              (impact%1'000'000)*terrain/1'000'000:
           (impact/terrain)*1'000'000+
              (impact%terrain)*1'000'000/terrain;
    impact=std::min<Quantity>(victim,impact);
    phasec::CombatLoss loss;
    loss.killed=impact/4;
    loss.acute=impact-loss.killed;
    return loss;
}

inline void fight(phasec::IntegratedWorld& c,const Engagement& e,
                  const theaterai::AirSupport& support={}) {
    if(!c.people().has_slice(e.attacker_slice)||!c.people().has_slice(e.defender_slice))return;
    const People a=c.people().slice(e.attacker_slice).count;
    const People b=c.people().slice(e.defender_slice).count;
    // The combat order targets a real assigned slice. The parent unit may
    // retain other active cohorts after an earlier day's injuries or splits.
    if(a<=0||b<=0||c.unit_slice_strength(e.attacker,e.attacker_slice)!=a||
       c.unit_slice_strength(e.defender,e.defender_slice)!=b)return;
    const auto fit=[](const phasec::IntegratedWorld& core,Id slice){
        const auto& dem=core.people().demographic(
            core.people().slice(slice).key.demographic);
        const auto& health=core.people().health(dem.health);
        return !health.ill&&!health.temporary_injury&&
               !health.long_term_impairment;
    };
    if(!fit(c,e.attacker_slice)||!fit(c,e.defender_slice))return;
    const auto ready_a=c.military_readiness(e.attacker,e.region,a);
    const auto ready_b=c.military_readiness(e.defender,e.region,b);
    if(!ready_a.combat_capable()||!ready_b.combat_capable())return;
    const Quantity ammo_a=ready_a.ammunition_supported;
    const Quantity ammo_b=ready_b.ammunition_supported;
    const auto air_bonus=[](People force,std::int64_t ppm)->People {
        const auto rate=std::clamp<std::int64_t>(ppm,0,300'000);
        const People whole=phaseb::mul_checked(force/1'000'000,rate);
        const People fract=phaseb::mul_checked(force%1'000'000,rate)/1'000'000;
        return phaseb::add_checked(
            force,phaseb::add_checked(whole,fract));
    };
    auto al=tactical_losses(a,air_bonus(
            ready_b.combat_capacity(false),support.defender_ppm),
                            e.defender_terrain_ppm,true);
    auto bl=tactical_losses(b,air_bonus(
            ready_a.combat_capacity(true),support.attacker_ppm),
                            e.defender_terrain_ppm,false);
    // Apply IG traits to REAL, already-armed battle casualties. The
    // original C battle() remains the sole military casualty/population
    // authority. No troops, ammunition, or phantom engagements are minted.
    const auto& deployments=c.army_deployments();
    const auto atk=deployments.find(e.attacker);
    const auto def=deployments.find(e.defender);
    if(atk!=deployments.end()&&def!=deployments.end()) {
        const auto bonus=[&](const std::string& country,
                             const std::string& key)->std::int64_t {
            if(!c.has_government(country))return 0;
            return c.p3_trait_modifier_ppm(country,key)+
                   c.p2_modifier_ppm(country,key);
        };
        const auto adjust=[&](phasec::CombatLoss& loss,People victim,
                              std::int64_t attacking,std::int64_t defending) {
            const auto combined=std::clamp<std::int64_t>(
                1'000'000+attacking-defending,0,2'000'000);
            const auto original=phaseb::add_checked(
                loss.killed,loss.acute);
            const auto whole=phaseb::mul_checked(
                original/1'000'000,combined);
            const auto fractional=phaseb::mul_checked(
                original%1'000'000,combined)/1'000'000;
            const auto impact=std::min(victim,phaseb::add_checked(
                whole,fractional));
            loss.killed=impact/4;
            loss.acute=impact-loss.killed;
        };
        adjust(al,a,
               bonus(def->second.country,"unit_offense_mult"),
               bonus(atk->second.country,"unit_defense_mult"));
        adjust(bl,b,
               bonus(atk->second.country,"unit_offense_mult"),
               bonus(def->second.country,"unit_defense_mult"));
    }
    al.ammunition=ammo_a;
    bl.ammunition=ammo_b;
    // Both loss counts are derived from the same pre-battle committed state.
    c.battle(e.attacker,e.attacker_slice,e.region,al);
    c.battle(e.defender,e.defender_slice,e.region,bl);
}

class DailyGame {
    daily::World world_;
    Policies policies_;
    static std::string public_build_key(const std::string& id) {
        return "P0:PUBLIC-BUILD:"+id;
    }
    // The exact immutable offer is part of the receipt, not a hash or a
    // second appropriation ledger. Length-prefixed fields cannot collide.
    static std::string public_budget_key(const std::string& country,
            const PublicConstructionOffer& offer) {
        const auto& p=offer.project;
        const auto& r=offer.recipe;
        std::string key="P0:ELECTED-PUBLIC-BUILD:budget:v1:";
        const auto add=[&](const std::string& field) {
            key+=std::to_string(field.size())+":"+field;
        };
        const auto number=[&](auto value){add(std::to_string(value));};
        for(const auto* field:{&country,&p.id,&p.client,&p.contractor,&p.region,
                              &p.material_good,&p.target_site,&r.id,&r.industry_class})
            add(*field);
        number(offer.treasury_cash_reserve);
        number(p.work_required);number(p.material_per_work);number(p.target_capacity);
        number(p.workers_per_work);number(p.cash_price_per_work);
        number(p.permit_valid);number(p.inspected);
        number(r.nonmarket_waste_per_batch);number(r.workers_per_batch);number(r.capacity_per_batch);
        for(const auto* rows:{&r.inputs,&r.outputs,&r.byproducts}) {
            number(rows->size());
            for(const auto& row:*rows){add(row.good);number(row.per_unit);}
        }
        return key;
    }
    static bool has_active_public_project(phasegh::Stage& gh,const std::string& treasury) {
        const auto& projects=gh.phase_d().state().constructions;
        const auto& c=gh.phase_c();
        return std::any_of(projects.begin(),projects.end(),[&](const auto& entry) {
            return entry.second.client==treasury&&!entry.second.commissioned&&
                   c.command_processed(public_build_key(entry.first));
        });
    }
    static std::string elected_public_approval_key(const std::string& id) {
        return "P0:ELECTED-PUBLIC-BUILD:approved:"+id;
    }
    static std::string elected_public_order_key(const std::string& id) {
        return "P0:ELECTED-PUBLIC-BUILD:ordered:"+id;
    }
    const PublicConstructionOffer& public_offer(const std::string& id) const {
        const auto& offers=policies_.public_construction_offers;
        const auto offer=std::find_if(offers.begin(),offers.end(),
            [&](const auto& entry){return entry.project.id==id;});
        if(offer==offers.end())throw std::invalid_argument("unknown public construction offer");
        return *offer;
    }
    // A program needs a real payee distinct from its actual treasury. Use
    // the same eligibility before asking investors and before moving cash.
    static bool valid_public_budget_recipient(
            const phasec::IntegratedWorld& c,const PublicBudgetProgram& program) {
        return c.has_country_treasury(program.country)&&
               c.has_actor(program.recipient)&&
               c.country_treasury(program.country)!=program.recipient&&
               c.active_service_provider(program.country,program.recipient);
    }
public:
    DailyGame(daily::World world,Policies policies)
      :world_(std::move(world)),policies_(std::move(policies)) {
        policies_.validate();
        if(!policies_.job_migration_markets.empty()) {
            std::set<std::string> land;
            for(const auto& [id,p]:world_.engine().base().spatial().provinces) {
                (void)id;
                land.insert(p.region);
            }
            for(const auto& [region,market]:policies_.job_migration_markets)
                if(!land.contains(region))
                    throw std::invalid_argument("job migration requires a registered land region");
        }
    }
    explicit DailyGame(daily::World world)
      :DailyGame(std::move(world),Policies{}){}
    [[nodiscard]] const daily::World& world()const {return world_;}
    [[nodiscard]] const Policies& policies()const {return policies_;}
    void set_public_construction_daily_cap(const std::string& country,Money cap) {
        auto found=policies_.public_construction_daily_caps.find(country);
        if(cap<0||found==policies_.public_construction_daily_caps.end())
            throw std::invalid_argument("no valid public construction cap for this country");
        found->second=cap;
    }
    [[nodiscard]] bool has_public_construction_budget(const std::string& country,
            const std::string& project_id) const {
        const auto& offer=public_offer(project_id);
        const auto& c=world_.engine().base().core().core();
        return offer.elected_appropriation&&c.has_country_treasury(country)&&
               c.country_treasury(country)==offer.project.client&&
               c.sovereignty(offer.project.region)==country&&
               c.command_processed(public_budget_key(country,offer));
    }
    daily::DayReport approve_public_construction_budget(const std::string& country,
            const std::string& proposer,const std::string& project_id,
            const std::vector<std::string>& supporting_parties) {
        const auto& offer=public_offer(project_id);
        phasegh::World::Plan command;
        command[9].push_back([country,proposer,offer,supporting_parties](phasegh::Stage& gh) {
            auto& c=gh.phase_c();
            if(!offer.elected_appropriation||!c.has_country_treasury(country)||
               c.country_treasury(country)!=offer.project.client||
               c.sovereignty(offer.project.region)!=country||proposer.empty()||
               c.executive_head(country)!=proposer||
               c.country_tax_uses_direct_executive(country)||
               c.p1_constitution(country).legislature!=phasec::P1LegislatureKind::unicameral||
               c.command_processed(public_build_key(offer.project.id)))
                throw std::invalid_argument("unauthorized elected public construction budget");
            c.require_elected_support(country,supporting_parties,
                "P4 dissolved parliament cannot appropriate construction funds");
            c.record_command_once(elected_public_approval_key(offer.project.id),[&](auto&) {
                c.record_command_once(public_budget_key(country,offer),[](auto&){});
            });
        });
        return advance_day(command);
    }
    daily::DayReport order_public_construction(const std::string& country,
            const std::string& proposer,const std::string& project_id) {
        const auto& offer=public_offer(project_id);
        phasegh::World::Plan command;
        command[9].push_back([country,proposer,offer](phasegh::Stage& gh) {
            auto& c=gh.phase_c();
            if(offer.elected_appropriation&&
               !c.command_processed(public_budget_key(country,offer)))
                throw std::invalid_argument("missing elected public construction budget");
            if(!offer.has_capacity_binding(gh.commerce(),gh.geography().spatial()))
                throw std::invalid_argument("public construction lacks its authored freight capacity binding");
            if(has_active_public_project(gh,offer.project.client))
                throw std::invalid_argument("public construction already active for treasury");
            c.command_once(public_build_key(offer.project.id),[&](auto&) {
                gh.phase_d().order_public_construction(country,proposer,offer.project,
                    offer.operating_recipe(),offer.treasury_cash_reserve,offer.elected_appropriation);
                if(offer.elected_appropriation)
                    c.record_command_once(elected_public_order_key(offer.project.id),[](auto&){});
            });
        });
        return advance_day(command);
    }
    // Campaign/save data owns the policy definitions; base day snapshots remain
    // fully compatible and replay exactly when the same policy set is restored.
    daily::DayReport advance_day(const phasegh::World::Plan& additional_today={}) {
        if(world_.engine().base().core().core().national_economy())
            return world_.advance_day(additional_today);
        const auto date=world_.date();
        const int dim=daily::days_in_month(date.year,date.month);
        // Scenario policies are preferences, not a required exhaustive list
        // of operating firms. Derive conservative supply plans from the live
        // C/D ledger for sites that have no explicitly managed policy.
        Policies decisions=policies_;
        if(decisions.adaptive_households)decisions.observe_household_need_settlements=true;
        const auto& game_c=world_.engine().base().core().core();
        const auto& industry=world_.engine().base().core().state();
        std::set<std::string> payroll_needs_explicit_placement;
        for(const auto& [id,job]:game_c.people().jobs()) {
            if(job.count<=0||job.wage_per_month<=0)continue;
            const auto& pop=game_c.people().slice(id);
            const auto& dem=game_c.people().demographic(pop.key.demographic);
            const auto household="HH:"+std::to_string(pop.key.household);
            const auto& country=game_c.sovereignty(dem.region);
            const bool treasury_ready=game_c.has_government(country)?
                game_c.has_country_treasury(country):
                (!game_c.has_any_government()&&game_c.has_actor(country));
            if(!game_c.has_actor(job.employer)||!game_c.has_actor(household)||
               !treasury_ready)
                payroll_needs_explicit_placement.insert(job.employer);
        }
        std::set<std::pair<Id,std::string>> explicit_demand;
        for(const auto& buyer:decisions.buyers)
            explicit_demand.insert({buyer.population_slice,buyer.good});
        const auto household_forecast=household_daily_needs(
            game_c.people(),date.day,dim,
            decisions.daily_food_units_per_person,
            decisions.monthly_clothing_units_per_person,
            decisions.household_basket,explicit_demand,&game_c,decisions.adaptive_households);
        std::map<std::pair<std::string,std::string>,Quantity> regional_need;
        const auto add_regional_need=[&](const auto& region,const auto& good,Quantity n) {
            if(n<=0)return;
            auto& total=regional_need[{region,good}];
            total=phaseb::add_checked(total,n);
        };
        // Opening inventory can redirect a single need to an alternative
        // rather than generating one production order per food. Uncovered
        // needs stay with the preferred good; actual sales use live stock.
        std::optional<phasec::IntegratedWorld::MarketSellerIndex> food_sellers;
        std::map<std::pair<std::string,std::string>,Quantity> opening_food;
        for(const auto& [key,need]:household_forecast) {
            const auto& [region,household,good]=key;
            (void)household;
            const auto alt=need.flexible_heat?(good=="coal"?"wood":"coal"):other_basic_food(good);
            const auto flexible=need.flexible_food+need.flexible_heat;
            Quantity redirected=0;
            if(flexible>0&&game_c.has_market(region,good)&&
                                    game_c.has_market(region,alt)) {
                if(!food_sellers)food_sellers=game_c.market_seller_index();
                const auto spare=[&](const std::string& product) -> Quantity& {
                    const auto [it,added]=opening_food.try_emplace({region,product},0);
                    if(added)it->second=available_household_offer(
                        game_c,*food_sellers,region,product,
                        std::numeric_limits<Quantity>::max());
                    return it->second;
                };
                auto& primary=spare(good);
                auto& secondary=spare(alt);
                primary-=std::min(primary,need.quantity-flexible);
                const auto supplied=std::min(primary,flexible);
                primary-=supplied;
                redirected=std::min(secondary,flexible-supplied);
                secondary-=redirected;
                add_regional_need(region,alt,redirected);
            }
            add_regional_need(region,good,need.quantity-redirected);
        }
        for(const auto& buyer:decisions.buyers)
            if(game_c.people().has_slice(buyer.population_slice)) {
                const auto count=game_c.people().slice(buyer.population_slice).count;
                regional_need[{buyer.region,buyer.good}]=phaseb::add_checked(
                    regional_need[{buyer.region,buyer.good}],
                    times(count,buyer.units_per_person_per_day));
            }
        // P2: switch between ALREADY REGISTERED, physically compatible
        // recipes on one commissioned site. No free facility retooling or
        // automatic technology adoption; explicit player policies win.
        std::set<std::string> autonomous_operating_recipes;
        std::map<std::string_view,Quantity> same_day_procurement_targets;
        std::set<std::string> explicitly_managed_sites;
        for(const auto& p:decisions.manufacturers)
            explicitly_managed_sites.insert(industry.recipes.at(p.recipe).site);
        std::map<std::string,std::vector<std::string>> site_recipes;
        for(const auto& [id,recipe]:industry.recipes)
            if(game_c.facilities().contains(recipe.site))
                site_recipes[recipe.site].push_back(id);
        for(const auto& [site,options]:site_recipes) {
            if(explicitly_managed_sites.contains(site))continue;
            const auto& facility=game_c.facility(site);
            if(game_c.firm_bankrupt(facility.owner) ||
               payroll_needs_explicit_placement.contains(facility.owner))
                continue;
            std::string chosen;
            Money best_margin=std::numeric_limits<Money>::min();
            for(const auto& id:options) {
                const auto& recipe=industry.recipes.at(id);
                if(recipe.outputs.empty() ||
                   !industry.operable(game_c,recipe,facility.owner,facility.region)||
                   !industry.crew_available(game_c,recipe,facility.owner,facility.region)||
                   !game_c.has_market(facility.region,recipe.outputs.front().good))
                    continue;
                if(!decisions.allow_autonomous_recipe_comparison ||
                   options.size()==1) {
                    chosen=id;
                    break; // historic single-line behavior remains unchanged
                }
                const auto quote=enterprise_ai::evaluate(
                    game_c,industry,world_.engine().base().spatial(),
                    world_.engine().commerce(),recipe,date.day,dim,nullptr,std::nullopt,false,
                    decisions.allow_endogenous_input_procurement);
                if(quote.valid && (quote.margin_per_batch>best_margin ||
                   (quote.margin_per_batch==best_margin &&
                    (chosen.empty()||id<chosen)))) {
                    best_margin=quote.margin_per_batch;
                    chosen=id;
                }
            }
            if(chosen.empty())continue;
            const auto& product=industry.recipes.at(chosen).outputs.front();
            const auto& market=game_c.market(facility.region,product.good);
            const auto target=std::max<Quantity>(product.per_unit,phaseb::add_checked(
                market.target_stock,regional_need[{facility.region,product.good}]));
            decisions.manufacturers.push_back(Manufacturer{chosen,target});
            const auto recipe=autonomous_operating_recipes.insert(chosen).first;
            if(decisions.gate_local_input_procurement_by_production)
                same_day_procurement_targets.emplace(*recipe,target);
        }
        phasegh::World::Plan plan;
        // Compare only named, physically supplied methods at operating sites.
        // A proposal at stage 9 cannot unlock output until next month's opening.
        if(decisions.allow_autonomous_recipe_comparison&&date.day==1)
            for(const auto& [site,options]:site_recipes) {
                if(explicitly_managed_sites.contains(site)||
                   payroll_needs_explicit_placement.contains(game_c.facility(site).owner)||
                   std::none_of(options.begin(),options.end(),[&](const auto& id){
                       return phased::production_method(industry.recipes.at(id))!=nullptr;
                   }))continue;
                plan[9].push_back([site,options,date,dim,
                         procure=decisions.allow_endogenous_input_procurement](phasegh::Stage& gh) {
                    const auto& c=gh.phase_c();
                    const auto& ds=gh.phase_d().state();
                    const auto& f=c.facility(site);
                    if(f.capacity<=f.damaged||c.firm_bankrupt(f.owner)||
                       c.outstanding_worker_wages(f.owner)>0)return;
                    for(const auto& [month,queue]:ds.pending_adoptions) {
                        (void)month;
                        for(const auto& row:queue)if(row.site==site)return;
                    }
                    Money installed=0,best=0;
                    std::string next;
                    for(const auto& id:options) {
                        const auto& r=ds.recipes.at(id);
                        const auto q=enterprise_ai::evaluate(c,ds,gh.geography().spatial(),
                            gh.commerce(),r,date.day,dim,nullptr,std::nullopt,true,procure);
                        if(!q.valid)continue;
                        if(ds.operable(c,r,f.owner,f.region))
                            installed=std::max(installed,q.margin_per_batch);
                        else if(!r.tech_id.empty()&&q.margin_per_batch>best) {
                            best=q.margin_per_batch;
                            next=r.tech_id;
                        }
                    }
                    if(best>installed)gh.phase_d().propose_adoption(site,next);
                });
            }
        // Production selection (including explicit overrides) also owns
        // hiring and replenishment. An installed alternative is not a plan.
        std::set<std::string> planned_operating_recipes;
        for(const auto& policy:decisions.manufacturers)
            planned_operating_recipes.insert(policy.recipe);
        std::set<std::string> autonomous_extractors;
        for(const auto& [id,site]:industry.resource_sites) {
            if(std::any_of(decisions.extractors.begin(),
                           decisions.extractors.end(),
                    [&](const Extractor& p){return p.resource_site==id;}))
                continue;
            if(game_c.firm_bankrupt(site.owner) ||
               payroll_needs_explicit_placement.contains(site.owner) ||
               !game_c.has_market(site.region,site.good))continue;
            const auto& quote=game_c.market(site.region,site.good);
            decisions.extractors.push_back(Extractor{
                id,std::max<Quantity>(1,phaseb::add_checked(
                    quote.target_stock,regional_need[{site.region,site.good}]))});
            autonomous_extractors.insert(id);
        }
        std::set<std::string> scenario_payroll;
        for(const auto& p:decisions.manufacturers)
            if(p.wage_per_worker_per_day>0)
                scenario_payroll.insert(
                    game_c.facility(industry.recipes.at(p.recipe).site).owner);
        for(const auto& p:decisions.extractors)
            if(p.wage_per_unit>0)
                scenario_payroll.insert(industry.resource_sites.at(p.resource_site).owner);
        for(const auto& p:decisions.maintenance)
            if(p.wage_per_worker_per_day>0)
                scenario_payroll.insert(game_c.facility(p.facility).owner);
        std::set<std::pair<std::string,std::string>> funded_staffing;
        if(decisions.allow_endogenous_staffing) {
            // A commissioned site may recruit from the existing unemployed
            // POP pool. The monthly capacity is prorated to a day; no worker,
            // employer deposit or labor contract is manufactured. Both chosen
            // and explicitly selected recipes use this one funded hiring
            // path; enabling recipe comparison never overrides staffing.
            std::map<std::tuple<std::string,std::string,std::string>,People> site_jobs;
            std::map<std::pair<std::string,std::string>,Money> regional_wages;
            std::map<std::pair<std::string,std::string>,std::pair<int,People>> crew_requirements;
            for(const auto& recipe_id:planned_operating_recipes) {
                const auto& recipe=industry.recipes.at(recipe_id);
                if(!game_c.facilities().contains(recipe.site)||
                   recipe.outputs.empty()||recipe.workers_per_batch<=0||
                   recipe.capacity_per_batch<=0||
                   recipe.needs_retrofit)continue;
                const auto& facility=game_c.facility(recipe.site);
                if(game_c.firm_bankrupt(facility.owner)||
                   !industry.operable(game_c,recipe,facility.owner,facility.region)||
                   payroll_needs_explicit_placement.contains(facility.owner)||
                   facility.capacity<=facility.damaged)continue;
                const auto& output=recipe.outputs.front();
                if(!game_c.has_market(facility.region,output.good))continue;
                const auto& quote=game_c.market(facility.region,output.good);
                if(quote.price<=0||
                   game_c.stock(facility.owner,facility.region,output.good)>=
                      phaseb::add_checked(quote.target_stock,
                          regional_need[{facility.region,output.good}]))
                    continue;
                const auto key=std::make_pair(facility.owner,facility.region);
                const auto wage_it=regional_wages.find(key);
                Money wage=wage_it==regional_wages.end()?
                    regional_monthly_wage(game_c,facility.region,
                        decisions.daily_food_units_per_person,dim):
                    wage_it->second;
                const auto& country=game_c.sovereignty(facility.region);
                wage=std::max<Money>(wage,game_c.statutory_wage_floor(country));
                if(wage<=0)continue;
                regional_wages[key]=wage;
                Money input_cost=industry.power_cost(recipe,facility.region);
                bool priced=true;
                for(const auto& input:phased::recipe_input_totals(recipe)) {
                    if(!game_c.has_market(facility.region,input.good)) {
                        priced=false;break;
                    }
                    input_cost=phaseb::add_checked(input_cost,
                        times(input.per_unit,
                              game_c.market(facility.region,input.good).price));
                }
                if(!priced)continue;
                const Money wage_day=daily_increment(wage,date.day,dim);
                const Quantity capacity=facility.capacity-facility.damaged;
                const Quantity limit=(
                    capacity/dim+(capacity%dim!=0?1:0))/
                    recipe.capacity_per_batch;
                const Quantity batches=profitable_operating_batches(
                    game_c,facility,recipe,world_.day_index(),limit,input_cost,
                    wage_day,0,dim,&industry);
                if(batches<=0)continue;
                const People desired=times(batches,recipe.workers_per_batch);
                const auto site_key=std::make_tuple(
                    facility.owner,facility.region,recipe.site);
                if(const auto* m=phased::production_method(recipe);m&&m->skill) {
                    auto& [skill,posts]=crew_requirements[key];
                    skill=std::max(skill,m->skill);
                    posts=phaseb::add_checked(posts,batches);
                }
                site_jobs[site_key]=std::max(site_jobs[site_key],desired);
            }
            // Resource sites use the same funded regional staffing path
            // as selected manufacturers. A real daily output opportunity
            // must exist before we recruit; scenario-managed extraction and
            // scenario remuneration keep their original explicit ownership.
            std::map<std::string,Money> observed_wages;
            std::map<std::string,bool> has_opening_wage_debt;
            std::optional<std::map<std::string,Money>> highest_existing_wage;
            for(const auto& policy:decisions.extractors) {
                if(!autonomous_extractors.contains(policy.resource_site))continue;
                const auto& src=industry.resource_sites.at(policy.resource_site);
                if(scenario_payroll.contains(src.owner)||
                   !game_c.facilities().contains(src.site))continue;
                const auto& f=game_c.facility(src.site);
                if(f.capacity<=f.damaged)continue;
                const auto& quote=game_c.market(src.region,src.good);
                const Quantity target=std::min(policy.target_inventory,
                    phaseb::add_checked(quote.target_stock,
                        regional_need[{src.region,src.good}]));
                const Quantity stock=game_c.stock(src.owner,src.region,src.good);
                if(stock>=target)continue;
                const Quantity flow=proportional(industry.resource_flow_limit(game_c,src),date.day,dim)-
                                    src.produced_this_month;
                const Quantity equipment=proportional(f.capacity-f.damaged,date.day,dim)-
                    used_site_capacity(industry,src.site,game_c.month());
                if(flow<=0||equipment<=0)continue;
                Quantity units=std::min({target-stock,flow,
                                        equipment/src.site_service_per_unit});
                if(src.renewable)units=std::min(units,src.standing_biomass);
                if(units<=0)continue;
                const auto [debt,new_debt_check]=has_opening_wage_debt.try_emplace(src.owner,false);
                if(new_debt_check)
                    debt->second=game_c.outstanding_worker_wages(src.owner)>0;
                if(debt->second)continue;
                const auto [observed,fresh]=observed_wages.try_emplace(src.region,0);
                if(fresh)observed->second=regional_monthly_wage(game_c,src.region,0,dim);
                if(observed->second<=0)continue;
                const auto& country=game_c.sovereignty(src.region);
                const bool governed=game_c.has_government(country);
                if((governed&&!game_c.has_country_treasury(country))||
                   (!governed&&(game_c.has_any_government()||!game_c.has_actor(country)))||
                   src.owner==(governed?game_c.country_treasury(country):country))
                    continue;
                const Money wage=std::max<Money>(observed->second,
                    game_c.statutory_wage_floor(country));
                const Money wage_day=daily_increment(wage,date.day,dim);
                if(wage_day<=0)continue;
                // Match Stage4's highest contracted daily cost without
                // changing the offered regional/legal hiring wage.
                if(!highest_existing_wage) {
                    highest_existing_wage.emplace();
                    for(const auto& [slice,job]:game_c.people().jobs()) {
                        (void)slice;
                        if(job.count<=0||job.wage_per_month<=0)continue;
                        auto& high=(*highest_existing_wage)[job.employer];
                        high=std::max(high,daily_increment(job.wage_per_month,date.day,dim));
                    }
                }
                const auto high=highest_existing_wage->find(src.owner);
                const Money cost_per_worker=high==highest_existing_wage->end()?
                    wage_day:std::max(wage_day,high->second);
                Money unit_cost=times(src.workers_per_unit,cost_per_worker);
                for(const auto& input:phased::input_totals(src.operational_inputs_per_unit)) {
                    if(!game_c.has_market(src.region,input.good)) {
                        units=0;break;
                    }
                    units=std::min(units,game_c.phase_d_material_available(
                        src.owner,src.region,input.good)/input.per_unit);
                    unit_cost=phaseb::add_checked(unit_cost,
                        times(input.per_unit,game_c.market(src.region,input.good).price));
                }
                if(units<=0||quote.price<=unit_cost)continue;
                regional_wages[{src.owner,src.region}]=wage;
                const auto site_key=std::make_tuple(src.owner,src.region,src.site);
                site_jobs[site_key]=std::max(site_jobs[site_key],
                                            times(units,src.workers_per_unit));
            }
            std::map<std::pair<std::string,std::string>,People> wanted;
            for(const auto& [key,count]:site_jobs) {
                const auto& [owner,region,site]=key;
                (void)site;
                wanted[{owner,region}]=phaseb::add_checked(
                    wanted[{owner,region}],count);
            }
            for(const auto& [key,count]:wanted) {
                const auto& [owner,region]=key;
                if(std::any_of(decisions.staffing.begin(),decisions.staffing.end(),
                    [&](const Staffing& s) {
                        return s.employer==owner&&s.region==region;
                    }))continue;
                const Money wage=regional_wages.at(key);
                const Money wage_day=daily_increment(wage,date.day,dim);
                if(wage_day<=0)continue;
                const Money free=std::max<Money>(0,
                    game_c.phase_d_cash_available(owner)-
                    decisions.staffing_cash_reserve);
                const People affordable=free/wage_day;
                // Scenario payroll has its own settlement. Native hires
                // share one live employer budget at Stage2, after old wages
                // and other earlier commitments have reserved their cash.
                const People target=scenario_payroll.contains(owner)?
                                    std::min(count,affordable):count;
                if(target>0) {
                    if(!scenario_payroll.contains(owner))
                        funded_staffing.emplace(owner,region);
                    const auto [skill,posts]=crew_requirements[key];
                    decisions.staffing.push_back(Staffing{owner,region,target,wage,true,
                        static_cast<std::uint8_t>(skill),std::min(target,posts)});
                }
            }
        }
        for(const auto& [id,research]:industry.researches) {
            if(game_c.firm_bankrupt(research.sponsor) ||
               research.reviewed||research.verified_work>=research.required_evidence||
               std::any_of(decisions.researches.begin(),decisions.researches.end(),
                    [&](const ResearchPolicy& p){return p.project==id;}))
                continue;
            const bool society=std::any_of(phasec::departments.begin(),phasec::departments.end(),
                [&](const auto& d){return !d.technology.empty()&&d.technology==research.tech_id;});
            decisions.researches.push_back(ResearchPolicy{id,1,society?"society":""});
        }
        // A committed public order cannot fall back to either private path
        // when its sanctioned scenario offer is absent or no longer matches.
        std::erase_if(decisions.investments,[&](const Investment& investment) {
            return game_c.command_processed(public_build_key(investment.construction_project));
        });
        struct PublicBuild {
            const PublicConstructionOffer* offer;
            Quantity invoice_work_limit;
        };
        std::map<std::string,PublicBuild> active_public_builds;
        for(const auto& offer:decisions.public_construction_offers) {
            const auto found=industry.constructions.find(offer.project.id);
            if(found==industry.constructions.end()||
               !game_c.command_processed(public_build_key(offer.project.id)))continue;
            const auto& p=found->second;
            const auto& country=game_c.sovereignty(p.region);
            if(p.ready||p.commissioned||p.paid_work>=p.work_required||
               !offer.has_capacity_binding(world_.engine().commerce(),world_.engine().base().spatial())||
               !game_c.has_country_treasury(country)||
               game_c.country_treasury(country)!=p.client||
               (game_c.command_processed(elected_public_order_key(p.id))!=offer.elected_appropriation)||
               (offer.elected_appropriation&&
                !game_c.command_processed(public_budget_key(country,offer)))||
               p.client!=offer.project.client||p.contractor!=offer.project.contractor||
               p.region!=offer.project.region||p.target_site!=offer.project.target_site||
               p.material_good!=offer.project.material_good||
               p.work_required!=offer.project.work_required||
               p.workers_per_work!=offer.project.workers_per_work||
               p.material_per_work!=offer.project.material_per_work||
               p.cash_price_per_work!=offer.project.cash_price_per_work||
               p.target_capacity!=offer.project.target_capacity)continue;
            const auto cap=decisions.public_construction_daily_caps.find(country);
            const Quantity invoice_work_limit=cap==decisions.public_construction_daily_caps.end()
                ?std::numeric_limits<Quantity>::max():cap->second/p.cash_price_per_work;
            active_public_builds.emplace(p.id,PublicBuild{&offer,invoice_work_limit});

        }
        // Provider payouts happen after the real invoice payment callback.
        // If that callback paid today's final work, protect just the floor;
        // while unpaid, keep one next invoice available for the queue.
        struct PublicBuildReserve {
            std::string project;
            Money cash_floor,next_invoice;
        };
        std::map<std::string,PublicBuildReserve> public_build_reserves;
        for(const auto& [id,build]:active_public_builds) {
            const auto& offer=*build.offer;
            const bool taking_work=build.invoice_work_limit>0;
            // Native ordering allows one unfinished order per treasury.
            // Protect the cap even on older saves restored with new offers.
            public_build_reserves.try_emplace(offer.project.client,PublicBuildReserve{
                id,offer.treasury_cash_reserve,taking_work?offer.project.cash_price_per_work:0});
        }
        for(const auto& offer:decisions.public_construction_offers) {
            const auto slot=public_build_reserves.find(offer.project.client);
            // A passive facility has no sellable output. Reuse the actual
            // construction material market for the ordinary work gate.
            if(slot!=public_build_reserves.end()&&slot->second.project==offer.project.id&&
               slot->second.next_invoice>0)
                decisions.investments.push_back({offer.project.id,
                    offer.operating_recipe()?offer.recipe.outputs.front().good:offer.project.material_good,
                    offer.treasury_cash_reserve,1,1});
        }
        const auto public_build_floor=[reserves=std::move(public_build_reserves)]
            (phasegh::Stage& gh,const std::string& treasury) {
                const auto reserve=reserves.find(treasury);
                if(reserve==reserves.end())return Money{0};
                const auto& [project,cash_floor,next_invoice]=reserve->second;
                const auto& p=gh.phase_d().state().constructions.at(project);
                return phaseb::add_checked(cash_floor,
                    p.paid_work<p.work_required?next_invoice:0);
            };
        std::set<std::string> autonomous_projects;
        for(const auto& [id,project]:industry.constructions) {
            if(game_c.command_processed(public_build_key(id))||
               game_c.firm_bankrupt(project.client) ||
               project.ready||project.commissioned||
               project.accepted_work>=project.work_required||
               std::any_of(decisions.investments.begin(),decisions.investments.end(),
                    [&](const Investment& p){return p.construction_project==id;}))
                continue;
            // An existing registered construction design is the only source
            // of new factory type/technology/cost; no guessed blueprint.
            for(const auto& [recipe_id,recipe]:industry.recipes) {
                (void)recipe_id;
                if(recipe.site!=project.target_site||recipe.outputs.empty())continue;
                const auto quote=enterprise_ai::evaluate(
                    game_c,industry,world_.engine().base().spatial(),
                    world_.engine().commerce(),recipe,date.day,dim,&project,
                    world_.day_index());
                if(!quote.valid || quote.demand_batches<=0)continue;
                if(!game_c.has_market(project.region,quote.product))continue;
                const Money capex=times(project.work_required,project.cash_price_per_work);
                const Money operating_reserve=std::max(
                    decisions.autonomous_factory_cash_reserve,
                    quote.wages_per_batch);
                const Money capital=phaseb::add_checked(
                    game_c.phase_d_cash_available(project.client),
                    decisions.allow_collateralized_enterprise_credit?
                        enterprise_ai::approved_credit_remaining(
                            game_c,world_.engine().commerce(),project.client):0);
                if(capital<phaseb::add_checked(capex,operating_reserve))continue;
                const Quantity batches=std::min({
                    quote.demand_batches,quote.feasible_supply_batches,
                    project.target_capacity/recipe.capacity_per_batch});
                if(batches<=0||
                   times(times(quote.margin_per_batch,batches),12)<=capex)continue;
                decisions.investments.push_back(
                    Investment{id,quote.product,operating_reserve,1,1});
                autonomous_projects.insert(id);
                break;
            }
        }
        struct NationalBudgetDay {
            // Preserve auction allocation order for shared investors and
            // sorted country order for public service payout.
            std::vector<std::string> order;
            std::map<std::string,NationalBudgetEnvelope> by_country;
            void append(NationalBudgetEnvelope envelope) {
                order.push_back(envelope.country);
                by_country.emplace(order.back(),std::move(envelope));
            }
        };
        // Bond subscriptions run before wage holds. Protect today's real
        // contracts and outstanding payables using one read-only payroll view.
        const auto payroll_due=std::make_shared<std::map<std::string,Money>>();
        if(!decisions.sovereign_financing.empty()||!decisions.national_budget_envelopes.empty()||
           decisions.auto_national_budgets_from_actual_services)
            plan[1].push_back([payroll_due,date,dim,scenario_payroll](phasegh::Stage& gh) {
                const auto& c=gh.phase_c();
                for(const auto& [id,claim]:c.wage_arrears()) {
                    (void)id;
                    auto& due=(*payroll_due)[claim.employer];
                    due=phaseb::add_checked(due,claim.outstanding);
                }
                for(const auto& [id,job]:c.people().jobs()) {
                    if(job.count<=0||job.wage_per_month<=0||
                       scenario_payroll.contains(job.employer)||c.firm_bankrupt(job.employer))continue;
                    auto& due=(*payroll_due)[job.employer];
                    due=phaseb::add_checked(due,daily_increment(c.live_contract_monthly_payroll(id),date.day,dim));
                }
            });
        const auto free_for_bonds=[payroll_due](const auto& c,const std::string& buyer) {
            const auto it=payroll_due->find(buyer);
            const auto owed=it==payroll_due->end()?0:it->second;
            const auto cash=c.phase_d_cash_available(buyer);
            return cash>owed?cash-owed:Money{0};
        };
        auto national_day=std::make_shared<NationalBudgetDay>();
        for(const auto& budget:decisions.national_budget_envelopes)
            national_day->append(budget);
        const bool has_budget_plan=decisions.auto_national_budgets_from_actual_services||
                                   !national_day->order.empty();
        // Read actual dated laws after Stage0 has applied them. Freeze the
        // automatic envelopes once before Stage1 auctions, for Stage5 as well.
        if(decisions.auto_national_budgets_from_actual_services) {
            std::set<std::string> managed(national_day->order.begin(),
                                          national_day->order.end());
            for(const auto& b:decisions.sovereign_financing)
                managed.insert(b.country);
            plan[1].push_back([national_day,payroll_due,managed=std::move(managed),
                               programs=decisions.public_budget,date,dim,
                               today=world_.day_index()]
                              (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                for(const auto& [country,government]:c.governments()) {
                    (void)government;
                    if(managed.contains(country)||!c.has_country_treasury(
                            country))continue;
                    const auto fiscal=c.country_fiscal(country);
                    Money real_need=0;
                    for(const auto& [id,svc]:c.public_institutions()) {
                        const auto slots=c.public_clinic_fundable_slots(id,country);
                        if(slots<=0||!c.has_market(svc.region,svc.good)||
                           c.phase_d_workforce(svc.operator_id)<=0)
                            continue;
                        const Quantity throughput=daily_budget::increment(
                            slots,date.day,dim);
                        const Quantity on_hand=c.stock(
                            svc.operator_id,svc.region,svc.good);
                        const Quantity units=std::min(throughput,on_hand);
                        if(units>0)
                            real_need=phaseb::add_checked(real_need,
                                times(units,c.market(
                                    svc.region,svc.good).price));
                    }
                    for(const auto& public_program:programs)
                        if(public_program.country==country&&
                           valid_public_budget_recipient(c,public_program))
                            real_need=phaseb::add_checked(real_need,
                                public_program.daily_spending_limit);
                    // Pensions draw only from the remaining Stage5 budget.
                    // They must never create a new borrowing requirement.
                    // Opening contractual principal is a funding requirement,
                    // not new gross borrowing headroom (C-E4-4 / E4-5).
                    auto committed=c.sovereign_service_due(country,today);
                    if(const auto it=payroll_due->find(fiscal.treasury);it!=payroll_due->end())
                        committed=phaseb::add_checked(committed,it->second);
                    if(real_need<=0&&committed<=0)continue;
                    // Preserve the zero envelope for otherwise payable
                    // programs; absence would bypass the shared Stage5 cap.
                    if(const auto cap=c.civilian_spending_cap(country))
                        real_need=std::min(real_need,*cap);
                    const Money observed_receipts=std::max<Money>(
                        0,fiscal.realized_revenue);
                    // The cumulative borrowing ceiling is anchored to
                    // independently realized treasury receipts, NOT existing
                    // bond principal plus receipts. Adding existing principal
                    // here would create new unearned debt headroom every day.
                    const Money unsecured_ceiling=std::max<Money>(
                        1,observed_receipts);
                    const Money daily_financing_need=phaseb::add_checked(
                        real_need,committed);
                    NationalBudgetEnvelope envelope;
                    envelope.country=country;
                    envelope.reserve_cash=0;
                    envelope.maximum_daily_spending=real_need;
                    envelope.target_cash=committed;
                    envelope.maximum_daily_new_bonds=
                        std::max<Money>(1,daily_financing_need);
                    envelope.maximum_total_bond_principal=
                        std::max<Money>(1,unsecured_ceiling);
                    envelope.minimum_coupon_ppm=
                        c.annual_bank_interest_ppm();
                    envelope.maximum_coupon_ppm=envelope.minimum_coupon_ppm;
                    envelope.maturity_days=365; // declared game policy, not historical rate
                    envelope.offer_to_operating_firms=
                        envelope.minimum_coupon_ppm>0;
                    envelope.finance_real_public_services=true;
                    national_day->append(std::move(envelope));
                }
            });
        }
        // A solvent private buyer must really fund each bond. Mere
        // government demand for funds never creates an investor deposit.
        for(const auto& financing:decisions.sovereign_financing)
            plan[1].push_back([financing,free_for_bonds,today=world_.day_index()](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                if(!c.has_country_treasury(financing.country)||
                   !c.has_actor(financing.investor))return;
                const auto fiscal=c.country_fiscal(financing.country);
                if(fiscal.cash>=financing.target_treasury_liquidity)return;
                const Money live=c.sovereign_bond_principal(financing.country);
                if(live>=financing.max_total_bond_principal)return;
                const Money investor_free=std::max<Money>(0,
                    free_for_bonds(c,financing.investor)-
                    financing.investor_reserve);
                const Money face=std::min({
                    financing.target_treasury_liquidity-fiscal.cash,
                    financing.max_daily_bond_issue,
                    financing.max_total_bond_principal-live,
                    investor_free});
                if(face<=0)return;
                const auto id="P0:SOVEREIGN:"+financing.country+":"+
                              std::to_string(today);
                const auto& prime=c.executive_head(financing.country);
                c.issue_sovereign_bond(id,financing.country,prime,
                    financing.investor,face,financing.annual_coupon_ppm,
                    today,phaseb::add_checked(today,financing.maturity_days));
            });
        // Each country's financing requirement is determined from its real
        // C treasury, not a fictitious construction point budget. Private
        // bids are sorted by required coupon and capped by actual cash.
        if(has_budget_plan)
            plan[1].push_back(
                [national_day,free_for_bonds,orders=decisions.bond_buyer_orders,
                 today=world_.day_index()](phasegh::Stage& gh) {
                    auto& c=gh.phase_c();
                    const auto finance=[&](const NationalBudgetEnvelope& national) {
                        if(!c.has_country_treasury(national.country))return;
                        const auto fiscal=c.country_fiscal(national.country);
                        const Money desired=phaseb::add_checked(
                            national.target_cash,national.maximum_daily_spending);
                        const Money available=std::max<Money>(0,c.phase_d_cash_available(fiscal.treasury));
                        if(available>=desired||
                           fiscal.bond_principal>=
                             national.maximum_total_bond_principal)return;
                        Money want=std::min({
                            desired-available,
                            national.maximum_daily_new_bonds,
                            national.maximum_total_bond_principal-
                                fiscal.bond_principal});
                        std::vector<BondBuyerOrder> bids;
                        for(const auto& order:orders)
                            if(order.country==national.country)
                                bids.push_back(order);
                        if(national.offer_to_operating_firms&&
                           national.minimum_coupon_ppm>0&&
                           national.maximum_coupon_ppm>=
                             c.annual_bank_interest_ppm()) {
                            std::set<std::string> contacted;
                            for(const auto& [site,f]:c.facilities()) {
                                (void)site;
                                const auto& owner=f.owner;
                                if(!contacted.insert(owner).second||
                                   c.firm_bankrupt(owner)||!c.has_actor(owner)||
                                   c.has_government(owner)||
                                   owner==fiscal.treasury ||
                                   std::any_of(bids.begin(),bids.end(),
                                        [&](const auto& bid){
                                            return bid.buyer==owner;
                                        }))continue;
                                const Money free=std::max<Money>(0,
                                    free_for_bonds(c,owner));
                                if(free<=1)continue;
                                const Money reserve=free-free/4;
                                if(free-reserve<=0)continue;
                                bids.push_back({national.country,owner,
                                    free-reserve,reserve,
                                    c.annual_bank_interest_ppm()});
                            }
                        }
                        std::sort(bids.begin(),bids.end(),
                            [](const auto& a,const auto& b) {
                                return std::tuple{a.minimum_coupon_ppm,a.buyer}<
                                       std::tuple{b.minimum_coupon_ppm,b.buyer};
                            });
                        for(const auto& bid:bids) {
                            if(want<=0)break;
                            if(!c.has_actor(bid.buyer)||
                               c.firm_bankrupt(bid.buyer)||
                               bid.buyer==fiscal.treasury)continue;
                            const int coupon=std::max(
                                national.minimum_coupon_ppm,
                                bid.minimum_coupon_ppm);
                            if(coupon>national.maximum_coupon_ppm)continue;
                            const Money liquidity=free_for_bonds(c,bid.buyer);
                            if(liquidity<=bid.cash_reserve)continue;
                            const Money purchase=std::min({
                                want,bid.max_daily_subscription,
                                liquidity-bid.cash_reserve});
                            if(purchase<=0)continue;
                            const auto id="P0:AUCTION:"+national.country+":"+
                                std::to_string(today)+":"+bid.buyer;
                            const auto& prime=
                                c.executive_head(national.country);
                            c.issue_sovereign_bond(id,national.country,prime,
                                                  bid.buyer,purchase,coupon,today,
                                phaseb::add_checked(today,national.maturity_days));
                            want-=purchase;
                        }
                    };
                    for(const auto& country:national_day->order)
                        finance(national_day->by_country.at(country));
                });
        auto salary_shortfall=std::make_shared<std::set<std::string>>();
        auto new_wage_reservations=std::make_shared<
            std::vector<std::tuple<std::string,std::string,Money>>>();
        // Resolve sector from commissioned sites in the worker's region.
        // Mixed and unclassified employers get only the ordinary country rate.
        using SectorIndex=std::map<std::pair<std::string,std::string>,std::string>;
        auto sectors=std::make_shared<SectorIndex>();
        for(const auto& [site,f]:game_c.facilities()) {
            const auto it=industry.site_archetypes.find(site);
            const auto* type=it==industry.site_archetypes.end()?nullptr:building::find(it->second);
            std::string group;
            if(type) {
                if(type->industry=="MANU")group="manufacturing";
                else if(type->throughput_modifier=="building_group_bg_plantations_throughput_add")
                    group="plantations";
                else if(type->throughput_modifier=="building_group_bg_agriculture_throughput_add")
                    group="agriculture";
                else if(type->throughput_modifier=="building_group_bg_ranching_throughput_add")
                    group="ranching";
            }
            auto [position,first]=sectors->try_emplace({f.owner,f.region},group);
            if(!first&&position->second!=group)position->second.clear();
        }
        const auto sector_for=[sectors](const auto& c,Id id,const std::string& owner)->std::string_view {
            if(!c.people().has_slice(id))return {};
            const auto& region=c.people().demographic(c.people().slice(id).key.demographic).region;
            const auto it=sectors->find({owner,region});
            return it==sectors->end()?std::string_view{}:std::string_view(it->second);
        };
        std::set<Id> preplanned_payroll_slices;
        // A real Employment contract can pay a real household wallet each
        // calendar day. The C bank/tax ledger remains the sole authority.
        // P0 scenario payroll, when explicitly configured, owns that firm's
        // remuneration and must not be paid for a second time.
        for(const auto& [slice_id,contract]:game_c.people().jobs()) {
            if(contract.count<=0||contract.wage_per_month<=0||
               scenario_payroll.contains(contract.employer)||
               game_c.firm_bankrupt(contract.employer))continue;
            const auto& slice=game_c.people().slice(slice_id);
            const auto& dem=game_c.people().demographic(slice.key.demographic);
            const auto wallet="HH:"+std::to_string(slice.key.household);
            if(!game_c.has_actor(contract.employer))continue;
            const auto sovereign=game_c.sovereignty(dem.region);
            if(game_c.has_government(sovereign)&&
               !game_c.has_country_treasury(sovereign))
                continue;
            if(!game_c.has_government(sovereign)&&
               (game_c.has_any_government()||!game_c.has_actor(sovereign)))
                continue;
            const auto treasury=game_c.has_government(sovereign)?
                                 game_c.country_treasury(sovereign):sovereign;
            if(contract.employer==wallet||wallet==treasury||
               (contract.employer==treasury&&!game_c.has_government(sovereign)))continue;
            const auto employer=contract.employer;
            preplanned_payroll_slices.insert(slice_id);
            const auto purpose="P0:CONTRACT-WAGE:"+std::to_string(world_.day_index())+
                               ":"+std::to_string(slice_id);
            auto reserved=std::make_shared<Money>(0);
            plan[1].push_back(
                [slice_id,employer,purpose,date,dim,reserved,
                 salary_shortfall](phasegh::Stage& gh) {
                    auto& c=gh.phase_c();
                    const auto* now=c.people().job(slice_id);
                    if(!now||now->employer!=employer||now->count<=0||
                       now->wage_per_month<=0||c.firm_bankrupt(employer))return;
                    const Money full_month=c.live_contract_monthly_payroll(slice_id);
                    const Money today=daily_increment(full_month,date.day,dim);
                    const Money available=c.phase_d_cash_available(employer);
                    const Money payable=std::min(today,std::max<Money>(0,available));
                    if(payable<today)salary_shortfall->insert(employer);
                    if(payable<=0)return;
                    c.phase_d_reserve_cash(employer,purpose,payable);
                    *reserved=payable;
                });
            plan[5].push_back(
                [slice_id,employer,purpose,date,dim,reserved,sector_for,
                 today=world_.day_index()](phasegh::Stage& gh) {
                    auto& c=gh.phase_c();
                    if(*reserved>0)
                        c.phase_d_release_cash(employer,purpose,*reserved);
                    c.phase_time_accrue_live_contract_wage(
                        slice_id,employer,purpose,date.day,dim,today,sector_for(c,slice_id,employer));
                });
        }
        // Jobs accepted at Stage2 did not exist when the Stage1 wage plan
        // was assembled. Accrue their first day's real salary at Stage5
        // rather than silently giving newly recruited workers an unpaid day.
        // Those claims join the same C arrears and tax settlement below.
        plan[5].push_back([preplanned_payroll_slices,scenario_payroll,sector_for,
                           date,dim,today=world_.day_index()](phasegh::Stage& gh) {
            auto& c=gh.phase_c();
            for(const auto& [slice_id,job]:c.people().jobs()) {
                if(preplanned_payroll_slices.contains(slice_id)||
                   job.count<=0||job.wage_per_month<=0||
                   scenario_payroll.contains(job.employer)||
                   c.firm_bankrupt(job.employer))continue;
                const auto claim="P0:CONTRACT-WAGE:"+
                    std::to_string(today)+":"+std::to_string(slice_id);
                c.phase_time_accrue_live_contract_wage(
                    slice_id,job.employer,claim,date.day,dim,today,sector_for(c,slice_id,job.employer));
            }
        });
        // Earned wages are accrued by the preceding Stage5 employer
        // commands. Creditors are now paid before optional public transfers,
        // dividends or other discretionary local business expenditures.
        auto contract_wages=decisions.observe_household_need_settlements?
            std::make_shared<std::map<std::string,daily::HouseholdContractWageReceipt>>():nullptr;
        plan[5].push_back([new_wage_reservations,contract_wages,
                today=world_.day_index()](phasegh::Stage& gh) {
            auto& c=gh.phase_c();
            for(const auto& [owner,purpose,amount]:*new_wage_reservations)
                c.phase_d_release_cash(owner,purpose,amount);
            if(contract_wages) {
                for(const auto& [id,claim]:c.wage_arrears()) {
                    if(claim.issued_day!=today||!claim.worker.starts_with("HH:"))continue;
                    auto& row=(*contract_wages)[claim.worker];
                    row.earned_gross=phaseb::add_checked(row.earned_gross,claim.accrued);
                }
                c.phase_time_settle_wage_arrears(today,[&](const auto& claim,Money net){
                    if(!claim.worker.starts_with("HH:"))return;
                    auto& row=(*contract_wages)[claim.worker];
                    auto& total=claim.issued_day==today?row.newly_paid_net:row.arrears_paid_net;
                    total=phaseb::add_checked(total,net);
                });
            } else c.phase_time_settle_wage_arrears(today);
            c.phase_time_settle_bankrupt_reparations();
        });
        std::shared_ptr<std::map<std::string,Money>> registered_dividends;
        if(date.day==1&&!decisions.registered_dividend_reserves.empty()) {
            if(decisions.observe_household_need_settlements)
                registered_dividends=std::make_shared<std::map<std::string,Money>>();
            plan[5].push_back([firms=decisions.registered_dividend_reserves,
                    registered_dividends](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                if(!registered_dividends) {
                    c.phase_time_share_private_goods_surplus(firms);
                    return;
                }
                c.phase_time_share_private_goods_surplus(firms,
                    [&](const auto& wallet,Money net) {
                        auto& total=(*registered_dividends)[wallet];
                        total=phaseb::add_checked(total,net);
                    });
            });
        }
        if(date.day==1 && decisions.autonomous_tax_step_ppm>0)
            plan[9].push_back(
                [step=decisions.autonomous_tax_step_ppm,
                 ceiling=decisions.autonomous_tax_ceiling_ppm,
                 players=decisions.player_controlled_countries](phasegh::Stage& gh) {
                    auto& c=gh.phase_c();
                    for(const auto& [country,gov]:c.governments()) {
                        // Current session selection applies from its first day;
                        // the committed Phase C mark also survives native reload.
                        if(players.contains(country)||c.p1_is_player_country(country)||
                           !c.has_country_treasury(country)||
                           c.has_pending_country_tax(country))continue;
                        const auto ballot=c.country_elections().find(country);
                        if(ballot==c.country_elections().end())continue;
                        const auto fiscal=c.country_fiscal(country);
                        if(fiscal.bank_debt<=fiscal.cash ||
                           fiscal.income_tax_ppm>=ceiling)continue;
                        // Never presume that opposition parties will vote
                        // together. Only a recorded single-party majority
                        // may authorize this bounded default fiscal response.
                        std::string majority;
                        People seats=0;
                        for(const auto& [party,n]:ballot->second.seats)
                            if(n>=gov.quorum && (majority.empty()||n>seats)) {
                                majority=party;
                                seats=n;
                            }
                        // Historical seats can outlive dissolution or a
                        // switch to direct executive tax authority. Neither
                        // authorizes this parliamentary-only AI response.
                        if(majority.empty()||c.p4_parliament_dissolved(country)||
                           c.country_tax_uses_direct_executive(country))continue;
                        const auto legal_ceiling=c.p2_rule(
                            country,country,phasec::P2ClauseKind::income_tax_max_ppm)
                            .value_or(1'000'000);
                        const auto legal_floor=c.p2_rule(
                            country,country,phasec::P2ClauseKind::income_tax_min_ppm)
                            .value_or(0);
                        const int next=std::min({ceiling,
                            static_cast<int>(legal_ceiling),
                            fiscal.income_tax_ppm+step});
                        if(next>fiscal.income_tax_ppm&&next>=legal_floor)
                            c.propose_tax_law(country,c.executive_head(country),
                                               {majority},next);
                    }
                });
        // Keep this default state reaction deliberately defensive:
        // when residents already lacked real food, an existing food import
        // tariff can be removed. It cannot create a free subsidy, goods,
        // policies for unrelated commodities, or override an explicit
        // campaign CountryAI directive.
        std::set<std::string> scripted_food_tariffs;
        for(const auto& p:decisions.countries)
            if(p.good=="food")scripted_food_tariffs.insert(p.country);
        plan[0].push_back(
            [date,today=world_.day_index(),scripted_food_tariffs](phasegh::Stage& gh) {
                const auto& c=gh.phase_c();
                std::set<std::string> treated;
                for(const auto& [region,unmet]:c.regional_food_grievances()) {
                    if(unmet<=0||!c.has_market(region,"food"))continue;
                    // General deprivation cannot identify the good that was
                    // missing when both staple markets are present. Require
                    // yesterday's direct evidence for the tariffed good.
                    if(c.has_market(region,"groceries")&&
                       c.previous_daily_solvent_unmet(region,"food",today)<=0)
                        continue;
                    const auto& country=c.sovereignty(region);
                    if(scripted_food_tariffs.contains(country) ||
                       !c.has_government(country) ||
                       !treated.insert(country).second)continue;
                    const auto key=std::make_pair(country,std::string("food"));
                    auto it=gh.diplomacy().tariffs.find(key);
                    if(it==gh.diplomacy().tariffs.end()||it->second.ppm==0)
                        continue;
                    const auto& prime=c.executive_head(country);
                    if(!gh.automatic_tariff_authorized(country,prime))continue;
                    gh.adopt_tariff_daily(
                        "P0:auto-food-import-relief:"+country+":"+
                        std::to_string(date.year)+"-"+std::to_string(date.month)+
                        "-"+std::to_string(date.day),
                        country,"food",0,prime);
                }
            });
        for(const auto& ai:decisions.countries) {
            plan[0].push_back([ai,date](phasegh::Stage& gh) {
                const auto& c=gh.phase_c();
                if(c.sovereignty(ai.domestic_region)!=ai.country||
                   !gh.automatic_tariff_authorized(ai.country,ai.prime_minister))return;
                const auto& quote=c.market(ai.domestic_region,ai.good);
                const auto available=c.stock(ai.domestic_seller,ai.domestic_region,ai.good);
                const auto desired=(quote.price<ai.protect_below_price &&
                                    available>=ai.surplus_stock_threshold)?
                                    ai.protective_tariff_ppm:std::int64_t{0};
                // A policy preference is not legal authority. Stage0 has
                // already applied effective laws for this importing country.
                const auto duty=std::min(desired,
                    gh.legal_import_tariff_ceiling(ai.country));
                const auto key=std::make_pair(ai.country,ai.good);
                auto prior=gh.diplomacy().tariffs.find(key);
                if(prior!=gh.diplomacy().tariffs.end()&&prior->second.ppm==duty)return;
                gh.adopt_tariff_daily("P0:daily-tariff:"+ai.country+":"+ai.good+":"+
                    std::to_string(date.year)+"-"+std::to_string(date.month)+"-"+
                    std::to_string(date.day),ai.country,ai.good,duty,ai.prime_minister);
            });
        }
        // Merchant companies declare only their genuine home region and
        // account; G finds sources, goods and transport itself each day.
        for(const auto& office:decisions.merchant_offices)
            plan[1].push_back([office](phasegh::Stage& gh) {
                gh.register_daily_merchant(office);
            });
        // Unsecured construction credit is quoted below only for work that can proceed.
        // Only private construction orders use household investment efficiency.
        // Share titles and effective regional laws are unchanged by planning
        // another order in this Stage1, so reuse the owner/jurisdiction quote.
        auto investment_rates=std::make_shared<
            std::map<std::pair<std::string,std::string>,std::int64_t>>();
        // Only the built-in Stage1 construction callbacks share this
        // regional headcount. Each order rereads legal/financial/staff data.
        auto construction_population=std::make_shared<
            std::optional<phasec::IntegratedWorld::P1PopulationTotals>>();
        auto construction_staff=std::make_shared<std::map<std::string,People>>();
        std::set<std::string> detailed_projects;
        for(const auto& [id,package]:industry.work_packages) {
            (void)id;
            detailed_projects.insert(package.project);
        }
        const auto ordinary_construction=[projects=std::move(detailed_projects)](
                const phased::ConstructionProject& p) {
            return !p.permit_required&&!p.inspection_required&&
                   !p.allow_accrued_invoice_commission&&!projects.contains(p.id);
        };
        const auto active_construction=[date,dim,today=world_.day_index()](
                phasegh::Stage& gh,const Investment& investment,bool generated) {
            auto& c=gh.phase_c();
            const auto& domain=gh.phase_d().state();
            const auto& p=domain.constructions.at(investment.construction_project);
            if(generated&&p.id.starts_with("AUTO:PROJECT:")&&
               c.outstanding_worker_wages(p.client)>0)return false;
            if(p.ready||p.commissioned||p.accepted_work>=p.work_required ||
               c.market(p.region,investment.output_good).price<investment.minimum_output_price)
                return false;
            if(!generated)return true;
            for(const auto& [recipe_id,recipe]:domain.recipes) {
                (void)recipe_id;
                if(recipe.site!=p.target_site)continue;
                const auto q=enterprise_ai::evaluate(c,domain,gh.geography().spatial(),
                    gh.commerce(),recipe,date.day,dim,&p,today);
                if(q.valid&&q.product==investment.output_good)return true;
            }
            return false;
        };
        for(const auto& investment:decisions.investments) {
            auto work=std::make_shared<Quantity>(0);
            const bool generated=autonomous_projects.contains(investment.construction_project);
            const auto& project=industry.constructions.at(investment.construction_project);
            const bool ordinary=ordinary_construction(project);
            const auto public_build=active_public_builds.find(investment.construction_project);
            const bool public_funded=public_build!=active_public_builds.end();
            const Quantity invoice_work_limit=public_funded
                ?public_build->second.invoice_work_limit:std::numeric_limits<Quantity>::max();
            plan[1].push_back([investment,work,generated,investment_rates,
                construction_population,construction_staff,active_construction,ordinary,
                invoice_work_limit,today=world_.day_index(),
                bank_credit=decisions.allow_endogenous_investment_credit&&!public_funded?
                    std::optional{decisions.bank_credit_rule}:std::nullopt,
                collateral_credit=decisions.allow_collateralized_enterprise_credit&&!public_funded]
                (phasegh::Stage& gh){
                const auto& domain=gh.phase_d().state();
                const auto& p=domain.constructions.at(investment.construction_project);
                auto& c=gh.phase_c();
                if(!active_construction(gh,investment,generated))return;
                const Quantity materials=c.phase_d_material_available(
                              p.contractor,p.region,p.material_good)/p.material_per_work;
                const People available_staff=c.phase_d_workforce(p.contractor);
                const People staff=ordinary?std::max<People>(0,
                    available_staff-(*construction_staff)[p.contractor]):available_staff;
                if(materials<=0||staff<p.workers_per_work)return;
                Quantity work_budget=investment.maximum_daily_work;
                const auto country=c.sovereignty(p.region);
                const bool privately_funded=
                    !c.has_country_treasury(country)||
                    p.client!=c.country_treasury(country);
                if(privately_funded) {
                    const auto effect=phaseb::add_checked(
                        c.p2_private_construction_order_modifier_ppm(country),
                        c.p3_private_investment_bonus_ppm(country,p.client));
                    const auto rate=std::clamp<std::int64_t>(
                        1'000'000+effect,0,2'000'000);
                    work_budget=phaseb::add_checked(
                        phaseb::mul_checked(work_budget/1'000'000,rate),
                        phaseb::mul_checked(work_budget%1'000'000,rate)/1'000'000);
                }
                // 1.15: excess Bureaucracy increases feasible paid
                // construction speed, without manufacturing inputs or cash.
                const auto administration=c.p1_bureaucracy_for_batch(
                    country,*construction_population);
                if(administration.capacity.complete&&
                   administration.construction_bonus_ppm>0) {
                    const auto rate=static_cast<std::int64_t>(
                        1'000'000+administration.construction_bonus_ppm);
                    work_budget=phaseb::add_checked(
                        phaseb::mul_checked(work_budget/1'000'000,rate),
                        phaseb::mul_checked(work_budget%1'000'000,rate)/
                        1'000'000);
                }
                // Source-branch edict modifies the existing national/legal
                // ceiling. Real staff, materials and cash still bound work.
                const auto decree=c.p1_region_decree_bonus_ppm(
                    country,p.region,phasec::P1DecreeKind::construction_drive);
                if(decree>0)
                    work_budget=phaseb::add_checked(work_budget,
                        phaseb::add_checked(
                            phaseb::mul_checked(work_budget/1'000'000,decree),
                            phaseb::mul_checked(work_budget%1'000'000,decree)/
                                1'000'000));
                if(privately_funded&&work_budget>0) {
                    const auto [rate,new_rate]=investment_rates->try_emplace(
                        {p.client,country},1'000'000);
                    if(new_rate)
                        rate->second+=static_cast<std::int64_t>(std::llround(
                            c.p2_real_investment_pool_efficiency(p.client,country)*
                            1'000'000.0));
                    // The new uplift may not reserve extra construction cash
                    // before existing creditors or workers. Neutral/negative
                    // rates leave the underlying payment rules untouched.
                    if(rate->second!=1'000'000&&
                       (rate->second<1'000'000||
                        (!c.firm_bankrupt(p.client)&&
                         c.outstanding_worker_wages(p.client)==0))) {
                        // Difference of two cumulative daily quotas, using
                        // only today's rate (no backlog or retroactive credit).
                        // The fractional term repeats every million days at
                        // most; bounded remainders fit checked int64 arithmetic.
                        constexpr std::int64_t ppm=1'000'000;
                        const auto tail=phaseb::mul_checked(
                            work_budget%ppm,rate->second);
                        const auto fraction=tail%ppm;
                        const auto day=today%ppm;
                        const auto extra=
                            phaseb::mul_checked(fraction,day+1)/ppm-
                            phaseb::mul_checked(fraction,day)/ppm;
                        work_budget=phaseb::add_checked(
                            phaseb::mul_checked(work_budget/ppm,rate->second),
                            phaseb::add_checked(tail/ppm,extra));
                    }
                }
                const auto trait=phaseb::add_checked(
                    c.p3_trait_modifier_ppm(
                        country,"state_construction_mult"),
                    c.p1_local_decree_ppm(
                        country,p.region,"state_construction_mult"));
                if(work_budget<=0 || trait<=-1'000'000)return;
                Money free=c.phase_d_cash_available(p.client);
                // Only a previously approved real collateral line may fund
                // the shortfall. Stage1 G draws post the original C loan.
                if(collateral_credit && free<
                      phaseb::add_checked(investment.reserve_cash,
                                          p.cash_price_per_work)) {
                    const Money request=phaseb::add_checked(
                        investment.reserve_cash,p.cash_price_per_work)-free;
                    (void)enterprise_ai::draw_documented_credit(
                        gh,p.client,request,p.region,p.material_good,
                        p.client==p.contractor?p.material_per_work:0,
                        /*require_full_amount=*/true);
                    free=c.phase_d_cash_available(p.client);
                }
                // Quote unsecured credit only for an active, materially backed
                // work order. Do not draw against the rest of its blueprint.
                Money credit=0;
                if(bank_credit&&privately_funded&&!c.has_government(p.client)&&
                   !c.firm_bankrupt(p.client)&&!c.firm_bankrupt(p.contractor)&&
                   (!p.permit_required||p.permit_valid)&&
                   std::none_of(gh.commerce().credit.begin(),gh.commerce().credit.end(),
                       [&](const auto& row) {
                           const auto& line=row.second;
                           return line.active&&line.borrower==p.client&&line.drawn>0;
                       })) {
                    const Money without_credit=free>investment.reserve_cash?
                        (free-investment.reserve_cash)/p.cash_price_per_work:0;
                    if(without_credit<std::min({work_budget,
                          p.work_required-p.accepted_work,materials,
                          static_cast<Quantity>(staff/p.workers_per_work),
                          invoice_work_limit}))
                        credit=c.assess_investment_credit(p.client,*bank_credit).firm_available;
                }
                const Money funds=free+std::min(credit,std::numeric_limits<Money>::max()-free);
                if(funds<=investment.reserve_cash)return;
                const Quantity affordable=(funds-investment.reserve_cash)/p.cash_price_per_work;
                Quantity n=std::min({work_budget,
                     p.work_required-p.accepted_work,materials,
                     static_cast<Quantity>(staff/p.workers_per_work),affordable});
                // The actual Trade Unions "work to rule" trait modifies
                // paid daily construction work, not a synthetic construction
                // progress bar. Bonuses cannot create additional materials,
                // workers or funds beyond the observed feasible work.

                if(trait<0&&n>0) {
                    const auto legal=std::clamp<std::int64_t>(
                        1'000'000+trait,0,1'000'000);
                    n=std::max<Quantity>(legal>0?1:0,
                        static_cast<Quantity>(
                            phaseb::mul_checked(n/1'000'000,legal)+
                            phaseb::mul_checked(n%1'000'000,legal)/1'000'000));
                }
                if(trait>0&&n>0) {
                    const auto rate=std::clamp<std::int64_t>(
                        1'000'000+trait,1'000'000,2'000'000);
                    const Quantity boosted=phaseb::add_checked(
                        phaseb::mul_checked(n/1'000'000,rate),
                        phaseb::mul_checked(n%1'000'000,rate)/1'000'000);
                    // Extra work is permitted only with actual staff,
                    // delivered material, funds and unfinished scope.
                    n=std::min({boosted,p.work_required-p.accepted_work,
                        materials,
                        static_cast<Quantity>(staff/p.workers_per_work),
                        affordable});
                }
                // Even a positive construction bonus cannot raise today's
                // paid invoice above the ceiling. Each treasury has one offer.
                n=std::min(n,invoice_work_limit);
                if(n<=0)return;
                const Money outlay=investment.reserve_cash+times(n,p.cash_price_per_work);
                if(outlay>free) {
                    const Money needed=outlay-free;
                    if(!bank_credit||c.lend_investment_credit(p.client,needed,*bank_credit)!=needed)
                        throw std::logic_error("construction loan quote changed before work");
                }
                gh.phase_d().plan_work(investment.construction_project,n,ordinary);
                if(ordinary)(*construction_staff)[p.contractor]+=times(n,p.workers_per_work);
                *work=n;
            });
            plan[4].push_back([investment,work,ordinary](phasegh::Stage& gh){
                if(*work>0)
                    gh.phase_d().perform_work(investment.construction_project,*work,ordinary);
            });
            plan[5].push_back([investment,work](phasegh::Stage& gh){
                if(*work>0)gh.phase_d().pay_work(investment.construction_project,*work);
            });
            plan[8].push_back([investment,work](phasegh::Stage& gh){
                if(*work>0)gh.phase_d().capitalize_work(investment.construction_project,*work);
            });
        }
        // P2 operating-cycle procurement uses existing C local markets,
        // G's already-issued collateral lines and the real Stage3 trade
        // ledger. Remote inputs are NEVER teleported: a verified route is
        // only an investment signal until a G shipment actually arrives.
        for(const auto& recipe_id:autonomous_operating_recipes) {
            plan[1].push_back([recipe_id,date,dim,
                collateral_credit=decisions.allow_collateralized_enterprise_credit]
                (phasegh::Stage& gh) {
                if(!collateral_credit)return;
                auto& c=gh.phase_c();
                const auto& domain=gh.phase_d().state();
                const auto& r=domain.recipes.at(recipe_id);
                if(!c.facilities().contains(r.site))return;
                const auto& f=c.facility(r.site);
                const auto estimate=enterprise_ai::evaluate(
                    c,domain,gh.geography().spatial(),
                    gh.commerce(),r,date.day,dim);
                if(!estimate.valid)return;
                const Quantity day_budget=daily_budget::cumulative(
                    f.capacity-f.damaged,date.day,dim);
                const Quantity used=used_site_capacity(domain,r.site,c.month());
                if(day_budget<=used ||
                   day_budget-used<r.capacity_per_batch)return;
                Money purchasing=domain.power_cost(r,f.region);
                for(const auto& input:phased::recipe_input_totals(r)) {
                    const Quantity gap=local_material_shortfall(
                        c,f.owner,f.region,input.good,input.per_unit);
                    if(gap==0)continue;
                    if(!c.has_market(f.region,input.good))return;
                    Quantity local=0;
                    for(const auto& [key,qty]:c.physical_inventory())
                        if(key.region_id==f.region && key.good_id==input.good &&
                           key.holder_id!=f.owner && c.has_actor(key.holder_id))
                            local=phaseb::add_checked(local,qty);
                    if(local<gap)return;
                    purchasing=phaseb::add_checked(purchasing,
                        times(gap,c.market(f.region,input.good).price));
                }
                const Money observed=enterprise_ai::observed_wage(
                    c,f.owner,f.region,date.day,dim);
                if(observed<=0)return;
                const Money target=phaseb::add_checked(purchasing,
                                  times(observed,r.workers_per_batch));
                const Money free=c.phase_d_cash_available(f.owner);
                if(free<target)
                    (void)enterprise_ai::draw_documented_credit(
                         gh,f.owner,target-free);
            });
            const Quantity production_target=decisions.gate_local_input_procurement_by_production?
                same_day_procurement_targets.at(recipe_id):0;
            plan[3].push_back([recipe_id,date,dim,production_target,salary_shortfall]
                              (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& domain=gh.phase_d().state();
                const auto& r=domain.recipes.at(recipe_id);
                if(!c.facilities().contains(r.site))return;
                const auto& f=c.facility(r.site);
                if(c.firm_bankrupt(f.owner) || f.capacity<=f.damaged)return;
                // Stage 4 would have no work if the same selected
                // manufacturer's output target or wage reservation blocks it.
                // A sale after production can still reopen tomorrow's order.
                if(production_target>0&&
                   (salary_shortfall->contains(f.owner)||
                    c.stock(f.owner,f.region,r.outputs.front().good)>=production_target))
                    return;
                const Quantity available=daily_budget::cumulative(
                    f.capacity-f.damaged,date.day,dim);
                const Quantity used=used_site_capacity(domain,r.site,c.month());
                if(available<=used || available-used<r.capacity_per_batch)
                    return;
                // One batch's missing materials are an actual, payable local
                // purchase; the factory cannot consume newly produced goods
                // retroactively from later Stage4.
                for(const auto& input:phased::recipe_input_totals(r)) {
                    if(!c.has_market(f.region,input.good))continue;
                    const Money price=c.market(f.region,input.good).price;
                    Quantity need=local_material_shortfall(
                        c,f.owner,f.region,input.good,input.per_unit);
                    if(need<=0)continue;
                    std::vector<std::string> sellers;
                    for(const auto& [key,available_stock]:c.physical_inventory())
                        if(key.region_id==f.region && key.good_id==input.good &&
                           key.holder_id!=f.owner && c.has_actor(key.holder_id) &&
                           available_stock>0)
                            sellers.push_back(key.holder_id);
                    std::sort(sellers.begin(),sellers.end());
                    sellers.erase(std::unique(sellers.begin(),sellers.end()),sellers.end());
                    for(const auto& seller:sellers) {
                        if(need<=0)break;
                        const Quantity quantity=std::min({
                            need,c.phase_d_material_available(
                                seller,f.region,input.good),
                            c.phase_d_cash_available(f.owner)/price});
                        if(quantity<=0)continue;
                        c.trade(seller,f.owner,f.region,input.good,quantity,price);
                        need-=quantity;
                    }
                }
            });
        }
        const bool migration_week=!decisions.job_migration_markets.empty()&&
                                  world_.day_index()%7==0;
        std::map<std::pair<std::string,std::string>,Money> migration_recruitment;
        auto operating_migration_factories=migration_week?
            std::make_shared<std::vector<OperatingMigrationFactory>>():nullptr;
        auto migrant_arrivals=std::make_shared<std::optional<std::set<Id>>>();
        std::size_t staffing_index=0;
        for(const auto& staffing:decisions.staffing) {
            const bool funded=funded_staffing.contains({staffing.employer,staffing.region});
            if(migration_week&&funded&&decisions.job_migration_markets.contains(staffing.region))
                migration_recruitment[{staffing.employer,staffing.region}]=staffing.monthly_wage;
            if(!funded) {
                plan[2].push_back([staffing,migrant_arrivals,date,dim](phasegh::Stage& gh){
                    hire_available(gh.phase_c(),staffing,*migrant_arrivals,date.day,dim,nullptr);
                });
                continue;
            }
            const auto purpose="P0:NEW-CONTRACT-WAGE:"+std::to_string(world_.day_index())+
                               ":"+std::to_string(staffing_index++);
            plan[2].push_back([staffing,migrant_arrivals,date,dim,purpose,new_wage_reservations,
                               reserve=decisions.staffing_cash_reserve](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& owner=staffing.employer;
                if(!c.has_actor(owner)||c.firm_bankrupt(owner))return;
                const Money spendable=std::max<Money>(0,c.phase_d_cash_available(owner)-
                    c.outstanding_worker_wages(owner));
                const Money opening=std::max<Money>(0,spendable-reserve);
                if(opening<=0)return;
                Money remaining=opening;
                hire_available(c,staffing,*migrant_arrivals,date.day,dim,&remaining);
                if(const Money committed=opening-remaining;committed>0) {
                    c.phase_d_reserve_cash(owner,purpose,committed);
                    new_wage_reservations->emplace_back(owner,purpose,committed);
                }
            });
        }
        // Stage5 automatic wage operations share headcounts with each
        // other, never the earlier Stage1 quote or supplemental commands.
        // Actual office funding, current tax rules and commitments stay live.
        auto wage_population=std::make_shared<
            std::optional<phasec::IntegratedWorld::P1PopulationTotals>>();
        auto dispatch=std::make_shared<phased::Stage::PowerBook>();
        std::map<std::string,Manufacturer> electric;
        for(const auto& firm:decisions.manufacturers) {
            auto workers=std::make_shared<People>(0);
            Money migration_wage=0;
            if(!migration_recruitment.empty()) {
                const auto& f=game_c.facility(industry.recipes.at(firm.recipe).site);
                if(const auto it=migration_recruitment.find({f.owner,f.region});
                   it!=migration_recruitment.end())
                    migration_wage=it->second;
            }
            if(industry.recipes.at(firm.recipe).requires_same_stage_nonstorable_energy) {
                if(!electric.emplace(firm.recipe,firm).second)
                    throw std::invalid_argument("duplicate electrical order");
                plan[4].push_back([dispatch,firm,workers,operating_migration_factories,
                                   migration_wage](phasegh::Stage& gh) {
                    const auto& r=gh.phase_d().state().recipes.at(firm.recipe);
                    const auto& f=gh.phase_c().facility(r.site);
                    if(!dispatch->contains(f.region))return;
                    for(const auto& draw:dispatch->at(f.region).draws)
                        if(draw.recipe==firm.recipe&&draw.batches) {
                            *workers=times(draw.batches,r.workers_per_batch);
                            if(migration_wage>0)
                                operating_migration_factories->push_back({firm,migration_wage});
                        }
                });
            } else plan[4].push_back([firm,date,dim,workers,today=world_.day_index(),
                               salary_shortfall,operating_migration_factories,migration_wage](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& recipe=gh.phase_d().state().recipes.at(firm.recipe);
                if(salary_shortfall->contains(c.facility(recipe.site).owner))
                    return;
                const Quantity batches=available_production(gh.phase_d(),c,firm,date.day,dim,today);
                if(batches<=0)return;
                const auto& r=gh.phase_d().state().recipes.at(firm.recipe);
                gh.phase_d().manufacture_daily(firm.recipe,batches,date.day,dim);
                if(migration_wage>0)operating_migration_factories->push_back({firm,migration_wage});
                *workers=times(batches,r.workers_per_batch);
            });
            if(firm.wage_per_worker_per_day>0)
                plan[5].push_back([firm,workers,wage_population](phasegh::Stage& gh){
                    if(*workers<=0)return;
                    const auto& r=gh.phase_d().state().recipes.at(firm.recipe);
                    const auto& f=gh.phase_c().facility(r.site);
                    const Money gross=times(*workers,firm.wage_per_worker_per_day);
                    gh.phase_c().wages_under_law_impl(f.owner,firm.employee_wallet,
                                                  firm.treasury_wallet,gross,
                                                  gh.phase_c().sovereignty(f.region),
                                                  r.industry_class,wage_population.get());
                });
        }
        // A site operator chooses a real output quantity from target stock,
        // market price, labor, available wages and *cumulative* extraction
        // plus site throughput. No underground reserve counter is created.
        for(const auto& policy:decisions.extractors) {
            auto completed=std::make_shared<Quantity>(0);
            plan[4].push_back([policy,date,dim,completed,
                               salary_shortfall](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& ds=gh.phase_d().state();
                const auto& src=ds.resource_sites.at(policy.resource_site);
                if(salary_shortfall->contains(src.owner))return;
                const auto& facility=c.facility(src.site);
                const auto& quote=c.market(src.region,src.good);
                Money unit_cost=0;
                const auto inputs=phased::input_totals(src.operational_inputs_per_unit);
                for(const auto& input:inputs) {
                    if(!c.has_market(src.region,input.good))return;
                    unit_cost=phaseb::add_checked(unit_cost,
                        times(input.per_unit,
                              c.market(src.region,input.good).price));
                }
                const bool margin=policy.wage_per_unit>0?
                    positive_projected_operating_margin(quote.price,unit_cost,1,
                        policy.wage_per_unit,0,dim):
                    positive_projected_operating_margin(quote.price,unit_cost,
                        src.workers_per_unit,0,highest_monthly_contract_wage(c,src.owner),dim);
                if(!margin||c.stock(src.owner,src.region,src.good)>=policy.target_inventory)
                    return;
                const auto flow=ds.resource_flow_limit(c,src);
                if(flow<src.produced_this_month||
                   facility.capacity<=facility.damaged) return;
                const Quantity target=policy.target_inventory-
                                      c.stock(src.owner,src.region,src.good);
                Quantity available=proportional(flow,date.day,dim);
                if(src.produced_this_month>=available)return;
                available=std::min(available-src.produced_this_month,target);
                if(src.renewable)available=std::min(available,src.standing_biomass);
                const People workers=c.phase_d_workforce(src.owner)-
                                     c.phase_d_shared_labor_used(src.owner);
                if(workers<=0)return;
                available=std::min(available,
                                  static_cast<Quantity>(workers/src.workers_per_unit));
                const Quantity already_site=used_site_capacity(
                    ds,src.site,gh.phase_d().month());
                const Quantity facility_limit=proportional(
                       facility.capacity-facility.damaged,date.day,dim);
                if(already_site>=facility_limit)return;
                available=std::min(available,
                         (facility_limit-already_site)/src.site_service_per_unit);
                for(const auto& input:inputs)
                    available=std::min(available,
                        c.phase_d_material_available(
                            src.owner,src.region,input.good)/input.per_unit);
                if(policy.wage_per_unit>0)
                    available=std::min(available,
                         c.phase_d_cash_available(src.owner)/policy.wage_per_unit);
                if(available<=0)return;
                gh.phase_d().extract_resource_daily(policy.resource_site,
                                                    available,date.day,dim);
                *completed=available;
            });
            if(policy.wage_per_unit>0)
                plan[5].push_back([policy,completed,wage_population](phasegh::Stage& gh){
                    if(*completed<=0)return;
                    const auto& src=gh.phase_d().state().resource_sites.at(
                                              policy.resource_site);
                    gh.phase_c().wages_under_law_impl(src.owner,policy.employee_wallet,
                                  policy.treasury_wallet,
                                  times(*completed,policy.wage_per_unit),
                                  gh.phase_c().sovereignty(src.region),{},wage_population.get());
                });
        }
        auto budget_spent_today=std::make_shared<std::map<std::string,Money>>();
        // Funded, self-scheduling research is an actual D work order:
        // stage1 cash reservation, stage4 lab work/materials, stage5 pay,
        // stage9 verified result. Every lab shares cumulative DAY capacity
        // with manufacturing and geological extraction.
        for(const auto& research:decisions.researches) {
            struct DailyResearchWork { Quantity planned{},actual{}; std::string treasury_country; };
            auto work=std::make_shared<DailyResearchWork>();
            plan[1].push_back([research,date,dim,work,national_day,budget_spent_today,
                               public_build_floor,today=world_.day_index()](phasegh::Stage& gh) {
                const auto& ds=gh.phase_d().state();
                const auto& p=ds.researches.at(research.project);
                if(p.reviewed||p.verified_work>=p.required_evidence||!ds.prerequisites_met(p))return;
                auto& c=gh.phase_c();
                const auto& lab=c.facility(p.lab_site);
                if(lab.capacity<=lab.damaged)return;
                const Quantity used=used_site_capacity(
                    ds,p.lab_site,gh.phase_d().month());
                const Quantity cap=proportional(lab.capacity-lab.damaged,
                                                date.day,dim);
                if(used>=cap)return;
                const People labor=c.phase_d_workforce(p.holder)-
                                  c.phase_d_shared_labor_used(p.holder);
                if(labor<=0)return;
                const Quantity material=c.phase_d_material_available(
                                    p.holder,p.region,p.material_good);
                Money funds=c.phase_d_cash_available(p.sponsor);
                const auto country=c.sovereignty(p.region);
                if(c.has_cabinet(country)&&c.has_country_treasury(country)&&
                   c.country_treasury(country)==p.sponsor) {
                    // Public commissions compete for existing headroom.
                    // They cannot create extra borrowing or outrank debt.
                    work->treasury_country=country;
                    const auto spent=(*budget_spent_today)[country];
                    auto floor=public_build_floor(gh,p.sponsor);
                    if(auto it=national_day->by_country.find(country);it!=national_day->by_country.end())
                        floor=std::max(floor,it->second.reserve_cash);
                    if(funds<=floor)return;
                    funds-=floor;
                    const auto due=c.sovereign_service_due(country,today);
                    if(funds<=due)return;
                    funds-=due;
                    if(auto it=national_day->by_country.find(country);it!=national_day->by_country.end())
                        funds=std::min(funds,it->second.maximum_daily_spending-spent);
                    if(const auto cap=c.civilian_spending_cap(country))funds=std::min(funds,*cap-spent);
                }
                if(funds<=0)return;
                Quantity budget=research.maximum_daily_work;
                if(c.has_government(country)) {
                    // Terakoya is a genuine national education choice that
                    // affects original lab work, including unclassified labs.
                    // Contacts use Phase D's separate instruction receipt.
                    static const auto terakoya_speed=static_cast<std::int64_t>(
                        std::llround(phasec::p2_catalog_raw_modifier(
                            "law_terakoya","country_tech_research_speed_mult")*1'000'000.0));
                    const bool terakoya=
                        c.p2_selected_law(country,"education_system")=="terakoya";
                    auto bonus=terakoya?terakoya_speed:std::int64_t{0};
                    std::string key;
                    if(research.discipline=="military")
                        key="country_military_tech_research_speed_mult";
                    else if(research.discipline=="production")
                        key="country_production_tech_research_speed_mult";
                    else if(research.discipline=="society")
                        key="country_society_tech_research_speed_mult";
                    else if(research.discipline=="spread")
                        key="country_tech_spread_mult";
                    if(!key.empty()) {
                        std::int64_t legal=0;
                        if(research.discipline=="production") {
                            // The one flat canonical production research law
                            // must be genuinely enacted in the lab's sovereign
                            // economy slot, not a name-only scenario overlay.
                            if(c.p2_selected_law(country,"economic_system")=="industry_banned") {
                                static const auto industry_banned=static_cast<std::int64_t>(
                                    std::llround(phasec::p2_catalog_raw_modifier(
                                        "law_industry_banned",
                                        "country_production_tech_research_speed_mult")*1'000'000.0));
                                legal=industry_banned;
                            }
                        } else legal=c.p2_modifier_ppm(country,key);
                        bonus=phaseb::add_checked(bonus,phaseb::add_checked(
                            legal,c.p3_trait_modifier_ppm(country,key)));
                    }
                    if(bonus!=0) {
                        constexpr std::int64_t scale=1'000'000;
                        const auto ppm=std::clamp<std::int64_t>(
                            phaseb::add_checked(scale,bonus),0,2*scale);
                        const auto tail=phaseb::mul_checked(budget%scale,ppm);
                        // Use one calendar rounding rule for every net rate.
                        // Today's fractional quantum is not banked if missed.
                        const auto index=today%scale;
                        const auto remainder=tail%scale;
                        const auto fractional_quota=tail/scale+
                            phaseb::mul_checked(remainder,index+1)/scale-
                            phaseb::mul_checked(remainder,index)/scale;
                        budget=phaseb::add_checked(
                            phaseb::mul_checked(budget/scale,ppm),fractional_quota);
                    }
                }
                const Quantity n=std::min({budget,
                    p.required_evidence-p.verified_work,cap-used,
                    material/p.material_per_work,
                    static_cast<Quantity>(labor/p.workers_per_work),
                    static_cast<Quantity>(funds/p.cash_cost_per_work)});
                if(n<=0)return;
                gh.phase_d().plan_research(research.project,n);
                if(!work->treasury_country.empty()) {
                    auto& reserved=(*budget_spent_today)[work->treasury_country];
                    reserved=phaseb::add_checked(reserved,times(n,p.cash_cost_per_work));
                }
                work->planned=n;
            });
            plan[4].push_back([research,date,dim,work](phasegh::Stage& gh){
                if(work->planned<=0)return;
                auto& d=gh.phase_d();
                auto& c=gh.phase_c();
                const auto& p=d.state().researches.at(research.project);
                const auto& lab=c.facility(p.lab_site);
                const Quantity available_site=std::max<Quantity>(
                    0,lab.capacity-lab.damaged);
                const Quantity used_month=used_site_capacity(d.state(),p.lab_site,d.month());
                const Quantity used_day=c.phase_d_shared_site_used(p.lab_site);
                const Quantity lab_work=std::max<Quantity>(0,std::min(
                    proportional(available_site,date.day,dim)-used_month,
                    available_site-used_day));
                const People labor=std::max<People>(0,c.phase_d_workforce(p.holder)-
                                    c.phase_d_shared_labor_used(p.holder));
                const Quantity material=std::max<Quantity>(0,
                    c.phase_d_material_available(p.holder,p.region,p.material_good));
                // Other Stage4 work may have used today's shared workers or
                // inputs since the cash plan was accepted. Do not duplicate
                // their use, roll back the day, or pay for unperformed work.
                work->actual=std::min({work->planned,lab_work,
                    static_cast<Quantity>(labor/p.workers_per_work),
                    material/p.material_per_work});
                if(work->actual>0)
                    d.perform_research_daily(research.project,work->actual,date.day,dim);
            });
            plan[5].push_back([research,work,budget_spent_today](phasegh::Stage& gh){
                auto& d=gh.phase_d();
                if(work->planned>work->actual)
                    d.cancel_unperformed_daily_research(research.project,
                                                       work->planned-work->actual);
                if(work->planned>work->actual&&!work->treasury_country.empty()) {
                    const auto cost=d.state().researches.at(research.project).cash_cost_per_work;
                    (*budget_spent_today)[work->treasury_country]-=times(work->planned-work->actual,cost);
                }
                if(work->actual>0)d.pay_research(research.project,work->actual);
            });
            plan[9].push_back([research](phasegh::Stage& gh){
                const auto& p=gh.phase_d().state().researches.at(research.project);
                if(!p.reviewed&&gh.phase_d().state().prerequisites_met(p)&&p.verified_work>=p.required_evidence&&
                   p.paid_work>=p.required_evidence)
                    gh.phase_d().review_research(research.project);
            });
        }
        for(const auto& maintenance:decisions.maintenance) {
            auto completed=std::make_shared<Quantity>(0);
            plan[4].push_back([maintenance,completed](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& site=c.facility(maintenance.facility);
                if(site.damaged<=0)return;
                const Quantity available=c.phase_d_material_available(
                       site.owner,site.region,maintenance.building_good);
                const People used=c.phase_d_shared_labor_used(site.owner);
                const People employed=c.phase_d_workforce(site.owner);
                if(employed<=used)return;
                Quantity work=std::min({site.damaged,
                       maintenance.max_daily_restoration,
                       available/maintenance.material_per_unit,
                       (employed-used)/maintenance.workers_per_unit});
                if(work<=0)return;
                if(maintenance.wage_per_worker_per_day>0) {
                    const Money cost=times(times(work,maintenance.workers_per_unit),
                                           maintenance.wage_per_worker_per_day);
                    if(cost>c.phase_d_cash_available(site.owner))return;
                }
                c.phase_time_maintain_facility(maintenance.facility,
                         maintenance.building_good,work,
                         maintenance.material_per_unit,
                         times(work,maintenance.workers_per_unit));
                *completed=work;
            });
            if(maintenance.wage_per_worker_per_day>0)
                plan[5].push_back([maintenance,completed,wage_population](phasegh::Stage& gh) {
                    if(*completed<=0)return;
                    const auto& site=gh.phase_c().facility(maintenance.facility);
                    const Money gross=times(times(*completed,
                          maintenance.workers_per_unit),
                          maintenance.wage_per_worker_per_day);
                    gh.phase_c().wages_under_law_impl(site.owner,
                          maintenance.employee_wallet,
                          maintenance.treasury_wallet,gross,
                          gh.phase_c().sovereignty(site.region),{},wage_population.get());
                });
        }
        for(const auto& credit:decisions.debt_service)
            plan[8].push_back([credit](phasegh::Stage& gh){
                auto& c=gh.phase_c();
                // A scheduled payment cannot divert fresh Stage7 receipts
                // while the borrower's earned payroll remains unpaid.
                if(c.outstanding_worker_wages(credit.borrower)>0)return;
                const Money debt=c.outstanding_loan(credit.borrower);
                const Money available=c.phase_d_cash_available(credit.borrower);
                if(debt<=0||available<=credit.minimum_cash_reserve)return;
                Money remaining=std::min({debt,credit.max_daily_principal,
                               available-credit.minimum_cash_reserve});
                // G trade credit is a bounded legal facility backed by this
                // SAME C bank loan. Retire its utilization before a direct
                // C repayment, otherwise G.drawn would disagree with C debt.
                for(const auto& [id,facility]:gh.commerce().credit) {
                    if(remaining<=0)break;
                    if(!facility.active||facility.borrower!=credit.borrower ||
                       facility.drawn<=0)continue;
                    const Money amount=std::min(remaining,facility.drawn);
                    gh.repay_trade_credit(id,amount);
                    remaining-=amount;
                }
                if(remaining>0)c.repay(credit.borrower,remaining);
            });
        // Observe the settled day's actual needs, not quoted solvent
        // demand or persistent food grievance carried from earlier days.
        auto staple_coverage=std::make_shared<
            std::map<std::string,daily::StapleFoodCoverage>>();
        const auto observe_staple=[staple_coverage](const std::string& region,
                                                  Quantity due,Quantity fulfilled) {
            auto& view=(*staple_coverage)[region];
            view.required=phaseb::add_checked(view.required,due);
            view.fulfilled=phaseb::add_checked(view.fulfilled,fulfilled);
        };
        using NeedSettlements = std::map<daily::HouseholdNeedSettlementKey,
            daily::HouseholdNeedSettlement>;
        auto need_settlements=decisions.observe_household_need_settlements?
            std::make_shared<NeedSettlements>():nullptr;
        const auto observe_need=[need_settlements](const std::string& region,Id household,
                const std::string& good,Quantity due,Quantity fulfilled,Money cash_paid,
                Quantity in_kind,std::optional<Money> required_cash_quote) {
            auto& out=(*need_settlements)[{region,household,good}];
            if(!out.required)out.required_cash_quote=required_cash_quote;
            else if(out.required_cash_quote&&required_cash_quote&&
                    *required_cash_quote<=std::numeric_limits<Money>::max()-*out.required_cash_quote)
                *out.required_cash_quote+=*required_cash_quote;
            else out.required_cash_quote.reset();
            out.in_kind_fulfilled=phaseb::add_checked(out.in_kind_fulfilled,in_kind);
            out.required=phaseb::add_checked(out.required,due);
            out.fulfilled=phaseb::add_checked(out.fulfilled,fulfilled);
            out.cash_paid=phaseb::add_checked(out.cash_paid,cash_paid);
        };
        for(const auto& b:decisions.buyers) {
            plan[7].push_back([b,observe_staple,need_settlements,observe_need](phasegh::Stage& gh){
                auto& c=gh.phase_c();
                if(!c.people().has_slice(b.population_slice))return;
                const auto& row=c.people().slice(b.population_slice);
                const auto& d=c.people().demographic(row.key.demographic);
                if(d.region!=b.region)return;
                const Quantity demand=times(row.count,b.units_per_person_per_day);
                if(demand>0) {
                    const auto opening=need_settlements?c.cash(b.household_actor):0;
                    const Quantity purchased=c.clear_consumer_market(
                        b.seller,b.household_actor,b.region,b.good,demand);
                    if(need_settlements)observe_need(b.region,row.key.household,b.good,
                        demand,purchased,opening-c.cash(b.household_actor),0,
                        c.household_cash_quote(b.household_actor,b.region,b.good,demand));
                    if(purchased>0)c.consume(b.household_actor,b.region,b.good,purchased);
                    // Household deprivation is NOT the same as solvent unmet
                    // demand: cash-poor POP also generate a real food grievance.
                    if(staple_food(b.good)) {
                        observe_staple(b.region,demand,purchased);
                        if(purchased<demand)
                            c.phase_time_record_food_need_gap(b.region,demand-purchased);
                    }
                }
            });
        }
        // Real household demand is classified by priority before spending:
        // essential food cannot lose the entire budget to clothing or luxury.
        // Optional class baskets use the same ledger as default food/clothing.
        // Explicit scenario buyers continue to override individual POP goods.
        std::set<std::pair<Id,std::string>> explicitly_managed_demand;
        for(const auto& buyer:decisions.buyers)
            explicitly_managed_demand.insert({buyer.population_slice,buyer.good});
        plan[7].push_back(
            [explicitly_managed_demand,date,dim,observe_staple,need_settlements,observe_need,
             food_units=decisions.daily_food_units_per_person,
             clothing_monthly=decisions.monthly_clothing_units_per_person,
             basket=decisions.household_basket,adaptive=decisions.adaptive_households]
            (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto needs=household_daily_needs(c.people(),date.day,dim,
                    food_units,clothing_monthly,basket,explicitly_managed_demand,&c,adaptive);
                std::vector<std::pair<HouseholdNeedKey,HouseholdNeedAmount>> ordered(
                    needs.begin(),needs.end());
                std::sort(ordered.begin(),ordered.end(),
                    [](const auto& a,const auto& b) {
                        return std::tuple{a.second.priority,a.first}<
                               std::tuple{b.second.priority,b.first};
                    });
                const auto sellers=c.market_seller_index();
                for(const auto& [key,need]:ordered) {
                    const auto& [region,household,good]=key;
                    const std::string wallet="HH:"+std::to_string(household);
                    const auto opening=need_settlements&&c.has_actor(wallet)?c.cash(wallet):0;
                    Quantity from_stock=0;
                    const auto in_kind=[&](const std::string& product,Quantity due) {
                        const auto n=std::min(due,
                            c.phase_d_material_available(wallet,region,product));
                        if(n>0)c.consume(wallet,region,product,n);
                        if(need_settlements)from_stock+=n;
                        return n;
                    };
                    const auto buy=[&](const std::string& product,Quantity due) {
                        if(due<=0||!c.has_actor(wallet)||!c.has_market(region,product))
                            return Quantity{0};
                        const auto market_sellers=sellers.find({region,product});
                        static const std::vector<std::string> nobody;
                        const auto n=c.clear_household_market(wallet,region,product,due,
                            market_sellers==sellers.end()?nobody:market_sellers->second,true);
                        if(n>0)c.consume(wallet,region,product,n);
                        return n;
                    };
                    const auto exact=need.quantity-need.flexible_food-need.flexible_heat;
                    auto missing=exact-in_kind(good,exact);
                    if(need.fabric_allowance>0&&missing>0&&c.has_actor(wallet)) {
                        const auto affordable=c.has_market(region,good)?
                            c.affordable_household_quantity(wallet,region,good,missing):0;
                        const auto offered=available_household_offer(c,sellers,region,good,affordable);
                        const auto delivered=buy(good,offered);
                        // A blocked actual order already records its own gap;
                        // don't send it a second time to the other market.
                        auto unordered=missing-offered;
                        const auto eligible=std::min(unordered,need.fabric_allowance);
                        const auto fabric_in_kind=in_kind("fabric",eligible);
                        const auto fabric_to_buy=available_household_offer(c,sellers,
                            region,"fabric",c.affordable_household_quantity(
                                wallet,region,"fabric",eligible-fabric_in_kind));
                        const auto fabric_bought=buy("fabric",fabric_to_buy);
                        unordered-=fabric_in_kind+fabric_to_buy;
                        if(unordered>0&&c.has_market(region,good))
                            c.record_household_market_shortage(wallet,region,good,unordered);
                        missing=offered-delivered+fabric_to_buy-fabric_bought+unordered;
                    } else {
                        missing-=buy(good,missing);
                    }
                    auto remaining=need.flexible_food+need.flexible_heat;
                    if(remaining>0) {
                        const std::string alt=need.flexible_heat?
                            (good=="coal"?"wood":"coal"):other_basic_food(good);
                        remaining-=in_kind(good,remaining);
                        remaining-=in_kind(alt,remaining);
                        if(c.has_actor(wallet)&&c.has_market(region,good)&&
                                               c.has_market(region,alt)) {
                            const auto preferred_order=std::array{good,alt};
                            // First allocate actual offers, then record just
                            // one residual signal, without counting attempted
                            // units blocked by regional access limits twice.
                            for(const auto& product:preferred_order) {
                                if(remaining<=0)break;
                                const auto affordable=c.affordable_household_quantity(
                                    wallet,region,product,remaining);
                                if(affordable<=0)continue;
                                const Quantity order=available_household_offer(
                                    c,sellers,region,product,affordable);
                                const Quantity purchased=buy(product,order);
                                missing+=order-purchased;
                                remaining-=order;
                            }
                            if(remaining>0)c.record_household_market_shortage(
                                wallet,region,good,remaining);
                        } else {
                            remaining-=buy(good,remaining);
                        }
                        missing+=remaining;
                    }
                    if(need_settlements) {
                        // Report the full outstanding order if it has only one
                        // priced good. Flexible food with no alternate market
                        // follows the same single-order route as an exact need.
                        const bool can_mix_food=need.flexible_food>0&&
                            c.has_market(region,other_basic_food(good));
                        const auto paid=opening-(c.has_actor(wallet)?c.cash(wallet):0);
                        std::optional<Money> cost;
                        if(from_stock==need.quantity||
                           (!can_mix_food&&!need.fabric_allowance&&!need.flexible_heat))
                            cost=c.household_cash_quote(wallet,region,good,need.quantity-from_stock);
                        else if(adaptive&&!missing)cost=paid; // a fully settled mixed order
                        observe_need(region,household,good,need.quantity,
                            need.quantity-missing,paid,from_stock,cost);
                    }
                    if(staple_food(good)) {
                        observe_staple(region,need.quantity,need.quantity-missing);
                        if(missing>0)c.phase_time_record_food_need_gap(region,missing);
                    }
                }
            });
        // Goods purchased on this Stage7 stay in the buyer's C inventory,
        // ready for a later Stage4 production run. No in-day teleportation:
        // interregional inputs still require the existing F/G transport path.
        // Household essential orders have already been processed first.
        if(decisions.allow_endogenous_input_procurement)
            plan[7].push_back(
                [regional_need,date,dim,today=world_.day_index(),
                 recipes=std::move(planned_operating_recipes)]
                (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& domain=gh.phase_d().state();
                using GoodsKey=std::tuple<std::string,std::string,std::string>;
                std::map<GoodsKey,Quantity> inputs_wanted;
                for(const auto& recipe_id:recipes) {
                    const auto& recipe=domain.recipes.at(recipe_id);
                    if(recipe.inputs.empty()||recipe.outputs.empty()||
                       recipe.needs_retrofit||
                       !c.facilities().contains(recipe.site))continue;
                    const auto& facility=c.facility(recipe.site);
                    if(c.firm_bankrupt(facility.owner)||
                       !domain.operable(c,recipe,facility.owner,facility.region)||
                       facility.capacity<=facility.damaged||
                       !c.has_market(facility.region,recipe.outputs.front().good))
                        continue;
                    const auto& primary=recipe.outputs.front();
                    const auto& quote=c.market(facility.region,primary.good);
                    auto need=regional_need.find({facility.region,primary.good});
                    const Quantity consumer_need=need==regional_need.end()?0:need->second;
                    if(quote.solvent_demand<=0&&consumer_need<=0&&
                       quote.target_stock<=0)continue;
                    const Quantity desired_stock=phaseb::add_checked(
                        quote.target_stock,consumer_need);
                    if(c.stock(facility.owner,facility.region,primary.good)>=
                        std::max<Quantity>(primary.per_unit,desired_stock))
                        continue;
                    const People employed=c.phase_d_workforce(facility.owner);
                    if(employed<=0||recipe.workers_per_batch<=0||
                       recipe.capacity_per_batch<=0)continue;
                    const Quantity monthly=facility.capacity-facility.damaged;
                    const Quantity day_cap=monthly/dim+(monthly%dim!=0?1:0);
                    const Quantity limit=std::min<Quantity>(
                        day_cap/recipe.capacity_per_batch,
                        employed/recipe.workers_per_batch);
                    if(limit<=0)continue;
                    const auto inputs=phased::recipe_input_totals(recipe);
                    Money input_cost=domain.power_cost(recipe,facility.region);
                    bool priced=true;
                    for(const auto& item:inputs) {
                        if(!c.has_market(facility.region,item.good)) {
                            priced=false;break;
                        }
                        input_cost=phaseb::add_checked(input_cost,
                            times(item.per_unit,
                                c.market(facility.region,item.good).price));
                    }
                    if(!priced)continue;
                    const Quantity batches=profitable_operating_batches(
                        c,facility,recipe,today,limit,input_cost,0,
                        highest_monthly_contract_wage(c,facility.owner),dim,&domain);
                    if(batches<=0)continue;
                    for(const auto& item:inputs) {
                        const auto key=std::make_tuple(
                            facility.owner,facility.region,item.good);
                        inputs_wanted[key]=phaseb::add_checked(
                            inputs_wanted[key],times(batches,item.per_unit));
                    }
                }
                const auto sellers=c.market_seller_index();
                std::vector<std::pair<const GoodsKey*,Quantity>> without_sellers;
                for(const auto& [key,target]:inputs_wanted) {
                    const auto& [buyer,region,good]=key;
                    if(!c.has_market(region,good))continue;
                    const Quantity gap=local_material_shortfall(c,buyer,region,good,target);
                    if(gap==0)continue;
                    auto it=sellers.find({region,good});
                    if(it==sellers.end()) {
                        without_sellers.emplace_back(&key,gap);
                        continue;
                    }
                    (void)c.clear_household_market(
                        buyer,region,good,gap,it->second);
                }
                // Empty-stock markets must still see a viable factory's
                // remaining bid. Record this after real purchases so the
                // same operating cash cannot back several absent inputs.
                std::string_view current_buyer;
                Money unallocated_cash=0;
                const std::vector<std::string> no_sellers;
                for(const auto& [key,gap]:without_sellers) {
                    const auto& [buyer,region,good]=*key;
                    if(buyer!=current_buyer) {
                        current_buyer=buyer;
                        unallocated_cash=c.outstanding_worker_wages(buyer)>0?
                            0:std::max<Money>(0,c.phase_d_cash_available(buyer));
                    }
                    const Money quote=c.market(region,good).price;
                    const Quantity funded=std::min(gap,unallocated_cash/quote);
                    if(funded<=0)continue;
                    (void)c.clear_household_market(
                        buyer,region,good,funded,no_sellers);
                    unallocated_cash-=times(funded,quote);
                }
            });
        for(const auto& p:decisions.political_reactions) {
            plan[9].push_back([p](phasegh::Stage& gh){
                auto& c=gh.phase_c();
                if(!c.people().has_slice(p.population_slice) ||
                   c.people().demographic(
                       c.people().slice(p.population_slice).key.demographic).region!=p.region)
                    return;
                const People shortage=c.food_grievance(p.region);
                if(shortage<=0)return;
                const auto total=c.people().slice(p.population_slice).count;
                const People existing=c.group_members(p.population_slice,p.interest_group);
                const People new_members=std::min({p.max_new_members_per_day,
                                    shortage,total-existing});
                if(new_members>0&&
                   c.p2_rule(c.sovereignty(p.region),c.sovereignty(p.region),
                        phasec::P2ClauseKind::political_association_allowed)
                        .value_or(1)!=0)
                    c.organize_from_food_grievance(
                                      p.population_slice,p.interest_group,new_members);
                const People remaining=total-c.protest_participants(p.population_slice);
                const People protest=std::min({remaining,
                     c.group_members(p.population_slice,p.interest_group),
                     p.max_protesters_per_day});
                if(protest>0)c.protest(p.population_slice,p.interest_group,protest);
            });
        }
        // Human-controlled countries never receive autonomous political
        // decisions. Their own dated P0 commands remain the authority.
        if(!decisions.player_controlled_countries.empty())
            plan[9].push_back([countries=decisions.player_controlled_countries]
                  (phasegh::Stage& gh) {
                for(const auto& country:countries)
                    gh.phase_c().p1_mark_player_country(country,true);
            });
        // Execute independent national parliamentary, local and elected-head
        // contests only on their scheduled day. Voters and party preference
        // are read from actual Phase B/P3 state in the Stage9 transaction.
        if(auto contests=game_c.p4_due_contests(world_.day_index());!contests.empty())
            plan[9].push_back([contests=std::move(contests),today=world_.day_index(),
                               date](phasegh::Stage& gh) {
                daily::hold_autonomous_contests(gh.phase_c(),contests,date,today);
            });
        for(const auto& election:decisions.elections) {
            if(date.year!=election.year||date.month!=election.month||date.day!=election.day)continue;
            plan[9].push_back([election](phasegh::Stage& gh){
                const auto& registered_contests=gh.phase_c().p4_contests();
                for(const auto& [id,contest]:registered_contests) {
                    (void)id;
                    if(contest.country==election.country&&
                       contest.office==phasec::P4Office::legislature)
                        throw std::invalid_argument(
                            "P0_P4_LEGACY_PARLIAMENTARY_ELECTION_CONFLICT");
                }
                auto& c=gh.phase_c();
                const auto& pop=c.people();
                const auto& g=c.government(election.country);
                People incumbent=0,reform=0;
                for(const auto& [id,s]:pop.slices()){
                    const auto& d=pop.demographic(s.key.demographic);
                    if(c.sovereignty(d.region)!=election.country||d.citizenship!="citizen"||
                       d.service==phaseb::Service::active||d.service==phaseb::Service::pow||
                       d.service==phaseb::Service::missing||
                       (d.sex==phaseb::Sex::female&&
                        c.p2_rule(election.country,election.country,
                           phasec::P2ClauseKind::female_suffrage_allowed)
                           .value_or(1)==0)||
                       !c.p2_citizenship_vote_allowed(election.country,id)||
                       pop.age_months_slice(id)<static_cast<std::int64_t>(c.p2_voting_age(election.country))*12)
                        continue;
                    const People voters=times(s.count,election.turnout_ppm)/1'000'000;
                    const People unemployed=s.count-pop.employed(id);
                    // Actual unemployment, observed food deprivation and tax burden
                    // drive reform support. No arbitrary political point ledger.
                    const People joblessness=times(unemployed,500'000)/1'000'000;
                    const People scarcity=c.food_grievance(d.region)>0?voters/5:0;
                    const People taxes=times(voters,c.income_tax_ppm(election.country))/4'000'000;
                    const People preference=std::min(voters,
                       phaseb::add_checked(joblessness,phaseb::add_checked(scarcity,taxes)));
                    reform=phaseb::add_checked(reform,preference);
                    incumbent=phaseb::add_checked(incumbent,voters-preference);
                }
                const People registered_voters=phaseb::add_checked(incumbent,reform);
                if(registered_voters>0)
                    c.hold_country_election(election.country,registered_voters,0,
                         {{election.incumbent_party,incumbent},
                          {election.reform_party,reform}});
            });
        }
        // P2 bills run through the same Stage9 government/legislative
        // authority. An Act may be introduced, approved and promulgated in
        // distinct political decisions without rewriting economic ledgers.
        for(const auto& order:decisions.legislative_orders) {
            if(date!=order.date)continue;
            plan[9].push_back([order,today=world_.day_index()]
                             (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                switch(order.action) {
                    case LegislativeAction::sign:
                        c.p2_sign_bill(order.bill_id,order.head,today);break;
                    case LegislativeAction::veto:
                        c.p2_veto_bill(order.bill_id,order.head,today);break;
                    case LegislativeAction::override_veto:
                        c.p2_override_veto(order.bill_id,
                           order.supporting_parties,
                           order.upper_supporting_parties,today);break;
                    case LegislativeAction::withdraw:
                        c.p2_cancel_bill(order.bill_id,today);break;
                    case LegislativeAction::introduce:
                        c.p2_submit_bill(order.bill,today);
                        break;
                    case LegislativeAction::approve:
                        c.p2_approve_bill(order.bill_id,
                                          order.supporting_parties);
                        break;
                    case LegislativeAction::promulgate:
                        c.p2_promulgate_bill(order.bill_id,order.head,today);
                        break;
                    case LegislativeAction::approve_upper:
                        c.p2_approve_upper_bill(order.bill_id,
                                                order.supporting_parties);
                        break;
                }
            });
        }
        for(const auto& action:decisions.dissolutions) {
            if(date!=action.decision_date)continue;
            plan[9].push_back([action,today=world_.day_index()]
                             (phasegh::Stage& gh) {
                gh.phase_c().p4_dissolve(
                    action.contest_id,action.incumbent_head,
                    action.legal_basis,today,
                    daily::to_day_index(action.early_poll_date));
            });
        }
        for(const auto& reform:decisions.election_term_reforms) {
            if(date!=reform.decision_date)continue;
            plan[9].push_back([reform,today=world_.day_index()]
                             (phasegh::Stage& gh) {
                gh.phase_c().p4_schedule_term_amendment(
                    reform.amendment,reform.proposer,
                    reform.supporting_parties,today);
            });
        }
        for(const auto& motion:decisions.no_confidence_votes) {
            if(date!=motion.decision_date)continue;
            plan[9].push_back([motion,today=world_.day_index()]
                              (phasegh::Stage& gh) {
                gh.phase_c().p1_vote_no_confidence(
                    motion.country,motion.supporting_parties,today);
            });
        }
        for(const auto& formation:decisions.government_formations) {
            if(date.year!=formation.year||date.month!=formation.month||
               date.day!=formation.day)continue;
            plan[9].push_back(
                [formation,tomorrow=world_.day_index()+1](phasegh::Stage& gh) {
                    gh.phase_c().schedule_p1_cabinet_daily(
                        formation.country,formation.incumbent_head,
                        formation.new_prime,
                        phasec::P1Coalition{formation.ruling_groups,
                                           formation.ruling_parties,
                                           formation.caretaker},
                        tomorrow,formation.legal_basis);
                });
        }
        for(const auto& order:decisions.political_orders) {
            if(date!=order.date)continue;
            plan[9].push_back([order,today=world_.day_index()]
                              (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                switch(order.kind) {
                  case PoliticalOrderKind::activate_mandate:
                    c.p1_activate_mandate(order.mandate,today);break;
                  case PoliticalOrderKind::cancel_mandate:
                    c.p1_deactivate_mandate(order.mandate_id);break;
                  case PoliticalOrderKind::event_decision:
                    c.p1_resolve_political_event(
                       order.event_id,order.choice,today);break;
                  case PoliticalOrderKind::register_lobby:
                    c.p1_register_lobby(order.lobby,today);break;
                }
            });
        }
        // Both Stage5 routes use the same real monthly remainder and live
        // cash ceiling. Authority, eligibility and ordering belong to callers.
        const auto pay_outstanding_dues=[](phasegh::Stage& gh,
                                          const phasegh::Organization& org,
                                          const std::string& member,bool allow_partial) {
            auto& c=gh.phase_c();
            const auto it=org.paid.find({c.month(),member});
            const Money paid=it==org.paid.end()?0:it->second;
            if(paid>=org.dues_per_member)return;
            const Money due=org.dues_per_member-paid;
            const Money free=c.phase_d_cash_available(c.country_financial_wallet(member));
            if(!allow_partial&&free<due)return;
            const Money amount=std::min(due,free);
            if(amount>0)gh.pay_dues(org.id,member,amount);
        };
        for(const auto& dues:decisions.organization_dues)
            plan[5].push_back([dues,pay_outstanding_dues](phasegh::Stage& gh) {
                const auto& org=gh.diplomacy().organizations.at(dues.organization);
                if(!org.active||!org.members.contains(dues.country)||
                   org.dues_per_member<=0)return;
                if(gh.phase_c().executive_head(dues.country)!=
                   dues.prime_minister)
                    throw std::invalid_argument("P0_DUES_UNAUTHORIZED_GOVERNMENT");
                pay_outstanding_dues(gh,org,dues.country,false);
            });
        // The sorted automatic pass follows explicit vector order. Automatic
        // members can only pay from an existing, funded obligation and wallet.
        plan[5].push_back([pay_outstanding_dues](phasegh::Stage& gh) {
            auto& c=gh.phase_c();
            for(const auto& [id,org]:gh.diplomacy().organizations) {
                if(!org.active||org.dues_per_member<=0||
                   !c.has_actor("ORG:"+id))continue;
                for(const auto& member:org.members)
                    if(c.has_country_treasury(member))
                        pay_outstanding_dues(gh,org,member,true);
            }
        });
        for(const auto& ai:decisions.crisis_mandates)
            plan[9].push_back([ai](phasegh::Stage& gh) {
                if(gh.phase_c().executive_head(ai.country)!=
                   ai.prime_minister)
                    throw std::invalid_argument("P0_CRISIS_UNAUTHORIZED_GOVERNMENT");
                for(const auto& [id,crisis]:gh.diplomacy().crises) {
                    if(crisis.status==phasegh::CrisisStatus::settled||
                       crisis.status==phasegh::CrisisStatus::withdrawn||
                       crisis.status==phasegh::CrisisStatus::escalated||
                       crisis.status==phasegh::CrisisStatus::scheduled)
                        continue;
                    if(ai.mediate_neutral_crises&&
                       crisis.status==phasegh::CrisisStatus::active&&
                       ai.country!=crisis.claimant&&
                       ai.country!=crisis.respondent&&crisis.mediator.empty()) {
                        gh.mediate_crisis(id,ai.country,ai.prime_minister);
                        continue;
                    }
                    if(ai.country!=crisis.claimant&&ai.country!=crisis.respondent)
                        continue;
                    // No arbitrary war/claim generation or unfunded concession:
                    // select an actual proposal and compare real treasury risk.
                    const phasegh::CrisisProposal* selected=nullptr;
                    for(const auto& [offer_id,offer]:crisis.proposals) {
                        (void)offer_id;
                        if(offer.approvers.contains(ai.country)||
                           (offer.freeze_claim&&
                            ai.country==crisis.claimant&&
                            !ai.accept_claim_withdrawal))continue;
                        if(offer.compensation>0&&offer.payer==ai.country &&
                           (offer.compensation>ai.maximum_cash_settlement ||
                            offer.compensation>
                              gh.phase_c().phase_d_cash_available(gh.phase_c().country_financial_wallet(ai.country))))
                            continue;
                        if(!selected||offer.compensation<selected->compensation||
                           (offer.compensation==selected->compensation&&
                            offer.id<selected->id))
                            selected=&offer;
                    }
                    if(selected)gh.respond_crisis_offer(
                        id,selected->id,ai.country,true,ai.prime_minister);
                }
            });
        for(const auto& rule:decisions.treaty_ratifications)
            plan[9].push_back([rule](phasegh::Stage& gh){
                auto& c=gh.phase_c();
                const auto& incumbent=c.executive_head(rule.country);
                if(incumbent!=rule.prime_minister&&
                   !(rule.follow_executive&&c.has_cabinet(rule.country)&&
                     !c.p1_is_player_country(rule.country)))
                    throw std::invalid_argument("P0_H_TREATY_UNAUTHORIZED_PRIME");
                for(const auto& [id,t]:gh.diplomacy().treaties) {
                    if(t.parties.empty()||!t.parties.contains(rule.country)||
                       t.active||t.pending_termination||
                       t.ratifications.contains(rule.country))
                        continue;
                    Money fiscal_exposure=0;
                    bool eligible=true;
                    for(const auto& term:t.clauses) {
                        const auto kind=term.kind;
                        // A dated ceasefire/peace binds both belligerents.
                        // A beneficiary here is not a passive payee; neutral
                        // parties are not themselves bound by the war term.
                        if(!rule.allow_military_commitments&&
                           phasegh::is_war_treaty_term(kind)&&
                           (term.obligor==rule.country||term.beneficiary==rule.country)) {
                            const auto& wars=gh.diplomacy().wars;
                            const auto war=wars.find(term.war_id);
                            if(war!=wars.end()&&
                               phasegh::war_term_signatories_match(term,war->second)) {
                                eligible=false;
                                break;
                            }
                        }
                        if(term.obligor!=rule.country)continue;
                        if(kind==phasegh::ClauseKind::territorial_cession &&
                           !rule.allow_territorial_cession)
                            eligible=false;
                        if((kind==phasegh::ClauseKind::trade_embargo ||
                            kind==phasegh::ClauseKind::trade_quota) &&
                           !rule.allow_trade_constraints)
                            eligible=false;
                        if((kind==phasegh::ClauseKind::military_access ||
                            kind==phasegh::ClauseKind::defense_guarantee ||
                            kind==phasegh::ClauseKind::protectorate) &&
                           !rule.allow_military_commitments)
                            eligible=false;
                        if(kind==phasegh::ClauseKind::financial_aid ||
                           kind==phasegh::ClauseKind::reparations ||
                           kind==phasegh::ClauseKind::cultural_exchange)
                            fiscal_exposure=phaseb::add_checked(
                                fiscal_exposure,term.amount);
                    }
                    if(!eligible||
                       fiscal_exposure>rule.maximum_new_fiscal_obligation||
                       fiscal_exposure>c.phase_d_cash_available(c.country_financial_wallet(rule.country)))
                        continue;
                    gh.ratify_package_member(id,rule.country,incumbent);
                }
            });
        for(const auto& rule:decisions.council_decisions)
            plan[9].push_back([rule](phasegh::Stage& gh){
                const auto& org=gh.diplomacy().organizations.at(rule.organization);
                if(!org.active||org.decisions.contains(rule.decision_id))
                    return;
                if(!org.members.contains(rule.proposer)||
                   gh.phase_c().executive_head(rule.proposer)!=
                         rule.prime_minister)
                    throw std::invalid_argument("P0_H_COUNCIL_NO_PROPOSER");
                std::map<std::string,phasegh::VoteChoice> votes;
                for(const auto& m:rule.member_rules) {
                    if(!org.members.contains(m.country)||
                       gh.phase_c().executive_head(m.country)!=
                            m.prime_minister)
                        throw std::invalid_argument("P0_H_COUNCIL_UNAUTHORIZED_MEMBER");
                    const Money actual=gh.phase_c().phase_d_cash_available(gh.phase_c().country_financial_wallet(m.country));
                    votes.emplace(m.country,actual>=m.minimum_free_treasury_for_yes?
                        phasegh::VoteChoice::yes:phasegh::VoteChoice::no);
                }
                if(votes.size()<org.governance.quorum)return;
                gh.hold_organization_vote(rule.organization,rule.decision_id,
                       rule.subject,votes,rule.proposer,rule.prime_minister);
            });
        // Fulfil already-recognized treaty obligations by transferring REAL
        // currency; an insolvent signatory retains the unpaid liability.
        if(decisions.allow_autonomous_war_peace)
            plan[5].push_back([](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                for(const auto& [id,term]:c.recognized_reparations()) {
                    if(!term.recognized||term.remaining<=0||
                       c.firm_bankrupt(term.payer))continue;
                    const Money free=std::max<Money>(0,
                        c.phase_d_cash_available(term.payer));
                    // Daily liquidity guard: use at most one-twentieth of
                    // available cash, never fictional money or debt forgiveness.
                    const Money amount=std::min(term.remaining,free/20);
                    if(amount>0)c.pay_reparation(id,amount);
                }
            });
        // A claim does not itself declare war. Only an unresolved
        // documented crisis with both sides' real, armed deployed units at
        // the same contested province may create this state's lawful war.
        // The actual prime minister is read from the current government.
        if(decisions.allow_endogenous_crisis_wars)
            plan[9].push_back([](phasegh::Stage& gh) {
                const auto& d=gh.diplomacy();
                const auto& c=gh.phase_c();
                for(const auto& [id,crisis]:d.crises) {
                    if(crisis.status!=phasegh::CrisisStatus::active||
                       crisis.effective_month>c.month() ||
                       !c.has_government(crisis.claimant)||
                       !c.has_government(crisis.respondent))
                        continue;
                    const auto& pm=c.executive_head(crisis.claimant);
                    (void)gh.begin_war_from_crisis(id,crisis.claimant,pm);
                }
            });
        if(decisions.allow_autonomous_war_peace)
            plan[9].push_back([today=world_.day_index()](phasegh::Stage& gh) {
                const auto& c=gh.phase_c();
                for(const auto& [id,war]:gh.diplomacy().wars) {
                    if(war.ended_day>=0||
                       !c.has_government(war.attacker)||
                       !c.has_government(war.defender))continue;
                    const auto fronts=gh.war_front_regions(war);
                    if(fronts.empty())continue;
                    // Do not call a ceasefire while either army is actively
                    // armed on any of its documented real fronts. After a
                    // legally effective armistice, continued non-combat is
                    // sufficient for a later permanent peace proposal.
                    bool fighting_capability=false;
                    if(!war.armistice)
                        for(const auto& [unit,deployment]:c.army_deployments()) {
                            if(c.p5_guerrilla_is_insurgent_unit(unit)||
                               c.active_strength(unit)<=0||
                               c.stock(unit,deployment.region,"ammunition")<=0||
                               std::find(fronts.begin(),fronts.end(),
                                   deployment.region)==fronts.end())continue;
                            if(deployment.country==war.attacker||
                               deployment.country==war.defender) {
                                fighting_capability=true;
                                break;
                            }
                        }
                    const auto treaty_id=
                        std::string(war.armistice?"AUTO:PEACE:":"AUTO:CEASEFIRE:")+id;
                    if(gh.diplomacy().treaties.contains(treaty_id))continue;
                    const auto idle_from=std::max(war.started_day,
                                                  war.last_combat_day);
                    // An armed but wholly inactive front can also be a
                    // stalemate. Do not lock countries into endless war
                    // merely because both sides still own cartridges.
                    const auto required_idle=war.armistice?90:
                        (fighting_capability?90:30);
                    if(today<idle_from||today-idle_from<required_idle)
                        continue;
                    phasegh::TreatyClause term;
                    term.id="end-hostilities";
                    term.war_id=id;
                    term.obligor=war.attacker;
                    term.beneficiary=war.defender;
                    term.kind=war.armistice?
                        phasegh::ClauseKind::peace_settlement:
                        phasegh::ClauseKind::ceasefire;
                    std::vector<phasegh::TreatyClause> terms{term};
                    if(war.armistice) {
                        const auto& geo=gh.geography().spatial();
                        // Settlement claims come ONLY from pre-existing
                        // E territorial claims and effective occupation.
                        // Unoccupied or unattested claims are not annexed.
                        for(const auto& country:{war.attacker,war.defender}) {
                            const auto& opponent=country==war.attacker?
                                 war.defender:war.attacker;
                            People friendly=0,hostile=0;
                            for(const auto& [unit,d]:c.army_deployments()) {
                                if(c.military_service_branch(unit)!=
                                       phasec::MilitaryServiceBranch::army)
                                    continue;
                                if(d.country==country)
                                    friendly=phaseb::add_checked(
                                        friendly,c.military_readiness(
                                            unit,d.region).combat_capacity());
                                else if(d.country==opponent)
                                    hostile=phaseb::add_checked(
                                        hostile,c.military_readiness(
                                            unit,d.region).combat_capacity());
                            }
                            if(friendly<=hostile)continue;
                            phasee::Id admin=0;
                            for(const auto& [admin_id,unit]:geo.units)
                                if(unit.country==country&&unit.active&&
                                   unit.parent==0) {
                                    admin=admin_id;break;
                                }
                            if(admin==0)continue;
                            for(const auto& [province,claimants]:geo.claims) {
                                if(!claimants.contains(country)||
                                   !geo.provinces.contains(province))continue;
                                const auto& region=
                                    geo.provinces.at(province).region;
                                if(c.sovereignty(region)!=opponent||
                                   c.military_control(region)!=country)
                                    continue;
                                phasegh::TreatyClause cession;
                                cession.id="occupied-claim-"+
                                    std::to_string(province);
                                cession.obligor=opponent;
                                cession.beneficiary=country;
                                cession.kind=
                                    phasegh::ClauseKind::territorial_cession;
                                cession.province=province;
                                cession.receiving_admin=admin;
                                terms.push_back(std::move(cession));
                            }
                        }
                    }
                    const auto& first_pm=
                        c.executive_head(war.attacker);
                    const auto& second_pm=
                        c.executive_head(war.defender);
                    gh.propose_treaty_package(treaty_id,
                        {war.attacker,war.defender},std::move(terms),
                        war.attacker,first_pm);
                    gh.ratify_package_member(treaty_id,
                        war.defender,second_pm);
                }
            });
        auto flown_air=std::make_shared<std::set<std::string>>();
        auto landed_armies=std::make_shared<std::set<std::string>>();
        if(decisions.allow_autonomous_naval_air_ai &&
           (std::any_of(world_.engine().diplomacy().wars.begin(),
                        world_.engine().diplomacy().wars.end(),
                        [](const auto& pair) {
                            return pair.second.active&&!pair.second.armistice;
                        }) ||
            (decisions.allow_endogenous_crisis_wars &&
             std::any_of(world_.engine().diplomacy().crises.begin(),
                         world_.engine().diplomacy().crises.end(),
                         [month=game_c.month()](const auto& pair) {
                             const auto& crisis=pair.second;
                             return crisis.effective_month<=month &&
                                 (crisis.status==phasegh::CrisisStatus::active||
                                  crisis.status==phasegh::CrisisStatus::scheduled);
                         }))))
            plan[10].push_back([flown_air,landed_armies]
                              (phasegh::Stage& gh) {
                theaterai::resolve_naval_engagements(gh);
                theaterai::resolve_air_engagements(gh,*flown_air);
                *landed_armies=theaterai::conduct_verified_landings(gh);
            });
        if(decisions.allow_operational_battle_ai) {
            std::set<std::string> manual;
            for(const auto& battle:decisions.engagements) {
                manual.insert(battle.attacker);
                manual.insert(battle.defender);
            }
            plan[10].push_back([manual,landed_armies](phasegh::Stage& gh) {
                auto occupied_units=manual;
                occupied_units.insert(landed_armies->begin(),
                                      landed_armies->end());
                frontai::allocate_marches(gh,occupied_units);
            });
        }
        for(const auto& combat:decisions.engagements)
            plan[10].push_back([combat](phasegh::Stage& gh){
                fight(gh.phase_c(),combat);
            });
        if(decisions.allow_operational_battle_ai) {
            std::set<std::string> manual_forces;
            for(const auto& combat:decisions.engagements) {
                manual_forces.insert(combat.attacker);
                manual_forces.insert(combat.defender);
            }
            plan[10].push_back([manual_forces,flown_air,
                                allow_air=decisions.allow_autonomous_naval_air_ai]
                               (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                struct Participant {
                    std::string unit,country;
                    Id slice{};
                    People readiness{};
                };
                std::map<std::string,std::vector<Participant>> stationed;
                for(const auto& [unit,d]:c.army_deployments()) {
                    if(manual_forces.contains(unit)||
                       c.military_service_branch(unit)!=
                           phasec::MilitaryServiceBranch::army||
                       c.p5_guerrilla_is_insurgent_unit(unit)||
                       !c.military_readiness(unit,d.region).combat_capable())
                        continue;
                    Id active{};
                    for(const auto& [slice,count]:c.unit_slices(unit)) {
                        if(count>0&&c.people().has_slice(slice)&&
                           c.people().slice(slice).count==count) {
                            active=slice;break;
                        }
                    }
                    if(!active)continue;
                    stationed[d.region].push_back({
                        unit,d.country,active,
                        c.military_readiness(unit,d.region).combat_capacity()});
                }
                std::set<std::string> used=manual_forces;
                for(const auto& [war_id,war]:gh.diplomacy().wars) {
                    if(!war.active||war.armistice)continue;
                    for(const auto& front:gh.war_front_regions(war)) {
                        const auto here=stationed.find(front);
                        if(here==stationed.end())continue;
                        std::vector<Participant> attack,defend;
                        for(const auto& participant:here->second) {
                            if(used.contains(participant.unit))continue;
                            if(participant.country==war.attacker)
                                attack.push_back(participant);
                            if(participant.country==war.defender)
                                defend.push_back(participant);
                        }
                        const auto order=[](const auto& a,const auto& b){
                            return std::tuple{-a.readiness,a.unit}<
                                   std::tuple{-b.readiness,b.unit};
                        };
                        std::sort(attack.begin(),attack.end(),order);
                        std::sort(defend.begin(),defend.end(),order);
                        // Multiple independent real units can fight on the
                        // same front. Each unit joins at most one engagement
                        // per day; no battle or ammunition is duplicated.
                        const auto pairs=std::min(attack.size(),defend.size());
                        for(std::size_t i=0;i<pairs;++i) {
                            const auto& a=attack[i];
                            const auto& b=defend[i];
                            const Quantity before=c.stock(
                                a.unit,front,"ammunition");
                            const auto air=allow_air?
                                theaterai::ground_air_support(
                                    gh,war,front,*flown_air):
                                theaterai::AirSupport{};
                            fight(c,Engagement{a.unit,b.unit,front,
                                               a.slice,b.slice,1'000'000},air);
                            if(c.stock(a.unit,front,"ammunition")<before)
                                gh.record_actual_war_engagement(war_id);
                            used.insert(a.unit);
                            used.insert(b.unit);
                        }
                    }
                }
            });
        }
        // Secondary order book for already-issued sovereign securities.
        // Ask minimums and bid maximums are actual actor policies; matching
        // transfers existing cash and registered face value, not reserves
        // printed by an invented dealer or a synthetic market-clearing price.
        if(!decisions.bond_secondary_asks.empty()&&
           !decisions.bond_secondary_bids.empty())
            plan[7].push_back(
                [asks=decisions.bond_secondary_asks,
                 bids=decisions.bond_secondary_bids](phasegh::Stage& gh) {
                    auto& c=gh.phase_c();
                    struct Ask {
                        BondSecondaryAsk limit;
                        Money left{};
                    };
                    struct Bid {
                        BondSecondaryBid limit;
                        Money left{};
                    };
                    std::map<std::string,std::vector<Ask>> offers;
                    std::map<std::string,std::vector<Bid>> demands;
                    for(const auto& ask:asks)
                        offers[ask.bond_id].push_back({ask,ask.face_units});
                    for(const auto& bid:bids)
                        demands[bid.bond_id].push_back({bid,bid.max_face_units});
                    for(auto& [bond_id,book]:offers) {
                        if(!c.sovereign_bonds().contains(bond_id)||
                           !demands.contains(bond_id))continue;
                        auto& take=demands.at(bond_id);
                        std::sort(book.begin(),book.end(),
                            [](const Ask& a,const Ask& b){
                                return std::tuple{a.limit.minimum_price_ppm,
                                                  a.limit.order_id}<
                                       std::tuple{b.limit.minimum_price_ppm,
                                                  b.limit.order_id};
                            });
                        std::sort(take.begin(),take.end(),
                            [](const Bid& a,const Bid& b){
                                return std::tuple{-a.limit.maximum_price_ppm,
                                                  a.limit.order_id}<
                                       std::tuple{-b.limit.maximum_price_ppm,
                                                  b.limit.order_id};
                            });
                        for(auto& ask:book) {
                            if(!c.has_actor(ask.limit.seller))continue;
                            for(auto& bid:take) {
                                if(ask.left<=0)break;
                                if(bid.left<=0||
                                   bid.limit.buyer==ask.limit.seller||
                                   bid.limit.maximum_price_ppm<
                                       ask.limit.minimum_price_ppm||
                                   !c.has_actor(bid.limit.buyer)||
                                   c.firm_bankrupt(bid.limit.buyer))continue;
                                const auto command="P0:BOND-SECONDARY:"+
                                    ask.limit.order_id+":"+
                                    bid.limit.order_id;
                                if(c.command_processed(command))continue;
                                const auto asset="bond:"+bond_id;
                                const Money available=c.shares(
                                    asset,ask.limit.seller);
                                Money maximum=std::min({ask.left,bid.left,
                                                        available});
                                if(maximum<=0)continue;
                                const Money free=std::max<Money>(0,
                                    c.phase_d_cash_available(bid.limit.buyer));
                                if(free<=0)continue;
                                const Money rate=ask.limit.minimum_price_ppm;
                                const auto affordable=[&](Money qty)->bool {
                                    if(qty<=0)return false;
                                    const Money major=qty/1'000'000;
                                    if(major>free/rate)return false;
                                    const Money hi=major*rate;
                                    const Money lo=(qty%1'000'000)*rate/1'000'000;
                                    return lo<=free-hi;
                                };
                                Money left=1,right=maximum;
                                Money fill=0;
                                while(left<=right) {
                                    const Money mid=left+(right-left)/2;
                                    if(affordable(mid)) {
                                        fill=mid;
                                        if(mid==maximum)break; // no signed overflow
                                        left=mid+1;
                                    } else right=mid-1;
                                }
                                if(fill<=0)continue;
                                const Money gross=phaseb::add_checked(
                                    phaseb::mul_checked(fill/1'000'000,rate),
                                    phaseb::mul_checked(fill%1'000'000,rate)/
                                    1'000'000);
                                if(gross<=0)continue;
                                c.command_once(command,
                                    [&](phasec::IntegratedWorld& state) {
                                        state.exchange_sovereign_bond(
                                            bond_id,ask.limit.seller,
                                            bid.limit.buyer,fill,
                                            static_cast<int>(rate));
                                    });
                                ask.left-=fill;
                                bid.left-=fill;
                            }
                        }
                    }
                });
        // Liquidation buyers commit real cash against quoted goods and
        // commissioned plant. These actions precede final Stage8 creditor
        // retirement; employees have already received the Stage5 payments.
        for(const auto& bid:decisions.liquidation_stock_bids)
            plan[7].push_back([bid](phasegh::Stage& gh) {
                const auto& c=gh.phase_c();
                if(!c.firm_bankrupt(bid.firm)||!c.has_actor(bid.buyer)||
                   !c.has_market(bid.region,bid.good))return;
                (void)gh.phase_c().sell_bankrupt_inventory(
                    bid.firm,bid.buyer,bid.region,bid.good,
                    bid.maximum_daily_units,bid.maximum_unit_price);
            });
        for(const auto& bid:decisions.liquidation_factory_bids)
            plan[7].push_back([bid](phasegh::Stage& gh) {
                (void)gh.phase_d().liquidate_commissioned_factory(
                    bid.site,bid.buyer,bid.actual_bid_price);
            });
        // Operating businesses may buy an insolvent supplier's existing
        // merchandise only to fill their own observed physical stock target,
        // at the true current regional price and with surplus actual cash.
        if(decisions.allow_market_liquidation_of_real_stock)
            plan[7].push_back([](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto index=c.market_seller_index(true);
                for(const auto& [key,sellers]:index) {
                    const auto& [region,good]=key;
                    if(!c.has_market(region,good))continue;
                    const auto& quote=c.market(region,good);
                    if(quote.price<=0||quote.target_stock<=0)continue;
                    for(const auto& insolvent:sellers) {
                        if(!c.firm_bankrupt(insolvent))continue;
                        for(const auto& [id,site]:c.facilities()) {
                            (void)id;
                            const auto& buyer=site.owner;
                            if(site.region!=region||buyer==insolvent||
                               c.firm_bankrupt(buyer))continue;
                            const Quantity current=c.stock(buyer,region,good);
                            if(current>=quote.target_stock)continue;
                            const Money free=c.phase_d_cash_available(buyer);
                            const Quantity affordable=free>0?
                                (free/quote.price)/4:0;
                            const Quantity qty=std::min({
                                quote.target_stock-current,affordable,
                                c.phase_d_material_available(
                                    insolvent,region,good)});
                            if(qty>0)
                                (void)c.sell_bankrupt_inventory(
                                    insolvent,buyer,region,good,qty,
                                    quote.price);
                        }
                    }
                }
            });
        // Solvent operating firms can retire outstanding principal without a
        // separate AI debt ledger. Preserve part of real liquidity for payroll
        // and material purchases; manual debt orders remain authoritative.
        if(decisions.allow_endogenous_debt_repayment)
            plan[8].push_back([manual=decisions.debt_service](
                    phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                std::set<std::string> seen;
                for(const auto& [site,f]:c.facilities()) {
                    (void)site;
                    if(!seen.insert(f.owner).second||c.firm_bankrupt(f.owner)||
                       c.has_government(f.owner)||
                       std::any_of(manual.begin(),manual.end(),
                          [&](const DebtService& d){return d.borrower==f.owner;}))
                        continue;
                    bool pledged_credit=false;
                    for(const auto& [id,line]:gh.commerce().credit) {
                        (void)id;
                        if(line.active&&line.borrower==f.owner&&line.drawn>0) {
                            pledged_credit=true;break;
                        }
                    }
                    if(pledged_credit)continue;
                    const auto view=c.firm_finance(f.owner);
                    if(view.outstanding_wages>0||view.outstanding_bank_loan<=0||
                       view.book_surplus<=0||view.available_cash<=2)continue;
                    const Money reserve=std::max<Money>(
                        view.expenses/30,view.available_cash/2);
                    if(view.available_cash<=reserve)continue;
                    const Money payment=std::min(
                        view.outstanding_bank_loan,
                        (view.available_cash-reserve)/4);
                    if(payment>0)c.repay(f.owner,payment);
                }
            });
        // Outstanding wages take precedence over unsecured bank principal.
        // Credits backed by G are retired through their actual facility first,
        // so G drawn balances cannot silently diverge from C loan principal.
        if(decisions.retire_bank_debt_after_wages)
            plan[8].push_back([](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                if(c.bankrupt_firms().empty())return;
                // Country attribution uses existing physical establishments,
                // not a second company registry. Unlocated estates retain
                // legacy debt repayment, avoiding guessed jurisdiction.
                std::map<std::string,std::string> estate_country;
                std::set<std::string> multi_jurisdiction_estates;
                for(const auto& [id,site]:c.facilities()) {
                    (void)id;
                    if(!c.bankrupt_firms().contains(site.owner))continue;
                    const auto& sovereign=c.sovereignty(site.region);
                    if(!c.has_government(sovereign)) {
                        multi_jurisdiction_estates.insert(site.owner);
                        continue;
                    }
                    const auto [it,new_owner]=
                        estate_country.try_emplace(site.owner,sovereign);
                    if(!new_owner&&it->second!=sovereign)
                        multi_jurisdiction_estates.insert(site.owner);
                }
                for(const auto& owner:multi_jurisdiction_estates)
                    estate_country.erase(owner);
                for(const auto& [firm,day]:c.bankrupt_firms()) {
                    (void)day;
                    if(c.outstanding_worker_wages(firm)>0)continue;
                    Money affordable=std::min(c.outstanding_loan(firm),
                        std::max<Money>(0,c.phase_d_cash_available(firm)));
                    if(affordable<=0)continue;
                    if(const auto region=estate_country.find(firm);
                       region!=estate_country.end()) {
                        const auto ppm=c.p1_judiciary_view(region->second)
                                         .enforceable_contract_ppm;
                        affordable=phaseb::add_checked(
                            phaseb::mul_checked(affordable/1'000'000,ppm),
                            phaseb::mul_checked(affordable%1'000'000,ppm)/
                                1'000'000);
                    }
                    if(affordable<=0)continue;
                    for(const auto& [id,line]:gh.commerce().credit) {
                        if(affordable<=0)break;
                        if(!line.active||line.borrower!=firm||
                           line.drawn<=0)continue;
                        const Money paid=std::min(affordable,line.drawn);
                        gh.repay_trade_credit(id,paid);
                        affordable-=paid;
                    }
                    if(affordable>0)c.repay(firm,affordable);
                }
            });
        if(decisions.allow_operational_battle_ai)
            plan[10].push_back([](phasegh::Stage& gh) {
                frontai::occupy_decisive_fronts(gh);
            });
        if(decisions.allow_autonomous_war_peace)
            plan[10].push_back([](phasegh::Stage& gh) {
                theaterai::withdraw_after_peace(gh);
            });
        
        // Aggregate all policy categories under a single national cash
        // envelope. Real health providers are funded from existing treasury
        // deposits, actual medicines, and staffed operating facilities.
        if(has_budget_plan)
            plan[5].push_back([national_day,date,dim,budget_spent_today,public_build_floor,
                               today=world_.day_index()]
                              (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                for(const auto& [country,budget]:national_day->by_country) {
                    if(!budget.finance_real_public_services||
                       budget.maximum_daily_spending<=0||
                       !c.has_country_treasury(country))continue;
                    const auto& treasury=c.country_treasury(budget.country);
                    const auto protect=phaseb::add_checked(c.sovereign_service_due(country,today),
                        std::max(budget.reserve_cash,public_build_floor(gh,treasury)));
                    for(const auto& [id,svc]:c.public_institutions()) {
                        const auto slots=c.public_clinic_fundable_slots(id,budget.country);
                        if(slots<=0||!c.has_market(svc.region,svc.good))continue;
                        const auto available_slots=daily_budget::remaining(
                            slots,svc.provided,date.day,dim);
                        if(available_slots<=0||c.phase_d_workforce(
                                svc.operator_id)<=0||
                           c.stock(svc.operator_id,svc.region,svc.good)<=0)
                            continue;
                        const Money unit=c.market(svc.region,svc.good).price;
                        if(unit<=0)continue;
                        const auto daily_left=budget.maximum_daily_spending-
                            (*budget_spent_today)[budget.country];
                        const auto cash_left=c.phase_d_cash_available(treasury)-protect;
                        if(daily_left<=0||cash_left<=0)break;
                        const auto intended=phaseb::mul_checked(
                            std::min<Quantity>(available_slots,
                                c.stock(svc.operator_id,svc.region,svc.good)),unit);
                        const Money paid=std::min({intended,daily_left,cash_left});
                        if(paid<=0)continue;
                        c.spend_country_budget(budget.country,svc.operator_id,paid);
                        (*budget_spent_today)[budget.country]=
                            phaseb::add_checked(
                                (*budget_spent_today)[budget.country],paid);
                    }
                }
            });
        // Public obligations are paid directly from the real C fiscal
        // wallet to an existing service provider with a declared policy cap.
        // An absent provider or empty treasury cannot produce "free" output.
        for(const auto& program:decisions.public_budget)
            plan[5].push_back([program,national_day,budget_spent_today,public_build_floor,
                               today=world_.day_index()]
                              (phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                if(!valid_public_budget_recipient(c,program))return;
                const auto& treasury=c.country_treasury(program.country);
                const Money free=c.phase_d_cash_available(treasury)-
                    c.sovereign_service_due(program.country,today);
                const Money floor=std::max(program.treasury_cash_reserve,
                                           public_build_floor(gh,treasury));
                if(free<=floor)return;
                Money amount=std::min(program.daily_spending_limit,free-floor);
                const auto budget=national_day->by_country.find(program.country);
                if(budget!=national_day->by_country.end()) {
                    const auto& envelope=budget->second;
                    const auto remaining=envelope.maximum_daily_spending-
                                           (*budget_spent_today)[program.country];
                    const auto treasury_left=free-envelope.reserve_cash;
                    amount=std::min({amount,
                        std::max<Money>(0,remaining),
                        std::max<Money>(0,treasury_left)});
                }
                if(amount>0) {
                    c.spend_country_budget(program.country,program.recipient,amount);
                    (*budget_spent_today)[program.country]=
                        phaseb::add_checked(
                            (*budget_spent_today)[program.country],amount);
                }
            });
        // An optional pension pays from actual remaining treasury funds;
        // it never participates in the Stage1 financing demand. Its authored
        // money amount is a ceiling on the welfare office's real delivery.
        std::shared_ptr<std::map<std::string,Money>> pension_receipts;
        if(!decisions.old_age_pensions.empty()) {
            if(decisions.observe_household_need_settlements)
                pension_receipts=std::make_shared<std::map<std::string,Money>>();
            plan[5].push_back([programs=decisions.old_age_pensions,explicit_envelopes=
                decisions.national_budget_envelopes,budget_spent_today,public_build_floor,
                pension_receipts,today=world_.day_index()](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                const auto& pop=c.people();
                for(const auto& program:programs) {
                    const auto& country=program.country;
                    if(!c.has_country_treasury(country))continue;
                    const bool enacted=std::any_of(c.p2_laws().begin(),c.p2_laws().end(),
                        [&](const auto& entry) {
                            const auto& l=entry.second;
                            return l.country==country&&l.tier!=phasec::P2NormTier::local_ordinance&&
                                (l.scope.empty()||l.scope=="national")&&
                                phasec::politics::bare_group(l.domain)=="welfare"&&
                                phasec::politics::bare_law(l.base_choice)=="old_age_pension"&&
                                c.p2_is_active_base(entry.first);
                        });
                    if(!enacted)continue;
                    const auto& treasury=c.country_treasury(country);
                    const auto explicit_budget=std::find_if(explicit_envelopes.begin(),
                        explicit_envelopes.end(),[&](const auto& b){return b.country==country;});
                    const auto has_explicit=explicit_budget!=explicit_envelopes.end();
                    Money floor=public_build_floor(gh,treasury);
                    if(has_explicit)floor=std::max(floor,explicit_budget->reserve_cash);
                    const Money cash=c.phase_d_cash_available(treasury);
                    if(cash<=floor)continue;
                    const auto debt_due=c.sovereign_service_due(country,today);
                    Money available=cash-floor;
                    if(available<=debt_due)continue;
                    available-=debt_due;
                    auto cap=c.civilian_spending_cap(country);
                    if(has_explicit) {
                        const Money maximum=explicit_budget->maximum_daily_spending;
                        cap=std::min(cap.value_or(maximum),maximum);
                    }
                    const Money spent=(*budget_spent_today)[country];
                    if(cap)available=std::min(available,std::max<Money>(0,*cap-spent));
                    if(available<=0)continue;
                    std::map<std::string,People> recipients;
                    People eligible=0;
                    for(const auto& [id,row]:pop.slices()) {
                        (void)id;
                        if(row.count<=0||pop.economic(row.key.economic).labor_class!="retired")
                            continue;
                        const auto& d=pop.demographic(row.key.demographic);
                        if(pop.household(row.key.household).region!=d.region||
                           !c.is_sovereign_region(d.region,country))continue;
                        const auto wallet="HH:"+std::to_string(row.key.household);
                        if(wallet==treasury||!c.has_actor(wallet))continue;
                        auto& count=recipients[wallet];
                        count=phaseb::add_checked(count,row.count);
                        eligible=phaseb::add_checked(eligible,row.count);
                    }
                    if(eligible<=0)continue;
                    // Same whole money units per person, not wallet ID
                    // priority. Any indivisible remainder stays in treasury.
                    const Money per=std::min(c.executable_daily_pension(
                        country,program.daily_per_retired_person,eligible),available/eligible);
                    if(per<=0)continue;
                    for(const auto& [wallet,n]:recipients) {
                        const Money payment=times(n,per);
                        c.spend_country_budget(country,wallet,payment);
                        if(pension_receipts) {
                            auto& total=(*pension_receipts)[wallet];
                            total=phaseb::add_checked(total,payment);
                        }
                    }
                    (*budget_spent_today)[country]=phaseb::add_checked(spent,
                        times(eligible,per));
                }
            });
        }
        // A 1.15 aristocratic reinvestment law uses actual recorded
        // company-share owners and their available HH cash. Limit this to a
        // monthly decision, not a new parallel daily income stream.
        if(date.day==1)
            plan[7].push_back([](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                std::set<std::string> companies;
                for(const auto& [id,p]:gh.phase_d().state().constructions) {
                    (void)id;
                    if(!p.commissioned||
                       !c.facilities().contains(p.target_site))continue;
                    const auto& owner=c.facility(p.target_site).owner;
                    if(!companies.insert(owner).second)continue;
                    (void)c.p2_invest_from_aristocratic_shareholders(owner);
                }
            });
        // P2 portfolio choice: compare every compatible industrial
        // blueprint instead of blindly cloning the first recipe. A new
        // project has no site or output until the original D-C ledger
        // finances and commissions it on subsequent days.
        if(decisions.allow_endogenous_factory_expansion)
            plan[9].push_back([reserve=decisions.autonomous_factory_cash_reserve,
                              credit=decisions.allow_collateralized_enterprise_credit,
                              date,dim,today=world_.day_index()](phasegh::Stage& gh) {
                const auto& domain=gh.phase_d().state();
                const auto& c=gh.phase_c();
                struct Candidate {
                    std::string project,recipe;
                    Money score{},approved_credit{},operating_reserve{};
                };
                // The saved ID carries the proposal date and original owner;
                // sale or nationalization can change the construction client.
                constexpr std::string_view prefix="AUTO:PROJECT:";
                constexpr std::string_view version="DAILY:";
                const auto month_start=today-(date.day-1);
                std::set<std::string> owners_already_proposed;
                for(auto it=domain.constructions.lower_bound(std::string(prefix));
                    it!=domain.constructions.end() && it->first.starts_with(prefix);++it) {
                    const auto& id=it->first;
                    const auto last_colon=id.rfind(':');
                    if(last_colon<prefix.size())continue;
                    daily::DayIndex proposed{};
                    const auto* end=id.data()+id.size();
                    const auto parsed=std::from_chars(id.data()+last_colon+1,end,proposed);
                    if(parsed.ec!=std::errc{} || parsed.ptr!=end ||
                       proposed<month_start || proposed>today)continue;
                    const std::string_view key(id.data()+prefix.size(),
                                               id.size()-prefix.size());
                    if(!key.starts_with(version)) {
                        // Existing monthly saves only recorded the project ID.
                        owners_already_proposed.insert(it->second.client);
                        continue;
                    }
                    const auto colon=key.find(':',version.size());
                    if(colon==key.npos)continue;
                    std::size_t owner_size{};
                    const auto size=std::from_chars(key.data()+version.size(),
                                                    key.data()+colon,owner_size);
                    if(size.ec!=std::errc{} || size.ptr!=key.data()+colon ||
                       owner_size==0 || owner_size>=key.size()-colon-1 ||
                       key[colon+1+owner_size]!=':')continue;
                    owners_already_proposed.emplace(key.substr(colon+1,owner_size));
                }
                // Build the live recipe index once, rather than scanning
                // every recipe for every factory on every calendar day.
                using RecipeEntry=decltype(domain.recipes)::value_type;
                std::map<std::string_view,std::vector<const RecipeEntry*>> recipes_by_site;
                for(const auto& entry:domain.recipes) {
                    const auto& r=entry.second;
                    if((!r.tech_id.empty()&&!phased::production_method(r))||
                       r.outputs.empty()||r.needs_retrofit)continue;
                    recipes_by_site[r.site].push_back(&entry);
                }
                std::map<std::string,Candidate> best_by_owner;
                for(const auto& [id,p]:domain.constructions) {
                    // A commissioned public order is not a private
                    // investment blueprint or a new fiscal authorization.
                    if(c.command_processed(public_build_key(id))||
                       owners_already_proposed.contains(p.client)||
                       !p.commissioned||p.permit_required||p.inspection_required||
                       p.allow_accrued_invoice_commission||
                       c.firm_bankrupt(p.client)||c.firm_bankrupt(p.contractor)||
                       // Stage7 sales may replenish cash after Stage5 wages.
                       // Cash still owed to workers is not expansion capital.
                       c.outstanding_worker_wages(p.client)>0||
                       p.work_required<=0||p.cash_price_per_work<=0||
                       p.workers_per_work<=0||p.material_per_work<=0||
                       c.phase_d_workforce(p.contractor)<p.workers_per_work||
                       c.phase_d_material_available(
                           p.contractor,p.region,p.material_good)<p.material_per_work)
                        continue;
                    const Money capex=times(p.work_required,p.cash_price_per_work);
                    const Money cash=c.phase_d_cash_available(p.client);
                    const Money unused_credit=credit?
                        enterprise_ai::approved_credit_remaining(
                            c,gh.commerce(),p.client):0;
                    if(phaseb::add_checked(cash,unused_credit)<
                       phaseb::add_checked(capex,reserve))continue;
                    const auto recipes=recipes_by_site.find(p.target_site);
                    if(recipes==recipes_by_site.end())continue;
                    for(const auto* entry:recipes->second) {
                        const auto& [rid,r]=*entry;
                        const auto& product=r.outputs.front().good;
                        if(!c.has_market(p.region,product)||
                           c.market(p.region,product).unmet<=0)continue;
                        const auto quote=enterprise_ai::evaluate(
                            c,domain,gh.geography().spatial(),gh.commerce(),
                            r,date.day,dim);
                        if(!quote.valid)continue;
                        const Quantity candidate_batches=std::min({
                            quote.feasible_supply_batches,quote.demand_batches,
                            p.target_capacity/r.capacity_per_batch});
                        if(candidate_batches<=0)continue;
                        const Money expected=times(times(
                            quote.margin_per_batch,candidate_batches),12);
                        const Money planned_reserve=std::max(
                            reserve,quote.wages_per_batch);
                        if(phaseb::add_checked(cash,unused_credit)<
                           phaseb::add_checked(capex,planned_reserve))
                            continue;
                        const Money borrowed=std::max<Money>(
                            0,phaseb::add_checked(capex,planned_reserve)-cash);
                        const Money interest=times(
                            borrowed,c.annual_bank_interest_ppm())/1'000'000;
                        if(expected<=phaseb::add_checked(capex,interest))continue;
                        const Money value=expected-
                                           phaseb::add_checked(capex,interest);
                        const auto key=std::make_pair(id,rid);
                        const auto existing=best_by_owner.find(p.client);
                        if(existing==best_by_owner.end()||
                           value>existing->second.score ||
                           (value==existing->second.score &&
                            key<std::make_pair(existing->second.project,
                                               existing->second.recipe))) {
                            best_by_owner[p.client]=Candidate{
                                id,rid,value,unused_credit,planned_reserve};
                        }
                    }
                }
                // At most one new project per owner per month, with a stable
                // tie break. Credit remains a FUTURE draw, never a Stage9
                // deposit or a fabricated construction WIP balance.
                for(const auto& [owner,choice]:best_by_owner) {
                    const auto key=std::string(version)+std::to_string(owner.size())+
                        ":"+owner+":"+choice.project+":"+std::to_string(today);
                    (void)gh.phase_d().propose_firm_expansion(
                        choice.project,choice.recipe,key,
                        choice.operating_reserve,choice.approved_credit);
                }
            });
        // Supply-side investment opportunities come from the campaign's
        // documented construction and production catalogue. Candidate goods
        // must have solvent unmet demand in today's C market; no building or
        // owner is created before the real project satisfies D's constraints.
        if(date.day==1)
            for(const auto& opportunity:decisions.industry_opportunities)
                plan[9].push_back(
                    [opportunity,month=game_c.month()](phasegh::Stage& gh) {
                        auto project=opportunity.project;
                        auto recipe=opportunity.recipe;
                        const auto suffix=opportunity.id+":"+std::to_string(month);
                        project.id="P0:ENTRY:"+suffix;
                        project.target_site="P0:SITE:"+suffix;
                        recipe.id="P0:RECIPE:"+suffix;
                        recipe.site=project.target_site;
                        if(opportunity.new_firm_equity>0)
                            project.client="P0:FIRM:"+suffix;
                        (void)gh.phase_d().propose_industry_entry(
                            std::move(project),std::move(recipe),
                            opportunity.founder,opportunity.new_firm_equity,
                            opportunity.investor_cash_reserve);
                    });
        // In an adopted national-investment-command economy, a real
        // sovereign treasury may acquire one existing commissioned factory
        // per month. The Phase D legal path checks compensation, lawful
        // title, cash, WIP value, employees and ownership atomically.
        if(date.day==1)
            plan[7].push_back([](phasegh::Stage& gh) {
                const auto& domain=gh.phase_d().state();
                auto& c=gh.phase_c();
                std::set<std::string> acquired;
                for(const auto& [id,project]:domain.constructions) {
                    (void)id;
                    if(!project.commissioned||project.capitalized_value<=0)
                        continue;
                    const auto& country=c.sovereignty(project.region);
                    if(acquired.contains(country)||
                       !c.has_country_treasury(country)||
                       c.p2_catalog_modifier_value(
                           country,"country_disable_investment_pool_bool")<=0)
                        continue;
                    if(gh.phase_d().nationalize_commissioned_factory(
                           project.target_site))
                        acquired.insert(country);
                }
            });
        // Actual creditor entries remain in C's balance sheet until paid.
        // No additional late-day payment pass is needed: employee wages
        // are prioritized before discretionary spending in Stage5.
        plan[8].push_back([today=world_.day_index()](phasegh::Stage& gh) {
            gh.phase_c().phase_time_resolve_firm_insolvency(today);
        });
        plan[8].push_back([](phasegh::Stage& gh) {
            gh.phase_c().phase_time_distribute_liquidation_equity();
        });
        plan[8].push_back([today=world_.day_index()](phasegh::Stage& gh) {
            gh.phase_c().phase_time_close_empty_bankrupt_estates(today);
        });
        // The strategic program sets targets; day-native AI owns all
        // actual procurement, armaments, paid drills and maintenance.
        if(decisions.allow_autonomous_peacetime_military_ai)
            plan[7].push_back([](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                std::set<std::string> at_war;
                for(const auto& [id,war]:gh.diplomacy().wars) {
                    (void)id;
                    if(war.active&&!war.armistice) {
                        at_war.insert(war.attacker);
                        at_war.insert(war.defender);
                    }
                }
                for(const auto& [unit,policy]:c.peacetime_military_programs())
                    if(!at_war.contains(policy.country))
                        c.peacetime_military_support(unit);
            });
        if(!decisions.standing_route_stock_targets.empty())
            plan[1].push_back([targets=decisions.standing_route_stock_targets](phasegh::Stage& gh) {
                for(const auto& [route,target]:targets)
                    gh.register_standing_route_stock_target(route,target);
            });
        if(decisions.allow_endogenous_input_procurement)
            plan[1].push_back([recipes=std::move(autonomous_operating_recipes),
                              date,dim,today=world_.day_index()](phasegh::Stage& gh){
                const auto& c=gh.phase_c();
                const auto& domain=gh.phase_d().state();
                for(const auto& id:recipes) {
                    const auto& r=domain.recipes.at(id);
                    if(r.needs_retrofit||
                       r.outputs.empty()||r.inputs.empty()||
                       !c.facilities().contains(r.site))continue;
                    const auto& f=c.facility(r.site);
                    if(c.firm_bankrupt(f.owner)||c.outstanding_worker_wages(f.owner)>0||
                       f.capacity<=f.damaged||
                       !c.has_market(f.region,r.outputs.front().good))continue;
                    if(!domain.operable(c,r,f.owner,f.region))continue;
                    if(const auto it=domain.site_archetypes.find(r.site);
                       it!=domain.site_archetypes.end()) {
                        const auto* archetype=building::find(it->second);
                        const auto* profile=building::profile(it->second);
                        if(!archetype||!profile||
                           profile->operation!=building::Operation::recipe||
                           archetype->industry!=r.industry_class)continue;
                    }
                    const auto& product=r.outputs.front();
                    const auto& output=c.market(f.region,product.good);
                    if(c.stock(f.owner,f.region,product.good)>=
                       std::max(output.target_stock,
                         c.previous_daily_solvent_unmet(f.region,product.good,today)))
                        continue;
                    const Quantity allowed=daily_budget::cumulative(
                        f.capacity-f.damaged,date.day,dim);
                    const auto used=used_site_capacity(domain,r.site,c.month());
                    if(allowed<=used||allowed-used<r.capacity_per_batch||
                       c.phase_d_workforce(f.owner)-c.phase_d_shared_labor_used(f.owner)
                           <r.workers_per_batch)continue;
                    People paid_workers=0;
                    Money max_wage=0;
                    for(const auto& [slice,job]:c.people().jobs()) {
                        if(job.employer!=f.owner||job.wage_per_month<=0||
                           c.people().demographic(c.people().slice(slice).key.demographic)
                               .region!=f.region)continue;
                        paid_workers=phaseb::add_checked(paid_workers,job.count);
                        const Money daily=job.wage_per_month/dim+
                                     (job.wage_per_month%dim!=0);
                        max_wage=std::max(max_wage,daily);
                    }
                    if(paid_workers<r.workers_per_batch||max_wage<=0)continue;
                    // Use the same nominal-contract margin as local buying,
                    // but still reserve conservative integer cash for wages.
                    const Money payroll=times(std::max(max_wage,
                        actual_daily_worker_wage(c,f.owner,date.day,dim)),
                        r.workers_per_batch);
                    Money remaining=projected_operating_input_budget(
                        projected_operating_revenue(c,f,r,today,1,&domain),
                        r.workers_per_batch,0,highest_monthly_contract_wage(c,f.owner),dim);
                    if(remaining<=0)continue;
                    remaining-=domain.power_cost(r,f.region);
                    if(remaining<=0)continue;
                    auto input_units=phased::recipe_input_totals(r);
                    // Import admission previously evaluated goods by ID.
                    std::sort(input_units.begin(),input_units.end(),
                        [](const auto& a,const auto& b){return a.good<b.good;});
                    std::string missing;
                    Quantity needed=0;
                    Quantity still_wanted=0;
                    bool valid=true;
                    for(const auto& [good,units]:input_units) {
                        if(!c.has_market(f.region,good)) {valid=false;break;}
                        const auto gap=local_material_shortfall(c,f.owner,f.region,good,units);
                        if(gap>0) {
                            if(!missing.empty()) {valid=false;break;}
                            missing=good;
                            needed=units;
                            still_wanted=gap;
                        } else {
                            const auto expense=times(units,c.market(f.region,good).price);
                            if(expense>remaining) {valid=false;break;}
                            remaining-=expense;
                        }
                    }
                    if(!valid||missing.empty())continue;
                    // Require entire batch to be profitable after wages and
                    // all other inputs, not just a cheap raw commodity.
                    const Money ceiling=remaining/needed;
                    if(ceiling<c.market(f.region,missing).price)continue;
                    for(const auto& [key,stock]:c.physical_inventory()) {
                        if(stock<=0||key.good_id!=missing||key.region_id!=f.region||
                           key.holder_id==f.owner||key.holder_id.starts_with("HH:")||
                           !c.has_actor(key.holder_id)||c.firm_bankrupt(key.holder_id))
                            continue;
                        still_wanted-=std::min(still_wanted,
                            c.phase_d_material_available(key.holder_id,f.region,missing));
                        if(still_wanted==0)break;
                    }
                    if(still_wanted>0)
                        gh.register_production_input_need(
                            f.owner,f.region,missing,needed,ceiling,payroll);
                }
            });
        // Army supply is planned once after civilian freight quotations:
        // no independent late-stage scan of the same arsenal stock.
        // Closing market observations is a daily accounting operation,
        // independent of whether a scenario supplied explicit household buyers.
        plan[11].push_back([ordinal=world_.day_index()](phasegh::Stage& gh){
            gh.phase_c().phase_time_close_daily_markets(ordinal);
        });
        // Supplemental commands execute today in the canonical day
        // transaction. No monthly callback staging or adapter remains.
        for(std::size_t i=0;i<plan.size();++i)
            plan[i].insert(plan[i].end(),
                additional_today[i].begin(),additional_today[i].end());
        if(!electric.empty()) {
            // Last reservation pass, after actual stage-3 deliveries. Run
            // this dependency chain before independent stage-4 production.
            plan[3].push_back([electric=std::move(electric),dispatch,salary_shortfall,
                              procure=decisions.allow_endogenous_input_procurement,
                              date,dim,today=world_.day_index()](phasegh::Stage& gh) {
                auto& d=gh.phase_d();
                phased::Stage::CrewUse busy;
                std::set<std::string> sites;
                for(const auto& [id,firm]:electric) {
                    const auto& r=d.state().recipes.at(id);
                    const auto& f=gh.phase_c().facility(r.site);
                    if(salary_shortfall->contains(f.owner)||sites.contains(r.site))continue;
                    const auto lots=available_production(d,gh.phase_c(),firm,date.day,dim,today);
                    if(lots<=0)continue;
                    d.reserve_power(*dispatch,busy,id,lots,firm.wage_per_worker_per_day,
                                    date.day,dim,today,*salary_shortfall,procure);
                    sites.insert(r.site);
                }
            });
            plan[4].insert(plan[4].begin(),[dispatch,date,dim](phasegh::Stage& gh) {
                gh.phase_d().dispatch_power(*dispatch,date.day,dim);
            });
            plan[5].insert(plan[5].begin(),[dispatch](phasegh::Stage& gh) {
                gh.phase_d().settle_power(*dispatch);
            });
        }
        // Explicit scenario orders run first. Automatic ordering uses the
        // same authority, treasury, materials, contractor and order receipt.
        if(!decisions.public_construction_priorities.empty())
            plan[9].push_back([priorities=decisions.public_construction_priorities,
                caps=decisions.public_construction_daily_caps,
                offers=decisions.public_construction_offers](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                auto& d=gh.phase_d();
                for(const auto& [country,categories]:priorities) {
                    if(categories.empty()||!c.has_country_treasury(country))continue;
                    const auto cap=caps.find(country);
                    if(cap==caps.end()||cap->second<=0)continue;
                    const auto& treasury=c.country_treasury(country);
                    if(has_active_public_project(gh,treasury))continue;
                    const auto& proposer=c.executive_head(country);
                    const PublicConstructionOffer* chosen=nullptr;
                    for(const auto& category:categories) {
                        for(const auto& offer:offers) {
                            const auto& p=offer.project;
                            if(offer.priority_category!=category||offer.elected_appropriation||
                               p.client!=treasury||p.cash_price_per_work>cap->second||
                               (chosen&&chosen->project.id<p.id)||
                               c.command_processed(public_build_key(p.id))||
                               !offer.has_capacity_binding(gh.commerce(),gh.geography().spatial())||
                               d.public_construction_rejection(country,proposer,p,
                                   offer.operating_recipe(),offer.treasury_cash_reserve,false))continue;
                            chosen=&offer;
                        }
                        if(chosen)break;
                    }
                    if(!chosen)continue;
                    c.command_once(public_build_key(chosen->project.id),[&](auto&) {
                        d.order_public_construction(country,proposer,chosen->project,
                            chosen->operating_recipe(),chosen->treasury_cash_reserve,false);
                    });
                }
            });
        // Person transfers are LAST in Stage10, after explicit and automatic
        // combat, so new reservists/regulars cannot fight retroactively.
        if(decisions.allow_autonomous_peacetime_military_ai)
            plan[10].push_back([](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                std::set<std::string> at_war;
                for(const auto& [id,war]:gh.diplomacy().wars) {
                    (void)id;
                    if(war.active&&!war.armistice) {
                        at_war.insert(war.attacker);
                        at_war.insert(war.defender);
                    }
                }
                using Scope=std::pair<std::string,std::string>;
                std::set<Scope> military_scopes;
                for(const auto& [unit,policy]:c.peacetime_military_programs())
                    if(!at_war.contains(policy.country)&&
                       policy.daily_enlist_limit>0)
                        military_scopes.insert({
                            policy.country,c.army_deployments().at(unit).region});
                if(military_scopes.empty())return;
                // Derive reserve totals once per active military day, not
                // once for every regiment in a million-POP world.
                std::map<Scope,People> reserve_counts;
                for(const auto& [slice_id,row]:c.people().slices()) {
                    (void)slice_id;
                    const auto& d=c.people().demographic(
                        row.key.demographic);
                    if(d.service!=phaseb::Service::reserve||
                       d.citizenship!="citizen")continue;
                    const Scope scope{c.sovereignty(d.region),d.region};
                    if(military_scopes.contains(scope))
                        reserve_counts[scope]=phaseb::add_checked(
                            reserve_counts[scope],row.count);
                }
                for(const auto& [unit,policy]:c.peacetime_military_programs()) {
                    if(at_war.contains(policy.country)||
                       policy.daily_enlist_limit<=0)continue;
                    const Scope scope{policy.country,
                        c.army_deployments().at(unit).region};
                    reserve_counts[scope]=c.peacetime_military_staff(
                        unit,reserve_counts[scope]);
                }
            });
        // Build one provisional stock/cash/edge allocation for all civilian
        // and military freight. Avoid copying an enormous 30k-province
        // world on days with no new transport orders.
        phasef::DayPlanningReservations freight_plan;
        std::vector<daily::Command> jobs;
        std::set<std::string> automatic_army_cargo;
        for(const auto& lane:decisions.freight_lanes)
            if(auto job=phasef::plan_next_hop(world_,lane,freight_plan))
                jobs.push_back(std::move(*job));
        if(decisions.allow_autonomous_army_resupply) {
            auto supplies=phasef::plan_army_supply(world_,freight_plan);
            for(const auto& issue:supplies.local)
                plan[7].push_back([issue](phasegh::Stage& gh) {
                    auto& c=gh.phase_c();
                    // Civilian purchases or other stage reservations can
                    // reduce stock after the initial day-planning snapshot.
                    const Quantity available=c.phase_d_material_available(
                        issue.arsenal,issue.region,"ammunition");
                    const Quantity issued=std::min(issue.amount,available);
                    if(issued>0)
                        c.phase_g_transfer_goods(
                            issue.arsenal,issue.unit,issue.region,
                            "ammunition",issued);
                });
            for(const auto& supply:supplies.cargo)automatic_army_cargo.insert(supply.id);
            jobs.insert(jobs.end(),
                        std::make_move_iterator(supplies.cargo.begin()),
                        std::make_move_iterator(supplies.cargo.end()));
        }
        // Refill at most one upcoming work unit per eligible ordinary project.
        // This runs after existing Stage7 shoppers and uses the same local
        // settlement. Today's construction already consumed its Stage1 holds.
        if(decisions.allow_endogenous_input_procurement&&!decisions.investments.empty()) {
            std::set<std::string> public_projects;
            for(const auto& [id,build]:active_public_builds) {
                (void)build;
                public_projects.insert(id);
            }
            plan[7].push_back([orders=decisions.investments,autonomous_projects,
                               ordinary_construction,active_construction,
                               public_projects=std::move(public_projects),
                               bank_credit=decisions.allow_endogenous_investment_credit?
                                   std::optional{decisions.bank_credit_rule}:std::nullopt]
                              (phasegh::Stage& gh){
                auto& c=gh.phase_c();
                const auto& projects=gh.phase_d().state().constructions;
                struct NextWork {
                    const phased::ConstructionProject* project;
                    Money reserve;
                    bool assigned{};
                };
                std::vector<NextWork> eligible;
                std::map<std::string,Money> invoices,keep_cash,credit_used;
                Money bank_used=0;
                std::map<std::string,People> staff;
                using MaterialKey=std::tuple<std::string,std::string,std::string>;
                std::map<MaterialKey,Quantity> assigned;
                for(const auto& order:orders) {
                    const auto& p=projects.at(order.construction_project);
                    if(!ordinary_construction(p)||p.client==p.contractor||
                       c.firm_bankrupt(p.client)||c.firm_bankrupt(p.contractor)||
                       c.outstanding_worker_wages(p.client)>0||
                       c.outstanding_worker_wages(p.contractor)>0||
                       !c.has_market(p.region,order.output_good)||
                       !active_construction(gh,order,autonomous_projects.contains(p.id)))
                        continue;
                    const auto& country=c.sovereignty(p.region);
                    if(!c.has_government(country))continue;
                    const auto trait=phaseb::add_checked(c.p3_trait_modifier_ppm(
                        country,"state_construction_mult"),c.p1_local_decree_ppm(
                        country,p.region,"state_construction_mult"));
                    if(trait<=-1'000'000)continue;
                    eligible.push_back({&p,order.reserve_cash});
                }
                const auto can_staff=[&](const NextWork& work) {
                    const auto& p=*work.project;
                    return c.phase_d_workforce(p.contractor)-staff[p.contractor]>=
                           p.workers_per_work;
                };
                const auto can_fund=[&](const NextWork& work) {
                    const auto& p=*work.project;
                    const Money reserve=std::max(keep_cash[p.client],work.reserve);
                    const Money free=c.phase_d_cash_available(p.client)-invoices[p.client];
                    return free>=reserve && free-reserve>=p.cash_price_per_work;
                };
                const auto assign=[&](const NextWork& work,const MaterialKey& key,Quantity target) {
                    const auto& p=*work.project;
                    keep_cash[p.client]=std::max(keep_cash[p.client],work.reserve);
                    invoices[p.client]+=p.cash_price_per_work;
                    staff[p.contractor]+=p.workers_per_work;
                    assigned[key]=target;
                };
                // Protect next work already backed by real stock before new
                // spending, including when its client buys for another job.
                // A missing, unfillable order cannot claim labor or cash.
                for(auto& work:eligible) {
                    const auto& p=*work.project;
                    if(!can_staff(work)||!can_fund(work))continue;
                    const auto key=MaterialKey{p.contractor,p.region,p.material_good};
                    const auto target=phaseb::add_checked(assigned[key],p.material_per_work);
                    if(local_material_shortfall(c,p.contractor,p.region,p.material_good,target)>0)
                        continue;
                    assign(work,key,target);
                    work.assigned=true;
                }
                std::optional<phasec::IntegratedWorld::MarketSellerIndex> sellers;
                const auto restock=[&](NextWork& work,bool quote_credit) {
                    if(work.assigned||!can_staff(work)||
                       can_fund(work)==quote_credit)return;
                    const auto& p=*work.project;
                    if(!c.has_market(p.region,p.material_good))return;
                    const auto key=MaterialKey{p.contractor,p.region,p.material_good};
                    const auto target=phaseb::add_checked(assigned[key],p.material_per_work);
                    const auto shortage=local_material_shortfall(
                        c,p.contractor,p.region,p.material_good,target);
                    if(shortage==0) {
                        if(!quote_credit) {
                            assign(work,key,target);
                            work.assigned=true;
                        }
                        return;
                    }
                    const Money free=c.phase_d_cash_available(p.contractor)-
                                     invoices[p.contractor];
                    const Money held=keep_cash[p.contractor];
                    const Money price=c.market(p.region,p.material_good).price;
                    if(free<held||price<=0||shortage>(free-held)/price)return;
                    if(!sellers)sellers=c.market_seller_index();
                    const auto source=sellers->find({p.region,p.material_good});
                    if(source==sellers->end())return;
                    Quantity needed=shortage;
                    std::vector<std::string> suppliers;
                    for(const auto& seller:source->second) {
                        if(seller==p.contractor)continue;
                        const auto present=c.phase_d_material_available(
                            seller,p.region,p.material_good);
                        if(present<=0)continue;
                        const auto reserved=assigned.find({seller,p.region,p.material_good});
                        // Canonical clearing may draw the full shortage from
                        // one supplier. Only offer its unclaimed surplus.
                        if(reserved!=assigned.end()&&reserved->second>0&&
                           present-reserved->second<shortage)continue;
                        needed-=std::min(needed,present);
                        suppliers.push_back(seller);
                    }
                    if(needed>0)return;
                    Money estimated=0,additional=0;
                    if(quote_credit) {
                        const auto& country=c.sovereignty(p.region);
                        if(!bank_credit||public_projects.contains(p.id)||
                           c.has_government(p.client)||
                           (c.has_country_treasury(country)&&
                            p.client==c.country_treasury(country))||
                           std::any_of(gh.commerce().credit.begin(),gh.commerce().credit.end(),
                               [&](const auto& row) {
                                   const auto& line=row.second;
                                   return line.active&&line.borrower==p.client&&line.drawn>0;
                               }))return;
                        const Money reserve=std::max(keep_cash[p.client],work.reserve);
                        const Money limit=std::numeric_limits<Money>::max();
                        if(limit-reserve<invoices[p.client]||
                           limit-reserve-invoices[p.client]<p.cash_price_per_work)return;
                        const Money need=reserve+invoices[p.client]+p.cash_price_per_work;
                        estimated=need-c.phase_d_cash_available(p.client);
                        additional=std::max<Money>(0,estimated-credit_used[p.client]);
                        const auto quote=c.assess_investment_credit(p.client,*bank_credit);
                        if(estimated>quote.firm_available||bank_used>quote.bank_available||
                           additional>quote.bank_available-bank_used)return;
                    }
                    if(c.clear_household_market(p.contractor,p.region,p.material_good,
                                                shortage,suppliers)==shortage) {
                        assign(work,key,target);
                        work.assigned=true;
                        if(quote_credit) {
                            // A forecast only, not a reservation or loan in the bank.
                            // Stage 1 still rechecks all conditions before issuing debt.
                            credit_used[p.client]=std::max(credit_used[p.client],estimated);
                            bank_used+=additional;
                        }
                    }
                };
                for(auto& work:eligible)restock(work,false);
                if(bank_credit)for(auto& work:eligible)restock(work,true);
            });
        }
        if(decisions.adaptive_households) {
            // Read the existing settlement evidence once, before any weekly
            // movement. No observation posts an order, a tax or new money.
            plan[10].push_back([need_settlements,contract_wages,registered_dividends,
                                pension_receipts,day=world_.day_index()](phasegh::Stage& gh) {
                auto& c=gh.phase_c();
                std::map<Id,People> residents;
                for(const auto& [id,pop]:c.people().slices()) {
                    (void)id;
                    auto& n=residents[pop.key.household];
                    n=phaseb::add_checked(n,pop.count);
                }
                std::erase_if(c.living_,[&](const auto& row){return !residents.contains(row.first);});
                for(const auto& [hh,n]:residents) {
                    if(n<=0)continue;
                    const auto& region=c.people().household(hh).region;
                    const auto wallet="HH:"+std::to_string(hh);
                    Money income=0;
                    if(const auto it=contract_wages->find(wallet);it!=contract_wages->end())
                        income=phaseb::add_checked(it->second.newly_paid_net,it->second.arrears_paid_net);
                    for(const auto& transfers:{registered_dividends,pension_receipts})
                        if(transfers&&transfers->contains(wallet))
                            income=phaseb::add_checked(income,transfers->at(wallet));
                    auto it=need_settlements->lower_bound({region,hh,{}});
                    int weights=0,fulfilled=0;
                    std::optional<Money> cost=0;
                    Money furniture_quote=0;
                    Quantity furniture_units=0;
                    for(;it!=need_settlements->end()&&std::get<0>(it->first)==region&&
                            std::get<1>(it->first)==hh;++it) {
                        const auto& good=std::get<2>(it->first);
                        const auto& need=it->second;
                        if(!need.required)continue;
                        const int weight=staple_food(good)?4:
                            (staple_clothing(good)||good=="coal"||good=="wood"?2:1);
                        weights+=weight;
                        fulfilled+=weight*staple_coverage_bp({need.required,need.fulfilled});
                        if(!cost||!need.required_cash_quote||
                           *need.required_cash_quote>std::numeric_limits<Money>::max()-*cost)
                            cost.reset();
                        else *cost+=*need.required_cash_quote;
                        if(good=="furniture") {
                            furniture_quote=need.required_cash_quote.value_or(0);
                            furniture_units=need.required-need.in_kind_fulfilled;
                        }
                    }
                    if(!weights)continue;
                    std::optional<Money> next;
                    if(cost&&n<=std::numeric_limits<Quantity>::max()-furniture_units) {
                        const auto larger=c.household_cash_quote(wallet,region,"furniture",furniture_units+n);
                        if(larger&&*larger<=std::numeric_limits<Money>::max()-(*cost-furniture_quote))
                            next=*cost-furniture_quote+*larger;
                    }
                    c.living_[hh].observe(day,n,fulfilled/weights,income,cost,next);
                }
            });
        }
        if(migration_week) {
            const auto next=daily::from_day_index(world_.day_index()+1);
            plan[10].push_back([markets=decisions.job_migration_markets,
                               staple_coverage,operating_migration_factories,
                               next,reserve=decisions.staffing_cash_reserve,
                               adaptive=decisions.adaptive_households]
                              (phasegh::Stage& gh) {
                if(operating_migration_factories->empty())return;
                const auto slots=project_operating_factory_slots(
                    gh,*operating_migration_factories,next,reserve);
                if(slots.empty())return;
                std::map<std::string,phasec::IntegratedWorld::MarketJobMigrationRegion> observed;
                for(const auto& [region,market]:markets) {
                    auto& row=observed[region];
                    row.market=market;
                    if(const auto it=staple_coverage->find(region);
                       it!=staple_coverage->end()&&it->second.required>0)
                        row.staple_coverage_bp=staple_coverage_bp(it->second);
                    if(const auto it=slots.find(region);it!=slots.end())row.open_jobs=it->second;
                }
                // Use settled household consumption in adaptive campaigns; the
                // explicit older scenario pilot keeps its food-only gate.
                gh.phase_c().apply_market_job_migration(std::move(observed),500,adaptive);
            });
        }
        std::map<std::string,phasec::CountryOperatingFlow> fiscal_opening;
        for(const auto& [country,government]:game_c.governments()) {
            (void)government;
            if(game_c.has_country_treasury(country))
                fiscal_opening.emplace(country,game_c.country_operating_totals(country));
        }
        if(!fiscal_opening.empty())plan[9].push_back(
            [opening=std::move(fiscal_opening),day=world_.day_index()](phasegh::Stage& stage) {
                stage.phase_c().record_daily_country_operating_totals(day,opening);
            });
        const auto with_staple_coverage=[&](daily::DayReport report) {
            report.regional_staple_food=std::move(*staple_coverage);
            if(need_settlements)report.household_need_settlements=std::move(*need_settlements);
            if(contract_wages)report.household_contract_wages=std::move(*contract_wages);
            if(registered_dividends)
                report.household_registered_dividends_net=std::move(*registered_dividends);
            if(pension_receipts)report.household_pensions_paid=std::move(*pension_receipts);
            return report;
        };
        if(jobs.empty())return with_staple_coverage(world_.advance_day(plan));
        daily::World staged=world_;
        for(auto& cargo:jobs)staged.enqueue(date,std::move(cargo));
        auto report=staged.advance_with_army_cargo(plan,automatic_army_cargo);
        world_=std::move(staged);
        return with_staple_coverage(std::move(report));
    }
};
} // namespace vic25::p0
