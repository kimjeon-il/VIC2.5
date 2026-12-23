#pragma once
// VIC2.5 Phase G/H bounded C++ integration into the existing C/D/E world.
// G owns trade decisions and execution references; H owns diplomatic legal
// states. ALL money, goods, geography, manpower and physical shipments are
// mutated through Phase C/D/E, never through shadow H/G ledgers.
// This is a functional vertical slice, NOT the full 62+176 acceptance engine.

#include "vic25/phase_e.hpp"
#include "vic25/day_budget.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <queue>
#include <tuple>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace vic25::daily { struct SnapshotCodec; class World; }

namespace vic25::phasegh {
using Id = phasee::Id;
using Month = phasee::Month;
using Money = phasec::Money;
using Quantity = vic25::Quantity;

inline void require(bool p, const char* message) {
    if (!p) throw std::invalid_argument(message);
}
inline constexpr const char* g_version = "phase-g-cpp-bounded/0.1";
inline constexpr const char* h_version = "phase-h-cpp-bounded/0.1";

// Victoria 3 1.15.2 marks gold as non-tradeable. This restriction
// is on international commercial orders, not domestic stock or freight.
inline bool commercial_good_trade_allowed(const std::string& seller_country,
        const std::string& buyer_country,const std::string& good) {
    return seller_country==buyer_country||good!="gold";
}

struct Route {
    std::string id, seller, buyer, good;
    Id origin{}, destination{};
    Quantity maximum_quantity{};
    Month travel_months{}; // cross-province shipment must be > 0
    Quantity arrival_loss{}; // confirmed physical accident input, not a risk forecast
};

// A merchant's existing bank account and market office, never a preset route.
struct MerchantOffice {
    std::string trader,market_region;
    Quantity maximum_daily_units{100};
    Money minimum_cash_reserve{};
    int minimum_margin_ppm{50'000};
};
struct TradeFill {
    std::string execution_id, route_id, seller_country, buyer_country;
    Month month{};
    Quantity quantity{};
    Money goods_value{}, duty_paid{};
    bool shipped{};
    Money freight_paid{};
    std::string contract_id, currency{"TEST"};
    std::vector<std::string> physical_path;
};
struct TransportEdge {
    std::string id, carrier;
    Id from{}, to{};
    Quantity monthly_capacity{};
    Money freight_per_unit{};
    Month transit_months{}; // historical standalone monthly input
    bool enabled{true};
    std::int32_t transit_days{}; // native game: verified days, zero = unknown
    std::string mode{"legacy"}; // road, rail, sea, river, air or old map link
    // Source-qualified and dated; absent means an unverified old scenario edge.
    std::string evidence_id;
    Month valid_from_month{-1}, valid_through_month{-1};
    // Optional commissioned facility at an endpoint: undamaged installed
    // capacity in additional monthly freight units for this directed edge.
    std::string capacity_site;
};
struct CustomsRecord {
    std::string execution_id, importer, treasury, good, policy_source;
    Month month{};
    Money taxable_value{}, assessed{}, paid{};
    Quantity cleared_quantity{};
};
struct TradeContract {
    std::string id, seller, buyer, good, currency{"TEST"};
    Id origin{}, destination{};
    Quantity contracted{}, fulfilled{}, monthly_limit{};
    Money unit_price{};
    Month effective{}, expires{};
    bool partial{true}, active{true};
};
struct CreditFacility {
    std::string id, borrower, pledge_region, pledge_good;
    Quantity pledged_goods{};
    Money limit{}, drawn{};
    Month effective{};
    bool active{true};
};
struct CargoInsurance {
    std::string id, shipment_id, insurer, beneficiary;
    Money premium{}, maximum_claim{}, claim_due{}, claim_paid{};
    Quantity insured_quantity{};
    bool premium_paid{}, claim_registered{};
};

struct PlannedTrade {
    std::string execution_id, route_id, seller, buyer, good, origin_region,
                destination_region, seller_country, buyer_country;
    Quantity quantity{};
    Month travel_months{};
    Money unit_price{}, total_cost{}, duty{}, freight{};
    std::string contract_id, settlement_currency{"TEST"};
    std::vector<std::string> path_edges;
    Quantity confirmed_arrival_loss{};
};

struct PathQuote {
    Money freight_per_unit{};
    Month travel_months{}; // standalone legacy contract only
    Quantity capacity{};
    std::vector<std::string> edges;
    std::int64_t travel_days{}; // native route, zero if timing unknown
};
struct DailyTradeTransit {
    std::string id, buyer, destination, good;
    Quantity quantity{}, loss{};
    std::int64_t arrival_day{};
    // Native multi-hop extension. The physical item is held by C only;
    // these fields record its currently active segment or staging hub.
    std::vector<std::string> path_edges;
    std::string current_leg_id,hub_region;
    std::uint32_t hop_index{};
    bool at_hub{};
};
struct DayCargoReservation {
    std::string edge,sender,origin,good;
    Quantity quantity{};
    Money freight{};
};
struct TradeState {
    std::map<std::string, Route> routes;
    std::map<std::string, TransportEdge> transport_edges;
    std::map<Id,std::vector<std::string>> transport_adjacency;
    std::map<std::pair<Month,std::string>,Quantity> edge_usage;
    std::map<std::string,TradeContract> contracts;
    std::map<std::string,CreditFacility> credit;
    std::map<std::string,CargoInsurance> insurance;
    std::vector<CustomsRecord> customs;
    std::map<std::pair<std::string,std::string>,Money> fx_held;
    std::vector<PlannedTrade> pending;
    std::vector<TradeFill> fills;
    // Only timing/recipient metadata: physical inventory is always in C.
    std::map<std::string,DailyTradeTransit> daily_shipments;
    // Stage1->Stage7 only. A save is always taken outside the transaction.
    std::map<std::string,DayCargoReservation> day_cargo_reservations;
    // Ephemeral Stage1 preference; cleared before any saved/committed state.
    std::vector<MerchantOffice> daily_merchant_offices;
    std::set<std::string> executed;
    std::uint64_t revision{};
};

enum class FreightDeparture { Booking, InTransitHub };

// One F/G route oracle for both autonomous trade and autonomous physical
// freight. It uses the authoritative G edge ledger (including already-used
// throughput), not a second sidecar graph.
inline std::optional<PathQuote> quote_daily_freight_path(
        const TradeState& trade,Id from,Id to,Month month,
        std::int32_t day_of_month=0,std::int32_t days_in_month=0,
        const std::map<std::string,Quantity>* provisional_edges=nullptr,
        bool verified_day_edges_only=false,
        const std::map<std::string,std::int32_t>* override_days=nullptr,
        const std::function<Quantity(const TransportEdge&)>*
            effective_capacity=nullptr,
        bool documented_services_only=false,
        Quantity minimum_due_capacity=1,
        const std::function<bool(const TransportEdge&)>* edge_available=nullptr,
        const std::string* buyer=nullptr,
        FreightDeparture departure=FreightDeparture::Booking) {
    if(from==to)return PathQuote{0,0,std::numeric_limits<Quantity>::max(),{}};
    if(trade.transport_edges.empty())return std::nullopt;
    using Item=std::tuple<Money,Month,Id>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> queue;
    std::map<Id,std::pair<Money,Month>> best;
    std::map<Id,std::pair<Id,std::string>> parent;
    best[from]={0,0};
    queue.push({0,0,from});
    while(!queue.empty()) {
        const auto [cost,travel,node]=queue.top();
        queue.pop();
        if(best.at(node)!=std::pair<Money,Month>{cost,travel})continue;
        if(node==to)break;
        auto it=trade.transport_adjacency.find(node);
        if(it==trade.transport_adjacency.end())continue;
        // World::seed_transport_edge inserts in deterministic ID order.
        for(const auto& edge_id:it->second) {
            const auto& edge=trade.transport_edges.at(edge_id);
            std::int32_t actual_days=edge.transit_days;
            if(override_days) {
                const auto configured=override_days->find(edge_id);
                if(configured!=override_days->end()) {
                    require(configured->second>0 &&
                            (actual_days==0||actual_days==configured->second),
                            "F_ERR_CONFLICTING_VERIFIED_TRANSIT_DAYS");
                    actual_days=configured->second;
                }
            }
            if(verified_day_edges_only&&actual_days<=0)continue;
            if(documented_services_only&&
               (edge.mode=="legacy"||edge.evidence_id.empty()||
                edge.valid_from_month<0||
                edge.valid_through_month<edge.valid_from_month))
                continue;
            if(edge.valid_from_month>=0 && month<edge.valid_from_month)continue;
            if(edge.valid_through_month>=0 && month>edge.valid_through_month)continue;
            // Availability applies to every segment; capacity below applies
            // only to the segment that physically departs today.
            if(edge_available&&!(*edge_available)(edge))continue;
            const Quantity committed=trade.edge_usage.contains({month,edge_id})?
                                     trade.edge_usage.at({month,edge_id}):0;
            const Quantity pending=(provisional_edges&&
                provisional_edges->contains(edge_id))?
                provisional_edges->at(edge_id):0;
            const Quantity used=phaseb::add_checked(committed,pending);
            const Quantity lawful=effective_capacity?
                (*effective_capacity)(edge):edge.monthly_capacity;
            const Quantity ceiling=day_of_month>0?
                daily_budget::cumulative(lawful,
                                         day_of_month,days_in_month):
                lawful;
            // Actual native cargo occupies only its departing segment
            // today. Future segments are capacity-checked when the lot
            // physically reaches their hub, not months prematurely. A
            // stranded lot may require more than one available unit now.
            const bool due_now=day_of_month<=0 || node==from;
            // A paid hop settled at booking cannot bill its own buyer.
            // Native later hops settle separately at their actual hub.
            const bool self_haul=buyer&&edge.carrier==*buyer;
            if(departure==FreightDeparture::Booking&&due_now&&self_haul&&
               edge.freight_per_unit>0)continue;
            if(!edge.enabled||(due_now&&used>=ceiling))continue;
            require(edge.from==node && used>=0,
                    "G_ERR_LOGISTICS_INDEX_CORRUPT");
            if(due_now&&ceiling-used<minimum_due_capacity)continue;
            // Native hub dispatch does not transfer cash from buyer to itself.
            const Money payable_freight=self_haul?0:edge.freight_per_unit;
            const Money next_cost=phaseb::add_checked(cost,payable_freight);
            const Month next_travel=phaseb::add_checked(travel,
                day_of_month>0&&actual_days>0?
                    static_cast<Month>(actual_days):edge.transit_months);
            const std::pair<Money,Month> candidate{next_cost,next_travel};
            auto old=best.find(edge.to);
            if(old==best.end() || candidate<old->second) {
                best[edge.to]=candidate;
                parent[edge.to]={node,edge_id};
                queue.push({next_cost,next_travel,edge.to});
            }
        }
    }
    if(!best.contains(to))return std::nullopt;
    PathQuote result;
    result.freight_per_unit=best.at(to).first;
    result.travel_days=day_of_month>0?best.at(to).second:0;
    result.capacity=std::numeric_limits<Quantity>::max();
    for(Id p=to;p!=from;) {
        auto it=parent.find(p);
        require(it!=parent.end(),"G_ERR_LOGISTICS_PARENT_MISSING");
        const auto& edge=trade.transport_edges.at(it->second.second);
        const Quantity committed=trade.edge_usage.contains({month,edge.id})?
                                 trade.edge_usage.at({month,edge.id}):0;
        const Quantity pending=(provisional_edges&&
            provisional_edges->contains(edge.id))?
            provisional_edges->at(edge.id):0;
        const Quantity used=phaseb::add_checked(committed,pending);
        const Quantity lawful=effective_capacity?
            (*effective_capacity)(edge):edge.monthly_capacity;
        const Quantity ceiling=day_of_month>0?
            daily_budget::cumulative(lawful,day_of_month,days_in_month):lawful;
        if(day_of_month<=0||edge.from==from) {
            require(used<ceiling,"G_ERR_LOGISTICS_CAPACITY");
            result.capacity=std::min(result.capacity,ceiling-used);
        }
        result.edges.push_back(edge.id);
        p=it->second.first;
    }
    std::reverse(result.edges.begin(),result.edges.end());
    for(const auto& edge_id:result.edges)
        result.travel_months=phaseb::add_checked(result.travel_months,
            trade.transport_edges.at(edge_id).transit_months);
    return result;
}

struct Tariff {
    std::string importer_country, good;
    std::int64_t ppm{};
};
enum class ClauseKind : std::uint8_t {
    tariff_exemption, trade_embargo, trade_quota, military_access,
    defense_guarantee, non_aggression, territorial_cession,
    financial_aid, reparations, protectorate, research_cooperation,
    cultural_exchange, ceasefire, military_withdrawal,
    peace_settlement // distinct from a temporary armistice
};
struct TreatyClause {
    std::string id, obligor, beneficiary, good;
    ClauseKind kind{ClauseKind::tariff_exemption};
    Id province{}, receiving_admin{};
    Money amount{}, fulfilled{};
    Month effective{}, expires{-1};
    bool queued{};
    std::string war_id; // exact existing conflict, only for a ceasefire or peace term
};
enum class VoteChoice : std::uint8_t { yes, no, abstain };
struct OrganizationRule {
    std::size_t quorum{2}, yes_required{2};
    std::set<std::string> veto_members;
};
struct OrganizationVote {
    std::string decision_id, organization_id, subject;
    std::map<std::string,VoteChoice> ballots;
    bool adopted{};
    Month effective{};
};
struct CulturalExchange {
    std::string event_id, sponsor, beneficiary;
    Money funded{};
    Month month{};
};
struct MilitaryAssistance {
    std::string event_id, provider, receiver, good, shipment_id;
    Quantity quantity{};
    Money market_value{};
    Month month{};
};
struct CrisisPosition {
    std::string country, stance;
    bool conditional{};
    Month month{};
};
struct CrisisProposal {
    std::string id, proposer;
    Money compensation{};
    std::string payer, recipient;
    bool freeze_claim{};
    std::set<std::string> approvers;
    Month month{};
};
struct CrisisAdvice {
    bool can_mediate{}, has_underlying_dispute{};
    bool lawful_war_entry_supported{};
    Money observed_commercial_exposure{};
    std::string recommendation;
};
struct Treaty {
    std::string id, country_a, country_b, good;
    Month agreed_month{}, effective_month{};
    bool ratified_a{}, ratified_b{}, active{};
    std::set<std::string> parties, ratifications;
    std::vector<TreatyClause> clauses;
    bool pending_termination{};
    std::set<std::string> termination_approvals;
};
[[nodiscard]] inline bool jointly_approved_treaty_termination(const Treaty& pact) {
    return pact.parties.size()>=2&&pact.termination_approvals==pact.parties;
}
struct Organization {
    std::string id;
    std::set<std::string> members;
    Month effective_month{};
    Money dues_per_member{};
    bool active{};
    std::map<std::pair<Month,std::string>, Money> paid;
    OrganizationRule governance;
    std::map<std::string,OrganizationVote> decisions;
    std::map<Month,std::set<std::string>> pending_admissions;
    std::map<Month,std::set<std::string>> pending_exits;
};
struct Protectorate {
    std::string id, principal, dependent;
    Month effective_month{};
    bool active{}, exclusive_foreign_policy{};
};
enum class CrisisStatus : std::uint8_t {
    scheduled, active, mediation, settled, frozen,
    partly_settled, escalated, withdrawn
};
struct Crisis {
    std::string id, claimant, respondent, mediator;
    Id province{};
    Month effective_month{};
    CrisisStatus status{CrisisStatus::scheduled};
    std::map<std::string,CrisisPosition> positions;
    std::map<std::string,CrisisProposal> proposals;
    std::set<std::string> issues;
};
struct Recognition {
    std::string recognizer, recognized;
    Month effective_month{};
};
struct PendingTariff {
    Month effective{};
    std::string importer, good;
    std::int64_t ppm{};
};
// Native day-resolved bilateral agreement, owned by H. Unlike an
// inherited monthly Treaty, this uses explicit day timestamps and a real
// effective state. Never copy an old Treaty and guess its missing dates.
struct DailyTreaty {
    std::string id, country_a, country_b, good;
    std::int64_t proposed_day{}, effective_day{};
    bool approved_a{}, approved_b{}, active{};
};
struct WarState {
    std::string id,crisis,attacker,defender;
    std::int64_t started_day{},last_combat_day{-1},ended_day{-1};
    bool active{true},armistice{};
};
[[nodiscard]] inline bool is_war_treaty_term(ClauseKind kind) {
    return kind==ClauseKind::ceasefire||kind==ClauseKind::peace_settlement;
}
[[nodiscard]] inline bool war_term_signatories_match(
        const TreatyClause& clause,const WarState& war) {
    return (clause.obligor==war.attacker&&clause.beneficiary==war.defender)||
           (clause.obligor==war.defender&&clause.beneficiary==war.attacker);
}

enum class InfamyTier:std::uint8_t {
    reputable,infamous,notorious,pariah
};
struct InfamyRecord {
    std::int64_t value_ppm{},carry{},last_day{-1};
    [[nodiscard]] bool has_decay_work() const { return value_ppm!=0||carry!=0; }
};
struct InfamyEvent {
    std::string id,country,source;
    std::int64_t amount_ppm{},day{};
};
struct InfamyView {
    std::string country;
    std::int64_t value_ppm{},last_day{-1};
    InfamyTier tier{InfamyTier::reputable};
    std::int32_t conquest_radicals_ppm{},separatism_resistance_ppm{};
};
struct DiplomacyState {
    std::map<std::pair<std::string,std::string>,Tariff> tariffs;
    std::vector<PendingTariff> scheduled_tariffs;
    std::map<std::string,Treaty> treaties;
    std::map<std::string,DailyTreaty> daily_treaties;
    std::map<std::string,WarState> wars; // legal war state only, never duplicate army ledger
    // H's only persistent Infamy register and immutable real-event audit.
    std::map<std::string,InfamyRecord> infamy;
    std::vector<InfamyEvent> infamy_events;
    std::set<std::string> infamy_ids; // derived on checkpoint restore
    std::map<std::string,Organization> organizations;
    std::map<std::string,Protectorate> protectorates;
    std::map<std::string,Crisis> crises;
    std::vector<Recognition> recognitions;
    std::set<std::string> reparation_links; // C is the monetary obligation owner.
    std::set<std::string> commands;
    std::vector<CulturalExchange> funded_exchanges;
    std::vector<MilitaryAssistance> military_assistance;
    std::map<std::tuple<std::string,std::string,std::string,Month>,Quantity> quota_used;
    std::uint64_t revision{};

private:
    friend class Stage;
    friend class World;
    friend struct SnapshotCodec;

