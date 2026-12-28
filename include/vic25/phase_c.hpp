#pragma once

// Phase C integration vertical slice. Reuses Phase B as the ONLY population
// headcount and job authority, and S0's checked double-entry and stock ledgers.
// Implements actual staged transactions; high-detail political/war models remain
// separate future modules (see docs/phase-c/integration/).
#include "vic25/phase_b.hpp"
#include "vic25/aggregate_economy.hpp"
#include "vic25/phase_c_p1.hpp"
#include "vic25/phase_c_cabinet.hpp"
#include "vic25/phase_c_judiciary.hpp"
#include "vic25/phase_c_p1_capacities.hpp"
#include "vic25/phase_c_economic_statistics.hpp"
#include "vic25/phase_c_p4.hpp"
#include "vic25/phase_c_p2.hpp"
#include "vic25/phase_c_p3.hpp"
#include "vic25/phase_c_politics_catalog.hpp"
#include "vic25/phase_c_politics_identity.hpp"
#include "vic25/phase_c_politics_acceptance_rules.hpp"
#include "vic25/phase_c_p5.hpp"
#include "vic25/phase_c_characters.hpp"
#include "vic25/phase_c_political_ai.hpp"
#include "vic25/phase_c_political_policy.hpp"
#include "vic25/phase_c_p5_guerrilla.hpp"
#include "vic25/ledgers.hpp"
#include "vic25/shared_reservations.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vic25::phased { class Stage; }
namespace vic25::phasegh { class Stage; }
namespace vic25::p0 { class DailyGame; }

namespace vic25::phasec {
using Id = phaseb::Id;
using People = phaseb::People;
using Money = std::int64_t;
inline void ensure(bool yes, const char* msg) {
    if (!yes) throw std::invalid_argument(msg);
}
inline Money positive_product(Money a, Money b) {
    ensure(a >= 0 && b >= 0, "negative amount");
    return phaseb::mul_checked(a, b);
}

// Scope: one chamber per country, with government continuity across office changes.
struct GovernmentState {
    std::string country, head_of_state, prime_minister;
    People chamber_seats{}, quorum{};
    std::uint64_t revision{1};
};
enum class WageTaxLevel : std::uint8_t {
    very_low, low, medium, high, very_high
};

inline constexpr std::array<std::string_view,5> wage_tax_level_names{
    "very_low","low","medium","high","very_high"};

inline std::optional<WageTaxLevel> parse_wage_tax_level(std::string_view name) {
    const auto it=std::find(wage_tax_level_names.begin(),wage_tax_level_names.end(),name);
    if(it==wage_tax_level_names.end())return std::nullopt;
    return static_cast<WageTaxLevel>(it-wage_tax_level_names.begin());
}

enum class GovernmentWageLevel : std::uint8_t {
    very_low, low, medium, high, very_high
};

inline constexpr std::array<std::string_view,5> government_wage_level_names{
    "very_low","low","medium","high","very_high"};
// Victoria 3 1.15.3, government_wages_*; military pay is a separate policy.
inline constexpr std::array<int,5> government_wage_modifier_ppm{
    -300'000,-150'000,0,150'000,300'000};
inline constexpr std::array<int,5> government_wage_prestige_modifier_ppm{
    -200'000,-100'000,0,0,0};
// Vanilla 1.15.3: Intelligentsia and Petite Bourgeoisie only.
inline constexpr std::array<int,5> government_wage_group_approval_points{
    -2,-1,0,1,2};

inline std::optional<GovernmentWageLevel> parse_government_wage_level(std::string_view name) {
    const auto it=std::find(government_wage_level_names.begin(),government_wage_level_names.end(),name);
    if(it==government_wage_level_names.end())return std::nullopt;
    return static_cast<GovernmentWageLevel>(it-government_wage_level_names.begin());
}

// Wage component only. The other bases do not flow through payroll.
// Victoria 3 1.15.2: common/laws/01_taxation.txt, very low to very high.
inline std::optional<int> canonical_wage_tax_ppm(std::string_view law,WageTaxLevel level) {
    const auto i=static_cast<std::size_t>(level);
    if(i>=wage_tax_level_names.size())return std::nullopt;
    if(law.starts_with("law_"))law.remove_prefix(4);
    if(law=="consumption_based_taxation"||law=="land_based_taxation")return 0;
    if(law=="per_capita_based_taxation")
        return std::array{50'000,75'000,100'000,125'000,150'000}[i];
    if(law=="proportional_taxation")
        return std::array{100'000,150'000,200'000,250'000,300'000}[i];
    if(law=="graduated_taxation")
        return std::array{100'000,125'000,150'000,175'000,200'000}[i];
    return std::nullopt;
}

// Household purchases of selectable goods, not business inputs or in-kind goods.
inline int canonical_consumption_tax_ppm(std::string_view law,WageTaxLevel level) {
    return canonical_wage_tax_ppm(law,level)?
        std::array{150'000,200'000,250'000,300'000,350'000}[static_cast<std::size_t>(level)]:0;
}
inline int canonical_consumption_tax_authority_cost(std::string_view good) {
    if(good=="grain")return 500;
    if(good=="fish"||good=="fabric"||good=="wood"||good=="groceries"||
       good=="clothes"||good=="furniture")return 300;
    if(good=="paper"||good=="services"||good=="transportation"||
       good=="electricity"||good=="oil"||good=="meat"||good=="fruit")return 200;
    return good=="coal"?150:0;
}

// Dividend component paid by private owners, not government ownership receipts.
// Victoria 3 1.15.2: common/laws/01_taxation.txt, very low to very high.
inline int canonical_dividend_tax_ppm(std::string_view law,WageTaxLevel level) {
    const auto i=static_cast<std::size_t>(level);
    if(i>=wage_tax_level_names.size())return 0;
    if(law.starts_with("law_"))law.remove_prefix(4);
    if(law=="proportional_taxation")
        return std::array{25'000,50'000,100'000,150'000,200'000}[i];
    if(law=="graduated_taxation")
        return std::array{100'000,150'000,200'000,250'000,300'000}[i];
    return 0;
}

struct CountryOperatingFlow {
    Money revenue{}, expenditure{};
};

// A query projection over C's existing financial accounts; not another ledger.
struct CountryFiscalView {
    std::string country, treasury;
    Money cash{}, bank_debt{};
    int income_tax_ppm{};
    Money bond_principal{},unpaid_coupons{};
    Money realized_revenue{},realized_expenditure{},consumption_tax_revenue{},dividend_tax_revenue{},minting_revenue{};
    Money unpaid_bank_interest{}, weekly_base_minting{}, unpaid_treasury_wages{};
    std::optional<CountryOperatingFlow> recent_seven_days;
    [[nodiscard]] Money total_debt() const {
        return phaseb::add_checked(phaseb::add_checked(bank_debt,bond_principal),
            phaseb::add_checked(unpaid_coupons,unpaid_bank_interest));
    }
};
struct WageArrearsClaim {
    std::string id,employer,worker,treasury,country;
    Money accrued{},outstanding{};
    std::int64_t issued_day{};
};
struct SovereignBond {
    std::string id,country,treasury;
    Money original_face{};
    int coupon_ppm{};
    std::int64_t issue_day{},maturity_day{};
};
struct ArmyDeployment {
    std::string unit,country,region;
};
struct CabinetChange {
    std::string country, new_head, new_prime_minister;
    bool replace_head{}, replace_prime{};
};
enum class EntityKind : std::uint8_t { actor, region, unit, formation, government, site, market };
struct TypedEntityId {
    EntityKind kind{};
    std::uint64_t id{};
    auto operator<=>(const TypedEntityId&) const = default;
};
struct PublicInstitution {
    std::string id, operator_id, region, good;
    People monthly_slots{}, patients_per_worker{3}, provided{};
};
struct DividendDue {
    std::string asset, payer, holder;
    Money amount{};
    std::int64_t due{};
};
struct Reparation {
    std::string id, payer, recipient;
    Money total{}, remaining{};
    std::int64_t effective_month{};
    bool recognized{};
};
struct ProductionFacility {
    std::string id, owner, region;
    Quantity capacity{}, damaged{};
};
struct MarketQuote {
    Money price{}, floor{1}, ceiling{}, target_stock{};
    Quantity solvent_demand{}, delivered{}, unmet{}, stock_offered{};
};
struct ElectionResult {
    People eligible{}, registered{}, cast{}, invalid{}, valid{};
    std::map<std::string, People> votes;
    std::map<std::string, People> seats;
    People total_seats{};
};
struct Shipment {
    std::string id, from, to, origin, destination, good;
    Quantity quantity{}, loss{};
    std::int64_t arrival_month{};
    bool delivered{};
};
struct UnitAssignment {
    std::string unit;
    Id slice{};
    People count{};
};
enum class MilitaryServiceBranch : std::uint8_t { army, navy, air };
enum class MilitaryDoctrine : std::uint8_t {
    balanced, offensive, defensive, maneuver
};
// An approved strategic programme, not additional personnel/cash/goods.
struct PeacetimeMilitaryProgram {
    std::string unit,country,equipment_good{"rifle"},service_provider;
    MilitaryServiceBranch branch{MilitaryServiceBranch::army};
    MilitaryDoctrine doctrine{MilitaryDoctrine::balanced};
    People standing_target{},regional_reserve_target{},daily_enlist_limit{};
    Quantity equipment_target{},ammunition_target{},spare_parts_target{};
    Quantity daily_procurement_limit{},daily_drill_limit{},daily_repair_limit{};
    Money daily_budget{},treasury_cash_reserve{},drill_fee{},repair_fee{};
};
// Only training and physical condition persist. POP and equipment remain C-owned.
struct PeacetimeMilitaryState {
    std::int32_t proficiency_ppm{};
    Quantity worn_equipment{};
};
struct CombatLoss {
    People killed{}, acute{}, long_term{}, pow{}, missing{};
    Quantity ammunition{};
};
// Read-only preparedness from the canonical personnel and material ledgers.
// No new monthly battle state or independently writable military strength.
struct MilitaryReadiness {
    People assigned_people{},ammunition_supported{},equipped_supported{};
    Quantity ammunition{},issued_small_arms{};
    std::int32_t training_ppm{};
    Quantity worn_equipment{};
    MilitaryServiceBranch branch{MilitaryServiceBranch::army};
    MilitaryDoctrine doctrine{MilitaryDoctrine::balanced};
    [[nodiscard]] bool combat_capable()const {
        return branch==MilitaryServiceBranch::army&&ammunition_supported>0;
    }
    [[nodiscard]] People combat_capacity(bool attacking=false)const {
        if(branch!=MilitaryServiceBranch::army)return 0;
        const People baseline=phaseb::add_checked(
            ammunition_supported,equipped_supported);
        const People proficiency=phaseb::mul_checked(
            equipped_supported,training_ppm)/4'000'000;
        const bool doctrine_matches=
            (doctrine==MilitaryDoctrine::offensive&&attacking)||
            (doctrine==MilitaryDoctrine::defensive&&!attacking);
        const People doctrine_base=doctrine_matches?
            equipped_supported/10:
            (doctrine==MilitaryDoctrine::maneuver?equipped_supported/20:0);
        // A change of doctrine without accumulated training is not a
        // costless combat bonus or an instantaneous tactical skill.
        const People doctrine_bonus=phaseb::mul_checked(
            doctrine_base,training_ppm)/1'000'000;
        return phaseb::add_checked(
            phaseb::add_checked(baseline,proficiency),doctrine_bonus);
    }
};
struct AdvanceReport {
    std::int64_t starting_month{};
    std::int64_t finished_month{};
    People population{};
    std::uint64_t commit_id{};
};

// Statistics only. This seven-day sample never owns cash or inventory.
// grade selects next week's optional furniture order; realized_bp measures
// goods actually consumed. No quote is different from a fully in-kind day.
struct HouseholdLiving {
    People population{};
    std::int64_t last_day{-1};
    int days{}, grade{}, realized_bp{-1}, satisfaction_sum{};
    Money receipts{}, basket{}, next_basket{};
    bool priced{true}, upgrade_priced{true};
    void observe(std::int64_t day,People residents,int satisfaction,Money income,
                 std::optional<Money> cost,std::optional<Money> next) {
        ensure(day>=0&&residents>0&&satisfaction>=0&&satisfaction<=10'000&&
               income>=0&&(!cost||*cost>=0)&&(!next||*next>=0)&&day>last_day,
               "invalid living conditions sample");
        if(last_day!=day-1||population!=residents) {
            // Never attribute a prior pool's income to new arrivals.
            days=satisfaction_sum=0;
            receipts=basket=next_basket=0;
            priced=upgrade_priced=true;
            realized_bp=-1;
        }
        population=residents;
        last_day=day;
        satisfaction_sum+=satisfaction;
        receipts=phaseb::add_checked(receipts,income);
        priced=priced&&cost.has_value();
        upgrade_priced=upgrade_priced&&next.has_value();
        if(priced)basket=phaseb::add_checked(basket,*cost);
        if(upgrade_priced)next_basket=phaseb::add_checked(next_basket,*next);
        if(++days<7)return;
        const int filled=satisfaction_sum/7;
        // A higher basket only adds welfare AFTER actual fulfillment.
        const int observed=filled*(10+grade)/10;
        realized_bp=realized_bp<0?observed:(3*realized_bp+observed)/4;
        // Exact comparisons with 98% / 102% without multiplying money by 100.
        if(grade>0&&(filled<9800||(priced&&receipts<basket-basket/50)))--grade;
        else if(grade<3&&filled==10'000&&priced&&upgrade_priced&&next_basket>basket&&
                receipts>=next_basket&&receipts-next_basket>=next_basket/50+(next_basket%50!=0))
            ++grade;
        days=satisfaction_sum=0;
        receipts=basket=next_basket=0;
        priced=upgrade_priced=true;
    }
};

class IntegratedWorld {
    using P1PopulationTotals=std::map<std::string,People>;
    friend struct SnapshotCodec;
    friend class ::vic25::phasegh::Stage;
    friend class ::vic25::phased::Stage;
public:
    using Task = std::function<void(IntegratedWorld&)>;
    using Plan = std::array<std::vector<Task>, 12>;

    explicit IntegratedWorld(std::int64_t month = 24000) : people_(month) {
        money_.add_account("BANK:deposit", "BANK", AccountType::liability);
        money_.add_account("BANK:reserves", "BANK", AccountType::asset);
        money_.add_account("BANK:loan", "BANK", AccountType::asset);
        money_.add_account("BANK:loan_loss", "BANK", AccountType::expense);
    }

    [[nodiscard]] const phaseb::World& people() const { return people_; }
    [[nodiscard]] const auto& national_economy()const{return aggregate_;}
    [[nodiscard]] const auto& resident_anchors()const{return anchor_counts_;}
    void seed_national_economy(aggregate::Nation n) {
        ensure(stage_==-1&&commit_id_==0&&!aggregate_&&has_country_treasury("A"),
               "invalid aggregate opening");
        seed_actor("SECTOR",n.money());
        n.validate(people_,cash("SECTOR"));
        aggregate_=std::move(n);
    }
    void economic_order(const std::string& executive,std::string_view action,int value,int region=0) {
        require_stage({9});
        ensure(aggregate_&&executive_head("A")==executive&&country_tax_uses_direct_executive("A"),
               "unauthorized economic order");
        auto& n=*aggregate_;
        ensure(region>=0&&region<2,"invalid region");
        if(action=="priority") {
            ensure(value==-1||value==aggregate::railway||value==aggregate::road||
                   (region==1&&(value==aggregate::port||value==aggregate::shipping))||
                   value==aggregate::office||value==aggregate::school||value==aggregate::hospital||
                   value==aggregate::construction||value==aggregate::mill||value==aggregate::generator,
                   "invalid public priority");
            ensure(value<0||n.states[region].remaining(value)>0,"no development capacity");
            n.priority=value;n.location=region;
        } else if(action=="military-wage") {
            ensure(value>=0&&value<5,"invalid military pay");n.military=value;
        } else if(action=="tariff") {
            const auto trade_policy=p2_selected_law("A","trade_policy");
            ensure(value>=0&&value<=50&&trade_policy!="free_trade"&&
                   trade_policy!="isolationism"&&trade_policy!="sakoku","invalid tariff");
            n.duty=value;
        } else if(action=="subsidy") {
            ensure(value>=0&&value<=500,"invalid subsidy ceiling");n.subsidy=value;
        } else if(action=="focus") {
            ensure(value>=0&&value<aggregate::construction,"invalid industrial priority");n.focus=value;
        } else throw std::invalid_argument("unknown national policy");
        events_.push_back("aggregate-policy:"+std::string(action));
    }
    phaseb::World& seed_population() {
        ensure(stage_ == -1 && commit_id_ == 0, "population seed after simulation start");
        return people_;
    }
    [[nodiscard]] std::int64_t month() const { return people_.month(); }
    [[nodiscard]] std::uint64_t commit_id() const { return commit_id_; }
    [[nodiscard]] const FinancialLedger& financial() const { return money_; }
    void seed_annual_bank_interest_ppm(int ppm) {
        ensure(stage_==-1&&commit_id_==0&&ppm>=0&&ppm<=1'000'000,
               "invalid annual bank interest policy");
        bank_interest_annual_ppm_=ppm;
    }
    [[nodiscard]] int annual_bank_interest_ppm()const {
        return bank_interest_annual_ppm_;
    }
    // C and D share the single transient month-local authority, while
    // FinancialLedger / InventoryLedger / Population remain the only stocks.
    void phase_d_enable_shared_resources() {
        require_stage({0});
        phase_d_reservation_mode_=true;
    }
    [[nodiscard]] bool phase_d_shared_resources_enabled() const {
        return phase_d_reservation_mode_;
    }
    [[nodiscard]] Money phase_d_cash_available(const std::string& owner) const {
        ensure(actors_.contains(owner),"unknown funds owner");
        return cash(owner)-resources_.cash_held(owner);
    }
    [[nodiscard]] Quantity phase_d_material_available(const std::string& actor,
             const std::string& region,const std::string& good)const{
        const InventoryKey key{actor,region,good};
        if(stage_==4&&phase_d_reservation_mode_)
            return resources_.available_for_stage4(key,stock(actor,region,good));
        return stock(actor,region,good)-resources_.goods_held(key);
    }
    void phase_d_reserve_cash(const std::string& owner,const std::string& purpose,
                              Money amount) {
        require_stage({1,2});ensure(phase_d_reservation_mode_,"unbound resource phase");
        resources_.reserve_cash(owner,purpose,amount,cash(owner));
    }
    void phase_d_release_cash(const std::string& owner,const std::string& purpose,
                              Money amount) {
        require_stage({3,5,7,8});
        resources_.release_cash(owner,purpose,amount);
    }
    void phase_d_reserve_material(const std::string& owner,const std::string& region,
          const std::string& good,const std::string& purpose,Quantity amount) {
        require_stage({1,3});
        ensure(phase_d_reservation_mode_,"unbound resource phase");
        const InventoryKey key{owner,region,good};
        resources_.reserve_goods(key,purpose,amount,stock(owner,region,good));
    }
    void phase_d_use_reserved_material(const std::string& owner,
          const std::string& region,const std::string& good,
          const std::string& purpose,Quantity amount){
        require_stage({4});ensure(phase_d_reservation_mode_,"unbound resource phase");
        const InventoryKey key{owner,region,good};
        resources_.release_goods(key,purpose,amount);
        phase_d_use_material(owner,region,good,amount);
    }
    // Phase G releases the same Phase C/D inventory reservations at a real
    // settlement stage; the actual C inventory ledger remains the sole owner.
    void phase_g_release_reserved_goods(const std::string& owner,
                 const std::string& region,const std::string& good,
                 const std::string& purpose,Quantity amount) {
        require_stage({3,7});
        ensure(phase_d_reservation_mode_,"phase G reservation mode disabled");
        // Trade and cargo settlement may release their own holds, never
        // a bank lien; its failed first-draw rollback is private to G/C.
        ensure(!purpose.starts_with("G-COLLATERAL:"),
               "trade settlement cannot release a bank collateral ticket");
        resources_.release_goods({owner,region,good},purpose,amount);
    }
    void phase_d_use_labor(const std::string& owner,People required){
        require_stage({4});
        ensure(phase_d_reservation_mode_,"unbound resource phase");
        resources_.use_labor(owner,required,employed_by(owner));
    }
    void phase_d_use_facility(const std::string& id,Quantity units){
        require_stage({4});
        ensure(phase_d_reservation_mode_,"unbound resource phase");
        const auto& site=facilities_.at(id);
        resources_.use_site(id,units,site.capacity-site.damaged);
    }
    [[nodiscard]] People phase_d_shared_labor_used(const std::string& owner)const{
        return resources_.labor_used(owner);
    }
    [[nodiscard]] Quantity phase_d_shared_site_used(const std::string& site)const{
        return resources_.site_used(site);
    }
    [[nodiscard]] Money phase_d_shared_cash_held(const std::string& owner)const{
        return resources_.cash_held(owner);
    }
    [[nodiscard]] const InventoryLedger& inventory() const { return goods_; }
    [[nodiscard]] const std::vector<std::string>& journal() const { return events_; }
    [[nodiscard]] const ElectionResult& election() const { return last_election_; }
    // Nationally authoritative election results. The original global result
    // is retained for previously encoded Phase C saves and standalone tests.
    [[nodiscard]] const ElectionResult& country_election(
            const std::string& country) const {
        return country_elections_.at(country);
    }
    [[nodiscard]] const std::map<std::string,ElectionResult>&
            country_elections() const { return country_elections_; }
    [[nodiscard]] std::int64_t country_election_month(
            const std::string& country) const {
        return country_election_months_.at(country);
    }
    [[nodiscard]] int voting_age() const { return voting_age_years_; }
    [[nodiscard]] const std::string& military_control(const std::string& region) const {
        return military_control_.at(region);
    }
    [[nodiscard]] const std::string& sovereignty(const std::string& region) const {
        return sovereignty_.at(region);
    }

    [[nodiscard]] bool is_sovereign_region(const std::string& region,
                                            const std::string& country)const {
        const auto owner=sovereignty_.find(region);
        return owner!=sovereignty_.end()&&owner->second==country;
    }

    [[nodiscard]] bool has_actor(const std::string& who)const {
        return actors_.contains(who);
    }
    [[nodiscard]] bool has_government(const std::string& country)const {
        return governments_.contains(country);
    }
    [[nodiscard]] bool has_any_government()const {
        return !governments_.empty();
    }

    void seed_actor(const std::string& who, Money amount) {
        ensure(stage_ == -1 && commit_id_ == 0, "actor seed after simulation start");
        ensure(!who.empty() && !actors_.contains(who) && amount >= 0, "invalid actor seed");
        register_financial_actor(who);
        if (amount) {
            money_.post({unique("seed"), "opening cash", {
                {account(who, "cash"), amount, 0}, {account(who, "capital"), 0, amount}}});
            money_.post({unique("bank-seed"), "matching opening deposits", {
                {"BANK:reserves", amount, 0}, {"BANK:deposit", 0, amount}}});
        }
    }
    struct FirmFinanceView {
        Money cash{},available_cash{},receipts{},expenses{},book_surplus{};
        Money outstanding_bank_loan{},outstanding_wages{};
    };
    // Ledger-only view: receipts minus booked expenses is not historical
    // accrual profit (unsold material has no arbitrary book valuation).
    [[nodiscard]] FirmFinanceView firm_finance(const std::string& firm)const {
        ensure(actors_.contains(firm),"unknown firm balance sheet");
        const Money revenue=phaseb::add_checked(
            -money_.balance(account(firm,"revenue")),private_goods_receipts(firm));
        const Money expenses=money_.balance(account(firm,"expense"));
        return {cash(firm),phase_d_cash_available(firm),revenue,expenses,
                phaseb::add_checked(revenue,-expenses),outstanding_loan(firm),
                outstanding_worker_wages(firm)};
    }
    // Bank credit is a risk-limited policy evaluated over the *existing* C
    // balance sheet. It has no separate bank-money or credit-rating ledger.
    struct BankCreditRule {
        int max_loans_to_reserves_ppm{2'000'000};
        int max_firm_debt_to_revenue_ppm{1'000'000};
        int minimum_margin_ppm{50'000};
        int max_daily_draw_to_revenue_ppm{500'000};
    };
    struct BankCreditView {
        Money bank_reserves{},total_deposits{},total_loans{},bank_bad_debt{};
        Money bank_available{},firm_available{};
        bool eligible{};
    };
    [[nodiscard]] BankCreditView assess_investment_credit(
        const std::string& firm,const BankCreditRule& rule)const {
        return quote_investment_credit(firm,rule,nullptr);
    }
private:
    struct DailyInvestmentCreditUse {
        Money spent{},receipt_basis{},ceiling{};
    };
    [[nodiscard]] BankCreditView quote_investment_credit(
        const std::string& firm,const BankCreditRule& rule,
        DailyInvestmentCreditUse* first_draw)const {
        ensure(rule.max_loans_to_reserves_ppm>=0&&
               rule.max_loans_to_reserves_ppm<=10'000'000&&
               rule.max_firm_debt_to_revenue_ppm>=0&&
               rule.max_firm_debt_to_revenue_ppm<=10'000'000&&
               rule.max_daily_draw_to_revenue_ppm>=0&&
               rule.max_daily_draw_to_revenue_ppm<=1'000'000&&
               rule.minimum_margin_ppm>=0&&
               rule.minimum_margin_ppm<=1'000'000,
               "P0_INVALID_PRUDENTIAL_BANK_RULE");
        ensure(actors_.contains(firm),"unregistered credit borrower");
        const auto reserves=money_.balance("BANK:reserves");
        const auto deposits=-money_.balance("BANK:deposit");
        const auto loans=money_.balance("BANK:loan");
        const auto loss=total_bad_debt_;
        BankCreditView result{reserves,deposits,loans,loss,0,0,false};
        if(bank_insolvent_||bank_interest_annual_ppm_<=0||
           bankrupt_firms_.contains(firm)||
           outstanding_worker_wages(firm)>0||
           reserves<=0||deposits<=0||loans<0)return result;
        const auto finance=firm_finance(firm);
        if(finance.receipts<=0||finance.book_surplus<=0||
           finance.expenses<0)return result;
        const auto margin=phaseb::mul_checked(
            finance.book_surplus/finance.receipts,1'000'000);
        // Avoid integer flooring for small monetary amounts.
        const auto margin_tail=phaseb::mul_checked(
            finance.book_surplus%finance.receipts,1'000'000)/
                finance.receipts;
        if(phaseb::add_checked(margin,margin_tail)<rule.minimum_margin_ppm)
            return result;
        const auto scale=[](Money n,int ppm)->Money {
            return phaseb::add_checked(
                phaseb::mul_checked(n/1'000'000,ppm),
                phaseb::mul_checked(n%1'000'000,ppm)/1'000'000);
        };
        const Money effective_reserves=std::max<Money>(0,reserves-loss);
        const Money bank_limit=scale(effective_reserves,
                                   rule.max_loans_to_reserves_ppm);
        const Money firm_limit=scale(finance.receipts,
                                   rule.max_firm_debt_to_revenue_ppm);
        const auto drawn=investment_credit_draws_today_.find(firm);
        const bool new_allowance=drawn==investment_credit_draws_today_.end();
        const Money basis=new_allowance?finance.receipts:drawn->second.receipt_basis;
        const Money quoted_limit=scale(basis,rule.max_daily_draw_to_revenue_ppm);
        const Money daily_limit=new_allowance?quoted_limit:
            std::min(quoted_limit,drawn->second.ceiling);
        const Money spent=new_allowance?0:drawn->second.spent;
        if(new_allowance&&first_draw)*first_draw={0,basis,daily_limit};
        result.bank_available=std::max<Money>(0,bank_limit-loans);
        result.firm_available=std::min({
            result.bank_available,
            std::max<Money>(0,firm_limit-finance.outstanding_bank_loan),
            std::max<Money>(0,daily_limit-spent)});
        result.eligible=result.firm_available>0;
        return result;
    }
public:
    Money lend_investment_credit(const std::string& firm,Money requested,
                                 const BankCreditRule& rule) {
        require_stage({1});
        ensure(requested>=0,"P0_NEGATIVE_INVESTMENT_CREDIT_REQUEST");
        if(requested==0)return 0;
        DailyInvestmentCreditUse first_draw;
        const auto view=quote_investment_credit(firm,rule,&first_draw);
        const auto amount=std::min(requested,view.firm_available);
        if(amount>0) {
            // Allocate scratch before issuing money. A rejected loan must
            // not freeze a new allowance in a continuing staged callback.
            auto [it,first]=investment_credit_draws_today_.try_emplace(firm,first_draw);
            try {
                const Money next=phaseb::add_checked(it->second.spent,amount);
                lend(firm,amount);
                it->second.spent=next;
            }catch(...) {
                if(first)investment_credit_draws_today_.erase(it);
                throw;
            }
        }
        return amount;
    }
    // New legal firms come from a real investor's cash at Stage 9. The
    // matching company equity certificate is a title, not a second deposit.
    // Bank reserves and aggregate cash remain unchanged.
    void phase_time_found_firm(const std::string& firm,
                               const std::string& founder,Money equity) {
        require_stage({9});
        ensure(!firm.empty()&&!founder.empty()&&firm!=founder&&
               equity>0&&actors_.contains(founder)&&
               !actors_.contains(firm)&&!bankrupt_firms_.contains(founder)&&
               phase_d_cash_available(founder)>=equity,
               "unfunded or duplicate private company");
        const auto asset="company:"+firm;
        ensure(!tracked_assets_.contains(asset),
               "duplicate founding company equity title");
        register_typed(EntityKind::actor,firm);
        actors_.insert(firm);
        for (const auto& [suffix,type]:
             std::array<std::pair<std::string,AccountType>,7>{{
                {"cash",AccountType::asset},
                {"capital",AccountType::equity},
                {"revenue",AccountType::revenue},
                {"expense",AccountType::expense},
                {"debt",AccountType::liability},
                {"reparations_payable",AccountType::liability},
                {"reparations_receivable",AccountType::asset}}})
            money_.add_account(account(firm,suffix),firm,type);
        ownership_.issue(asset,founder,equity);
        tracked_assets_.insert(asset);
        ensure_security_account(founder,asset);
        money_.post({unique("found-company"),
            "founder subscribes real cash in exchange for new company shares",{
            {security_account(founder,asset),equity,0},
            {account(founder,"cash"),0,equity},
            {account(firm,"cash"),equity,0},
            {account(firm,"capital"),0,equity}}});
        events_.push_back("founded-funded-company:"+firm);
    }
    void seed_stock(std::string holder, std::string region, std::string good, Quantity qty) {
        ensure(stage_ == -1 && commit_id_ == 0, "stock seed after simulation start");
        ensure(qty > 0, "invalid initial stock");
        regions_with_initial_stock_.insert(region);
        tracked_goods_.insert(good);
        goods_.initialize({std::move(holder), std::move(region), std::move(good)}, qty);
    }
    void seed_region(std::string region, std::string sovereign) {
        ensure(stage_ == -1 && commit_id_ == 0, "region seed after simulation start");
        ensure(!region.empty() && !sovereign.empty() && !sovereignty_.contains(region), "bad region");
        register_typed(EntityKind::region,region);
        military_control_[region] = sovereign;
        sovereignty_[std::move(region)] = std::move(sovereign);
    }
    [[nodiscard]] TypedEntityId typed_id(EntityKind kind,const std::string& name) const {
        auto it=typed_entities_.find({kind,name});
        ensure(it!=typed_entities_.end(),"unknown typed entity");
        return it->second;
    }
    void require_typed(const TypedEntityId& ref,EntityKind kind) const {
        ensure(ref.id!=0 && ref.kind==kind && !retired_typed_ids_.contains(ref.id) &&
               typed_active_ids_.contains(ref.id) && typed_active_ids_.at(ref.id)==kind,
               "wrong-type or retired entity reference");
    }
    void retire_unused_region(const std::string& original,const std::string& successor) {
        require_stage({9});
        const auto old=typed_id(EntityKind::region,original);
        const auto next=typed_id(EntityKind::region,successor);
        require_typed(old,EntityKind::region);
        require_typed(next,EntityKind::region);
        ensure(old.id!=next.id && !regions_with_initial_stock_.contains(original),
               "cannot retire region with active legacy stock");
        for(const auto& [id,sl]:people_.slices()) {
            (void)id;
            ensure(people_.demographic(sl.key.demographic).region!=original,
                   "cannot retire inhabited region");
        }
        for(const auto& [id,shipment]:shipments_) {
            (void)id;
            ensure(shipment.origin!=original&&shipment.destination!=original,
                   "cannot retire region with shipments");
        }
        retired_typed_ids_.insert(old.id);
        typed_successor_[old.id]=next.id;
        events_.push_back("typed-region-lineage-tombstone");
    }
    [[nodiscard]] TypedEntityId successor_of(const TypedEntityId& old) const {
        ensure(typed_successor_.contains(old.id),"no successor lineage");
        return {old.kind,typed_successor_.at(old.id)};
    }
    void seed_formation(const std::string& id) {
        ensure(stage_==-1 && commit_id_==0 && !id.empty() &&
               formations_.insert(id).second, "invalid formation");
        register_typed(EntityKind::formation,id);
    }
    void attach_to_formation(const std::string& formation,const std::string& unit) {
        ensure((stage_==-1 && commit_id_==0) || stage_==9,
               "formation changes only before simulation or at policy stage");
        ensure(formations_.contains(formation) && units_.contains(unit) &&
               !unit_to_formation_.contains(unit), "invalid/duplicate formation assignment");
        unit_to_formation_[unit]=formation;
        events_.push_back("unit-formation-link");
    }
    [[nodiscard]] People formation_strength(const std::string& formation) const {
        ensure(formations_.contains(formation), "unknown formation");
        People total=0;
        for(const auto& [unit,parent]:unit_to_formation_)
            if(parent==formation) total=phaseb::add_checked(total,active_strength(unit));
        return total;
    }
    void assign_equipment(const std::string& unit,const std::string& region,
                          const std::string& good,Quantity n) {
        require_stage({7});
        ensure(units_.contains(unit) && n>0 &&
               equipment_assignment_[{unit,region,good}]+n<=stock(unit,region,good),
               "equipment not physically present in unit");
        equipment_assignment_[{unit,region,good}]+=n;
        events_.push_back("real-equipment-assignment");
    }
    [[nodiscard]] Quantity assigned_equipment(const std::string& unit,const std::string& region,
                                               const std::string& good) const {
        auto it=equipment_assignment_.find({unit,region,good});
        return it==equipment_assignment_.end()?0:it->second;
    }
    // The one derived day-native combat readiness query. A participation
    // limit prevents a single engaged POP slice using its entire formation's
    // ammunition or equipment as its own firepower.
    [[nodiscard]] MilitaryReadiness military_readiness(
            const std::string& unit,const std::string& region,
            People personnel_ceiling=std::numeric_limits<People>::max())const {
        ensure(units_.contains(unit)&&sovereignty_.contains(region)&&
               personnel_ceiling>=0,"invalid unit readiness request");
        const People assigned=std::min(active_strength(unit),personnel_ceiling);
        People healthy=0;
        for(const auto& [slice,count]:units_.at(unit)) {
            if(!people_.has_slice(slice)||count<=0)continue;
            const auto& demographic=people_.demographic(
                people_.slice(slice).key.demographic);
            const auto& health=people_.health(demographic.health);
            if(health.ill||health.temporary_injury||
               health.long_term_impairment)continue;
            healthy=phaseb::add_checked(healthy,count);
        }
        healthy=std::min(healthy,personnel_ceiling);
        const auto deployed=army_deployments_.find(unit);
        if(deployed!=army_deployments_.end()&&deployed->second.region!=region)
            return {assigned,0,0,0,0};
        const Quantity ammunition=stock(unit,region,"ammunition");
        const Quantity arms=phaseb::add_checked(
            phaseb::add_checked(
                assigned_equipment(unit,region,"rifle"),
                assigned_equipment(unit,region,"musket")),
                assigned_equipment(unit,region,"small_arms"));
        const People supplied=std::min<People>(healthy,ammunition);
        MilitaryReadiness result;
        result.assigned_people=assigned;
        result.ammunition_supported=supplied;
        result.ammunition=ammunition;
        result.issued_small_arms=arms;
        result.branch=military_service_branch(unit);
        if(const auto program=peacetime_military_programs_.find(unit);
           program!=peacetime_military_programs_.end())
            result.doctrine=program->second.doctrine;
        if(const auto state=peacetime_military_states_.find(unit);
           state!=peacetime_military_states_.end()) {
            result.training_ppm=state->second.proficiency_ppm;
            result.worn_equipment=std::min(arms,state->second.worn_equipment);
        }
        result.equipped_supported=std::min<People>(
            supplied,arms-result.worn_equipment);
        return result;
    }
    [[nodiscard]] MilitaryServiceBranch military_service_branch(
            const std::string& unit)const {
        if(const auto p=peacetime_military_programs_.find(unit);
           p!=peacetime_military_programs_.end())return p->second.branch;
        for(const auto& [id,hull]:p1_naval_hulls_) {
            (void)id;
            if(hull.unit==unit&&hull.commissioned)
                return MilitaryServiceBranch::navy;
        }
        return MilitaryServiceBranch::army;
    }
    [[nodiscard]] const std::map<std::string,P1NavalHull>&
            commissioned_naval_hulls()const {return p1_naval_hulls_;}
    // Only previously registered and crew-backed real hulls can be damaged.
    // Combat losses do not issue a second imaginary ship or asset record.
    void phase_time_damage_naval_hull(const std::string& hull_id,
                                      Quantity actual_damage) {
        require_stage({10});
        auto it=p1_naval_hulls_.find(hull_id);
        ensure(it!=p1_naval_hulls_.end()&&it->second.commissioned&&
               actual_damage>0&&actual_damage<=it->second.current_hp,
               "unsupported naval damage without an actual intact hull");
        it->second.current_hp-=actual_damage;
        events_.push_back("actual-commissioned-hull-combat-damage");
    }
    [[nodiscard]] const std::map<std::string,PeacetimeMilitaryProgram>&
            peacetime_military_programs()const {
        return peacetime_military_programs_;
    }
    [[nodiscard]] PeacetimeMilitaryState peacetime_military_state(
            const std::string& unit)const {
        const auto it=peacetime_military_states_.find(unit);
        return it==peacetime_military_states_.end()?
               PeacetimeMilitaryState{}:it->second;
    }
    [[nodiscard]] People military_regional_reserves(
            const std::string& country,const std::string& region)const {
        People total=0;
        for(const auto& [id,s]:people_.slices()) {
            (void)id;
            const auto& d=people_.demographic(s.key.demographic);
            if(d.region==region&&d.service==phaseb::Service::reserve&&
               d.citizenship=="citizen"&&sovereignty_.contains(region)&&
               sovereignty_.at(region)==country)
                total=phaseb::add_checked(total,s.count);
        }
        return total;
    }
    // This policy is set by the lawful cabinet at Stage9 (effective at the
    // next day's Stage7), or from historical scenario setup at Stage -1.
    void set_peacetime_military_program(PeacetimeMilitaryProgram p,
                                        const std::string& prime="") {
        ensure((stage_==-1&&commit_id_==0)||stage_==9,
               "military programme must be adopted at cabinet stage");
        ensure(units_.contains(p.unit)&&army_deployments_.contains(p.unit)&&
               army_deployments_.at(p.unit).country==p.country&&
               governments_.contains(p.country)&&
               !p.equipment_good.empty()&&
               p.equipment_good!="ammunition"&&
               p.equipment_good!="spare_parts"&&
               static_cast<unsigned>(p.branch)<=
                   static_cast<unsigned>(MilitaryServiceBranch::air)&&
               static_cast<unsigned>(p.doctrine)<=
                   static_cast<unsigned>(MilitaryDoctrine::maneuver)&&
               p.standing_target>=0&&p.regional_reserve_target>=0&&
               p.daily_enlist_limit>=0&&p.equipment_target>=0&&
               p.ammunition_target>=0&&p.spare_parts_target>=0&&
               p.daily_procurement_limit>=0&&p.daily_drill_limit>=0&&
               p.daily_repair_limit>=0&&p.daily_budget>=0&&
               p.treasury_cash_reserve>=0&&
               p.drill_fee>=0&&p.repair_fee>=0,
               "unlawful or invalid military programme");
        if(stage_==9)
            ensure(executive_head(p.country)==prime,
                   "military programme lacks legal executive authorization");
        if(p.daily_drill_limit>0||p.daily_repair_limit>0)
            ensure(actors_.contains(p.service_provider)&&
                   p.service_provider!=country_treasury(p.country)&&
                   (p.daily_drill_limit==0||p.drill_fee>0)&&
                   (p.daily_repair_limit==0||p.repair_fee>0),
                   "military instruction/repair needs paid real provider");
        if(p.branch==MilitaryServiceBranch::army)
            ensure(p.equipment_good=="rifle"||
                   p.equipment_good=="musket"||
                   p.equipment_good=="small_arms",
                   "army small arms must be a real equipment type");
        const auto old=peacetime_military_programs_.find(p.unit);
        if(old!=peacetime_military_programs_.end()) {
            auto& state=peacetime_military_states_[p.unit];
            if(old->second.equipment_good!=p.equipment_good)
                ensure(state.worn_equipment==0,
                       "unrepaired equipment cannot silently change category");
            if(old->second.doctrine!=p.doctrine)
                state.proficiency_ppm=state.proficiency_ppm*3/4;
        }
        peacetime_military_programs_[p.unit]=std::move(p);
        events_.push_back("military-program-adopted");
    }
    // Stage7 procurement reuses the C physical inventory and money ledger.
    // Material cannot teleport: only suppliers in the deployed region qualify.
    void peacetime_military_support(const std::string& unit) {
        require_stage({7});
        const auto& p=peacetime_military_programs_.at(unit);
        const auto& deployment=army_deployments_.at(unit);
        ensure(p.country==deployment.country,"military policy foreign unit");
        if(!has_country_treasury(p.country))return;
        const auto& treasury=country_treasury(p.country);
        const std::string region=deployment.region;
        Money funds=std::min(p.daily_budget,
            std::max<Money>(0,phase_d_cash_available(treasury)-
                               p.treasury_cash_reserve));
        Quantity procurement_left=p.daily_procurement_limit;
        const auto acquire=[&](const std::string& good,Quantity target) {
            if(target<=stock(unit,region,good))return;
            auto shortage=target-stock(unit,region,good);
            if(treasury!=unit) {
                const Quantity locally=std::min(shortage,
                    phase_d_material_available(treasury,region,good));
                if(locally>0) {
                    phase_g_transfer_goods(treasury,unit,region,good,locally);
                    shortage-=locally;
                }
            }
            if(shortage<=0||procurement_left<=0||funds<=0||
               !has_market(region,good))return;
            const Money price=market(region,good).price;
            if(price<=0)return;
            std::vector<std::string> suppliers;
            for(const auto& [key,available]:physical_inventory())
                if(key.region_id==region&&key.good_id==good&&
                   available>0&&key.holder_id!=treasury&&
                   actors_.contains(key.holder_id)&&
                   !firm_bankrupt(key.holder_id))
                    suppliers.push_back(key.holder_id);
            for(const auto& supplier:suppliers) {
                if(shortage<=0||procurement_left<=0||funds<price)break;
                const Quantity quantity=std::min({
                    shortage,procurement_left,
                    phase_d_material_available(supplier,region,good),
                    static_cast<Quantity>(funds/price)});
                if(quantity<=0)continue;
                trade(supplier,treasury,region,good,quantity,price);
                if(treasury!=unit)
                    phase_g_transfer_goods(treasury,unit,region,good,quantity);
                shortage-=quantity;
                procurement_left-=quantity;
                funds-=phaseb::mul_checked(quantity,price);
                events_.push_back("military-funded-procurement");
            }
        };
        acquire(p.equipment_good,p.equipment_target);
        acquire("ammunition",p.ammunition_target);
        acquire("spare_parts",p.spare_parts_target);
        if(p.branch!=MilitaryServiceBranch::army)
            acquire("fuel",p.ammunition_target);
        const Quantity equipment_on_hand=stock(unit,region,p.equipment_good);
        const Quantity assigned=assigned_equipment(unit,region,p.equipment_good);
        if(equipment_on_hand>assigned&&p.equipment_target>assigned)
            assign_equipment(unit,region,p.equipment_good,
                std::min(equipment_on_hand-assigned,p.equipment_target-assigned));
        auto& state=peacetime_military_states_[unit];
        const Quantity repair=std::min({
            state.worn_equipment,p.daily_repair_limit,
            phase_d_material_available(unit,region,"spare_parts"),
            p.repair_fee>0?static_cast<Quantity>(funds/p.repair_fee):Quantity{0}});
        if(repair>0) {
            const Money cost=phaseb::mul_checked(repair,p.repair_fee);
            pay(treasury,p.service_provider,cost);
            consume(unit,region,"spare_parts",repair);
            funds-=cost;
            state.worn_equipment-=repair;
            events_.push_back("military-paid-maintenance");
        }
        // The commissioned hull's existing physical HP is the only ship
        // condition ledger. Repairs consume REAL spare parts and paid work.
        if(p.branch==MilitaryServiceBranch::navy&&p.repair_fee>0&&
           p.daily_repair_limit>repair) {
            for(auto& [hull_id,hull]:p1_naval_hulls_) {
                (void)hull_id;
                if(hull.unit!=unit||!hull.commissioned||
                   hull.current_hp>=hull.max_hp)continue;
                const Quantity service=std::min({
                    p.daily_repair_limit-repair,
                    static_cast<Quantity>(hull.max_hp-hull.current_hp),
                    phase_d_material_available(unit,region,"spare_parts"),
                    static_cast<Quantity>(funds/p.repair_fee)});
                if(service<=0)break;
                const Money paid=phaseb::mul_checked(service,p.repair_fee);
                pay(treasury,p.service_provider,paid);
                consume(unit,region,"spare_parts",service);
                hull.current_hp+=service;
                funds-=paid;
                events_.push_back("real-shipyard-repair");
                break;
            }
        }
        // Training requires living assigned personnel, serviceable issued
        // equipment, real drill ammunition and a paid instructor.
        const Quantity usable=std::max<Quantity>(0,
            assigned_equipment(unit,region,p.equipment_good)-
            state.worn_equipment);
        const Quantity drill=std::min({
            p.daily_drill_limit,static_cast<Quantity>(active_strength(unit)),
            usable,phase_d_material_available(unit,region,"ammunition"),
            p.drill_fee>0?static_cast<Quantity>(funds/p.drill_fee):Quantity{0}});
        if(drill>0) {
            const Money cost=phaseb::mul_checked(drill,p.drill_fee);
            pay(treasury,p.service_provider,cost);
            consume(unit,region,"ammunition",drill);
            const auto remaining=1'000'000-state.proficiency_ppm;
            state.proficiency_ppm+=static_cast<std::int32_t>(std::min<Quantity>(
                remaining,std::min<Quantity>(drill,200)*5'000));
            state.worn_equipment=std::min(
                assigned_equipment(unit,region,p.equipment_good),
                phaseb::add_checked(state.worn_equipment,drill/10));
            events_.push_back("military-real-paid-drill");
        } else if(state.proficiency_ppm>0) {
            // Repeated peacetime neglect slowly degrades prepared capability.
            state.proficiency_ppm=std::max(0,state.proficiency_ppm-100);
        }
    }
    // Stage10 AFTER the day's battles: enlist/demobilize only actual POP.
    // The reserve pool remains civilian-employed and is never duplicated.
    [[nodiscard]] People peacetime_military_staff(
            const std::string& unit,People regional_reserves_hint=-1) {
        require_stage({10});
        const auto& p=peacetime_military_programs_.at(unit);
        const auto& deployment=army_deployments_.at(unit);
        const auto region=deployment.region;
        if(sovereignty_.at(region)!=p.country)return regional_reserves_hint;
        People quota=p.daily_enlist_limit;
        if(quota<=0)return regional_reserves_hint;
        if(active_strength(unit)==p.standing_target&&
           p.regional_reserve_target==0)return regional_reserves_hint;
        People regional_reserves=regional_reserves_hint>=0?
            regional_reserves_hint:
            military_regional_reserves(p.country,region);
        if(active_strength(unit)>p.standing_target) {
            People excess=std::min(quota,active_strength(unit)-p.standing_target);
            std::vector<Id> members;
            for(const auto& [id,n]:units_.at(unit))
                if(n>0)members.push_back(id);
            for(const auto id:members) {
                if(excess<=0)break;
                const People n=unit_slice_strength(unit,id);
                if(n<=0)continue;
                const People leaving=std::min(n,excess);
                demobilize(unit,id,leaving);
                regional_reserves=phaseb::add_checked(
                    regional_reserves,leaving);
                excess-=leaving;
                quota-=leaving;
                events_.push_back("military-peacetime-demobilization");
            }
        }
        const auto authorized=p2_rule(p.country,p.country,
            P2ClauseKind::conscription_authorized).value_or(
                conscription_enabled_?1:0)!=0;
        if(!authorized||quota<=0)return regional_reserves;
        const auto eligible=[&](Id id,phaseb::Service service) {
            if(!people_.has_slice(id))return false;
            const auto& row=people_.slice(id);
            const auto& d=people_.demographic(row.key.demographic);
            const auto age=people_.age_months_slice(id);
            return row.count>0&&d.region==region&&
                d.service==service&&d.citizenship=="citizen"&&
                age>=18*12&&age<60*12;
        };
        const auto snapshot_ids=[&]() {
            std::vector<Id> ids;
            for(const auto& [id,row]:people_.slices()) {
                (void)row;
                ids.push_back(id);
            }
            return ids;
        };
        People needed=std::max<People>(
            0,p.standing_target-active_strength(unit));
        const bool requires_peasant=peasant_only_draft(p.country);
        for(const auto service:{phaseb::Service::reserve,
                                phaseb::Service::civilian}) {
            if(needed<=0||quota<=0)break;
            for(const auto id:snapshot_ids()) {
                if(needed<=0||quota<=0)break;
                if(!eligible(id,service))continue;
                const auto& row=people_.slice(id);
                const auto& econ=people_.economic(row.key.economic);
                const auto model=p2_selected_law(p.country,"army_model");
                if(requires_peasant&&econ.profession!="peasant")continue;
                People recruited=std::min({needed,quota,row.count});
                if(model) {
                    const auto rate=politics::catalogue().modifier(
                        *model,"state_conscription_rate_add");
                    if(rate&&rate->value_ppm>0&&!rate->boolean)
                        recruited=std::min(recruited,p4_scaled(
                            row.count,conscription_limit_ppm(p.country,rate->value_ppm),1'000'000));
                }
                if(recruited<=0)continue;
                mobilize(id,recruited,unit);
                if(service==phaseb::Service::reserve)
                    regional_reserves-=recruited;
                needed-=recruited;quota-=recruited;
                events_.push_back("military-peacetime-enlistment");
            }
        }
        if(quota<=0||p.regional_reserve_target==0)return regional_reserves;
        // One regional reserve pool is shared by all formations of a nation.
        People regional_target=0;
        for(const auto& [other,policy]:peacetime_military_programs_) {
            (void)other;
            if(policy.country==p.country&&
               army_deployments_.at(policy.unit).region==region)
                regional_target=std::max(
                    regional_target,policy.regional_reserve_target);
        }
        People reserve_needed=std::max<People>(
            0,regional_target-regional_reserves);
        if(reserve_needed<=0)return regional_reserves;
        for(const auto id:snapshot_ids()) {
            if(reserve_needed<=0||quota<=0)break;
            if(!eligible(id,phaseb::Service::civilian))continue;
            const auto row=people_.slice(id);
            const People n=std::min({reserve_needed,quota,row.count});
            const People employed=std::min(n,people_.employed(id));
            auto d=people_.demographic(row.key.demographic);
            d.service=phaseb::Service::reserve;
            const Id reserve_demo=people_.demographic_profile(d);
            people_.transfer(id,n,reserve_demo,row.key.economic,
                row.key.household,phaseb::EventKind::enlistment,
                employed,"real-regional-reserve-enrolment");
            reserve_needed-=n;quota-=n;
            regional_reserves=phaseb::add_checked(regional_reserves,n);
            events_.push_back("military-peacetime-reserve-enrolment");
        }
        return regional_reserves;
    }
    void seed_unit(std::string unit) {
        ensure(stage_ == -1 && commit_id_ == 0 && !unit.empty() && !units_.contains(unit), "bad unit");
        register_typed(EntityKind::unit,unit);
        units_.emplace(std::move(unit), std::map<Id, People>{});
    }
    // Army national command and actual location are separate from the
    // civilian sovereignty of the province containing its soldiers.
    void seed_army_deployment(const std::string& unit,
                              const std::string& country,
                              const std::string& region) {
        ensure(stage_==-1&&commit_id_==0&&units_.contains(unit)&&
               governments_.contains(country)&&
               sovereignty_.contains(region)&&
               !army_deployments_.contains(unit),
               "invalid historical military deployment");
        ensure(sovereignty_.at(region)==country||
               military_control_.at(region)==country,
               "initial army not on its country's controlled territory");
        army_deployments_.emplace(unit,ArmyDeployment{unit,country,region});
    }
    [[nodiscard]] const std::map<std::string,ArmyDeployment>&
            army_deployments()const{return army_deployments_;}
    [[nodiscard]] const std::map<Id,People>& unit_slices(
            const std::string& unit)const {
        return units_.at(unit);
    }
    void phase_time_move_army(const std::string& unit,
                              const std::string& destination,
                              Quantity carried_ammunition=0) {
        require_stage({10});
        auto it=army_deployments_.find(unit);
        ensure(it!=army_deployments_.end()&&
               sovereignty_.contains(destination)&&
               active_strength(unit)>0&&carried_ammunition>=0 &&
               carried_ammunition<=active_strength(unit),
               "invalid real army move");
        const auto old=it->second.region;
        ensure(old!=destination,"army must actually move");
        ensure(stock(unit,old,"ammunition")>=carried_ammunition,
               "army march has no physical ammunition");
        if(carried_ammunition>0) {
            if(phase_d_reservation_mode_)
                resources_.assert_goods_available(
                    {unit,old,"ammunition"},carried_ammunition,
                    stock(unit,old,"ammunition"));
            goods_.transfer({unit,old,"ammunition"},
                            {unit,destination,"ammunition"},
                            carried_ammunition);
        }
        // Issued rifles/field equipment are physically carried by this
        // same army. Spare, unassigned depots stay behind in their region.
        std::vector<std::pair<std::string,Quantity>> carried_equipment;
        for(const auto& [key,units]:equipment_assignment_) {
            const auto& [assigned_unit,region,good]=key;
            if(assigned_unit==unit&&region==old&&units>0)
                carried_equipment.emplace_back(good,units);
        }
        for(const auto& [good,units]:carried_equipment) {
            if(good=="ammunition") {
                // Ammunition was already physically transferred above; moving
                // its issued-accounting tag must not transfer it a second time.
                const Quantity tagged=std::min(units,carried_ammunition);
                if(tagged>0) {
                    const auto next=std::make_tuple(unit,destination,good);
                    equipment_assignment_[next]=phaseb::add_checked(
                        equipment_assignment_[next],tagged);
                    if(tagged==units)
                        equipment_assignment_.erase({unit,old,good});
                    else equipment_assignment_[{unit,old,good}]-=tagged;
                }
                continue;
            }
            ensure(stock(unit,old,good)>=units,
                   "army has no documented physical issued equipment");
            if(phase_d_reservation_mode_)
                resources_.assert_goods_available({unit,old,good},units,
                    stock(unit,old,good));
            const auto next=std::make_tuple(unit,destination,good);
            ensure(equipment_assignment_[next]<=
                   std::numeric_limits<Quantity>::max()-units,
                   "equipment moving overflows destination assignment");
            goods_.transfer({unit,old,good},{unit,destination,good},units);
            equipment_assignment_[next]=phaseb::add_checked(
                equipment_assignment_[next],units);
            equipment_assignment_.erase({unit,old,good});
        }
        it->second.region=destination;
        events_.push_back("dated-physical-army-march");
    }
    void seed_active(std::string unit, Id slice) {
        ensure(stage_ == -1 && commit_id_ == 0, "seed active after start");
        ensure(units_.contains(unit), "unknown unit");
        const auto& s = people_.slice(slice);
        ensure(people_.demographic(s.key.demographic).service == phaseb::Service::active, "not active");
        ensure(assigned(slice) == 0, "duplicate service assignment");
        units_[unit][slice] = s.count;
    }
    void seed_shares(const std::string& asset, const std::string& holder, Money units) {
        ensure(stage_ == -1 && commit_id_ == 0 && units > 0 &&
               actors_.contains(holder) && !tracked_assets_.contains(asset) &&
               !asset.empty(), "invalid share issue");
        ownership_.issue(asset, holder, units);
        tracked_assets_.insert(asset);
        ensure_security_account(holder, asset);
        money_.post({unique("share-seed"), "opening securities ownership", {
            {security_account(holder, asset), units, 0},
            {account(holder, "capital"), 0, units}}});
    }
    [[nodiscard]] Money shares(const std::string& asset, const std::string& holder) const {
        return ownership_.units(asset, holder);
    }
    // V1 fixed book price = one minor monetary unit per issued share.
    // This is a validated settlement slice, not a full stock exchange.
    void sell_shares(const std::string& asset, const std::string& seller,
                     const std::string& buyer, Money units) {
        require_stage({7});
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(buyer,units,cash(buyer));
        ensure(tracked_assets_.contains(asset) && units > 0 &&
               actors_.contains(seller) && actors_.contains(buyer) &&
               buyer != seller && shares(asset, seller) >= units &&
               cash(buyer) >= units, "invalid security transfer");
        // Apply actual enacted command ownership law only when the share
        // registry is demonstrably bound to a physical firm and one
        // unambiguous sovereign jurisdiction. Unbound securities remain
        // governed by the existing ownership ledger, never guessed.
        if(asset.rfind("company:",0)==0) {
            const auto firm=asset.substr(8);
            std::string sovereign;
            for(const auto& [site_id,site]:facilities_) {
                (void)site_id;
                if(site.owner!=firm)continue;
                const auto juris=sovereignty_.find(site.region);
                if(juris==sovereignty_.end())continue;
                ensure(sovereign.empty()||sovereign==juris->second,
                       "P2 multinational title transfer needs legal allocation");
                sovereign=juris->second;
            }
            if(!sovereign.empty()&&
               p2_selected_law(sovereign,"economic_system")==
                   std::optional<std::string>("command_economy")) {
                ensure(has_country_treasury(sovereign)&&
                       buyer==country_treasury(sovereign),
                       "P2 command-economy corporate titles require state buyer");
            }
        }
        ensure_security_account(buyer, asset);
        ownership_.transfer(asset, seller, buyer, units);
        money_.post({unique("share-sale"), "share ownership and cash swap", {
            {security_account(buyer, asset), units, 0},
            {account(buyer, "cash"), 0, units},
            {account(seller, "cash"), units, 0},
            {security_account(seller, asset), 0, units}}});
        events_.push_back("security-transfer");
    }
    void declare_dividend(const std::string& asset, const std::string& payer,
                          const std::string& holder, Money amount) {
        require_stage({9});
        ensure(!asset.empty() && tracked_assets_.contains(asset) &&
               actors_.contains(payer) && actors_.contains(holder) &&
               payer != holder && amount > 0 && shares(asset, holder) > 0 &&
               !dividends_.contains(asset + ":" + holder),
               "invalid dividend declaration");
        dividends_[asset + ":" + holder] = {asset, payer, holder, amount, month() + 1};
        events_.push_back("dividend-declared");
    }
    void pay_dividend(const std::string& asset, const std::string& holder) {
        require_stage({5});
        const std::string id = asset + ":" + holder;
        ensure(dividends_.contains(id), "no dividend payable");
        const auto d = dividends_.at(id);
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(d.payer,d.amount,cash(d.payer));
        ensure(d.due <= month() && cash(d.payer) >= d.amount,
               "dividend not yet due or unfunded");
        Money paid=d.amount;
        // The unfunded fraction of a government dividend stays as the
        // firm's actual retained capital, never a fictional transfer.
        for(const auto& [country,government]:governments_) {
            (void)government;
            if(!has_country_treasury(country)||
               country_treasury(country)!=holder)continue;
            const auto admin=p1_bureaucracy(country);
            if(admin.capacity.complete)
                paid=phaseb::mul_checked(d.amount,
                    1'000'000-admin.dividend_waste_ppm)/1'000'000;
            break;
        }
        if(paid>0)post_paid_dividend(d.payer,holder,paid);
        dividends_.erase(id);
        events_.push_back("dividend-paid");
    }
    // The first automatic slice is a sole registered household owner,
    // not a proxy for all public or mixed forms of building ownership.
    void phase_time_share_private_goods_surplus(
            const std::map<std::string,Money>& firm_reserves,
            const std::function<void(const std::string&,Money)>& observe_net={}) {
        require_stage({5});
        // Resolve live owners, not the location of the firm or its customers.
        // A pooled wallet can be taxed only if all of its resident slices
        // are in incorporated territory of one known country.
        const auto living_households=household_tax_residence(true);
        std::map<std::string,int> collectible_rates;
        std::optional<P1PopulationTotals> population;
        for(const auto& [firm,reserve]:firm_reserves)
            phase_time_pay_private_goods_surplus(firm,reserve,living_households,
                                                 collectible_rates,population,observe_net);
    }
private:
    // Preserve all living wallets for the dividend eligibility check. A
    // nonempty country additionally proves all members share that status
    // and jurisdiction; a missing/mixed/unknown status never proves it.
    [[nodiscard]] std::map<std::string,std::string> household_tax_residence(
            bool incorporated)const {
        std::map<std::string,std::string> households;
        for(const auto& [id,row]:people_.slices()) {
            (void)id;
            if(row.count<=0)continue;
            const auto& region=people_.demographic(row.key.demographic).region;
            const auto owner=sovereignty_.find(region);
            const std::string country=owner!=sovereignty_.end()&&
                p1_region_incorporated(region)==std::optional<bool>{incorporated}
                ?owner->second:std::string{};
            const auto [entry,first]=households.try_emplace(
                "HH:"+std::to_string(row.key.household),country);
            if(!first&&entry->second!=country)entry->second.clear();
        }
        return households;
    }
    void phase_time_pay_private_goods_surplus(
            const std::string& firm,Money reserve,
            const std::map<std::string,std::string>& living_households,
            std::map<std::string,int>& collectible_rates,
            std::optional<P1PopulationTotals>& population,
            const std::function<void(const std::string&,Money)>& observe_net) {
        ensure(reserve>=0,"negative firm operating reserve");
        const auto asset="company:"+firm;
        if(!actors_.contains(firm)||!is_private_registered_company(firm)||
           firm_bankrupt(firm)||
           outstanding_worker_wages(firm)>0||outstanding_loan(firm)>0||
           money_.balance(account(firm,"debt"))!=0||
           money_.balance(account(firm,"reparations_payable"))!=0||
           (money_.has_account(account(firm,"bond_coupon_payable"))&&
            money_.balance(account(firm,"bond_coupon_payable"))!=0))return;
        for(const auto& [id,claim]:dividends_) {
            (void)id;
            if(claim.payer==firm)return;
        }
        const auto holders=ownership_.holders(asset);
        if(holders.size()!=1)return;
        const auto& holder=holders.begin()->first;
        const auto household=living_households.find(holder);
        if(holder==firm||!actors_.contains(holder)||
           household==living_households.end())return;
        const auto free=phase_d_cash_available(firm);
        const auto receipts=private_goods_receipts(firm);
        const auto expenses=money_.balance(account(firm,"expense"));
        const auto paid_key=account(firm,"paid_equity_distributions");
        const auto paid=money_.has_account(paid_key)?money_.balance(paid_key):0;
        if(free<=reserve||receipts<=expenses||receipts-expenses<=paid)return;
        const Money distributable=std::min(free-reserve,receipts-expenses-paid);
        const auto& country=household->second;
        Money tax=0;
        std::string treasury;
        if(!country.empty()&&has_country_treasury(country)) {
            const auto [rate,first]=collectible_rates.try_emplace(country);
            if(first) {
                rate->second=canonical_dividend_tax_ppm(p2_taxation_choice(country),
                    country_wage_tax_level(country).value_or(WageTaxLevel::medium));
                if(rate->second>0) {
                    const auto admin=p1_bureaucracy_for_batch(country,population);
                    if(admin.capacity.complete)
                        rate->second=static_cast<int>(p4_scaled(
                            rate->second,1'000'000-admin.tax_waste_ppm,1'000'000));
                }
            }
            treasury=country_treasury(country);
            if(holder!=treasury)tax=p4_scaled(distributable,rate->second,1'000'000);
        }
        post_paid_dividend(firm,holder,distributable,treasury,tax);
        if(observe_net&&distributable>tax)observe_net(holder,distributable-tax);
        events_.push_back("automatic-registered-household-dividend-paid");
    }
public:
    void issue_bond(const std::string& bond_id, const std::string& government,
                    const std::string& buyer, Money face) {
        require_stage({1});
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(buyer,face,cash(buyer));
        ensure(!bond_id.empty() && face > 0 && actors_.contains(government) &&
               actors_.contains(buyer) && government != buyer && cash(buyer) >= face &&
               !tracked_assets_.contains("bond:" + bond_id), "unfunded bond issue");
        // Separate actual bank principal from new sovereign securities before
        // the common historical debt account receives the bond liability.
        if(!bank_principal_by_borrower_.contains(government))
            bank_principal_by_borrower_[government]=outstanding_loan(government);
        const auto asset = "bond:" + bond_id;
        ownership_.issue(asset, buyer, face);
        tracked_assets_.insert(asset);
        ensure_security_account(buyer, asset);
        money_.post({unique("bond"), "paid bond subscription", {
            {account(government, "cash"), face, 0},
            {account(government, "debt"), 0, face},
            {security_account(buyer, asset), face, 0},
            {account(buyer, "cash"), 0, face}}});
        events_.push_back("bond-issued-paid");
    }
    [[nodiscard]] Money sovereign_bond_principal(const std::string& country)const {
        Money total=0;
        for(const auto& [id,bond]:sovereign_bonds_) {
            if(bond.country!=country)continue;
            for(const auto& [holder,units]:ownership_.holders("bond:"+id)) {
                (void)holder;
                total=phaseb::add_checked(total,units);
            }
        }
        return total;
    }
    [[nodiscard]] Money matured_sovereign_bond_principal(
            const std::string& country,std::int64_t today) const {
        Money due=0;
        for(const auto& [id,bond]:sovereign_bonds_) {
            if(bond.country!=country||bond.maturity_day>today)continue;
            // Read the same conserved total that actual redemption reduces.
            due=phaseb::add_checked(due,ownership_.outstanding_units("bond:"+id));
        }
        return due;
    }
    [[nodiscard]] const std::map<std::string,SovereignBond>& sovereign_bonds()const {
        return sovereign_bonds_;
    }
    // Secondary bond exchange at an agreed LIMIT price, settled with
    // existing C cash and original C security title. No market-maker
    // deposits, synthetic buyers, proxy ownership or notional stock.
    void exchange_sovereign_bond(const std::string& id,
                                  const std::string& seller,
                                  const std::string& buyer,
                                  Money face_units,
                                  int price_ppm) {
        require_stage({7});
        const auto bond=sovereign_bonds_.find(id);
        ensure(bond!=sovereign_bonds_.end()&&!seller.empty()&&
               !buyer.empty()&&seller!=buyer&&
               buyer!=bond->second.treasury&&
               seller!=bond->second.treasury&&
               actors_.contains(seller)&&actors_.contains(buyer)&&
               !bankrupt_firms_.contains(buyer)&&
               face_units>0&&price_ppm>0&&price_ppm<=5'000'000,
               "invalid real sovereign security exchange");
        const auto asset="bond:"+id;
        ensure(shares(asset,seller)>=face_units,
               "bond seller does not own the security");
        const Money cash_price=phaseb::add_checked(
            phaseb::mul_checked(face_units/1'000'000,price_ppm),
            phaseb::mul_checked(face_units%1'000'000,price_ppm)/
                    1'000'000);
        ensure(cash_price>0&&
               phase_d_cash_available(buyer)>=cash_price,
               "bond buyer lacks actual funds");
        ensure_security_account(buyer,asset);
        std::vector<Posting> postings{
            {account(seller,"cash"),cash_price,0},
            {security_account(seller,asset),0,face_units},
            {security_account(buyer,asset),face_units,0},
            {account(buyer,"cash"),0,cash_price}};
        if(cash_price>face_units) {
            const Money premium=cash_price-face_units;
            postings.push_back({account(seller,"revenue"),0,premium});
            postings.push_back({account(buyer,"expense"),premium,0});
        }else if(face_units>cash_price){
            const Money discount=face_units-cash_price;
            postings.push_back({account(seller,"expense"),discount,0});
            postings.push_back({account(buyer,"revenue"),0,discount});
        }
        money_.post({unique("sovereign-secondary-trade"),
                     "real discount/premium settlement of existing title",
                     postings});
        ownership_.transfer(asset,seller,buyer,face_units);
        events_.push_back("actual-secondary-government-bond-trade");
    }
    [[nodiscard]] bool has_active_sovereign_bonds()const {
        if(!sovereign_coupon_due_.empty())return true;
        for(const auto& [id,bond]:sovereign_bonds_) {
            (void)bond;
            for(const auto& [owner,units]:ownership_.holders("bond:"+id)) {
                (void)owner;
                if(units>0)return true;
            }
        }
        return false;
    }
    // The investor must have the actual cash. Signing a budget does not
    // create fictitious bond demand or state funds.
    void issue_sovereign_bond(const std::string& id,
                              const std::string& country,
                              const std::string& prime_minister,
                              const std::string& buyer,Money face,
                              int coupon_ppm,std::int64_t today,
                              std::int64_t maturity_day) {
        require_stage({1});
        ensure(governments_.contains(country)&&
               executive_head(country)==prime_minister&&
               has_country_treasury(country)&&
               !sovereign_bonds_.contains(id)&&coupon_ppm>=0&&
               coupon_ppm<=1'000'000&&today>=0&&maturity_day>today,
               "unlawful or unbacked sovereign bond offer");
        const auto& treasury=country_treasury(country);
        ensure(treasury!=buyer,"government cannot self-buy its bond");
        issue_bond(id,treasury,buyer,face);
        sovereign_bonds_.emplace(id,SovereignBond{
            id,country,treasury,face,coupon_ppm,today,maturity_day});
        events_.push_back("real-sovereign-bond-financed");
    }
private:
    [[nodiscard]] static std::pair<Money,Money> sovereign_daily_coupon(
            Money principal,int coupon_ppm,Money carry) {
        constexpr Money denominator=365'000'000;
        const Money whole=phaseb::mul_checked(principal/denominator,coupon_ppm);
        const Money part=phaseb::add_checked(
            phaseb::mul_checked(principal%denominator,coupon_ppm),carry);
        return {phaseb::add_checked(whole,part/denominator),part%denominator};
    }
public:
    // Only today's newly accrued coupon, not already payable arrears.
    // Read the same per-holder carry as actual native settlement without
    // mutating it; unissued, redeemed and zero-coupon titles cannot cost cash.
    [[nodiscard]] Money new_sovereign_coupons_due_today(
            const std::string& country,std::int64_t today)const {
        Money total=0;
        for(const auto& [id,bond]:sovereign_bonds_) {
            const auto asset="bond:"+id;
            if(bond.country!=country||today<=bond.issue_day||bond.coupon_ppm<=0||
               ownership_.outstanding_units(asset)<=0)continue;
            for(const auto& [holder,principal]:ownership_.holders(asset)) {
                if(principal<=0)continue;
                const auto fraction=sovereign_coupon_fraction_.find({id,holder});
                const Money carry=fraction==sovereign_coupon_fraction_.end()?0:fraction->second;
                total=phaseb::add_checked(total,
                    sovereign_daily_coupon(principal,bond.coupon_ppm,carry).first);
            }
        }
        return total;
    }
    // Read at auction and before discretionary payments. Actual interest
    // accrual and redemption remain exclusively in bond servicing.
    [[nodiscard]] Money sovereign_service_due(const std::string& country,
                                               std::int64_t today)const {
        Money due=matured_sovereign_bond_principal(country,today);
        for(const auto& [key,amount]:sovereign_coupon_due_)
            if(sovereign_bonds_.at(key.first).country==country)
                due=phaseb::add_checked(due,amount);
        return phaseb::add_checked(due,new_sovereign_coupons_due_today(country,today));
    }
    void phase_time_service_sovereign_bonds(std::int64_t today) {
        require_stage({5});
        ensure(today>=0,"invalid sovereign bond servicing day");
        for(const auto& [id,bond]:sovereign_bonds_) {
            if(today<=bond.issue_day)continue;
            const auto holders=ownership_.holders("bond:"+id);
            for(const auto& [holder,principal]:holders) {
                if(principal<=0||bond.coupon_ppm<=0)continue;
                const auto key=std::make_pair(id,holder);
                const auto [coupon,carry]=sovereign_daily_coupon(
                    principal,bond.coupon_ppm,sovereign_coupon_fraction_[key]);
                sovereign_coupon_fraction_[key]=carry;
                if(coupon<=0)continue;
                const auto payable=account(bond.treasury,"bond_coupon_payable");
                const auto receivable=account(holder,"bond_coupon_receivable");
                if(!money_.has_account(payable))
                    money_.add_account(payable,bond.treasury,AccountType::liability);
                if(!money_.has_account(receivable))
                    money_.add_account(receivable,holder,AccountType::asset);
                money_.post({unique("bond-coupon-accrual"),
                    "interest on outstanding real government security",{
                    {account(bond.treasury,"expense"),coupon,0},
                    {payable,0,coupon},
                    {receivable,coupon,0},
                    {account(holder,"revenue"),0,coupon}}});
                sovereign_coupon_due_[key]=phaseb::add_checked(
                    sovereign_coupon_due_[key],coupon);
            }
        }
        for(auto it=sovereign_coupon_due_.begin();
            it!=sovereign_coupon_due_.end();) {
            const auto& [id,holder]=it->first;
            const auto& bond=sovereign_bonds_.at(id);
            const Money free=std::max<Money>(0,
                phase_d_cash_available(bond.treasury));
            const Money paid=std::min(it->second,free);
            if(paid<=0){++it;continue;}
            money_.post({unique("bond-coupon-paid"),
                         "interest paid from existing country cash",{
                {account(bond.treasury,"bond_coupon_payable"),paid,0},
                {account(bond.treasury,"cash"),0,paid},
                {account(holder,"cash"),paid,0},
                {account(holder,"bond_coupon_receivable"),0,paid}}});
            it->second-=paid;
            if(it->second==0)it=sovereign_coupon_due_.erase(it);
            else ++it;
        }
        for(const auto& [id,bond]:sovereign_bonds_) {
            if(today<bond.maturity_day)continue;
            const auto asset="bond:"+id;
            const auto holders=ownership_.holders(asset);
            for(const auto& [holder,principal]:holders) {
                if(principal<=0)continue;
                const Money free=std::max<Money>(0,
                    phase_d_cash_available(bond.treasury));
                const Money paid=std::min(principal,free);
                if(paid<=0)continue; // valid unpaid maturing principal
                money_.post({unique("sovereign-bond-redemption"),
                    "cash-financed repayment of actual government bonds",{
                    {account(bond.treasury,"debt"),paid,0},
                    {account(bond.treasury,"cash"),0,paid},
                    {account(holder,"cash"),paid,0},
                    {security_account(holder,asset),0,paid}}});
                ownership_.redeem(asset,holder,paid);
                events_.push_back("sovereign-principal-actually-repaid");
            }
        }
    }
    void seed_public_institution(const std::string& id,const std::string& operator_id,
                                 const std::string& region,const std::string& medicine,
                                 People monthly_slots,People patients_per_worker=3) {
        ensure(stage_==-1&&commit_id_==0&&!id.empty()&&
               actors_.contains(operator_id)&&!region.empty()&&!medicine.empty()&&
               monthly_slots>0&&patients_per_worker>0&&!public_institutions_.contains(id),
               "invalid public institution");
        public_institutions_[id]={id,operator_id,region,medicine,monthly_slots,patients_per_worker,0};
    }
    void enact_public_healthcare(bool enabled) {
        require_stage({9});
        ensure(governments_.empty(),"constitutional government requires authorized public law");
        scheduled_public_healthcare_[month()+1]=enabled;
        events_.push_back("public-right-next-month");
    }
    [[nodiscard]] bool has_public_healthcare_right() const {return healthcare_right_;}
    // The original untyped seeder was for clinics. Once a service has a
    // P1 type, only an actual healthcare link may use clinical routes.
    [[nodiscard]] bool public_clinic_entitled(
            const std::string& institution,std::string_view expected_country={}) const {
        const auto facility=public_institutions_.find(institution);
        if(facility==public_institutions_.end())return false;
        const auto sovereign=sovereignty_.find(facility->second.region);
        if(sovereign==sovereignty_.end()||
           (!expected_country.empty()&&sovereign->second!=expected_country))return false;
        const auto link=p1_institutions_.find(institution);
        if(link!=p1_institutions_.end()&&
           (link->second.kind!=P1InstitutionKind::healthcare||
            link->second.country!=sovereign->second))return false;
        return p2_rule(sovereign->second,sovereign->second,
            P2ClauseKind::public_healthcare_right)
            .value_or(healthcare_right_?1:0)!=0;
    }
    [[nodiscard]] People public_clinic_fundable_slots(
            const std::string& institution,const std::string& country) const {
        if(!has_country_treasury(country)||
           !public_clinic_entitled(institution,country))return 0;
        const auto& facility=public_institutions_.at(institution);
        if(facility.operator_id==country_treasury(country))return 0;
        // A legal investment level constrains demand before an appropriation.
        // Do not require cash-backed usable slots: funding can enable delivery.
        return p1_institutions_.contains(institution)?
            p1_institution_legal_capacity(institution).second:facility.monthly_slots;
    }
    void provide_public_healthcare(const std::string& institution,Id patient_slice,People patients) {
        require_stage({7});
        ensure(people_.has_slice(patient_slice)&&patients>0,
               "missing clinical population");
        ensure(public_clinic_entitled(institution),
               "public healthcare needs an entitled clinical institution");
        auto& service=public_institutions_.at(institution);
        ensure(patients<=people_.slice(patient_slice).count &&
               service.provided+patients<=service.monthly_slots &&
               patients<=positive_product(employed_by(service.operator_id),
                                           service.patients_per_worker) &&
               paid_staff_this_month_[service.operator_id]>0 &&
               stock(service.operator_id,service.region,service.good)>=patients,
               "public service cannot exceed actual paid staff facility and supplies");
        if(const auto link=p1_institutions_.find(institution);
           link!=p1_institutions_.end()&&
           link->second.kind==P1InstitutionKind::healthcare) {
            if(has_cabinet(link->second.country))
                ensure(people_.demographic(people_.slice(patient_slice).key.demographic).region==service.region,
                       "clinic must serve local patients");
            const auto capacity=p1_institution_capacity(institution);
            ensure(service.provided+patients<=capacity.usable_slots,
                   "P1 healthcare level, real payroll or staff capacity exhausted");
        }
        if(phase_d_reservation_mode_)
            resources_.assert_goods_available({service.operator_id,service.region,service.good},
                                              patients,stock(service.operator_id,service.region,service.good));
        if(phase_d_reservation_mode_)
            resources_.use_labor(service.operator_id,
                                 (patients+service.patients_per_worker-1)/service.patients_per_worker,
                                 employed_by(service.operator_id));
        goods_.consume({service.operator_id,service.region,service.good},patients);
        service.provided+=patients;
        events_.push_back("actual-public-medical-service");
    }
    [[nodiscard]] const std::map<std::string,PublicInstitution>&
            public_institutions()const{return public_institutions_;}
    [[nodiscard]] bool active_service_provider(const std::string& country,
                                               const std::string& actor)const {
        if(!has_cabinet(country))return true;
        bool linked=false;
        for(const auto& [id,link]:p1_institutions_) {
            if(link.country!=country||public_institutions_.at(id).operator_id!=actor)continue;
            const auto* p=service_portfolio(link.kind);
            if(!p||policy_active(country,*p))return true;
            linked=true;
        }
        return !linked; // unrelated civil commitments keep their own authority
    }
    [[nodiscard]] People public_services_rendered(const std::string& id) const {
        return public_institutions_.at(id).provided;
    }
    void seed_production_facility(const std::string& id,const std::string& owner,
                                  const std::string& region,Quantity capacity) {
        ensure(stage_==-1 && commit_id_==0 && !id.empty() && !facilities_.contains(id) &&
               actors_.contains(owner) && !region.empty() && capacity>0,
               "invalid facility seed");
        facilities_[id]={id,owner,region,capacity,0};
    }
    [[nodiscard]] const ProductionFacility& facility(const std::string& id) const {
        return facilities_.at(id);
    }
    [[nodiscard]] const std::map<std::string,ProductionFacility>&
            facilities()const{return facilities_;}
    // Liquidator may transfer a proven physical factory to a solvent buyer
    // only against a bona fide cash payment. Phase D updates the project
    // owner in the same staged day; no phantom title or equipment is created.
    void sell_bankrupt_facility(const std::string& site,
                               const std::string& buyer,Money price) {
        require_stage({7});
        auto& f=facilities_.at(site);
        ensure(bankrupt_firms_.contains(f.owner)&&actors_.contains(buyer)&&
               !bankrupt_firms_.contains(buyer)&&buyer!=f.owner&&
               price>0&&phase_d_cash_available(buyer)>=price,
               "unfunded or unlawful bankrupt factory purchase");
        const auto old=f.owner;
        pay(buyer,old,price);
        f.owner=buyer;
        events_.push_back("bankrupt-real-factory-cash-sale");
    }
    [[nodiscard]] std::int64_t p2_flat_national_mortality_ppm(
            const std::string& country)const {
        // There is one flat canonical mortality source. Old scenario
        // overlays may record its ID without a compatible national law.
        constexpr const char* amendment_id="amendment_draconian_blasphemy_laws";
        if(!p2_active_amendments_.contains(amendment_id))return 0;
        const auto& amendment=p2_amendments_.at(amendment_id);
        const auto& parent=p2_laws_.at(amendment.law_id);
        if(parent.country!=country||parent.tier==P2NormTier::local_ordinance||
           (!parent.scope.empty()&&parent.scope!="national")||
           !p2_is_active_base(amendment.law_id))return 0;
        const auto* law=p2_catalog_law(parent.base_choice);
        const auto* source=p2_catalog_amendment(amendment_id);
        if(!law||law->group!=politics::bare_group(parent.domain)||
           !source||!p2_catalog_amendment_applies(*source,law->id)||
           (!source->possible_country_tags.empty()&&
            !p2_catalog_list_contains(source->possible_country_tags,country)))return 0;
        static const auto flat=static_cast<std::int64_t>(std::llround(
            p2_catalog_raw_modifier(amendment_id,"state_mortality_mult")*1'000'000.0));
        return flat;
    }
    [[nodiscard]] std::int64_t p2_tax_collection_ppm(const std::string& country)const {
        return p2_active_national_enactment_points(country,
            "amendment_short_term_tax_cuts","state_tax_collection_mult");
    }
    [[nodiscard]] std::int64_t p2_colonial_outsourcing_throughput_ppm(
            const std::string& country)const {
        const auto choice=p2_selected_law(country,"colonization");
        if(choice!="colonial_exploitation"&&choice!="colonial_resettlement")return 0;
        return p2_active_national_enactment_points(country,
            "amendment_restricted_colonial_outsourcing","building_unincorporated_throughput_add");
    }
    [[nodiscard]] std::int64_t p2_homestead_migration_pull_ppm(
            const std::string& country)const {
        if(p2_selected_law(country,"land_reform")!="homesteading")return 0;
        return p2_active_national_enactment_points(country,
            "amendment_homestead_acts","state_migration_pull_unincorporated_mult");
    }
    [[nodiscard]] std::int64_t p2_nativist_migration_pull_ppm(
            const std::string& country)const {
        const auto law=p2_selected_law(country,"migration");
        if(law!="no_migration_controls"&&law!="migration_controls")return 0;
        return p2_active_national_enactment_points(country,
            "amendment_nativist_labour_market","state_migration_pull_mult");
    }
    [[nodiscard]] std::int64_t p2_agricultural_construction_ppm(
            const std::string& country)const {
        return p2_active_national_enactment_points(country,
            "amendment_vertically_integrated_agriculture",
            "building_group_bg_agriculture_construction_efficiency_add");
    }
    [[nodiscard]] std::int64_t p2_art_academy_throughput_ppm(
            const std::string& country)const {
        return p2_active_national_enactment_points(country,
            "amendment_degenerate_art","building_art_academy_throughput_add");
    }
    // Only directly authored national effects used by the commissioned
    // compensation / acquisition grievance path. Unrelated custom legal
    // slots cannot impersonate an economic-system or a compatible parent.
    [[nodiscard]] std::int64_t p2_agricultural_throughput_ppm(
            const std::string& country,std::string_view key)const {
        constexpr std::string_view agriculture="building_group_bg_agriculture_throughput_add";
        constexpr std::string_view plantations="building_group_bg_plantations_throughput_add";
        constexpr std::string_view ranching="building_group_bg_ranching_throughput_add";
        ensure(key==agriculture||key==plantations||key==ranching,
               "P2 invalid agricultural throughput key");
        if(!governments_.contains(country))return 0;
        const auto raw=[&](std::string_view source) {
            return static_cast<std::int64_t>(std::llround(
                p2_catalog_raw_modifier(source,key)*1'000'000.0));
        };
        std::int64_t legal=0;
        if(key!=ranching)
            if(const auto law=p2_selected_law(country,"economic_system");
               law&&(*law=="industry_banned"||*law=="extraction_economy"))
                legal=raw(p2_catalog_canonical_choice(*law));
        constexpr const char* communes="amendment_agricultural_communes";
        if(key==plantations||!p2_active_amendments_.contains(communes))return legal;
        const auto& amendment=p2_amendments_.at(communes);
        const auto& parent=p2_laws_.at(amendment.law_id);
        if(parent.country!=country||parent.tier==P2NormTier::local_ordinance||
           (!parent.scope.empty()&&parent.scope!="national")||
           politics::bare_group(parent.domain)!="distribution_of_power"||
           p2_catalog_canonical_choice(parent.base_choice)!="law_anarchy"||
           !p2_is_active_base(amendment.law_id))return legal;
        const auto* src=p2_catalog_amendment(communes);
        if(!src||!p2_catalog_amendment_applies(*src,parent.base_choice)||
           (!src->possible_country_tags.empty()&&
            !p2_catalog_list_contains(src->possible_country_tags,country)))return legal;
        return phaseb::add_checked(legal,raw(communes));
    }

    [[nodiscard]] std::int64_t p2_factory_nationalization_ppm(
            const std::string& country,std::string_view key)const {
        const auto raw=[&](std::string_view id) {
            return static_cast<std::int64_t>(std::llround(
                p2_catalog_raw_modifier(id,key)*1'000'000.0));
        };
        const auto eligible=[&](const P2BaseLaw& law) {
            return law.country==country&&law.tier!=P2NormTier::local_ordinance&&
                (law.scope.empty()||law.scope=="national")&&
                politics::catalogue().has(law.domain,law.base_choice);
        };
        std::int64_t result=0;
        for(const auto& [slot,id]:p2_active_base_) {
            (void)slot;
            const auto& law=p2_laws_.at(id);
            if(!eligible(law)||politics::bare_group(law.domain)!="economic_system")
                continue;
            result=raw(p2_catalog_canonical_choice(law.base_choice));
            break;
        }
        if(key=="building_nationalization_cost_mult")
            for(const char* id:{"amendment_industrial_socialization","amendment_shop_councils"}) {
                if(!p2_active_amendments_.contains(id))continue;
                const auto& amendment=p2_amendments_.at(id);
                const auto& parent=p2_laws_.at(amendment.law_id);
                const auto* source=p2_catalog_amendment(id);
                if(!eligible(parent)||!p2_is_active_base(amendment.law_id)||
                   !source||!p2_catalog_amendment_applies(*source,parent.base_choice)||
                   (!source->possible_country_tags.empty()&&
                    !p2_catalog_list_contains(source->possible_country_tags,country)))continue;
                result=phaseb::add_checked(result,raw(id));
            }
        return result;
    }
    void phase_d_transfer_factory_legal(const std::string& site,
            const std::string& buyer,Money price,Money project_book_value) {
        require_stage({7});
        auto& f=facilities_.at(site);
        const auto old=f.owner;
        ensure(actors_.contains(buyer)&&old!=buyer&&
               !firm_bankrupt(buyer)&&price>=0&&project_book_value>=0&&
               phase_d_cash_available(buyer)>=price,
               "unfunded physical factory title transfer");
        // A private sale to its own state is still nationalization and
        // cannot bypass the free-market prohibition through a lower-level
        // C ownership adapter.
        const auto& sovereign=sovereignty_.at(f.region);
        if(has_country_treasury(sovereign)&&
           buyer==country_treasury(sovereign))
            ensure(p2_factory_nationalization_ppm(sovereign,
                       "country_disable_nationalization_bool")<=0,
                   "P2 economic-system law disallows state nationalization");
        // The only permitted non-cash transfer is state nationalization
        // under a law that does not require compensation. Other property
        // transfers still require actual money and legal title.
        if(price==0) {
            const auto& country=sovereignty_.at(f.region);
            ensure(project_book_value>0&&
                   has_country_treasury(country)&&
                   buyer==country_treasury(country)&&
                   p2_factory_nationalization_ppm(country,
                       "country_disable_nationalization_without_compensation_bool")<=0,
                   "P2 law forbids uncompensated state acquisition");
        }
        const auto title="FACILITY:"+site;
        if(tracked_assets_.contains(title)) {
            ensure(ownership_.units(title,old)==1,
                   "factory and canonical legal title disagree");
            // A securities-backed title must carry its same accounting
            // ownership. Non-security facility titles have no share accounts.
            if(security_accounts_.contains({old,title})) {
                ensure_security_account(buyer,title);
                money_.post({unique("factory-title-security-transfer"),
                   "transfer real facility security title",{
                   {account(old,"capital"),1,0},
                   {security_account(old,title),0,1},
                   {security_account(buyer,title),1,0},
                   {account(buyer,"capital"),0,1}}});
            }
        }
        // A completed factory's book value is existing paid WIP, never
        // the bid itself. Transfer it only where C actually holds that asset.
        const auto old_asset=account(old,"fixed_asset");
        if(project_book_value>0&&money_.has_account(old_asset)&&
           money_.balance(old_asset)>=project_book_value) {
            const auto new_asset=account(buyer,"fixed_asset");
            if(!money_.has_account(new_asset))
                money_.add_account(new_asset,buyer,AccountType::asset);
            money_.post({unique("factory-book-value-transfer"),
                "carry existing paid fixed capital to new operator",{
                // Each owner books its own capital reallocation; the
                // distinct cash compensation below cannot balance this
                // noncash transfer across actor boundaries.
                {account(old,"capital"),project_book_value,0},
                {old_asset,0,project_book_value},
                {new_asset,project_book_value,0},
                {account(buyer,"capital"),0,project_book_value}}});
        }
        if(price>0)pay(buyer,old,price);
        if(tracked_assets_.contains(title))
            ownership_.transfer(title,old,buyer,1);
        // Only real employees of this operation face a dated workplace
        // political shock. Reduced compensation raises grievance; the
        // command economy's -75% law lowers its magnitude, but never
        // fabricates radicals or military participants.
        if(project_book_value>price&&has_government(
                 sovereignty_.at(f.region))&&
           has_country_treasury(sovereignty_.at(f.region))&&
           buyer==country_treasury(sovereignty_.at(f.region))) {
            const auto nation=sovereignty_.at(f.region);
            const double severity=std::clamp(
                1.0+p2_factory_nationalization_ppm(nation,
                      "building_nationalization_radicals_mult")/1'000'000.0,0.0,4.0);
            const double shortfall=static_cast<double>(
                project_book_value-price)/static_cast<double>(
                project_book_value);
            const auto shock=static_cast<std::int32_t>(
                40'000.0*severity*shortfall);
            if(shock>0)
                for(const auto& [slice,job]:people_.jobs()) {
                    if(job.count<=0||job.employer!=old||
                       !people_.has_slice(slice))continue;
                    const auto& dem=people_.demographic(
                        people_.slice(slice).key.demographic);
                    if(dem.region!=f.region)continue;
                    auto& view=p3_attitudes_[slice];
                    view.slice=slice;
                    view.radical_ppm=std::clamp(
                        view.radical_ppm+shock,0,1'000'000);
                    view.loyal_ppm=std::min(
                        view.loyal_ppm,1'000'000-view.radical_ppm);
                }
        }
        f.owner=buyer;
        events_.push_back(price>0?
            "funded-existing-factory-ownership-transfer":
            "lawful-uncompensated-government-factory-acquisition");
    }
    void phase_d_transfer_factory_paid(const std::string& site,
            const std::string& buyer,Money price,Money project_book_value) {
        ensure(price>0,"paid factory sale must transfer actual cash");
        phase_d_transfer_factory_legal(site,buyer,price,project_book_value);
    }
    void phase_d_transfer_factory_uncompensated(const std::string& site,
            const std::string& government,Money project_book_value) {
        phase_d_transfer_factory_legal(site,government,0,project_book_value);
    }
    // Company investment efficiency is derived strictly from existing
    // shareholder titles and their actual Phase B household occupation
    // slices. Unknown corporate/foreign investors have no guessed profession
    // bonus and no fabricated investment cash.
    [[nodiscard]] double p2_real_investment_pool_efficiency(
            const std::string& company,const std::string& country)const {
        const auto asset="company:"+company;
        if(!tracked_assets_.contains(asset))return 0.0;
        const auto holdings=ownership_.holders(asset);
        // Most businesses have no registered household shareholders.
        // Avoid all-POP scans for those firms.
        bool household_shareholder=false;
        for(const auto& [holder,units]:holdings)
            if(units>0&&holder.rfind("HH:",0)==0) {
                household_shareholder=true;break;
            }
        if(!household_shareholder)return 0.0;
        long double eligible_shares=0, weighted_shares=0;
        std::map<Id,People> members;
        for(const auto& [id,pop]:people_.slices())
            if(pop.count>0)
                members[pop.key.household]=phaseb::add_checked(
                    members[pop.key.household],pop.count);
        for(const auto& [holder,shares]:holdings) {
            if(shares<=0)continue;
            eligible_shares+=static_cast<long double>(shares);
        }
        if(eligible_shares<=0)return 0.0;
        // Use only direct canonical laws for these quotes. Generic P2
        // overlays may retain scenario/local laws and unattested amendment
        // IDs, which cannot amend private investment orders by name alone.
        const auto national_source=[&](const P2BaseLaw& law)
                ->const P2CatalogLaw* {
            if(law.country!=country||law.tier==P2NormTier::local_ordinance||
               (!law.scope.empty()&&law.scope!="national"))return nullptr;
            const auto* source=p2_catalog_law(politics::bare_law(law.base_choice));
            return source&&source->group==politics::bare_group(law.domain)?
                source:nullptr;
        };
        std::vector<std::string_view> enacted;
        for(const auto& [slot,id]:p2_active_base_) {
            (void)slot;
            if(const auto* source=national_source(p2_laws_.at(id)))
                enacted.push_back(source->id);
        }
        for(const auto& id:p2_active_amendments_) {
            const auto& amendment=p2_amendments_.at(id);
            const auto* parent=national_source(p2_laws_.at(amendment.law_id));
            if(!parent||!p2_is_active_base(amendment.law_id))continue;
            const auto* source=p2_catalog_amendment(id);
            if(!source||!p2_catalog_amendment_applies(*source,parent->id)||
               (!source->possible_country_tags.empty()&&
                !p2_catalog_list_contains(source->possible_country_tags,country)))
                continue;
            enacted.push_back(source->id);
        }
        if(enacted.empty())return 0.0;
        std::map<std::string,double> profession_rates;
        for(const auto& [id,pop]:people_.slices()) {
            if(pop.count<=0)continue;
            const auto holding=holdings.find(
                "HH:"+std::to_string(pop.key.household));
            if(holding==holdings.end()||holding->second<=0)continue;
            const auto& occupation=people_.economic(
                pop.key.economic).profession;
            std::string profession=occupation;
            if(profession=="capitalist")profession="capitalists";
            else if(profession=="farmer")profession="farmers";
            else if(profession=="aristocrat")profession="aristocrats";
            else if(profession=="shopkeeper")profession="shopkeepers";
            else if(profession=="bureaucrat")profession="bureaucrats";
            else if(profession=="clergyman")profession="clergymen";
            if(profession!="capitalists"&&profession!="farmers"&&
               profession!="aristocrats"&&profession!="shopkeepers"&&
               profession!="bureaucrats"&&profession!="clergymen")continue;
            const auto& demo=people_.demographic(pop.key.demographic);
            const auto owner=sovereignty_.find(demo.region);
            if(owner==sovereignty_.end()||owner->second!=country)continue;
            const auto total=members.at(pop.key.household);
            if(total<=0)continue;
            // One direct-source aggregation per verified profession/quote.
            const auto [rate,first]=profession_rates.try_emplace(profession,0.0);
            if(first) {
                const auto key="state_"+profession+"_investment_pool_efficiency_mult";
                for(const auto source:enacted)
                    rate->second+=p2_catalog_raw_modifier(source,key);
            }
            weighted_shares+=static_cast<long double>(holding->second)*
                static_cast<long double>(pop.count)/
                static_cast<long double>(total)*
                static_cast<long double>(rate->second);
        }
        return std::clamp(
            static_cast<double>(weighted_shares/eligible_shares),
            -0.95,3.0);
    }
    [[nodiscard]] bool p2_has_registered_company_equity(
            const std::string& owner)const {
        return tracked_assets_.contains("company:"+owner);
    }
    // The aristocratic investment-pool law changes actual private capital
    // subscribed out of household wallets. A contributor must own existing
    // company shares and contain real eligible aristocratic POP; no stock,
    // bond or deposit is issued in exchange for a synthetic contribution.
    Money p2_invest_from_aristocratic_shareholders(
            const std::string& company) {
        require_stage({7});
        if(!actors_.contains(company)||
           !p2_has_registered_company_equity(company)||
           firm_bankrupt(company))return 0;
        const auto holders=ownership_.holders("company:"+company);
        // This sole canonical source belongs to the household's sovereign
        // economic law, not an unrecognized ordinance or name-only overlay.
        static const double contribution=std::max(0.0,p2_catalog_raw_modifier(
            "law_industry_banned","state_aristocrats_investment_pool_contribution_add"));
        Money contributed=0;
        for(const auto& [holder,shares]:holders) {
            if(shares<=0||holder.rfind("HH:",0)!=0||
               !actors_.contains(holder))continue;
            People total=0,aristocrats=0;
            long double weighted_mod=0;
            for(const auto& [id,pop]:people_.slices()) {
                (void)id;
                if(pop.count<=0||
                   holder!="HH:"+std::to_string(pop.key.household))continue;
                total=phaseb::add_checked(total,pop.count);
                const auto& econ=people_.economic(pop.key.economic);
                if(econ.profession!="aristocrat"&&
                   econ.profession!="aristocrats")continue;
                const auto& dem=people_.demographic(pop.key.demographic);
                aristocrats=phaseb::add_checked(aristocrats,pop.count);
                const auto sovereign=sovereignty_.find(dem.region);
                if(sovereign==sovereignty_.end()||
                   !governments_.contains(sovereign->second)||
                   p2_selected_law(sovereign->second,"economic_system")!="industry_banned")
                    continue;
                weighted_mod+=static_cast<long double>(pop.count)*contribution;
            }
            if(total<=0||aristocrats<=0||weighted_mod<=0)continue;
            const double fraction=std::clamp(
                static_cast<double>(weighted_mod/total),0.0,0.5);
            const Money available=std::max<Money>(
                0,phase_d_cash_available(holder));
            const Money amount=static_cast<Money>(
                std::floor(static_cast<long double>(available)*fraction));
            if(amount<=0)continue;
            if(phase_d_reservation_mode_)
                resources_.assert_cash_available(
                    holder,amount,cash(holder));
            // Existing shareholder recapitalization, not a fictitious
            // sale or operating revenue. Securities remain unchanged.
            money_.post({unique("real-shareholder-capital"),
                "existing shareholder injects actual bank deposits",{
                {account(holder,"capital"),amount,0},
                {account(holder,"cash"),0,amount},
                {account(company,"cash"),amount,0},
                {account(company,"capital"),0,amount}}});
            contributed=phaseb::add_checked(contributed,amount);
        }
        if(contributed>0)
            events_.push_back("real-aristocratic-shareholder-investment");
        return contributed;
    }
    // Phase D additive bridge: material/production share C's real inventory
    // and Phase B's real employment, not an independent Phase D stock.
    [[nodiscard]] People phase_d_workforce(const std::string& owner) const {
        ensure(actors_.contains(owner), "unknown phase D employer");
        return employed_by(owner);
    }
    void phase_d_use_material(const std::string& actor,const std::string& region,
                              const std::string& good,Quantity qty) {
        require_stage({4});
        ensure(actors_.contains(actor) && qty>0 &&
               stock(actor,region,good)>=qty, "unbacked phase D material");
        resources_.assert_stage4_available({actor,region,good},qty,stock(actor,region,good));
        goods_.consume({actor,region,good},qty);
        events_.push_back("phase-d-actual-material-used");
    }
    void phase_d_transform(const std::string& actor,const std::string& region,
                           const std::vector<std::pair<std::string,Quantity>>& inputs,
                           const std::vector<std::pair<std::string,Quantity>>& outputs,
                           People workers_required) {
        require_stage({4});
        ensure(actors_.contains(actor) && sovereignty_.contains(region) &&
               workers_required>0 && workers_required<=employed_by(actor) &&
               !inputs.empty() && !outputs.empty(),
               "phase D production missing actor, worker, inputs or outputs");
        std::map<std::string,Quantity> grouped;
        for(const auto& [good,qty]:inputs) {
            ensure(!good.empty() && qty>0,"invalid phase D production material");
            grouped[good]=phaseb::add_checked(grouped[good],qty);
        }
        for(const auto& [good,qty]:grouped)
            resources_.assert_stage4_available({actor,region,good},qty,stock(actor,region,good));
        for(const auto& [good,qty]:outputs)
            ensure(!good.empty() && qty>0,"invalid phase D output");
        for(const auto& [good,qty]:grouped)
            goods_.consume({actor,region,good},qty);
        for(const auto& [good,qty]:outputs) {
            goods_.produce({actor,region,good},qty);
            resources_.record_stage4_output({actor,region,good},qty);
            tracked_goods_.insert(good);
        }
        p1_observe_value_added("phase-d-input-output-production",
                               region,inputs,outputs);
        events_.push_back("phase-d-input-output-production");
    }
    // A nonrenewable/renewable resource lot is emitted only after Phase D
    // has validated an actual deposit, extraction workers and facility.
    // Unlike manufacturing, verified extraction has an external in-situ
    // resource debit in the Phase D domain journal.
    void phase_d_emit_extraction(const std::string& holder,const std::string& region,
                                 const std::string& good,Quantity qty,
                                 const std::string& deposit_id,
                                 const std::vector<std::pair<std::string,Quantity>>& inputs={}) {
        require_stage({4});
        ensure(phase_d_reservation_mode_&&actors_.contains(holder) &&
               sovereignty_.contains(region)&&!good.empty() &&
               !deposit_id.empty()&&qty>0,"invalid geological extraction");
        goods_.produce({holder,region,good},qty);
        resources_.record_stage4_output({holder,region,good},qty);
        tracked_goods_.insert(good);
        p1_observe_value_added("phase-d-extraction:"+deposit_id,
                               region,inputs,{{good,qty}});
        events_.push_back("phase-d-verified-extraction:"+deposit_id);
    }
    // Cash-settled pilot path only: a verified cost was already paid via
    // pay(), hence the expense balance can be capitalized once into WIP.
    // This is NOT unpaid-progress invoicing or full CE accrual accounting.
    void phase_d_capitalize_paid_cost(const std::string& owner,Money amount) {
        require_stage({8});
        ensure(actors_.contains(owner) && amount>0 &&
               money_.balance(account(owner,"expense"))>=amount,
               "phase D WIP lacks matching paid cost");
        const auto key=account(owner,"wip");
        try { (void)money_.balance(key); }
        catch(const std::out_of_range&) {
            money_.add_account(key,owner,AccountType::asset);
        }
        money_.post({unique("phase-d-wip"),"paid construction expense capitalized",{
            {key,amount,0},{account(owner,"expense"),0,amount}}});
        events_.push_back("phase-d-capitalized-verified-paid-work");
    }
    // Accrual path is separate from the older paid-cost capitalization path.
    // Verified progress creates a *receivable/payable*, not spendable cash.
    void phase_d_accrue_certified_work(const std::string& client,
                       const std::string& contractor,Money amount) {
        require_stage({8});
        ensure(client!=contractor&&actors_.contains(client) &&
               actors_.contains(contractor)&&amount>0,
               "invalid certified progress counterparties");
        const auto register_account=[&](const std::string& owner,
                                        const std::string& suffix,AccountType type){
            const auto key=account(owner,suffix);
            try {(void)money_.balance(key);}
            catch(const std::out_of_range&) {money_.add_account(key,owner,type);}
        };
        register_account(client,"wip",AccountType::asset);
        register_account(client,"construction_payable",AccountType::liability);
        register_account(contractor,"construction_receivable",AccountType::asset);
        money_.post({unique("phase-d-accrual"),"certified construction work accrued",{
            {account(client,"wip"),amount,0},
            {account(client,"construction_payable"),0,amount},
            {account(contractor,"construction_receivable"),amount,0},
            {account(contractor,"revenue"),0,amount}}});
        events_.push_back("phase-d-certified-construction-accrued");
    }
    void phase_d_settle_certified_work(const std::string& client,
                        const std::string& contractor,Money amount) {
        require_stage({5,8});
        ensure(actors_.contains(client)&&actors_.contains(contractor)&&
               client!=contractor&&amount>0&&cash(client)>=amount &&
               -money_.balance(account(client,"construction_payable"))>=amount &&
               money_.balance(account(contractor,"construction_receivable"))>=amount,
               "unfunded or unbacked certified work payment");
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(client,amount,cash(client));
        money_.post({unique("phase-d-accrual-settle"),"cash settles construction receivable",{
            {account(client,"construction_payable"),amount,0},
            {account(client,"cash"),0,amount},
            {account(contractor,"cash"),amount,0},
            {account(contractor,"construction_receivable"),0,amount}}});
        events_.push_back("phase-d-certified-invoice-paid");
    }
    [[nodiscard]] Money phase_d_payable(const std::string& client)const{
        try {return -money_.balance(account(client,"construction_payable"));}
        catch(const std::out_of_range&){return 0;}
    }
    [[nodiscard]] Money phase_d_wip(const std::string& owner) const {
        ensure(actors_.contains(owner),"unknown phase D WIP owner");
        try { return money_.balance(account(owner,"wip")); }
        catch(const std::out_of_range&) { return 0; }
    }
    // Called at month m+1 stage0 only after Phase D work / finance /
    // inspection gates have been validated against the same staged World.
    void phase_d_commission_facility(const std::string& id,const std::string& owner,
                                     const std::string& region,Quantity capacity,
                                     Money book_value) {
        require_stage({0});
        ensure(!id.empty() && !facilities_.contains(id) && actors_.contains(owner) &&
               sovereignty_.contains(region) && capacity>0 && book_value>0 &&
               phase_d_wip(owner)>=book_value,"phase D commission prerequisites");
        const auto fixed=account(owner,"fixed_asset");
        try { (void)money_.balance(fixed); }
        catch(const std::out_of_range&) {
            money_.add_account(fixed,owner,AccountType::asset);
        }
        money_.post({unique("phase-d-commission"),"WIP becomes installed fixed capital",{
            {fixed,book_value,0},{account(owner,"wip"),0,book_value}}});
        facilities_.emplace(id,ProductionFacility{id,owner,region,capacity,0});
        const std::string title="FACILITY:"+id;
        ownership_.issue(title,owner,1);
        tracked_assets_.insert(title);
        register_typed(EntityKind::site,id);
        events_.push_back("phase-d-commissioned-existing-paid-WIP");
    }
    void war_damage_facility(const std::string& id,Quantity destroyed) {
        require_stage({10});
        auto& site=facilities_.at(id);
        ensure(destroyed>0 && site.damaged+destroyed<=site.capacity,
               "damage exceeds physical facility");
        site.damaged+=destroyed;
        events_.push_back("physical-facility-war-damage");
    }
    // Owner-directed physical maintenance is performed at stage 4 on the
    // actual game date. Shares the same C/D POP, stock and facility ledgers.
    void phase_time_maintain_facility(const std::string& id,
                                     const std::string& good,
                                     Quantity units,Quantity material_per_unit,
                                     People workers) {
        require_stage({4});
        auto& site=facilities_.at(id);
        ensure(units>0&&material_per_unit>0&&workers>0&&
               units<=site.damaged&&!good.empty()&&
               phase_d_reservation_mode_,
               "TIME_D_INVALID_FACILITY_MAINTENANCE");
        Quantity reserved=0;
        for(const auto& [due,sites]:scheduled_site_repairs_) {
            if(due<=month())continue;
            if(const auto it=sites.find(id);it!=sites.end())
                reserved=phaseb::add_checked(reserved,it->second);
        }
        ensure(reserved<=site.damaged&&units<=site.damaged-reserved,
               "TIME_D_REPAIR_ALREADY_SCHEDULED");
        const Quantity consumed=positive_product(units,material_per_unit);
        ensure(phase_d_material_available(site.owner,site.region,good)>=consumed &&
               employed_by(site.owner)>=workers,
               "TIME_D_MAINTENANCE_UNFUNDED_INPUTS");
        resources_.use_labor(site.owner,workers,employed_by(site.owner));
        resources_.assert_stage4_available(
            {site.owner,site.region,good},consumed,
            stock(site.owner,site.region,good));
        goods_.consume({site.owner,site.region,good},consumed);
        site.damaged-=units;
        events_.push_back("daily-facility-restoration-actual-material-and-labor");
    }

    void rebuild_facility(const std::string& id,const std::string& building_good,
                          Quantity restored,People construction_workers) {
        require_stage({4});
        const auto& site=facilities_.at(id);
        ensure(restored>0 && construction_workers>0 && restored<=site.damaged &&
               stock(site.owner,site.region,building_good)>=restored &&
               employed_by(site.owner)>=construction_workers &&
               scheduled_site_repairs_[month()+1][id]+restored<=site.damaged,
               "rebuild requires actual material labor and destroyed capacity");
        if(phase_d_reservation_mode_) {
            resources_.use_labor(site.owner,construction_workers,employed_by(site.owner));
            resources_.assert_goods_available({site.owner,site.region,building_good},restored,
                                               stock(site.owner,site.region,building_good));
        }
        goods_.consume({site.owner,site.region,building_good},restored);
        scheduled_site_repairs_[month()+1][id]+=restored;
        events_.push_back("rebuild-work-physical-input");
    }
    void sign_reparation_treaty(const std::string& id,const std::string& payer,
                               const std::string& recipient,Money amount) {
        require_stage({9});
        ensure(!id.empty() && !reparations_.contains(id) && amount>0 &&
               actors_.contains(payer)&&actors_.contains(recipient)&&payer!=recipient,
               "invalid treaty reparations");
        reparations_[id]={id,payer,recipient,amount,amount,month()+1,false};
        events_.push_back("treaty-reparations-effective-next-month");
    }
    void pay_reparation(const std::string& id,Money amount) {
        require_stage({5});
        ensure(reparations_.contains(id),"unknown reparations");
        auto& t=reparations_.at(id);
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(t.payer,amount,cash(t.payer));
        ensure(t.recognized&&amount>0&&amount<=t.remaining &&
               cash(t.payer)>=amount,"unfunded/unrecognized reparation");
        money_.post({unique("reparation-paid"),"debt obligation settled by actual cash",{
            {account(t.payer,"reparations_payable"),amount,0},
            {account(t.payer,"cash"),0,amount},
            {account(t.recipient,"cash"),amount,0},
            {account(t.recipient,"reparations_receivable"),0,amount}}});
        t.remaining-=amount;
        events_.push_back("reparation-settled");
    }
    [[nodiscard]] Money reparations_outstanding(const std::string& id) const {
        return reparations_.at(id).remaining;
    }
    [[nodiscard]] const std::map<std::string,Reparation>&
            recognized_reparations()const{return reparations_;}
    Id migrate_with_explicit_property_allocation(
        Id source,People count,const std::string& destination_region,Id destination_household,
        const std::string& old_owner,const std::string& new_owner,
        Money moving_cash,const std::string& asset,Money moving_shares) {
        require_stage({10});
        ensure(people_.has_slice(source) && count>0 &&
               count<=people_.slice(source).count && actors_.contains(old_owner) &&
               actors_.contains(new_owner)&&old_owner!=new_owner &&
               moving_cash>=0&&cash(old_owner)>=moving_cash &&
               moving_shares>=0 &&
               (moving_shares==0||(tracked_assets_.contains(asset) &&
                shares(asset,old_owner)>=moving_shares)),
               "invalid explicit migration and ownership allocation");
        ensure(p2_migration_permitted(source,destination_region),
               "P2 migration law, serfdom or citizenship restrictions");
        const Id arrived=people_.migrate(source,count,destination_region,destination_household,0);
        if(moving_cash) {
            if(phase_d_reservation_mode_)
                resources_.assert_cash_available(old_owner,moving_cash,cash(old_owner));
            money_.post({unique("migration-cash"),"explicit household capital reallocation",{
                {account(old_owner,"capital"),moving_cash,0},
                {account(old_owner,"cash"),0,moving_cash},
                {account(new_owner,"cash"),moving_cash,0},
                {account(new_owner,"capital"),0,moving_cash}}});
        }
        if(moving_shares) {
            ensure_security_account(new_owner,asset);
            ownership_.transfer(asset,old_owner,new_owner,moving_shares);
            money_.post({unique("migration-share"),"explicit migration securities allocation",{
                {account(old_owner,"capital"),moving_shares,0},
                {security_account(old_owner,asset),0,moving_shares},
                {security_account(new_owner,asset),moving_shares,0},
                {account(new_owner,"capital"),0,moving_shares}}});
        }
        events_.push_back("population-migration-with-explicit-asset-rights");
        return arrived;
    }
    void demobilize(const std::string& unit,Id source,People n) {
        require_stage({10});
        ensure(units_.contains(unit)&&units_.at(unit).contains(source)&&
               n>0&&n<=units_.at(unit).at(source),
               "invalid demobilization");
        ensure(people_.has_slice(source),"missing active slice");
        const auto& row=people_.slice(source);
        ensure(people_.demographic(row.key.demographic).service==phaseb::Service::active,
               "nonactive demobilization");
        people_.set_service(source,n,phaseb::Service::reserve,0);
        auto& assigned=units_[unit].at(source);
        assigned-=n;
        if(assigned==0)units_[unit].erase(source);
        events_.push_back("demobilization");
    }
    // Multi-currency bilateral settlement. Each currency has an independent
    // double-entry ledger; no direct sum or implicit 1:1 conversion exists.
    void seed_forex_balance(const std::string& owner,const std::string& currency,Money amount) {
        ensure(stage_==-1&&commit_id_==0 && actors_.contains(owner) &&
               !currency.empty()&&currency!="TEST"&&amount>=0,
               "invalid foreign currency opening");
        ensure_fx_ledger(currency);
        ensure_fx_account(owner,currency);
        if(amount) {
            auto& l=foreign_ledgers_.at(currency);
            l.post({unique("fx-seed"),"foreign currency opening",{
                {fx_acc(owner,currency,"cash"),amount,0},
                {fx_acc(owner,currency,"capital"),0,amount}}});
            l.post({unique("fx-bank-seed"),"matching bank currency deposit",{
                {fx_bank(currency,"reserves"),amount,0},
                {fx_bank(currency,"deposit"),0,amount}}});
        }
    }
    [[nodiscard]] Money fx_balance(const std::string& owner,const std::string& currency) const {
        ensure(foreign_holders_.contains({owner,currency}),"no currency wallet");
        return foreign_ledgers_.at(currency).balance(fx_acc(owner,currency,"cash"));
    }
    void exchange_fx(const std::string& a,const std::string& b,
                     const std::string& sold_currency,Money sold_amount,
                     const std::string& bought_currency,Money bought_amount) {
        require_stage({7});
        ensure(a!=b&&sold_currency!=bought_currency &&
               sold_amount>0&&bought_amount>0 &&
               foreign_holders_.contains({a,sold_currency}) &&
               foreign_holders_.contains({b,bought_currency}) &&
               fx_balance(a,sold_currency)>=sold_amount &&
               fx_balance(b,bought_currency)>=bought_amount,
               "invalid currency exchange or insufficient actual counterparty liquidity");
        ensure_fx_account(a,bought_currency);
        ensure_fx_account(b,sold_currency);
        auto& l1=foreign_ledgers_.at(sold_currency);
        l1.post({unique("fx-sale"),"bilateral settled currency leg",{
            {fx_acc(a,sold_currency,"capital"),sold_amount,0},
            {fx_acc(a,sold_currency,"cash"),0,sold_amount},
            {fx_acc(b,sold_currency,"cash"),sold_amount,0},
            {fx_acc(b,sold_currency,"capital"),0,sold_amount}}});
        auto& l2=foreign_ledgers_.at(bought_currency);
        l2.post({unique("fx-buy"),"matched currency leg",{
            {fx_acc(b,bought_currency,"capital"),bought_amount,0},
            {fx_acc(b,bought_currency,"cash"),0,bought_amount},
            {fx_acc(a,bought_currency,"cash"),bought_amount,0},
            {fx_acc(a,bought_currency,"capital"),0,bought_amount}}});
        events_.push_back("bilateral-foreign-exchange-settled");
    }
    // Foreign-denominated barter/merchandise transfer still uses the same
    // physical inventory owner, but is settled by the foreign currency ledger.
    void phase_g_transfer_goods(const std::string& seller,const std::string& buyer,
                                const std::string& region,const std::string& good,
                                Quantity amount) {
        require_stage({3,7});
        ensure(seller!=buyer && amount>0 && stock(seller,region,good)>=amount,
               "G_ERR_UNFUNDED_GOODS");
        if(phase_d_reservation_mode_)
            resources_.assert_goods_available({seller,region,good},amount,
                                                stock(seller,region,good));
        goods_.transfer({seller,region,good},{buyer,region,good},amount);
        events_.push_back("GH:foreign-settlement-physical-title-transfer");
    }
    // Phase G/ H must settle foreign-denominated obligations through C's
    // actual per-currency financial ledger. No exchange rate is implied.
    void phase_g_pay_foreign(const std::string& from,const std::string& to,
                             const std::string& currency,Money amount) {
        require_stage({3,5,7,8});
        ensure(from!=to && !from.empty() && !to.empty() &&
               !currency.empty() && currency!="TEST" && amount>0 &&
               foreign_holders_.contains({from,currency}) &&
               fx_balance(from,currency)>=amount,
               "G_ERR_UNFUNDED_FOREIGN_PAYMENT");
        ensure_fx_account(to,currency);
        auto& ledger=foreign_ledgers_.at(currency);
        ledger.post({unique("gh-fx-pay"),"actual foreign-currency transfer",{
            {fx_acc(from,currency,"capital"),amount,0},
            {fx_acc(from,currency,"cash"),0,amount},
            {fx_acc(to,currency,"cash"),amount,0},
            {fx_acc(to,currency,"capital"),0,amount}}});
        events_.push_back("GH:foreign-currency-payment:"+currency);
    }
    // Customs tax is paid into a real government account in C's FinancialLedger.
    // G's customs record must reference an actual event, not become money itself.
    void phase_g_pay_customs(const std::string& importer,
                              const std::string& treasury,Money amount) {
        require_stage({7});
        ensure(!importer.empty() && !treasury.empty() &&
               importer!=treasury && amount>0,
               "G_ERR_INVALID_CUSTOMS_ACCOUNT");
        pay(importer,treasury,amount);
        events_.push_back("GH:customs-duty-paid");
    }
    [[nodiscard]] const Shipment& phase_g_shipment(const std::string& id) const {
        return shipments_.at(id);
    }
    void seed_market(const std::string& region,const std::string& good,
                     Money price, Money floor, Money ceiling, Quantity target_stock=0) {
        ensure(stage_==-1 && commit_id_==0 && !region.empty() && !good.empty() &&
               price>0 && floor>0 && ceiling>=price && floor<=price &&
               target_stock>=0 && !markets_.contains({region,good}),
               "invalid market seed");
        markets_[{region,good}]={price,floor,ceiling,target_stock,0,0,0,0};
    }
    [[nodiscard]] bool has_market(const std::string& region,
                                  const std::string& good)const {
        return markets_.contains({region,good});
    }
    [[nodiscard]] const MarketQuote& market(const std::string& region,const std::string& good) const {
        return markets_.at({region,good});
    }
    // An ephemeral regional seller index derived from actual C Inventory.
    // It is built once per active market day, not once per POP household.
    using MarketSellerIndex=std::map<
        std::pair<std::string,std::string>,std::vector<std::string>>;
    [[nodiscard]] MarketSellerIndex market_seller_index(
        bool include_bankrupt_estates=false)const {
        MarketSellerIndex result;
        for(const auto& [key,stock_now]:goods_.holdings()) {
            if(stock_now<=0||!actors_.contains(key.holder_id)||
               key.holder_id.starts_with("HH:")||
               (!include_bankrupt_estates&&bankrupt_firms_.contains(key.holder_id))||
               !markets_.contains({key.region_id,key.good_id}))continue;
            result[{key.region_id,key.good_id}].push_back(key.holder_id);
        }
        for(auto& [key,sellers]:result) {
            (void)key;
            std::sort(sellers.begin(),sellers.end());
            sellers.erase(std::unique(sellers.begin(),sellers.end()),
                          sellers.end());
        }
        return result;
    }
private:
    struct ConsumptionTaxQuote { int ppm{}; const std::string* treasury{}; };
    [[nodiscard]] ConsumptionTaxQuote household_consumption_tax(
            const std::string& region,const std::string& good,
            const MarketQuote& market,std::string_view buyer={})const {
        if(p1_mandates_.empty()||market.floor==market.ceiling)return {};
        const auto jurisdiction=sovereignty_.find(region);
        if(jurisdiction==sovereignty_.end())return {};
        const auto& country=jurisdiction->second;
        for(const auto& [id,m]:p1_mandates_) {
            (void)id;
            if(!m.active||m.kind!=P1PoliticalMandateKind::consumption_tax||
               m.country!=country||m.target!=good)continue;
            const int rate=p1_consumption_tax_rate(country);
            if(!rate)return {};
            const auto& treasury=country_treasury(country);
            return treasury==buyer?ConsumptionTaxQuote{}:ConsumptionTaxQuote{rate,&treasury};
        }
        return {};
    }
    [[nodiscard]] Quantity affordable_market_quantity(const std::string& buyer,
            Money price,Quantity requested,int ppm)const {
        // Both taxed and untaxed purchases honor the existing obligations.
        const auto funds=std::max<Money>(0,phase_d_cash_available(buyer));
        Quantity high=std::min(requested,funds/price);
        if(!ppm)return high;
        Quantity low=0;
        while(low<high) {
            const Quantity span=high-low;
            const Quantity mid=low+span/2+span%2;
            const Money base=phaseb::mul_checked(mid,price);
            if(p4_scaled(base,ppm,1'000'000)<=funds-base)low=mid;
            else high=mid-1;
        }
        return low;
    }
public:
    // Rank default staples by the buyer's one-unit quote, without changing
    // the seller price. The final tax still rounds once per actual order.
    [[nodiscard]] std::uint64_t household_purchase_unit_quote(
            const std::string& region,const std::string& good)const {
        const auto& quote=market(region,good);
        const auto surcharge=p4_scaled(quote.price,
            household_consumption_tax(region,good,quote).ppm,1'000'000);
        // Signed quotes and a surcharge <= quote sum safely in uint64_t.
        return static_cast<std::uint64_t>(quote.price)+static_cast<std::uint64_t>(surcharge);
    }
    [[nodiscard]] std::optional<Money> household_cash_quote(const std::string& buyer,
            const std::string& region,const std::string& good,Quantity requested)const {
        if(requested==0)return Money{0};
        if(requested<0||!has_market(region,good))return std::nullopt;
        const auto& quote=market(region,good);
        constexpr auto limit=std::numeric_limits<Money>::max();
        if(quote.price<=0||requested>limit/quote.price)return std::nullopt;
        const auto base=requested*quote.price;
        const auto tax=p4_scaled(base,household_consumption_tax(region,good,quote,buyer).ppm,
            1'000'000);
        if(tax>limit-base)return std::nullopt;
        return base+tax;
    }
    [[nodiscard]] Quantity affordable_household_quantity(const std::string& buyer,
            const std::string& region,const std::string& good,Quantity requested)const {
        const auto& quote=market(region,good);
        return affordable_market_quantity(buyer,quote.price,requested,
            household_consumption_tax(region,good,quote,buyer).ppm);
    }
    // One household demand is cleared against real current remaining stock,
    // never the sum of stale seller offers captured earlier in the day.
    Quantity clear_household_market(const std::string& buyer,
                                    const std::string& region,
                                    const std::string& good,Quantity requested,
                                    const std::vector<std::string>& seller_ids,
                                    bool household_consumption=false) {
        require_stage({7});
        ensure(requested>=0 && markets_.contains({region,good}) &&
               actors_.contains(buyer),"invalid household market request");
        auto& quote=markets_.at({region,good});
        const auto tax=household_consumption?
            household_consumption_tax(region,good,quote,buyer):ConsumptionTaxQuote{};
        const Quantity solvent=affordable_market_quantity(buyer,quote.price,requested,tax.ppm);
        Quantity total_offered=0;
        std::vector<std::pair<std::string,Quantity>> sellers;
        for(const auto& seller:seller_ids) {
            if(seller==buyer||!actors_.contains(seller))continue;
            const Quantity free=phase_d_material_available(seller,region,good);
            if(free<=0)continue;
            sellers.push_back({seller,free});
            total_offered=phaseb::add_checked(total_offered,free);
        }
        quote.stock_offered=std::max(quote.stock_offered,
            phaseb::add_checked(quote.delivered,total_offered));
        quote.solvent_demand=phaseb::add_checked(quote.solvent_demand,solvent);
        // A physically evidenced regional guerrilla disruption limits
        // civilian market access. Goods and buyer funds stay in canonical
        // inventory/treasury until a real trade is delivered.
        const Quantity accessible=p4_scaled(
            solvent,1'000'000-p5_guerrilla_disruption_ppm(region),1'000'000);
        Quantity remaining=accessible;
        for(const auto& [seller,available]:sellers) {
            if(remaining<=0)break;
            const Quantity quantity=std::min(remaining,available);
            if(quantity<=0)continue;
            const auto sold=accessible-remaining;
            const auto tax_before=tax.ppm?p4_scaled(
                phaseb::mul_checked(sold,quote.price),tax.ppm,1'000'000):0;
            const auto tax_after=tax.ppm?p4_scaled(
                phaseb::mul_checked(sold+quantity,quote.price),tax.ppm,1'000'000):0;
            settle_market_trade(seller,buyer,region,good,quantity,quote.price,
                                tax.treasury,tax_after-tax_before);
            remaining-=quantity;
        }
        const Quantity fulfilled=accessible-remaining;
        quote.delivered=phaseb::add_checked(quote.delivered,fulfilled);
        quote.unmet=phaseb::add_checked(quote.unmet,solvent-fulfilled);
        events_.push_back("daily-household-market-clearing");
        return fulfilled;
    }
    Quantity clear_household_market(const std::string& buyer,
                                    const std::string& region,
                                    const std::string& good,Quantity requested) {
        const auto index=market_seller_index();
        const auto it=index.find({region,good});
        return clear_household_market(buyer,region,good,requested,
                   it==index.end()?std::vector<std::string>{}:it->second);
    }
    Quantity clear_consumer_market(const std::string& seller,const std::string& buyer,
                                  const std::string& region,const std::string& good,
                                  Quantity requested) {
        require_stage({7});
        ensure(requested>=0 && markets_.contains({region,good}) &&
               actors_.contains(buyer) && actors_.contains(seller) && buyer!=seller,
               "invalid market order");
        auto& m=markets_.at({region,good});
        const auto tax=household_consumption_tax(region,good,m,buyer);
        const Quantity solvent=affordable_market_quantity(buyer,m.price,requested,tax.ppm);
        const Quantity available=phase_d_material_available(seller,region,good);
        const Quantity accessible=p4_scaled(
            solvent,1'000'000-p5_guerrilla_disruption_ppm(region),1'000'000);
        const Quantity fulfilled=std::min(accessible,available);
        m.solvent_demand=phaseb::add_checked(m.solvent_demand,solvent);
        // Current inventory is measured before transfer. Add only prior
        // deliveries, which have already left seller stock. Taking the max
        // avoids counting the same remaining offer on subsequent orders.
        m.stock_offered=std::max(m.stock_offered,
            phaseb::add_checked(m.delivered,available));
        m.delivered=phaseb::add_checked(m.delivered,fulfilled);
        m.unmet=phaseb::add_checked(m.unmet,solvent-fulfilled);
        if(fulfilled>0) settle_market_trade(seller,buyer,region,good,fulfilled,m.price,
            tax.treasury,tax.ppm?p4_scaled(phaseb::mul_checked(fulfilled,m.price),tax.ppm,1'000'000):0);
        events_.push_back("solvent-demand-market-clearance");
        return fulfilled;
    }
    // An essential basket may exhaust all of its substitutes. Attribute
    // only the remaining solvent units to its preferred price signal.
    void record_household_market_shortage(const std::string& buyer,
                                          const std::string& region,
                                          const std::string& good,Quantity due) {
        require_stage({7});
        ensure(due>0&&actors_.contains(buyer),"invalid household market shortage");
        auto& quote=markets_.at({region,good});
        const auto solvent=affordable_household_quantity(buyer,region,good,due);
        quote.solvent_demand=phaseb::add_checked(quote.solvent_demand,solvent);
        quote.unmet=phaseb::add_checked(quote.unmet,solvent);
    }
    // P0 consumes the goods through the real inventory ledger and records
    // the difference between essential demand and fulfilled goods. Unlike the
    // market-price rule this includes unmet needs caused by insolvency.
    void phase_time_record_food_need_gap(const std::string& region,People unmet){
        require_stage({7});
        ensure(!region.empty()&&unmet>0,"invalid observed food need gap");
        regional_food_grievance_[region]=phaseb::add_checked(
              regional_food_grievance_[region],unmet);
        events_.push_back("daily-pop-food-need-gap");
    }
    // P0 native-day market close. The MonthClose compatibility path must not
    // reprice these same trades or count the same food shortage twice.
    // A small integer price moves no faster than its currency tick permits.
    [[nodiscard]] Quantity previous_daily_solvent_unmet(
            const std::string& region,const std::string& good,
            std::int64_t today) const {
        if(today<=0||last_positive_daily_unmet_day_!=today-1)return 0;
        const auto it=previous_daily_unmet_.find({region,good});
        return it==previous_daily_unmet_.end()?0:it->second;
    }
    void phase_time_close_daily_markets(std::int64_t day_index) {
        require_stage({11});
        ensure(day_index>=0,"invalid absolute daily market date");
        // Scarcity grievances reflect conditions, not a permanent ever-growing
        // score. The legacy MonthClose path remains unchanged when P0 is off.
        for(auto& [region,n]:regional_food_grievance_) {
            (void)region;
            if(n>0)n-=std::max<People>(1,n/20);
        }
        // Sales leave the seller's real inventory; unsold merchandise is
        // also supply when there were no buyers today. No duplicate stock.
        std::map<std::pair<std::string,std::string>,Quantity> unsold_supply;
        for(const auto& [stock_key,quantity]:goods_.holdings()) {
            if(quantity<=0||!actors_.contains(stock_key.holder_id)||
               stock_key.holder_id.starts_with("HH:")||
               bankrupt_firms_.contains(stock_key.holder_id))continue;
            const auto key=std::make_pair(stock_key.region_id,stock_key.good_id);
            if(markets_.contains(key))
                unsold_supply[key]=phaseb::add_checked(
                    unsold_supply[key],quantity);
        }
        previous_daily_unmet_.clear();
        for(auto& [key,m]:markets_) {
            if(m.unmet>0)previous_daily_unmet_.emplace(key,m.unmet);
            m.stock_offered=std::max(m.stock_offered,
                phaseb::add_checked(m.delivered,unsold_supply[key]));
            // Keep the native daily ceiling of ~1% instead of a volatile
            // instant-clearing price. Lack of buyers now lowers an observed
            // stock glut rather than leaving the quote frozen indefinitely.
            const Money step=m.price>=100?std::max<Money>(1,m.price/100):
                (day_index%std::max<Money>(1,100/m.price)==0?1:0);
            if(m.unmet>0&&step>0)
                m.price=std::min(m.ceiling,phaseb::add_checked(m.price,step));
            else if(m.unmet==0 &&
                    m.stock_offered>phaseb::add_checked(m.solvent_demand,m.target_stock) &&
                    step>0)
                m.price=std::max(m.floor,m.price-step);
            m.solvent_demand=0;
            m.delivered=0;
            m.unmet=0;
            m.stock_offered=0;
        }
        last_positive_daily_unmet_day_=previous_daily_unmet_.empty()?-1:day_index;
        events_.push_back("daily-market-clearing-closed");
    }
    void household_produce(Id slice,const std::string& good,Quantity output,
                           Quantity max_output_per_person) {
        require_stage({4});
        ensure(people_.has_slice(slice) && !good.empty() && output>0 &&
               max_output_per_person>0, "invalid household production");
        const auto& row=people_.slice(slice);
        const auto& econ=people_.economic(row.key.economic);
        const auto& demo=people_.demographic(row.key.demographic);
        ensure(econ.livelihood=="subsistence"||econ.livelihood=="self_employed",
               "not own-account labor");
        Quantity limit=positive_product(row.count,max_output_per_person);
        // Subsistence farms are modeled as own-account household activity.
        // Only the legal ceiling changes; posted output remains actual goods.
        if(econ.livelihood=="subsistence" &&
           p1_region_incorporated(demo.region)==std::optional<bool>{false}) {
            const auto owner=sovereignty_.find(demo.region);
            if(owner!=sovereignty_.end() &&
               p2_selected_law(owner->second,"colonization")=="colonial_exploitation") {
                constexpr Quantity scale=1'000'000;
                static const auto delta=static_cast<Quantity>(std::llround(
                    p2_catalog_raw_modifier("law_colonial_exploitation",
                        "building_unincorporated_subsistence_output_mult")*scale));
                limit=p4_scaled(limit,phaseb::add_checked(scale,delta),scale);
            }
        }
        const auto previous=household_output_.find(slice);
        const Quantity used=previous==household_output_.end()?0:previous->second;
        ensure(used<=limit&&output<=limit-used,"subsistence labor overproduced");
        household_output_[slice]=used+output;
        tracked_goods_.insert(good);
        goods_.produce({"HH:"+std::to_string(row.key.household),demo.region,good},output);
        if(phase_d_reservation_mode_)
            resources_.record_stage4_output({"HH:"+std::to_string(row.key.household),demo.region,good},output);
        events_.push_back("household-actual-in-kind-output");
    }
    void household_consume(Id slice,const std::string& good,Quantity qty) {
        require_stage({7});
        ensure(people_.has_slice(slice)&&qty>0,"invalid household consumption");
        const auto& row=people_.slice(slice);
        const auto& demo=people_.demographic(row.key.demographic);
        if(phase_d_reservation_mode_)
            resources_.assert_goods_available({"HH:"+std::to_string(row.key.household),demo.region,good},qty,
                stock("HH:"+std::to_string(row.key.household),demo.region,good));
        goods_.consume({"HH:"+std::to_string(row.key.household),demo.region,good},qty);
        household_consumed_[{row.key.household,good}] =
            phaseb::add_checked(household_consumed_[{row.key.household,good}],qty);
        events_.push_back("household-actual-in-kind-consumption");
    }
    [[nodiscard]] Quantity actual_household_consumption(Id household,const std::string& good) const {
        auto it=household_consumed_.find({household,good});
        return it==household_consumed_.end()?0:it->second;
    }
    // A named voter occupies one real population place. The anchor never
    // creates headcount; duplicate anchors are capped by their source slice.
    void seed_person_anchor(const std::string& anchor, Id slice) {
        ensure(stage_==-1 && commit_id_==0 && !anchor.empty() &&
               !person_anchors_.contains(anchor) && people_.has_slice(slice) &&
               anchor_counts_[slice] < people_.slice(slice).count,
               "invalid or unbacked voter identity");
        person_anchors_[anchor]=slice;
        ++anchor_counts_[slice];
    }
    void cast_named_ballot(const std::string& election_id, const std::string& district,
                           const std::string& anchor, const std::string& party) {
        require_stage({9});
        ensure(!election_id.empty() && !district.empty() && !party.empty() &&
               person_anchors_.contains(anchor)&&!retired_candidates_.contains(anchor),
               "unknown election identity");
        const Id slice=person_anchors_.at(anchor);
        ensure(people_.has_slice(slice), "voter no longer exists");
        const auto& dem=people_.demographic(people_.slice(slice).key.demographic);
        ensure(dem.citizenship=="citizen" && dem.service!=phaseb::Service::active &&
               dem.service!=phaseb::Service::pow && dem.service!=phaseb::Service::missing &&
               people_.age_months_slice(slice)>=
                   static_cast<std::int64_t>(voting_age_years_)*12,
               "ineligible voter");
        ensure(ballot_ids_.insert({election_id,anchor}).second, "duplicate ballot");
        ballot_votes_[election_id][party] =
            phaseb::add_checked(ballot_votes_[election_id][party],1);
        events_.push_back("named-ballot:"+election_id+":"+district);
    }
    // Phase E uses the Phase C eligibility and named-person registry,
    // not a duplicated writable population/electoral ledger.
    [[nodiscard]] Id phase_e_anchor_slice(const std::string& anchor)const {
        ensure(person_anchors_.contains(anchor)&&!retired_candidates_.contains(anchor),
               "unknown election anchor");
        return person_anchors_.at(anchor);
    }
    [[nodiscard]] People phase_e_eligible_slice(Id slice)const {
        if(!people_.has_slice(slice))return 0;
        const auto& d=people_.demographic(people_.slice(slice).key.demographic);
        return (d.citizenship=="citizen" &&
               d.service!=phaseb::Service::active &&
               d.service!=phaseb::Service::pow &&
               d.service!=phaseb::Service::missing &&
               people_.age_months_slice(slice)>=
                   static_cast<std::int64_t>(voting_age_years_)*12)?
               people_.slice(slice).count:0;
    }
    [[nodiscard]] People named_votes(const std::string& election_id) const {
        auto it=ballot_votes_.find(election_id);
        if(it==ballot_votes_.end())return 0;
        People n=0;
        for(const auto& [party, count]:it->second){(void)party;n=phaseb::add_checked(n,count);}
        return n;
    }
    // P3 opt-in layer over Phase B real POP and existing C memberships.
    // Names and evidence are scenario data, not fixed social-class bonuses.
    void p3_seed_group(P3Group);
    void p3_seed_movement(P3Movement);
    void p1_register_political_character(PoliticalCharacter);
    void p1_mark_player_country(const std::string&,bool);
    [[nodiscard]] bool p1_is_player_country(const std::string& country)const {
        return p1_player_countries_.contains(country);
    }
    [[nodiscard]] P1AuthorityBudget p1_authority_budget(const std::string&)const;
    [[nodiscard]] int p1_consumption_tax_authority_cost(
        const std::string& country,const std::string& good)const;
    [[nodiscard]] int p1_consumption_tax_rate(const std::string& country)const;
    [[nodiscard]] std::map<std::string,P1ConsumptionTaxOption>
        p1_consumption_tax_choices(const std::string& country)const;
    void set_executive_consumption_tax(const std::string& country,
        const std::string& proposer,const std::string& good,bool active,std::int64_t today);
    void p1_activate_mandate(P1PoliticalMandate,std::int64_t);
    [[nodiscard]] std::int32_t p1_region_decree_bonus_ppm(
        const std::string&,const std::string&,P1DecreeKind)const;
    void p1_deactivate_mandate(const std::string&);
    void p1_register_lobby(P1Lobby,std::int64_t);
    void p1_resolve_political_event(
        const std::string&,P1PoliticalEventDecision,std::int64_t);
    [[nodiscard]] bool p1_has_policy_work()const;
    void p1_advance_political_policies(std::int64_t);
    [[nodiscard]] const std::map<std::string,P1PoliticalEvent>&
         p1_political_events()const{return p1_political_events_;}
    [[nodiscard]] bool p1_has_ai_review(std::int64_t)const;
    void p1_autonomous_politics(std::int64_t);
    [[nodiscard]] const std::map<std::string,PoliticalAgenda>&
         p1_political_agendas()const{return p1_political_agendas_;}
    void p1_set_political_exile(const std::string&,bool);
    void p1_set_favorite(const std::string&,const std::string&);
    [[nodiscard]] std::string p1_group_legal_preference(const P3Group&)const;
    [[nodiscard]] bool p1_character_available(const std::string&)const;
    [[nodiscard]] bool p1_has_character_work()const;
    void p1_advance_characters(std::int64_t);
    [[nodiscard]] const std::map<std::string,PoliticalCharacter>&
           p1_characters()const{return p1_characters_;}
    void p3_set_stance(Id,const std::string&,P3Stance);
    // Data-driven ideological profiles may be changed on the lawful
    // political stage. The named leader must be an existing PersonAnchor;
    // neither method manufactures new politicians or political headcount.
    void p3_set_ideologies(const std::string&,const std::string&,
                          std::vector<std::string>);
    void p3_set_leader_ideology(const std::string&,const std::string&,
                               const std::string&);
    [[nodiscard]] std::vector<std::string> p3_ideologies(
        const std::string&,const std::string&)const;
    [[nodiscard]] std::optional<int> p3_law_stance(
        const std::string&,const std::string&,
        const std::string&,const std::string&)const;
    [[nodiscard]] const std::map<Id,P3Attitude>& p3_attitudes()const {
        return p3_attitudes_;
    }
    [[nodiscard]] const std::map<std::pair<std::string,std::string>,P3Group>&
            p3_groups()const {return p3_groups_;}
    [[nodiscard]] const std::map<std::string,P3Movement>& p3_movements()const {
        return p3_movements_;
    }
    [[nodiscard]] P3GroupView p3_group_view(
        const std::string&,const std::string&)const;
    [[nodiscard]] std::int64_t p3_trait_modifier_ppm(
        const std::string& country,const std::string& effect_key)const;
    // Derived from real registered personal investors or the actual company
    // share ledger. No virtual investment pool, contributions or currency.
    [[nodiscard]] std::int64_t p3_private_investment_bonus_ppm(
        const std::string& country,const std::string& investor)const;
    // Activates a bounded share of *existing* inactive adult POP only when
    // real vacancies and a country with the IG participation trait exist.
    // Returns the real new Phase B slice and its reclassified headcount.
    [[nodiscard]] std::pair<Id,People> p3_activate_working_adults(
        Id source,People wanted);
    [[nodiscard]] std::vector<politics::IGEffect> p3_active_traits(
        const std::string& country,const std::string& group)const;
    [[nodiscard]] P3MovementView p3_movement_view(const std::string&)const;
    [[nodiscard]] bool p3_needs_daily_tick()const;
    void p3_daily_react(std::int64_t);
    void p3_autonomous_movements(std::int64_t);
    void p3_reconcile_population();
    // P5's political actions and civil-conflict evidence must bind real POP
    // participation, institutional capacity, and already-deployed C armies.
    [[nodiscard]] P5RiskView p5_risk(const std::string&)const;
    [[nodiscard]] const std::map<std::string,P5Crisis>& p5_crises()const {
        return p5_crises_;
    }
    [[nodiscard]] const std::vector<P5CollectiveAction>& p5_actions()const {
        return p5_actions_;
    }
    [[nodiscard]] const std::vector<P5Settlement>& p5_settlements()const {
        return p5_settlements_;
    }
    [[nodiscard]] bool p5_needs_daily_tick()const;
    void p5_daily_advance(std::int64_t);
    void p5_auto_prepare_revolutions(std::int64_t);
    void p5_auto_resolve_crises(std::int64_t);
    [[nodiscard]] bool p5_has_due_daily_strike(std::int64_t)const;
    void phase_time_apply_p5_strikes(std::int64_t);
    void p5_perform_action(P5CollectiveAction);
    void p5_seed_capital(const std::string&,const std::string&);
    void p5_pledge_army_unit(const std::string&,const std::string&);
    void p5_designate_coup(const std::string&);
    void p5_begin_armed_conflict(const std::string&,std::int64_t);
    void p5_record_real_engagement(
        const std::string&,const std::string&,Id,
        const std::string&,Id,const std::string&,
        CombatLoss,CombatLoss,std::int64_t);
    void p5_confirm_actual_control(
        const std::string&,const std::string&,std::int64_t);
    void p5_settle(P5Settlement);
    void phase_time_apply_p5_settlement(std::int64_t);
    // P5-G: guerrilla war is a regional political-military journal,
    // independent of a national civil-war front or sovereign state creation.
    void p5_begin_guerrilla(P5GuerrillaCampaign);
    void p5_guerrilla_extend(const std::string&,const std::string&,
                            const std::string&,std::int64_t);
    void p5_guerrilla_disrupt(const std::string&,const std::string&,
                             const std::string&,const std::string&,
                             Quantity,std::int64_t);
    void p5_guerrilla_skirmish(
        const std::string&,const std::string&,
        const std::string&,Id,const std::string&,Id,
        const std::string&,CombatLoss,CombatLoss,std::int64_t);
    void p5_guerrilla_to_conventional(const std::string&,
                                     const std::string&,std::int64_t);
    void p5_guerrilla_resume(const std::string&,std::int64_t);
    void p5_guerrilla_end(P5GuerrillaOutcome);
    [[nodiscard]] P5GuerrillaRegionView p5_guerrilla_region_view(
        const std::string&,const std::string&)const;
    [[nodiscard]] int p5_guerrilla_disruption_ppm(
        const std::string&)const;
    [[nodiscard]] bool p5_guerrilla_is_insurgent_unit(
        const std::string&)const;
    [[nodiscard]] bool p5_guerrilla_has_calendar_work(std::int64_t)const;
    void phase_time_apply_p5_guerrilla_access(std::int64_t);
    void p5_guerrilla_daily_review(std::int64_t);
    [[nodiscard]] const std::map<std::string,P5GuerrillaCampaign>&
        p5_guerrilla_campaigns()const {return p5_guerrilla_campaigns_;}
    [[nodiscard]] const std::vector<P5GuerrillaIncident>&
        p5_guerrilla_incidents()const {return p5_guerrilla_incidents_;}
    [[nodiscard]] const std::vector<P5GuerrillaOutcome>&
        p5_guerrilla_outcomes()const {return p5_guerrilla_outcomes_;}
    void seed_interest_group(std::string group) {
        ensure(stage_==-1 && commit_id_==0 && !group.empty() &&
               interest_groups_.insert(std::move(group)).second, "invalid interest group");
    }
    void join_interest_group(Id slice, const std::string& group, People n) {
        require_stage({9});
        ensure(people_.has_slice(slice) && interest_groups_.contains(group) &&
               n>0 && n<=people_.slice(slice).count, "invalid group membership");
        const auto& d=people_.demographic(people_.slice(slice).key.demographic);
        const auto country=sovereignty_.find(d.region);
        if(country!=sovereignty_.end())
            ensure(p2_rule(country->second,country->second,
                   P2ClauseKind::political_association_allowed).value_or(1)!=0,
                   "P2 lawful interest-group registration prohibited");
        membership_[{slice,group}]=n;
        events_.push_back("interest-group-membership");
    }
    [[nodiscard]] People group_members(Id slice,const std::string& group) const {
        auto it=membership_.find({slice,group});
        return it==membership_.end()?0:it->second;
    }
    void protest(Id slice, const std::string& group, People participants,
                 People strikers=0) {
        require_stage({9});
        ensure(people_.has_slice(slice) && participants>0 && strikers>=0 &&
               participants<=group_members(slice,group) &&
               participation_this_month_[slice]+participants<=people_.slice(slice).count &&
               strikers<=participants && strikers<=people_.employed(slice) &&
               scheduled_strikes_[month()+1][slice]+strikers<=people_.employed(slice),
               "political action exceeds actual participants or workers");
        if(strikers>0) {
            const auto& d=people_.demographic(
                people_.slice(slice).key.demographic);
            const auto country=sovereignty_.find(d.region);
            if(country!=sovereignty_.end())
                ensure(p2_rule(country->second,country->second,
                       P2ClauseKind::peaceful_strike_allowed).value_or(1)!=0,
                       "P2 legal strike right does not permit this action");
        }
        participation_this_month_[slice]+=participants;
        scheduled_strikes_[month()+1][slice]+=strikers;
        events_.push_back("verified-protest");
    }
    [[nodiscard]] People protest_participants(Id slice) const {
        auto it=participation_this_month_.find(slice);
        return it==participation_this_month_.end()?0:it->second;
    }
    [[nodiscard]] People currently_striking(Id slice) const {
        const auto monthly=strike_active_.find(slice);
        const auto today=p5_active_daily_strikes_.find(slice);
        return phaseb::add_checked(
            monthly==strike_active_.end()?0:monthly->second,
            today==p5_active_daily_strikes_.end()?0:today->second);
    }
    void seed_government(std::string country, std::string head,
                         std::string prime, People chamber_seats, People quorum) {
        ensure(stage_ == -1 && commit_id_ == 0 && !country.empty() &&
               !head.empty() && !prime.empty() && chamber_seats > 0 &&
               quorum > 0 && quorum <= chamber_seats &&
               !governments_.contains(country), "invalid government seed");
        bool sovereign_exists = false;
        for (const auto& [region, sovereign] : sovereignty_) {
            (void)region;
            if (sovereign == country) sovereign_exists = true;
        }
        ensure(sovereign_exists, "country has no region");
        governments_.emplace(country, GovernmentState{country, head, prime, chamber_seats, quorum, 1});
    }
    // P1 exposes legally configured country government, not a second
    // electorate, public sector payroll, political-power or treasury ledger.
    void seed_p1_constitution(const std::string&,P1Constitution);
    [[nodiscard]] const P1Constitution& p1_constitution(const std::string&)const;
    [[nodiscard]] const P1Coalition& p1_coalition(const std::string&)const;
    [[nodiscard]] P1AuthorityView p1_authority(const std::string&)const;
    void seed_p1_coalition(const std::string&,P1Coalition);
    void p1_vote_no_confidence(const std::string&,
                               const std::vector<std::string>&,std::int64_t);
    [[nodiscard]] P1JudiciaryView p1_judiciary_view(
        const std::string&)const;
    void p1_observe_legal_disputes(std::int64_t);
    // New scenarios opt in at creation. Older saves have no cabinet block.
    void seed_cabinet(const std::string&,std::map<std::string,MinisterProfile>,bool separate=false);
    [[nodiscard]] bool has_cabinet(const std::string& country)const {
        return cabinets_.contains(country);
    }
    [[nodiscard]] bool separate_executive(const std::string&)const;
    [[nodiscard]] const std::string& executive_head(const std::string&)const;
    [[nodiscard]] const std::string& state_head(const std::string& country)const {
        return governments_.at(country).head_of_state;
    }
    [[nodiscard]] bool can_confirm_cabinet(const std::string& country,std::int64_t today)const;
    [[nodiscard]] MinistryView ministry(const std::string&,const std::string&)const;
    void appoint_minister(const std::string&,const std::string&,const std::string&,
                          const std::string&,std::int64_t today);
    void open_cabinets(std::int64_t today);
    void advance_careers(std::int64_t today);
    void order_department(const std::string&,const std::string&,const std::string&,
                          bool establish,std::int64_t today);
    void seed_department(const std::string&,const std::string&);
    void seed_character_trait(const std::string&,const std::string&);
    [[nodiscard]] const Career* career(const std::string& person)const {
        auto it=careers_.find(person);
        return it==careers_.end()?nullptr:&it->second;
    }
    // Non-persistent projection of Phase D knowledge. Only a government or
    // a completed public commission can supply evidence for its own country.
    template<class Known> void project_public_research(Known known) {
        usable_studies_.clear();
        for(const auto& [country,government]:governments_) {
            (void)government;
            for(const auto& d:departments)
                if(!d.technology.empty()&&known(country,std::string(d.technology)))
                    usable_studies_.emplace(country,std::string(d.id));
        }
    }
    [[nodiscard]] std::int64_t regional_effect_ppm(const std::string&,P1InstitutionKind,
                                                  std::string_view,const std::string&)const;
    void retire_ineligible_ministers();
    [[nodiscard]] bool cabinet_due(std::int64_t day)const {
        return !cabinets_.empty()||appointments_.contains(day)||department_orders_.contains(day);
    }
    [[nodiscard]] std::int64_t institutional_effect_ppm(
        const std::string&,P1InstitutionKind,std::string_view)const;
    [[nodiscard]] int finance_office_bonus_ppm(const std::string& country)const{
        return office_bonus(country,*portfolio("finance"));
    }
    [[nodiscard]] int office_operation_ppm(const std::string& country,
                                            std::string_view office)const {
        if(!has_cabinet(country))return 1'000'000;
        const auto* p=portfolio(office);
        ensure(p&&p->service==P1InstitutionKind::administration,"not a core office");
        const auto base=service_operation(country,p->service);
        return base+static_cast<int>(p4_scaled(base,office_bonus(country,*p),1'000'000));
    }
    [[nodiscard]] Money executable_daily_pension(
            const std::string& country,Money ceiling,People eligible)const {
        if(!has_cabinet(country))return ceiling;
        MinistryView view;
        if(eligible<=0||p2_selected_law(country,"welfare")!="old_age_pension")return 0;
        (void)service_operation(country,P1InstitutionKind::welfare,&view);
        if(!view.served)return 0;
        // Processing is capped by actual slots. A statutory payment and a
        // reformer's improvement may only offset a delivery shortfall.
        const auto limit=p4_scaled(ceiling,std::min(eligible,view.served),eligible);
        const auto bonus=service_effect(country,*portfolio("welfare"),"state_welfare_payments_add",1'000'000);
        const auto delivered=p4_scaled(1'000'000,view.served,view.capacity);
        return p4_scaled(limit,std::clamp<std::int64_t>(delivered+bonus,0,1'000'000),1'000'000);
    }
    [[nodiscard]] std::int64_t conscription_limit_ppm(
            const std::string& country,std::int64_t base)const {
        return std::clamp<std::int64_t>(phaseb::add_checked(base,
            institutional_effect_ppm(country,P1InstitutionKind::interior,
                "state_conscription_rate_add")),0,1'000'000);
    }
    [[nodiscard]] Money statutory_wage_floor(const std::string& country)const {
        const auto floor=p2_rule(country,country,
            P2ClauseKind::minimum_monthly_contract_wage).value_or(0);
        if(!has_cabinet(country)||floor<=0)return floor;
        Money wage=floor;
        for(auto kind:{P1InstitutionKind::welfare,P1InstitutionKind::labor}) {
            const auto delta=institutional_effect_ppm(country,kind,"building_minimum_wage_mult");
            wage=phaseb::add_checked(wage,delta>=0?p4_scaled(floor,delta,1'000'000):
                -p4_scaled(floor,-delta,1'000'000));
        }
        return std::max<Money>(wage,0);
    }
    [[nodiscard]] P1LegitimacyView p1_legitimacy(const std::string&)const;
    // National capacities derive from enacted laws, actual organizations and
    // ongoing policy commitments; they are never spendable financial stocks.
    [[nodiscard]] P1FlowCapacity p1_authority_capacity(
        const std::string&)const;
    [[nodiscard]] P1AuthorityConsequences p1_authority_consequences(
        const std::string&)const;
    [[nodiscard]] std::int64_t p1_local_decree_ppm(
        const std::string&,const std::string&,const std::string&)const;
    void p1_schedule_mandate(P1Mandate,const std::string&,std::int64_t);
    void p1_schedule_mandate_termination(
        const std::string&,const std::string&,const std::string&,
        std::int64_t);
    [[nodiscard]] bool has_due_p1_mandates(std::int64_t day)const {
        return p1_pending_mandates_.contains(day);
    }
    void phase_time_apply_p1_mandates(std::int64_t);
    [[nodiscard]] const std::map<std::string,P1Mandate>&
        p1_active_mandates()const{return p1_active_mandates_;}
    void p1_record_standing(P1StandingEvidence);
    void p1_register_ship(P1NavalHull);
    void p1_register_army_rating(P1ArmyRating);
    void p1_set_navy_inventory_verified(const std::string&,bool);
    void p1_retire_ship(const std::string&);
    [[nodiscard]] P1MilitaryPowerView p1_military_power(
        const std::string&)const;
    [[nodiscard]] P1GoodsLeadershipView p1_goods_leadership(
        const std::string&,std::int64_t,std::int64_t)const;
    [[nodiscard]] P1PrestigeView p1_prestige(const std::string&)const;
    [[nodiscard]] P1PowerRank p1_power_rank(const std::string&)const;
    [[nodiscard]] const std::map<std::string,P1StandingEvidence>&
        p1_standing()const{return p1_standing_;}
    // E's real territory and C's real POP registry determine incorporated
    // state costs; offices must be physically backed by C facility and staff.
    [[nodiscard]] P1GdpView p1_gdp(
        const std::string&,std::int64_t,std::int64_t)const;
    void phase_d_record_paid_construction_value(
        const std::string&,const std::string&,const std::string&,
        Quantity,Money);
    void p1_set_incorporation(const std::string&,bool);
    [[nodiscard]] std::optional<bool> p1_region_incorporated(
            const std::string& region) const {
        const auto found=p1_incorporation_.find(region);
        if(found==p1_incorporation_.end())return std::nullopt;
        return found->second;
    }
    void p1_register_office(P1OfficeEvidence);
    [[nodiscard]] bool p1_has_office(const std::string& country) const {
        if(aggregate_&&country=="A")for(const auto& r:aggregate_->states)
            if(r.sites[aggregate::office].levels)return true;
        for(const auto& [id,office]:p1_offices_)
            if(p1_institutions_.at(id).country==country)return true;
        return false;
    }
    void phase_time_consume_administration_inputs();
    [[nodiscard]] bool administration_inputs_due(int day,int days_in_month) const;
    void p1_register_national_building_level(const std::string&,std::uint32_t);
    void p1_register_commander(P1CommanderEvidence);
    [[nodiscard]] std::int64_t p2_government_office_wage_modifier_ppm(const std::string&) const;
    [[nodiscard]] P1BureaucracyView p1_bureaucracy(
        const std::string&)const;
    void seed_p1_institution(const std::string&,const std::string&,
                             P1InstitutionKind,std::uint8_t);
    [[nodiscard]] std::pair<std::uint8_t,People> p1_institution_legal_capacity(
        const std::string& institution_id) const;
    [[nodiscard]] P1InstitutionView p1_institution_capacity(
                             const std::string&)const;
    [[nodiscard]] bool has_due_p1_government(std::int64_t)const;
    void schedule_p1_cabinet_daily(const std::string&,const std::string&,
                                  std::string,P1Coalition,std::int64_t,
                                  const std::string&);
    void schedule_p1_head_succession_daily(const std::string&,
                                          const std::string&,std::string,
                                          std::int64_t,const std::string&);
    void phase_time_apply_p1_government(std::int64_t);
    // P4's real electoral calendar: each elected institution/region has
    // its own contest, legal term, outcome and due date.
    void p4_register_party(P4Party);
    void p4_set_official_affiliation(const std::string&,const std::string&,
                                      const std::string&,std::int64_t);
    void p4_daily_party_campaigns(std::int64_t);
    [[nodiscard]] bool p4_has_campaign_due(std::int64_t)const;
    [[nodiscard]] const std::map<std::pair<std::string,std::string>,
          P4OfficialAffiliation>& p4_official_affiliations()const {
        return p4_official_affiliations_;
    }
    void p4_set_group_affinity(const std::string&,const std::string&,int);
    void p4_seed_contest(P4Contest);
    void p4_seed_general_election(std::string country,std::string id,
        std::string legal_basis,std::int64_t first_day,std::int32_t turnout_ppm);
    // Named nominees must bind to actual P1 PersonAnchor/POP, not phantom
    // politician populations. Party-only legacy lists remain supported.
    void p4_nominate(const std::string&,const std::string&,
                     std::vector<std::string>);
    [[nodiscard]] const std::map<std::pair<std::string,std::string>,
          std::vector<std::string>>& p4_nominations()const {
        return p4_nominations_;
    }
    [[nodiscard]] const std::map<std::pair<std::string,std::string>,
          P4PersonTerm>& p4_person_terms()const {return p4_person_terms_;}
    [[nodiscard]] const std::map<std::string,P4Party>& p4_parties()const {
        return p4_parties_;
    }
    [[nodiscard]] const std::map<std::string,P4Contest>& p4_contests()const {
        return p4_contests_;
    }
    [[nodiscard]] const P4Contest& p4_contest(const std::string& id)const {
        return p4_contests_.at(id);
    }
    [[nodiscard]] const std::map<std::string,P4Result>& p4_nonparliament_results()const {
        return p4_nonparliament_results_;
    }
    [[nodiscard]] const std::vector<P4Result>& p4_history()const {
        return p4_history_;
    }
    [[nodiscard]] std::vector<std::string> p4_due_contests(std::int64_t)const;
    [[nodiscard]] bool p4_has_due_amendment(std::int64_t)const;
    [[nodiscard]] bool p4_parliament_dissolved(const std::string&)const;
    [[nodiscard]] People p4_eligible(const std::string&)const;
    [[nodiscard]] P4Ballot p4_autonomous_ballot(const std::string&)const;
    void p4_hold_contest(const std::string&,std::int64_t,std::int64_t,P4Ballot);
    void p4_dissolve(const std::string&,const std::string&,const std::string&,
                     std::int64_t,std::int64_t);
    void p4_schedule_term_amendment(P4TermAmendment,const std::string&,
                                    const std::vector<std::string>&,std::int64_t);
    void phase_time_apply_p4_amendments(std::int64_t);
    [[nodiscard]] P4CompetitionView p4_competition(const std::string&)const;
    // P2: legal authority and effective clauses; P1/P4/C retain their own
    // office, election, tax and demographic state and transaction ownership.
    void p2_seed_base(P2BaseLaw);
    // Native government form is the P1 authority; enacted law modifies it.
    void p2_sync_constitution(const P2BaseLaw&);
    void p2_seed_amendment(P2Amendment);
    void p2_register_upper_chamber(const std::string&,const std::string&);
    void p2_approve_upper_bill(const std::string&,
                                const std::vector<std::string>&);
    void p2_register_group_demand(P2GroupDemand);
    void p2_auto_negotiate_pending(std::int64_t);
    [[nodiscard]] bool p2_has_negotiable_bills()const;
    [[nodiscard]] const std::map<std::string,
          std::vector<P2NegotiatedAmendment>>& p2_negotiated()const {
        return p2_negotiated_;
    }
    [[nodiscard]] bool p2_is_active_base(const std::string&)const;
    [[nodiscard]] bool p2_amendment_active(const std::string&)const;
    [[nodiscard]] std::optional<std::int64_t> p2_rule(
        const std::string&,const std::string&,P2ClauseKind)const;
    [[nodiscard]] std::optional<std::string> p2_selected_law(
        const std::string&,const std::string&)const;
    [[nodiscard]] P2PoliticalSupportView p2_political_support(
        const std::string&,const std::string&,const std::string&)const;
    [[nodiscard]] std::int32_t p2_political_strength_ppm(
        const std::string&,P3GroupType,const std::string& sponsor_group={})const;
    // Read-only actual law modifiers. Numeric values are parts-per-million
    // with 1,000,000 representing 1.0, including legacy raw unit +100.
    [[nodiscard]] std::int64_t p2_modifier_ppm(
        const std::string& country,const std::string& effect_key)const;
    [[nodiscard]] std::int64_t p2_private_construction_order_modifier_ppm(
        const std::string& country)const;
    [[nodiscard]] std::int64_t p2_national_influence_ppm(
        const std::string& country)const;
    [[nodiscard]] double p2_catalog_modifier_value(
        const std::string& country,std::string_view key,
        int institution_level=0)const;
    [[nodiscard]] double p2_region_modifier_value(
        const std::string& region,std::string_view key)const;
    [[nodiscard]] bool p2_catalog_group_active(
        const std::string& country,std::string_view group)const;
    [[nodiscard]] std::string p2_taxation_choice(
        const std::string& country)const;

    [[nodiscard]] std::map<std::string,politics::LawModifier>
        p2_active_modifiers(const std::string& country)const;
    void p2_seed_culture(P2CultureTraits);
    void p2_seed_religion(P2ReligionTraits);
    void p2_seed_national_identity(P2NationalIdentity);
    [[nodiscard]] std::optional<P2AcceptanceView> p2_acceptance(
        const std::string& country,Id pop_slice,const std::string& region={})const;
    [[nodiscard]] P2SocialRights p2_social_rights(
        const std::string& country,Id slice,const std::string& region={})const;
    [[nodiscard]] std::optional<P2AcceptanceLawEffect>
        p2_acceptance_effect(const std::string& country,Id pop_slice)const;
    enum class MigrationRule { scenario, ordinary_market };
    [[nodiscard]] bool p2_migration_permitted(
        Id pop_slice,const std::string& destination_region,
        MigrationRule rule=MigrationRule::scenario)const;
    [[nodiscard]] const auto& living_conditions()const {return living_;}
    [[nodiscard]] int household_grade(Id household)const {
        const auto it=living_.find(household);
        return it==living_.end()?0:it->second.grade;
    }
    struct MarketJobMigrationRegion {
        std::string market;
        std::optional<int> staple_coverage_bp;
        People open_jobs{};
    };
    // Observations are explicit: a shared owner, price, or trade route is
    // not market membership. Slots represent funded, unclaimed worker jobs.
    void apply_market_job_migration(
        std::map<std::string,MarketJobMigrationRegion> observations,
        int min_gain_bp,bool use_realized_living_conditions=false);
    [[nodiscard]] bool p2_citizenship_vote_allowed(
        const std::string& country,Id pop_slice)const;
    void phase_time_enforce_abolition();
    [[nodiscard]] std::int32_t p2_institution_factor_ppm(
        const std::string&,P1InstitutionKind)const;
    [[nodiscard]] int p2_voting_age(const std::string&)const;
    [[nodiscard]] P2TermView p2_term(const std::string&)const;
    [[nodiscard]] bool p2_candidate_eligible(
        const std::string&,const std::string&)const;
    void p2_submit_bill(P2Bill,std::int64_t);
    // Existing law template first; 1.15 catalogue choice otherwise.
    void p2_propose_catalogue_reform(const std::string& country,
        const std::string& domain,const std::string& choice,
        const std::string& provenance,std::int64_t today);
    void p2_review_due(std::int64_t);
    [[nodiscard]] bool p2_has_review_due(std::int64_t)const;
    [[nodiscard]] bool p2_enactment_ready(const std::string&)const;
    [[nodiscard]] const std::map<std::string,P2Enactment>& p2_enactments()const {
        return p2_enactments_;
    }
    void p2_approve_bill(const std::string&,const std::vector<std::string>&);
    [[nodiscard]] P1LegislativePowers p1_legislative_powers(const std::string&)const;
    void p1_set_legislative_powers(const std::string&,P1LegislativePowers);
    void p2_open_assent(const std::string&);
    void p2_apply_constitutional_choice(const P2BaseLaw&);
    void p2_sign_bill(const std::string&,const std::string&,std::int64_t);
    void p2_veto_bill(const std::string&,const std::string&,std::int64_t);
    void p2_override_veto(const std::string&,const std::vector<std::string>&,
                          const std::vector<std::string>&,std::int64_t);
    void p2_cancel_bill(const std::string&,std::int64_t);
    void p2_assent_due(std::int64_t);
    [[nodiscard]] bool p2_has_assent_due(std::int64_t)const;
    void p2_promulgate_bill(const std::string&,const std::string&,std::int64_t);
    [[nodiscard]] bool p2_has_due(std::int64_t)const;
    void phase_time_apply_p2(std::int64_t);
    [[nodiscard]] const std::map<std::string,P2BaseLaw>& p2_laws()const {
        return p2_laws_;
    }
    [[nodiscard]] const std::map<std::string,P2Bill>& p2_bills()const {
        return p2_bills_;
    }
    [[nodiscard]] const std::vector<P2LawEvent>& p2_history()const {
        return p2_history_;
    }
    [[nodiscard]] const GovernmentState& government(const std::string& country) const {
        return governments_.at(country);
    }
    [[nodiscard]] const std::map<std::string,GovernmentState>&
            governments()const {return governments_;}
    // Stage0 applies the effective month's entry. It is still pending at
    // the committed month boundary before that native day has run.
    [[nodiscard]] std::optional<std::pair<std::int64_t,int>>
    pending_country_tax(const std::string& country)const {
        for(auto scheduled=scheduled_country_income_tax_.lower_bound(month());
            scheduled!=scheduled_country_income_tax_.end();++scheduled) {
            const auto rate=scheduled->second.find(country);
            if(rate!=scheduled->second.end())
                return std::pair{scheduled->first,rate->second};
        }
        return std::nullopt;
    }
    [[nodiscard]] bool has_pending_country_tax(const std::string& country)const {
        const auto scheduled=scheduled_country_income_tax_.find(month()+1);
        return scheduled!=scheduled_country_income_tax_.end() &&
               scheduled->second.contains(country);
    }
    // Optional explicit country->treasury binding. The wallet remains in the
    // original C FinancialLedger; no sovereign cash/debt is duplicated.
    void seed_country_treasury(const std::string& country,
                               const std::string& wallet) {
        ensure(stage_==-1&&commit_id_==0&&governments_.contains(country)&&
               actors_.contains(wallet)&&!country_treasuries_.contains(country),
               "invalid country treasury binding");
        for(const auto& [other,actor]:country_treasuries_)
            ensure(actor!=wallet||other==country,
                   "shared treasury across sovereign countries");
        country_treasuries_.emplace(country,wallet);
    }
    [[nodiscard]] bool has_country_treasury(const std::string& country)const {
        return governments_.contains(country) &&
               (country_treasuries_.contains(country)||actors_.contains(country));
    }
    [[nodiscard]] const std::string& country_treasury(
            const std::string& country)const {
        ensure(governments_.contains(country),"unknown fiscal country");
        const auto bound=country_treasuries_.find(country);
        if(bound!=country_treasuries_.end())return bound->second;
        // Explicit country wallet is the only safe convention, never infer a
        // treasury from a random company or another state's wallet.
        ensure(actors_.contains(country),"country treasury needs explicit binding");
        return governments_.at(country).country;
    }
    [[nodiscard]] const std::string& country_financial_wallet(
            const std::string& country)const {
        if(governments_.contains(country))return country_treasury(country);
        ensure(actors_.contains(country),"customs country wallet missing");
        return country;
    }
    void seed_country_base_minting(const std::string& country,Money weekly) {
        ensure(stage_==-1&&commit_id_==0&&country_treasuries_.contains(country)&&
               weekly>0&&weekly<=1'000'000'000&&!country_base_minting_.contains(country),
               "invalid base minting seed");
        country_base_minting_.emplace(country,weekly);
    }
    [[nodiscard]] bool has_daily_base_minting() const {
        return !country_base_minting_.empty();
    }
    void phase_time_post_base_minting(std::int64_t today) {
        require_stage({5});
        ensure(today>=0,"invalid base minting day");
        const auto weekday=today%7;
        for(const auto& [country,weekly]:country_base_minting_) {
            // Differences of cumulative rounded shares give exactly the
            // weekly amount over any seven consecutive days and need no carry.
            const Money amount=weekly*(weekday+1)/7-weekly*weekday/7;
            if(amount==0)continue;
            const auto& treasury=country_treasury(country);
            const auto revenue=account(treasury,"minting_revenue");
            if(!money_.has_account(revenue))
                money_.add_account(revenue,treasury,AccountType::revenue);
            // Settlement credits the treasury deposit against new monetary
            // reserves, not a firm, bank loan, tax or pre-existing transfer.
            money_.post({unique("base-minting"),"weekly base monetary issuance apportioned daily",{
                {account(treasury,"cash"),amount,0},{revenue,0,amount},
                {"BANK:reserves",amount,0},{"BANK:deposit",0,amount}}});
        }
    }
    [[nodiscard]] static Money operating_account_difference(Money a,Money b) {
        constexpr auto lo=std::numeric_limits<Money>::min();
        constexpr auto hi=std::numeric_limits<Money>::max();
        if((b>0&&a<lo+b)||(b<0&&a>hi+b))
            throw std::overflow_error("country operating account delta overflow");
        return a-b;
    }
    [[nodiscard]] CountryOperatingFlow country_operating_totals(
            const std::string& country) const {
        const auto& treasury=country_treasury(country);
        const auto received=[&](std::string_view category) {
            const auto key=account(treasury,std::string(category));
            return money_.has_account(key)?
                operating_account_difference(0,money_.balance(key)):Money{};
        };
        return {phaseb::add_checked(
                    phaseb::add_checked(received("revenue"),received("minting_revenue")),
                    phaseb::add_checked(received("consumption_tax_revenue"),
                                        received("dividend_tax_revenue"))),
                money_.balance(account(treasury,"expense"))};
    }
    // Observe the operating accounts without posting or reclassifying money.
    // Day d is the closing sample; day d-7 is the opening bound of this window.
    void record_daily_country_operating_totals(std::int64_t day,
            const std::map<std::string,CountryOperatingFlow>& opening) {
        require_stage({9});
        ensure(day>0&&opening.size()<=100'000,"invalid fiscal observation day");
        std::erase_if(country_operating_samples_,[&](const auto& entry) {
            return !opening.contains(entry.first)||!has_country_treasury(entry.first);
        });
        for(const auto& [country,begin]:opening) {
            if(!has_country_treasury(country))continue;
            const auto end=country_operating_totals(country);
            auto& samples=country_operating_samples_[country];
            using Sample=std::tuple<std::int64_t,Money,Money>;
            const Sample boundary{day-1,begin.revenue,begin.expenditure};
            if(samples.empty()||samples.back()!=boundary) {
                // Legacy saves, skipped days, and out-of-band legacy postings
                // have no dated evidence. Start a new window, never backfill.
                samples.clear();
                samples.push_back(boundary);
            }
            samples.emplace_back(day,end.revenue,end.expenditure);
            if(samples.size()>8)samples.erase(samples.begin());
        }
    }
    [[nodiscard]] std::optional<CountryOperatingFlow> country_recent_operating_flow(
            const std::string& country) const {
        const auto it=country_operating_samples_.find(country);
        if(it==country_operating_samples_.end()||it->second.size()!=8)
            return std::nullopt;
        const auto& [unused,first_income,first_expense]=it->second.front();
        (void)unused;
        const auto [income,expense]=country_operating_totals(country);
        const auto& [day,last_income,last_expense]=it->second.back();
        (void)day;
        if(income!=last_income||expense!=last_expense)return std::nullopt;
        return CountryOperatingFlow{
            operating_account_difference(income,first_income),
            operating_account_difference(expense,first_expense)};
    }
    [[nodiscard]] CountryFiscalView country_fiscal(
            const std::string& country)const {
        const auto& treasury=country_treasury(country);
        Money due=0;
        for(const auto& [key,amount]:sovereign_coupon_due_)
            if(sovereign_bonds_.at(key.first).country==country)
                due=phaseb::add_checked(due,amount);
        const auto receipts=[&](const auto* category) {
            const auto key=account(treasury,category);
            return money_.has_account(key)?-money_.balance(key):0;
        };
        const Money consumption=receipts("consumption_tax_revenue");
        const Money dividend_tax=receipts("dividend_tax_revenue");
        const Money minting=receipts("minting_revenue");
        // The daily split pays this amount over any seven days. Read the
        // existing policy, not prior receipts or an estimate of GDP.
        const auto base_minting=country_base_minting_.find(country);
        const Money weekly_base_minting=base_minting==country_base_minting_.end()?0:base_minting->second;
        const auto operating=country_operating_totals(country);
        return {country,treasury,cash(treasury),
                outstanding_loan(treasury),income_tax_ppm(country),
                aggregate_&&country=="A"?aggregate_->debt():sovereign_bond_principal(country),due,
                operating.revenue,operating.expenditure,consumption,dividend_tax,minting,
                receipts("interest_payable"),weekly_base_minting,
                outstanding_worker_wages(treasury),country_recent_operating_flow(country)};
    }
    // Scenario-defined civilian funding authority, not a universal
    // appropriation power or a substitute for parliamentary approval.
    void seed_civilian_spending_cap_authority(const std::string& country) {
        ensure(stage_==-1&&commit_id_==0&&has_country_treasury(country)&&
               p1_constitutions_.contains(country)&&p1_authority(country).direct_executive&&
               p1_constitution(country).legislature==P1LegislatureKind::none&&
               !civilian_spending_cap_grants_.contains(country),
               "invalid civilian funding authority seed");
        civilian_spending_cap_grants_.insert(country);
    }
    [[nodiscard]] bool has_civilian_spending_cap_authority(
            const std::string& country)const {
        return civilian_spending_cap_grants_.contains(country)&&
               has_country_treasury(country)&&p1_constitutions_.contains(country)&&p1_authority(country).direct_executive&&
               p1_constitution(country).legislature==P1LegislatureKind::none;
    }
    // Both procedures use the same persisted country grant. P2 reforms
    // may change direct authority but never remove the seeded legislature,
    // so an elected grant cannot become an executive-only shortcut.
    void seed_elected_civilian_spending_cap_authority(const std::string& country) {
        ensure(stage_==-1&&commit_id_==0&&elected_civilian_spending_cap_form(country)&&
               !civilian_spending_cap_grants_.contains(country),
               "invalid elected civilian funding authority seed");
        civilian_spending_cap_grants_.insert(country);
    }
    [[nodiscard]] bool has_elected_civilian_spending_cap_authority(
            const std::string& country)const {
        return civilian_spending_cap_grants_.contains(country)&&
               elected_civilian_spending_cap_form(country);
    }
    [[nodiscard]] std::optional<Money> civilian_spending_cap(
            const std::string& country)const {
        const auto cap=civilian_spending_caps_.find(country);
        if(cap==civilian_spending_caps_.end())return std::nullopt;
        return cap->second;
    }
    [[nodiscard]] std::optional<std::pair<std::int64_t,Money>>
    pending_civilian_spending_cap(const std::string& country)const {
        const auto cap=pending_civilian_spending_caps_.find(country);
        if(cap==pending_civilian_spending_caps_.end())return std::nullopt;
        return cap->second;
    }
    void propose_civilian_spending_cap(const std::string& country,
            const std::string& proposer,Money daily_cap) {
        require_stage({9});
        ensure(daily_cap>=0,"invalid civilian spending cap");
        ensure(has_civilian_spending_cap_authority(country)&&
               executive_head(country)==proposer,
               "unauthorized civilian spending cap");
        schedule_civilian_spending_cap(country,daily_cap);
    }
    void propose_elected_civilian_spending_cap(const std::string& country,
            const std::string& proposer,const std::vector<std::string>& supporting_parties,
            Money daily_cap) {
        require_stage({9});
        ensure(daily_cap>=0,"invalid civilian spending cap");
        ensure(has_elected_civilian_spending_cap_authority(country)&&
               executive_head(country)==proposer,
               "unauthorized elected civilian spending cap");
        require_elected_support(country,supporting_parties,
            "P4 dissolved parliament cannot enact a civilian spending cap");
        schedule_civilian_spending_cap(country,daily_cap);
    }

private:
    [[nodiscard]] bool elected_civilian_spending_cap_form(const std::string& country)const {
        return has_country_treasury(country)&&p1_constitutions_.contains(country)&&
               p1_constitution(country).legislature==P1LegislatureKind::unicameral&&
               !p1_authority(country).direct_executive;
    }
    void schedule_civilian_spending_cap(const std::string& country,Money daily_cap) {
        ensure(!pending_civilian_spending_caps_.contains(country),
               "duplicate pending civilian spending cap");
        pending_civilian_spending_caps_.emplace(country,
            std::pair{phaseb::add_checked(month(),1),daily_cap});
        events_.push_back("civilian-spending-cap-scheduled:"+country);
    }

public:
    void spend_country_budget(const std::string& country,
                              const std::string& recipient,Money amount) {
        require_stage({5,7,8});
        pay(country_treasury(country),recipient,amount);
        events_.push_back("country-budget-paid:"+country);
    }
    void borrow_country_budget_from_bank(const std::string& country,Money amount) {
        require_stage({1});
        lend(country_treasury(country),amount);
        events_.push_back("country-bank-credit:"+country);
    }
    [[nodiscard]] bool country_tax_uses_direct_executive(
            const std::string& country) const {
        return p1_constitutions_.contains(country)&&p1_authority(country).direct_executive;
    }
    void propose_tax_law(const std::string& country, const std::string& proposer,
                         const std::vector<std::string>& supporting_parties, int ppm) {
        require_stage({9});
        ensure(ppm>=0&&ppm<=1'000'000,"invalid tax rate");
        ensure(national_income_tax_rate_permitted(country,ppm),
               "P2 national tax proposal outside binding legal rate limits");
        ensure(executive_head(country)==proposer&&!has_pending_country_tax(country),
               "unauthorized or duplicate national income-tax bill");
        if(country_tax_uses_direct_executive(country)) {
            ensure(supporting_parties.empty(),
                   "P1 direct executive may not invent parliamentary votes");
        } else {
            require_elected_support(country,supporting_parties,
                "P4 dissolved parliament cannot enact a new tax law");
        }
        scheduled_country_income_tax_[month()+1][country]=ppm;
        events_.push_back("constitutional-tax-law:"+country);
    }
    void appoint_cabinet(const std::string& country, const std::string& head,
                        std::string minister, const std::vector<std::string>& supporting_parties) {
        require_stage({9});
        ensure(!p1_constitutions_.contains(country),
               "P1 constitutional cabinet must use dated government formation");
        const auto& g=governments_.at(country);
        const auto& result=legislature_for(country);
        ensure(g.head_of_state == head && !minister.empty() &&
               result.total_seats == g.chamber_seats &&
               coalition_seats(supporting_parties,result) >= g.quorum,
               "cabinet lacks appointment authority or national majority");
        scheduled_cabinets_[month()+1].push_back({country, "", std::move(minister), false, true});
        events_.push_back("cabinet-approved");
    }
    void change_head_of_state(const std::string& country,
                              const std::string& current_head,
                              std::string successor) {
        require_stage({9});
        ensure(!p1_constitutions_.contains(country),
               "P1 constitutional succession must use dated office transition");
        const auto& g=governments_.at(country);
        ensure(g.head_of_state == current_head && !successor.empty() &&
               current_head != successor, "invalid head-of-state succession");
        scheduled_cabinets_[month()+1].push_back({country, std::move(successor), "", true, false});
        events_.push_back("head-of-state-succession");
    }
    void set_voting_age(int age) {
        ensure(stage_ == -1 && commit_id_ == 0 && age >= 0 && age <= 120, "bad opening voting age");
        voting_age_years_ = age;
    }
    void enable_demography(phaseb::DemographyRules rules) {
        ensure(stage_ == -1 && commit_id_ == 0, "demography mode must be chosen before start");
        demography_enabled_ = true;
        demographic_rules_ = std::move(rules);
    }
    [[nodiscard]] Money cash(const std::string& who) const {
        ensure(actors_.contains(who), "missing wallet");
        return money_.balance(account(who, "cash"));
    }
    [[nodiscard]] Quantity stock(const std::string& holder, const std::string& region,
                                 const std::string& good) const {
        return goods_.stock({holder, region, good});
    }
    [[nodiscard]] const std::map<InventoryKey,Quantity>&
            physical_inventory()const{return goods_.holdings();}
    [[nodiscard]] People unit_slice_strength(const std::string& unit,Id slice) const {
        auto owner=units_.find(unit);
        if(owner==units_.end())return 0;
        auto assigned=owner->second.find(slice);
        return assigned==owner->second.end()?0:assigned->second;
    }
    [[nodiscard]] People active_strength(const std::string& unit) const {
        const auto& a = units_.at(unit);
        People total = 0;
        for (const auto& [id, n] : a) { (void)id; total = phaseb::add_checked(total, n); }
        return total;
    }
    [[nodiscard]] People assigned(Id slice) const {
        People total = 0;
        for (const auto& [unit, assignments] : units_) {
            (void)unit;
            auto it = assignments.find(slice);
            if (it != assignments.end()) total = phaseb::add_checked(total, it->second);
        }
        return total;
    }
    [[nodiscard]] People eligible_voters() const {
        People total = 0;
        for (const auto& [id, s] : people_.slices()) {
            (void)id;
            const auto& d = people_.demographic(s.key.demographic);
            if (d.citizenship == "citizen" &&
                d.service != phaseb::Service::active &&
                d.service != phaseb::Service::pow &&
                d.service != phaseb::Service::missing &&
                people_.age_months_slice(id) >= static_cast<std::int64_t>(voting_age_years_) * 12)
                total = phaseb::add_checked(total, s.count);
        }
        return total;
    }

    // Execute an externally identified command at most once across committed
    // months. A failed staged month also rolls back its dedupe set.
    [[nodiscard]] bool command_processed(
            const std::string& external_id)const {
        return processed_commands_.contains(external_id);
    }
    void command_once(const std::string& external_id, const Task& command) {
        ensure(!external_id.starts_with("P0:ELECTED-PUBLIC-BUILD:"),
               "reserved elected public construction command");
        record_command_once(external_id,command);
    }
private:
    void record_command_once(const std::string& external_id, const Task& command) {
        ensure(stage_ >= 0 && !external_id.empty() &&
               !processed_commands_.contains(external_id),
               "duplicate or invalid command");
        command(*this);
        processed_commands_.insert(external_id);
        events_.push_back("command:" + external_id);
    }
public:
    void pay(const std::string& from, const std::string& to, Money amount) {
        post_cash_payment(from,to,amount,false);
    }
private:
    [[nodiscard]] bool is_private_registered_company(const std::string& actor)const {
        if(!tracked_assets_.contains("company:"+actor)||has_government(actor))
            return false;
        return std::none_of(country_treasuries_.begin(),country_treasuries_.end(),
            [&](const auto& binding){return binding.second==actor;});
    }
    [[nodiscard]] Money private_goods_receipts(const std::string& actor)const {
        const auto key=account(actor,"paid_goods_revenue");
        return money_.has_account(key)?-money_.balance(key):0;
    }
    void post_cash_payment(const std::string& from,const std::string& to,
                           Money amount,bool goods_sale,
                           const std::string* tax_treasury=nullptr,Money tax=0) {
        require_stage({3, 5, 7, 8});
        const auto gross=phaseb::add_checked(amount,tax);
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(from,gross,cash(from));
        ensure(amount>0&&cash(from)>=gross&&actors_.contains(to)&&from!=to&&tax>=0&&
               (tax==0||(goods_sale&&tax_treasury&&from!=*tax_treasury&&
                         actors_.contains(*tax_treasury))),"unfunded payment");
        std::string revenue=account(to,"revenue");
        if(goods_sale&&is_private_registered_company(to)) {
            // A real paid goods sale has its own revenue account. Borrowing,
            // transfers and noncash writeoffs do not count as sale proceeds.
            revenue=account(to,"paid_goods_revenue");
            if(!money_.has_account(revenue))
                money_.add_account(revenue,to,AccountType::revenue);
        }
        std::vector<Posting> journal{
            {account(from,"expense"),gross,0},{account(from,"cash"),0,gross},
            {account(to,"cash"),amount,0},{revenue,0,amount}};
        if(tax) {
            // Categorize the same taxable receipt, without crediting the
            // general revenue account a second time.
            const auto tax_account=account(*tax_treasury,"consumption_tax_revenue");
            if(!money_.has_account(tax_account))
                money_.add_account(tax_account,*tax_treasury,AccountType::revenue);
            journal.push_back({account(*tax_treasury,"cash"),tax,0});
            journal.push_back({tax_account,0,tax});
        }
        money_.post({unique("pay"),tax?"sale with paid consumption tax":"confirmed transfer",
                     std::move(journal)});
        events_.push_back("payment");
        if(tax)events_.push_back("household-consumption-tax-collected");
    }
    void post_paid_dividend(const std::string& firm,const std::string& holder,Money amount,
                            const std::string& treasury={},Money tax=0) {
        std::string retained=account(firm,"capital");
        if(is_private_registered_company(firm)) {
            retained=account(firm,"paid_equity_distributions");
            if(!money_.has_account(retained))
                money_.add_account(retained,firm,AccountType::equity);
        }
        const Money net=amount-tax;
        std::vector<Posting> journal{
            {retained,amount,0},{account(firm,"cash"),0,amount},
            {account(holder,"cash"),net,0},{account(holder,"revenue"),0,net}};
        if(tax) {
            const auto tax_account=account(treasury,"dividend_tax_revenue");
            if(!money_.has_account(tax_account))
                money_.add_account(tax_account,treasury,AccountType::revenue);
            journal.push_back({account(treasury,"cash"),tax,0});
            journal.push_back({tax_account,0,tax});
        }
        money_.post({unique("dividend"),tax?"private dividend after tax withholding":
                    "net shareholder dividend after administrative waste",journal});
        if(tax)events_.push_back("private-dividend-tax-collected");
    }
public:
    void wages(const std::string& payer, const std::string& worker,
               const std::string& treasury, Money gross, Money withheld) {
        require_stage({5});
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(payer,gross,cash(payer));
        ensure(gross > 0 && withheld >= 0 && withheld <= gross && cash(payer) >= gross,
               "unfunded gross wage");
        ensure(actors_.contains(worker) && actors_.contains(treasury) &&
               worker != treasury && payer != worker && payer != treasury, "bad payroll parties");
        const Money net = gross - withheld;
        std::vector<Posting> p{{account(payer, "expense"), gross, 0},
                               {account(payer, "cash"), 0, gross}};
        if (net) {
            p.push_back({account(worker, "cash"), net, 0});
            p.push_back({account(worker, "revenue"), 0, net});
        }
        if (withheld) {
            p.push_back({account(treasury, "cash"), withheld, 0});
            p.push_back({account(treasury, "revenue"), 0, withheld});
        }
        money_.post({unique("payroll"), "gross payroll with withholding", p});
        paid_staff_this_month_[payer]=phaseb::add_checked(paid_staff_this_month_[payer],gross);
        events_.push_back("wages");
    }
    // Common qualification of active national sovereign-interest amendments.
    // Both bank interest accrual and new fixed-coupon issuance use these
    // canonical effects; private borrowing and local ordinances do not.
    [[nodiscard]] std::pair<std::map<std::string,Money>,std::map<std::string,Money>>
    p2_sovereign_amendment_rates()const {
        std::map<std::string,Money> sovereign_flat_points,sovereign_relative;
        constexpr auto relative_key="country_loan_interest_rate_mult";
        for(const auto& amendment_id:p2_active_amendments_) {
            // Only the qualified source can change a sovereign loan rate;
            // generic country aggregation also contains local ordinances.
            const auto points=p2_catalog_raw_modifier(
                amendment_id,"country_loan_interest_rate_add");
            const auto relative=p2_catalog_raw_modifier(amendment_id,relative_key);
            if(points==0&&relative==0)continue;
            const auto& amendment=p2_amendments_.at(amendment_id);
            const auto& parent=p2_laws_.at(amendment.law_id);
            if(parent.tier==P2NormTier::local_ordinance||
               (!parent.scope.empty()&&parent.scope!="national")||
               !p2_is_active_base(amendment.law_id)||
               !politics::catalogue().has(parent.domain,parent.base_choice))continue;
            const auto* source=p2_catalog_amendment(amendment_id);
            if(!source||!p2_catalog_amendment_applies(*source,parent.base_choice))continue;
            if(points!=0) {
                auto& total=sovereign_flat_points[parent.country];
                total=phaseb::add_checked(total,static_cast<Money>(
                    std::llround(points*1'000'000.0)));
            }
            if(relative!=0&&politics::bare_group(parent.domain)=="economic_system"&&
               (source->possible_country_tags.empty()||
                p2_catalog_list_contains(source->possible_country_tags,parent.country))) {
                auto& total=sovereign_relative[parent.country];
                total=phaseb::add_checked(total,static_cast<Money>(
                    std::llround(relative*1'000'000.0)));
            }
        }
        return {std::move(sovereign_flat_points),std::move(sovereign_relative)};
    }
    // Interest is a claim, never a new cash deposit or trade-credit draw.
    // It accrues on real outstanding loan PRINCIPAL at ACT/365 (including
    // leap-year days); integer fractional micro-units are carried per debtor.
    void phase_time_accrue_and_settle_interest() {
        require_stage({8});
        if(bank_interest_annual_ppm_<=0)return;
        constexpr Money denominator=365'000'000;
        // The Petite Bourgeoisie interest trait (and real country law
        // modifiers) changes only the interest due on an existing country's
        // actual financial loan. No rate is assumed for a private company
        // without explicit country/jurisdiction evidence.
        const auto [sovereign_flat_points,sovereign_relative]=p2_sovereign_amendment_rates();
        constexpr auto relative_key="country_loan_interest_rate_mult";
        std::map<std::string,Money> sovereign_rates;
        if(!p3_groups_.empty()||!p2_active_base_.empty())
            for(const auto& [country,gov]:governments_) {
                (void)gov;
                if(!has_country_treasury(country))continue;
                const auto amendment_rate=sovereign_relative.find(country);
                Money legal=amendment_rate==sovereign_relative.end()?0:amendment_rate->second;
                if(p2_selected_law(country,"economic_system")=="laissez_faire")
                    legal=phaseb::add_checked(legal,static_cast<Money>(std::llround(
                        p2_catalog_raw_modifier("law_laissez_faire",relative_key)*1'000'000.0)));
                const auto bonus=phaseb::add_checked(
                    legal,p3_trait_modifier_ppm(country,relative_key));
                const auto ppm=std::clamp<std::int64_t>(
                    1'000'000+bonus,0,2'000'000);
                // Like other P1/P2 rates, flat points change the base
                // before the relative modifier is applied. This only
                // prices interest on an actual sovereign bank loan.
                const auto points=sovereign_flat_points.find(country);
                const Money base=std::max<Money>(0,phaseb::add_checked(
                    bank_interest_annual_ppm_,points==sovereign_flat_points.end()?
                    0:points->second));
                const Money adjusted=phaseb::mul_checked(base,ppm)/1'000'000;
                sovereign_rates.emplace(country_treasury(country),adjusted);
            }
        if(!money_.has_account("BANK:interest_receivable"))
            money_.add_account("BANK:interest_receivable","BANK",
                               AccountType::asset);
        if(!money_.has_account("BANK:interest_revenue"))
            money_.add_account("BANK:interest_revenue","BANK",
                               AccountType::revenue);
        for(const auto& debtor:actors_) {
            const Money principal=outstanding_loan(debtor);
            if(principal<=0)continue;
            const Money carry=bank_interest_fraction_[debtor];
            ensure(carry>=0&&carry<denominator,"invalid interest carry");
            const auto rate=sovereign_rates.contains(debtor)?
                sovereign_rates.at(debtor):bank_interest_annual_ppm_;
            const Money high=phaseb::mul_checked(
                principal/denominator,rate);
            const Money low=phaseb::add_checked(
                phaseb::mul_checked(principal%denominator,rate),carry);
            const Money interest=phaseb::add_checked(high,low/denominator);
            bank_interest_fraction_[debtor]=low%denominator;
            if(interest<=0)continue;
            const auto account_id=account(debtor,"interest_payable");
            if(!money_.has_account(account_id))
                money_.add_account(account_id,debtor,AccountType::liability);
            money_.post({unique("bank-interest-accrual"),
                "interest receivable from actual principal",{
                {account(debtor,"expense"),interest,0},
                {account_id,0,interest},
                {"BANK:interest_receivable",interest,0},
                {"BANK:interest_revenue",0,interest}}});
            events_.push_back("daily-bank-interest-accrued");
        }
        // Sales occurring after Stage5 can leave real cash but still-unpaid
        // earned wages. Keep the interest claim accrued, not paid ahead of
        // payroll; the next lawful wage settlement retains priority.
        std::set<std::string> wage_arrears_employers;
        for(const auto& [id,claim]:wage_arrears_) {
            (void)id;
            if(claim.outstanding>0)wage_arrears_employers.insert(claim.employer);
        }
        for(const auto& debtor:actors_) {
            if(wage_arrears_employers.contains(debtor))continue;
            const auto payable=account(debtor,"interest_payable");
            if(!money_.has_account(payable))continue;
            const Money due=-money_.balance(payable);
            if(due<=0)continue;
            const Money liquid=std::max<Money>(
                0,phase_d_cash_available(debtor));
            const Money paid=std::min(due,liquid);
            if(paid<=0)continue;
            money_.post({unique("bank-interest-payment"),
                "pay recognized loan interest from existing deposit",{
                {payable,paid,0},
                {account(debtor,"cash"),0,paid},
                {"BANK:deposit",paid,0},
                {"BANK:interest_receivable",0,paid}}});
            events_.push_back("daily-bank-interest-paid");
        }
    }
    [[nodiscard]] bool firm_bankrupt(const std::string& firm)const {
        return bankrupt_firms_.contains(firm);
    }
    [[nodiscard]] Money outstanding_worker_wages(const std::string& employer)const {
        Money due=0;
        for(const auto& [id,claim]:wage_arrears_) {
            (void)id;
            if(claim.employer==employer)
                due=phaseb::add_checked(due,claim.outstanding);
        }
        return due;
    }
    [[nodiscard]] const std::map<std::string,WageArrearsClaim>&
            wage_arrears()const{return wage_arrears_;}
    // A bid is an actual buyer policy and must pay for existing stock at the
    // observed market quote. Bankruptcy never destroys or creates goods.
    Quantity sell_bankrupt_inventory(const std::string& firm,
                                    const std::string& buyer,
                                    const std::string& region,
                                    const std::string& good,
                                    Quantity max_units,Money max_price) {
        require_stage({7});
        ensure(bankrupt_firms_.contains(firm)&&actors_.contains(buyer)&&
               !bankrupt_firms_.contains(buyer)&&firm!=buyer&&max_units>0&&
               max_price>0&&has_market(region,good),
               "invalid liquidation stock bid");
        const Money quote=market(region,good).price;
        if(quote<=0||quote>max_price)return 0;
        const Quantity available=phase_d_material_available(firm,region,good);
        const Money spendable=phase_d_cash_available(buyer);
        const Quantity quantity=std::min({
            max_units,available,static_cast<Quantity>(spendable/quote)});
        if(quantity<=0)return 0;
        trade(firm,buyer,region,good,quantity,quote);
        events_.push_back("cash-backed-liquidation-inventory-sale");
        return quantity;
    }
    [[nodiscard]] const std::map<std::string,std::int64_t>&
            bankrupt_firms()const{return bankrupt_firms_;}
    [[nodiscard]] const std::map<std::string,std::int64_t>&
            completed_liquidations()const{return completed_liquidations_;}
    // Close only genuinely empty estates. Unpaid worker, lender, interest or
    // other liabilities keep the estate open; no judicial discharge is forged.
    // Bankruptcy liquidator follows an actual claims waterfall. Verified
    // historical court reparations are paid only after wage creditors and
    // before unsecured bank retirement. No new legal claims are fabricated.
    void phase_time_settle_bankrupt_reparations() {
        require_stage({5});
        for(const auto& [id,claim]:reparations_) {
            if(!bankrupt_firms_.contains(claim.payer)||
               !claim.recognized||claim.remaining<=0||
               outstanding_worker_wages(claim.payer)>0)continue;
            const Money free=std::max<Money>(0,
                phase_d_cash_available(claim.payer));
            const Money amount=std::min(free,claim.remaining);
            if(amount>0)pay_reparation(id,amount);
        }
    }
    // Equity receives only leftover *actual cash*, after every recognized
    // creditor has been satisfied and the business has no residual goods,
    // facilities, investment WIP, financial securities or public debt.
    // A documented 'company:<firm>' share registry is the only beneficiary
    // authority; never guess private owners or pay fictitious dividends.
    [[nodiscard]] bool bankrupt_estate_has_non_cash_rights(
            const std::string& firm)const {
        if(phase_d_wip(firm)>0)return true;
        if(money_.balance(account(firm,"reparations_receivable"))>0)
            return true;
        if(money_.has_account(account(firm,"wage_receivable"))&&
           money_.balance(account(firm,"wage_receivable"))>0)return true;
        if(money_.has_account(account(firm,"bond_coupon_receivable"))&&
           money_.balance(account(firm,"bond_coupon_receivable"))>0)return true;
        if(money_.has_account(account(firm,"bond_coupon_payable"))&&
           money_.balance(account(firm,"bond_coupon_payable"))<0)return true;
        for(const auto& [id,claim]:reparations_) {
            (void)id;
            if(claim.remaining>0&&
               (claim.payer==firm||claim.recipient==firm))
                return true;
        }
        for(const auto& [id,claim]:dividends_) {
            (void)id;
            if(claim.payer==firm||claim.holder==firm)return true;
        }
        for(const auto& [id,svc]:public_institutions_) {
            (void)id;
            if(svc.operator_id==firm)return true;
        }
        for(const auto& [id,site]:facilities_) {
            (void)id;
            if(site.owner==firm)return true;
        }
        for(const auto& [key,qty]:goods_.holdings())
            if(key.holder_id==firm&&qty>0)return true;
        for(const auto& [holder,asset]:security_accounts_)
            if(holder==firm&&shares(asset,firm)>0)return true;
        for(const auto& [holder,currency]:foreign_holders_)
            if(holder==firm&&fx_balance(firm,currency)>0)return true;
        return false;
    }
    void phase_time_distribute_liquidation_equity() {
        require_stage({8});
        for(const auto& [firm,declared]:bankrupt_firms_) {
            (void)declared;
            if(completed_liquidations_.contains(firm)||
               outstanding_worker_wages(firm)>0||
               outstanding_loan(firm)>0||
               phase_d_wip(firm)>0)continue;
            if(money_.balance(account(firm,"debt"))<0)continue;
            if(money_.has_account(account(firm,"interest_payable"))&&
               money_.balance(account(firm,"interest_payable"))<0)continue;
            if(bankrupt_estate_has_non_cash_rights(firm))continue;
            bool property=false;
            const Money available=std::max<Money>(0,
                phase_d_cash_available(firm));
            if(available<=0)continue;
            const auto asset="company:"+firm;
            if(!tracked_assets_.contains(asset))continue;
            const auto holders=ownership_.holders(asset);
            Money total_shares=0;
            for(const auto& [owner,shares]:holders) {
                if(owner==firm){property=true;break;}
                total_shares=phaseb::add_checked(total_shares,shares);
            }
            if(property||total_shares<=0)continue;
            Money remainder=available;
            for(auto it=holders.begin();it!=holders.end();++it) {
                const auto& [owner,shares]=*it;
                const Money amount=std::next(it)==holders.end()?remainder:
                    phaseb::add_checked(
                        phaseb::mul_checked(available/total_shares,shares),
                        phaseb::mul_checked(available%total_shares,shares)/
                        total_shares);
                // Investment principal securities are actually retired.
                // Record the investor's realized accounting gain/loss
                // separately from the transferred existing bank deposit.
                if(amount>0) {
                    if(phase_d_reservation_mode_)
                        resources_.assert_cash_available(firm,amount,
                                                          cash(firm));
                    std::vector<Posting> lines{
                        {account(firm,"capital"),amount,0},
                        {account(firm,"cash"),0,amount},
                        {account(owner,"cash"),amount,0},
                        {security_account(owner,asset),0,shares}};
                    if(amount>shares)
                        lines.push_back({account(owner,"revenue"),0,
                                         amount-shares});
                    else if(shares>amount)
                        lines.push_back({account(owner,"expense"),
                                         shares-amount,0});
                    money_.post({unique("real-company-equity-liquidation"),
                        "actual cash proceeds of retired corporate shares",
                        lines});
                    remainder-=amount;
                } else {
                    // A legitimate investor may receive zero when the
                    // estate has insufficient residual proceeds.
                    money_.post({unique("equity-worthless-retirement"),
                        "unrecoverable principal of dissolved corporation",{
                        {account(owner,"expense"),shares,0},
                        {security_account(owner,asset),0,shares}}});
                }
                ownership_.redeem(asset,owner,shares);
            }
            events_.push_back("actual-liquidation-equity-cash-distribution");
        }
    }

    void phase_time_close_empty_bankrupt_estates(std::int64_t today) {
        require_stage({8});
        ensure(today>=0,"invalid liquidation closing day");
        for(const auto& [firm,declared]:bankrupt_firms_) {
            (void)declared;
            if(completed_liquidations_.contains(firm)||
               outstanding_worker_wages(firm)>0||
               outstanding_loan(firm)>0||cash(firm)!=0||
               phase_d_wip(firm)>0||
               money_.balance(account(firm,"debt"))<0)
                continue;
            if(money_.has_account(account(firm,"interest_payable"))&&
               money_.balance(account(firm,"interest_payable"))<0)
                continue;
            if(bankrupt_estate_has_non_cash_rights(firm))continue;
            completed_liquidations_[firm]=today;
            events_.push_back("empty-real-bankrupt-estate-closed");
        }
    }

    [[nodiscard]] Money live_contract_monthly_payroll(Id worker) const {
        const auto* job=people_.job(worker);
        if(!job||job->count<=0||job->wage_per_month<=0)return 0;
        const Money base=positive_product(job->count,job->wage_per_month);
        if(job->occupation!="bureaucrat"||p1_offices_.empty())return base;
        const auto& region=people_.demographic(people_.slice(worker).key.demographic).region;
        const auto country=sovereignty_.find(region);
        if(country==sovereignty_.end()||!has_country_treasury(country->second)||
           country_treasury(country->second)!=job->employer)return base;
        // Military wages and ordinary private contracts are independent.
        // Only a civil servant at an actual office uses this modifier.
        for(const auto& [id,office]:p1_offices_) {
            const auto& service=public_institutions_.at(id);
            if(service.region!=region||service.operator_id!=job->employer||
               p1_institutions_.at(id).country!=country->second)continue;
            constexpr std::int64_t unit=1'000'000;
            const auto ppm=std::clamp<std::int64_t>(
                unit+p2_government_office_wage_modifier_ppm(country->second)+
                  government_wage_modifier_ppm.at(static_cast<std::size_t>(
                      country_government_wage_level(country->second))),0,2*unit);
            return phaseb::add_checked(phaseb::mul_checked(base/unit,ppm),
                phaseb::mul_checked(base%unit,ppm)/unit);
        }
        return base;
    }

    // Accrued salaries are legal employer liabilities and employee receivables,
    // not fabricated cash. The existing C FinanceLedger holds all balances.
    // A real earned-wage contract can use the existing C deposit ledger
    // even if its live household did not start with a financial actor.
    // Register only that household and never seed a balance or bank posting.
    void phase_time_accrue_live_contract_wage(Id worker,const std::string& employer,
            const std::string& claim,int day,int days_in_month,std::int64_t today,
            std::string_view sector={}) {
        require_stage({5});
        if(!people_.has_slice(worker))return;
        const auto* job=people_.job(worker);
        if(!job||job->employer!=employer||job->count<=0||job->wage_per_month<=0||
           !actors_.contains(job->employer)||firm_bankrupt(job->employer))
            return;
        const auto& row=people_.slice(worker);
        const auto& demo=people_.demographic(row.key.demographic);
        const auto ruler=sovereignty_.find(demo.region);
        if(ruler==sovereignty_.end())return;
        const auto& country=ruler->second;
        const bool governed=has_government(country);
        if((governed&&!has_country_treasury(country))||
           (!governed&&(has_any_government()||!actors_.contains(country))))
            return;
        const auto& treasury=governed?country_treasury(country):country;
        const auto wallet="HH:"+std::to_string(row.key.household);
        const Money gross=vic25::daily_budget::increment(
            live_contract_monthly_payroll(worker),day,days_in_month);
        if(gross<=0||wallet==treasury||wallet==employer||
           (treasury==employer&&!governed))return;
        ensure(!claim.empty()&&today>=0&&!wage_arrears_.contains(claim),
               "invalid or duplicate wage debt");
        if(!actors_.contains(wallet)) {
            register_financial_actor(wallet);
            events_.push_back("opened-earned-wage-household-wallet:"+wallet);
        }
        accrue_contract_wage(claim,employer,wallet,treasury,
                            governed?country:"",gross,today,governed);
        // The worker may change region or occupation before a partial
        // payment. Preserve source evidence on the outstanding claim only.
        if(governed) {
            bool exempt=p1_region_incorporated(demo.region)==std::optional<bool>{false};
            if(exempt) {
                for(const auto& [id,member]:people_.slices()) {
                    (void)id;
                    if(member.key.household!=row.key.household||member.count<=0)continue;
                    const auto& home=people_.demographic(member.key.demographic).region;
                    if(!is_sovereign_region(home,country)||
                       p1_region_incorporated(home)!=std::optional<bool>{false}) {
                        exempt=false;
                        break;
                    }
                }
            }
            wage_sources_.emplace(claim,std::make_tuple(demo.region,std::string(sector),exempt));
        }
    }
    void phase_time_accrue_contract_wage(const std::string& claim_id,
                                          const std::string& employer,
                                          const std::string& worker,
                                          const std::string& treasury,
                                          const std::string& country,
                                          Money gross,std::int64_t today) {
        accrue_contract_wage(claim_id,employer,worker,treasury,country,gross,today,false);
    }
private:
    void accrue_contract_wage(const std::string& claim_id,const std::string& employer,
            const std::string& worker,const std::string& treasury,
            const std::string& country,Money gross,std::int64_t today,bool live_public) {
        require_stage({5});
        ensure(!claim_id.empty()&&today>=0&&gross>0&&
               actors_.contains(employer)&&actors_.contains(worker)&&
               actors_.contains(treasury)&&employer!=worker&&
               worker!=treasury&&(employer!=treasury||
                   (live_public&&has_country_treasury(country)&&country_treasury(country)==treasury))&&
               !bankrupt_firms_.contains(employer)&&
               !wage_arrears_.contains(claim_id),
               "invalid or duplicate wage debt");
        if(!country.empty()&&governments_.contains(country))
            ensure(country_treasury(country)==treasury,
                   "wage debt foreign treasury");
        const auto employer_payable=account(employer,"wage_payable");
        const auto worker_receivable=account(worker,"wage_receivable");
        if(!money_.has_account(employer_payable))
            money_.add_account(employer_payable,employer,AccountType::liability);
        if(!money_.has_account(worker_receivable))
            money_.add_account(worker_receivable,worker,AccountType::asset);
        money_.post({unique("wage-claim"),
            "earned wages become an employer debt",{
            {account(employer,"expense"),gross,0},
            {employer_payable,0,gross},
            {worker_receivable,gross,0},
            {account(worker,"revenue"),0,gross}}});
        wage_arrears_.emplace(claim_id,WageArrearsClaim{
            claim_id,employer,worker,treasury,country,gross,gross,today});
        events_.push_back("earned-daily-wages-owed");
    }
public:
    void phase_time_settle_wage_arrears(std::int64_t today=-1,
            const std::function<void(const WageArrearsClaim&,Money)>& observe_settlement={}) {
        require_stage({5});
        std::map<std::string,std::int32_t> country_enforcement;
        std::map<std::string,int> collection_by_country;
        std::optional<P1PopulationTotals> payroll_population;
        std::optional<std::map<std::string,std::string>> frontier_households;
        const auto same_day_exempt=[&](const WageArrearsClaim& claim) {
            // Only the current residence of a fresh wage is established here.
            // Existing arrears retain their original settlement path.
            if(today<0||claim.issued_day!=today||claim.country.empty()||
               !claim.worker.starts_with("HH:"))return false;
            if(!frontier_households) {
                const bool has_frontier=std::any_of(p1_incorporation_.begin(),
                    p1_incorporation_.end(),[](const auto& status){return !status.second;});
                frontier_households=has_frontier?household_tax_residence(false):
                    std::map<std::string,std::string>{};
            }
            const auto wallet=frontier_households->find(claim.worker);
            return wallet!=frontier_households->end()&&wallet->second==claim.country;
        };
        for(auto it=wage_arrears_.begin();it!=wage_arrears_.end();) {
            auto& claim=it->second;
            const auto source=wage_sources_.find(claim.id);
            const Money free=std::max<Money>(0,
                phase_d_cash_available(claim.employer));
            Money enforceable=free;
            // Fresh earned wages follow ordinary voluntary payroll. Only
            // genuinely overdue creditor recovery is legally constrained.
            if(today>=0&&today-claim.issued_day>=30&&
               !claim.country.empty()&&p1_constitutions_.contains(claim.country)) {
                const auto [entry,created]=country_enforcement.try_emplace(
                     claim.country);
                if(created)
                    entry->second=p1_judiciary_view(claim.country)
                                      .enforceable_contract_ppm;
                // The court rate limits recovery of this actually
                // collectible claim, not the employer's full cash balance.
                enforceable=p4_scaled(std::min(free,claim.outstanding),
                                      entry->second,1'000'000);
            }
            const Money paid=std::min(enforceable,claim.outstanding);
            if(paid<=0){++it;continue;}
            int tax=income_tax_ppm_;
            if(!claim.country.empty()&&governments_.contains(claim.country)) {
                const auto [collection,first]=collection_by_country.try_emplace(claim.country);
                if(first)collection->second=wage_collection_ppm(claim.country,&payroll_population);
                const bool known=source!=wage_sources_.end();
                const bool exempt=known?std::get<2>(source->second):same_day_exempt(claim);
                const std::string_view sector=known?std::string_view(std::get<1>(source->second)):
                                                    std::string_view{};
                tax=exempt?0:collectible_wage_tax_rate(claim.country,sector,
                    income_tax_ppm(claim.country),collection->second);
            }
            const auto tax_key=std::pair{claim.worker,claim.treasury};
            const auto prior=wage_tax_fraction_.find(tax_key);
            const Money fraction=(paid%wage_tax_denominator_)*tax+
                (prior==wage_tax_fraction_.end()?0:prior->second);
            // Split first to avoid overflowing paid * tax. Carry only
            // uncollected fractions, never a separate balance of money.
            const Money withholding=(paid/wage_tax_denominator_)*tax+
                fraction/wage_tax_denominator_;
            const Money net=paid-withholding;
            const bool public_wage=claim.employer==claim.treasury;
            std::vector<Posting> journal{
                {account(claim.employer,"wage_payable"),paid,0}};
            const Money cash_paid=public_wage?net:paid;
            if(cash_paid)journal.push_back({account(claim.employer,"cash"),0,cash_paid});
            journal.push_back({account(claim.worker,"wage_receivable"),0,paid});
            if(net)journal.push_back({account(claim.worker,"cash"),net,0});
            if(withholding) {
                journal.push_back({account(claim.worker,"expense"),withholding,0});
                if(public_wage) {
                    // Consolidate an intra-treasury withholding into its
                    // accrued payroll cost, not a fictitious tax receipt.
                    journal.push_back({account(claim.employer,"expense"),0,withholding});
                } else {
                    journal.push_back({account(claim.treasury,"cash"),withholding,0});
                    journal.push_back({account(claim.treasury,"revenue"),0,withholding});
                }
            }
            money_.post({unique("wage-claim-paid"),
                         "settlement of previously earned wages",journal});
            if(observe_settlement)observe_settlement(claim,net);
            const Money remainder=fraction%wage_tax_denominator_;
            if(remainder)wage_tax_fraction_.insert_or_assign(tax_key,remainder);
            else if(prior!=wage_tax_fraction_.end())wage_tax_fraction_.erase(prior);
            paid_staff_this_month_[claim.employer]=phaseb::add_checked(
                paid_staff_this_month_[claim.employer],paid);
            claim.outstanding-=paid;
            events_.push_back("earned-wage-arrears-paid");
            if(claim.outstanding==0) {
                wage_sources_.erase(claim.id);
                it=wage_arrears_.erase(it);
            }
            else ++it;
        }
    }
    // A firm is insolvent only after actual salary debt remains unpaid for at
    // least 30 real days. Its contracts end; assets, inventory and creditor
    // claims remain in C, rather than being erased or assigned fictional value.
    void phase_time_resolve_firm_insolvency(std::int64_t today) {
        require_stage({8});
        ensure(today>=0,"invalid insolvency day");
        for(const auto& [id,claim]:wage_arrears_) {
            (void)id;
            if(bankrupt_firms_.contains(claim.employer) ||
               claim.issued_day>today || today-claim.issued_day<30)
                continue;
            // A sovereign treasury is never liquidated under the private
            // company's thirty-day wage insolvency rule. Public defaults
            // require national debt and fiscal law, not factory liquidation.
            bool public_wallet=governments_.contains(claim.employer);
            for(const auto& [country,gov]:governments_) {
                (void)gov;
                if(has_country_treasury(country)&&
                   country_treasury(country)==claim.employer) {
                    public_wallet=true;
                    break;
                }
            }
            if(public_wallet)continue;
            if(outstanding_worker_wages(claim.employer)<=
               cash(claim.employer))continue;
            bankrupt_firms_[claim.employer]=today;
            std::vector<Id> layoffs;
            for(const auto& [slice,job]:people_.jobs())
                if(job.employer==claim.employer)layoffs.push_back(slice);
            for(Id slice:layoffs)
                people_.release(slice,people_.employed(slice));
            events_.push_back("firm-insolvency-creditor-claims-preserved");
        }
    }
    void lend(const std::string& borrower, Money amount) {
        require_stage({1});
        ensure(amount > 0 && actors_.contains(borrower) && !bank_insolvent_,
               "bank insolvent or borrower invalid");
        const Money prior=outstanding_loan(borrower);
        money_.post({unique("loan"), "bank loan creates matching deposit", {
            {"BANK:loan", amount, 0}, {"BANK:deposit", 0, amount},
            {account(borrower, "cash"), amount, 0}, {account(borrower, "debt"), 0, amount}}});
        bank_principal_by_borrower_[borrower]=phaseb::add_checked(prior,amount);
        events_.push_back("loan");
    }
    void forgive_defaulted_loan(const std::string& borrower, Money amount) {
        require_stage({8});
        ensure(actors_.contains(borrower)&&amount>0 &&
               outstanding_loan(borrower)>=amount &&
               money_.balance("BANK:loan")>=amount,
               "invalid defaulted loan debt forgiveness");
        const Money bank_prior=outstanding_loan(borrower);
        money_.post({unique("loan-loss"),"bank recognizes loss, borrower released from debt",{
            {"BANK:loan_loss",amount,0},{"BANK:loan",0,amount},
            {account(borrower,"debt"),amount,0},
            {account(borrower,"revenue"),0,amount}}});
        bank_principal_by_borrower_[borrower]=bank_prior-amount;
        total_bad_debt_=phaseb::add_checked(total_bad_debt_,amount);
        const Money loans=money_.balance("BANK:loan");
        const Money deposits=-money_.balance("BANK:deposit");
        const Money reserves=money_.balance("BANK:reserves");
        bank_insolvent_ = (loans+reserves < deposits);
        events_.push_back("defaulted-bank-asset-recognition");
    }
    [[nodiscard]] Money bank_losses() const { return total_bad_debt_; }
    [[nodiscard]] bool bank_insolvent() const { return bank_insolvent_; }
    [[nodiscard]] const std::map<std::string,People>&
            regional_food_grievances()const {
        return regional_food_grievance_;
    }
    [[nodiscard]] People food_grievance(const std::string& region) const {
        auto it=regional_food_grievance_.find(region);
        return it==regional_food_grievance_.end()?0:it->second;
    }
    void organize_from_food_grievance(Id slice,const std::string& group,People n) {
        require_stage({9});
        ensure(people_.has_slice(slice)&&n>0&&interest_groups_.contains(group),
               "invalid political issue association");
        const auto& d=people_.demographic(people_.slice(slice).key.demographic);
        const auto country=sovereignty_.find(d.region);
        if(country!=sovereignty_.end())
            ensure(p2_rule(country->second,country->second,
                   P2ClauseKind::political_association_allowed).value_or(1)!=0,
                   "P2 no legal political organization in this jurisdiction");
        ensure(n<=food_grievance(d.region)&&
               group_members(slice,group)+n<=people_.slice(slice).count,
               "political organization exceeds actual grievance or persons");
        membership_[{slice,group}]+=n;
        events_.push_back("material-shortage-political-organization");
    }
    [[nodiscard]] Money outstanding_loan(const std::string& borrower) const {
        ensure(actors_.contains(borrower),"unknown bank-debt obligor");
        auto bank=bank_principal_by_borrower_.find(borrower);
        if(bank!=bank_principal_by_borrower_.end())return bank->second;
        // Pre-upgrade snapshots lack per-obligor bank loan attribution.
        // Preserve the old behavior for historical stand-alone saves.
        const Money debt=money_.balance(account(borrower,"debt"));
        ensure(debt<=0&&debt>std::numeric_limits<Money>::min(),
               "invalid financial liability balance");
        return -debt;
    }
    void repay(const std::string& borrower, Money amount) {
        require_stage({8});
        if(phase_d_reservation_mode_)
            resources_.assert_cash_available(borrower,amount,cash(borrower));
        ensure(amount > 0 && actors_.contains(borrower) && cash(borrower) >= amount &&
               outstanding_loan(borrower)>=amount &&
               money_.balance("BANK:loan")>=amount,"invalid loan repayment");
        const Money old_principal=outstanding_loan(borrower);
        money_.post({unique("repay"), "loan principal retirement", {
            {account(borrower, "debt"), amount, 0}, {account(borrower, "cash"), 0, amount},
            {"BANK:deposit", amount, 0}, {"BANK:loan", 0, amount}}});
        bank_principal_by_borrower_[borrower]=old_principal-amount;
        events_.push_back("repay");
    }
    [[nodiscard]] Money hire_contract_monthly_wage(Id slice,Money wage)const {
        const auto& dem=people_.demographic(
            people_.slice(slice).key.demographic);
        const auto country=sovereignty_.find(dem.region);
        Money legal=0;
        if(country!=sovereignty_.end()) {
            legal=statutory_wage_floor(country->second);
            ensure(wage>=legal,
                   "P2 minimum wage law forbids underpaid new labor contracts");
        }
        // National citizenship laws change wages for lower-acceptance
        // workers. This adjusts only an actual new C employment contract;
        // it never manufactures or silently transfers payroll money.
        Money contracted=wage;
        if(country!=sovereignty_.end()) {
            if(const auto accepted=p2_acceptance_effect(
                    country->second,slice)) {
                ensure(accepted->wage_ppm>=0&&
                       accepted->wage_ppm<=1'500'000,
                       "P2 invalid discriminated wage multiplier");
                // The acceptance factor can adjust wages but cannot leave
                // an actual new contract below the effective statutory floor.
                contracted=std::max(legal,phaseb::mul_checked(
                    wage,accepted->wage_ppm)/1'000'000);
            }
        }
        return contracted;
    }
    void hire(Id slice, People count, const std::string& employer, Money wage) {
        require_stage({2});
        ensure(actors_.contains(employer)&&!firm_bankrupt(employer)&&
               people_.has_slice(slice),
               "unknown worker or insolvent employer");
        const Money contracted=hire_contract_monthly_wage(slice,wage);
        people_.hire(slice,count,employer,"worker",contracted,
                     phaseb::JobRequirements{});
        events_.push_back("hire");
    }
    void produce(const std::string& firm, const std::string& region,
                 const std::string& input, const std::string& output,
                 Quantity qty, People workers_required) {
        require_stage({4});
        ensure(qty > 0 && workers_required > 0 && workers_required <= employed_by(firm),
               "insufficient production labor");
        if(phase_d_reservation_mode_) {
            resources_.use_labor(firm,workers_required,employed_by(firm));
            resources_.assert_stage4_available({firm,region,input},qty,stock(firm,region,input));
        }
        ensure(stock(firm, region, input) >= qty, "missing production input");
        goods_.consume({firm, region, input}, qty);
        goods_.produce({firm, region, output}, qty);
        if(phase_d_reservation_mode_)
            resources_.record_stage4_output({firm,region,output},qty);
        tracked_goods_.insert(output);
        p1_observe_value_added("phase-c-production",region,
                               {{input,qty}},{{output,qty}});
        events_.push_back("production");
    }
    void trade(const std::string& seller, const std::string& buyer,
               const std::string& region, const std::string& good,
               Quantity qty, Money unit_price) {
        settle_market_trade(seller,buyer,region,good,qty,unit_price,nullptr,0);
    }
private:
    void settle_market_trade(const std::string& seller,const std::string& buyer,
            const std::string& region,const std::string& good,Quantity qty,
            Money unit_price,const std::string* tax_treasury,Money tax) {
        require_stage({3, 7});
        ensure(qty > 0 && unit_price > 0 && stock(seller, region, good) >= qty,
               "insufficient sale stock");
        const Money cost=positive_product(qty,unit_price);
        const Money gross=phaseb::add_checked(cost,tax);
        if(phase_d_reservation_mode_) {
            resources_.assert_goods_available({seller,region,good},qty,stock(seller,region,good));
            resources_.assert_cash_available(buyer,gross,cash(buyer));
        }
        ensure(cash(buyer)>=gross,"buyer cannot pay");
        goods_.transfer({seller,region,good},{buyer,region,good},qty);
        post_cash_payment(buyer,seller,cost,true,tax_treasury,tax);
        events_.push_back("trade");
    }
public:
    void consume(const std::string& owner, const std::string& region,
                 const std::string& good, Quantity qty) {
        require_stage({7, 10});
        if(phase_d_reservation_mode_)
            resources_.assert_goods_available({owner,region,good},qty,stock(owner,region,good));
        goods_.consume({owner, region, good}, qty);
        events_.push_back("consumption");
    }
    void ship(std::string id, std::string seller, std::string buyer,
              std::string origin, std::string destination, std::string good,
              Quantity quantity, std::int64_t travel_months, Quantity loss = 0) {
        require_stage({7});
        ensure(!id.empty() && !shipments_.contains(id) && quantity > 0 &&
               travel_months > 0 && loss >= 0 && loss <= quantity, "bad shipment");
        ensure(stock(seller, origin, good) >= quantity, "unfunded shipment stock");
        if(phase_d_reservation_mode_)
            resources_.assert_goods_available({seller,origin,good},quantity,stock(seller,origin,good));
        const auto key = InventoryKey{"TRANSIT:" + id, "in_transit", good};
        goods_.transfer({seller, origin, good}, key, quantity);
        shipments_.emplace(id, Shipment{id, std::move(seller), std::move(buyer),
                    std::move(origin), std::move(destination), std::move(good),
                    quantity, loss, month() + travel_months, false});
        events_.push_back("dispatch");
    }
    [[nodiscard]] const Shipment& phase_e_shipment(const std::string& id)const {
        return shipments_.at(id);
    }
    [[nodiscard]] bool conscription_enabled() const { return conscription_enabled_; }
    // Setup for scenarios that intentionally have no modeled government.
    // Their private wages still use the ordinary fallback settlement path.
    void seed_legacy_income_tax(int ppm) {
        ensure(stage_==-1&&commit_id_==0&&governments_.empty()&&
               ppm>=0&&ppm<=1'000'000,"invalid legacy income tax seed");
        income_tax_ppm_=ppm;
    }
    void seed_country_income_tax(const std::string& country,int ppm) {
        ensure(stage_==-1&&commit_id_==0&&has_country_treasury(country)&&
               !country_income_tax_.contains(country)&&!country_wage_tax_levels_.contains(country)&&
               ppm>=0&&ppm<=1'000'000,
               "invalid country income tax seed");
        country_income_tax_.emplace(country,ppm);
    }
    void seed_country_wage_tax_level(const std::string& country,WageTaxLevel level) {
        ensure(stage_==-1&&commit_id_==0&&has_country_treasury(country)&&
               !country_income_tax_.contains(country)&&!country_wage_tax_levels_.contains(country),
               "invalid country wage tax level seed");
        const auto law=p2_selected_law(country,"taxation");
        ensure(law&&canonical_wage_tax_ppm(*law,level).has_value(),
               "wage tax level requires a recognized active taxation law");
        country_wage_tax_levels_.emplace(country,level);
    }
    [[nodiscard]] std::optional<WageTaxLevel> country_wage_tax_level(
            const std::string& country)const {
        const auto it=country_wage_tax_levels_.find(country);
        if(it==country_wage_tax_levels_.end())return std::nullopt;
        return it->second;
    }
    void set_executive_wage_tax_level(const std::string& country,
            const std::string& proposer,WageTaxLevel level) {
        require_stage({9});
        ensure(has_country_treasury(country)&&country_tax_uses_direct_executive(country)&&
               executive_head(country)==proposer&&!pending_country_tax(country),
               "unauthorized or pending historical wage tax policy");
        const auto law=p2_selected_law(country,"taxation");
        const auto ppm=law?canonical_wage_tax_ppm(*law,level):std::nullopt;
        ensure(ppm&&national_income_tax_rate_permitted(country,*ppm),
               "wage tax level outside the active taxation law");
        ensure(country_wage_tax_level(country)!=level,
               "wage tax level already selected");
        country_income_tax_.erase(country);
        country_wage_tax_levels_.insert_or_assign(country,level);
        events_.push_back("executive-wage-tax-level:"+country);
    }
    [[nodiscard]] GovernmentWageLevel country_government_wage_level(
            const std::string& country) const {
        const auto it=country_government_wage_levels_.find(country);
        return it==country_government_wage_levels_.end()?GovernmentWageLevel::medium:it->second;
    }
    void set_executive_government_wage_level(const std::string& country,
            const std::string& proposer,GovernmentWageLevel level) {
        require_stage({9});
        ensure(has_country_treasury(country)&&country_tax_uses_direct_executive(country)&&
               executive_head(country)==proposer&&p1_has_office(country),
               "unauthorized government wage policy");
        ensure(static_cast<std::size_t>(level)<government_wage_level_names.size()&&
               country_government_wage_level(country)!=level,
               "invalid or unchanged government wage level");
        if(level==GovernmentWageLevel::medium)country_government_wage_levels_.erase(country);
        else country_government_wage_levels_.insert_or_assign(country,level);
        events_.push_back("executive-government-wage-level:"+country);
    }
    [[nodiscard]] int income_tax_ppm() const { return income_tax_ppm_; } // legacy only
    [[nodiscard]] int income_tax_ppm(const std::string& country)const {
        ensure(governments_.contains(country),"unknown tax jurisdiction");
        if(const auto found=country_income_tax_.find(country);
           found!=country_income_tax_.end())return found->second;
        // Use the Normal wage component of the active taxation law when an
        // older scenario has not supplied an explicit custom rate. This
        // does not enable the separate land, poll, dividend or goods taxes.
        // Source: Victoria 3 1.15.2, common/laws/01_taxation.txt.
        if(const auto law=p2_selected_law(country,"taxation"))
            if(const auto wage=canonical_wage_tax_ppm(*law,
                    country_wage_tax_level(country).value_or(WageTaxLevel::medium)))
                return *wage;
        return income_tax_ppm_;
    }
    void enact_conscription(bool enabled) {
        require_stage({9});
        ensure(governments_.empty(), "constitutional government requires authorized policy procedure");
        scheduled_conscription_[month() + 1] = enabled;
        events_.push_back("conscription-law-scheduled");
    }
    void enact_income_tax(int ppm) {
        require_stage({9});
        ensure(governments_.empty(), "constitutional government requires authorized policy procedure");
        ensure(ppm >= 0 && ppm <= 1'000'000, "invalid income tax ppm");
        scheduled_income_tax_[month() + 1] = ppm;
        events_.push_back("income-tax-law-scheduled");
    }
    void wages_under_law(const std::string& payer,const std::string& worker,
                         const std::string& treasury,Money gross,
                         const std::string& country="",
                         const std::string& source_industry="") {
        wages_under_law_impl(payer,worker,treasury,gross,country,source_industry,nullptr);
    }
private:
    friend class vic25::p0::DailyGame;
    void require_elected_support(const std::string& country,
            const std::vector<std::string>& supporting_parties,
            const char* dissolved_error) const {
        ensure(!p4_parliament_dissolved(country),dissolved_error);
        const auto& government=governments_.at(country);
        const auto& result=legislature_for(country);
        ensure(result.total_seats==government.chamber_seats &&
               coalition_seats(supporting_parties,result)>=government.quorum,
               "insufficient lawful national parliamentary confidence");
    }
    [[nodiscard]] bool p1_office_funded(const std::string& country,
                                        const std::string& operator_id) const;
    using P1OfficeInputs=std::pair<Quantity,Quantity>;
    static constexpr Quantity p1_office_days_denominator_=377'580; // lcm(28,29,30,31)
    [[nodiscard]] std::pair<P1OfficeInputs,P1OfficeInputs> p1_daily_office_inputs(
        const P1OfficeEvidence& office,int days_in_month) const;
    [[nodiscard]] bool p1_office_inputs_available(
        const std::string& id,const P1OfficeEvidence& office,
        Quantity paper,Quantity phones) const;
    [[nodiscard]] bool p1_operating_office(const std::string& id,
                                         const P1OfficeEvidence& office) const;
    [[nodiscard]] P1PopulationTotals p1_population_totals(
        const std::string* country=nullptr)const;
    [[nodiscard]] P1BureaucracyView p1_bureaucracy_with_population(
        const std::string& country,const P1PopulationTotals& population)const;
    [[nodiscard]] P1BureaucracyView p1_bureaucracy_for_batch(
        const std::string& country,std::optional<P1PopulationTotals>& population)const;

    [[nodiscard]] int wage_collection_ppm(const std::string& authority,
            std::optional<P1PopulationTotals>* population)const {
        const auto admin=population?p1_bureaucracy_for_batch(authority,*population):
                                      p1_bureaucracy(authority);
        return admin.capacity.complete?1'000'000-admin.tax_waste_ppm:1'000'000;
    }
    [[nodiscard]] int collectible_wage_tax_rate(const std::string& authority,
            std::string_view source_industry,int rate,int collected_ppm)const {
        // Sector-specific IG tax traits change a real taxable payroll
        // withholding, never create government receipts. Industry is
        // sourced from the actual Phase D recipe rather than product names.
        int effective_rate=rate;
        if(!authority.empty()&&governments_.contains(authority)&&
           !source_industry.empty()) {
            const auto key=[&]()->std::string {
                if(source_industry=="bg_manufacturing"||
                   source_industry=="MANU"||source_industry=="manufacturing")
                    return "building_group_bg_manufacturing_tax_mult";
                if(source_industry=="bg_agriculture"||
                   source_industry=="agriculture")
                    return "building_group_bg_agriculture_tax_mult";
                if(source_industry=="bg_ranching"||
                   source_industry=="ranching")
                    return "building_group_bg_ranching_tax_mult";
                if(source_industry=="bg_plantations"||
                   source_industry=="plantations")
                    return "building_group_bg_plantations_tax_mult";
                return "";
            }();
            if(!key.empty()) {
                const auto adjustment=phaseb::add_checked(
                    p2_modifier_ppm(authority,key),
                    p3_trait_modifier_ppm(authority,key));
                const auto multiplier=std::clamp<std::int64_t>(
                    1'000'000+adjustment,0,2'000'000);
                effective_rate=static_cast<int>(std::min<std::int64_t>(
                    1'000'000,phaseb::mul_checked(rate,multiplier)/1'000'000));
            }
        }
        return static_cast<int>(phaseb::mul_checked(effective_rate,collected_ppm)/1'000'000);
    }
    void wages_under_law_impl(const std::string& payer,const std::string& worker,
                              const std::string& treasury,Money gross,
                              const std::string& country,
                              const std::string& source_industry,
                              std::optional<P1PopulationTotals>* population) {
        require_stage({5});
        ensure(gross>0,"invalid gross wage");
        std::string authority=country;
        if(authority.empty()&&!governments_.empty()) {
            if(governments_.contains(treasury))authority=treasury;
            else if(governments_.size()==1)
                authority=governments_.begin()->first; // historical fixture
            else throw std::invalid_argument("ambiguous national tax authority");
        }
        const int rate=authority.empty()?income_tax_ppm_:
                        income_tax_ppm(authority);
        if(!authority.empty()) {
            auto bound=country_treasuries_.find(authority);
            if(bound!=country_treasuries_.end())
                ensure(bound->second==treasury,"foreign treasury withholding");
            else if(governments_.size()>1)
                ensure(treasury==authority,"national treasury binding required");
        }
        const auto admin=!authority.empty()&&governments_.contains(authority)?
            wage_collection_ppm(authority,population):1'000'000;
        const auto effective_rate=collectible_wage_tax_rate(authority,source_industry,rate,admin);
        const auto withholding=p4_scaled(gross,effective_rate,1'000'000);
        wages(payer,worker,treasury,gross,withholding);
    }
public:
    void enact_voting_age(int new_age) {
        require_stage({9});
        ensure(governments_.empty(), "constitutional government requires authorized policy procedure");
        ensure(new_age >= 0 && new_age <= 120, "invalid voting age");
        scheduled_voting_age_[month() + 1] = new_age;
        events_.push_back("law-adopted-next-month");
    }
    void hold_election(People registered, People invalid, People seats,
                       const std::map<std::string, People>& votes) {
        require_stage({9});
        ensure(p1_constitutions_.empty(),
               "P1 constitutional country requires national P4 election registry");
        ensure(!election_this_month_, "duplicate election this month");
        const People eligible = eligible_voters();
        ensure(registered >= 0 && registered <= eligible && invalid >= 0 &&
               seats > 0 && !votes.empty(), "invalid election");
        People total = 0;
        for (const auto& [name, n] : votes) {
            ensure(!name.empty() && n >= 0, "invalid party vote");
            total = phaseb::add_checked(total, n);
        }
        ensure(total > 0 && total <= registered - invalid, "ballots exceed registration");
        ElectionResult result;
        result.eligible = eligible;
        result.registered = registered;
        result.valid = total;
        result.invalid = invalid;
        result.cast = phaseb::add_checked(total, invalid);
        result.votes = votes;
        result.total_seats = seats;
        for (const auto& [name, n] : votes) { (void)n; result.seats[name] = 0; }
        // Exact integer quotients; no platform-specific float tie break.
        for (People i = 0; i < seats; ++i) {
            std::string chosen;
            for (const auto& [name, n] : votes) {
                if (chosen.empty()) { chosen = name; continue; }
                const int order = compare_nonnegative_ratios(
                    static_cast<std::uint64_t>(n),
                    static_cast<std::uint64_t>(result.seats[name] + 1),
                    static_cast<std::uint64_t>(votes.at(chosen)),
                    static_cast<std::uint64_t>(result.seats[chosen] + 1));
                if (order > 0 || (order == 0 && name < chosen)) chosen = name;
            }
            ++result.seats[chosen];
        }
        last_election_ = std::move(result);
        election_this_month_ = true;
        events_.push_back("election");
    }
    // Day-native E/C country elections use a separate record per country.
    // Valid ballots are backed by real eligible citizens in that sovereign
    // jurisdiction; a different country's legislature cannot authorize a
    // cabinet, treaty funding or tax decision.
    void hold_country_election(const std::string& country,
            People registered,People invalid,
            const std::map<std::string,People>& votes) {
        require_stage({9});
        const auto& g=governments_.at(country);
        ensure(!p1_constitutions_.contains(country)||
               p1_constitutions_.at(country).legislature!=P1LegislatureKind::none,
               "P1 state without legislature cannot hold party election");
        ensure(!country_election_months_.contains(country)||
               country_election_months_.at(country)!=month(),
               "duplicate national election in calendar month");
        People eligible=0;
        for(const auto& [id,row]:people_.slices()) {
            (void)id;
            const auto& demo=people_.demographic(row.key.demographic);
            const auto sovereign=sovereignty_.find(demo.region);
            if(sovereign==sovereignty_.end()||sovereign->second!=country||
               demo.citizenship!="citizen"||
               demo.service==phaseb::Service::active||
               demo.service==phaseb::Service::pow||
               demo.service==phaseb::Service::missing||
               (demo.sex==phaseb::Sex::female&&
                p2_rule(country,country,
                  P2ClauseKind::female_suffrage_allowed).value_or(1)==0)||
               !p2_citizenship_vote_allowed(country,id)||
               people_.age_months_slice(id)<
                   static_cast<std::int64_t>(p2_voting_age(country))*12)
                continue;
            eligible=phaseb::add_checked(eligible,row.count);
        }
        ensure(registered>0&&registered<=eligible&&
               invalid>=0&&invalid<=registered&&
               g.chamber_seats>0&&!votes.empty(),
               "national election has invalid eligible-voter scope");
        People valid=0;
        for(const auto& [party,n]:votes) {
            ensure(!party.empty()&&n>=0,"invalid national party ballot");
            valid=phaseb::add_checked(valid,n);
        }
        ensure(valid>0&&valid<=registered-invalid,
               "national ballots exceed real voter registration");
        ElectionResult result;
        result.eligible=eligible;
        result.registered=registered;
        result.cast=phaseb::add_checked(valid,invalid);
        result.valid=valid;
        result.invalid=invalid;
        result.total_seats=g.chamber_seats;
        result.votes=votes;
        for(const auto& [party,n]:votes){(void)n;result.seats.emplace(party,0);}
        // Integer D'Hondt allocation with portable exact-fraction ties.
        for(People i=0;i<result.total_seats;++i) {
            std::string chosen;
            for(const auto& [party,n]:votes) {
                if(chosen.empty()){chosen=party;continue;}
                const int order=compare_nonnegative_ratios(
                     static_cast<std::uint64_t>(n),
                     static_cast<std::uint64_t>(result.seats[party]+1),
                     static_cast<std::uint64_t>(votes.at(chosen)),
                     static_cast<std::uint64_t>(result.seats[chosen]+1));
                if(order>0||(order==0&&party<chosen))chosen=party;
            }
            ++result.seats[chosen];
        }
        country_elections_[country]=std::move(result);
        country_election_months_[country]=month();
        events_.push_back("national-election:"+country);
    }
    // Actual epidemic shock: death plus a non-overlapping illness allocation
    // through the same Phase B population source of truth. Applied in stage 10.
    void epidemic(Id source,People newly_ill,People deaths) {
        require_stage({10});
        ensure(people_.has_slice(source) && newly_ill>=0 && deaths>=0 &&
               newly_ill+deaths>0 &&
               newly_ill+deaths<=people_.slice(source).count,
               "epidemic exceeds actual exposed population");
        const auto& before=people_.slice(source);
        const auto current=people_.demographic(before.key.demographic);
        ensure(!people_.health(current.health).ill,"already sick cohort");
        // The source slice can have an existing job contract. Use the
        // explicitly uncontracted subset for this simple epidemic fixture.
        const People available=before.count-people_.employed(source);
        ensure(newly_ill+deaths<=available,"cannot silently terminate unknown labor allocations");
        if(deaths) people_.death(source,deaths,0,"epidemic");
        if(newly_ill){
            auto hp=people_.health(current.health);
            hp.ill=true;
            (void)people_.change_health(source,newly_ill,hp,phaseb::EventKind::illness,0);
        }
        events_.push_back("verified-epidemic-population-shock");
    }
    void mobilize(Id source, People n, const std::string& unit) {
        require_stage({10});
        ensure(units_.contains(unit) && n > 0 && people_.has_slice(source),
               "invalid mobilization");
        const auto s = people_.slice(source);
        const auto& demo=people_.demographic(s.key.demographic);
        const auto service=demo.service;
        const auto jurisdiction=sovereignty_.find(demo.region);
        bool permitted=conscription_enabled_;
        if(jurisdiction!=sovereignty_.end()) {
            permitted=p2_rule(jurisdiction->second,jurisdiction->second,
                P2ClauseKind::conscription_authorized)
                .value_or(conscription_enabled_?1:0)!=0;
        }
        ensure(permitted,"P2 military service law does not permit conscription");
        const auto deployment=army_deployments_.find(unit);
        const bool origin_restricted=jurisdiction!=sovereignty_.end()&&
            peasant_only_draft(jurisdiction->second);
        const bool command_restricted=deployment!=army_deployments_.end()&&
            (jurisdiction==sovereignty_.end()||
             deployment->second.country!=jurisdiction->second)&&
            peasant_only_draft(deployment->second.country);
        if(origin_restricted||command_restricted) {
            // A foreign (or unproven) cohort cannot bypass the known
            // command country's restrictive draft. Unbound legacy units
            // still use the real cohort's regional sovereign when known.
            ensure(deployment==army_deployments_.end()||
                   (jurisdiction!=sovereignty_.end()&&
                    deployment->second.country==jurisdiction->second),
                   "P2 peasant-only draft requires domestic jurisdiction");
            ensure(people_.economic(s.key.economic).profession=="peasant",
                   "P2 peasant-only draft requires actual peasant profession");
        }
        if(jurisdiction!=sovereignty_.end()) {
            const auto& country=jurisdiction->second;
            if(const auto model=p2_selected_law(country,"army_model")) {
                if(const auto rate=politics::catalogue().modifier(
                       *model,"state_conscription_rate_add");
                   rate&&rate->value_ppm>0&&!rate->boolean) {
                    const auto ppm=conscription_limit_ppm(country,rate->value_ppm);
                    ensure(n<=p4_scaled(s.count,ppm,1'000'000),
                           "P2 army conscription exceeds actual legal POP quota");
                }
            }
        }
        ensure(service == phaseb::Service::civilian || service == phaseb::Service::reserve,
               "not mobilizable");
        ensure(n <= s.count - assigned(source), "overallocated recruit");
        const People hired = people_.employed(source);
        const People to_release = std::min(hired, n);
        if (to_release) people_.release(source, to_release);
        const Id active = people_.set_service(source, n, phaseb::Service::active, 0);
        ensure(assigned(active) + n <= people_.slice(active).count, "duplicate military assignment");
        units_[unit][active] = phaseb::add_checked(units_[unit][active], n);
        events_.push_back("mobilization");
    }
    // Physical POP/stock casualty writer for both daily engagements and
    // old regression fixtures; never a second monthly battle resolver.
    void battle(const std::string& unit, Id source, const std::string& region,
                CombatLoss loss) {
        require_stage({10});
        ensure(units_.contains(unit) && people_.has_slice(source) &&
               units_.at(unit).contains(source) &&
               units_.at(unit).at(source) == people_.slice(source).count,
               "battle requires exclusively assigned active slice");
        const auto count = people_.slice(source).count;
        const People casualties = phaseb::add_checked(
            phaseb::add_checked(loss.killed, loss.acute),
            phaseb::add_checked(loss.long_term, phaseb::add_checked(loss.pow, loss.missing)));
        ensure(casualties >= 0 && casualties <= count && loss.ammunition >= 0 &&
               stock(unit, region, "ammunition") >= loss.ammunition,
               "combat exceeds people or ammunition");
        if(loss.ammunition && phase_d_reservation_mode_)
            resources_.assert_goods_available({unit,region,"ammunition"},loss.ammunition,
                                              stock(unit,region,"ammunition"));
        if (loss.ammunition) goods_.consume({unit, region, "ammunition"}, loss.ammunition);
        if(const auto policy=peacetime_military_programs_.find(unit);
           policy!=peacetime_military_programs_.end()&&loss.ammunition>0) {
            auto& status=peacetime_military_states_[unit];
            const Quantity issued=assigned_equipment(
                unit,region,policy->second.equipment_good);
            status.worn_equipment=std::min(issued,phaseb::add_checked(
                status.worn_equipment,loss.ammunition/10));
        }
        const auto before = people_.events().size();
        people_.battle_losses(source, loss.killed, loss.acute, loss.long_term,
                              loss.pow, loss.missing);
        units_[unit].erase(source);
        if (people_.has_slice(source)) units_[unit][source] = people_.slice(source).count;
        const auto& log = people_.events();
        for (std::size_t i = before; i < log.size(); ++i) {
            const auto& e = log[i];
            if (e.from != source || e.to == 0 || e.to == source) continue;
            const auto service = people_.demographic(people_.slice(e.to).key.demographic).service;
            if (service == phaseb::Service::active)
                units_[unit][e.to] = phaseb::add_checked(units_[unit][e.to], e.count);
        }
        events_.push_back("battle");
    }
    // Phase E single-authority adapter: sovereignty lives only in Phase C.
    // Called by the spatial staged month during stage 0; Phase E never stores
    // an independent writable country-per-province copy.
    void phase_e_transfer_sovereignty(const std::string& region,
                                      const std::string& sovereign) {
        require_stage({0});
        ensure(sovereignty_.contains(region) && !sovereign.empty(),
               "phase E invalid territory or sovereign");
        require_typed(typed_id(EntityKind::region,region), EntityKind::region);
        if(sovereignty_.at(region)!=sovereign)
            p1_incorporation_.erase(region); // sovereignty change requires reintegration
        sovereignty_[region]=sovereign;
        events_.push_back("phase-e-sovereignty-transfer");
    }

    // Called only during Phase E stage-0 atomic territorial independence.
    // Country / government identity is distinct from province ownership,
    // and does not create money, POPs, state debt or company titles.
    void phase_e_found_government(const std::string& country,
                                  const std::string& head,
                                  const std::string& prime,
                                  People seats,People quorum) {
        require_stage({0});
        ensure(!country.empty()&&!head.empty()&&!prime.empty()&&
               seats>0&&quorum>0&&quorum<=seats&&
               !governments_.contains(country),"phase E invalid new country");
        bool has_sovereignty=false;
        for(const auto& [region,sovereign]:sovereignty_) {
            (void)region;
            if(sovereign==country) {has_sovereignty=true;break;}
        }
        ensure(has_sovereignty,"phase E government requires actual new territory");
        governments_.emplace(country,GovernmentState{
            country,head,prime,seats,quorum,1
        });
        events_.push_back("phase-e-country-government-founded");
    }

    void occupy(const std::string& region, const std::string& occupier) {
        require_stage({10});
        ensure(sovereignty_.contains(region) && !occupier.empty(), "invalid occupation");
        require_typed(typed_id(EntityKind::region,region),EntityKind::region);
        military_control_[region] = occupier;
        events_.push_back("military-control");
    }

    // Actual dated POP events enter the sole Phase B population ledger.
    // Birth month remains the legacy cohort classification until the daily
    // birth-date cohort contract is upgraded; event day is journaled outside.
    void phase_time_birth(Id mother, People babies) {
        require_stage({10});
        ensure(babies>0&&people_.has_slice(mother),"TIME_POP_INVALID_MOTHER");
        const auto& source=people_.slice(mother);
        const auto demographic=people_.demographic(source.key.demographic);
        const auto age=people_.age_months_slice(mother);
        ensure(demographic.sex==phaseb::Sex::female &&
               age>=18*12 && age<45*12 &&
               demographic.service==phaseb::Service::civilian,
               "TIME_POP_INELIGIBLE_MOTHER");
        auto economic=people_.economic(source.key.economic);
        economic.profession="not_assigned";
        economic.livelihood="inactive";
        economic.labor_class="ineligible";
        economic.education=people_.default_education();
        const auto baby_economic=people_.economic_profile(economic);
        const People girls=babies/2;
        if(girls)
            people_.birth(source.key.household,demographic,baby_economic,
                          phaseb::Sex::female,girls);
        if(babies-girls)
            people_.birth(source.key.household,demographic,baby_economic,
                          phaseb::Sex::male,babies-girls);
        events_.push_back("daily-pop-real-birth");
    }
    void phase_time_death(Id source, People count, People employed_affected=0) {
        require_stage({10});
        ensure(count>0&&employed_affected>=0&&people_.has_slice(source),
               "TIME_POP_INVALID_DEATH");
        const auto& row=people_.slice(source);
        const auto service=people_.demographic(row.key.demographic).service;
        ensure(service!=phaseb::Service::active &&
               service!=phaseb::Service::pow,
               "TIME_POP_ARMY_CASUALTY_REQUIRES_MILITARY_EVENT");
        people_.death(source,count,employed_affected,"daily-natural-event");
        events_.push_back("daily-pop-real-death");
    }
    void phase_time_dispatch(const std::string& id,const std::string& sender,
                             const std::string& origin,const std::string& good,
                             Quantity count) {
        require_stage({7});
        ensure(!id.empty()&&!sender.empty()&&!origin.empty()&&!good.empty()&&
               count>0&&stock(sender,origin,good)>=count,
               "TIME_LOGISTICS_UNFUNDED_DISPATCH");
        if(phase_d_reservation_mode_)
            resources_.assert_goods_available({sender,origin,good},count,
                                               stock(sender,origin,good));
        goods_.transfer({sender,origin,good},
                        {"TRANSIT:DAY:"+id,"in_transit",good},count);
        events_.push_back("daily-physical-cargo-dispatched");
    }
    void phase_time_arrive(const std::string& id,const std::string& recipient,
                           const std::string& destination,
                           const std::string& good,Quantity quantity,
                           Quantity loss) {
        require_stage({0});
        ensure(!id.empty()&&!recipient.empty()&&!destination.empty()&&
               !good.empty()&&quantity>0&&loss>=0&&loss<=quantity&&
               stock("TRANSIT:DAY:"+id,"in_transit",good)==quantity,
               "TIME_LOGISTICS_INVALID_ARRIVAL");
        if(loss)goods_.consume({"TRANSIT:DAY:"+id,"in_transit",good},loss);
        if(quantity>loss)
            goods_.transfer({"TRANSIT:DAY:"+id,"in_transit",good},
                            {recipient,destination,good},quantity-loss);
        events_.push_back("daily-physical-cargo-arrived");
    }
    void phase_d_daily_finish_resources() {
        require_stage({11});
        resources_.clear_month();
        phase_d_reservation_mode_=false;
    }
    void phase_time_set_calendar_day(int day_of_month) {
        require_stage({0});
        ensure(day_of_month>=1&&day_of_month<=31,
               "invalid native day for POP birth/eligibility");
        const auto previous_month_final_day=
            people_.committed_previous_month_final_day();
        people_.set_native_calendar_day(day_of_month);
        phaseb::Engine::apply_known_birthday_labor(
            people_,demographic_rules_.labor,previous_month_final_day);
    }
    [[nodiscard]] bool phase_time_known_birthday_labor_due(int day_of_month)const {
        return phaseb::Engine::known_birthday_labor_due(
            people_,demographic_rules_.labor,day_of_month);
    }
    // Calendar day executes in the caller's one-day staging transaction.
    // This is the only routine that applies autonomous POP risk on a date.
    [[nodiscard]] bool daily_auto_demography_enabled() const {
        return demography_enabled_;
    }
    void phase_time_auto_demography(int day,int days_in_month) {
        require_stage({10});
        if(!demography_enabled_)return;
        const auto before=people_.events().size();
        // Attraction consumes exact national legal sources in the receiving
        // country. Do not accept generic custom/local overlays by source ID.
        const auto active_attraction_amendment=[&](
                const std::string& country,const char* id,const char* group,
                const char* key)->std::int64_t {
            if(!p2_active_amendments_.contains(id))return 0;
            const auto& amendment=p2_amendments_.at(id);
            const auto& parent=p2_laws_.at(amendment.law_id);
            if(parent.country!=country||parent.tier==P2NormTier::local_ordinance||
               (!parent.scope.empty()&&parent.scope!="national")||
               politics::bare_group(parent.domain)!=group||
               !politics::catalogue().has(group,parent.base_choice)||
               !p2_is_active_base(amendment.law_id))return 0;
            const auto* source=p2_catalog_amendment(id);
            if(!source||!p2_catalog_amendment_applies(
                    *source,politics::bare_law(parent.base_choice))||
               (!source->possible_country_tags.empty()&&
                !p2_catalog_list_contains(source->possible_country_tags,country)))return 0;
            return static_cast<std::int64_t>(std::llround(
                p2_catalog_raw_modifier(id,key)*1'000'000.0));
        };
        constexpr auto flat_migration_key="state_migration_pull_mult";
        constexpr auto unincorporated_migration_key=
            "state_migration_pull_unincorporated_mult";
        const auto unincorporated_attraction=[&](const std::string& country) {
            std::int64_t colonization=0;
            if(const auto choice=p2_selected_law(country,"colonization");
               choice=="frontier_colonization"||choice=="colonial_resettlement")
                colonization=static_cast<std::int64_t>(std::llround(
                    p2_catalog_raw_modifier(p2_catalog_canonical_choice(*choice),
                        unincorporated_migration_key)*1'000'000.0));
            colonization=phaseb::add_checked(colonization,institutional_effect_ppm(
                country,P1InstitutionKind::colonies,unincorporated_migration_key));
            return phaseb::add_checked(colonization,active_attraction_amendment(
                country,"amendment_homestead_acts","land_reform",
                unincorporated_migration_key));
        };
        // Preserve the single Phase B POP registry. Country-scoped legal
        // modifiers and activated interest-group traits are applied as
        // *rates*, not as extra births, students, jobs or migrants.
        // Phase B stores exact occupation IDs. Bind the catalog's plural
        // modifier keys to the singular IDs, not a generic worker category.
        constexpr std::array profession_mortality{
            std::pair{"laborer","state_laborers_mortality_mult"},
            std::pair{"machinist","state_machinists_mortality_mult"},
            std::pair{"farmer","state_farmers_mortality_mult"},
            std::pair{"peasant","state_peasants_mortality_mult"}};
        struct PoliticalRates {
            std::int64_t birth{},school{},migration{},mortality{};
            std::int64_t healthcare{},school_institution{},unincorporated_migration{};
            std::int64_t peasant_school{};
            std::array<std::int64_t,profession_mortality.size()> occupation_mortality{};
            bool schools_allowed{true};
        };
        // In the absence of a separate national investment ledger, derive
        // one real funded and staffed level per country and institution
        // type. Multiple sites are evidence of one level, not additive.
        using InstitutionKey=std::pair<std::string,P1InstitutionKind>;
        std::map<InstitutionKey,int> institution_levels;
        for(const auto& [id,link]:p1_institutions_) {
            if(has_cabinet(link.country))continue;
            if(link.kind!=P1InstitutionKind::healthcare&&
               link.kind!=P1InstitutionKind::education)continue;
            const auto& service=public_institutions_.at(id);
            const auto sovereign=sovereignty_.find(service.region);
            const auto incorporated=p1_incorporation_.find(service.region);
            if(sovereign==sovereignty_.end()||sovereign->second!=link.country||
               incorporated==p1_incorporation_.end()||!incorporated->second)
                continue;
            // The generic capacity view counts all of the operator's
            // workers. A service must have actual non-striking local staff
            // before it can evidence a functioning national institution.
            const auto& jobs=people_.jobs();
            const bool local_staff=std::any_of(jobs.begin(),jobs.end(),
                [&](const auto& entry) {
                    const auto& [slice,job]=entry;
                    return job.employer==service.operator_id&&
                        people_.demographic(people_.slice(slice).key.demographic)
                            .region==service.region&&
                        job.count>currently_striking(slice);
                });
            if(!local_staff)continue;
            const auto active=p1_institution_capacity(id);
            if(active.usable_slots>0) {
                auto& level=institution_levels[{link.country,link.kind}];
                level=std::max(level,static_cast<int>(active.level));
            }
        }
        const auto institutional_ppm=[&](const std::string& country,
                P1InstitutionKind kind,const std::optional<std::string>& law,
                const char* key)->std::int64_t {
            if(!law)return 0;
            if(has_cabinet(country))return 0; // computed per region below
            const auto level=institution_levels.find({country,kind});
            if(level==institution_levels.end())return 0;
            const auto canonical=p2_catalog_canonical_choice(*law);
            // Direct laws and amendments are in the ordinary active rates.
            // Only the incremental per-level source value belongs here.
            const auto delta=p2_catalog_raw_modifier(canonical,key,level->second)-
                             p2_catalog_raw_modifier(canonical,key,0);
            return static_cast<std::int64_t>(std::llround(delta*1'000'000.0));
        };
        constexpr const char* mortality_key="state_mortality_mult";
        constexpr const char* school_key="state_education_access_add";
        // The profession-specific rows are flat national base-law effects.
        // They do not depend on projected school facilities or incorporation.
        std::map<std::string,std::int64_t> peasant_school_ppm;
        for(const auto& [slot,id]:p2_active_base_) {
            (void)slot;
            const auto& law=p2_laws_.at(id);
            if(law.tier==P2NormTier::local_ordinance||
               (!law.scope.empty()&&law.scope!="national")||
               !politics::catalogue().has(law.domain,law.base_choice))continue;
            const auto value=p2_catalog_raw_modifier(
                p2_catalog_canonical_choice(law.base_choice),
                "state_peasants_education_access_add");
            if(value==0)continue;
            auto& total=peasant_school_ppm[law.country];
            total=phaseb::add_checked(total,static_cast<std::int64_t>(
                std::llround(value*1'000'000.0)));
        }
        std::map<std::string,PoliticalRates> rates;
        if(!p3_groups_.empty()||!p2_active_base_.empty()||
           !p1_active_mandates_.empty())
            for(const auto& [country,government]:governments_) {
                (void)government;
                const auto effect=[&](const std::string& key) {
                    std::int64_t statutory=0;
                    if(key=="state_birth_rate_mult") {
                        // The authored birth rows are direct national rights
                        // choices. A custom law using the same choice text
                        // is not part of the recognized rights group.
                        if(const auto rights=p2_selected_law(country,"rights_of_women"))
                            statutory=static_cast<std::int64_t>(std::llround(
                                p2_catalog_raw_modifier(
                                    p2_catalog_canonical_choice(*rights),key)*1'000'000.0));
                    } else statutory=p2_modifier_ppm(country,key);
                    return phaseb::add_checked(
                        statutory,p3_trait_modifier_ppm(country,key));
                };
                const auto education=p2_selected_law(
                    country,"education_system");
                const auto healthcare=institutional_ppm(
                    country,P1InstitutionKind::healthcare,
                    p2_selected_law(country,"health_system"),mortality_key);
                const auto school_institution=institutional_ppm(
                    country,P1InstitutionKind::education,education,school_key);
                std::array<std::int64_t,profession_mortality.size()> occupation_mortality{};
                const auto child_law=p2_selected_law(country,"childrens_rights");
                if(child_law=="child_labor_allowed"||child_law=="restricted_child_labor") {
                    const auto canonical=p2_catalog_canonical_choice(*child_law);
                    for(std::size_t i=0;i<profession_mortality.size();++i)
                        occupation_mortality[i]=static_cast<std::int64_t>(std::llround(
                            p2_catalog_raw_modifier(canonical,profession_mortality[i].second)*
                            1'000'000.0));
                }
                rates.emplace(country,PoliticalRates{
                    effect("state_birth_rate_mult"),
                    effect(school_key),
                    phaseb::add_checked(
                        active_attraction_amendment(country,
                            "amendment_nativist_labour_market","migration",flat_migration_key),
                        p3_trait_modifier_ppm(country,flat_migration_key)),
                    p2_flat_national_mortality_ppm(country),healthcare,school_institution,
                    unincorporated_attraction(country),
                    peasant_school_ppm.contains(country)?peasant_school_ppm.at(country):0,
                    occupation_mortality,
                    education!=std::optional<std::string>("no_schools")});
            }
        const auto apply_rate_factor=[](People base,std::int64_t factor)->People {
            const auto scaled=std::clamp<std::int64_t>(
                1'000'000+factor,0,2'000'000);
            const auto adjusted=phaseb::mul_checked(
                static_cast<std::int64_t>(base),scaled)/1'000'000;
            return static_cast<People>(
                std::clamp<std::int64_t>(adjusted,0,1'000'000));
        };
        // Snapshot reach before demography mutates any cohort. Never borrow
        // vacant school or clinic slots across a state boundary.
        std::map<std::string,std::pair<std::int64_t,std::int64_t>> local_services;
        std::map<InstitutionKey,std::map<std::string,People>> supplied;
        for(const auto& [id,link]:p1_institutions_) {
            if(!has_cabinet(link.country)||(link.kind!=P1InstitutionKind::education&&
                link.kind!=P1InstitutionKind::healthcare))continue;
            auto& n=supplied[{link.country,link.kind}][public_institutions_.at(id).region];
            n=phaseb::add_checked(n,p1_institution_capacity(id).usable_slots);
        }
        for(const auto& [owner,regions]:supplied) {
            const auto& [country,kind]=owner;
            const auto targets=service_population(country,kind);
            const bool school=kind==P1InstitutionKind::education;
            for(const auto& [area,n]:regions) {
                if(!n||!targets.contains(area)||!targets.at(area))continue;
                const auto eligible=targets.at(area);
                auto& effects=local_services[area];
                (school?effects.first:effects.second)=service_effect(country,*service_portfolio(kind),
                    school?school_key:mortality_key,static_cast<int>(
                        p4_scaled(1'000'000,std::min(n,eligible),eligible)));
            }
        }
        phaseb::Engine::RateAdjustment adjustment;
        if(!rates.empty()||(demographic_rules_.migration_ppm>0&&
                            !demographic_rules_.destination_by_region.empty()))
            adjustment=[&,day,days_in_month](
                const phaseb::World& population,Id id,
                const char* kind,People base)->People {
            const std::string_view metric(kind);
            if((rates.empty()&&metric!="migration")||!population.has_slice(id))return base;
            const auto& dem=population.demographic(
                population.slice(id).key.demographic);
            if(metric=="migration") {
                // The legal route is binding independently of optional political
                // rate rows, including when only the receiving government exists.
                const auto dest=demographic_rules_.destination_by_region.find(
                    dem.region);
                if(dest==demographic_rules_.destination_by_region.end()||
                   !p2_migration_permitted(id,dest->second))return 0;
                const auto next=sovereignty_.find(dest->second);
                if(next==sovereignty_.end())return base;
                const auto target=rates.find(next->second);
                if(target==rates.end())return base;
                auto factor=target->second.migration;
                // Apply only the receiving country's flat effects to a
                // destination verified as unincorporated.
                if(!p1_region_incorporated(dest->second).value_or(true))
                    factor=phaseb::add_checked(factor,
                        target->second.unincorporated_migration);
                return apply_rate_factor(base,factor);
            }
            const auto juris=sovereignty_.find(dem.region);
            if(juris==sovereignty_.end())return base;
            const auto found=rates.find(juris->second);
            if(found==rates.end())return base;
            const auto& policy=found->second;
            const auto local=local_services.find(dem.region);
            if(metric=="school") {
                if(!policy.schools_allowed)return 0;
                auto access=phaseb::add_checked(policy.school,
                    p1_local_decree_ppm(juris->second,dem.region,school_key));
                if(policy.peasant_school!=0 &&
                   population.economic(population.slice(id).key.economic).profession=="peasant")
                    access=phaseb::add_checked(access,policy.peasant_school);
                const auto incorporated=p1_incorporation_.find(dem.region);
                if(incorporated!=p1_incorporation_.end()&&incorporated->second)
                    access=phaseb::add_checked(access,local==local_services.end()?
                        policy.school_institution:local->second.first);
                const auto absolute=std::clamp<std::int64_t>(
                    access,-1'000'000,1'000'000);
                const auto daily=vic25::daily_budget::increment(
                    std::abs(absolute),day,days_in_month);
                return static_cast<People>(
                    std::clamp<std::int64_t>(
                        static_cast<std::int64_t>(base)+
                        (absolute<0?-daily:daily),0,1'000'000));
            }
            std::int64_t factor=0;
            if(metric=="fertility")factor=policy.birth;
            else if(metric=="mortality") {
                factor=policy.mortality;
                const auto& profession=population.economic(
                    population.slice(id).key.economic).profession;
                for(std::size_t i=0;i<profession_mortality.size();++i)
                    if(profession==profession_mortality[i].first) {
                        factor=phaseb::add_checked(factor,policy.occupation_mortality[i]);
                        break;
                    }
                const auto incorporated=p1_incorporation_.find(dem.region);
                if(incorporated!=p1_incorporation_.end()&&incorporated->second)
                    factor=phaseb::add_checked(factor,local==local_services.end()?
                        policy.healthcare:local->second.second);
            } else return base;
            return apply_rate_factor(base,factor);
        };
        (void)phaseb::Engine{demographic_rules_}.advance_day(
            people_,day,days_in_month,std::move(adjustment));
        sync_service_transitions(before);
        events_.push_back("daily-auto-demography");
    }
    // Apply monthly policy expirations, inventories, tax/strike/clinic
    // availability on the true first DAY, not at the last day of that
    // month. The ordinary legacy month engine remains unchanged.
    void phase_time_begin_calendar_month() {
        require_stage({0});
        open_month(false);
    }
    void phase_time_apply_calendar_month_tax_orders() {
        require_stage({0});
        apply_calendar_month_tax_orders();
    }

    // Daily real-ledger transaction, deliberately separate from legacy
    // monthly settlement. No open_month(), no autonomous market clearing,
    // no monthly POP mortality/aging/production, and no finish_month().
    // Call only whitelisted stage-valid C commands from the day coordinator.
    AdvanceReport advance_daily(const Plan& plan,
                                bool final_calendar_day=false) {
        IntegratedWorld staged = *this;
        const auto opening_month = month();
        for (int n=0; n<12; ++n) {
            staged.stage_=n;
            for (const auto& command:plan[static_cast<std::size_t>(n)])
                command(staged);
            if(n==8)staged.phase_time_accrue_and_settle_interest();
            if(n==10)staged.phase_time_enforce_abolition();
            if(n==10&&final_calendar_day) {
                // Update month-based age classification after today's real
                // population events; never rerun month-sized risk rates.
                staged.strike_active_.clear();
                staged.people_.finish_native_calendar_month();
                staged.people_.release_ineligible();
            }
            if(n==10&&!staged.cabinets_.empty())staged.reconcile_cabinet_residents();
            if(n==10&&(!staged.p3_groups_.empty()||
                       !staged.p3_attitudes_.empty()||
                       !staged.p3_movements_.empty()||
                       !staged.p5_scheduled_daily_strikes_.empty()||
                       !staged.p5_active_daily_strikes_.empty()))
                staged.p3_reconcile_population();
            if(n==11&&final_calendar_day) {
                staged.election_this_month_=false;
            }
            // Real daily events already enforce local preconditions. One
            // full invariant pass at Stage 11 is sufficient for the single
            // atomic day commit; avoid scanning every POP/financial account
            // twelve times per calendar day.
            if(n==11)staged.validate();
        }
        staged.investment_credit_draws_today_.clear();
        staged.stage_=-1;
        ensure(staged.month()==opening_month+(final_calendar_day?1:0),
               "TIME_ERR_NATIVE_CALENDAR_ROLLOVER");
        ensure(staged.commit_id_<std::numeric_limits<std::uint64_t>::max(),
               "daily commit id exhausted");
        ++staged.commit_id_;
        *this=std::move(staged);
        return {opening_month,month(),people_.population(),commit_id_};
    }

    // Promote a canonical Phase B population registry in memory without
    // synthesizing extra people, money, employers or economic assets.
    static IntegratedWorld from_legacy_phase_b(phaseb::World pop) {
        IntegratedWorld result(pop.month());
        result.people_=std::move(pop);
        result.validate();
        return result;
    }

    AdvanceReport advance(const Plan& plan = {}) {
        IntegratedWorld stage = *this;
        const auto start = month();
        stage.election_this_month_ = false;
        for (int n = 0; n != 12; ++n) {
            stage.stage_ = n;
            if (n == 0) stage.open_month();
            if (n == 9) stage.collect_market_grievances();
            for (const auto& callback : plan[static_cast<std::size_t>(n)]) callback(stage);
            if (n == 10) {
                stage.phase_time_enforce_abolition();
                // Strikes reserve actual working time only for this month's
                // production; they must not outlive a later death or split.
                stage.strike_active_.clear();
                const std::size_t before = stage.people_.events().size();
                if (stage.demography_enabled_) {
                    phaseb::Engine engine{stage.demographic_rules_};
                    (void)engine.advance(stage.people_);
                    stage.sync_service_transitions(before);
                } else {
                    stage.people_.finish_month();
                    // End-of-month aging must invalidate contracts before
                    // the stage-11 commit even when endogenous demography is off.
                    stage.people_.release_ineligible();
                }
            }
            if (n == 11) {
                stage.reprice_markets();
            }
            if(n==10&&!stage.cabinets_.empty())stage.reconcile_cabinet_residents();
            if(n==10&&(!stage.p3_groups_.empty()||
                       !stage.p3_attitudes_.empty()||
                       !stage.p3_movements_.empty()||
                       !stage.p5_scheduled_daily_strikes_.empty()||
                       !stage.p5_active_daily_strikes_.empty()))
                stage.p3_reconcile_population();
            stage.validate();
            if (n == 11) {
                stage.resources_.clear_month();
                stage.phase_d_reservation_mode_=false;
            }
        }
        stage.investment_credit_draws_today_.clear();
        stage.stage_ = -1;
        ++stage.commit_id_;
        *this = std::move(stage);
        return {start, month(), people_.population(), commit_id_};
    }
    void validate() const {
        ensure(previous_daily_unmet_.empty()?last_positive_daily_unmet_day_==-1:
                   last_positive_daily_unmet_day_>=0,"invalid daily market observation date");
        for(const auto& [key,units]:previous_daily_unmet_)
            ensure(units>0&&markets_.contains(key),"invalid daily market observation");
        ensure(people_.validate(), "invalid population registry");
        if(aggregate_) {
            ensure(has_country_treasury("A")&&markets_.empty()&&facilities_.empty()&&
                   !demography_enabled_&&sovereign_bonds_.empty(),"mixed economic authorities");
            aggregate_->validate(people_,cash("SECTOR"));
            const auto liability=account(country_treasury("A"),"national_debt");
            const auto asset=account("SECTOR","national_credit");
            ensure((money_.has_account(liability)?money_.balance(liability):0)==-aggregate_->debt()&&
                   (money_.has_account(asset)?money_.balance(asset):0)==aggregate_->debt(),
                   "aggregate sovereign credit drift");
        }
        for(const auto& [key,id]:typed_entities_) {
            ensure(id.kind==key.first && id.id!=0 &&
                   typed_active_ids_.contains(id.id) &&
                   typed_active_ids_.at(id.id)==id.kind,"typed entity identity mismatch");
        }
        for(const auto& [old,newid]:typed_successor_)
            ensure(retired_typed_ids_.contains(old)&&typed_active_ids_.contains(newid) &&
                   !retired_typed_ids_.contains(newid),"invalid lineage/retirement");

        for (const auto& [anchor, slice]:person_anchors_) {
            if(retired_candidates_.contains(anchor))continue;
            ensure(people_.has_slice(slice) && anchor_counts_.at(slice)<=people_.slice(slice).count,
                   "orphaned or duplicate voter identity");
        }
        for (const auto& [key, n]:membership_) {
            ensure(interest_groups_.contains(key.second) && people_.has_slice(key.first) &&
                   n>=0 && n<=people_.slice(key.first).count,"unbacked interest-group membership");
        }
        for(const auto& [slice,attitude]:p3_attitudes_) {
            ensure(people_.has_slice(slice)&&attitude.slice==slice&&
                   attitude.radical_ppm>=0&&attitude.radical_ppm<=1'000'000&&
                   attitude.loyal_ppm>=0&&attitude.loyal_ppm<=1'000'000&&
                   attitude.radical_ppm+attitude.loyal_ppm<=1'000'000&&
                   attitude.engagement_ppm>=0&&
                   attitude.engagement_ppm<=1'000'000,
                   "P3 political attitudes lack living POP backing");
            for(const auto& [issue,stance]:attitude.issues)
                ensure(!issue.empty()&&stance.preference_ppm>=-1'000'000&&
                       stance.preference_ppm<=1'000'000&&
                       stance.importance_ppm>=0&&
                       stance.importance_ppm<=1'000'000,
                       "P3 invalid issue-specific POP preference");
        }
        for(const auto& [id,traits]:p2_cultures_) {
            ensure(id==traits.culture&&!id.empty(),
                   "P2 invalid cultural traits");
        }
        for(const auto& [id,traits]:p2_religions_) {
            ensure(id==traits.religion&&!id.empty(),
                   "P2 invalid religious traits");
        }
        for(const auto& [country,nation]:p2_national_identities_) {
            ensure(governments_.contains(country)&&country==nation.country&&
                   !nation.primary_cultures.empty(),
                   "P2 national identity lacks existing sovereign");
            for(const auto& culture:nation.primary_cultures)
                ensure(p2_cultures_.contains(culture),
                       "P2 national identity has unknown primary culture");
            for(const auto& faith:nation.state_religions)
                ensure(p2_religions_.contains(faith),
                       "P2 national identity has unknown state religion");
        }
        for(const auto& [key,group]:p3_groups_) {
            ensure(key.first==group.country&&key.second==group.id&&
                   governments_.contains(group.country)&&
                   interest_groups_.contains(group.id)&&
                   static_cast<unsigned>(group.type)<=
                       static_cast<unsigned>(P3GroupType::custom)&&
                   group.organization_ppm>=0&&
                   group.organization_ppm<=1'000'000&&
                   group.institutional_access_ppm>=0&&
                   group.institutional_access_ppm<=1'000'000&&
                   (group.leader_anchor.empty()||
                    person_anchors_.contains(group.leader_anchor)),
                   "P3 illegal interest-group identity/leader");
        }
        for(const auto& [key,ids]:p3_ideology_overrides_) {
            ensure(p3_groups_.contains(key)&&!ids.empty()&&ids.size()<=8,
                   "P3 ideology profile has no actual interest group");
            std::set<std::string> unique;
            for(const auto& id:ids)
                ensure(politics::catalogue().knows_ideology(id)&&
                       unique.insert(id).second,
                       "P3 unknown or repeated ideology");
        }
        for(const auto& [key,id]:p3_leader_ideologies_) {
            const auto group=p3_groups_.find(key);
            ensure(group!=p3_groups_.end()&&
                   !group->second.leader_anchor.empty()&&
                   person_anchors_.contains(group->second.leader_anchor)&&
                   politics::catalogue().knows_ideology(id),
                   "P3 leader ideology not backed by real named person");
        }
        for(const auto& [id,movement]:p3_movements_) {
            ensure(id==movement.id&&governments_.contains(movement.country)&&
                   static_cast<unsigned>(movement.goal)<=
                       static_cast<unsigned>(P3MovementGoal::secession)&&
                   !movement.issue_domain.empty()&&
                   movement.activism_ppm>=0&&
                   movement.activism_ppm<=1'000'000&&
                   movement.radical_ppm>=0&&
                   movement.radical_ppm<=1'000'000&&
                   (movement.region.empty()||
                    (sovereignty_.contains(movement.region)&&
                     sovereignty_.at(movement.region)==movement.country)),
                   "P3 invalid political movement state");
            for(const auto& group:movement.groups)
                ensure(p3_groups_.contains({movement.country,group}),
                       "P3 movement group lacks real national profile");
            for(const auto& party:movement.parties)
                ensure(p4_parties_.contains(party)&&
                       p4_parties_.at(party).country==movement.country,
                       "P3 movement party belongs to foreign country");
        }
        ensure(p5_actions_.size()<=1'000'000&&
               p5_settlements_.size()<=1'000'000&&
               p5_crises_.size()<=100'000,
               "P5 oversized activity or conflict record");
        ensure(p5_guerrilla_campaigns_.size()<=100'000&&
               p5_guerrilla_incidents_.size()<=1'000'000&&
               p5_guerrilla_outcomes_.size()<=1'000'000&&
               p5_guerrilla_incident_ids_.size()==
                   p5_guerrilla_incidents_.size(),
               "P5-G guerrilla historical state exceeds bounds or lacks index");
        std::map<std::int64_t,std::set<std::string>> expected_reviews;
        std::map<std::string,std::string> guerrilla_unit_owner;
        for(const auto& [id,campaign]:p5_guerrilla_campaigns_) {
            ensure(id==campaign.id&&governments_.contains(campaign.country)&&
                   p3_movements_.contains(campaign.movement)&&
                   p3_movements_.at(campaign.movement).country==
                       campaign.country&&
                   campaign.started_day>=0&&
                   campaign.next_review_day>=campaign.started_day&&
                   static_cast<unsigned>(campaign.stage)<=
                       static_cast<unsigned>(P5GuerrillaStage::resolved)&&
                   campaign.regions.size()>0&&
                   campaign.verified_skirmishes>=0,
                   "P5-G campaign lacks actual sovereign or political source");
            if(campaign.stage==P5GuerrillaStage::organizing||
               campaign.stage==P5GuerrillaStage::active||
               campaign.stage==P5GuerrillaStage::supply_exhausted)
                expected_reviews[campaign.next_review_day].insert(id);
            if(campaign.stage==P5GuerrillaStage::ceasefire||
               campaign.stage==P5GuerrillaStage::resolved)
                ensure(campaign.ended_day>=campaign.started_day,
                       "P5-G concluded campaign lacks dated resolution");
            std::set<std::string> real_regions;
            for(const auto& region:campaign.regions) {
                ensure(real_regions.insert(region).second&&
                       sovereignty_.contains(region),
                       "P5-G regional activity has fictitious or duplicate land");
                if(campaign.stage!=P5GuerrillaStage::resolved)
                    ensure(sovereignty_.at(region)==campaign.country,
                           "P5-G active territorial campaign changed sovereignty");
            }
            std::set<std::string> real_units;
            for(const auto& unit:campaign.units) {
                ensure(real_units.insert(unit).second&&
                       units_.contains(unit)&&
                       army_deployments_.contains(unit)&&
                       army_deployments_.at(unit).country==campaign.country,
                       "P5-G guerrilla army duplicates or invents C unit");
                if(campaign.stage!=P5GuerrillaStage::resolved&&
                   campaign.stage!=P5GuerrillaStage::ceasefire)
                    ensure(guerrilla_unit_owner.emplace(unit,id).second,
                           "P5-G active campaigns share the same C military unit");
            }
            if(campaign.stage==P5GuerrillaStage::conventional)
                ensure(p5_crises_.contains(campaign.crisis_id)&&
                       p5_crises_.at(campaign.crisis_id).movement==
                           campaign.movement,
                       "P5-G conventional escalation lacks same real P5 crisis");
        }
        ensure(expected_reviews==p5_guerrilla_review_due_,
               "P5-G seven-day campaign review index not reconstructible");
        for(const auto& incident:p5_guerrilla_incidents_)
            ensure(p5_guerrilla_campaigns_.contains(incident.campaign)&&
                   p5_guerrilla_incident_ids_.contains(incident.id)&&
                   incident.day>=
                       p5_guerrilla_campaigns_.at(incident.campaign).started_day&&
                   incident.ammunition_spent>=0&&
                   incident.access_disruption_ppm>=0&&
                   incident.access_disruption_ppm<=250'000&&
                   static_cast<unsigned>(incident.kind)<=
                       static_cast<unsigned>(P5GuerrillaIncidentKind::resolution),
                   "P5-G incident without physical or historical source");
        for(const auto& outcome:p5_guerrilla_outcomes_)
            ensure(p5_guerrilla_campaigns_.contains(outcome.campaign)&&
                   !outcome.legal_basis.empty()&&
                   outcome.day>=
                       p5_guerrilla_campaigns_.at(outcome.campaign).started_day&&
                   static_cast<unsigned>(outcome.kind)<=
                       static_cast<unsigned>(P5GuerrillaResolution::disarmed),
                   "P5-G unverified campaign settlement");
        for(const auto& [day,effects]:p5_guerrilla_effect_due_)
            for(const auto& effect:effects)
                ensure(day==effect.from_day&&
                       effect.through_day>=day&&
                       p5_guerrilla_campaigns_.contains(effect.campaign)&&
                       sovereignty_.contains(effect.region)&&
                       p5_guerrilla_incident_ids_.contains(effect.incident_id)&&
                       effect.penalty_ppm>0&&effect.penalty_ppm<=250'000,
                       "P5-G future access effect without real recorded event");
        std::map<std::string,std::int32_t> expected_penalty;
        for(const auto& [region,effects]:p5_guerrilla_effect_active_) {
            ensure(!effects.empty()&&sovereignty_.contains(region),
                   "P5-G active disruption references missing geography");
            std::int64_t penalty=0;
            for(const auto& effect:effects) {
                ensure(effect.region==region&&
                       effect.from_day<=effect.through_day&&
                       p5_guerrilla_campaigns_.contains(effect.campaign)&&
                       p5_guerrilla_incident_ids_.contains(effect.incident_id)&&
                       effect.penalty_ppm>0&&effect.penalty_ppm<=250'000,
                       "P5-G malformed real access disruption");
                penalty=std::min<std::int64_t>(
                    500'000,penalty+effect.penalty_ppm);
            }
            if(penalty>0)
                expected_penalty[region]=
                    static_cast<std::int32_t>(penalty);
        }
        ensure(expected_penalty==p5_guerrilla_region_penalty_ppm_,
               "P5-G derived access cannot exceed verified incident evidence");
        for(const auto& [country,region]:p5_capitals_)
            ensure(governments_.contains(country)&&
                   sovereignty_.contains(region)&&
                   sovereignty_.at(region)==country,
                   "P5 national capital must reference true sovereign territory");
        std::set<std::string> occupied_units;
        for(const auto& [id,crisis]:p5_crises_) {
            ensure(id==crisis.id&&governments_.contains(crisis.country)&&
                   p3_movements_.contains(crisis.movement)&&
                   p3_movements_.at(crisis.movement).country==crisis.country&&
                   static_cast<unsigned>(crisis.kind)<=
                       static_cast<unsigned>(P5CrisisKind::secession)&&
                   static_cast<unsigned>(crisis.stage)<=
                       static_cast<unsigned>(P5CrisisStage::settled)&&
                   crisis.pressure_days>=0&&crisis.calm_days>=0&&
                   crisis.last_checked_day>=-1&&
                   crisis.verified_engagements>=0,
                   "P5 conflict without actual political movement");
            for(const auto& unit:crisis.pledged_units) {
                ensure(army_deployments_.contains(unit)&&
                       army_deployments_.at(unit).country==crisis.country&&
                       (crisis.stage==P5CrisisStage::settled||
                        occupied_units.insert(unit).second),
                       "P5 military unit duplicated in competing factions");
            }
            for(const auto& region:crisis.contested_regions)
                ensure(sovereignty_.contains(region)&&
                       !region.empty(),
                       "P5 armed organization has fictitious territory");
        }
        ensure(p5_action_ids_.size()==p5_actions_.size(),
               "P5 action identity registry out of sync");
        for(const auto& action:p5_actions_) {
            ensure(p5_action_ids_.contains(action.id)&&
                   p3_movements_.contains(action.movement)&&
                   action.day>=0&&action.participants>=0&&
                   action.strikers>=0&&action.strikers<=action.participants&&
                   static_cast<unsigned>(action.kind)<=
                       static_cast<unsigned>(P5ActionKind::policing),
                   "P5 invalid collective action journal");
        }
        for(const auto& outcome:p5_settlements_)
            ensure(p5_crises_.contains(outcome.crisis_id)&&outcome.day>=0&&
                   static_cast<unsigned>(outcome.kind)<=
                       static_cast<unsigned>(P5SettlementKind::independence_recognized),
                   "P5 settlement without real conflict");
        for(const auto& [slice,n]:p5_active_daily_strikes_)
            ensure(people_.has_slice(slice)&&n>=0&&
                   n<=people_.employed(slice)&&
                   currently_striking(slice)<=people_.employed(slice),
                   "P5 daily worker shutdown exceeds real employment");
        for(const auto& [when,changes]:p5_scheduled_control_reconciliation_) {
            ensure(when>=0,"P5 invalid future settlement calendar day");
            for(const auto& change:changes) {
                ensure(p5_crises_.contains(change.crisis_id)&&
                       p5_crises_.at(change.crisis_id).stage==
                           P5CrisisStage::settled&&
                       governments_.contains(change.country)&&
                       !change.successor_head.empty()&&
                       !change.verified_regions.empty(),
                       "P5 future political command transition lacks actual settlement");
                for(const auto& region:change.verified_regions)
                    ensure(sovereignty_.contains(region),
                           "P5 future military control references nonexisting territory");
            }
        }
        for(const auto& [when,allocations]:p5_scheduled_daily_strikes_) {
            ensure(when>=0,"P5 invalid dated labor action");
            for(const auto& [slice,n]:allocations)
                ensure(people_.has_slice(slice)&&n>0&&
                       n<=people_.slice(slice).count,
                       "P5 future strike requires living non-duplicated POP allocation");
        }
        for(const auto& [crisis,regions]:p5_control_evidence_) {
            ensure(p5_crises_.contains(crisis),
                   "P5 political control lacks crisis");
            for(const auto& region:regions)
                ensure(sovereignty_.contains(region),
                       "P5 control evidence lacks real region");
        }
        for (const auto& [slice,n]:strike_active_)
            ensure(people_.has_slice(slice)&&n<=people_.employed(slice),"invalid strike allocation");
        for(const auto& [id,t]:reparations_) {
            (void)id;
            ensure(t.total>0&&t.remaining>=0&&t.remaining<=t.total,
                   "invalid reparation amount");
        }
        for(const auto& [id,svc]:public_institutions_) {
            ensure(id==svc.id && svc.provided>=0 &&
                   svc.provided<=svc.monthly_slots &&
                   svc.monthly_slots>0,"invalid public services accounting");
        }
        for(const auto& [id,site]:facilities_) {
            ensure(id==site.id&&site.capacity>0&&site.damaged>=0&&
                   site.damaged<=site.capacity,"invalid physical facility");
        }
        ensure(country_elections_.size()==country_election_months_.size()&&
               country_elections_.size()<=governments_.size(),
               "national election registry size mismatch");
        for(const auto& [country,result]:country_elections_) {
            const auto government=governments_.find(country);
            const auto when=country_election_months_.find(country);
            ensure(government!=governments_.end()&&
                   when!=country_election_months_.end()&&
                   when->second>=0&&when->second<=month()&&
                   result.total_seats==government->second.chamber_seats&&
                   result.registered>=0&&result.eligible>=result.registered&&
                   result.invalid>=0&&result.valid>0&&
                   result.cast==phaseb::add_checked(result.valid,result.invalid)&&
                   result.cast<=result.registered,
                   "national election not backed by government or voters");
            People votes=0,seats=0;
            ensure(result.votes.size()==result.seats.size()&&
                   !result.votes.empty(),"national election missing vote distribution");
            for(const auto& [party,n]:result.votes) {
                ensure(!party.empty()&&n>=0&&result.seats.contains(party)&&
                       result.seats.at(party)>=0,
                       "national election invalid party count");
                votes=phaseb::add_checked(votes,n);
                seats=phaseb::add_checked(seats,result.seats.at(party));
            }
            ensure(votes==result.valid&&seats==result.total_seats,
                   "national election votes/seats not conserved");
        }
        for (const auto& [id,g] : governments_) {
            const auto order=p1_constitutions_.find(id);
            const bool no_parliament=order!=p1_constitutions_.end()&&
                order->second.legislature==P1LegislatureKind::none;
            ensure(id==g.country && !g.head_of_state.empty() && !g.prime_minister.empty() &&
                   (no_parliament?
                      (g.chamber_seats==0&&g.quorum==0):
                      (g.chamber_seats>0&&g.quorum>0&&g.quorum<=g.chamber_seats)),
                   "invalid legal P1 or legacy government institution");
        }
        for(const auto& [country,day]:p1_lost_confidence_)
            ensure(day>=0&&p1_constitutions_.contains(country)&&
                   p1_coalitions_.contains(country)&&
                   p1_coalitions_.at(country).caretaker,
                   "P1 censured government must remain caretaker");
        validate_cabinets();
        ensure(p1_constitutions_.size()==p1_coalitions_.size(),
               "P1 constitution/coalition mismatch");
        for(const auto& [country,order]:p1_constitutions_) {
            ensure(governments_.contains(country)&&
                   valid_p1_constitution(order)&&p1_coalitions_.contains(country),
                   "P1 constitution not backed by a legal government");
            p1_check_coalition(p1_coalitions_.at(country));
        }
        for(const auto& [id,policy]:p1_active_mandates_) {
            ensure(id==policy.id&&p1_constitutions_.contains(policy.country)&&
                   !policy.legal_basis.empty()&&policy.adopted_day>=0&&
                   policy.effective_day>policy.adopted_day&&
                   (policy.kind==P1MandateKind::decree_road_maintenance||
                    policy.kind==P1MandateKind::decree_promote_social_mobility)&&
                   sovereignty_.contains(policy.target)&&
                   sovereignty_.at(policy.target)==policy.country,
                   "P1 unbacked active Authority mandate");
        }
        for(const auto& [day,changes]:p1_pending_mandates_) {
            ensure(day>=0&&!changes.empty(),
                   "P1 invalid scheduled Authority order");
            for(const auto& change:changes) {
                ensure(!change.id.empty()&&
                       (change.terminate||
                        (change.mandate.id==change.id&&
                         change.mandate.effective_day==day&&
                         p1_constitutions_.contains(change.mandate.country))),
                       "P1 malformed Authority order");
            }
        }
        for(const auto& [id,hull]:p1_naval_hulls_) {
            ensure(id==hull.id&&!hull.unit.empty()&&
                   army_deployments_.contains(hull.unit)&&
                   units_.contains(hull.unit)&&hull.projection>0&&
                   hull.max_hp>=hull.current_hp&&
                   hull.max_hp>0&&hull.required_crew>0,
                   "P1 registered ship must have an actual C unit and hull");
        }
        for(const auto& [unit,rating]:p1_army_ratings_) {
            ensure(unit==rating.unit&&
                   army_deployments_.contains(unit)&&
                   !rating.source.empty()&&
                   rating.power_per_person_ppm>0,
                   "P1 national military power unbacked by real unit");
        }
        for(const auto& country:p1_verified_navies_)
            ensure(governments_.contains(country),
                   "P1 verified fleet must have recognized country");
        for(const auto& [country,standing]:p1_standing_) {
            ensure(country==standing.country&&governments_.contains(country)&&
                   !standing.source.empty()&&standing.observed_day>=0&&
                   standing.tier<=P1CountryTier::hegemony&&
                   standing.confirmed_rank<=P1PowerRank::great_power&&
                   standing.own_gdp>=0&&standing.subject_gdp>=0&&
                   standing.army_projection>=0&&standing.navy_projection>=0,
                   "P1 invalid prestige evidence");
        }
        ensure(p1_value_added_.size()<=5'000'000,
               "P1 oversize immutable GDP evidence");
        for(const auto& event:p1_value_added_)
            ensure(!event.source.empty()&&!event.country.empty()&&
                   !event.region.empty()&&event.month>=0&&event.day>=0&&
                   event.day<=31&&event.gross_output>=0&&
                   event.intermediate_input>=0,
                   "P1 illegal GDP production observation");
        for(const auto& [region,incorporated]:p1_incorporation_) {
            (void)incorporated;
            ensure(sovereignty_.contains(region),
                   "P1 incorporation references missing real region");
        }
        for(const auto& [id,office]:p1_offices_) {
            ensure(id==office.institution&&p1_institutions_.contains(id)&&
                   p1_institutions_.at(id).kind==P1InstitutionKind::administration&&
                   public_institutions_.contains(id)&&
                   facilities_.contains(office.site)&&office.levels>0&&
                   office.workers_per_level>0&&
                   facilities_.at(office.site).owner==
                       public_institutions_.at(id).operator_id&&
                   facilities_.at(office.site).region==
                       public_institutions_.at(id).region,
                   "P1 unbacked public administrative office");
        }
        for(const auto& [id,levels]:p1_public_building_levels_)
            ensure(facilities_.contains(id)&&levels>0&&
                   levels<=facilities_.at(id).capacity,
                   "P1 nationalized site has no real building capacity");
        for(const auto& [id,commander]:p1_commanders_) {
            ensure(id==commander.id&&
                   person_anchors_.contains(commander.anchor)&&
                   army_deployments_.contains(commander.unit)&&
                   commander.cost>=0&&commander.cost<=1000,
                   "P1 commander cost lacks real named officer");
        }
        for(const auto& [id,entry]:p1_institutions_) {
            ensure(entry.public_institution_id==id&&
                   p1_constitutions_.contains(entry.country)&&
                   public_institutions_.contains(id)&&entry.level<=5&&
                   static_cast<unsigned>(entry.kind)<=
                      static_cast<unsigned>(P1InstitutionKind::colonies)&&
                   sovereignty_.contains(public_institutions_.at(id).region)&&
                   sovereignty_.at(public_institutions_.at(id).region)==entry.country,
                   "P1 invalid or foreign public institution");
        }
        for(const auto& [effective,changes]:p1_pending_) {
            ensure(effective>=0&&!changes.empty(),"P1 invalid future effective day");
            for(const auto& [country,change]:changes) {
                ensure(p1_constitutions_.contains(country)&&
                       change.country==country&&!change.legal_basis.empty()&&
                       (change.replace_head||change.replace_prime)&&
                       (!change.replace_head||!change.new_head.empty())&&
                       (!change.replace_prime||!change.new_prime.empty()),
                       "P1 invalid pending cabinet or succession");
                p1_check_coalition(change.coalition);
            }
        }
        // All optional politics state remains a set of references to the
        // original P1/P2/P3/P4/P5 ledgers, never a second headcount.
        for(const auto& [id,character]:p1_characters_)
            ensure(id==character.person_id&&person_anchors_.contains(id)&&
                   governments_.contains(character.country)&&
                   character.roles>0&&character.roles<=63&&
                   character.popularity_ppm>=-1'000'000&&
                   character.popularity_ppm<=1'000'000,
                   "P1 political character is not POP backed");
        for(const auto& [id,mandate]:p1_mandates_)
            ensure(id==mandate.id&&p1_constitutions_.contains(mandate.country)&&
                   mandate.authority_cost>=0&&mandate.authority_cost<=1000,
                   "P1 invalid persistent authority mandate");
        for(const auto& [id,agenda]:p1_political_agendas_)
            ensure(id==agenda.country&&governments_.contains(id)&&
                   agenda.next_review_day>=-1,
                   "P1 AI agenda missing constitutional country");
        ensure(p1_political_events_.size()<=1'000'000&&
               p1_lobbies_.size()<=100'000,
               "P1 excessive event or lobbying registry");
        ensure(p4_parties_.size()<=100'000&&p4_contests_.size()<=100'000&&
               p4_history_.size()<=1'000'000&&
               p4_nonparliament_results_.size()<=p4_contests_.size(),
               "P4 oversized party or electoral registry");
        for(const auto& [id,party]:p4_parties_)
            ensure(id==party.id&&governments_.contains(party.country)&&
                   party.organization_ppm>=1&&party.organization_ppm<=1'000'000,
                   "P4 invalid party record");
        for(const auto& [key,affinity]:p4_affinities_)
            ensure(p4_parties_.contains(key.first)&&
                   interest_groups_.contains(key.second)&&
                   affinity>=1&&affinity<=1'000'000,
                   "P4 affiliation without real party or interest group");
        for(const auto& [key,membership]:p4_official_affiliations_)
            ensure(key==std::make_pair(membership.country,membership.group)&&
                   p3_groups_.contains(key)&&
                   p4_parties_.contains(membership.party)&&
                   p4_parties_.at(membership.party).country==membership.country,
                   "P4 official IG membership has no real national party");
        for(const auto& [key,campaign]:p4_campaigns_)
            ensure(key==std::make_pair(campaign.contest_id,campaign.party_id)&&
                   p4_contests_.contains(key.first)&&
                   p4_parties_.contains(key.second)&&
                   campaign.momentum_ppm>=0&&campaign.momentum_ppm<=500'000,
                   "P4 campaign lacks a genuine election or registered party");
        for(const auto& [id,contest]:p4_contests_) {
            ensure(id==contest.id&&p1_constitutions_.contains(contest.country)&&
                   !contest.law_id.empty()&&contest.term_months>=1&&
                   contest.term_months<=240&&
                   contest.turnout_ppm>=0&&contest.turnout_ppm<=1'000'000&&
                   contest.seats>0&&contest.seats<=100'000&&
                   contest.next_poll_day>=0&&contest.regular_poll_day>=0&&
                   static_cast<unsigned>(contest.office)<=
                       static_cast<unsigned>(P4Office::local_head)&&
                   static_cast<unsigned>(contest.method)<=
                       static_cast<unsigned>(P4BallotMethod::plurality)&&
                   static_cast<unsigned>(contest.term_mode)<=
                       static_cast<unsigned>(P4TermMode::fixed_cycle),
                   "P4 invalid contest/term/electoral law");
            if(contest.active)
                ensure(p4_due_days_.contains(contest.next_poll_day)&&
                       p4_due_days_.at(contest.next_poll_day).contains(id),
                       "P4 missing real election schedule");
        }
        for(const auto& [day,ids]:p4_due_days_)
            for(const auto& id:ids)
                ensure(p4_contests_.contains(id)&&
                       p4_contests_.at(id).active&&
                       p4_contests_.at(id).next_poll_day==day,
                       "P4 stale or duplicate election due index");
        for(const auto& [id,result]:p4_nonparliament_results_)
            ensure(p4_contests_.contains(id)&&
                   result.contest_id==id&&
                   p4_contests_.at(id).office!=P4Office::legislature,
                   "P4 invalid non-parliament result");
        for(const auto& [day,amendments]:p4_amendments_)
            for(const auto& amendment:amendments)
                ensure(day==amendment.effective_day&&
                       p4_contests_.contains(amendment.contest_id)&&
                       amendment.next_poll_day>day&&
                       !amendment.law_id.empty(),
                       "P4 invalid pending constitutional amendment");
        ensure(p2_laws_.size()<=100'000&&p2_bills_.size()<=1'000'000&&
               p2_amendments_.size()<=1'000'000&&
               p2_history_.size()<=1'000'000&&
               p2_due_.size()<=1'000'000,
               "P2 oversized law, amendment or bill registry");
        for(const auto& [id,law]:p2_laws_) {
            ensure(id==law.id,"P2 broken base law identity");
            // A superseded law is a historical record, not a concurrent rule.
            p2_validate_base(law,p2_is_active_base(id));
        }
        std::set<P2BaseSlot> active_p2_slots;
        for(const auto& [slot,law_id]:p2_active_base_) {
            ensure(p2_laws_.contains(law_id)&&
                   std::make_tuple(p2_laws_.at(law_id).country,
                                   p2_laws_.at(law_id).domain,
                                   p2_laws_.at(law_id).scope)==slot,
                   "P2 broken unique active base law");
            ensure(active_p2_slots.insert(
                       p2_semantic_base_slot(p2_laws_.at(law_id))).second,
                   "P2 ambiguous aliased active base law slots");
        }
        for(const auto& [id,amendment]:p2_amendments_) {
            ensure(id==amendment.id&&p2_laws_.contains(amendment.law_id),
                   "P2 orphan amendment");
            p2_validate_clauses(p2_laws_.at(amendment.law_id).country,
                                amendment.clauses);
            if(p2_active_amendments_.contains(id)) {
                ensure(p2_is_active_base(amendment.law_id),
                       "P2 amendment active after parent base repeal");
                p2_check_amendment(amendment);
            }
        }
        for(const auto& id:p2_active_amendments_)
            ensure(p2_amendments_.contains(id),
                   "P2 amendment active without saved legal record");
        std::set<P2BaseSlot> pending_p2_slots;
        for(const auto& [id,bill]:p2_bills_) {
            ensure(id==bill.id&&governments_.contains(bill.country)&&
                   bill.introduced_day>=0&&
                    ((bill.status==P2BillStatus::submitted||
                      bill.status==P2BillStatus::approved||
                      bill.status==P2BillStatus::rejected)?
                       (bill.effective_day==-1||
                        bill.effective_day>bill.introduced_day):
                       bill.effective_day>bill.introduced_day)&&
                   static_cast<unsigned>(bill.action)<=
                     static_cast<unsigned>(P2BillAction::repeal_base)&&
                   static_cast<unsigned>(bill.status)<=
                     static_cast<unsigned>(P2BillStatus::rejected),
                   "P2 corrupt legislative bill");
            if(bill.action==P2BillAction::enact_or_replace_base&&
               bill.status!=P2BillStatus::rejected&&
               bill.status!=P2BillStatus::effective)
                ensure(pending_p2_slots.insert(
                           p2_semantic_base_slot(bill.proposed_base)).second,
                       "P2 ambiguous aliased pending replacement bills");
            if(bill.status==P2BillStatus::promulgated)
                ensure(p2_due_.contains(bill.effective_day)&&
                       p2_due_.at(bill.effective_day).contains(id)&&
                       bill.promulgated_day>=bill.introduced_day,
                       "P2 promulgated law lacks future execution event");
        }
        for(const auto& [day,ids]:p2_due_)
            for(const auto& id:ids)
                ensure(p2_bills_.contains(id)&&
                       p2_bills_.at(id).status==P2BillStatus::promulgated&&
                       p2_bills_.at(id).effective_day==day,
                       "P2 stale legal event index");
        for(const auto& [id,entry]:p2_enactments_) {
            ensure(id==entry.bill_id&&p2_bills_.contains(id)&&
                   entry.country==p2_bills_.at(id).country&&
                   entry.phase>=1&&entry.phase<=4&&
                   entry.setbacks>=0&&entry.setbacks<=3&&
                   entry.checks>=0,
                   "P2 invalid staged enactment");
            if(!entry.ready&&
               p2_bills_.at(id).status==P2BillStatus::submitted)
                ensure(p2_review_due_.contains(entry.next_review_day)&&
                       p2_review_due_.at(entry.next_review_day).contains(id),
                       "P2 missing scheduled enactment checkpoint");
        }
        for(const auto& [id,contest]:p4_contests_) {
            if(!p2_laws_.empty()) {
                const auto legal=p2_term(id);
                ensure(legal.term_months==contest.term_months&&
                       legal.cycle_mode==contest.term_mode&&
                       legal.dissolution_authorized==contest.dissolution_authorized,
                       "P2/P4 effective office term law differs from election state");
            }
        }
        for(const auto& [key,nominees]:p4_nominations_) {
            ensure(p4_contests_.contains(key.first)&&
                   p4_parties_.contains(key.second)&&
                   p4_parties_.at(key.second).country==
                       p4_contests_.at(key.first).country&&
                   !nominees.empty()&&
                   nominees.size()<=static_cast<std::size_t>(
                       p4_contests_.at(key.first).seats),
                   "P4 orphaned personal candidate nomination");
            std::set<std::string> unique;
            for(const auto& person:nominees)
                ensure(person_anchors_.contains(person)&&
                       unique.insert(person).second,
                       "P4 nominee not backed by unique actual POP anchor");
        }
        for(const auto& [key,tenure]:p4_person_terms_) {
            ensure(p4_contests_.contains(key.first)&&
                   key.first==tenure.contest_id&&key.second==tenure.person_id&&
                   person_anchors_.contains(key.second)&&
                   tenure.total_terms>0&&tenure.consecutive_terms>=0&&
                   tenure.consecutive_terms<=tenure.total_terms&&
                   tenure.last_elected_day>=0,
                   "P4 invalid individual mandate history");
        }
        for(const auto& [country,contest_id]:p2_upper_chambers_)
            ensure(p1_constitutions_.contains(country)&&
                   p1_constitutions_.at(country).legislature==
                       P1LegislatureKind::bicameral&&
                   p4_contests_.contains(contest_id)&&
                   p4_contests_.at(contest_id).country==country&&
                   p4_contests_.at(contest_id).office==
                       P4Office::upper_chamber,
                   "P2 upper chamber not backed by an actual P4 senate");
        for(const auto& id:p2_negotiation_watch_)
            ensure(p2_bills_.contains(id)&&
                   p2_bills_.at(id).status==P2BillStatus::submitted&&
                   p2_bills_.at(id).action==
                       P2BillAction::enact_or_replace_base&&
                   (!p2_chamber_decisions_.contains(id)||
                    !p2_chamber_decisions_.at(id).lower_passed),
                   "P2 stale submitted-bill negotiation index");
        for(const auto& [id,decision]:p2_chamber_decisions_)
            ensure(p2_bills_.contains(id)&&decision.bill_id==id&&
                   p4_contests_.contains(decision.upper_contest_id)&&
                   decision.lower_poll_day>=-1&&
                   decision.upper_poll_day>=-1,
                   "P2 invalid bicameral voting evidence");
        for(const auto& [id,demand]:p2_group_demands_)
            ensure(id==demand.id&&governments_.contains(demand.country)&&
                   interest_groups_.contains(demand.interest_group)&&
                   demand.min_population_support_ppm>=0&&
                   demand.min_population_support_ppm<=1'000'000&&
                   !demand.law_domain.empty()&&
                   !demand.amendment.id.empty(),
                   "P2 invalid real interest-group demand");
        for(const auto& [id,agreements]:p2_negotiated_) {
            ensure(p2_bills_.contains(id),"P2 negotiated clause lacks real bill");
            std::set<std::string> seen;
            for(const auto& agreement:agreements)
                ensure(agreement.bill_id==id&&
                       seen.insert(agreement.demand_id).second&&
                       p2_group_demands_.contains(agreement.demand_id)&&
                       agreement.support_population>=0&&
                       agreement.accepted_day>=0,
                       "P2 invalid or duplicated negotiated amendment");
        }
        for(const auto& [country,ppm]:country_income_tax_)
            ensure(governments_.contains(country)&&ppm>=0&&ppm<=1'000'000,
                   "invalid country tax state");
        for(const auto& [country,level]:country_wage_tax_levels_)
            ensure(has_country_treasury(country)&&!country_income_tax_.contains(country)&&
                   static_cast<std::size_t>(level)<wage_tax_level_names.size(),
                   "invalid country wage tax level");
        ensure(country_operating_samples_.size()<=100'000,"oversized country operating observations");
        for(const auto& [country,samples]:country_operating_samples_) {
            ensure(!country.empty()&&!samples.empty()&&samples.size()<=8&&
                   std::get<0>(samples.front())>=0&&
                   std::get<0>(samples.back())<std::numeric_limits<std::int64_t>::max(),
                   "invalid country operating observations");
            for(std::size_t i=1;i<samples.size();++i)
                ensure(std::get<0>(samples[i])>std::get<0>(samples[i-1])&&
                       std::get<0>(samples[i])-std::get<0>(samples[i-1])==1,
                       "nonconsecutive country operating observations");
        }
        for(const auto& [country,level]:country_government_wage_levels_)
            ensure(has_country_treasury(country)&&level!=GovernmentWageLevel::medium&&
                   static_cast<std::size_t>(level)<government_wage_level_names.size(),
                   "invalid country government wage level");
        for(const auto& [effective,policies]:scheduled_country_income_tax_) {
            ensure(effective>0,"invalid scheduled country tax date");
            for(const auto& [country,ppm]:policies)
                ensure(governments_.contains(country)&&ppm>=0&&ppm<=1'000'000,
                       "invalid scheduled country tax rate");
        }
        for(const auto& country:civilian_spending_cap_grants_)
            ensure(has_country_treasury(country)&&p1_constitutions_.contains(country),
                   "invalid civilian spending cap grant");
        for(const auto& [country,cap]:civilian_spending_caps_)
            ensure(civilian_spending_cap_grants_.contains(country)&&cap>=0,
                   "invalid active civilian spending cap");
        for(const auto& [country,cap]:pending_civilian_spending_caps_)
            ensure(civilian_spending_cap_grants_.contains(country)&&cap.second>=0&&
                   cap.first>=month()&&cap.first-month()<=1,
                   "invalid dated civilian spending cap");
        std::set<std::string> assigned_treasuries;
        for(const auto& [country,weekly]:country_base_minting_)
            ensure(country_treasuries_.contains(country)&&weekly>0&&weekly<=1'000'000'000,
                   "invalid persistent base minting");
        for(const auto& [country,wallet]:country_treasuries_)
            ensure(governments_.contains(country)&&actors_.contains(wallet)&&
                   assigned_treasuries.insert(wallet).second,
                   "invalid or shared country treasury");

        ensure(resources_.valid(), "shared resource reservation journal inconsistent");
        if(phase_d_reservation_mode_) {
            for(const auto& actor:actors_)
                ensure(resources_.cash_held(actor)<=cash(actor),
                       "reserved cash exceeds realized available balance");
        }
        ensure(bank_interest_annual_ppm_>=0&&bank_interest_annual_ppm_<=1'000'000,
               "invalid ACT/365 bank interest rate");
        for(const auto& [borrower,carry]:bank_interest_fraction_)
            ensure(actors_.contains(borrower)&&carry>=0&&carry<365'000'000,
                   "invalid bank interest carry");
        if(money_.has_account("BANK:interest_receivable")) {
            Money receivables=0;
            for(const auto& actor:actors_) {
                const auto id=account(actor,"interest_payable");
                if(!money_.has_account(id))continue;
                const Money owed=-money_.balance(id);
                ensure(owed>=0,"negative recognized interest payable");
                receivables=phaseb::add_checked(receivables,owed);
            }
            ensure(receivables==money_.balance("BANK:interest_receivable"),
                   "bank and borrower interest balances diverged");
        }
        std::map<std::string,Money> employer_wage_due,worker_wage_receivable;
        for(const auto& [debtor,principal]:bank_principal_by_borrower_)
            ensure(actors_.contains(debtor)&&principal>=0&&
                   principal<=-money_.balance(account(debtor,"debt")),
                   "bank loan principal exceeds actual finance debt");
        std::map<std::string,Money> coupons_payable,coupons_receivable;
        for(const auto& [id,bond]:sovereign_bonds_) {
            ensure(id==bond.id&&governments_.contains(bond.country)&&
                   bond.treasury==country_treasury(bond.country)&&
                   bond.original_face>0&&bond.coupon_ppm>=0&&
                   bond.coupon_ppm<=1'000'000&&bond.issue_day>=0&&
                   bond.maturity_day>bond.issue_day&&
                   tracked_assets_.contains("bond:"+id),
                   "invalid sovereign bond owner or issue");
            Money live_face=0;
            for(const auto& [owner,n]:ownership_.holders("bond:"+id)) {
                ensure(actors_.contains(owner)&&n>0,
                       "invalid live sovereign bond owner");
                live_face=phaseb::add_checked(live_face,n);
            }
            ensure(live_face<=bond.original_face,
                   "sovereign bond share principal exceeds issue");
        }
        for(const auto& [key,amount]:sovereign_coupon_due_) {
            ensure(sovereign_bonds_.contains(key.first)&&
                   actors_.contains(key.second)&&amount>0,
                   "invalid unpaid bond interest claim");
            const auto& treasury=sovereign_bonds_.at(key.first).treasury;
            coupons_payable[treasury]=phaseb::add_checked(
                coupons_payable[treasury],amount);
            coupons_receivable[key.second]=phaseb::add_checked(
                coupons_receivable[key.second],amount);
        }
        for(const auto& [key,carry]:sovereign_coupon_fraction_)
            ensure(sovereign_bonds_.contains(key.first)&&
                   actors_.contains(key.second)&&
                   carry>=0&&carry<365'000'000,
                   "invalid sovereign coupon fraction");
        for(const auto& [treasury,amount]:coupons_payable)
            ensure(money_.has_account(account(treasury,"bond_coupon_payable"))&&
                   -money_.balance(account(treasury,"bond_coupon_payable"))==
                     amount,"sovereign bond coupon liability not backed");
        for(const auto& [holder,amount]:coupons_receivable)
            ensure(money_.has_account(account(holder,"bond_coupon_receivable"))&&
                   money_.balance(account(holder,"bond_coupon_receivable"))==
                     amount,"sovereign bond coupon creditor not backed");
        for(const auto& [id,s]:living_) {
            (void)people_.household(id);
            ensure(s.population>0&&s.last_day>=0&&s.days>=0&&s.days<7&&
                   s.grade>=0&&s.grade<=3&&s.realized_bp>=-1&&s.realized_bp<=13000&&
                   s.receipts>=0&&s.basket>=0&&s.next_basket>=0&&
                   s.satisfaction_sum>=0&&s.satisfaction_sum<=s.days*10000,
                   "invalid saved household living conditions");
        }
        for(const auto& [id,source]:wage_sources_) {
            const auto& [region,sector,exempt]=source;
            (void)exempt;
            ensure(wage_arrears_.contains(id)&&!wage_arrears_.at(id).country.empty()&&
                   sovereignty_.contains(region)&&sector.size()<=128,"invalid wage origin");
        }
        for(const auto& [key,fraction]:wage_tax_fraction_)
            ensure(key.first!=key.second&&actors_.contains(key.first)&&
                   actors_.contains(key.second)&&fraction>0&&
                   fraction<wage_tax_denominator_,"invalid wage tax fraction");
        for(const auto& [id,claim]:wage_arrears_) {
            ensure(id==claim.id&&claim.accrued>0&&claim.outstanding>0&&
                   claim.outstanding<=claim.accrued&&claim.issued_day>=0&&
                   actors_.contains(claim.employer)&&
                   actors_.contains(claim.worker)&&
                   actors_.contains(claim.treasury)&&
                   claim.employer!=claim.worker&&claim.worker!=claim.treasury&&
                   (claim.employer!=claim.treasury||
                    (has_country_treasury(claim.country)&&
                     country_treasury(claim.country)==claim.treasury)),
                   "invalid earned wage creditor record");
            employer_wage_due[claim.employer]=phaseb::add_checked(
                employer_wage_due[claim.employer],claim.outstanding);
            worker_wage_receivable[claim.worker]=phaseb::add_checked(
                worker_wage_receivable[claim.worker],claim.outstanding);
        }
        for(const auto& [employer,total]:employer_wage_due)
            ensure(money_.has_account(account(employer,"wage_payable"))&&
                   -money_.balance(account(employer,"wage_payable"))==total,
                   "employer wage payables not backed by contracts");
        for(const auto& [worker,total]:worker_wage_receivable)
            ensure(money_.has_account(account(worker,"wage_receivable"))&&
                   money_.balance(account(worker,"wage_receivable"))==total,
                   "household earned wage receivables not backed by contracts");
        for(const auto& [firm,day]:bankrupt_firms_)
            ensure(actors_.contains(firm)&&day>=0,
                   "orphaned bankrupt firm");
        for(const auto& [firm,day]:completed_liquidations_)
            ensure(bankrupt_firms_.contains(firm)&&
                   day>=bankrupt_firms_.at(firm),
                   "invalid completed estate record");
        for(const auto& [unit,deploy]:army_deployments_)
            ensure(units_.contains(unit)&&deploy.unit==unit&&
                   governments_.contains(deploy.country)&&
                   sovereignty_.contains(deploy.region),
                   "orphaned real national army deployment");
        ensure(peacetime_military_programs_.size()<=100'000&&
               peacetime_military_states_.size()<=100'000,
               "too many military programme records");
        for(const auto& [unit,p]:peacetime_military_programs_) {
            ensure(unit==p.unit&&army_deployments_.contains(unit)&&
                   army_deployments_.at(unit).country==p.country&&
                   static_cast<unsigned>(p.branch)<=2&&
                   static_cast<unsigned>(p.doctrine)<=3&&
                   !p.equipment_good.empty()&&
                   p.equipment_good!="ammunition"&&
                   p.equipment_good!="spare_parts"&&
                   p.standing_target>=0&&p.regional_reserve_target>=0&&
                   p.daily_enlist_limit>=0&&p.equipment_target>=0&&
                   p.ammunition_target>=0&&p.spare_parts_target>=0&&
                   p.daily_procurement_limit>=0&&
                   p.daily_drill_limit>=0&&p.daily_repair_limit>=0&&
                   p.daily_budget>=0&&p.treasury_cash_reserve>=0&&
                   p.drill_fee>=0&&p.repair_fee>=0&&
                   (p.daily_drill_limit==0||p.drill_fee>0)&&
                   (p.daily_repair_limit==0||p.repair_fee>0)&&
                   ((p.daily_drill_limit==0&&p.daily_repair_limit==0)||
                    actors_.contains(p.service_provider)),
                   "invalid persistent peacetime military programme");
        }
        for(const auto& [unit,state]:peacetime_military_states_)
            ensure(peacetime_military_programs_.contains(unit)&&
                   state.proficiency_ppm>=0&&
                   state.proficiency_ppm<=1'000'000&&
                   state.worn_equipment>=0,
                   "invalid military training and wear state");
        ensure(money_.balanced(), "unbalanced financial ledger");
        for(const auto& [currency,l]:foreign_ledgers_){
            ensure(l.balanced(),"unbalanced foreign currency ledger");
            Money total=0;
            for(const auto& [who,c]:foreign_holders_)
                if(c==currency){
                    const Money amount=fx_balance(who,c);
                    ensure(amount>=0,"negative currency position");
                    total=phaseb::add_checked(total,amount);
                }
            ensure(-l.balance(fx_bank(currency,"deposit"))==total,
                   "foreign bank deposit does not match actual currency claims");
        }

        Money deposits = 0;
        for (const auto& actor : actors_) {
            ensure(cash(actor) >= 0, "negative spendable cash");
            deposits = phaseb::add_checked(deposits, cash(actor));
        }
        ensure(-money_.balance("BANK:deposit") == deposits,
               "bank deposit liabilities do not match customer assets");
        for (const auto& g : tracked_goods_)
            ensure(goods_.conserved(g), "inconsistent commodity conservation");
        for(const auto& [unit,formation]:unit_to_formation_)
            ensure(units_.contains(unit)&&formations_.contains(formation),"orphaned formation membership");
        for(const auto& [key,n]:equipment_assignment_) {
            const auto& [unit,region,good]=key;
            ensure(units_.contains(unit)&&n>=0&&n<=stock(unit,region,good),
                   "equipment assignment exceeds real inventory");
        }

        for (const auto& a : tracked_assets_)
            ensure(ownership_.conserved(a), "inconsistent asset ownership");
        for (const auto& [owner, asset] : security_accounts_)
            ensure(money_.balance(security_account(owner, asset)) ==
                   ownership_.units(asset, owner), "financial security and title disagree");
        std::map<Id, People> assigned_by_slice;
        for (const auto& [unit, people] : units_) {
            (void)unit;
            for (const auto& [slice, n] : people) {
                ensure(n > 0 && people_.has_slice(slice), "orphaned service assignment");
                const auto& row = people_.slice(slice);
                ensure(people_.demographic(row.key.demographic).service == phaseb::Service::active,
                       "non-active soldier assignment");
                assigned_by_slice[slice] = phaseb::add_checked(assigned_by_slice[slice], n);
            }
        }
        for (const auto& [id, n] : assigned_by_slice)
            ensure(n <= people_.slice(id).count, "military headcount duplicated");
        for (const auto& [id, s] : people_.slices()) {
            const auto& d = people_.demographic(s.key.demographic);
            if (d.service == phaseb::Service::active)
                ensure(assigned_by_slice[id] == s.count, "active personnel without assignment");
        }
    }

private:
    // G Stage validates the first draw. Own both the new transient ticket
    // and the loan here; arbitrary Stage1 callbacks cannot release a lien.
    void phase_g_lend_with_new_collateral(const std::string& borrower,
            const std::string& region,const std::string& good,
            const std::string& facility,Quantity pledged,Money amount) {
        const auto ticket="G-COLLATERAL:"+facility;
        phase_d_reserve_material(borrower,region,good,ticket,pledged);
        try {
            lend(borrower,amount);
        } catch(...) {
            resources_.release_goods({borrower,region,good},ticket,pledged);
            throw;
        }
    }
    [[nodiscard]] bool peasant_only_draft(const std::string& country)const {
        for(const auto& [slot,id]:p2_active_base_) {
            (void)slot;
            const auto& law=p2_laws_.at(id);
            if(law.country!=country||law.tier==P2NormTier::local_ordinance||
               (!law.scope.empty()&&law.scope!="national")||
               politics::bare_group(law.domain)!="army_model"||
               !politics::catalogue().has(law.domain,law.base_choice))continue;
            const auto choice=p2_catalog_canonical_choice(law.base_choice);
            return (choice=="law_peasant_levies"||choice=="law_warrior_caste")&&
                p2_catalog_raw_modifier(choice,
                    "country_can_only_conscript_peasants_bool")!=0;
        }
        return false;
    }
    [[nodiscard]] P3GroupView p3_group_view_impl(
        const std::string& country,const std::string& group,bool include_clout)const;
    phaseb::World people_;
    FinancialLedger money_;
    // Reservations are transient for one staged month; never another money/POP stock.
    SharedResourceReservations resources_;
    bool phase_d_reservation_mode_{};
    InventoryLedger goods_;
    OwnershipLedger ownership_;
    std::set<std::string> actors_;
    std::set<std::string> processed_commands_;
    std::map<std::string, std::map<Id, People>> units_;
    std::map<std::string,ArmyDeployment> army_deployments_;
    std::map<std::string,PeacetimeMilitaryProgram> peacetime_military_programs_;
    std::map<std::string,PeacetimeMilitaryState> peacetime_military_states_;
    std::uint64_t next_typed_id_{1};
    std::map<std::pair<EntityKind,std::string>,TypedEntityId> typed_entities_;
    std::map<std::uint64_t,EntityKind> typed_active_ids_;
    std::set<std::uint64_t> retired_typed_ids_;
    std::map<std::uint64_t,std::uint64_t> typed_successor_;
    std::set<std::string> regions_with_initial_stock_;
    std::set<std::string> formations_;
    std::map<std::string,std::string> unit_to_formation_;
    std::map<std::tuple<std::string,std::string,std::string>,Quantity> equipment_assignment_;

    std::set<std::string> tracked_assets_;
    std::set<std::pair<std::string, std::string>> security_accounts_;
    std::map<std::string, DividendDue> dividends_;
    bool healthcare_right_{};
    std::map<std::int64_t,bool> scheduled_public_healthcare_;
    std::map<std::string,PublicInstitution> public_institutions_;
    std::map<std::string,Money> paid_staff_this_month_;
    Money total_bad_debt_{};
    bool bank_insolvent_{};
    std::map<std::string,Money> bank_principal_by_borrower_;
    // Scratch for one actual staged day or legacy monthly Stage1 clearing.
    // Cleared before every commit (snapshots cannot capture an open stage).
    std::map<std::string,DailyInvestmentCreditUse> investment_credit_draws_today_;
    std::map<std::string,SovereignBond> sovereign_bonds_;
    std::map<std::pair<std::string,std::string>,Money> sovereign_coupon_due_;
    std::map<std::pair<std::string,std::string>,Money> sovereign_coupon_fraction_;
    std::map<Id,HouseholdLiving> living_;
    std::map<std::string,WageArrearsClaim> wage_arrears_;
    std::map<std::string,std::tuple<std::string,std::string,bool>> wage_sources_;
    static constexpr Money wage_tax_denominator_=1'000'000;
    std::map<std::pair<std::string,std::string>,Money> wage_tax_fraction_;
    std::map<std::string,std::int64_t> bankrupt_firms_;
    std::map<std::string,std::int64_t> completed_liquidations_;
    std::map<std::string,People> regional_food_grievance_;
    int bank_interest_annual_ppm_{}; // zero until historically configured
    std::map<std::string,Money> bank_interest_fraction_;
    std::map<std::string,FinancialLedger> foreign_ledgers_;
    std::set<std::pair<std::string,std::string>> foreign_holders_;
    std::map<std::string,Reparation> reparations_;
    std::map<std::string,ProductionFacility> facilities_;
    std::map<std::int64_t,std::map<std::string,Quantity>> scheduled_site_repairs_;
    std::map<std::pair<std::string,std::string>, MarketQuote> markets_;
    std::map<std::pair<std::string,std::string>,Quantity> previous_daily_unmet_;
    std::int64_t last_positive_daily_unmet_day_{-1};
    std::map<Id, Quantity> household_output_;
    std::map<std::pair<Id,std::string>, Quantity> household_consumed_;
    std::map<std::string, Id> person_anchors_;
    std::map<std::string,PoliticalCharacter> p1_characters_;
    std::map<std::string,std::string> p1_favorites_;
    std::set<std::string> p1_player_countries_;
    std::map<std::string,PoliticalAgenda> p1_political_agendas_;
    std::map<std::string,P1PoliticalMandate> p1_mandates_;
    std::map<std::string,P1PoliticalEvent> p1_political_events_;
    std::map<std::string,P1Lobby> p1_lobbies_;
    std::map<Id, People> anchor_counts_;
    std::set<std::pair<std::string,std::string>> ballot_ids_;
    std::map<std::string,std::map<std::string,People>> ballot_votes_;
    std::set<std::string> interest_groups_;
    std::map<std::pair<Id,std::string>, People> membership_;
    // P3: POP political attributes are preferences over existing real
    // people, never an independent count or financial account.
    std::map<Id,P3Attitude> p3_attitudes_;
    // Legal cultural matching uses existing Phase B POP culture/religion
    // strings; these are source-qualified trait relations, not headcounts.
    std::map<std::string,P2CultureTraits> p2_cultures_;
    std::map<std::string,P2ReligionTraits> p2_religions_;
    std::map<std::string,P2NationalIdentity> p2_national_identities_;
    std::set<std::string> p2_emancipation_due_; // transient within one staged day
    std::map<std::pair<std::string,std::string>,P3Group> p3_groups_;
    // Optional legal/leadership ideology selections; separate versioned
    // snapshot extension preserves the old P3 group record byte layout.
    std::map<std::pair<std::string,std::string>,std::vector<std::string>>
        p3_ideology_overrides_;
    std::map<std::pair<std::string,std::string>,std::string>
        p3_leader_ideologies_;
    std::map<std::string,P3Movement> p3_movements_;
    std::map<std::string,P3MovementType> p3_movement_types_;
    std::map<std::string,std::int32_t> p3_movement_calm_days_;
    std::int64_t p3_last_reaction_day_{-1};
    std::map<std::string,P5Crisis> p5_crises_;
    std::map<std::string,P5RevolutionPreparation> p5_revolution_preparations_;
    // Political capital is a reference into the existing C sovereignty map.
    std::map<std::string,std::string> p5_capitals_;
    std::vector<P5CollectiveAction> p5_actions_;
    std::set<std::string> p5_action_ids_; // derived from action journal
    std::vector<P5Settlement> p5_settlements_;
    // Only evidence of real C military control, not duplicate ownership.
    std::map<std::string,std::set<std::string>> p5_control_evidence_;
    std::map<std::int64_t,std::vector<P5ControlReconciliation>>
        p5_scheduled_control_reconciliation_;
    // P5-G campaign information is stored only as political references.
    // Lasting armed strength, physical stocks and land titles remain in C.
    std::map<std::string,P5GuerrillaCampaign> p5_guerrilla_campaigns_;
    std::vector<P5GuerrillaIncident> p5_guerrilla_incidents_;
    std::vector<P5GuerrillaOutcome> p5_guerrilla_outcomes_;
    std::set<std::string> p5_guerrilla_incident_ids_; // derived index
    std::map<std::int64_t,std::vector<P5GuerrillaAccessEffect>>
        p5_guerrilla_effect_due_;
    std::map<std::string,std::vector<P5GuerrillaAccessEffect>>
        p5_guerrilla_effect_active_;
    std::map<std::string,std::int32_t> p5_guerrilla_region_penalty_ppm_;
    std::map<std::int64_t,std::set<std::string>>
        p5_guerrilla_review_due_; // reconstructed from active campaign
    std::map<std::int64_t,std::map<Id,People>> p5_scheduled_daily_strikes_;
    std::map<Id,People> p5_active_daily_strikes_;
    std::map<Id, People> participation_this_month_, strike_active_;
    std::map<std::int64_t,std::map<Id,People>> scheduled_strikes_;
    std::map<std::string, GovernmentState> governments_;
    // P1 stores constitutional choices and coalition identity only.
    std::optional<aggregate::Nation> aggregate_;
    std::map<std::string,Cabinet> cabinets_;
    std::set<std::string> retired_candidates_;
    void reconcile_cabinet_residents();
    using OfficeKey=std::pair<std::string,std::string>;
    std::map<std::int64_t,std::map<OfficeKey,Appointment>> appointments_;
    [[nodiscard]] bool ministry_enabled(const std::string&,const Portfolio&)const;
    [[nodiscard]] bool cabinet_candidate(const std::string&,const std::string&)const;
    [[nodiscard]] MinisterChoice rate_candidate(const std::string&,const Portfolio&,
                                                 const std::string&)const;
    std::set<OfficeKey> independent_,usable_studies_;
    std::map<std::int64_t,std::map<OfficeKey,DepartmentOrder>> department_orders_;
    std::map<std::string,Career> careers_;
    std::int64_t last_career_day_{-1};
    void initialize_careers(const std::string&);
    void migrate_departments();
    void change_trait(const std::string&,const std::string&,bool);
    [[nodiscard]] bool has_trait(const std::string&,std::string_view)const;
    [[nodiscard]] bool policy_active(const std::string&,const Portfolio&)const;
    [[nodiscard]] bool permits_department(const std::string&,const Portfolio&)const;
    [[nodiscard]] std::string responsible(const std::string&,const Portfolio&)const;
    [[nodiscard]] std::string official(const std::string&,const Portfolio&)const;
    [[nodiscard]] int office_bonus(const std::string&,const Portfolio&)const;
    [[nodiscard]] int administrative_adjustment(const std::string&,const Portfolio&)const;
    [[nodiscard]] int cabinet_penalty(const std::string&,const std::string& office={},
                                     const std::string& person={})const;
    [[nodiscard]] People service_targets(const std::string&,P1InstitutionKind,
                                         const std::string& region={})const;
    [[nodiscard]] std::map<std::string,People> service_population(
        const std::string&,P1InstitutionKind)const;
    [[nodiscard]] std::int64_t service_effect(const std::string&,const Portfolio&,
                                             std::string_view,int)const;
    [[nodiscard]] std::string describe_traits(const std::string&)const;
    [[nodiscard]] std::string describe_effects(const std::string&,const Portfolio&,
                                              const std::string&)const;
    [[nodiscard]] int service_operation(const std::string&,P1InstitutionKind,
                                        MinistryView* view=nullptr)const;
    [[nodiscard]] bool cabinet_locked(const std::string&)const;
    void refresh_cabinet(const std::string&,bool reform);
    void validate_cabinets()const;
    std::map<std::string,P1Constitution> p1_constitutions_;
    std::map<std::string,P1Coalition> p1_coalitions_;
    // One procedural marker per unseated cabinet; not a new legislature.
    std::map<std::string,std::int64_t> p1_lost_confidence_;
    std::map<std::string,P1Institution> p1_institutions_;
    // Derived Bureaucracy inputs, not a separately spendable resource.
    std::vector<P1ValueAddedEvent> p1_value_added_;
    std::map<std::string,bool> p1_incorporation_;
    std::map<std::string,P1OfficeEvidence> p1_offices_;
    std::map<std::string,std::pair<std::int64_t,std::int32_t>>
        p1_office_consumed_; // last operating day whose inputs were settled
    std::map<std::string,P1OfficeInputs> p1_office_input_fraction_;
    std::map<std::string,std::uint32_t> p1_public_building_levels_;
    std::map<std::string,P1CommanderEvidence> p1_commanders_;
    // Elected decrees and interest-group measures are policy identities, not
    // stocks of Authority. Their continuing usage is derived when queried.
    std::map<std::string,P1Mandate> p1_active_mandates_;
    std::map<std::int64_t,std::vector<P1MandateChange>> p1_pending_mandates_;
    // Source-qualified prestige/recognition observations, not an alternative
    // GDP, manpower, treasury or diplomatic influence ledger.
    std::map<std::string,P1StandingEvidence> p1_standing_;
    // Actual commissioned hull identity and sourced ratings; a ship must be
    // crewed by a real existing C military unit/POP, not synthetic seamen.
    std::map<std::string,P1NavalHull> p1_naval_hulls_;
    std::map<std::string,P1ArmyRating> p1_army_ratings_;
    std::set<std::string> p1_verified_navies_;
    std::map<std::int64_t,std::map<std::string,P1GovernmentChange>> p1_pending_;
    // P4 party relationships are many-to-many; political headcount stays in
    // P3 memberships and the national chamber still uses country_elections_.
    std::map<std::string,P4Party> p4_parties_;
    std::map<std::string,P4PartyIdentity> p4_party_identities_;
    std::map<std::pair<std::string,std::string>,P4OfficialAffiliation>
        p4_official_affiliations_;
    std::map<std::pair<std::string,std::string>,P4Campaign> p4_campaigns_;
    std::map<std::pair<std::string,std::string>,int> p4_affinities_;
    std::map<std::string,P4Contest> p4_contests_;
    std::map<std::pair<std::string,std::string>,
             std::vector<std::string>> p4_nominations_;
    std::map<std::pair<std::string,std::string>,P4PersonTerm> p4_person_terms_;
    std::map<std::string,P4Result> p4_nonparliament_results_;
    std::vector<P4Result> p4_history_; // immutable election audit
    std::map<std::int64_t,std::vector<P4TermAmendment>> p4_amendments_;
    std::map<std::int64_t,std::set<std::string>> p4_due_days_; // derived index
    // P2 authoritative legal choices + amendments; historical originals stay
    // readable and all current economic/POP/office effects remain downstream.
    std::map<std::string,P2BaseLaw> p2_laws_;
    std::map<std::tuple<std::string,std::string,std::string>,std::string> p2_active_base_;
    std::map<std::string,P2Amendment> p2_amendments_;
    std::set<std::string> p2_active_amendments_;
    std::map<std::string,P2Bill> p2_bills_;
    std::map<std::string,P2Enactment> p2_enactments_;
    std::map<std::string,P2Assent> p2_assents_;
    // Derived from live assent records. Day -1 is initial Stage9 evaluation.
    std::map<std::int64_t,std::set<std::string>> p2_assent_due_;
    std::map<std::string,P1LegislativePowers> p1_legislative_powers_;
    std::map<std::string,std::int64_t> p2_retry_after_;
    std::map<std::int64_t,std::set<std::string>> p2_review_due_; // derived
    std::map<std::string,std::string> p2_upper_chambers_;
    std::map<std::string,P2ChamberDecision> p2_chamber_decisions_;
    std::map<std::string,P2GroupDemand> p2_group_demands_;
    std::map<std::string,std::vector<P2NegotiatedAmendment>> p2_negotiated_;
    struct P2NegotiatedSponsorEffects {
        std::int64_t strength_ppm{},government_approval{};
    };
    // Derived from actual enacted negotiations only. Never serialized or
    // rebuilt per group/clout/approval query.
    std::map<std::pair<std::string,std::string>,P2NegotiatedSponsorEffects>
        p2_negotiated_sponsor_effects_;
    std::set<std::string> p2_negotiation_watch_; // derived from submitted bills
    std::vector<P2LawEvent> p2_history_;
    std::map<std::int64_t,std::set<std::string>> p2_due_; // derived from P2 bills
    std::map<std::int64_t, std::vector<CabinetChange>> scheduled_cabinets_;
    std::map<std::string, Shipment> shipments_;
    std::set<std::string> tracked_goods_;
    std::map<std::string, std::string> sovereignty_, military_control_;
    std::map<std::int64_t, bool> scheduled_conscription_;
    std::map<std::int64_t, int> scheduled_income_tax_; // legacy-only world
    int income_tax_ppm_{100'000};
    // Country-scoped tax policies and treasury identities only; country cash,
    // loans and spending remain authoritative in the C financial ledger.
    std::map<std::string,int> country_income_tax_;
    std::map<std::string,WageTaxLevel> country_wage_tax_levels_;
    std::map<std::string,GovernmentWageLevel> country_government_wage_levels_;
    std::map<std::string,std::vector<std::tuple<std::int64_t,Money,Money>>> country_operating_samples_;
    std::set<std::string> civilian_spending_cap_grants_;
    std::map<std::string,Money> civilian_spending_caps_;
    std::map<std::string,std::pair<std::int64_t,Money>> pending_civilian_spending_caps_;
    std::map<std::int64_t,std::map<std::string,int>> scheduled_country_income_tax_;
    std::map<std::string,std::string> country_treasuries_;
    std::map<std::string,Money> country_base_minting_;
    bool conscription_enabled_{true};
    std::map<std::int64_t, int> scheduled_voting_age_;
    ElectionResult last_election_;
    // Append-only save extension; absent in authentic Phase C legacy payloads.
    std::map<std::string,ElectionResult> country_elections_;
    std::map<std::string,std::int64_t> country_election_months_;
    phaseb::DemographyRules demographic_rules_;
    std::vector<std::string> events_;
    std::uint64_t commit_id_{};
    std::uint64_t sequence_{};
    int stage_{-1}, voting_age_years_{21};
    bool election_this_month_{}, demography_enabled_{};

    // Exact nonnegative fraction comparison using Euclid/continued fractions:
    // no 128-bit GNU extension, overflow or floating-point ties (MSVC friendly).
    void p1_check_coalition(const P1Coalition&)const;
    [[nodiscard]] static int p1_percent(People,People);
    [[nodiscard]] static std::int32_t p3_fraction(People,People);
    [[nodiscard]] static People p4_scaled(People,People,People);
    void p4_rebuild_due_index();
    void p4_record_elected_persons(const P4Result&);
    void p5_guerrilla_rebuild_indexes();
    static bool p2_valid_clause(const P2Clause&);
    void p2_validate_clauses(
        const std::string&,const std::vector<P2Clause>&)const;
    using P2BaseSlot=std::tuple<std::string,std::string,std::string>;
    static P2BaseSlot p2_semantic_base_slot(const P2BaseLaw&);
    void p2_validate_base(const P2BaseLaw&,bool check_active_conflicts=true)const;
    void p2_check_amendment(const P2Amendment&)const;
    void p2_sync_country_rules(
        const std::string&,const std::vector<P2ElectionTransition>&,
        std::int64_t);
    void p2_rebuild_due_index();
    void p2_rebuild_negotiated_sponsor_effects();
    [[nodiscard]] std::int64_t p2_active_national_enactment_points(
        const std::string&,const char*,const char*)const;
    [[nodiscard]] std::int64_t p2_austrian_enactment_modifier_ppm(
        const std::string&,const char*)const;
    [[nodiscard]] std::int64_t p2_scaled_new_review_days(
        const std::string&,std::int64_t)const;
    void p2_rebuild_review_due_index();
    static std::int64_t p2_assent_due_key(const P2Assent&);
    void p2_unschedule_assent(const std::string&);
    void p2_rebuild_assent_due_index();
    static int compare_nonnegative_ratios(std::uint64_t a, std::uint64_t b,
                                          std::uint64_t c, std::uint64_t d) {
        ensure(b != 0 && d != 0, "zero election divisor");
        int direction = 1;
        for (;;) {
            const auto qa = a / b, qc = c / d;
            if (qa != qc) return (qa > qc ? 1 : -1) * direction;
            a %= b; c %= d;
            if (a == 0 || c == 0) {
                if (a == c) return 0;
                return (a == 0 ? -1 : 1) * direction;
            }
            std::swap(a, b);
            std::swap(c, d);
            direction = -direction;
        }
    }
    void p1_observe_value_added(
        const std::string&,const std::string&,
        const std::vector<std::pair<std::string,Quantity>>&,
        const std::vector<std::pair<std::string,Quantity>>&,
        Money service_output=0);
    static std::string security_account(const std::string& who, const std::string& asset) {
        return who + ":security:" + asset;
    }
    void ensure_security_account(const std::string& who, const std::string& asset) {
        if (security_accounts_.insert({who, asset}).second)
            money_.add_account(security_account(who, asset), who, AccountType::asset);
    }
    void collect_market_grievances() {
        for(const auto& [key,m]:markets_) {
            const auto& [region,good]=key;
            if(good=="food"&&m.unmet>0) {
                regional_food_grievance_[region]=phaseb::add_checked(
                    regional_food_grievance_[region],m.unmet);
                events_.push_back("observed-food-shortage");
            }
        }
    }
    void reprice_markets() {
        for(auto& [key,m]:markets_) {
            (void)key;
            if(m.unmet>0) {
                const Money step=std::max<Money>(1,m.price/10);
                m.price=std::min(m.ceiling,phaseb::add_checked(m.price,step));
            } else if(m.solvent_demand>0 && m.delivered==m.solvent_demand &&
                      m.stock_offered>m.solvent_demand+m.target_stock) {
                const Money step=std::max<Money>(1,m.price/10);
                m.price=std::max(m.floor,m.price-step);
            }
        }
    }
    [[nodiscard]] const ElectionResult& legislature_for(
            const std::string& country) const {
        const auto it=country_elections_.find(country);
        if(it!=country_elections_.end())return it->second;
        ensure(!p1_constitutions_.contains(country),
               "P1 constitutional law needs the country's own election");
        // Legacy single-legislature fixtures retain their original meaning.
        // Once a modern country-specific election exists, other nations must
        // have their OWN election rather than reuse a neighbour's seats.
        ensure(country_elections_.empty(),
               "missing country-specific legislative election");
        return last_election_;
    }
    [[nodiscard]] People coalition_seats(
            const std::vector<std::string>& party_ids,
            const ElectionResult& legislature) const {
        std::set<std::string> unique;
        People total=0;
        for(const auto& party:party_ids) {
            ensure(unique.insert(party).second&&
                   legislature.seats.contains(party),
                   "duplicate or unknown national coalition party");
            total=phaseb::add_checked(total,legislature.seats.at(party));
        }
        return total;
    }
    void register_financial_actor(const std::string& who) {
        register_typed(EntityKind::actor,who);
        actors_.insert(who);
        for (const auto& [suffix, type] : std::array<std::pair<std::string, AccountType>, 7>{{
            {"cash", AccountType::asset}, {"capital", AccountType::equity},
            {"revenue", AccountType::revenue}, {"expense", AccountType::expense},
            {"debt", AccountType::liability},
            {"reparations_payable", AccountType::liability},
            {"reparations_receivable", AccountType::asset}}}) {
            money_.add_account(account(who, suffix), who, type);
        }
    }
    TypedEntityId register_typed(EntityKind kind,const std::string& name) {
        ensure(!name.empty()&&!typed_entities_.contains({kind,name}),"duplicate typed entity");
        const TypedEntityId id{kind,next_typed_id_++};
        typed_entities_[{kind,name}]=id;
        typed_active_ids_[id.id]=kind;
        return id;
    }
    static std::string fx_bank(const std::string& c,const std::string& k){
        return "FXBANK:"+c+":"+k;
    }
    static std::string fx_acc(const std::string& owner,const std::string& c,const std::string& k){
        return "FX:"+c+":"+owner+":"+k;
    }
    void ensure_fx_ledger(const std::string& currency){
        if(foreign_ledgers_.contains(currency))return;
        FinancialLedger l;
        l.add_account(fx_bank(currency,"reserves"),"FXBANK:"+currency,AccountType::asset);
        l.add_account(fx_bank(currency,"deposit"),"FXBANK:"+currency,AccountType::liability);
        foreign_ledgers_.emplace(currency,std::move(l));
    }
    void ensure_fx_account(const std::string& owner,const std::string& currency){
        ensure(actors_.contains(owner),"unknown currency account owner");
        ensure_fx_ledger(currency);
        if(foreign_holders_.insert({owner,currency}).second){
            auto& l=foreign_ledgers_.at(currency);
            l.add_account(fx_acc(owner,currency,"cash"),owner,AccountType::asset);
            l.add_account(fx_acc(owner,currency,"capital"),owner,AccountType::equity);
        }
    }
    static std::string account(const std::string& who, const std::string& suffix) {
        return who + ":" + suffix;
    }
    std::string unique(const char* kind) {
        return std::string(kind) + ":" + std::to_string(month()) + ":" + std::to_string(++sequence_);
    }
    void require_stage(std::initializer_list<int> accepted) const {
        for (int s : accepted) if (s == stage_) return;
        throw std::logic_error("event submitted in wrong stage");
    }
    [[nodiscard]] People employed_by(const std::string& who,
                                     std::string_view region={}) const {
        People n = 0;
        for (const auto& [id, job] : people_.jobs()) {
            if (job.employer == who &&
                (region.empty() || people_.demographic(people_.slice(id).key.demographic).region==region)) {
                const People unavailable = currently_striking(id);
                ensure(unavailable<=job.count, "strike exceeds employment");
                n = phaseb::add_checked(n, job.count-unavailable);
            }
        }
        return n;
    }
    [[nodiscard]] bool national_income_tax_rate_permitted(
            const std::string& country,int ppm) const {
        const auto lower=p2_rule(country,country,
                                 P2ClauseKind::income_tax_min_ppm).value_or(0);
        const auto upper=p2_rule(country,country,
                                 P2ClauseKind::income_tax_max_ppm).value_or(1'000'000);
        return ppm>=lower&&ppm<=upper;
    }
    void apply_calendar_month_tax_orders() {
        const auto orders=scheduled_country_income_tax_.find(month());
        if(orders==scheduled_country_income_tax_.end())return;
        for(const auto& [country,ppm]:orders->second) {
            ensure(governments_.contains(country),
                   "country tax effective without government");
            if(national_income_tax_rate_permitted(country,ppm)) {
                country_income_tax_[country]=ppm;
                country_wage_tax_levels_.erase(country);
            } else
                events_.push_back("country-tax-order-invalidated:"+country);
        }
        scheduled_country_income_tax_.erase(orders);
    }
    void open_month(bool apply_country_tax_orders=true) {
        resources_.clear_month();
        phase_d_reservation_mode_=false;
        paid_staff_this_month_.clear();
        for(auto& [key,svc]:public_institutions_) {(void)key;svc.provided=0;}
        if(auto law=scheduled_public_healthcare_.find(month());
           law!=scheduled_public_healthcare_.end()){
            healthcare_right_=law->second;
            scheduled_public_healthcare_.erase(law);
        }
        for(auto& [id,t]:reparations_) {
            (void)id;
            if(!t.recognized&&t.effective_month<=month()){
                money_.post({unique("reparation-liability"),"treaty creates payable and receivable",{
                    {account(t.payer,"expense"),t.total,0},
                    {account(t.payer,"reparations_payable"),0,t.total},
                    {account(t.recipient,"reparations_receivable"),t.total,0},
                    {account(t.recipient,"revenue"),0,t.total}}});
                t.recognized=true;
            }
        }
        if(auto pending=scheduled_site_repairs_.find(month());
           pending!=scheduled_site_repairs_.end()){
            for(const auto& [id,n]:pending->second){
                auto& site=facilities_.at(id);
                ensure(n<=site.damaged,"rebuild exceeds war damage");
                site.damaged-=n;
            }
            scheduled_site_repairs_.erase(pending);
        }
        household_output_.clear();
        household_consumed_.clear();
        for(auto& [key,m]:markets_) {
            (void)key;
            m.solvent_demand=0;m.delivered=0;m.unmet=0;m.stock_offered=0;
        }
        participation_this_month_.clear();
        strike_active_.clear();
        if(auto strikers=scheduled_strikes_.find(month());strikers!=scheduled_strikes_.end()){
            strike_active_=strikers->second;
            scheduled_strikes_.erase(strikers);
        }
        if (auto pending=scheduled_cabinets_.find(month()); pending!=scheduled_cabinets_.end()) {
            for (const auto& c : pending->second) {
                auto& g=governments_.at(c.country);
                if (c.replace_head) g.head_of_state=c.new_head;
                if (c.replace_prime) g.prime_minister=c.new_prime_minister;
                ++g.revision;
            }
            scheduled_cabinets_.erase(pending);
        }
        auto it = scheduled_voting_age_.find(month());
        if (it != scheduled_voting_age_.end()) {
            voting_age_years_ = it->second;
            scheduled_voting_age_.erase(it);
        }
        if (auto c = scheduled_conscription_.find(month()); c != scheduled_conscription_.end()) {
            conscription_enabled_ = c->second;
            scheduled_conscription_.erase(c);
        }
        if (auto t=scheduled_income_tax_.find(month());t!=scheduled_income_tax_.end()) {
            // No constitutional country ever reads this global legacy change.
            ensure(governments_.empty(),"global income tax in multi-country world");
            income_tax_ppm_=t->second;
            scheduled_income_tax_.erase(t);
        }
        if(apply_country_tax_orders)apply_calendar_month_tax_orders();
        for(auto it=pending_civilian_spending_caps_.begin();
            it!=pending_civilian_spending_caps_.end();) {
            if(it->second.first!=month()) { ++it; continue; }
            civilian_spending_caps_[it->first]=it->second.second;
            events_.push_back("civilian-spending-cap-effective:"+it->first);
            it=pending_civilian_spending_caps_.erase(it);
        }
        for (auto& [key, cargo] : shipments_) {
            (void)key;
            if (cargo.delivered || cargo.arrival_month > month()) continue;
            auto transit = InventoryKey{"TRANSIT:" + cargo.id, "in_transit", cargo.good};
            if (cargo.loss) goods_.consume(transit, cargo.loss);
            const Quantity delivered = cargo.quantity - cargo.loss;
            if (delivered) goods_.transfer(transit, {cargo.to, cargo.destination, cargo.good}, delivered);
            cargo.delivered = true;
            events_.push_back("cargo-arrival");
        }
    }
    // Phase B's autonomous population dynamics is allowed only as part of the
    // same staging world. Full-slice active military transitions are reconciled.
    // Ambiguous partial military allocations fail rather than duplicating people.
    void sync_service_transitions(std::size_t begin) {
        const auto& log = people_.events();
        for (std::size_t i = begin; i < log.size(); ++i) {
            const auto& e = log[i];
            if (!e.from || e.from == e.to || !e.count) continue;
            People n = assigned(e.from);
            if (!n) continue;
            ensure(n >= e.count, "ambiguous military demographic allocation");
            for (auto& [unit, rows] : units_) {
                auto it = rows.find(e.from);
                if (it == rows.end()) continue;
                const People moving = std::min(it->second, e.count);
                it->second -= moving;
                if (!it->second) rows.erase(it);
                if (e.to && moving && people_.has_slice(e.to) &&
                    people_.demographic(people_.slice(e.to).key.demographic).service ==
                        phaseb::Service::active)
                    rows[e.to] = phaseb::add_checked(rows[e.to], moving);
                break;
            }
        }
    }
};
} // namespace vic25::phasec

#include "vic25/phase_c_p1_impl.hpp"
#include "vic25/phase_c_departments_impl.hpp"
#include "vic25/phase_c_service_coverage_impl.hpp"
#include "vic25/phase_c_cabinet_impl.hpp"
#include "vic25/phase_c_judiciary_impl.hpp"
#include "vic25/phase_c_p1_capacities_impl.hpp"
#include "vic25/phase_c_p1_power_projection_impl.hpp"
#include "vic25/phase_c_p1_goods_prestige_impl.hpp"
#include "vic25/phase_c_p1_bureaucracy_impl.hpp"
#include "vic25/phase_c_economic_statistics_impl.hpp"
#include "vic25/phase_c_p4_impl.hpp"
#include "vic25/phase_c_p4_personal_impl.hpp"
#include "vic25/phase_c_p4_campaign_impl.hpp"
#include "vic25/phase_c_p2_impl.hpp"
#include "vic25/phase_c_p2_advanced_impl.hpp"
#include "vic25/phase_c_p2_enactment_impl.hpp"
#include "vic25/phase_c_p2_separation_impl.hpp"
#include "vic25/phase_c_p2_constitution_impl.hpp"
#include "vic25/phase_c_politics_identity_impl.hpp"
#include "vic25/phase_c_p3_impl.hpp"
#include "vic25/phase_c_p3_autonomous_impl.hpp"
#include "vic25/phase_c_p5_impl.hpp"
#include "vic25/phase_c_p5_revolution_impl.hpp"
#include "vic25/phase_c_characters_impl.hpp"
#include "vic25/phase_c_political_ai_impl.hpp"
#include "vic25/phase_c_political_policy_impl.hpp"
#include "vic25/phase_c_p5_guerrilla_impl.hpp"
