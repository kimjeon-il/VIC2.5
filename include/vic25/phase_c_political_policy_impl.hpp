#pragma once
// Authority is a national capacity view. Mandates reserve it while active;
// economic and foreign effects continue to belong to their native ledgers.
namespace vic25::phasec {
inline P1AuthorityBudget IntegratedWorld::p1_authority_budget(
        const std::string& country)const {
    // The existing P1 Capacity ledger remains the only Authority source.
    const auto flow=p1_authority_capacity(country);
    const auto supply=static_cast<std::int32_t>(
        std::clamp<std::int64_t>(flow.generated,0,2'000'000'000));
    const auto reserved=static_cast<std::int32_t>(
        std::clamp<std::int64_t>(flow.committed,0,2'000'000'000));
    return {country,supply,reserved,supply-reserved};
}
inline std::int32_t IntegratedWorld::p1_region_decree_bonus_ppm(
        const std::string& country,const std::string& region,
        P1DecreeKind type)const {
    // Real edicts modify only paid/staffed services or material-backed work.
    for(const auto& [id,mandate]:p1_mandates_) {
        (void)id;
        if(mandate.active&&mandate.kind==P1PoliticalMandateKind::regional_decree&&
           mandate.country==country&&mandate.target==region&&
           mandate.decree==type)
            return 200'000;
    }
    return 0;
}
inline int IntegratedWorld::p1_consumption_tax_authority_cost(
        const std::string& country,const std::string& good)const {
    const int base=canonical_consumption_tax_authority_cost(aggregate_&&good=="food"?"groceries":
                    aggregate_&&good=="fiber"?"fabric":
                    aggregate_&&good=="power"?"electricity":good);
    if(!base||!has_country_treasury(country))return 0;
    const auto law=p2_selected_law(country,"taxation");
    if(!law||!canonical_consumption_tax_ppm(*law,WageTaxLevel::medium))return 0;
    return (*law=="consumption_based_taxation"||*law=="law_consumption_based_taxation")?
        base/2:base;
}
inline int IntegratedWorld::p1_consumption_tax_rate(const std::string& country)const {
    if(!has_country_treasury(country))return 0;
    const auto law=p2_selected_law(country,"taxation");
    return law?canonical_consumption_tax_ppm(*law,
        country_wage_tax_level(country).value_or(WageTaxLevel::medium)):0;
}
inline std::map<std::string,P1ConsumptionTaxOption>
IntegratedWorld::p1_consumption_tax_choices(const std::string& country)const {
    std::map<std::string,P1ConsumptionTaxOption> options;
    if(!p1_consumption_tax_rate(country))return options;
    const auto budget=p1_authority_budget(country);
    if(aggregate_&&country=="A") {
        for(auto good:{"grain","fish","meat","wood","oil","clothes","power","food","fiber"}) {
            const auto index=std::find(aggregate::labels.begin(),aggregate::labels.end(),std::string_view(good));
            if(index==aggregate::labels.end()||!aggregate_->market[index-aggregate::labels.begin()].buy)continue;
            const int cost=p1_consumption_tax_authority_cost(country,good);
            if(cost)options.emplace(good,P1ConsumptionTaxOption{cost,false,budget.available>=cost});
        }
    }
    for(const auto& [key,quote]:markets_) {
        if(quote.floor==quote.ceiling)continue;
        const auto region=sovereignty_.find(key.first);
        if(region==sovereignty_.end()||region->second!=country)continue;
        const int cost=p1_consumption_tax_authority_cost(country,key.second);
        if(cost)options.try_emplace(key.second,P1ConsumptionTaxOption{cost,false,budget.available>=cost});
    }
    for(const auto& [id,m]:p1_mandates_) {
        (void)id;
        if(m.active&&m.country==country&&m.kind==P1PoliticalMandateKind::consumption_tax)
            options.insert_or_assign(m.target,P1ConsumptionTaxOption{
                p1_consumption_tax_authority_cost(country,m.target),true,false});
    }
    return options;
}
inline void IntegratedWorld::set_executive_consumption_tax(
        const std::string& country,const std::string& proposer,const std::string& good,
        bool active,std::int64_t today) {
    require_stage({9});
    ensure(has_country_treasury(country)&&country_tax_uses_direct_executive(country)&&
           executive_head(country)==proposer,"unauthorized consumption tax order");
    if(active) {
        p1_activate_mandate({unique("executive-consumption-tax"),country,good,
            P1PoliticalMandateKind::consumption_tax,P1DecreeKind::construction_drive,
            p1_consumption_tax_authority_cost(country,good)},today);
        return;
    }
    for(const auto& [id,m]:p1_mandates_)
        if(m.active&&m.country==country&&m.target==good&&
           m.kind==P1PoliticalMandateKind::consumption_tax) {
            p1_deactivate_mandate(id);return;
        }
    throw std::invalid_argument("no active consumption tax for selected good");
}
inline void IntegratedWorld::p1_activate_mandate(
        P1PoliticalMandate mandate,std::int64_t today) {
    require_stage({9});
    ensure(!mandate.id.empty()&&!mandate.country.empty()&&
           !mandate.target.empty()&&mandate.active&&
           !p1_mandates_.contains(mandate.id)&&
           p1_constitutions_.contains(mandate.country)&&
           today>=0&&
           mandate.authority_cost>=0&&mandate.authority_cost<=1000,
           "P1 invalid national authority mandate");
    if(mandate.kind==P1PoliticalMandateKind::bolster_movement||
       mandate.kind==P1PoliticalMandateKind::suppress_movement) {
        ensure(mandate.authority_cost==200&&
               p3_movements_.contains(mandate.target)&&
               p3_movements_.at(mandate.target).country==mandate.country&&
               p3_movements_.at(mandate.target).active,
               "P1 political movement order needs 200 authority and real movement");
    } else if(mandate.kind==P1PoliticalMandateKind::regional_decree) {
        ensure(sovereignty_.contains(mandate.target)&&
               sovereignty_.at(mandate.target)==mandate.country&&
               mandate.authority_cost==100&&
               static_cast<unsigned>(mandate.decree)<=
                 static_cast<unsigned>(P1DecreeKind::public_service_reach),
               "P1 decree needs a real region and 100 authority");
        for(const auto& [other_id,existing]:p1_mandates_) {
            (void)other_id;
            ensure(!existing.active||
                   existing.kind!=P1PoliticalMandateKind::regional_decree||
                   existing.country!=mandate.country||
                   existing.target!=mandate.target||
                   existing.decree!=mandate.decree,
                   "P1 regional edict of each kind cannot stack");
        }
    } else if(mandate.kind==P1PoliticalMandateKind::consumption_tax) {
        const int cost=p1_consumption_tax_authority_cost(mandate.country,mandate.target);
        const bool has_order=(aggregate_&&p1_consumption_tax_choices(mandate.country).contains(mandate.target))||
            std::any_of(markets_.begin(),markets_.end(),[&](const auto& row) {
            const auto& [key,quote]=row;
            return key.second==mandate.target&&quote.floor<quote.ceiling&&
                   quote.solvent_demand>0&&sovereignty_.contains(key.first)&&
                   sovereignty_.at(key.first)==mandate.country;
        });
        ensure(cost>0&&mandate.authority_cost==cost&&has_order,
               "P1 consumption tax requires a lawful good, actual buy orders and exact authority");
        for(const auto& [id,active]:p1_mandates_) {
            (void)id;
            ensure(!active.active||active.kind!=P1PoliticalMandateKind::consumption_tax||
                   active.country!=mandate.country||active.target!=mandate.target,
                   "P1 consumption tax cannot stack for the same country and good");
        }
    } else throw std::invalid_argument("P1 unknown authority mandate kind");
    ensure(p1_authority_budget(mandate.country).available>=
               mandate.authority_cost,
           "P1 insufficient unreserved national authority");
    mandate.started_day=today;
    const auto id=mandate.id;
    p1_mandates_.emplace(id,std::move(mandate));
    events_.push_back("p1-real-authority-reserved:"+id);
}
inline void IntegratedWorld::p1_deactivate_mandate(const std::string& id) {
    require_stage({9});
    auto& m=p1_mandates_.at(id);
    ensure(m.active,"P1 cannot release an inactive mandate twice");
    m.active=false;
    events_.push_back("p1-authority-capacity-released:"+id);
}
inline void IntegratedWorld::p1_register_lobby(
        P1Lobby lobby,std::int64_t today) {
    require_stage({9});
    ensure(!lobby.id.empty()&&!p1_lobbies_.contains(lobby.id)&&
           lobby.active&&today>=0&&
           governments_.contains(lobby.source_country)&&
           governments_.contains(lobby.target_country)&&
           lobby.source_country!=lobby.target_country&&
           p3_groups_.contains({lobby.source_country,lobby.interest_group})&&
           !lobby.issue_domain.empty()&&!lobby.desired_choice.empty(),
           "P1 foreign lobby needs two real governments and backing IG");
    lobby.created_day=today;
    p1_lobbies_.emplace(lobby.id,std::move(lobby));
}
inline void IntegratedWorld::p1_resolve_political_event(
        const std::string& event_id,P1PoliticalEventDecision decision,
        std::int64_t today) {
    require_stage({9});
    auto& event=p1_political_events_.at(event_id);
    ensure(!event.resolved&&today>=event.day&&
           static_cast<unsigned>(decision)<=
               static_cast<unsigned>(P1PoliticalEventDecision::suppress),
           "P1 political choice must be timely and not repeated");
    if(event.kind==P1PoliticalEventKind::enactment_debate) {
        ensure(decision==P1PoliticalEventDecision::acknowledge||
               decision==P1PoliticalEventDecision::negotiate,
               "P1 debate may only be observed or lawfully negotiated");
        ensure(p2_enactments_.contains(event.source)&&
               p2_bills_.contains(event.source)&&
               p2_bills_.at(event.source).country==event.country,
               "P1 debate must reference a real national enactment");
        if(decision==P1PoliticalEventDecision::negotiate&&
           p2_bills_.at(event.source).status==P2BillStatus::submitted) {
            p2_auto_negotiate_pending(today);
            // Only an actually accepted P3 group demand can improve the
            // procedural chances of the bill; no invented support points.
            if(const auto it=p2_negotiated_.find(event.source);
               it!=p2_negotiated_.end()&&!it->second.empty()) {
                if(has_cabinet(event.country))change_trait(executive_head(event.country),"negotiator",true);
                auto& process=p2_enactments_.at(event.source);
                process.success_bonus_ppm=std::min(500'000,
                                        process.success_bonus_ppm+25'000);
            }
        }
    } else if(event.kind==P1PoliticalEventKind::crisis_warning) {
        ensure(p5_crises_.contains(event.source)&&
               p5_crises_.at(event.source).country==event.country,
               "P1 political crisis event lacks a real movement");
        if(decision==P1PoliticalEventDecision::bolster||
           decision==P1PoliticalEventDecision::suppress) {
            const auto& crisis=p5_crises_.at(event.source);
            const auto& m=p3_movements_.at(crisis.movement);
            ensure(m.active&&
                   crisis.stage!=P5CrisisStage::settled,
                   "P1 may not issue a movement mandate for resolved crisis");
            P1PoliticalMandate mandate;
            mandate.id="P1:event:mandate:"+event_id;
            mandate.country=event.country;
            mandate.target=crisis.movement;
            mandate.kind=decision==P1PoliticalEventDecision::bolster?
                P1PoliticalMandateKind::bolster_movement:
                P1PoliticalMandateKind::suppress_movement;
            mandate.authority_cost=200;
            p1_activate_mandate(std::move(mandate),today);
        } else ensure(decision==P1PoliticalEventDecision::acknowledge,
                      "P1 warning requires lawful movement response");
    } else {
        // A legal-dispute event never creates a court verdict or money.
        ensure(decision==P1PoliticalEventDecision::acknowledge,
               "P1 event lacks an executable monetary or legal order");
    }
    event.resolved=true;
    events_.push_back("p1-resolved-lawful-political-event:"+event_id);
}
inline bool IntegratedWorld::p1_has_policy_work()const {
    for(const auto& [id,m]:p1_mandates_)if(m.active)return true;
    for(const auto& [id,l]:p1_lobbies_)if(l.active)return true;
    return false;
}
inline void IntegratedWorld::p1_advance_political_policies(std::int64_t today) {
    require_stage({9});
    for(auto& [id,m]:p1_mandates_) {
        if(!m.active)continue;
        if(m.kind==P1PoliticalMandateKind::consumption_tax) {
            if(!p1_consumption_tax_authority_cost(m.country,m.target)) {
                m.active=false;
                events_.push_back("p1-consumption-tax-right-expired:"+id);
            }
            continue;
        }
        if(m.kind==P1PoliticalMandateKind::regional_decree) {
            if(!sovereignty_.contains(m.target)||
               sovereignty_.at(m.target)!=m.country) {
                m.active=false;
                events_.push_back("p1-regional-decree-right-expired:"+id);
            }
            continue;
        }
        const auto it=p3_movements_.find(m.target);
        if(it==p3_movements_.end()||!it->second.active) {
            m.active=false;
            events_.push_back("p1-political-movement-directive-expired:"+id);
            continue;
        }
        const auto& movement=it->second;
        const auto suppression=m.kind==P1PoliticalMandateKind::suppress_movement?
            institutional_effect_ppm(m.country,P1InstitutionKind::interior,
                                     "country_suppression_attraction_factor"):0;
        const int direction=m.kind==P1PoliticalMandateKind::bolster_movement?
            2'000:static_cast<int>(std::clamp<std::int64_t>(
                -2'000+suppression/500,-4'000,0));
        // Apply persuasion to actual POP political opinions, not imaginary
        // protester headcount or an Interest Group's political power stock.
        for(const auto& [key,real_members]:membership_) {
            if(real_members<=0||!people_.has_slice(key.first)||
               std::find(movement.groups.begin(),movement.groups.end(),
                   key.second)==movement.groups.end())continue;
            const auto& d=people_.demographic(
                people_.slice(key.first).key.demographic);
            if(!sovereignty_.contains(d.region)||
               sovereignty_.at(d.region)!=m.country)continue;
            auto& attitude=p3_attitudes_[key.first];
            attitude.slice=key.first;
            auto& stance=attitude.issues[movement.issue_domain];
            stance.preference_ppm=std::clamp(
                stance.preference_ppm+direction,-1'000'000,1'000'000);
            stance.importance_ppm=std::max(stance.importance_ppm,100'000);
        }
    }
    for(auto& [id,lobby]:p1_lobbies_) {
        if(!lobby.active||lobby.last_review_day>=today||today%7!=0)
            continue;
        const auto group=p3_groups_.find(
            {lobby.source_country,lobby.interest_group});
        if(group==p3_groups_.end()){lobby.active=false;continue;}
        const auto view=p3_group_view(
            lobby.source_country,lobby.interest_group);
        lobby.last_review_day=today;
        bool satisfied=false;
        for(const auto& [slot,law_id]:p2_active_base_) {
            (void)slot;
            const auto& law=p2_laws_.at(law_id);
            if(law.country==lobby.target_country&&
               law.domain==lobby.issue_domain&&
               law.base_choice==lobby.desired_choice)satisfied=true;
        }
        lobby.satisfaction_ppm=satisfied?1'000'000:0;
        lobby.pressure_ppm=satisfied?0:
            std::clamp(view.clout_ppm/2,0,500'000);
        // A lobby tracks domestic pressure. Any treaty/relationship action
        // must be emitted by the Phase H diplomacy owner, not this ledger.
    }
    // Generate at most one persistent informational event per real source/day.
    for(const auto& [id,entry]:p2_enactments_) {
        if(entry.last_review_day!=today||entry.ready)continue;
        const auto event_id="P1:event:law:"+id+":"+std::to_string(today);
        if(!p1_political_events_.contains(event_id))
            p1_political_events_.emplace(event_id,P1PoliticalEvent{
                event_id,entry.country,id,
                P1PoliticalEventKind::enactment_debate,today,false});
    }
    for(const auto& [id,crisis]:p5_crises_) {
        if(crisis.stage!=P5CrisisStage::warning||crisis.last_checked_day!=today)
            continue;
        const auto event_id="P1:event:crisis:"+id;
        if(!p1_political_events_.contains(event_id))
            p1_political_events_.emplace(event_id,P1PoliticalEvent{
                event_id,crisis.country,id,
                P1PoliticalEventKind::crisis_warning,today,false});
    }
    // One national event for material real wage-right disputes, not
    // a fabricated docket of trials or judicial budgets.
    p1_observe_legal_disputes(today);
}
} // namespace vic25::phasec