    // The daily treaty map is the authority. This queue is derived,
    // deliberately not persisted, and travels with the staged copy.
    std::map<std::int64_t,std::set<std::string>> daily_treaty_schedule_;

    void schedule_daily_treaty_if_ready(const DailyTreaty& treaty) {
        if(!treaty.active&&treaty.approved_a&&treaty.approved_b)
            daily_treaty_schedule_[treaty.effective_day].insert(treaty.id);
    }
    void rebuild_daily_treaty_schedule() {
        daily_treaty_schedule_.clear();
        for(const auto& [id,treaty]:daily_treaties) {
            (void)id;
            schedule_daily_treaty_if_ready(treaty);
        }
    }
    [[nodiscard]] bool has_due_daily_treaty(std::int64_t day)const {
        return !daily_treaty_schedule_.empty()&&
               daily_treaty_schedule_.begin()->first<=day;
    }
    void activate_due_daily_treaties(std::int64_t day) {
        if(!has_due_daily_treaty(day))return;
        const auto end=daily_treaty_schedule_.upper_bound(day);
        // Preserve the old treaty-map ID order across all due dates,
        // including treaties approved after their effective day elapsed.
        std::set<std::string> due;
        for(auto it=daily_treaty_schedule_.begin();it!=end;++it)
            due.merge(it->second);
        daily_treaty_schedule_.erase(daily_treaty_schedule_.begin(),end);
        for(const auto& id:due) {
            daily_treaties.at(id).active=true;
            ++revision;
        }
    }
};

struct DiplomaticCapacityView {
    std::string country;
    phasec::P1PowerRank rank{phasec::P1PowerRank::unobserved};
    phasec::P1FlowCapacity influence;
    std::int64_t rank_bonus{},legal_bonus{},ongoing_pacts{};
    std::int64_t prestige_before{},prestige_after{};
    std::size_t unpriced_commitments{};
    std::int32_t infamy_decay_bonus_ppm{},prestige_loss_ppm{};
    bool rank_observed{},prestige_observed{},prestige_complete{};
};
struct InfluenceView {
    bool observed{};                 // false means unknown, NOT zero influence.
    Money bilateral_imports{};       // Only G's actually settled trade evidence.
    Money target_total_imports{};
    std::int64_t trade_dependency_ppm{};
    // Military/political/cultural dimensions remain unsupported, not zero.
    bool military_known{}, political_known{}, cultural_known{};
    Quantity military_goods_delivered{};
    Money military_material_value{}, cultural_funding{};
    std::uint64_t political_cooperation_actions{};
    std::string comparable_currency{"TEST"};
    bool foreign_currency_excluded{};
};

class Stage {
    friend class World;
    phasee::SpatialStage& spatial_;
    TradeState& trade_;
    DiplomacyState& diplomacy_;
    int phase_{};
    std::int32_t day_of_month_{};
    std::int32_t days_in_month_{};
    std::int64_t day_index_{-1};
    struct ProductionInputNeed {
        Quantity units{};
        Money ceiling{}, payroll{};
    };
    // Shared by Stage1 callbacks and discovery, never committed or saved.
    std::map<std::tuple<std::string,std::string,std::string>,ProductionInputNeed>
        production_input_needs_;
    // Native-day standing-route targets are scoped to this Stage 1 only;
    // the trade ledger and its snapshot schema are unchanged.
    std::map<std::string,Quantity> standing_route_stock_targets_;
    // Cumulative allowance: never regrant a full month of quota daily.
    Quantity day_budget(Quantity total,Quantity used)const {
        if(day_of_month_<=0)return total; // historical stand-alone month engine
        return daily_budget::remaining(total,used,day_of_month_,days_in_month_);
    }
    Quantity monthly_fill(const std::string& id,bool contract) {
        Quantity used=0;
        for(const auto& fill:trade_.fills) {
            if(fill.month!=phase_c().month())continue;
            if(contract?fill.contract_id==id:fill.route_id==id)
                used=phaseb::add_checked(used,fill.quantity);
        }
        return used;
    }
    void at(int expected) const {
        require(phase_ == expected, "GH_ERR_INVALID_STAGE");
    }
    static void leader(const phasec::IntegratedWorld& c,
                       const std::string& country, const std::string& person) {
        require(!country.empty() && !person.empty() &&
                c.government(country).prime_minister == person,
                "H_ERR_UNAUTHORIZED_GOVERNMENT");
    }
    // Real verified edges retain their base capacity; the source country's
    // enacted infrastructure/IG efficiency adjusts only the derived daily
    // operational ceiling. No new roads, railways or routes are manufactured.
    [[nodiscard]] Quantity effective_edge_capacity(const TransportEdge&)const;
    [[nodiscard]] Money military_procurement_price(
        const std::string&,const std::string&,const std::string&,Money)const;
    [[nodiscard]] std::optional<PathQuote> quote_path(
        Id from, Id to, Month month, const std::string& buyer) const;
    void plan_contracts();
    [[nodiscard]] bool commercial_trade_allowed(
        const std::string& seller_country,const std::string& buyer_country);
    [[nodiscard]] Quantity lawful_trade_quantity(
        const std::string& seller_country,const std::string& buyer_country,
        const std::string& good,Quantity requested);
    [[nodiscard]] Quantity remaining_trade_quota(
        const std::string& seller_country,const std::string& buyer_country,
        const std::string& good,Quantity requested);
    void record_trade_quota_usage(const std::string& seller_country,
                                  const std::string& buyer_country,
                                  const std::string& good,Quantity amount);
    void reserve_trade_quota(const std::string& seller_country,
                            const std::string& buyer_country,
                            const std::string& good,Quantity amount);
    void queue_package_effects_if_ratified(Treaty& treaty);
    void reserve_collateral();
    void register_arrived_losses();
    void pay_insurance_premiums();
    void settle_insurance_claims();
    [[nodiscard]] bool retains_foreign_policy(const std::string& country) const {
        for (const auto& [id, link] : diplomacy_.protectorates) {
            (void)id;
            if(link.active&&link.dependent==country&&link.exclusive_foreign_policy)
                return false;
        }
        return true;
    }
    void allow_foreign_policy(const std::string& country) const {
        require(retains_foreign_policy(country),"H_ERR_DELEGATED_FOREIGN_POLICY");
    }
    [[nodiscard]] bool exempt(const std::string& seller,
                              const std::string& buyer,
                              const std::string& good) {
        for(const auto& [id,daily]:diplomacy_.daily_treaties) {
            (void)id;
            if(daily.active && daily.good==good &&
               ((daily.country_a==seller&&daily.country_b==buyer) ||
                (daily.country_b==seller&&daily.country_a==buyer)))
                return true;
        }
        for (const auto& [id, treaty] : diplomacy_.treaties) {
            (void)id;
            if (!treaty.active) continue;
            const bool in_parties=(treaty.country_a==seller&&treaty.country_b==buyer)||
                                  (treaty.country_b==seller&&treaty.country_a==buyer);
            if(in_parties&&treaty.good==good)return true;
            for(const auto& clause:treaty.clauses)
                if(clause.kind==ClauseKind::tariff_exemption &&
                   clause.good==good &&
                   clause.effective<=phase_c().month() &&
                   (clause.expires<0||phase_c().month()<=clause.expires) &&
                   ((clause.obligor==seller&&clause.beneficiary==buyer)||
                    (clause.beneficiary==seller&&clause.obligor==buyer)))
                    return true;
        }
        return false;
    }
    [[nodiscard]] std::int64_t duty_rate(const std::string& seller,
                                          const std::string& buyer,
                                          const std::string& good) {
        if (seller == buyer || exempt(seller, buyer, good)) return 0;
        auto it = diplomacy_.tariffs.find({buyer, good});
        return it == diplomacy_.tariffs.end() ? 0 : it->second.ppm;
    }
public:
    Stage(phasee::SpatialStage& spatial, TradeState& trade,
          DiplomacyState& diplomacy, int phase,
          std::int32_t day=0,std::int32_t dim=0,std::int64_t ordinal=-1)
        : spatial_(spatial), trade_(trade), diplomacy_(diplomacy),
          phase_(phase), day_of_month_(day), days_in_month_(dim),
          day_index_(ordinal) {}
    [[nodiscard]] int phase() const { return phase_; }
    [[nodiscard]] phasee::SpatialStage& geography() { return spatial_; }
    [[nodiscard]] phased::Stage& phase_d() { return spatial_.phase_d(); }
    [[nodiscard]] const phasee::SpatialState& geography()const {
        return spatial_.spatial();
    }
    [[nodiscard]] phasec::IntegratedWorld& phase_c() { return spatial_.phase_c(); }
    [[nodiscard]] const DiplomacyState& diplomacy() const { return diplomacy_; }
    [[nodiscard]] const TradeState& commerce() const { return trade_; }
    void national_cycle(bool population_only);
    void record_infamy(const std::string&,const std::string&,
                       const std::string&,std::int64_t);
    void phase_time_infamy_decay(
        std::int64_t,int,
        const std::map<std::string,std::int32_t>&);

