#pragma once
// Three-step law progress; C/P3 political support is the source of probability,
// while existing P2/P4 chambers retain the final legal vote and law effects.
namespace vic25::phasec {
// General options in the two-state campaign. Special national variants
// keep their own scenario prerequisites. Direction is used only for ministers
// with an authored reform/traditional outlook and no explicit preference.
struct SocialStatute {
    const char* domain;
    const char* choice;
    int direction;
    const char* study{};
};
inline constexpr SocialStatute social_statutes[]{
    {"citizenship","ethnostate",-3,"nationalism"},
    {"citizenship","subjecthood",-1},
    {"citizenship","national_supremacy",-2},
    {"citizenship","racial_segregation",0},
    {"citizenship","cultural_exclusion",1},
    {"citizenship","multicultural",2,"human_rights"},
    {"church_and_state","state_religion",-1},
    {"church_and_state","freedom_of_conscience",0,"rationalism"},
    {"church_and_state","total_separation",1,"empiricism"},
    {"church_and_state","state_atheism",2,"empiricism"},
    {"migration","closed_borders",-1},
    {"migration","migration_controls",0},
    {"migration","no_migration_controls",1}
};
inline const SocialStatute* social_statute(std::string_view domain,std::string_view choice){
    for(const auto& statute:social_statutes)
        if(domain==statute.domain&&choice==statute.choice)return &statute;
    return nullptr;
}

inline std::int64_t IntegratedWorld::p2_active_national_enactment_points(
        const std::string& country,const char* id,const char* key)const {
    if(!p2_active_amendments_.contains(id))return 0;
    const auto& amendment=p2_amendments_.at(id);
    const auto& parent=p2_laws_.at(amendment.law_id);
    const auto* source=p2_catalog_amendment(id);
    if(parent.country!=country||parent.tier==P2NormTier::local_ordinance||
       (!parent.scope.empty()&&parent.scope!="national")||
       !p2_is_active_base(amendment.law_id)||
       !politics::catalogue().has(parent.domain,parent.base_choice)||
       !source||!p2_catalog_amendment_applies(*source,parent.base_choice)||
       (!source->possible_country_tags.empty()&&
        !p2_catalog_list_contains(source->possible_country_tags,country)))
        return 0;
    return static_cast<std::int64_t>(std::llround(
        p2_catalog_raw_modifier(id,key)*1'000'000.0));
}
inline std::int64_t IntegratedWorld::p2_austrian_enactment_modifier_ppm(
        const std::string& country,const char* key)const {
    std::int64_t total=0;
    for(const auto* amendment:{
            "amendment_geheime_staatskonferenz_metternich",
            "amendment_geheime_staatskonferenz_kolowrat",
            "amendment_geheime_staatskonferenz"})
        total=phaseb::add_checked(total,
            p2_active_national_enactment_points(country,amendment,key));
    return total;
}
inline std::int64_t IntegratedWorld::p2_scaled_new_review_days(
        const std::string& country,std::int64_t days)const {
    // The original game's 1.13.9 notes document speed (not duration)
    // multipliers and a 10% speed floor. VIC2.5 adapts this to its existing
    // fixed checkpoint scheduler by taking the reciprocal, rounded up to a
    // full day. This is not a claim about the original engine's rounding.
    // Read active law only when scheduling a new interval: the persisted due
    // date and its day-dependent roll must not be rebased after law changes.
    const auto speed=std::max<std::int64_t>(100'000,phaseb::add_checked(
        1'000'000,p2_austrian_enactment_modifier_ppm(
            country,"country_law_enactment_speed_mult")));
    const auto scaled=phaseb::mul_checked(days,1'000'000);
    return scaled/speed+(scaled%speed!=0);
}
inline bool IntegratedWorld::p2_has_review_due(std::int64_t day)const {
    return p2_review_due_.contains(day);
}
inline bool IntegratedWorld::p2_enactment_ready(const std::string& id)const {
    const auto it=p2_enactments_.find(id);
    return it==p2_enactments_.end()||it->second.ready; // legacy saves
}
inline void IntegratedWorld::p2_rebuild_review_due_index() {
    p2_review_due_.clear();
    for(const auto& [id,e]:p2_enactments_) {
        ensure(p2_bills_.contains(id)&&e.bill_id==id&&
               e.country==p2_bills_.at(id).country&&
               e.phase>=1&&e.phase<=4&&e.setbacks>=0&&
               e.setbacks<=3&&e.checks>=0,
               "P2 invalid saved enactment");
        if(!e.ready&&p2_bills_.at(id).status==P2BillStatus::submitted) {
            ensure(e.next_review_day>=0,"P2 pending enactment has no due day");
            p2_review_due_[e.next_review_day].insert(id);
        }
    }
}
inline void IntegratedWorld::p2_review_due(std::int64_t today) {
    require_stage({9});
    const auto it=p2_review_due_.find(today);
    if(it==p2_review_due_.end())return;
    const auto due=it->second;
    p2_review_due_.erase(it);
    for(const auto& id:due) {
        auto& e=p2_enactments_.at(id);
        auto& bill=p2_bills_.at(id);
        if(e.ready||bill.status!=P2BillStatus::submitted)continue;
        ensure(e.next_review_day==today&&e.last_review_day<today,
               "P2 enactment checkpoint replayed");
        const auto legit=p1_legitimacy(bill.country).score;
        const auto law_domain=bill.action==P2BillAction::enact_or_replace_base?
            bill.proposed_base.domain:
            p2_laws_.at(bill.action==P2BillAction::attach_amendment?
                bill.proposed_amendment.law_id:
                bill.action==P2BillAction::repeal_base?
                bill.target_id:p2_amendments_.at(bill.target_id).law_id).domain;
        const auto desired=bill.action==P2BillAction::enact_or_replace_base?
            bill.proposed_base.base_choice:std::string{};
        std::int64_t support=0,opposition=0,movement_activism=0;
        for(const auto& [key,group]:p3_groups_) {
            if(key.first!=bill.country||group.issue_domain!=law_domain)continue;
            const auto view=p3_group_view(key.first,key.second);
            const auto clout=static_cast<std::int64_t>(view.clout_ppm);
            // Distinguish committed, dissatisfied and indifferent groups
            // using the existing political approval and POP radicalism.
            const auto intensity=std::clamp<std::int64_t>(
                500'000+(50-view.approval)*10'000+
                view.radical_ppm/4,250'000,1'000'000);
            const auto& coalition=p1_coalitions_.at(bill.country);
            const bool governing=std::find(coalition.ruling_groups.begin(),
              coalition.ruling_groups.end(),key.second)!=coalition.ruling_groups.end();
            if(!desired.empty()&&p1_group_legal_preference(group)==desired) {
                if(governing)support+=clout*intensity/1'000'000;
            } else if(!p1_group_legal_preference(group).empty()&&
                      p1_group_legal_preference(group)!=desired)
                opposition+=clout*intensity/1'000'000;
        }
        for(const auto& [mid,m]:p3_movements_) {
            if(!m.active||m.country!=bill.country||
               m.issue_domain!=law_domain)continue;
            const auto view=p3_movement_view(mid);
            if((!desired.empty()&&m.desired_choice==desired)||
               (desired.empty()&&m.goal==P3MovementGoal::legal_reform)) {
                support+=view.support_ppm;
                movement_activism=std::max<std::int64_t>(
                    movement_activism,view.activism_ppm);
            } else opposition+=view.support_ppm;
        }
        // Where the aggregate scenario has no organised campaign on either
        // side, use the sitting cabinet and affected population. Never count
        // this proxy on top of organised P3 support or opposition.
        if(aggregate_&&bill.country=="A"&&!support&&!opposition&&has_cabinet(bill.country)){
            const auto current=p2_selected_law(bill.country,law_domain).value_or("");
            const auto choice=politics::bare_law(desired);
            if(const auto* target=social_statute(law_domain,choice)){
                const auto* prior=social_statute(law_domain,current);
                const int shift=target->direction-(prior?prior->direction:0);
                std::int64_t backers=0,critics=0,weight=0;
                for(const auto& [office,person]:cabinets_.at(bill.country).ministers){
                    if(!cabinet_candidate(bill.country,person))continue;
                    const auto& profile=p1_characters_.at(person);
                    const auto preference=profile.law_preferences.find(law_domain);
                    const int stance=preference!=profile.law_preferences.end()?
                        (politics::bare_law(preference->second)==choice?1:-1):
                        profile.ideology=="reform"?shift:profile.ideology=="traditional"?-shift:0;
                    const int votes=office=="interior"||(law_domain=="migration"&&office=="foreign")?2:1;
                    weight+=votes;
                    if(stance>0)backers+=votes;
                    if(stance<0)critics+=votes;
                }
                if(weight){
                    support+=600'000*backers/weight;
                    opposition+=300'000*critics/weight;
                }
                // Migration controls affect the border only. Vacancies and
                // unemployed residents exert opposing pressure on entry.
                if(law_domain=="migration"){
                    const auto& nation=*aggregate_;
                    const auto vacancies=nation.states[0].vacant+nation.states[1].vacant;
                    const auto unemployed=nation.jobless(people_,0)+nation.jobless(people_,1);
                    if(vacancies+unemployed>0){
                        support+=250'000*(shift>0?vacancies:unemployed)/(vacancies+unemployed);
                        opposition+=150'000*(shift>0?unemployed:vacancies)/(vacancies+unemployed);
                    }
                }else{
                    std::int64_t affected=0,observed=0;
                    for(const auto& [pop,row]:people_.slices()){
                        const auto view=p2_acceptance(bill.country,pop);
                        if(!view)continue;
                        observed+=row.count;
                        if(view->score<80)affected+=row.count;
                    }
                    if(observed&&shift){
                        const auto pressure=250'000*affected/observed;
                        if(shift>0)support+=pressure;
                        else opposition+=pressure;
                    }
                }
            }
        }
        e.last_review_day=today;
        if(legit<25&&movement_activism<250'000) {
            e.next_review_day=today+7;
            p2_review_due_[e.next_review_day].insert(id);
            events_.push_back("p2-legitimacy-pauses-law:"+id);
            continue;
        }
        // Favorites and the incumbent head can influence procedure only
        // through their existing, eligible PersonAnchor political identities.
        std::int64_t personal_modifier=0;
        const auto assess=[&](const std::string& id,int weight) {
            const auto it=p1_characters_.find(id);
            if(it==p1_characters_.end()||!it->second.active||
               it->second.politically_exiled||
               !p1_character_available(id))return;
            const auto stance=it->second.law_preferences.find(law_domain);
            if(stance==it->second.law_preferences.end())return;
            if(!desired.empty()&&stance->second==desired)
                personal_modifier+=weight;
            else personal_modifier-=weight;
        };
        assess(governments_.at(bill.country).head_of_state,20'000);
        if(const auto fav=p1_favorites_.find(bill.country);
           fav!=p1_favorites_.end())assess(fav->second,25'000);
        auto legal_success=p2_austrian_enactment_modifier_ppm(
            bill.country,"country_law_enactment_success_add");
        // These are four authored proposal-specific chances, not four flat
        // national bonuses and not changes to votes, assent or bill dates.
        if(bill.action==P2BillAction::enact_or_replace_base&&
           politics::bare_group(law_domain)=="distribution_of_power"&&
           politics::catalogue().has(law_domain,desired)) {
            const auto target=politics::bare_law(desired);
            const char* key=nullptr;
            if(target=="autocracy")
                key="country_enactment_success_chance_law_autocracy_add";
            else if(target=="oligarchy")
                key="country_enactment_success_chance_law_oligarchy_add";
            else if(target=="technocracy")
                key="country_enactment_success_chance_law_technocracy_add";
            else if(target=="anarchy")
                key="country_enactment_success_chance_law_anarchy_add";
            if(key)legal_success=phaseb::add_checked(legal_success,
                p2_active_national_enactment_points(
                    bill.country,"amendment_tradition_of_free_elections",key));
        }
        std::int64_t success=std::clamp<std::int64_t>(phaseb::add_checked(
            support+e.success_bonus_ppm+personal_modifier,legal_success),0,900'000);
        std::int64_t stall=std::clamp<std::int64_t>(
            opposition+e.setbacks*25'000,0,900'000);
        if(success+stall>1'000'000){
            const auto total=success+stall;
            success=success*1'000'000/total;
            stall=1'000'000-success;
        }
        const auto advance=std::clamp<std::int64_t>(
            2*success-stall,0,1'000'000-success-stall);
        std::uint64_t seed=14695981039346656037ULL;
        const auto key=e.country+":"+id+":"+std::to_string(today)+":"+
                       std::to_string(e.checks);
        for(const unsigned char ch:key){ seed^=ch;seed*=1099511628211ULL; }
        const auto roll=static_cast<std::int64_t>(seed%1'000'000);
        ++e.checks;
        if(success==0) {
            // 1.15 immediately fails reform of an entire government layout
            // at zero enactment chance; other laws suffer one setback.
            if(law_domain=="governance_principles"||
               law_domain=="distribution_of_power")
                e.setbacks=3;
            else ++e.setbacks;
            events_.push_back("p2-zero-success:"+id);
        } else if(roll<success) {
            if(e.phase==3) {
                e.phase=4;e.ready=true;e.next_review_day=-1;
                events_.push_back("p2-ready-for-chamber-vote:"+id);
                continue;
            }
            ++e.phase;
            events_.push_back("p2-phase-success:"+id);
        } else if(roll<success+advance) {
            e.success_bonus_ppm=std::min(500'000,e.success_bonus_ppm+50'000);
            events_.push_back("p2-advance-debate:"+id);
        } else if(roll<success+advance+stall) {
            e.success_bonus_ppm=std::max(-500'000,e.success_bonus_ppm-40'000);
            ++e.setbacks;
            events_.push_back("p2-stalled:"+id);
        } else {
            e.success_bonus_ppm=std::max(-500'000,e.success_bonus_ppm-10'000);
            events_.push_back("p2-debate:"+id);
        }
        if(e.setbacks>=3) {
            bill.status=P2BillStatus::rejected;
            e.next_review_day=-1;
            p2_retry_after_[e.law_key]=today+730;
            p2_negotiation_watch_.erase(id);
            events_.push_back("p2-rejected:"+id);
            continue;
        }
        const int days=law_domain=="governance_principles"?200:
           (law_domain=="distribution_of_power"||
            law_domain=="economic_system"||law_domain=="slavery")?150:100;
        // Victoria 3 thresholds: qualified 25..49 +50%, 90+ -25%,
        // with up to another -25% from unused national authority.
        const auto budget=p1_authority_budget(bill.country);
        const auto unused=budget.supply>0?
            std::clamp(budget.available*1000/budget.supply,0,1000):0;
        const int legitimacy_multiplier=legit>=90?750:
                                        legit<50?1500:1000;
        const auto period=days*legitimacy_multiplier/1000*
                          (1000-unused/4)/1000;
        e.next_review_day=today+std::clamp<std::int64_t>(
            p2_scaled_new_review_days(bill.country,period),30,300);
        p2_review_due_[e.next_review_day].insert(id);
    }
}
} // namespace vic25::phasec
