#pragma once
// C-P2 implementation: current legal rules are derived from one active base
// per (sovereign, domain, jurisdiction), plus nonconflicting amendments.
// No independent demographic, financial, seat or institution state.
namespace vic25::phasec {

inline bool IntegratedWorld::p2_valid_clause(const P2Clause& c) {
    if(c.id.empty()||c.target.empty()||
       static_cast<unsigned>(c.kind)>
           static_cast<unsigned>(P2ClauseKind::constitutional_party_initiative))
        return false;
    switch(c.kind) {
      case P2ClauseKind::constitutional_veto_rule:
        return c.value>=0&&c.value<=2;
      case P2ClauseKind::constitutional_override_ppm:
        return c.value>=500'000&&c.value<=1'000'000;
      case P2ClauseKind::constitutional_assent_days:
        return c.value>=1&&c.value<=365;
      case P2ClauseKind::constitutional_party_initiative:
        return c.value==0||c.value==1;
      case P2ClauseKind::term_months:
        return c.value>=1&&c.value<=240;
      case P2ClauseKind::max_consecutive_terms:
      case P2ClauseKind::max_lifetime_terms:
        return c.value>=0&&c.value<=20;
      case P2ClauseKind::term_cycle_mode:
      case P2ClauseKind::dissolution_authorized:
      case P2ClauseKind::public_healthcare_right:
      case P2ClauseKind::conscription_authorized:
      case P2ClauseKind::female_suffrage_allowed:
      case P2ClauseKind::political_association_allowed:
      case P2ClauseKind::peaceful_strike_allowed:
        return c.value==0||c.value==1;
      case P2ClauseKind::public_institution_level:
        return c.value>=0&&c.value<=5;
      case P2ClauseKind::minimum_monthly_contract_wage:
        return c.value>=0&&c.value<=1'000'000'000;
      case P2ClauseKind::dissolution_max_delay_days:
        return c.value>=1&&c.value<=365;
      case P2ClauseKind::voting_age_years:
        return c.value>=0&&c.value<=120;
      case P2ClauseKind::income_tax_min_ppm:
      case P2ClauseKind::income_tax_max_ppm:
      case P2ClauseKind::maximum_import_tariff_ppm:
        return c.value>=0&&c.value<=1'000'000;
    }
    return false;
}

inline void IntegratedWorld::p2_validate_clauses(
        const std::string& country,const std::vector<P2Clause>& clauses)const {
    std::set<std::pair<std::string,P2ClauseKind>> keys;
    std::set<std::string> ids;
    for(const auto& c:clauses) {
        ensure(p2_valid_clause(c)&&ids.insert(c.id).second&&
               keys.insert({c.target,c.kind}).second,
               "P2 invalid, duplicate or untyped legal provision");
        if(c.kind==P2ClauseKind::voting_age_years||
           c.kind==P2ClauseKind::income_tax_min_ppm||
           c.kind==P2ClauseKind::income_tax_max_ppm||
           c.kind==P2ClauseKind::public_healthcare_right||
           c.kind==P2ClauseKind::conscription_authorized||
           c.kind==P2ClauseKind::minimum_monthly_contract_wage||
           c.kind==P2ClauseKind::maximum_import_tariff_ppm||
           c.kind==P2ClauseKind::female_suffrage_allowed||
           c.kind==P2ClauseKind::political_association_allowed||
           c.kind==P2ClauseKind::peaceful_strike_allowed||
           c.kind==P2ClauseKind::constitutional_veto_rule||
           c.kind==P2ClauseKind::constitutional_override_ppm||
           c.kind==P2ClauseKind::constitutional_assent_days||
           c.kind==P2ClauseKind::constitutional_party_initiative) {
            ensure(c.target==country,
                   "P2 sovereign economic, civil or military rule needs its country");
        } else if(c.kind==P2ClauseKind::public_institution_level) {
            const auto it=p1_institutions_.find(c.target);
            ensure(it!=p1_institutions_.end()&&it->second.country==country,
                   "P2 institution level must reference real P1 public service");
        } else {
            const auto it=p4_contests_.find(c.target);
            ensure(it!=p4_contests_.end()&&it->second.country==country,
                   "P2 office provision must reference actual P4 elected office");
        }
    }
}

inline void IntegratedWorld::p2_validate_base(const P2BaseLaw& law,
        bool check_active_conflicts)const {
    ensure(!law.id.empty()&&!law.country.empty()&&!law.domain.empty()&&
           !law.base_choice.empty()&&!law.legal_basis.empty()&&
           governments_.contains(law.country)&&
           p1_constitutions_.contains(law.country)&&
           static_cast<unsigned>(law.tier)<=
               static_cast<unsigned>(P2NormTier::local_ordinance),
           "P2 base law lacks legal authority or declared choice");
    if(law.tier==P2NormTier::local_ordinance) {
        ensure(!law.scope.empty()&&sovereignty_.contains(law.scope)&&
               sovereignty_.at(law.scope)==law.country,
               "P2 local ordinance requires real territorial jurisdiction");
    } else {
        ensure(law.scope.empty()||law.scope=="national",
               "P2 national law cannot impersonate regional sovereignty");
    }
    // Existing synthetic/legacy legal domains continue to work. Recognised
    // Victoria-style categories must use a real catalogue choice and the
    // central legal scope. Unknown "law_*" entries may not silently bypass
    // the catalogue's admissible law-group relation.
    if(politics::catalogue().has_group(law.domain)) {
        const auto& source=politics::catalogue();
        ensure(source.has(law.domain,law.base_choice)&&
               law.tier!=P2NormTier::local_ordinance,
               "P2 unsupported or mismatched catalogue law");
        if(check_active_conflicts) {
            // Mutual exclusion is checked *both* ways. A law enacted in a
            // country cannot depend on the order in which legal categories were
            // seeded or which disallowing_laws block declared the conflict.
            const auto proposed=politics::bare_law(law.base_choice);
            for(const auto& [slot,id]:p2_active_base_) {
                (void)slot;
                const auto& existing=p2_laws_.at(id);
                if(existing.country!=law.country||
                   politics::bare_group(existing.domain)==
                   politics::bare_group(law.domain))continue;
                const auto current=politics::bare_law(existing.base_choice);
                if(source.disallowed.at(proposed).contains(current)||
                   (source.disallowed.contains(current)&&
                    source.disallowed.at(current).contains(proposed)))
                    throw std::invalid_argument(
                        "P2_VIC3_115_MUTUALLY_EXCLUSIVE_LAWS");
            }
        }
    }
    p2_validate_clauses(law.country,law.clauses);
    if(law.domain=="judicial_system")
        ensure(law.scope.empty()||law.scope=="national",
               "P2 judicial system must be a national law");
    if(law.domain=="judicial_system")
        ensure(law.base_choice=="executive_subordinate"||
               law.base_choice=="limited_independence"||
               law.base_choice=="independent",
               "P2 judicial system has exactly three legal choices");
    for(const auto& clause:law.clauses)
        if(clause.kind==P2ClauseKind::constitutional_veto_rule||
           clause.kind==P2ClauseKind::constitutional_override_ppm||
           clause.kind==P2ClauseKind::constitutional_assent_days||
           clause.kind==P2ClauseKind::constitutional_party_initiative)
            ensure(law.tier==P2NormTier::constitution,
                   "P2 separation of powers requires constitutional rank");
    if(law.tier==P2NormTier::local_ordinance) {
        for(const auto& clause:law.clauses) {
            ensure(clause.target!=law.country,
                   "P2 local ordinance cannot legislate nationwide tax or suffrage");
            const auto it=p4_contests_.find(clause.target);
            ensure((clause.kind==P2ClauseKind::public_institution_level&&
                    p1_institutions_.contains(clause.target)&&
                    public_institutions_.at(clause.target).region==law.scope)||
                   (it!=p4_contests_.end()&&
                    (it->second.office==P4Office::local||
                     it->second.office==P4Office::local_head)&&
                    it->second.jurisdiction==law.scope),
                   "P2 local ordinance cannot change national elected offices");
        }
    }
}

inline void IntegratedWorld::p2_check_amendment(const P2Amendment& amendment)const {
    const auto it=p2_laws_.find(amendment.law_id);
    ensure(!amendment.id.empty()&&!amendment.law_id.empty()&&
           !amendment.legal_basis.empty()&&it!=p2_laws_.end()&&
           !amendment.clauses.empty(),
           "P2 amendment must belong to existing base law");
    p2_validate_clauses(it->second.country,amendment.clauses);
    // Constitutional authority changes must be applied by a complete
    // replacement law, never silently by a disconnected amendment.
    for(const auto& clause:amendment.clauses)
        ensure(clause.kind!=P2ClauseKind::constitutional_veto_rule&&
               clause.kind!=P2ClauseKind::constitutional_override_ppm&&
               clause.kind!=P2ClauseKind::constitutional_assent_days&&
               clause.kind!=P2ClauseKind::constitutional_party_initiative,
               "P2 legislative authority requires a constitutional replacement");
    // Mirrored P4 mandate fields need a base value to restore on repeal.
    for(const auto& clause:amendment.clauses) {
        if(clause.kind!=P2ClauseKind::term_months&&
           clause.kind!=P2ClauseKind::term_cycle_mode&&
           clause.kind!=P2ClauseKind::dissolution_authorized)continue;
        const bool rooted=std::any_of(it->second.clauses.begin(),
            it->second.clauses.end(),[&](const P2Clause& base){
                return base.target==clause.target&&base.kind==clause.kind;
            });
        ensure(rooted,
               "P2 office amendment requires underlying base provision");
    }
    for(const auto& other_id:p2_active_amendments_) {
        if(other_id==amendment.id)continue;
        const auto& other=p2_amendments_.at(other_id);
        if(other.law_id!=amendment.law_id)continue;
        ensure(amendment.exclusivity_group.empty()||
               amendment.exclusivity_group!=other.exclusivity_group,
               "P2 legally exclusive amendments cannot coexist");
        for(const auto& c:amendment.clauses)
            for(const auto& old:other.clauses)
                ensure(c.target!=old.target||c.kind!=old.kind,
                       "P2 duplicate substantive override across amendments");
    }
}

inline void IntegratedWorld::p2_sync_constitution(
        const P2BaseLaw& law) {
    const auto group=politics::bare_group(law.domain);
    const auto id=politics::bare_law(law.base_choice);
    if(group!="governance_principles"&&
       group!="distribution_of_power")return;
    auto proposed=p1_constitutions_.at(law.country);
    if(group=="governance_principles") {
        const std::map<std::string,P1GovernancePrinciple> table{
            {"chiefdom",P1GovernancePrinciple::chiefdom},
            {"monarchy",P1GovernancePrinciple::monarchy},
            {"theocracy",P1GovernancePrinciple::theocracy},
            {"presidential_republic",P1GovernancePrinciple::presidential_republic},
            {"parliamentary_republic",P1GovernancePrinciple::parliamentary_republic},
            {"council_republic",P1GovernancePrinciple::council_republic},
            {"colonial_administration",P1GovernancePrinciple::colonial_administration},
            {"social_monarchy",P1GovernancePrinciple::social_monarchy},
            {"corporate_state",P1GovernancePrinciple::corporate_state}
        };
        proposed.governance=table.at(id);
    } else {
        const std::map<std::string,P1PowerDistribution> table{
            {"autocracy",P1PowerDistribution::autocracy},
            {"oligarchy",P1PowerDistribution::oligarchy},
            {"landed_voting",P1PowerDistribution::landed_vote},
            {"wealth_voting",P1PowerDistribution::wealth_vote},
            {"universal_suffrage",P1PowerDistribution::universal_vote},
            {"single_party_state",P1PowerDistribution::single_party},
            {"technocracy",P1PowerDistribution::technocracy},
            {"bakufu",P1PowerDistribution::bakufu},
            {"neo_absolutism",P1PowerDistribution::neo_absolutism},
            {"organic_regulation",P1PowerDistribution::organic_regulation},
            {"elder_council",P1PowerDistribution::elder_council},
            {"census_voting",P1PowerDistribution::census_vote},
            {"labour_suffrage",P1PowerDistribution::labor_suffrage},
            {"anarchy",P1PowerDistribution::anarchy}
        };
        proposed.power=table.at(id);
    }
    proposed.legal_basis=law.legal_basis;
    ensure(valid_p1_constitution(proposed),
           "P2 constitutional law requires an existing lawful legislature");
    p1_constitutions_[law.country]=std::move(proposed);
    if(has_cabinet(law.country)) {
        auto& g=governments_.at(law.country);
        ++g.revision;
        if(!p1_authority(law.country).assembly_confidence_required) {
            p1_lost_confidence_.erase(law.country);
            p1_coalitions_.at(law.country).caretaker=false;
        }
        // Constitutional relabeling leaves valid ministers and their tenure intact.
        refresh_cabinet(law.country,false);
    }
    events_.push_back("p2-constitutional-law-effective:"+id);
}

inline IntegratedWorld::P2BaseSlot IntegratedWorld::p2_semantic_base_slot(
        const P2BaseLaw& law) {
    // Canonicalize only the meaning of a recognized national slot, not the
    // authored strings, legacy custom groups, or the serialized raw index.
    if(law.tier!=P2NormTier::local_ordinance&&
       (law.scope.empty()||law.scope=="national")&&
       politics::catalogue().has_group(law.domain))
        return {law.country,politics::bare_group(law.domain),"national"};
    return {law.country,law.domain,law.scope};
}

inline void IntegratedWorld::p2_seed_base(P2BaseLaw law) {
    ensure(stage_==-1&&commit_id_==0,"P2 law must seed before simulation");
    p2_validate_base(law);
    const auto slot=std::make_tuple(law.country,law.domain,law.scope);
    const auto semantic_slot=p2_semantic_base_slot(law);
    ensure(!p2_laws_.contains(law.id)&&
           std::none_of(p2_active_base_.begin(),p2_active_base_.end(),
               [&](const auto& entry) {
                   return p2_semantic_base_slot(p2_laws_.at(entry.second))==
                          semantic_slot;
               }),
           "P2 mutually exclusive base law already exists in this slot");
    const auto id=law.id;
    p2_laws_.emplace(id,std::move(law));
    p2_active_base_.emplace(slot,id);
    p2_sync_constitution(p2_laws_.at(id));
    p2_apply_constitutional_choice(p2_laws_.at(id));
    if(politics::bare_group(p2_laws_.at(id).domain)=="slavery"&&
       politics::bare_law(p2_laws_.at(id).base_choice)=="slavery_banned")
        p2_emancipation_due_.insert(p2_laws_.at(id).country);
    if(politics::bare_group(p2_laws_.at(id).domain)=="land_reform"&&
       politics::bare_law(p2_laws_.at(id).base_choice)!="serfdom")
        p2_emancipation_due_.insert(p2_laws_.at(id).country);
    p2_sync_country_rules(p2_laws_.at(id).country,{},-1);
}

inline void IntegratedWorld::p2_seed_amendment(P2Amendment amendment) {
    ensure(stage_==-1&&commit_id_==0&&
           !p2_amendments_.contains(amendment.id)&&
           p2_is_active_base(amendment.law_id),
           "P2 amendment seed requires an active base law");
    p2_check_amendment(amendment);
    const auto id=amendment.id, country=p2_laws_.at(amendment.law_id).country;
    p2_amendments_.emplace(id,std::move(amendment));
    p2_active_amendments_.insert(id);
    p2_sync_country_rules(country,{},-1);
}

inline bool IntegratedWorld::p2_is_active_base(const std::string& id)const {
    const auto it=p2_laws_.find(id);
    if(it==p2_laws_.end())return false;
    const auto key=std::make_tuple(it->second.country,
                                    it->second.domain,it->second.scope);
    const auto active=p2_active_base_.find(key);
    return active!=p2_active_base_.end()&&active->second==id;
}

inline bool IntegratedWorld::p2_amendment_active(const std::string& id)const {
    return p2_active_amendments_.contains(id);
}

inline std::optional<std::int64_t> IntegratedWorld::p2_rule(
        const std::string& country,const std::string& target,
        P2ClauseKind kind)const {
    std::optional<std::int64_t> value;
    int priority=1000;
    for(const auto& [slot,id]:p2_active_base_) {
        (void)slot;
        const auto& base=p2_laws_.at(id);
        if(base.country!=country)continue;
        std::optional<std::int64_t> found;
        for(const auto& clause:base.clauses)
            if(clause.target==target&&clause.kind==kind)
                found=clause.value;
        for(const auto& amendment_id:p2_active_amendments_) {
            const auto& amendment=p2_amendments_.at(amendment_id);
            if(amendment.law_id!=id)continue;
            for(const auto& clause:amendment.clauses)
                if(clause.target==target&&clause.kind==kind)
                    found=clause.value;
        }
        if(!found)continue;
        const int rank=static_cast<int>(base.tier);
        ensure(rank!=priority,
               "P2 ambiguous equal-rank active legal provisions");
        if(rank<priority) {
            priority=rank;
            value=found;
        }
    }
    if(value)return value;
    // Existing explicitly legislated clauses/amendments take precedence.
    // Otherwise the effective catalogue law supplies an operational rule.
    // A restrictive rule across distinct domains is combined rather than
    // being an ambiguous same-rank statute.
    if(target==country) {
        for(const auto& [slot,id]:p2_active_base_) {
            (void)slot;
            const auto& law=p2_laws_.at(id);
            if(law.country!=country)continue;
            const auto policy=politics::law_clause(
                law.domain,law.base_choice,kind);
            if(policy)value=value?std::min(*value,*policy):policy;
        }
        // The canonical direct migration amendment changes the national
        // import maximum, not the nominal tariff order or export maximum.
        // Explicit P2 provisions above retain their existing precedence.
        if(value&&kind==P2ClauseKind::maximum_import_tariff_ppm)
            value=std::max<std::int64_t>(0,phaseb::add_checked(*value,
                p2_active_national_enactment_points(country,
                    "amendment_migration_tariff_exemptions","state_tariff_import_add")));
    }
    return value;
}

inline std::optional<std::string> IntegratedWorld::p2_selected_law(
        const std::string& country,const std::string& group)const {
    const auto normalized=politics::bare_group(group);
    for(auto it=p2_active_base_.lower_bound(P2BaseSlot{country,{},{}});
        it!=p2_active_base_.end()&&std::get<0>(it->first)==country;++it) {
        const auto& law=p2_laws_.at(it->second);
        if(has_cabinet(country)&&(law.tier==P2NormTier::local_ordinance||
           (!law.scope.empty()&&law.scope!="national")))continue;
        if(politics::bare_group(law.domain)==normalized&&
           politics::catalogue().has(normalized,law.base_choice))
            return politics::bare_law(law.base_choice);
    }
    return std::nullopt;
}

inline std::map<std::string,politics::LawModifier>
IntegratedWorld::p2_active_modifiers(const std::string& country)const {
    ensure(governments_.contains(country),"P2 modifiers require actual country");
    using Effect=politics::LawModifier;
    using EffectSet=std::map<std::string,Effect>;
    // One source-index build, not 1,117 law-row scans for every POP/day.
    // Sourced 1.15 direct modifiers take precedence over earlier compact
    // wiki-derived values for the same specific active law/effect key.
    static const std::map<std::string,EffectSet> raw=[] {
        std::map<std::string,EffectSet> index;
        for(const auto& source:p2_catalog_115().modifiers) {
            if(source.institution||source.sponsor)continue;
            const auto id=std::string(source.source_id);
            const auto key=std::string(source.key);
            const std::int64_t value=source.boolean?
                static_cast<std::int64_t>(source.value!=0):
                static_cast<std::int64_t>(
                    source.value*1'000'000.0+
                    (source.value>=0?0.5:-0.5));
            auto [it,inserted]=index[id].emplace(
                key,Effect{value,source.boolean});
            if(!inserted) {
                ensure(it->second.boolean==source.boolean,
                    "P2 catalog source mixes boolean and numeric values");
                if(source.boolean)
                    it->second.value_ppm=std::max(it->second.value_ppm,value);
                else
                    it->second.value_ppm=phaseb::add_checked(
                        it->second.value_ppm,value);
            }
        }
        return index;
    }();
    EffectSet combined;
    const auto accumulate=[&](const EffectSet& effects) {
        for(const auto& [key,effect]:effects) {
            auto [it,inserted]=combined.emplace(key,effect);
            if(inserted)continue;
            ensure(it->second.boolean==effect.boolean,
                   "P2 mixed boolean and numeric law modifier");
            if(effect.boolean)
                it->second.value_ppm=std::max(
                    it->second.value_ppm,effect.value_ppm);
            else
                it->second.value_ppm=phaseb::add_checked(
                    it->second.value_ppm,effect.value_ppm);
        }
    };
    for(const auto& [slot,id]:p2_active_base_) {
        (void)slot;
        const auto& adopted=p2_laws_.at(id);
        if(adopted.country!=country)continue;
        EffectSet resolved;
        const auto normalized=politics::bare_law(adopted.base_choice);
        const auto old=politics::catalogue().modifiers.find(normalized);
        if(old!=politics::catalogue().modifiers.end())
            resolved=old->second;
        const auto canonical=p2_catalog_canonical_choice(normalized);
        // An older compact entry cannot stand in for a conditional service.
        if(has_cabinet(country)&&!resolved.empty())
            for(const auto& row:p2_catalog_115().modifiers)
                if(row.source_id==canonical&&row.institution)
                    resolved.erase(std::string(row.key));
        const auto source=raw.find(canonical);
        if(source!=raw.end())
            for(const auto& [key,effect]:source->second)
                resolved[key]=effect; // never sum old and new same-law effects
        accumulate(resolved);
    }
    for(const auto& amendment_id:p2_active_amendments_) {
        const auto& amendment=p2_amendments_.at(amendment_id);
        const auto& parent=p2_laws_.at(amendment.law_id);
        if(parent.country!=country)continue;
        // Sponsor-only effects require an actual P3 sponsoring group and
        // cannot be granted just because an amendment identifier exists.
        const auto source=raw.find(amendment.id);
        if(source!=raw.end())accumulate(source->second);
    }
    return combined;
}
inline std::int64_t IntegratedWorld::p2_modifier_ppm(
        const std::string& country,const std::string& effect_key)const {
    const auto effects=p2_active_modifiers(country);
    if(auto it=effects.find(effect_key);it!=effects.end())
        return it->second.value_ppm;
    return 0;
}
inline std::int64_t IntegratedWorld::p2_government_office_wage_modifier_ppm(
        const std::string& country) const {
    constexpr const char* specialists="amendment_bourgeois_specialists";
    const auto value=[](std::string_view id) {
        constexpr std::string_view key="country_government_wages_mult";
        return static_cast<std::int64_t>(std::llround(
            p2_catalog_raw_modifier(id,key)*1'000'000.0));
    };
    for(auto pos=p2_active_base_.lower_bound(P2BaseSlot{country,{},{}});
        pos!=p2_active_base_.end()&&std::get<0>(pos->first)==country;++pos) {
        const auto& law=p2_laws_.at(pos->second);
        if(law.tier==P2NormTier::local_ordinance||
           (!law.scope.empty()&&law.scope!="national")||
           politics::bare_group(law.domain)!="bureaucracy"||
           !politics::catalogue().has(law.domain,law.base_choice))continue;
        const auto choice=p2_catalog_canonical_choice(law.base_choice);
        auto ppm=value(choice);
        if(p2_active_amendments_.contains(specialists)&&p2_amendments_.at(specialists).law_id==law.id) {
            const auto* def=p2_catalog_amendment(specialists);
            if(def&&p2_catalog_amendment_applies(*def,choice))
                ppm=phaseb::add_checked(ppm,value(specialists));
        }
        return ppm;
    }
    return 0;
}
inline std::int64_t IntegratedWorld::p2_private_construction_order_modifier_ppm(
        const std::string& country)const {
    // VIC2.5 applies the actual national economic-system choice to the
    // contract's paid order ceiling, not to a pooled national capacity.
    for(const auto& [slot,id]:p2_active_base_) {
        (void)slot;
        const auto& law=p2_laws_.at(id);
        if(law.country!=country||law.tier==P2NormTier::local_ordinance||
           (!law.scope.empty()&&law.scope!="national")||
           politics::bare_group(law.domain)!="economic_system")continue;
        const auto* authored=p2_catalog_law(law.base_choice);
        if(!authored||authored->group!="economic_system")continue;
        constexpr auto key="country_private_construction_allocation_mult";
        return static_cast<std::int64_t>(std::llround(
            p2_catalog_raw_modifier(authored->id,key)*1'000'000.0));
    }
    return 0;
}
inline std::int64_t IntegratedWorld::p2_national_influence_ppm(
        const std::string& country)const {
    const auto recognized_national=[&](const P2BaseLaw& row)
            -> const P2CatalogLaw* {
        if(row.country!=country||row.tier==P2NormTier::local_ordinance||
           (!row.scope.empty()&&row.scope!="national"))return nullptr;
        const auto* law=p2_catalog_law(row.base_choice);
        return law&&law->group==politics::bare_group(row.domain)?law:nullptr;
    };
    constexpr std::string_view key="country_influence_mult";
    const auto modifier=[&](std::string_view source) {
        return static_cast<std::int64_t>(std::llround(
            p2_catalog_raw_modifier(source,key)*1'000'000.0));
    };
    std::int64_t value=0;
    std::set<std::string_view> counted;
    for(const auto& [slot,id]:p2_active_base_) {
        (void)slot;
        const auto* law=recognized_national(p2_laws_.at(id));
        if(!law)continue;
        if((law->id=="law_sakoku"||law->id=="law_slave_trade"||
            law->id=="law_legacy_slavery")&&counted.insert(law->id).second)
            value=phaseb::add_checked(value,modifier(law->id));
    }
    constexpr auto amendment_id="amendment_extraterritoriality_rights";
    if(p2_active_amendments_.contains(amendment_id)) {
        const auto& amendment=p2_amendments_.at(amendment_id);
        const auto* parent=recognized_national(p2_laws_.at(amendment.law_id));
        const auto* source=p2_catalog_amendment(amendment_id);
        if(parent&&source&&p2_is_active_base(amendment.law_id)&&
           p2_catalog_amendment_applies(*source,parent->id)&&
           (source->possible_country_tags.empty()||
            p2_catalog_list_contains(source->possible_country_tags,country)))
            value=phaseb::add_checked(value,modifier(amendment_id));
    }
    return value;
}
inline double IntegratedWorld::p2_catalog_modifier_value(
        const std::string& country,std::string_view key,
        int institution_level)const {
    ensure(institution_level>=0&&institution_level<=100,
           "P2 invalid institutional effect level");
    // Institution modifiers are a projected effect of a genuine institutional
    // level, never an extra national account or invented facility.
    if(has_cabinet(country)) {
        const auto effects=p2_active_modifiers(country);
        const auto it=effects.find(std::string(key));
        if(it!=effects.end()&&it->second.boolean)return static_cast<double>(it->second.value_ppm);
        std::int64_t ppm=it==effects.end()?0:it->second.value_ppm;
        for(const auto& p:portfolios)
            if(p.service!=P1InstitutionKind::administration)
                ppm=phaseb::add_checked(ppm,institutional_effect_ppm(country,p.service,key));
        return static_cast<double>(ppm)/1'000'000.0;
    }
    if(institution_level>0) {
        double sourced=0;
        bool found=false;
        for(const auto& [slot,id]:p2_active_base_) {
            (void)slot;
            const auto& law=p2_laws_.at(id);
            if(law.country!=country)continue;
            const auto canonical=p2_catalog_canonical_choice(
                politics::bare_law(law.base_choice));
            for(const auto& row:p2_catalog_115().modifiers)
                if(row.source_id==canonical&&row.key==key) {
                    found=true;break;
                }
            if(found)sourced+=p2_catalog_raw_modifier(
                canonical,key,institution_level);
        }
        if(found)return sourced;
    }
    const auto effects=p2_active_modifiers(country);
    const auto it=effects.find(std::string(key));
    if(it==effects.end())return 0.0;
    return it->second.boolean?
        static_cast<double>(it->second.value_ppm):
        static_cast<double>(it->second.value_ppm)/1'000'000.0;
}
inline double IntegratedWorld::p2_region_modifier_value(
        const std::string& region,std::string_view key)const {
    const auto owner=sovereignty_.find(region);
    if(owner==sovereignty_.end()||!governments_.contains(owner->second))
        return 0.0;
    const auto& country=owner->second;
    if(has_cabinet(country)&&(key=="state_education_access_add"||key=="state_mortality_mult")) {
        const auto kind=key=="state_education_access_add"?P1InstitutionKind::education:P1InstitutionKind::healthcare;
        return p2_catalog_modifier_value(country,key)+static_cast<double>(
            regional_effect_ppm(country,kind,key,region)-institutional_effect_ppm(country,kind,key))/1'000'000.0;
    }
    return p2_catalog_modifier_value(country,key);
}
inline bool IntegratedWorld::p2_catalog_group_active(
        const std::string& country,std::string_view group)const {
    return p2_selected_law(country,std::string(group)).has_value();
}
inline std::string IntegratedWorld::p2_taxation_choice(
        const std::string& country)const {
    if(const auto choice=p2_selected_law(country,"taxation"))
        return p2_catalog_canonical_choice(*choice);
    return {};
}

inline std::int32_t IntegratedWorld::p2_political_strength_ppm(
        const std::string& country,P3GroupType group,
        const std::string& sponsor_group)const {
    const auto group_id=[&]() -> const char* {
        switch(group) {
            case P3GroupType::landowners:return "ig_landowners";
            case P3GroupType::industrialists:return "ig_industrialists";
            case P3GroupType::armed_forces:return "ig_armed_forces";
            case P3GroupType::devout:return "ig_devout";
            case P3GroupType::intelligentsia:return "ig_intelligentsia";
            case P3GroupType::petite_bourgeoisie:return "ig_petty_bourgeoisie";
            case P3GroupType::rural_folk:return "ig_rural_folk";
            case P3GroupType::trade_unions:return "ig_trade_unions";
            case P3GroupType::custom:return "";
        }
        return "";
    }();
    const auto metric=*group_id?
        std::string("interest_group_")+group_id+"_pol_str_mult":std::string{};
    std::int64_t strength=1'000'000;
    for(const auto& [slot,id]:p2_active_base_) {
        (void)slot;
        const auto& law=p2_laws_.at(id);
        // The compact modifier lookup is keyed by choice ID alone. Do
        // not let a permissible custom/local choice lend that national
        // effect to a different legal domain or a regional ordinance.
        if(law.country!=country||law.tier==P2NormTier::local_ordinance||
           (!law.scope.empty()&&law.scope!="national")||
           !politics::catalogue().has(law.domain,law.base_choice))continue;
        // Prefer exact source IG multipliers if they exist. The previous
        // simplified clout bonus remains a fallback for uncoded new laws.
        if(*group_id&&has_cabinet(country)) {
            const auto source=p2_catalog_canonical_choice(law.base_choice);
            const auto& rows=p2_catalog_115().modifiers;
            if(std::any_of(rows.begin(),rows.end(),[&](const auto& r){
                return r.source_id==source&&r.key==metric&&r.institution;
            })) {
                strength=phaseb::add_checked(strength,static_cast<std::int64_t>(std::llround(
                    p2_catalog_raw_modifier(source,metric,0)*1'000'000.0)));
                continue;
            }
        }
        if(*group_id) {
            const auto original=politics::catalogue().modifier(
                law.base_choice,metric);
            if(original&&!original->boolean) {
                strength=phaseb::add_checked(strength,original->value_ppm);
                continue;
            }
        }
        strength=phaseb::add_checked(strength,
            politics::clout_bonus(law.domain,law.base_choice,group));
    }
    struct InstitutionalStrengthRow {
        const char* department;
        const char* source;
        P1InstitutionKind kind;
        P3GroupType group;
    };
    static constexpr InstitutionalStrengthRow institutional_rows[]={
        {"health_system","law_charitable_health_system",P1InstitutionKind::healthcare,P3GroupType::devout},
        {"health_system","law_private_health_insurance",P1InstitutionKind::healthcare,P3GroupType::petite_bourgeoisie},
        {"welfare","law_chiefs_distribute_aid",P1InstitutionKind::welfare,P3GroupType::landowners},
        {"welfare","law_chiefs_distribute_aid",P1InstitutionKind::welfare,P3GroupType::devout},
        {"welfare","law_chiefs_distribute_aid",P1InstitutionKind::welfare,P3GroupType::armed_forces},
        {"education_system","law_religious_schools",P1InstitutionKind::education,P3GroupType::devout},
        {"education_system","law_private_schools",P1InstitutionKind::education,P3GroupType::intelligentsia}
    };
    if(has_cabinet(country)&&*group_id) {
        for(const auto& p:portfolios)
            if(p.service!=P1InstitutionKind::administration)
                strength=phaseb::add_checked(strength,institutional_effect_ppm(
                    country,p.service,metric));
    } else for(const auto& row:institutional_rows) {
        if(row.group!=group)continue;
        const auto selected=p2_selected_law(country,row.department);
        if(!selected||p2_catalog_canonical_choice(*selected)!=row.source)continue;
        int effective_level=0;
        for(const auto& [id,link]:p1_institutions_) {
            if(link.country!=country||link.kind!=row.kind)continue;
            const auto& service=public_institutions_.at(id);
            const auto sovereign=sovereignty_.find(service.region);
            if(sovereign==sovereignty_.end()||sovereign->second!=country||
               !p1_region_incorporated(service.region).value_or(false))continue;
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
            const auto capacity=p1_institution_capacity(id);
            if(capacity.usable_slots>0)
                effective_level=std::max(effective_level,static_cast<int>(capacity.level));
        }
        if(effective_level<=0)continue;
        // Existing flat and legacy rows have their own consumer above.
        const auto incremental=p2_catalog_raw_modifier(row.source,metric,effective_level)-
                               p2_catalog_raw_modifier(row.source,metric,0);
        strength=phaseb::add_checked(strength,
            static_cast<std::int64_t>(std::llround(incremental*1'000'000.0)));
    }
    // Direct, flat named-IG rows affect the legally targeted category,
    // independent of sponsorship or office. Scope the source before reading
    // its raw value: generic law aggregation includes permissive attachments.
    struct NamedStrengthRow {const char* amendment;P3GroupType type;};
    using IG=P3GroupType;
    static constexpr NamedStrengthRow rows[]={
        {"amendment_geheime_staatskonferenz_metternich",IG::landowners},
        {"amendment_geheime_staatskonferenz_kolowrat",IG::intelligentsia},
        {"amendment_geheime_staatskonferenz_kolowrat",IG::armed_forces},
        {"amendment_geheime_staatskonferenz_kolowrat",IG::landowners},
        {"amendment_frugal_ordinance",IG::petite_bourgeoisie},
        {"amendment_corporate_state_nominating_body_tu",IG::trade_unions},
        {"amendment_corporate_state_nominating_body_id",IG::industrialists},
        {"amendment_corporate_state_nominating_body_it",IG::intelligentsia},
        {"amendment_welfare_pro_employer_bias",IG::industrialists},
        {"amendment_prussian_education",IG::armed_forces},
        {"amendment_taikunate",IG::landowners},
        {"amendment_american_fugitive_slaves_act",IG::landowners},
        {"amendment_factory_councils",IG::trade_unions}
    };
    for(const auto& row:rows) {
        if(group!=row.type||!p2_active_amendments_.contains(row.amendment))
            continue;
        const auto& amendment=p2_amendments_.at(row.amendment);
        const auto& parent=p2_laws_.at(amendment.law_id);
        if(parent.country!=country||parent.tier==P2NormTier::local_ordinance||
           (!parent.scope.empty()&&parent.scope!="national")||
           !p2_is_active_base(amendment.law_id)||
           !politics::catalogue().has(parent.domain,parent.base_choice))continue;
        const auto* source=p2_catalog_amendment(row.amendment);
        if(!source||!p2_catalog_amendment_applies(*source,parent.base_choice)||
           (!source->possible_country_tags.empty()&&
            !p2_catalog_list_contains(source->possible_country_tags,country)))continue;
        strength=phaseb::add_checked(strength,
            static_cast<std::int64_t>(std::llround(
                p2_catalog_raw_modifier(row.amendment,metric)*1'000'000.0)));
    }
    if(const auto sponsor=p2_negotiated_sponsor_effects_.find({country,sponsor_group});
       sponsor!=p2_negotiated_sponsor_effects_.end())
        strength=phaseb::add_checked(strength,sponsor->second.strength_ppm);
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(strength,250'000,2'500'000));
}

inline std::int32_t IntegratedWorld::p2_institution_factor_ppm(
        const std::string& country,P1InstitutionKind kind)const {
    if(const auto* p=service_portfolio(kind);p&&has_cabinet(country))
        return policy_active(country,*p)?1'000'000:0;
    std::int32_t factor=1'000'000;
    for(const auto& [slot,id]:p2_active_base_) {
        (void)slot;
        const auto& law=p2_laws_.at(id);
        if(law.country!=country)continue;
        factor=std::min(factor,politics::institution_factor(
            law.domain,law.base_choice,kind));
    }
    return factor;
}

inline int IntegratedWorld::p2_voting_age(const std::string& country)const {
    const auto n=p2_rule(country,country,P2ClauseKind::voting_age_years);
    return n?static_cast<int>(*n):voting_age_years_;
}

inline P2TermView IntegratedWorld::p2_term(
        const std::string& contest_id)const {
    const auto& contest=p4_contests_.at(contest_id);
    P2TermView term;
    term.contest_id=contest_id;
    term.legal_basis=contest.law_id;
    term.term_months=contest.term_months;
    term.cycle_mode=contest.term_mode;
    term.dissolution_authorized=contest.dissolution_authorized;
    const auto rule=[&](P2ClauseKind kind){
        return p2_rule(contest.country,contest_id,kind);
    };
    if(const auto n=rule(P2ClauseKind::term_months)) {
        term.has_legal_term=true;
        term.term_months=static_cast<int>(*n);
    }
    if(const auto n=rule(P2ClauseKind::term_cycle_mode)) {
        term.cycle_mode=static_cast<P4TermMode>(*n);
        term.has_legal_term=true;
    }
    if(const auto n=rule(P2ClauseKind::max_consecutive_terms))
        term.max_consecutive_terms=static_cast<int>(*n);
    if(const auto n=rule(P2ClauseKind::max_lifetime_terms))
        term.max_lifetime_terms=static_cast<int>(*n);
    if(const auto n=rule(P2ClauseKind::dissolution_authorized)) {
        term.dissolution_authorized=*n==1;
        term.has_legal_term=true;
    }
    if(const auto n=rule(P2ClauseKind::dissolution_max_delay_days))
        term.dissolution_max_delay_days=static_cast<int>(*n);
    return term;
}

inline bool IntegratedWorld::p2_candidate_eligible(
        const std::string& contest_id,const std::string& candidate)const {
    const auto& c=p4_contests_.at(contest_id);
    if(candidate.empty()||retired_candidates_.contains(candidate))return false;
    if(has_cabinet(c.country)&&p1_characters_.contains(candidate)) {
        const auto& person=p1_characters_.at(candidate);
        if(!person.active||person.politically_exiled||person.country!=c.country||
           !p1_character_available(candidate))return false;
    }
    const auto rule=p2_term(contest_id);
    int cumulative=0,consecutive=0;
    const auto personal=p4_person_terms_.find({contest_id,candidate});
    if(personal!=p4_person_terms_.end()) {
        // Named representatives, senators and local heads use the same
        // persistent real-person counter, keyed by actual office contest.
        cumulative=personal->second.total_terms;
        consecutive=personal->second.incumbent?
            personal->second.consecutive_terms:0;
    } else if(c.office==P4Office::head_of_state||
              c.office==P4Office::local_head) {
        // Legacy unnamed-head saves did not have POP-anchored nominations.
        bool stopped=false;
        for(auto it=p4_history_.rbegin();it!=p4_history_.rend();++it) {
            if(it->contest_id!=contest_id)continue;
            if(it->office_holder==candidate) {
                ++cumulative;
                if(!stopped)++consecutive;
            } else stopped=true;
        }
    }
    return (rule.max_lifetime_terms==0||cumulative<rule.max_lifetime_terms)&&
           (rule.max_consecutive_terms==0||
            consecutive<rule.max_consecutive_terms);
}

inline void IntegratedWorld::p2_sync_country_rules(
        const std::string& country,
        const std::vector<P2ElectionTransition>& transitions,
        std::int64_t today) {
    std::map<std::string,P2ElectionTransition> prescribed;
    std::set<std::string> applied;
    for(const auto& transition:transitions) {
        const auto it=p4_contests_.find(transition.contest_id);
        ensure(it!=p4_contests_.end()&&it->second.country==country&&
               !prescribed.contains(transition.contest_id)&&
               static_cast<unsigned>(transition.mode)<=
                   static_cast<unsigned>(P2TermTransition::incumbent_as_well),
               "P2 transition refers to unknown or duplicate elected office");
        if(transition.mode==P2TermTransition::incumbent_as_well)
            ensure(transition.next_poll_day>today,
                   "P2 cannot retroactively rewrite incumbent election");
        else ensure(transition.next_poll_day==-1,
                    "P2 future-only term change must preserve current poll");
        prescribed.emplace(transition.contest_id,transition);
    }
    for(auto& [id,contest]:p4_contests_) {
        if(contest.country!=country)continue;
        const auto before=p2_term(id);
        if(before.has_legal_term) {
            if(prescribed.contains(id))applied.insert(id);
            int best_rank=1000;
            std::string source_law;
            for(const auto& [slot,law_id]:p2_active_base_) {
                (void)slot;
                const auto& law=p2_laws_.at(law_id);
                if(law.country!=country)continue;
                bool supplies_office=false;
                const auto inspect=[&](const std::vector<P2Clause>& rules) {
                    for(const auto& rule:rules)
                        if(rule.target==id&&
                           (rule.kind==P2ClauseKind::term_months||
                            rule.kind==P2ClauseKind::term_cycle_mode||
                            rule.kind==P2ClauseKind::dissolution_authorized))
                            supplies_office=true;
                };
                inspect(law.clauses);
                for(const auto& amendment_id:p2_active_amendments_)
                    if(p2_amendments_.at(amendment_id).law_id==law_id)
                        inspect(p2_amendments_.at(amendment_id).clauses);
                if(supplies_office&&static_cast<int>(law.tier)<best_rank) {
                    best_rank=static_cast<int>(law.tier);
                    source_law=law_id;
                }
            }
            if(!source_law.empty())contest.law_id=source_law;
            contest.term_months=before.term_months;
            contest.term_mode=before.cycle_mode;
            contest.dissolution_authorized=before.dissolution_authorized;
            // P4 owns historical office tenure and scheduled poll dates;
            // P2 only changes a poll if the act explicitly applies to incumbents.
            if(const auto tr=prescribed.find(id);
               tr!=prescribed.end()&&
               tr->second.mode==P2TermTransition::incumbent_as_well) {
                ensure(!contest.dissolved,
                       "P2 incumbent term override conflicts with pending dissolution");
                auto day=p4_due_days_.find(contest.next_poll_day);
                if(day!=p4_due_days_.end()) {
                    day->second.erase(id);
                    if(day->second.empty())p4_due_days_.erase(day);
                }
                contest.next_poll_day=tr->second.next_poll_day;
                contest.regular_poll_day=tr->second.next_poll_day;
                p4_due_days_[contest.next_poll_day].insert(id);
            }
        }
    }
    ensure(applied.size()==prescribed.size(),
           "P2 incumbent transition must be grounded in active term law");
}

inline void IntegratedWorld::p2_submit_bill(P2Bill bill,std::int64_t today) {
    require_stage({9});
    ensure(today>=0&&!bill.id.empty()&&!bill.country.empty()&&
           (bill.proposer==executive_head(bill.country)||
            (p1_legislative_powers(bill.country).party_initiative&&
             p1_constitution(bill.country).legislature!=P1LegislatureKind::none&&
             p4_parties_.contains(bill.proposer)&&
             p4_parties_.at(bill.proposer).country==bill.country&&
             p4_parties_.at(bill.proposer).active&&
             country_elections_.contains(bill.country)&&
             country_elections_.at(bill.country).seats.contains(bill.proposer)&&
             country_elections_.at(bill.country).seats.at(bill.proposer)>0))&&
           !bill.legal_basis.empty()&&
           bill.introduced_day==-1&&bill.promulgated_day==-1&&
           bill.status==P2BillStatus::submitted&&
           (bill.effective_day==-1||bill.effective_day>today)&&
           !p2_bills_.contains(bill.id),
           "P2 unauthorized, retroactive or duplicate bill");
    ensure(static_cast<unsigned>(bill.action)<=
               static_cast<unsigned>(P2BillAction::repeal_base),
           "P2 invalid legal bill operation");
    if(has_cabinet(bill.country)) {
        const auto no_level=[&](const auto& clauses) {
            for(const auto& clause:clauses)
                if(clause.kind==P2ClauseKind::public_institution_level&&
                   p1_institutions_.contains(clause.target))
                    ensure(!service_portfolio(p1_institutions_.at(clause.target).kind),
                           "ministry service is based on real operation");
        };
        no_level(bill.proposed_base.clauses);
        no_level(bill.proposed_amendment.clauses);
    }
    std::set<std::string> affected_contests;
    for(const auto& transition:bill.transitions) {
        const auto contest=p4_contests_.find(transition.contest_id);
        ensure(contest!=p4_contests_.end()&&
               contest->second.country==bill.country&&
               affected_contests.insert(transition.contest_id).second&&
               static_cast<unsigned>(transition.mode)<=
                   static_cast<unsigned>(P2TermTransition::incumbent_as_well),
               "P2 bill has invalid or duplicate elected office transition");
        if(transition.mode==P2TermTransition::incumbent_as_well)
            ensure(transition.next_poll_day>bill.effective_day,
                   "P2 incumbent term cannot expire before law effectiveness");
        else ensure(transition.next_poll_day==-1,
                    "P2 future-only law must preserve incumbent election");
    }
    if(bill.action==P2BillAction::enact_or_replace_base) {
        p2_validate_base(bill.proposed_base);
        ensure(bill.proposed_base.country==bill.country&&
               !p2_laws_.contains(bill.proposed_base.id),
               "P2 replacement law must belong to one real sovereign");
        const auto semantic_slot=p2_semantic_base_slot(bill.proposed_base);
        for(const auto& [id,previous]:p2_bills_) {
            (void)id;
            ensure((previous.status==P2BillStatus::effective||
                     previous.status==P2BillStatus::rejected)||
                   previous.action!=P2BillAction::enact_or_replace_base||
                   p2_semantic_base_slot(previous.proposed_base)!=semantic_slot,
                   "P2 simultaneous replacement bills for one legal slot");
        }
    } else {
        const auto target=(bill.action==P2BillAction::attach_amendment)?
            bill.proposed_amendment.law_id:bill.target_id;
        ensure(!target.empty(),"P2 law amendment or repeal needs existing target");
        if(bill.action==P2BillAction::attach_amendment) {
            ensure(!p2_amendments_.contains(bill.proposed_amendment.id)&&
                   p2_is_active_base(target)&&
                   p2_laws_.at(target).country==bill.country,
                   "P2 cannot attach amendment to inactive foreign law");
            p2_check_amendment(bill.proposed_amendment);
        } else if(bill.action==P2BillAction::repeal_amendment) {
            ensure(p2_amendment_active(target)&&
                   p2_laws_.at(p2_amendments_.at(target).law_id).country==
                       bill.country,
                   "P2 may repeal only an active national amendment");
        } else {
            ensure(p2_is_active_base(target)&&
                   p2_laws_.at(target).country==bill.country,
                   "P2 cannot repeal inactive or foreign base law");
        }
    }
    bill.introduced_day=today;
    const auto id=bill.id;
    if(bill.action==P2BillAction::enact_or_replace_base)
        p2_negotiation_watch_.insert(id);
    const auto key=bill.country+":"+
        std::to_string(static_cast<int>(bill.action))+":"+
        (bill.action==P2BillAction::enact_or_replace_base?
           bill.proposed_base.domain+":"+bill.proposed_base.scope+":"+
           bill.proposed_base.base_choice:
         bill.action==P2BillAction::attach_amendment?
           bill.proposed_amendment.id:bill.target_id);
    ensure(!p2_retry_after_.contains(key)||p2_retry_after_.at(key)<=today,
           "P2 reform is under the two-year cooldown");
    const auto domain=bill.action==P2BillAction::enact_or_replace_base?
        bill.proposed_base.domain:std::string{};
    const int review_days=domain=="governance_principles"?200:
       (domain=="distribution_of_power"||domain=="economic_system"||
        domain=="slavery")?150:100;
    const auto country=bill.country;
    // Old dated fixtures already carry a legislative effective date. Retain
    // their lawful chamber vote and historical save contract; new undated
    // bills pass the three-stage political enactment process.
    const bool process=bill.effective_day==-1;
    p2_bills_.emplace(id,std::move(bill));
    if(process) {
        const auto review_day=today+p2_scaled_new_review_days(country,review_days);
        p2_enactments_.emplace(id,P2Enactment{
            id,country,key,1,0,0,0,review_day,-1,false});
        p2_review_due_[review_day].insert(id);
    }
    events_.push_back("p2-bill-introduced");
}

inline void IntegratedWorld::p2_approve_bill(
        const std::string& bill_id,
        const std::vector<std::string>& voting_parties) {
    require_stage({9});
    auto& bill=p2_bills_.at(bill_id);
    ensure(bill.status==P2BillStatus::submitted&&
           p2_enactment_ready(bill_id)&&
           (bill.proposer==executive_head(bill.country)||
            (p4_parties_.contains(bill.proposer)&&
             p4_parties_.at(bill.proposer).country==bill.country&&
             country_elections_.contains(bill.country)&&
             country_elections_.at(bill.country).seats.contains(bill.proposer)&&
             country_elections_.at(bill.country).seats.at(bill.proposer)>0)),
           "P2 rejected unauthorized legislative sponsor");
    const auto order=p1_authority(bill.country);
    const auto tier=(bill.action==P2BillAction::enact_or_replace_base)?
        bill.proposed_base.tier:
        p2_laws_.at(bill.action==P2BillAction::attach_amendment?
                bill.proposed_amendment.law_id:
                bill.action==P2BillAction::repeal_base?
                bill.target_id:p2_amendments_.at(bill.target_id).law_id).tier;
    if(order.legislature_exists) {
        ensure(!p4_parliament_dissolved(bill.country),
               "P2 dissolved parliament cannot enact constitutional laws");
        const auto& legislature=legislature_for(bill.country);
        const People votes=coalition_seats(voting_parties,legislature);
        const People quorum=(tier==P2NormTier::constitution)?
            legislature.total_seats-legislature.total_seats/3:
            governments_.at(bill.country).quorum;
        ensure(votes>=quorum&&quorum>0,
               "P2 bill lacks constitutionally required parliamentary approval");
    } else {
        ensure(order.direct_executive&&voting_parties.empty(),
               "P2 no parliament and no legal direct authority");
    }
    if(p1_constitutions_.at(bill.country).legislature==
            P1LegislatureKind::bicameral) {
        ensure(p2_upper_chambers_.contains(bill.country)&&
               country_election_months_.contains(bill.country)&&
               !p2_chamber_decisions_.contains(bill.id),
               "P2 bicameral bill requires registered elected upper house");
        p2_negotiation_watch_.erase(bill.id);
        p2_chamber_decisions_[bill.id]=P2ChamberDecision{
            bill.id,p2_upper_chambers_.at(bill.country),
            country_election_months_.at(bill.country),-1,true,false};
        events_.push_back("p2-lower-chamber-approved:"+bill.id);
    } else {
        p2_negotiation_watch_.erase(bill.id);
        bill.status=P2BillStatus::approved;
        p2_open_assent(bill.id);
        events_.push_back("p2-law-approved:"+bill.id);
    }
}

inline void IntegratedWorld::p2_promulgate_bill(
        const std::string& bill_id,const std::string& incumbent_head,
        std::int64_t today) {
    require_stage({9});
    auto& bill=p2_bills_.at(bill_id);
    ensure(bill.status==P2BillStatus::approved&&
           today>=bill.introduced_day&&
           state_head(bill.country)==incumbent_head,
           "P2 invalid approval, promulgator or effective date");
    if(p1_legislative_powers(bill.country).veto!=P1VetoRule::none) {
        const auto it=p2_assents_.find(bill_id);
        ensure(it==p2_assents_.end()||
               it->second.signed_by_head||it->second.overridden,
               "P2 presidential assent or parliamentary override required");
    }
    p2_unschedule_assent(bill_id);
    if(bill.effective_day<=today)bill.effective_day=today+1;
    bill.promulgated_day=today;
    bill.status=P2BillStatus::promulgated;
    p2_due_[bill.effective_day].insert(bill_id);
    events_.push_back("p2-bill-promulgated:"+bill_id);
}

inline bool IntegratedWorld::p2_has_due(std::int64_t day)const {
    return p2_due_.contains(day);
}

inline void IntegratedWorld::phase_time_apply_p2(std::int64_t today) {
    require_stage({0});
    const auto due=p2_due_.find(today);
    if(due==p2_due_.end())return;
    const auto bill_ids=due->second;
    for(const auto& id:bill_ids) {
        auto& bill=p2_bills_.at(id);
        ensure(bill.status==P2BillStatus::promulgated&&
               bill.effective_day==today,
               "P2 unpromulgated law cannot become effective");
        std::string law_id;
        std::string amendment_id;
        if(bill.action==P2BillAction::enact_or_replace_base) {
            const auto& next=bill.proposed_base;
            // A conflicting law can become active while a bill is queued.
            // Check again at the effective day inside the atomic transaction.
            p2_validate_base(next);
            const auto slot=std::make_tuple(next.country,next.domain,next.scope);
            const auto semantic_slot=p2_semantic_base_slot(next);
            const auto old=std::find_if(p2_active_base_.begin(),p2_active_base_.end(),
                [&](const auto& entry) {
                    return p2_semantic_base_slot(p2_laws_.at(entry.second))==
                           semantic_slot;
                });
            if(old!=p2_active_base_.end()) {
                const auto& previous=p2_laws_.at(old->second);
                for(const auto& clause:previous.clauses) {
                    if(clause.kind!=P2ClauseKind::term_months&&
                       clause.kind!=P2ClauseKind::term_cycle_mode&&
                       clause.kind!=P2ClauseKind::dissolution_authorized)continue;
                    const bool retained=std::any_of(next.clauses.begin(),
                        next.clauses.end(),[&](const P2Clause& replacement){
                            return replacement.target==clause.target&&
                                   replacement.kind==clause.kind;
                        });
                    ensure(retained,
                           "P2 replacement must specify continuing office rules");
                }
                // Prior amendments remain in the historical registry, not
                // silently attached to a different base law.
                for(auto it=p2_active_amendments_.begin();
                    it!=p2_active_amendments_.end();) {
                    if(p2_amendments_.at(*it).law_id==old->second)
                        it=p2_active_amendments_.erase(it);
                    else ++it;
                }
                p2_active_base_.erase(old); // remove the actual raw alias key
            }
            ensure(!p2_laws_.contains(next.id),
                   "P2 law version/identifier collision");
            law_id=next.id;
            p2_laws_.emplace(next.id,next);
            p2_active_base_[slot]=next.id;
            // Actual bonded POPs are emancipated at Stage10 of the
            // lawful effective day, not on the preceding enactment day.
            if(politics::bare_group(next.domain)=="slavery"&&
               politics::bare_law(next.base_choice)=="slavery_banned")
                p2_emancipation_due_.insert(next.country);
            if(politics::bare_group(next.domain)=="land_reform"&&
               politics::bare_law(next.base_choice)!="serfdom")
                p2_emancipation_due_.insert(next.country);
            if(const auto negotiated=p2_negotiated_.find(id);
               negotiated!=p2_negotiated_.end()) {
                for(const auto& accepted:negotiated->second) {
                    const auto& amendment=accepted.amendment;
                    ensure(!p2_amendments_.contains(amendment.id)&&
                           amendment.law_id==next.id,
                           "P2 negotiated provision missing its promised base");
                    p2_check_amendment(amendment);
                    p2_amendments_.emplace(amendment.id,amendment);
                    p2_active_amendments_.insert(amendment.id);
                    events_.push_back(
                        "p2-group-compromise-effective:"+accepted.demand_id);
                }
            }
        } else if(bill.action==P2BillAction::attach_amendment) {
            const auto& amendment=bill.proposed_amendment;
            ensure(p2_is_active_base(amendment.law_id)&&
                   !p2_amendments_.contains(amendment.id),
                   "P2 amendment base changed while bill awaited effectiveness");
            p2_check_amendment(amendment);
            amendment_id=amendment.id;
            law_id=amendment.law_id;
            p2_amendments_.emplace(amendment.id,amendment);
            p2_active_amendments_.insert(amendment.id);
        } else if(bill.action==P2BillAction::repeal_amendment) {
            ensure(p2_active_amendments_.contains(bill.target_id),
                   "P2 amendment already repealed");
            amendment_id=bill.target_id;
            law_id=p2_amendments_.at(bill.target_id).law_id;
            p2_active_amendments_.erase(bill.target_id);
        } else {
            ensure(p2_is_active_base(bill.target_id),
                   "P2 base law has already been replaced");
            law_id=bill.target_id;
            const auto& base=p2_laws_.at(law_id);
            ensure(!politics::catalogue().has_group(base.domain),
                   "P2 cannot repeal a 1.15 law group without replacement");
            for(const auto& clause:base.clauses)
                if(clause.kind==P2ClauseKind::term_months||
                   clause.kind==P2ClauseKind::term_cycle_mode||
                   clause.kind==P2ClauseKind::dissolution_authorized)
                    throw std::invalid_argument(
                        "P2 election mandate requires replacement law, not a vacuum");
            for(auto it=p2_active_amendments_.begin();
                it!=p2_active_amendments_.end();) {
                if(p2_amendments_.at(*it).law_id==law_id)
                    it=p2_active_amendments_.erase(it);
                else ++it;
            }
            p2_active_base_.erase(
                std::make_tuple(base.country,base.domain,base.scope));
        }
        if(bill.action==P2BillAction::enact_or_replace_base) {
            p2_sync_constitution(p2_laws_.at(law_id));
            p2_apply_constitutional_choice(p2_laws_.at(law_id));
        }
        p2_sync_country_rules(bill.country,bill.transitions,today);
        const auto lowest=p2_rule(bill.country,bill.country,
                                 P2ClauseKind::income_tax_min_ppm).value_or(0);
        const auto highest=p2_rule(bill.country,bill.country,
                                 P2ClauseKind::income_tax_max_ppm).value_or(1'000'000);
        ensure(lowest<=highest,
               "P2 incompatible legal national income-tax bounds");
        // Only a lawful order due at this opening can replace an existing
        // rate that would otherwise make the new law incompatible.
        const auto pending=pending_country_tax(bill.country);
        const bool lawful_due_order=pending&&pending->first==month()&&
                                    pending->second>=lowest&&pending->second<=highest;
        const int current=income_tax_ppm(bill.country);
        ensure(lawful_due_order||(current>=lowest&&current<=highest),
               "P2 new tax ceiling requires explicit lawful rate adjustment");
        bill.status=P2BillStatus::effective;
        p2_history_.push_back({id,bill.country,law_id,amendment_id,
                               bill.legal_basis,bill.action,today});
        events_.push_back("p2-law-effective:"+id);
    }
    p2_due_.erase(today);
    p2_rebuild_negotiated_sponsor_effects();
}

inline void IntegratedWorld::p2_rebuild_negotiated_sponsor_effects() {
    p2_negotiated_sponsor_effects_.clear();
    // Only sponsor-flagged rows of these two authored types participate.
    // A different flat modifier from the same amendment remains independent.
    static const auto sources=[] {
        std::map<std::string,P2NegotiatedSponsorEffects> index;
        for(const auto& row:p2_catalog_115().modifiers) {
            if(!row.sponsor||row.boolean||row.institution)continue;
            if(row.key=="interest_group_pol_str_mult") {
                auto& total=index[std::string(row.source_id)].strength_ppm;
                total=phaseb::add_checked(total,static_cast<std::int64_t>(
                    std::llround(row.value*1'000'000.0)));
            } else if(row.key=="interest_group_in_government_approval_add") {
                auto& total=index[std::string(row.source_id)].government_approval;
                total=phaseb::add_checked(total,static_cast<std::int64_t>(
                    std::llround(row.value)));
            }
        }
        return index;
    }();
    if(std::none_of(sources.begin(),sources.end(),[&](const auto& source) {
            return p2_active_amendments_.contains(source.first);
        }))return;
    using Owner=std::pair<std::string,std::string>;
    // Each exact legal ID is globally unique. A malformed/ambiguous record
    // disables that ID alone rather than awarding potentially wrong clout.
    std::map<std::string,Owner> verified;
    std::set<std::string> ambiguous;
    for(const auto& [id,agreements]:p2_negotiated_) {
        const auto bill=p2_bills_.find(id);
        if(bill==p2_bills_.end()||bill->second.status!=P2BillStatus::effective||
           bill->second.action!=P2BillAction::enact_or_replace_base)continue;
        for(const auto& accepted:agreements) {
            const auto& amendment_id=accepted.amendment.id;
            if(!sources.contains(amendment_id)||
               !p2_active_amendments_.contains(amendment_id))continue;
            const auto amendment=p2_amendments_.find(amendment_id);
            if(amendment==p2_amendments_.end()||
               bill->second.proposed_base.id!=amendment->second.law_id||
               !p2_is_active_base(amendment->second.law_id))continue;
            const auto& parent=p2_laws_.at(amendment->second.law_id);
            const auto* source=p2_catalog_amendment(amendment_id);
            if(parent.tier==P2NormTier::local_ordinance||!source||
               !p2_catalog_amendment_applies(*source,parent.base_choice)||
               (!source->generic_sponsor&&
                !politics::catalogue().has(parent.domain,parent.base_choice)))
                continue;
            const auto demand=p2_group_demands_.find(accepted.demand_id);
            if(accepted.bill_id!=id||
               bill->second.country!=parent.country||
               accepted.amendment.law_id!=amendment->second.law_id||
               accepted.support_population<=0||
               demand==p2_group_demands_.end()||
               demand->second.country!=parent.country||
               demand->second.interest_group!=accepted.group||
               demand->second.law_domain!=parent.domain||
               demand->second.amendment.id!=amendment_id||
               !p3_groups_.contains({parent.country,accepted.group})||
               !verified.try_emplace(amendment_id,parent.country,accepted.group).second)
                ambiguous.insert(amendment_id);
        }
    }
    for(const auto& [id,owner]:verified) {
        if(ambiguous.contains(id))continue;
        auto& total=p2_negotiated_sponsor_effects_[owner];
        const auto& bonus=sources.at(id);
        total.strength_ppm=phaseb::add_checked(
            total.strength_ppm,bonus.strength_ppm);
        total.government_approval=phaseb::add_checked(
            total.government_approval,bonus.government_approval);
    }
}

inline void IntegratedWorld::p2_rebuild_due_index() {
    p2_due_.clear();
    p2_negotiation_watch_.clear();
    for(const auto& [id,bill]:p2_bills_) {
        if(bill.status==P2BillStatus::promulgated)
            p2_due_[bill.effective_day].insert(id);
        if(bill.status==P2BillStatus::submitted&&
           bill.action==P2BillAction::enact_or_replace_base&&
           (!p2_chamber_decisions_.contains(id)||
            !p2_chamber_decisions_.at(id).lower_passed))
            p2_negotiation_watch_.insert(id);
    }
    p2_rebuild_negotiated_sponsor_effects();
}

} // namespace vic25::phasec