    // New daily H treaties use the same authenticated government identities
    // and one H-owned diplomacy registry. Terms are active from exact days,
    // not fabricated month timestamps.
    // Daily logistics settlement uses the authoritative G transport-edge
    // month-budget (shared with MonthClose) and the actual C inventory.
    // F/G daily physical arrival is a stage-0 event in the same authoritative
    // world transaction as the C inventory delivery. Insurance is paid only
    // when coverage was funded before loss; never fabricate a claim.
    void acknowledge_daily_cargo_arrival(const std::string& cargo_id,
                                         Quantity actual_quantity,
                                         Quantity confirmed_loss) {
        at(0);
        require(!cargo_id.empty()&&actual_quantity>0&&confirmed_loss>=0&&
                confirmed_loss<=actual_quantity&&
                trade_.executed.contains("DAY:"+cargo_id)&&
                trade_.executed.insert("ARRIVED:DAY:"+cargo_id).second,
                "F_ERR_UNVERIFIED_OR_DUPLICATE_DAILY_ARRIVAL");
        for(auto& [id,coverage]:trade_.insurance) {
            (void)id;
            if(coverage.shipment_id!=cargo_id||coverage.claim_registered)
                continue;
            require(actual_quantity>=coverage.insured_quantity,
                    "F_ERR_INSURANCE_EXCEEDS_SHIPMENT");
            coverage.claim_due=coverage.premium_paid?
                phaseb::mul_checked(coverage.maximum_claim,
                      std::min(confirmed_loss,coverage.insured_quantity))/
                      coverage.insured_quantity:0;
            coverage.claim_registered=true;
        }
        ++trade_.revision;
    }
    // The effective blockade is a derived maritime-control observation,
    // never an independent invented embargo or naval-strength stock. Without
    // documented E coastal seas and commissioned, fueled, supplied hulls,
    // an ordinary trade lane cannot be blocked.
    [[nodiscard]] static bool naval_blockaded_edge(const TransportEdge& edge,
            const phasee::SpatialState& geo,const phasec::IntegratedWorld& c,
            const DiplomacyState& diplomacy) {
        if(edge.mode!="sea"&&edge.mode!="maritime")return false;
        if(!geo.provinces.contains(edge.from)||
           !geo.provinces.contains(edge.to))return false;
        std::set<phasee::Id> zones=
            geo.provinces.at(edge.from).coastal_seas;
        zones.insert(geo.provinces.at(edge.to).coastal_seas.begin(),
                     geo.provinces.at(edge.to).coastal_seas.end());
        if(zones.empty())return false;
        const auto& from_country=c.sovereignty(
            geo.provinces.at(edge.from).region);
        const auto& to_country=c.sovereignty(
            geo.provinces.at(edge.to).region);
        for(const auto& [war_id,war]:diplomacy.wars) {
            (void)war_id;
            if(!war.active||war.armistice)continue;
            std::string protected_country;
            if(from_country==war.attacker||from_country==war.defender)
                protected_country=from_country;
            else if(to_country==war.attacker||to_country==war.defender)
                protected_country=to_country;
            else continue;
            const auto& hostile=protected_country==war.attacker?
                                war.defender:war.attacker;
            phaseb::People own=0,enemy=0;
            for(const auto& [hull_id,hull]:c.commissioned_naval_hulls()) {
                (void)hull_id;
                if(!hull.commissioned||hull.current_hp<=0||
                   !c.army_deployments().contains(hull.unit))continue;
                const auto& d=c.army_deployments().at(hull.unit);
                if(d.country!=hostile&&d.country!=protected_country)continue;
                const auto base=geo.regions.find(d.region);
                if(base==geo.regions.end())continue;
                bool in_zone=false;
                for(const auto zone:geo.provinces.at(base->second).coastal_seas)
                    if(zones.contains(zone)){in_zone=true;break;}
                if(!in_zone||c.stock(hull.unit,d.region,"fuel")<=0||
                   c.stock(hull.unit,d.region,"ammunition")<=0)
                    continue;
                const auto crew=c.active_strength(hull.unit);
                if(crew<=0)continue;
                const auto strength=std::min<phaseb::People>({
                    crew,hull.current_hp,c.stock(hull.unit,d.region,"ammunition")});
                if(d.country==hostile)
                    enemy=phaseb::add_checked(enemy,strength);
                else own=phaseb::add_checked(own,strength);
            }
            if(enemy>own)return true;
        }
        return false;
    }
    [[nodiscard]] bool naval_blockaded_edge(const TransportEdge& edge) const {
        return naval_blockaded_edge(edge,spatial_.spatial(),
                                    spatial_.phase_c(),diplomacy_);
    }
    // Reserve real seller stock, carrier fare and G edge capacity before
    // autonomous merchants make competing Stage1 purchases that same day.
    void reserve_daily_cargo(const std::string& cargo_id,
                             const std::string& edge_id,
                             const std::string& sender,
                             const std::string& origin,
                             const std::string& good,
                             Quantity quantity,
                             std::int32_t day,
                             std::int32_t days) {
        at(1);
        require(day>0&&days>=28&&days<=31&&day<=days&&quantity>0&&
                !trade_.day_cargo_reservations.contains(cargo_id),
                "F_ERR_INVALID_CARGO_BOOKING");
        const auto& edge=trade_.transport_edges.at(edge_id);
        const auto& geo=spatial_.spatial();
        require(edge.enabled&&geo.regions.contains(origin)&&
                (edge.from==geo.regions.at(origin)||
                 edge.to==geo.regions.at(origin)),
                "F_ERR_ROUTE_NOT_CONNECTED");
        require(!naval_blockaded_edge(edge),
                "H_ERR_REAL_NAVAL_BLOCKADE");
        const auto key=std::make_pair(phase_c().month(),edge_id);
        const Quantity used=trade_.edge_usage[key];
        require(quantity<=daily_budget::remaining(
                    effective_edge_capacity(edge),used,day,days),
                "F_ERR_DUPLICATE_FREIGHT_CAPACITY");
        const std::string purpose="F:"+cargo_id;
        phase_c().phase_d_reserve_material(
            sender,origin,good,purpose,quantity);
        const Money fare=sender==edge.carrier?0:
                           phaseb::mul_checked(quantity,edge.freight_per_unit);
        if(fare>0)phase_c().phase_d_reserve_cash(sender,purpose,fare);
        trade_.edge_usage[key]=phaseb::add_checked(used,quantity);
        trade_.day_cargo_reservations.emplace(cargo_id,
            DayCargoReservation{edge_id,sender,origin,good,quantity,fare});
    }
    void dispatch_daily_cargo(const std::string& cargo_id,
                              const std::string& edge_id,
                              const std::string& sender,
                              const std::string& origin,
                              const std::string& destination,
                              const std::string& good,
                              Quantity quantity,
                              std::int32_t day_of_month,
                              std::int32_t days_in_month) {
        at(7);
        require(quantity>0&&days_in_month>=28&&days_in_month<=31 &&
                day_of_month>=1&&day_of_month<=days_in_month,
                "G_DAILY_INVALID_THROUGHPUT");
        const auto& edge=trade_.transport_edges.at(edge_id);
        const auto& geo=spatial_.spatial();
        const auto origin_id=geo.regions.at(origin);
        const auto destination_id=geo.regions.at(destination);
        require(edge.enabled&&
                ((edge.from==origin_id&&edge.to==destination_id) ||
                 (edge.to==origin_id&&edge.from==destination_id)),
                "G_DAILY_UNREACHABLE_DESTINATION");
        require(!naval_blockaded_edge(edge),
                "H_ERR_REAL_NAVAL_BLOCKADE");
        const auto key=std::make_pair(phase_c().month(),edge_id);
        const auto used=trade_.edge_usage[key];
        const auto capacity=daily_budget::cumulative(
            effective_edge_capacity(edge),day_of_month,days_in_month);
        const auto booked=trade_.day_cargo_reservations.find(cargo_id);
        const bool reserved=booked!=trade_.day_cargo_reservations.end();
        require(used<=capacity&&
                (reserved||quantity<=capacity-used),
                "G_DAILY_MONTHLY_CAPACITY_EXCEEDED");
        require(!cargo_id.empty()&&
                !trade_.executed.contains("DAY:"+cargo_id),
                "F_ERR_DUPLICATE_DAILY_DISPATCH");
        const Money freight=sender==edge.carrier?0:
            phaseb::mul_checked(quantity,edge.freight_per_unit);
        if(reserved) {
            const auto& entry=booked->second;
            require(entry.edge==edge_id&&entry.sender==sender&&
                    entry.origin==origin&&entry.good==good&&
                    entry.quantity==quantity&&entry.freight==freight,
                    "F_ERR_RESERVED_ROUTE_DISAGREES_WITH_DISPATCH");
            phase_c().phase_g_release_reserved_goods(
                sender,origin,good,"F:"+cargo_id,quantity);
            if(freight>0)
                phase_c().phase_d_release_cash(sender,"F:"+cargo_id,freight);
        }
        if(freight>0)
            phase_c().pay(sender,edge.carrier,freight);
        phase_c().phase_time_dispatch(cargo_id,sender,origin,good,quantity);
        trade_.executed.insert("DAY:"+cargo_id);
        if(reserved)trade_.day_cargo_reservations.erase(booked);
        else trade_.edge_usage[key]=phaseb::add_checked(used,quantity);
        ++trade_.revision;
    }

private:
    friend class vic25::daily::World;
    // An optional supply booking can become blocked after Stage1. Release
    // only its own exact holds; explicit dispatch still uses the strict path.
    void cancel_blockaded_daily_cargo(const std::string& id) {
        at(7);
        const auto reserved=trade_.day_cargo_reservations.find(id);
        require(reserved!=trade_.day_cargo_reservations.end()&&
                naval_blockaded_edge(trade_.transport_edges.at(reserved->second.edge)),
                "F_ERR_CARGO_CANCELLATION_NOT_BLOCKADED");
        const auto& entry=reserved->second;
        auto usage=trade_.edge_usage.find({phase_c().month(),entry.edge});
        require(usage!=trade_.edge_usage.end()&&usage->second>=entry.quantity,
                "F_ERR_MISSING_BOOKED_FREIGHT_CAPACITY");
        phase_c().phase_g_release_reserved_goods(entry.sender,entry.origin,
            entry.good,"F:"+id,entry.quantity);
        if(entry.freight>0)
            phase_c().phase_d_release_cash(entry.sender,"F:"+id,entry.freight);
        usage->second-=entry.quantity;
        if(usage->second==0)trade_.edge_usage.erase(usage);
        trade_.day_cargo_reservations.erase(reserved);
    }

public:
    void propose_daily_treaty(const std::string& id,
                              const std::string& a,const std::string& b,
                              const std::string& good,const std::string& prime,
                              std::int64_t today,std::int64_t effective_day) {
        at(9);
        require(!id.empty()&&!a.empty()&&!b.empty()&&a!=b&&
                !good.empty()&&effective_day>today&&
                !diplomacy_.treaties.contains(id)&&
                !diplomacy_.daily_treaties.contains(id),
                "H_DAILY_INVALID_PROPOSAL");
        leader(phase_c(),a,prime);
        (void)phase_c().government(b);
        allow_foreign_policy(a);
        diplomacy_.daily_treaties.emplace(id,DailyTreaty{
            id,a,b,good,today,effective_day,true,false,false});
        ++diplomacy_.revision;
    }
    void ratify_daily_treaty(const std::string& id,
                             const std::string& country,
                             const std::string& prime) {
        at(9);
        auto& treaty=diplomacy_.daily_treaties.at(id);
        require(country==treaty.country_a||country==treaty.country_b,
                "H_DAILY_INVALID_PARTY");
        leader(phase_c(),country,prime);
        allow_foreign_policy(country);
        bool& approval=(country==treaty.country_a)?
                        treaty.approved_a:treaty.approved_b;
        require(!approval,"H_DAILY_DUPLICATE_RATIFICATION");
        approval=true;
        diplomacy_.schedule_daily_treaty_if_ready(treaty);
        ++diplomacy_.revision;
    }
    [[nodiscard]] std::int64_t legal_import_tariff_ceiling(
            const std::string& importer) {
        const auto& c=phase_c();
        return c.p2_rule(importer,importer,
            phasec::P2ClauseKind::maximum_import_tariff_ppm)
            .value_or(1'000'000);
    }
    // P0 may decline to generate an unauthorized automatic action.
    // Actual explicit tariff commands retain their strict checks.
    [[nodiscard]] bool automatic_tariff_authorized(
            const std::string& importer,const std::string& prime) {
        const auto& c=phase_c();
        return !prime.empty()&&c.has_government(importer)&&
               c.government(importer).prime_minister==prime&&
               retains_foreign_policy(importer);
    }
    // When an effective P2 statute lowers the legal ceiling, pre-existing
    // tariff commands remain historical but cannot keep applying an unlawful
    // higher rate. This is a policy projection, not tax revenue creation.
    void enforce_p2_tariff_ceiling() {
        at(0);
        for(auto& [key,tariff]:diplomacy_.tariffs) {
            const auto limit=legal_import_tariff_ceiling(key.first);
            if(tariff.ppm>limit) {
                tariff.ppm=limit;
                ++diplomacy_.revision;
            }
        }
    }
    // Time-specific, authenticated policy using the canonical H tariff
    // registry. Existing monthly adopt_tariff() keeps its old semantics.
    void adopt_tariff_daily(const std::string& command,
                            const std::string& importer,
                            const std::string& good,std::int64_t ppm,
                            const std::string& authorized_prime) {
        at(0);
        require(!command.empty()&&!importer.empty()&&!good.empty()&&
                ppm>=0&&ppm<=1'000'000 &&
                !diplomacy_.commands.contains("DAY_TARIFF:"+command),
                "H_ERR_DAILY_TARIFF_POLICY");
        leader(phase_c(),importer,authorized_prime);
        allow_foreign_policy(importer);
        require(ppm<=legal_import_tariff_ceiling(importer),
                "P2 current tariff law forbids excessive import duties");
        diplomacy_.commands.insert("DAY_TARIFF:"+command);
        diplomacy_.tariffs[{importer,good}]={importer,good,ppm};
        ++diplomacy_.revision;
    }
    void adopt_tariff(const std::string& command, const std::string& importer,
                      const std::string& good, std::int64_t ppm,
                      const std::string& authorized_prime) {
        at(9);
        require(!command.empty() && !good.empty() && ppm >= 0 &&
                ppm <= 1'000'000 && !diplomacy_.commands.contains(command),
                "H_ERR_TARIFF_POLICY");
        leader(phase_c(), importer, authorized_prime);
        allow_foreign_policy(importer);
        require(ppm<=legal_import_tariff_ceiling(importer),
                "P2 legal tariff ceiling exceeded");
        // A tariff adopted now has no effect on earlier trades. Pilot policies
        // are carried as next-month schedule by the pending tariff table.
        diplomacy_.commands.insert(command);
        diplomacy_.scheduled_tariffs.push_back({phase_c().month()+1, importer, good, ppm});
        ++diplomacy_.revision;
    }

    void propose_tariff_treaty(const std::string& id,
                               const std::string& a, const std::string& b,
                               const std::string& good,
                               const std::string& a_prime) {
        at(9);
        require(!id.empty() && !good.empty() && a != b &&
                !diplomacy_.treaties.contains(id),
                "H_ERR_INVALID_TREATY");
        leader(phase_c(), a, a_prime);
        allow_foreign_policy(a);
        diplomacy_.treaties.emplace(id,Treaty{id,a,b,good,phase_c().month(),
                               phase_c().month()+1,true,false,false});
        ++diplomacy_.revision;
    }
    void ratify_treaty(const std::string& id, const std::string& country,
                       const std::string& prime) {
        at(9);
        auto& treaty = diplomacy_.treaties.at(id);
        leader(phase_c(), country, prime);
        allow_foreign_policy(country);
        require(!treaty.active && (country==treaty.country_a ||
                  country==treaty.country_b), "H_ERR_INVALID_RATIFICATION");
        bool& approved = country==treaty.country_a ?
                         treaty.ratified_a : treaty.ratified_b;
        require(!approved, "H_ERR_DUPLICATE_RATIFICATION");
        approved = true;
        treaty.ratifications.insert(country);
        treaty.effective_month = std::max(treaty.effective_month,
                                         phase_c().month()+1);
        queue_package_effects_if_ratified(treaty);
        ++diplomacy_.revision;
    }
    void establish_protectorate(const std::string& id,
                                 const std::string& principal,
                                 const std::string& dependent,
                                 const std::string& principal_prime,
                                 const std::string& dependent_prime) {
        at(9);
        require(!id.empty() && principal!=dependent &&
                !diplomacy_.protectorates.contains(id),
                "H_ERR_INVALID_PROTECTORATE");
        leader(phase_c(),principal,principal_prime);
        leader(phase_c(),dependent,dependent_prime);
        diplomacy_.protectorates.emplace(id,Protectorate{id,principal,dependent,
                                             phase_c().month()+1,false,true});
        ++diplomacy_.revision;
    }
    void create_organization(const std::string& id,
                             const std::set<std::string>& founders,
                             Money dues, const std::map<std::string,std::string>& primes) {
        at(9);
        require(!id.empty() && founders.size()>=2 && dues>=0 &&
                !diplomacy_.organizations.contains(id),
                "H_ERR_INVALID_ORGANIZATION");
        for (const auto& country:founders) {
            leader(phase_c(),country,primes.at(country));
            allow_foreign_policy(country);
        }
        // The treasury must be a genuine, pre-seeded C economic actor.
        if (dues>0) (void)phase_c().cash("ORG:"+id);
        diplomacy_.organizations.emplace(id,Organization{id,founders,
                             phase_c().month()+1,dues,false,{}});
        ++diplomacy_.revision;
    }
    void pay_dues(const std::string& id, const std::string& member,
                  Money amount) {
        at(5);
        auto& org=diplomacy_.organizations.at(id);
        require(org.active && org.members.contains(member) &&
                amount>0 && org.dues_per_member>0,
                "H_ERR_INVALID_CONTRIBUTION");
        auto& total=org.paid[{phase_c().month(),member}];
        require(total<=org.dues_per_member &&
                amount<=org.dues_per_member-total,
                "H_ERR_CONTRIBUTION_OVERPAY");
        phase_c().pay(phase_c().country_financial_wallet(member),
                      "ORG:"+id,amount);
        total=phaseb::add_checked(total,amount);
        ++diplomacy_.revision;
    }
    void link_reparation_treaty(const std::string& id,
                               const std::string& payer,
                               const std::string& recipient, Money amount,
                               const std::string& prime) {
        at(9);
        leader(phase_c(),payer,prime);
        require(!diplomacy_.reparation_links.contains(id),
                "H_ERR_DUPLICATE_REPARATION");
        phase_c().sign_reparation_treaty(id,
            phase_c().country_financial_wallet(payer),
            phase_c().country_financial_wallet(recipient),amount);
        diplomacy_.reparation_links.insert(id);
        ++diplomacy_.revision;
    }
    void pay_reparation(const std::string& id, Money amount) {
        at(5);
        require(diplomacy_.reparation_links.contains(id),
                "H_ERR_UNKNOWN_REPARATION");
        phase_c().pay_reparation(id,amount);
    }
    void open_crisis(const std::string& id, Id province,
                     const std::string& claimant,
                     const std::string& respondent,
                     const std::string& claimant_prime) {
        at(9);
        require(!id.empty() && !diplomacy_.crises.contains(id) &&
                spatial_.spatial().provinces.contains(province),
                "H_ERR_INVALID_CRISIS");
        leader(phase_c(),claimant,claimant_prime);
        const auto& claims=spatial_.spatial().claims;
        require(claims.contains(province) &&
                claims.at(province).contains(claimant) &&
                phase_c().sovereignty(spatial_.spatial().provinces.at(province).region)
                    ==respondent && claimant!=respondent,
                "H_ERR_MISSING_UNDERLYING_DISPUTE");
        // Only initiating a new external confrontation is constrained.
        // Existing claims and crises, defense and mediation stay independent.
        require(phase_c().p2_modifier_ppm(
                    claimant,"country_disallow_aggressive_plays_bool")==0,
                "H_ERR_AGGRESSIVE_PLAYS_PROHIBITED");
        diplomacy_.crises.emplace(id,Crisis{id,claimant,respondent,"",province,
                                  phase_c().month()+1,CrisisStatus::scheduled});
        ++diplomacy_.revision;
    }
    void mediate_crisis(const std::string& id,
                        const std::string& mediator,
                        const std::string& mediator_prime) {
        at(9);
        leader(phase_c(),mediator,mediator_prime);
        auto& crisis=diplomacy_.crises.at(id);
        require(crisis.status==CrisisStatus::active &&
                mediator!=crisis.claimant && mediator!=crisis.respondent,
                "H_ERR_INVALID_MEDIATOR");
        crisis.mediator=mediator;
        crisis.status=CrisisStatus::mediation;
        ++diplomacy_.revision;
    }
    void resolve_crisis_without_war(const std::string& id,
                        const std::string& claimant_prime,
                        const std::string& respondent_prime) {
        at(9);
        auto& crisis=diplomacy_.crises.at(id);
        require(crisis.status==CrisisStatus::mediation,
                "H_ERR_CRISIS_NOT_IN_MEDIATION");
        leader(phase_c(),crisis.claimant,claimant_prime);
        leader(phase_c(),crisis.respondent,respondent_prime);
        crisis.status=CrisisStatus::settled; // No E title/war transaction.
        ++diplomacy_.revision;
    }
    void record_recognition(const std::string& from, const std::string& to,
                            const std::string& prime) {
        at(9);
        leader(phase_c(),from,prime);
        (void)phase_c().government(to);
        require(from!=to,"H_ERR_INVALID_RECOGNITION");
        for(const auto& r:diplomacy_.recognitions)
            require(!(r.recognizer==from&&r.recognized==to),
                    "H_ERR_DUPLICATE_RECOGNITION");
        diplomacy_.recognitions.push_back({from,to,phase_c().month()+1});
        ++diplomacy_.revision;
    }

    void plan_autonomous_trade();
    void plan_market_discovery();
    void register_standing_route_stock_target(const std::string& route,Quantity target) {
        at(1);
        require(day_of_month_>0&&target>0&&trade_.routes.contains(route)&&
                standing_route_stock_targets_.try_emplace(route,target).second,
                "G_ERR_INVALID_STANDING_ROUTE_TARGET");
    }
    void register_production_input_need(
            const std::string& trader,const std::string& region,
            const std::string& good,Quantity units,Money ceiling,Money payroll) {
        at(1);
        require(units>0&&ceiling>0&&payroll>0&&
                phase_c().has_market(region,good),
                "G_ERR_INVALID_PRODUCTION_INPUT_NEED");
        // Do not aggregate forecasts for unrelated factories on one cash
        // account. Keep the first selected recipe in deterministic ID order.
        production_input_needs_.try_emplace(
            {trader,region,good},ProductionInputNeed{units,ceiling,payroll});
    }
    void register_daily_merchant(MerchantOffice office) {
        at(1);
        require(!office.trader.empty()&&!office.market_region.empty()&&
                office.maximum_daily_units>0&&
                office.minimum_cash_reserve>=0&&
                office.minimum_margin_ppm>=0&&
                office.minimum_margin_ppm<=1'000'000&&
                phase_c().has_actor(office.trader)&&
                !phase_c().firm_bankrupt(office.trader)&&
                spatial_.spatial().regions.contains(office.market_region),
                "G_ERR_INVALID_MERCHANT_OFFICE");
        trade_.daily_merchant_offices.push_back(std::move(office));
    }
    void execute_autonomous_trade();
    void settle_due_daily_trade_cargo() {
        at(0);
        if(day_index_<0)return;
        const auto& geo=spatial_.spatial();
        for(auto it=trade_.daily_shipments.begin();
            it!=trade_.daily_shipments.end();) {
            auto& cargo=it->second;
            if(cargo.at_hub||cargo.arrival_day>day_index_) {
                ++it;continue;
            }
            if(cargo.path_edges.empty()) {
                // A saved 0.4-0.6 single-leg cargo remains byte-compatible.
                phase_c().phase_time_arrive(cargo.id,cargo.buyer,
                    cargo.destination,cargo.good,cargo.quantity,cargo.loss);
                acknowledge_daily_cargo_arrival(cargo.id,cargo.quantity,cargo.loss);
                it=trade_.daily_shipments.erase(it);
                continue;
            }
            require(cargo.hop_index<cargo.path_edges.size(),
                    "G_ERR_INVALID_CURRENT_INTERMODAL_HOP");
            const auto& edge=trade_.transport_edges.at(
                cargo.path_edges[cargo.hop_index]);
            const auto hub=geo.provinces.at(edge.to).region;
            const bool final=cargo.hop_index+1==cargo.path_edges.size();
            phase_c().phase_time_arrive(cargo.current_leg_id,
                final?cargo.buyer:"TRANSIT:HUB:"+cargo.id,
                hub,cargo.good,cargo.quantity,final?cargo.loss:0);
            if(final) {
                acknowledge_daily_cargo_arrival(
                    cargo.id,cargo.quantity,cargo.loss);
                it=trade_.daily_shipments.erase(it);
            } else {
                cargo.at_hub=true;
                cargo.hub_region=hub;
                ++trade_.revision;
                ++it;
            }
        }
    }
    // Later legs use only goods actually at the hub, current-day available
    // carrier capacity and real buyer cash. Congestion keeps the lot at the
    // real transit hub; no automatic teleport or pre-charged future carrier.
    void dispatch_pending_trade_hops() {
        at(7);
        if(day_index_<0||day_of_month_<=0)return;
        const auto& geo=spatial_.spatial();
        auto& c=phase_c();
        const std::function<bool(const TransportEdge&)> available=
            [this](const TransportEdge& e) {return !naval_blockaded_edge(e);};
        for(auto& [id,cargo]:trade_.daily_shipments) {
            if(!cargo.at_hub||cargo.path_edges.empty()||
               cargo.hop_index+1>=cargo.path_edges.size())continue;
            std::string edge_id=cargo.path_edges[cargo.hop_index+1];
            // Some railroads, carriers and seaways cease operation while
            // the lot is moving between hubs. Find another actual grounded
            // route from its *current real inventory location*, never
            // teleport it to an invented intermediate node.
            const auto ready=[&](const TransportEdge& edge)->bool {
                return edge.enabled&&edge.transit_days>0&&
                    geo.provinces.at(edge.from).region==cargo.hub_region&&
                    (edge.valid_from_month<0||
                        c.month()>=edge.valid_from_month)&&
                    (edge.valid_through_month<0||
                        c.month()<=edge.valid_through_month)&&available(edge);
            };
            if(!ready(trade_.transport_edges.at(edge_id))) {
                if(!geo.regions.contains(cargo.hub_region)||
                   !geo.regions.contains(cargo.destination))continue;
                const std::function<Quantity(const TransportEdge&)> cap=
                    [this](const TransportEdge& e) {
                        return effective_edge_capacity(e);
                    };
                const auto alternate=quote_daily_freight_path(
                    trade_,geo.regions.at(cargo.hub_region),
                    geo.regions.at(cargo.destination),c.month(),
                    day_of_month_,days_in_month_,nullptr,true,nullptr,&cap,
                    false,cargo.quantity,&available,&cargo.buyer,
                    FreightDeparture::InTransitHub);
                if(!alternate||alternate->edges.empty()||
                   alternate->capacity<cargo.quantity)continue;
                cargo.path_edges.resize(cargo.hop_index+1);
                cargo.path_edges.insert(cargo.path_edges.end(),
                    alternate->edges.begin(),alternate->edges.end());
                edge_id=cargo.path_edges[cargo.hop_index+1];
                ++trade_.revision;
            }
            const auto& edge=trade_.transport_edges.at(edge_id);
            if(!ready(edge))continue;
            const auto key=std::make_pair(c.month(),edge_id);
            const Quantity used=trade_.edge_usage[key];
            const Quantity free=daily_budget::remaining(
                effective_edge_capacity(edge),used,
                day_of_month_,days_in_month_);
            if(free<cargo.quantity)continue;
            const Money price=phaseb::mul_checked(
                cargo.quantity,edge.freight_per_unit);
            if(edge.carrier!=cargo.buyer&&
               c.phase_d_cash_available(cargo.buyer)<price)
                continue;
            if(c.stock("TRANSIT:HUB:"+id,cargo.hub_region,
                       cargo.good)<cargo.quantity)
                continue;
            const auto next_leg=id+":H"+std::to_string(cargo.hop_index+1);
            if(trade_.executed.contains("DAY:"+next_leg))continue;
            if(price>0&&edge.carrier!=cargo.buyer)
                c.pay(cargo.buyer,edge.carrier,price);
            c.phase_time_dispatch(next_leg,"TRANSIT:HUB:"+id,
                                  cargo.hub_region,cargo.good,cargo.quantity);
            trade_.executed.insert("DAY:"+next_leg);
            trade_.edge_usage[key]=phaseb::add_checked(used,cargo.quantity);
            ++cargo.hop_index;
            cargo.current_leg_id=next_leg;
            cargo.hub_region.clear();
            cargo.at_hub=false;
            cargo.arrival_day=phaseb::add_checked(
                day_index_,edge.transit_days);
            ++trade_.revision;
        }
    }
    [[nodiscard]] bool verified_day_route(const PathQuote& path)const {
        if(path.edges.empty())return false;
        for(const auto& id:path.edges)
            if(trade_.transport_edges.at(id).transit_days<=0)return false;
        return true;
    }
    void propose_treaty_package(const std::string& id,
             const std::set<std::string>& parties,
             std::vector<TreatyClause> clauses,
             const std::string& proposer,const std::string& prime);
    void ratify_package_member(const std::string& id,
             const std::string& country,const std::string& prime);
    void terminate_treaty(const std::string& id,
             const std::string& requesting_country,const std::string& prime);
    void configure_organization(const std::string& id,
             OrganizationRule rule,const std::string& proposing_prime);
    void hold_organization_vote(const std::string& org,const std::string& id,
             const std::string& subject,
             const std::map<std::string,VoteChoice>& ballots,
             const std::string& proposer,const std::string& prime);
    void admit_organization_member(const std::string& org,
             const std::string& member,const std::string& decision,
             const std::string& applicant_prime);
    void leave_organization(const std::string& org,
             const std::string& member,const std::string& prime);
    void fund_cultural_exchange(const std::string& id,
             const std::string& sponsor,const std::string& recipient,
             Money amount,const std::string& sponsor_prime);
    void dispatch_military_assistance(const std::string& id,
             const std::string& donor,const std::string& recipient,
             const std::string& good,Id origin,Id destination,
             Quantity amount,Money reference_unit_value,Month duration,
             const std::string& donor_prime);
    void submit_crisis_position(const std::string& crisis,
             const std::string& actor,const std::string& stance,
             bool conditional,const std::string& prime);
    void offer_crisis_compromise(const std::string& crisis,
             CrisisProposal proposal,const std::string& prime);
    void respond_crisis_offer(const std::string& crisis,
             const std::string& proposal,const std::string& actor,
             bool accept,const std::string& prime);
    void freeze_crisis(const std::string& crisis,
             const std::string& claimant_prime,const std::string& respondent_prime);
    void disburse_treaty_aid(const std::string& treaty,
             const std::string& term,Money amount);
    void create_trade_contract(TradeContract c);
    void offer_trade_credit(CreditFacility credit);
    [[nodiscard]] bool trade_credit_collateral_available(
        const std::string& id,Quantity keep_free=0);
    void draw_trade_credit(const std::string& id, Money amount);
    void repay_trade_credit(const std::string& id, Money amount);
    void insure_cargo(CargoInsurance policy);
    void exchange_currencies(const std::string& a, const std::string& b,
                             const std::string& sold, Money sold_amount,
                             const std::string& bought, Money bought_amount);
    // All provable disputed provinces of a belligerent pair are potential
    // active fronts of the same war. Derive them from the single authoritative
    // E claim and C sovereignty registries, not duplicated H front markers.
    [[nodiscard]] std::vector<std::string> war_front_regions(
            const WarState& war) {
        const auto& geo=spatial_.spatial();
        const auto& c=phase_c();
        std::set<std::string> real_fronts;
        const auto underlying=diplomacy_.crises.find(war.crisis);
        if(underlying!=diplomacy_.crises.end()&&
           geo.provinces.contains(underlying->second.province))
            real_fronts.insert(geo.provinces.at(
                underlying->second.province).region);
        for(const auto& [province,claimants]:geo.claims) {
            if(!geo.provinces.contains(province))continue;
            const auto& region=geo.provinces.at(province).region;
            const auto& owner=c.sovereignty(region);
            if((owner==war.defender&&claimants.contains(war.attacker))||
               (owner==war.attacker&&claimants.contains(war.defender)))
                real_fronts.insert(region);
        }
        // Frontlines emerge from CURRENT opposed military control across
        // genuine E land borders, including reversals and occupied land.
        // No second war-front territory registry is written or serialized.
        for(const auto& [id,province]:geo.provinces) {
            (void)id;
            const auto& holder=c.military_control(province.region);
            if(holder!=war.attacker&&holder!=war.defender)continue;
            const auto& opposite=holder==war.attacker?
                                 war.defender:war.attacker;
            for(const auto neighbor:province.neighbors) {
                const auto next=geo.provinces.find(neighbor);
                if(next==geo.provinces.end())continue;
                if(c.military_control(next->second.region)!=opposite)
                    continue;
                real_fronts.insert(province.region);
                real_fronts.insert(next->second.region);
            }
        }
        return {real_fronts.begin(),real_fronts.end()};
    }

    // War starts only from a recorded unresolved crisis backed by actual
    // opposed, deployed and armed units at its documented disputed province.
    // No abstract belligerence points, free armies or automatic claims.
    bool begin_war_from_crisis(const std::string& crisis_id,
                              const std::string& claimant,
                              const std::string& prime) {
        at(9);
        auto it=diplomacy_.crises.find(crisis_id);
        if(it==diplomacy_.crises.end()||day_index_<0)return false;
        auto& crisis=it->second;
        if(crisis.claimant!=claimant||
           (crisis.status!=CrisisStatus::active &&
            crisis.status!=CrisisStatus::escalated)||
           diplomacy_.wars.contains("WAR:"+crisis_id))
            return false;
        leader(phase_c(),claimant,prime);
        allow_foreign_policy(claimant);
        const auto& geographical=spatial_.spatial();
        if(!geographical.provinces.contains(crisis.province))return false;
        const auto& front=geographical.provinces.at(crisis.province).region;
        bool claimant_ready=false,respondent_ready=false;
        // Co-located opposing armies are not required to declare an
        // international war. Both sides may be on adjacent real provinces.
        std::set<std::string> mobilization_area{front};
        for(const auto neighbor:geographical.provinces.at(crisis.province).neighbors)
            if(geographical.provinces.contains(neighbor))
                mobilization_area.insert(
                    geographical.provinces.at(neighbor).region);
        for(const auto& [unit,deployment]:phase_c().army_deployments()) {
            if(!mobilization_area.contains(deployment.region)||
               phase_c().military_service_branch(unit)!=
                   phasec::MilitaryServiceBranch::army||
               phase_c().p5_guerrilla_is_insurgent_unit(unit)||
               !phase_c().military_readiness(
                   unit,deployment.region).combat_capable())
                continue;
            if(deployment.country==claimant)claimant_ready=true;
            if(deployment.country==crisis.respondent)respondent_ready=true;
        }
        if(!claimant_ready||!respondent_ready)return false;
        (void)phase_c().government(crisis.respondent);
        const auto id="WAR:"+crisis_id;
        diplomacy_.wars.emplace(id,WarState{
            id,crisis_id,claimant,crisis.respondent,day_index_,-1,-1,true,false});
        // Real armed escalation of an existing territorial claim incurs
        // the 1.15 state-goal baseline of one point. Full GDP/population
        // weights require the source-complete state/world GDP and remain
        // separate from this backed one-time war event.
        record_infamy("H:WAR-GOAL:"+crisis_id,claimant,id,1'000'000);
        crisis.status=CrisisStatus::escalated;
        ++diplomacy_.revision;
        return true;
    }
    void march_army_for_front(const std::string& war_id,
                              const std::string& unit,
                              const std::string& destination) {
        at(10);
        const auto& war=diplomacy_.wars.at(war_id);
        const auto& c=phase_c();
        const auto& deployment=c.army_deployments().at(unit);
        require(war.active&&!war.armistice &&
                (deployment.country==war.attacker||
                 deployment.country==war.defender) &&
                c.active_strength(unit)>0&&
                c.military_service_branch(unit)==
                    phasec::MilitaryServiceBranch::army&&
                !c.p5_guerrilla_is_insurgent_unit(unit),
                "H_ERR_UNAUTHORIZED_ARMY_WAR_MARCH");
        const auto opponent=deployment.country==war.attacker?
                            war.defender:war.attacker;
        const auto& control=c.military_control(destination);
        const auto& title=c.sovereignty(destination);
        // The adjacent destination must be controlled by one belligerent.
        // Never cross neutral land without a separate actual access treaty.
        require(control==deployment.country||
                (control==opponent&&
                 (title==opponent||title==deployment.country)),
                "H_ERR_UNLAWFUL_FOREIGN_MILITARY_MOVE");
        const auto ammunition=std::min<Quantity>(
            c.active_strength(unit),
            c.stock(unit,deployment.region,"ammunition"));
        // A disarmed army may retreat into friendly land, but cannot
        // execute an offensive march into the enemy's position.
        require(ammunition>0||control==deployment.country,
                "H_ERR_ARMY_UNSUPPLIED_ATTACK");
        spatial_.march_unit_adjacent(unit,destination,ammunition);
    }
    void record_actual_war_engagement(const std::string& id) {
        at(10);
        auto& war=diplomacy_.wars.at(id);
        require(war.active&&day_index_>=war.started_day,
                "H_ERR_NO_ACTIVE_WAR_FRONT");
        war.last_combat_day=day_index_;
        ++diplomacy_.revision;
    }
    // A ratified, effective ceasefire pauses combat; only an explicit peace
    // settlement clause terminates the war permanently. Neither transfers
    // provinces nor creates payments: those require their own C/E treaty acts.
    void reconcile_war_treaties() {
        at(0);
        if(day_index_<0)return;
        for(auto& [id,war]:diplomacy_.wars) {
            (void)id;
            if(war.ended_day>=0)continue;
            bool ceasefire=false,peace=false;
            for(const auto& [treaty_id,t]:diplomacy_.treaties) {
                (void)treaty_id;
                if(!t.active)continue;
                // Ratified older unbound terms cannot grant scope by country
                // pair alone. Only this known conflict may be paused or ended.
                for(const auto& clause:t.clauses) {
                    if(clause.war_id!=war.id||
                       !war_term_signatories_match(clause,war)||
                       clause.effective>phase_c().month()||
                       (clause.expires>=0&&clause.expires<phase_c().month()))
                        continue;
                    if(clause.kind==ClauseKind::ceasefire)ceasefire=true;
                    if(clause.kind==ClauseKind::peace_settlement)peace=true;
                }
            }
            if(peace) {
                war.active=false;war.armistice=false;war.ended_day=day_index_;
                ++diplomacy_.revision;
            } else if(war.active==ceasefire || war.armistice!=ceasefire) {
                war.active=!ceasefire;
                war.armistice=ceasefire;
                ++diplomacy_.revision;
            }
        }
    }
    void advance_legal_state() {
        at(0);
        for(const auto& rule:diplomacy_.scheduled_tariffs) {
            if(rule.effective<=phase_c().month()) {
                diplomacy_.tariffs[{rule.importer,rule.good}] =
                    {rule.importer,rule.good,rule.ppm};
                ++diplomacy_.revision;
            }
        }
        std::erase_if(diplomacy_.scheduled_tariffs,[&](const PendingTariff& rule){
            return rule.effective<=phase_c().month();
        });
        std::erase_if(trade_.edge_usage,[&](const auto& kv){
            return kv.first.first<phase_c().month();
        });
        std::erase_if(diplomacy_.quota_used,[&](const auto& kv){
            return std::get<3>(kv.first)<phase_c().month();
        });
        for(auto& [id,t]:diplomacy_.treaties) {
            (void)id;
            if(jointly_approved_treaty_termination(t)) {
                // The distinct unanimous termination signatures persist after
                // consuming the pending flag. Original ratification is not a
                // new offer and must never reactivate this treaty.
                if(t.active||t.pending_termination) {
                    t.active=false;
                    t.pending_termination=false;
                    ++diplomacy_.revision;
                }
                continue;
            }
            const bool fully_ratified=t.parties.empty()?
                               (t.ratified_a&&t.ratified_b):
                               std::all_of(t.parties.begin(),t.parties.end(),
                                 [&](const std::string& p){
                                     return t.ratifications.contains(p);
                                 });
            if(!t.active && fully_ratified &&
               t.effective_month<=phase_c().month()){
                t.active=true;
                ++diplomacy_.revision;
            }
        }
        for(auto& [id,o]:diplomacy_.organizations) {
            (void)id;
            if(!o.active && o.effective_month<=phase_c().month() &&
               o.members.size()>=2) {
                o.active=true;
                ++diplomacy_.revision;
            }
            if(auto pending=o.pending_admissions.find(phase_c().month());
               pending!=o.pending_admissions.end()) {
                o.members.insert(pending->second.begin(),pending->second.end());
                o.pending_admissions.erase(pending);
                ++diplomacy_.revision;
            }
            if(auto pending=o.pending_exits.find(phase_c().month());
               pending!=o.pending_exits.end()) {
                for(const auto& member:pending->second)o.members.erase(member);
                o.pending_exits.erase(pending);
                if(o.members.size()<2)o.active=false;
                ++diplomacy_.revision;
            }
        }
        for(auto& [id,p]:diplomacy_.protectorates) {
            (void)id;
            if(!p.active && p.effective_month<=phase_c().month()){
                p.active=true;
                ++diplomacy_.revision;
            }
        }
        for(auto& [id,c]:diplomacy_.crises) {
            (void)id;
            if(c.status==CrisisStatus::scheduled &&
               c.effective_month<=phase_c().month()){
                c.status=CrisisStatus::active;
                ++diplomacy_.revision;
            }
        }
    }
};

class World {
    friend struct SnapshotCodec;
    friend struct vic25::daily::SnapshotCodec;
public:
    using Task=std::function<void(Stage&)>;
    using Plan=std::array<std::vector<Task>,12>;
private:
    phasee::World core_;
    TradeState trade_;
    DiplomacyState diplomacy_;
    void resume_legacy_daily_infamy(std::int64_t previous_day) {
        // The older outer date could skip native H work. Historical inputs
        // are unavailable: preserve saved balances, carry and all events.
        for(auto& [country,record]:diplomacy_.infamy) {
            (void)country;
            if(record.has_decay_work()&&record.last_day>=0&&record.last_day<previous_day)
                record.last_day=previous_day;
        }
    }
    void check(const TradeState& g, const DiplomacyState& h,
               const phasee::SpatialStage& s) const {
        for(const auto& [id,r]:g.routes) {
            require(!id.empty() && r.id==id && r.maximum_quantity>0 &&
                    s.spatial().provinces.contains(r.origin) &&
                    s.spatial().provinces.contains(r.destination),
                    "G_ERR_INVALID_ROUTE");
        }
        for(const auto& [id,t]:h.treaties) {
            require(id==t.id && t.country_a!=t.country_b &&
                    t.effective_month>t.agreed_month &&
                    (!t.active || (t.ratified_a&&t.ratified_b))&&
                    (!t.pending_termination||
                        (t.active&&jointly_approved_treaty_termination(t)))&&
                    (!t.active||t.pending_termination||
                        !jointly_approved_treaty_termination(t)),
                    "H_ERR_TREATY_INVARIANT");
            for(const auto& clause:t.clauses) {
                if(clause.war_id.empty())continue; // older unbound terms are inert
                const auto war=h.wars.find(clause.war_id);
                require(is_war_treaty_term(clause.kind)&&war!=h.wars.end()&&
                        war_term_signatories_match(clause,war->second)&&
                        t.parties.contains(clause.obligor)&&
                        t.parties.contains(clause.beneficiary)&&
                        (!t.active||std::all_of(t.parties.begin(),t.parties.end(),
                             [&](const auto& party){return t.ratifications.contains(party);})),
                        "H_ERR_WAR_TREATY_SCOPE");
            }
        }
        for(const auto& [id,o]:h.organizations)
            require(id==o.id && (!o.active||o.members.size()>=2) &&
                    o.dues_per_member>=0,"H_ERR_ORGANIZATION_INVARIANT");
        for(const auto& [id,c]:h.crises)
            require(id==c.id && s.spatial().provinces.contains(c.province),
                    "H_ERR_CRISIS_INVARIANT");
        for(const auto& [id,war]:h.wars)
            require(id==war.id&&h.crises.contains(war.crisis)&&
                    war.attacker!=war.defender&&
                    war.started_day>=0&&war.last_combat_day>=-1&&
                    war.ended_day>=-1&&
                    (war.ended_day<0||!war.active),
                    "H_ERR_WAR_RECORD_INVARIANT");
        require(h.infamy_events.size()<=1'000'000&&
                h.infamy.size()<=100'000&&
                h.infamy_ids.size()==h.infamy_events.size(),
                "H Infamy history or identity mismatch");
        for(const auto& [country,record]:h.infamy)
            require(!country.empty()&&record.value_ppm>=0&&
                    record.value_ppm<=1'000'000'000&&record.carry>=0&&
                    record.carry<=366&&record.last_day>=-1,
                    "H Infamy record outside sourced game scale");
        for(const auto& [id,cargo]:g.daily_shipments) {
            require(id==cargo.id&&!id.empty()&&!cargo.buyer.empty()&&
                    !cargo.destination.empty()&&!cargo.good.empty()&&
                    cargo.quantity>0&&cargo.loss>=0&&cargo.loss<=cargo.quantity&&
                    cargo.arrival_day>0,
                    "G_ERR_NATIVE_CARGO_INVARIANT");
            if(!cargo.path_edges.empty()) {
                require(cargo.hop_index<cargo.path_edges.size()&&
                        !cargo.current_leg_id.empty()&&
                        (!cargo.at_hub||!cargo.hub_region.empty()),
                        "G_ERR_NATIVE_INTERMODAL_STATE");
                for(const auto& edge:cargo.path_edges)
                    require(g.transport_edges.contains(edge),
                            "G_ERR_NATIVE_INTERMODAL_MISSING_EDGE");
            }
        }
        require(g.pending.empty()&&g.day_cargo_reservations.empty()&&
                g.daily_merchant_offices.empty(),
                "G_ERR_UNSETTLED_RESERVATIONS");
    }
public:
    explicit World(Month starting_month=24000):core_(starting_month){}
    static World from_legacy_phase_e(phasee::World legacy) {
        World result(legacy.month());
        result.core_=std::move(legacy);
        result.validate();
        return result;
    }
    // Native day-aware H + D + E + C staged transaction. No monthly
    // autonomous merchant/price/demography processing on an ordinary day.
    phasec::AdvanceReport advance_daily(const Plan& tasks,std::int64_t day,
                                         bool first_calendar_day=false,
                                         std::int32_t day_of_month=0,
                                         std::int32_t days_in_month=0,
                                         bool final_calendar_day=false,
                                         int days_in_year=365) {
        TradeState new_trade=trade_;
        DiplomacyState new_diplomacy=diplomacy_;
        // Last committed treaty/rank state sets the day's diplomatic
        // mitigation; this avoids circular prestige/rank/Influence updates.
        std::map<std::string,std::int32_t> infamy_bonuses;
        for(const auto& [country,record]:diplomacy_.infamy) {
            if(!record.has_decay_work()||!core_.core().core().has_government(country))
                continue;
            const auto cap=diplomatic_capacity(country);
            if(cap.influence.complete)
                infamy_bonuses[country]=cap.infamy_decay_bonus_ppm;
        }
        phasee::World::Plan bridge;
        for(int n=0;n<12;++n)
            bridge[static_cast<std::size_t>(n)].push_back(
                [&,n](phasee::SpatialStage& spatial) {
                    Stage stage{spatial,new_trade,new_diplomacy,n,
                                day_of_month,days_in_month,day};
                    if(n==0){
                        if(day_of_month>0)
                            stage.phase_time_infamy_decay(day,days_in_year,
                                                          infamy_bonuses);
                        if(first_calendar_day)stage.advance_legal_state();
                        if(day_of_month>0) {
                            stage.settle_due_daily_trade_cargo();
                            stage.register_arrived_losses();
                        }
                        new_diplomacy.activate_due_daily_treaties(day);
                        stage.reconcile_war_treaties();
                    }
                    // Existing drawn liens precede new Stage1 resource plans.
                    if(n==1)stage.reserve_collateral();
                    for(const auto& fn:tasks[static_cast<std::size_t>(n)])
                        fn(stage);
                    if(day_of_month>0){
                        if(n==1){
                            stage.plan_contracts();
                            stage.plan_autonomous_trade();
                            stage.plan_market_discovery();
                        }
                        if(n==5)stage.settle_insurance_claims();
                        if(n==7){
                            stage.execute_autonomous_trade();
                            stage.dispatch_pending_trade_hops();
                            stage.pay_insurance_premiums();
                        }
                    }
                    if(n==11)check(new_trade,new_diplomacy,spatial);
                });
        static_assert(std::is_nothrow_move_assignable_v<TradeState>);
        static_assert(std::is_nothrow_move_assignable_v<DiplomacyState>);
        const auto result=core_.advance_daily(bridge,first_calendar_day,
                                               final_calendar_day,
                                               day_of_month,days_in_month);
        trade_=std::move(new_trade);
        diplomacy_=std::move(new_diplomacy);
        return result;
    }
    // Real daily Phase C events go through the same authoritative C ledger.
    // G/H autonomous trade, monthly capacity, treaty schedules and Phase B/D
    // background calculations are executed ONLY in advance() at MonthClose.
    [[nodiscard]] bool has_autonomous_daily_trade()const {
        return !trade_.routes.empty()||!trade_.contracts.empty()||
               !trade_.credit.empty()||!trade_.insurance.empty()||
               !trade_.daily_shipments.empty()||
               (!trade_.transport_edges.empty()&&
                !core_.core().core().facilities().empty());
    }
    phasec::AdvanceReport advance_daily(const phasec::IntegratedWorld::Plan& commands) {
        World staged=*this;
        const auto report=staged.core_.advance_daily(commands);
        staged.validate();
        *this=std::move(staged);
        return report;
    }
    phasee::World& seed_geography() {
        require(core_.commit_id()==0, "GH_ERR_SEED_AFTER_COMMIT");
        return core_;
    }
    void seed_route(Route r) {
        require(core_.commit_id()==0 && !r.id.empty() && !r.seller.empty() &&
                !r.buyer.empty() && r.seller!=r.buyer && !r.good.empty() &&
                r.maximum_quantity>0 && r.origin>0 && r.destination>0 &&
                (r.origin==r.destination || r.travel_months>0) &&
                core_.spatial().provinces.contains(r.origin) &&
                core_.spatial().provinces.contains(r.destination) &&
                !trade_.routes.contains(r.id),"G_ERR_INVALID_ROUTE");
        trade_.routes.emplace(r.id,std::move(r));
    }
    void seed_verified_geographic_link(std::string id,Id from,Id to,
                                       std::string mode) {
        core_.seed_geographic_link(std::move(id),from,to,std::move(mode));
    }
    void seed_transport_edge(TransportEdge edge) {
        require(core_.commit_id()==0 && !edge.id.empty() &&
                edge.from>0 && edge.to>0 && edge.from!=edge.to &&
                edge.monthly_capacity>0 && edge.freight_per_unit>=0 &&
                (edge.transit_months>0||edge.transit_days>0) &&
                edge.transit_days>=0 &&
                (edge.mode=="legacy"||edge.mode=="road"||
                 edge.mode=="rail"||edge.mode=="sea"||
                 edge.mode=="river"||edge.mode=="air")&&
                (edge.mode=="legacy"||
                 (!edge.evidence_id.empty()&&
                  edge.valid_from_month>=0&&
                  edge.valid_through_month>=edge.valid_from_month))&&
                !edge.carrier.empty() &&
                (edge.capacity_site.empty()||
                 (edge.mode!="legacy"&&edge.transit_days>0&&
                  std::none_of(trade_.transport_edges.begin(),trade_.transport_edges.end(),
                    [&](const auto& row){return row.second.capacity_site==edge.capacity_site;}))) &&
                core_.spatial().provinces.contains(edge.from) &&
                core_.spatial().provinces.contains(edge.to) &&
                !trade_.transport_edges.contains(edge.id),
                "G_ERR_INVALID_LOGISTICS_EDGE");
        const auto& a=core_.spatial().provinces.at(edge.from);
        const auto& b=core_.spatial().provinces.at(edge.to);
        bool coastal=false;
        for(Id sea:a.coastal_seas)if(b.coastal_seas.contains(sea))coastal=true;
        bool documented_link=false;
        for(const auto& [key,link]:core_.spatial().geographic_links) {
            (void)key;
            if(link.from==edge.from&&link.to==edge.to&&
               link.mode==edge.mode) {
                documented_link=true;
                break;
            }
        }
        const bool adjacent=a.neighbors.contains(edge.to);
        const bool connected=edge.mode=="legacy"?(adjacent||coastal):
            (documented_link&&(edge.mode!="road"||adjacent));
        require(connected,
                "G_ERR_UNVERIFIED_INTERMODAL_CONNECTIVITY");
        (void)core_.core().core().cash(edge.carrier);
        trade_.transport_adjacency[edge.from].push_back(edge.id);
        trade_.transport_edges.emplace(edge.id,std::move(edge));
    }
    void seed_tariff(std::string importer, std::string good,
                     std::int64_t ppm) {
        require(core_.commit_id()==0 && !importer.empty() && !good.empty() &&
                ppm>=0 && ppm<=1'000'000,"H_ERR_INVALID_TARIFF");
        diplomacy_.tariffs[{importer,good}]={importer,good,ppm};
    }
    [[nodiscard]] const phasee::World& base() const {return core_;}
    [[nodiscard]] Month month() const{return core_.month();}
    [[nodiscard]] std::uint64_t commit_id()const{return core_.commit_id();}
    [[nodiscard]] bool has_daily_infamy_decay_work() const {
        return std::any_of(diplomacy_.infamy.begin(),diplomacy_.infamy.end(),
            [](const auto& entry){ return entry.second.has_decay_work(); });
    }
    [[nodiscard]] bool has_due_daily_treaty(std::int64_t day)const {
        return diplomacy_.has_due_daily_treaty(day);
    }
    [[nodiscard]] bool has_ready_daily_commission()const {
        return core_.has_ready_daily_commission();
    }
    [[nodiscard]] const TradeState& commerce() const{return trade_;}
    [[nodiscard]] const DiplomacyState& diplomacy()const{return diplomacy_;}
    [[nodiscard]] const TradeContract& contract(const std::string& id)const{
        return trade_.contracts.at(id);
    }
    [[nodiscard]] const CargoInsurance& insurance(const std::string& id)const{
        return trade_.insurance.at(id);
    }
    [[nodiscard]] const CreditFacility& trade_credit(const std::string& id)const{
        return trade_.credit.at(id);
    }
    // National diplomatic capacity is a derived concurrent commitment flow.
    // Bilateral trade dependency (assess_influence) remains an independent
    // factual diplomatic-exposure view, never spendable influence points.
    [[nodiscard]] DiplomaticCapacityView diplomatic_capacity(
        const std::string& country)const;
    [[nodiscard]] InfamyView infamy_view(const std::string&)const;
    [[nodiscard]] InfluenceView assess_influence(const std::string& source,
                                                  const std::string& target) const;
    [[nodiscard]] CrisisAdvice advise_crisis(const std::string& id,
                                              const std::string& actor) const;
    [[nodiscard]] InfluenceView trade_influence(const std::string& source,
                                                  const std::string& target) const {
        InfluenceView view;
        if(const auto& national=base().core().core().national_economy();
           national&&(target=="A"||target=="B")){
            for(int g=0;g<aggregate::goods;++g){
                const auto& q=national->market[g];
                const auto units=target=="A"?q.imports:q.exports;
                view.target_total_imports=phaseb::add_checked(view.target_total_imports,
                    phaseb::mul_checked(units,national->trade_price(g)));
            }
            if((target=="A"&&source=="B")||(target=="B"&&source=="A"))
                view.bilateral_imports=view.target_total_imports;
        }
        for(const auto& fill:trade_.fills) {
            if(fill.buyer_country!=target ||
               fill.seller_country==target)continue;
            // Values denominated in different currencies are not additive.
            if(fill.currency!="TEST"){view.foreign_currency_excluded=true;continue;}
            view.target_total_imports=phaseb::add_checked(
                                view.target_total_imports,fill.goods_value);
            if(fill.seller_country==source)
                view.bilateral_imports=phaseb::add_checked(
                                view.bilateral_imports,fill.goods_value);
        }
        if(view.target_total_imports>0) {
            view.observed=true;
            view.trade_dependency_ppm=phaseb::mul_checked(
                view.bilateral_imports,1'000'000)/view.target_total_imports;
        }
        return view;
    }
    void validate()const{
        core_.validate();
        for(const auto& [id,t]:diplomacy_.daily_treaties)
            require(id==t.id&&!id.empty()&&
                    t.country_a!=t.country_b && !t.good.empty()&&
                    t.effective_day>t.proposed_day &&
                    (!t.active||(t.approved_a&&t.approved_b)),
                    "H_DAILY_TREATY_INVARIANT");
        for(const auto& [id,t]:diplomacy_.treaties)
            require(id==t.id && (!t.active||
              (t.parties.empty()?(t.ratified_a&&t.ratified_b):
                std::all_of(t.parties.begin(),t.parties.end(),
                  [&](const std::string& p){return t.ratifications.contains(p);}))),
                    "H_ERR_TREATY_INVARIANT");
        for(const auto& [id,r]:trade_.routes)
            require(id==r.id && core_.spatial().provinces.contains(r.origin)&&
                    core_.spatial().provinces.contains(r.destination),
                    "G_ERR_INVALID_ROUTE");
        const auto& inventory=core_.core().core();
        for(const auto& [id,cargo]:trade_.daily_shipments) {
            const std::string physical_holder=cargo.at_hub?
                "TRANSIT:HUB:"+id:
                "TRANSIT:DAY:"+(cargo.current_leg_id.empty()?
                               id:cargo.current_leg_id);
            const std::string physical_region=cargo.at_hub?
                cargo.hub_region:"in_transit";
            require(inventory.stock(physical_holder,physical_region,cargo.good)==
                        cargo.quantity,
                    "G_ERR_NATIVE_CARGO_NOT_BACKED_BY_INVENTORY");
        }
        require(trade_.pending.empty()&&trade_.day_cargo_reservations.empty(),
                "G_ERR_PENDING_OUTSIDE_MONTH");
    }
    phasec::AdvanceReport advance(const Plan& plan={}) {
        TradeState next_trade=trade_;
        DiplomacyState next_diplomacy=diplomacy_;
        phasee::World::Plan bridge;
        for(int n=0;n<12;++n) {
            bridge[static_cast<std::size_t>(n)].push_back(
                [&,n](phasee::SpatialStage& spatial){
                    Stage stage{spatial,next_trade,next_diplomacy,n};
                    if(n==0){
                        stage.advance_legal_state();
                        stage.register_arrived_losses();
                    }
                    if(n==1)stage.reserve_collateral();
                    for(const auto& callback:plan[static_cast<std::size_t>(n)])
                        callback(stage);
                    // Standalone legacy monthly API still runs its own
                    // isolated monthly simulation; native day never calls it.
                    if(n==1){
                        stage.plan_contracts();
                        stage.plan_autonomous_trade();
                    }
                    if(n==5)stage.settle_insurance_claims();
                    if(n==7){
                        stage.execute_autonomous_trade();
                        stage.pay_insurance_premiums();
                    }
                    if(n==11)check(next_trade,next_diplomacy,spatial);
                });
        }
        // E advances D and C on the same staged copy; commit sidecars only
        // after every C/D/E/G/H operation succeeds.
        static_assert(std::is_nothrow_move_assignable_v<TradeState>);
        static_assert(std::is_nothrow_move_assignable_v<DiplomacyState>);
        const auto report=core_.advance(bridge);
        trade_=std::move(next_trade);
        diplomacy_=std::move(next_diplomacy);
        return report;
    }
};



inline void Stage::plan_contracts() {
    at(1);
    auto& core=phase_c();
    trade_.pending.clear();
    trade_.fx_held.clear();
    const auto month=core.month();
    const auto& geo=spatial_.spatial();
    for(const auto& [id,agreement]:trade_.contracts) {
        if(!agreement.active||agreement.effective>month||
           agreement.expires<month||agreement.fulfilled>=agreement.contracted)
           continue;
        const auto& origin=geo.provinces.at(agreement.origin).region;
        const auto& dest=geo.provinces.at(agreement.destination).region;
        const auto& country_from=core.sovereignty(origin);
        const auto& country_to=core.sovereignty(dest);
        if(!commercial_trade_allowed(country_from,country_to))continue;
        const auto duty_ppm=duty_rate(country_from,country_to,agreement.good);
        const auto path=quote_path(agreement.origin,agreement.destination,month,agreement.buyer);
        if(agreement.origin!=agreement.destination&&
           !trade_.transport_edges.empty()&&!path)continue;
        if(day_of_month_>0 && agreement.origin!=agreement.destination &&
           (!path || !verified_day_route(*path)))continue;
        const Money freight_unit=path?path->freight_per_unit:0;
        const Month travel=path?path->travel_months:
                                (agreement.origin==agreement.destination?0:1);
        const Quantity max_route=path?path->capacity:
                                     std::numeric_limits<Quantity>::max();
        const Quantity available=core.phase_d_material_available(
                      agreement.seller,origin,agreement.good);
        const Money unit_customs=(phaseb::mul_checked(agreement.unit_price,duty_ppm)
                                   +999'999)/1'000'000;
        const Money main_unit=phaseb::add_checked(
                  phaseb::add_checked(agreement.currency=="TEST"?
                                    agreement.unit_price:0,unit_customs),
                                    freight_unit);
        const Quantity used_in_month=monthly_fill(id,true);
        const Quantity available_on_day=day_budget(agreement.monthly_limit,used_in_month);
        Quantity q=std::min({agreement.contracted-agreement.fulfilled,
                             available_on_day,max_route,available});
        if(agreement.currency=="TEST") {
            if(main_unit>0)q=std::min(q,core.phase_d_cash_available(
                                      agreement.buyer)/main_unit);
        } else {
            const auto available_foreign=core.fx_balance(agreement.buyer,
                                                         agreement.currency);
            const auto held=trade_.fx_held.contains({agreement.buyer,agreement.currency})?
                      trade_.fx_held.at({agreement.buyer,agreement.currency}):0;
            require(available_foreign>=held,"G_ERR_FX_OVERRESERVED");
            q=std::min(q,(available_foreign-held)/agreement.unit_price);
            const auto main_cash=core.phase_d_cash_available(agreement.buyer);
            if(main_unit>0)q=std::min(q,main_cash/main_unit);
        }
        q=lawful_trade_quantity(country_from,country_to,agreement.good,q);
        if(q<=0)continue;
        if(!agreement.partial && q!=agreement.contracted-agreement.fulfilled)
            continue;
        const Money base=phaseb::mul_checked(q,agreement.unit_price);
        const Money duty=phaseb::mul_checked(base,duty_ppm)/1'000'000;
        const Money freight=phaseb::mul_checked(q,freight_unit);
        const Money local_total=phaseb::add_checked(
                       agreement.currency=="TEST"?base:0,
                       phaseb::add_checked(duty,freight));
        const std::string event="G:contract:"+id+":"+std::to_string(month)+
            (day_of_month_>0?":D"+std::to_string(day_index_):"");
        if(local_total>0)core.phase_d_reserve_cash(agreement.buyer,event,local_total);
        core.phase_d_reserve_material(agreement.seller,origin,agreement.good,event,q);
        if(agreement.currency!="TEST")
            trade_.fx_held[{agreement.buyer,agreement.currency}]=phaseb::add_checked(
                  trade_.fx_held[{agreement.buyer,agreement.currency}],base);
        reserve_trade_quota(country_from,country_to,agreement.good,q);
        if(path)for(std::size_t hop=0;hop<path->edges.size();++hop) {
            // Native trade only books capacity of the departing hop;
            // future regions reserve their actual date when cargo arrives.
            if(day_of_month_>0&&hop>0)break;
            const auto& edge_id=path->edges[hop];
            trade_.edge_usage[{month,edge_id}]=phaseb::add_checked(
                      trade_.edge_usage[{month,edge_id}],q);
        }
        trade_.pending.push_back({event,id,agreement.seller,agreement.buyer,
               agreement.good,origin,dest,country_from,country_to,q,travel,
               agreement.unit_price,local_total,duty,freight,id,
               agreement.currency,path?path->edges:std::vector<std::string>{},0});
    }
}
inline void Stage::plan_autonomous_trade() {
    at(1);
    auto& core=phase_c();
    const auto& geo=spatial_.spatial();
    for(const auto& [id,route]:trade_.routes) {
        (void)id;
        const auto& origin=geo.provinces.at(route.origin).region;
        const auto& dest=geo.provinces.at(route.destination).region;
        const auto& from=core.sovereignty(origin);
        const auto& to=core.sovereignty(dest);
        if(!commercial_trade_allowed(from,to))continue;
        Quantity replenishment_limit=route.maximum_quantity;
        if(const auto target=standing_route_stock_targets_.find(id);
           target!=standing_route_stock_targets_.end()) {
            Quantity gap=target->second;
            const auto credit=[&](Quantity available) {
                gap-=std::min(gap,available);
            };
            credit(core.phase_d_material_available(route.buyer,dest,route.good));
            for(const auto& [cargo_id,cargo]:trade_.daily_shipments) {
                (void)cargo_id;
                if(gap==0)break;
                if(cargo.buyer==route.buyer&&cargo.destination==dest&&cargo.good==route.good)
                    credit(cargo.quantity-cargo.loss);
            }
            // Earlier accepted contracts and standing orders already hold
            // real buyer cash and seller stock. Count only the same bucket
            // so later routes cannot each promise to refill the same hole.
            for(const auto& order:trade_.pending) {
                if(gap==0)break;
                if(order.buyer==route.buyer&&order.destination_region==dest&&order.good==route.good)
                    credit(order.quantity-order.confirmed_arrival_loss);
            }
            if(gap==0)continue;
            replenishment_limit=gap;
        }
        const auto& source_quote=core.market(origin,route.good);
        const auto& target_quote=core.market(dest,route.good);
        const auto ppm=duty_rate(from,to,route.good);
        // A government buyer really pays the source-qualified higher
        // military-goods bid. A private firm, other commodity, or fixed-price
        // treaty contract is never silently charged this state expense.
        const Money price=military_procurement_price(
            to,route.buyer,route.good,source_quote.price);
        require(price>0&&ppm>=0&&ppm<=1'000'000,
                "G_ERR_INVALID_MARKET_QUOTE");
        const auto path=quote_path(route.origin,route.destination,core.month(),route.buyer);
        if(route.origin!=route.destination&&
           !trade_.transport_edges.empty()&&!path)continue;
        if(day_of_month_>0 && route.origin!=route.destination &&
           (!path || !verified_day_route(*path)))continue;
        const Money unit_freight=path?path->freight_per_unit:0;
        const Quantity max_route=path?path->capacity:route.maximum_quantity;
        const Month travel=path?path->travel_months:route.travel_months;
        const Money unit_duty=(phaseb::mul_checked(price,ppm)+999'999)/1'000'000;
        const Money landed_unit=phaseb::add_checked(
                          phaseb::add_checked(price,unit_duty),unit_freight);
        if(target_quote.price<=landed_unit)continue;
        const auto available_stock=core.phase_d_material_available(
                                 route.seller,origin,route.good);
        const auto available_cash=core.phase_d_cash_available(route.buyer);
        const Quantity used_in_month=monthly_fill(route.id,false);
        const Quantity available_on_day=day_budget(route.maximum_quantity,used_in_month);
        const Quantity qty=lawful_trade_quantity(from,to,route.good,
             std::min({available_on_day,max_route,available_stock,
                       available_cash/landed_unit,replenishment_limit}));
        if(qty<=0)continue;
        const Money goods_cost=phaseb::mul_checked(qty,price);
        const Money duty=phaseb::mul_checked(goods_cost,ppm)/1'000'000;
        const Money freight=phaseb::mul_checked(qty,unit_freight);
        const Money total=phaseb::add_checked(goods_cost,
                                             phaseb::add_checked(duty,freight));
        const std::string eid="G:"+route.id+":"+std::to_string(core.month())+
            (day_of_month_>0?":D"+std::to_string(day_index_):"");
        require(!trade_.executed.contains(eid),"G_ERR_DUPLICATE_EXECUTION");
        if(duty>0)(void)core.country_financial_wallet(to);
        core.phase_d_reserve_cash(route.buyer,eid,total);
        core.phase_d_reserve_material(route.seller,origin,route.good,eid,qty);
        reserve_trade_quota(from,to,route.good,qty);
        if(path)for(std::size_t hop=0;hop<path->edges.size();++hop) {
            if(day_of_month_>0&&hop>0)break;
            const auto& edge_id=path->edges[hop];
            trade_.edge_usage[{core.month(),edge_id}]=phaseb::add_checked(
                trade_.edge_usage[{core.month(),edge_id}],qty);
        }
        trade_.pending.push_back({eid,route.id,route.seller,route.buyer,
                         route.good,origin,dest,from,to,qty,travel,
                         price,total,duty,freight,"","TEST",
                         path?path->edges:std::vector<std::string>{},
                         std::min(qty,route.arrival_loss)});
    }
}
inline void Stage::execute_autonomous_trade() {
    at(7);
    auto& core=phase_c();
    for(const auto& order:trade_.pending) {
        const auto& seller_country=core.sovereignty(order.origin_region);
        const auto& buyer_country=core.sovereignty(order.destination_region);
        require(commercial_trade_allowed(seller_country,buyer_country),
                "G_ERR_TRADE_PROHIBITED_BY_ISOLATIONISM");
        require(commercial_good_trade_allowed(seller_country,buyer_country,order.good),
                "G_ERR_GOOD_NOT_INTERNATIONALLY_TRADEABLE");
        require(trade_.executed.insert(order.execution_id).second,
                "G_ERR_DUPLICATE_EXECUTION");
        if(order.total_cost>0)
            core.phase_d_release_cash(order.buyer,order.execution_id,
                                      order.total_cost);
        core.phase_g_release_reserved_goods(order.seller,order.origin_region,
                           order.good,order.execution_id,order.quantity);
        const Money goods_cost=phaseb::mul_checked(
                                      order.unit_price,order.quantity);
        if(order.origin_region==order.destination_region) {
            if(order.settlement_currency=="TEST")
                core.trade(order.seller,order.buyer,order.origin_region,
                           order.good,order.quantity,order.unit_price);
            else core.phase_g_transfer_goods(order.seller,order.buyer,
                                 order.origin_region,order.good,order.quantity);
        } else {
            if(day_of_month_>0) {
                // Native G shipments use the same physical C TRANSIT:DAY
                // inventory and arrival method as Phase F's cargo commands.
                require(day_index_>=0&&!order.path_edges.empty(),
                        "G_ERR_NATIVE_ROUTE_REQUIRED");
                const auto& first=trade_.transport_edges.at(
                    order.path_edges.front());
                require(first.transit_days>0 &&
                        spatial_.spatial().provinces.at(first.from).region==
                            order.origin_region,
                        "G_ERR_INVALID_VERIFIED_ORIGIN_HOP");
                const auto arrival=phaseb::add_checked(
                    day_index_,first.transit_days);
                require(arrival>day_index_ &&
                        !trade_.daily_shipments.contains(order.execution_id),
                        "G_ERR_INVALID_NATIVE_ETA");
                core.phase_time_dispatch(order.execution_id,order.seller,
                                         order.origin_region,order.good,
                                         order.quantity);
                trade_.daily_shipments.emplace(order.execution_id,
                    DailyTradeTransit{order.execution_id,order.buyer,
                        order.destination_region,order.good,order.quantity,
                        order.confirmed_arrival_loss,arrival,
                        order.path_edges,order.execution_id,"",0,false});
                trade_.executed.insert("DAY:"+order.execution_id);
            } else {
                // Standalone legacy monthly scenario only; not day gameplay.
                require(order.travel_months>0,"G_ERR_UNSUPPORTED_TRANSPORT");
                core.ship(order.execution_id,order.seller,order.buyer,
                          order.origin_region,order.destination_region,
                          order.good,order.quantity,order.travel_months,
                          order.confirmed_arrival_loss);
            }
            if(order.settlement_currency=="TEST")
                core.pay(order.buyer,order.seller,goods_cost);
        }
        if(order.settlement_currency!="TEST")
            core.phase_g_pay_foreign(order.buyer,order.seller,
                                     order.settlement_currency,goods_cost);
        if(order.freight>0) {
            require(!order.path_edges.empty(),"G_ERR_MISSING_FREIGHT_ROUTE");
            Money actual_freight=0;
            for(std::size_t hop=0;hop<order.path_edges.size();++hop) {
                if(day_of_month_>0&&hop>0)break;
                const auto& edge_id=order.path_edges[hop];
                const auto& edge=trade_.transport_edges.at(edge_id);
                const Money amount=phaseb::mul_checked(
                                     order.quantity,edge.freight_per_unit);
                if(amount>0){
                    require(edge.carrier!=order.buyer,
                            "G_ERR_SELF_BILLED_FREIGHT_UNSUPPORTED");
                    core.pay(order.buyer,edge.carrier,amount);
                    actual_freight=phaseb::add_checked(actual_freight,amount);
                }
            }
            const Money expected=day_of_month_>0?
                phaseb::mul_checked(order.quantity,
                    trade_.transport_edges.at(order.path_edges.front()).
                    freight_per_unit):
                order.freight;
            require(actual_freight==expected,
                    "G_ERR_FREIGHT_ACCOUNTING_MISMATCH");
        }
        if(order.duty>0) {
            const auto& treasury=core.country_financial_wallet(order.buyer_country);
            core.phase_g_pay_customs(order.buyer,treasury,order.duty);
            trade_.customs.push_back({order.execution_id,order.buyer_country,
                 treasury,order.good,"H:effective-domestic-policy",
                 core.month(),goods_cost,order.duty,order.duty,order.quantity});
        }
        if(!order.contract_id.empty()) {
            auto& contract=trade_.contracts.at(order.contract_id);
            require(contract.fulfilled<=contract.contracted &&
                    order.quantity<=contract.contracted-contract.fulfilled,
                    "G_ERR_CONTRACT_OVERDELIVERY");
            contract.fulfilled=phaseb::add_checked(
                                   contract.fulfilled,order.quantity);
        }
        trade_.fills.push_back({order.execution_id,order.route_id,
            order.seller_country,order.buyer_country,core.month(),
            order.quantity,goods_cost,order.duty,
            order.origin_region!=order.destination_region,
            order.freight,order.contract_id,order.settlement_currency,
            order.path_edges});
        ++trade_.revision;
    }
    trade_.pending.clear();
    trade_.fx_held.clear();
}

} // namespace vic25::phasegh
#include "vic25/phase_gh_extensions.hpp"
#include "vic25/phase_gh_diplomacy.hpp"
#include "vic25/phase_gh_political_power.hpp"
#include "vic25/phase_gh_infamy_impl.hpp"
#include "vic25/phase_gh_market_discovery_impl.hpp"
