#pragma once
// Included at the end of phase_c.hpp, after IntegratedWorld is complete.
// P1 integrates real C/P3/P4 entities without introducing parallel ledgers.
namespace vic25::phasec {

inline void IntegratedWorld::p1_check_coalition(const P1Coalition& coalition) const {
    const auto unique_names=[](const std::vector<std::string>& ids) {
        std::set<std::string> seen;
        for(const auto& id:ids)
            if(id.empty()||!seen.insert(id).second)return false;
        return true;
    };
    ensure(unique_names(coalition.ruling_groups)&&
           unique_names(coalition.ruling_parties),
           "P1 duplicate or unnamed coalition participant");
    for(const auto& group:coalition.ruling_groups)
        ensure(interest_groups_.contains(group),
               "P1 coalition references unknown P3 interest group");
}

inline int IntegratedWorld::p1_percent(People part,People total) {
    ensure(total>0&&part>=0&&part<=total,"P1 invalid support denominator");
    int lo=0,hi=100;
    while(lo<hi) {
        const int mid=lo+(hi-lo+1)/2;
        if(compare_nonnegative_ratios(
            static_cast<std::uint64_t>(part),
            static_cast<std::uint64_t>(total),
            static_cast<std::uint64_t>(mid),100)>=0)
            lo=mid;
        else hi=mid-1;
    }
    return lo;
}

inline void IntegratedWorld::seed_p1_constitution(
        const std::string& country,P1Constitution constitution) {
    ensure(stage_==-1&&commit_id_==0&&governments_.contains(country)&&
           !p1_constitutions_.contains(country)&&
           valid_p1_constitution(constitution),
           "P1 invalid constitutional opening state");
    const bool without_parliament=
        constitution.legislature==P1LegislatureKind::none;
    p1_constitutions_.emplace(country,std::move(constitution));
    p1_coalitions_.emplace(country,P1Coalition{});
    if(without_parliament) {
        // A legacy seed was required to carry one nominal chamber. Once
        // explicitly configured as a no-parliament state, discard phantom
        // seats/quorum; P4 cannot use them to authorize a government.
        auto& government=governments_.at(country);
        government.chamber_seats=0;
        government.quorum=0;
        ++government.revision;
    }
}

inline const P1Constitution& IntegratedWorld::p1_constitution(
        const std::string& country)const {
    return p1_constitutions_.at(country);
}

inline const P1Coalition& IntegratedWorld::p1_coalition(
        const std::string& country)const {
    return p1_coalitions_.at(country);
}

inline P1AuthorityView IntegratedWorld::p1_authority(
        const std::string& country)const {
    const auto& constitution=p1_constitution(country);
    const auto formation=p1_formation_rule(constitution);
    const bool confidence=formation!=P1FormationRule::head_appointment;
    return {formation,constitution.legislature!=P1LegislatureKind::none,
            confidence,!confidence,
            !confidence&&(constitution.power==P1PowerDistribution::autocracy||
                         constitution.legislature==P1LegislatureKind::none)};
}

inline void IntegratedWorld::seed_p1_coalition(
        const std::string& country,P1Coalition coalition) {
    ensure(stage_==-1&&commit_id_==0&&p1_constitutions_.contains(country),
           "P1 coalition requires constitutional country");
    p1_check_coalition(coalition);
    p1_coalitions_[country]=std::move(coalition);
}

inline P1LegitimacyView IntegratedWorld::p1_legitimacy(
        const std::string& country)const {
    const auto& constitution=p1_constitution(country);
    const auto& coalition=p1_coalition(country);
    P1LegitimacyView result;
    result.caretaker=coalition.caretaker;
    People affiliated=0,aligned=0;
    for(const auto& [membership,n]:membership_) {
        const auto& [slice,group]=membership;
        const auto& demo=people_.demographic(
            people_.slice(slice).key.demographic);
        const auto sovereign=sovereignty_.find(demo.region);
        if(sovereign==sovereignty_.end()||sovereign->second!=country)
            continue;
        affiliated=phaseb::add_checked(affiliated,n);
        if(std::find(coalition.ruling_groups.begin(),coalition.ruling_groups.end(),
                     group)!=coalition.ruling_groups.end())
            aligned=phaseb::add_checked(aligned,n);
    }
    if(affiliated>0) {
        result.observed_groups=true;
        result.group_support=p1_percent(aligned,affiliated);
    }
    // Once P3 national group profiles exist, government support follows
    // actual derived clout rather than counting every membership equally.
    bool has_p3_groups=false;
    std::int64_t governing_clout=0;
    for(const auto& [key,profile]:p3_groups_) {
        (void)profile;
        if(key.first!=country)continue;
        has_p3_groups=true;
        if(std::find(coalition.ruling_groups.begin(),
                     coalition.ruling_groups.end(),key.second)!=
                     coalition.ruling_groups.end())
            governing_clout+=p3_group_view(country,key.second).clout_ppm;
    }
    if(has_p3_groups&&affiliated>0) {
        result.observed_groups=true;
        result.group_support=static_cast<int>(
            std::min<std::int64_t>(100,governing_clout/10'000));
    }
    const auto election=country_elections_.find(country);
    if(election!=country_elections_.end()&&
       constitution.legislature!=P1LegislatureKind::none) {
        People seats=0;
        for(const auto& party:coalition.ruling_parties) {
            const auto it=election->second.seats.find(party);
            if(it!=election->second.seats.end())
                seats=phaseb::add_checked(seats,it->second);
        }
        result.observed_election=true;
        result.electoral_support=p1_percent(seats,election->second.total_seats);
        if(p1_authority(country).assembly_confidence_required&&
           (seats<governments_.at(country).quorum||
            p4_parliament_dissolved(country)))
            result.legal_compatibility=coalition.caretaker?50:0;
    } else if(p1_authority(country).assembly_confidence_required) {
        // Unknown legislature is not a fictional majority.
        result.legal_compatibility=50;
    }
    // Pending P3 ideology is not guessed; unknown support components carry
    // a visible neutral prior, not a separate generated political-power stock.
    result.score=(50*result.group_support+
                  30*result.electoral_support+
                  20*result.legal_compatibility)/100;
    // Political legitimacy is penalized by observable conflict between
    // coalition groups' ideological positions on actually adopted laws.
    // No invented party ideology, POP count, or political-power token.
    std::int64_t disputes=0,comparisons=0,base_points_ppm=0,incoherence_ppm=0;
    const auto national=[&](const P2BaseLaw& law) {
        return law.country==country&&law.tier!=P2NormTier::local_ordinance&&
               (law.scope.empty()||law.scope=="national")&&
               politics::catalogue().has(law.domain,law.base_choice);
    };
    const auto legitimacy_values=[](std::string_view source) {
        return std::pair{
            static_cast<std::int64_t>(std::llround(p2_catalog_raw_modifier(
                source,"country_legitimacy_base_add")*1'000'000.0)),
            static_cast<std::int64_t>(std::llround(p2_catalog_raw_modifier(
                source,"country_legitimacy_ideological_incoherence_mult")*1'000'000.0))};
    };
    const auto add_legitimacy=[&](const auto& values) {
        base_points_ppm=phaseb::add_checked(base_points_ppm,values.first);
        incoherence_ppm=phaseb::add_checked(incoherence_ppm,values.second);
    };
    for(const auto& [slot,law_id]:p2_active_base_) {
        (void)slot;
        const auto& law=p2_laws_.at(law_id);
        if(law.country!=country||
           !politics::catalogue().has(law.domain,law.base_choice))continue;
        if(national(law))
            add_legitimacy(legitimacy_values(
                p2_catalog_canonical_choice(law.base_choice)));
        for(std::size_t i=0;i<coalition.ruling_groups.size();++i) {
            const auto& left=coalition.ruling_groups[i];
            if(!p3_groups_.contains({country,left}))continue;
            const auto a=p3_law_stance(country,left,law.domain,law.base_choice);
            if(!a)continue;
            for(std::size_t j=i+1;j<coalition.ruling_groups.size();++j) {
                const auto& right=coalition.ruling_groups[j];
                if(!p3_groups_.contains({country,right}))continue;
                const auto b=p3_law_stance(country,right,law.domain,law.base_choice);
                if(!b)continue;
                if((*a>0&&*b<0)||(*a<0&&*b>0))
                    disputes+=std::abs(*a-*b);
                ++comparisons;
            }
        }
    }
    for(const auto& id:p2_active_amendments_) {
        const auto& amendment=p2_amendments_.at(id);
        const auto& parent=p2_laws_.at(amendment.law_id);
        if(!national(parent)||!p2_is_active_base(amendment.law_id))continue;
        const auto values=legitimacy_values(id);
        if(values.first==0&&values.second==0)continue;
        const auto* source=p2_catalog_amendment(id);
        if(!source||!p2_catalog_amendment_applies(*source,parent.base_choice)||
           (!source->possible_country_tags.empty()&&
            !p2_catalog_list_contains(source->possible_country_tags,country)))continue;
        add_legitimacy(values);
    }
    if(comparisons>0) {
        const auto observed=std::min<std::int64_t>(20,disputes*5/comparisons);
        const auto factor=std::max<std::int64_t>(0,
            phaseb::add_checked(1'000'000,incoherence_ppm));
        result.ideological_incompatibility=static_cast<int>(
            std::min<std::int64_t>(std::numeric_limits<int>::max(),
                                 phaseb::mul_checked(observed,factor)/1'000'000));
    }
    // Constitutional effects change the measured score, not its underlying
    // votes, support, confidence threshold or coalition membership.
    const auto legal_base=phaseb::add_checked(result.score,base_points_ppm/1'000'000);
    result.score=static_cast<int>(std::clamp<std::int64_t>(
        phaseb::add_checked(legal_base,-result.ideological_incompatibility-cabinet_penalty(country)),0,100));
    return result;
}

inline void IntegratedWorld::seed_p1_institution(
        const std::string& country,const std::string& institution_id,
        P1InstitutionKind kind,std::uint8_t level) {
    ensure(stage_==-1&&commit_id_==0&&
           p1_constitutions_.contains(country)&&
           public_institutions_.contains(institution_id)&&level<=5&&
           static_cast<unsigned>(kind)<=
               static_cast<unsigned>(P1InstitutionKind::colonies)&&
           !p1_institutions_.contains(institution_id),
           "P1 institution must reference an actual service");
    const auto& service=public_institutions_.at(institution_id);
    const auto sovereign=sovereignty_.find(service.region);
    ensure(sovereign!=sovereignty_.end()&&sovereign->second==country,
           "P1 institution crosses sovereign jurisdiction");
    if(has_cabinet(country))for(const auto& [id,existing]:p1_institutions_) {
        if(existing.country!=country)continue;
        const auto& other=public_institutions_.at(id);
        ensure(other.operator_id!=service.operator_id||other.region!=service.region,
               "cabinet services cannot count the same local staff twice");
    }
    p1_institutions_.emplace(institution_id,
        P1Institution{country,institution_id,kind,level});
}

inline std::pair<std::uint8_t,People> IntegratedWorld::p1_institution_legal_capacity(
        const std::string& institution_id)const {
    const auto& link=p1_institutions_.at(institution_id);
    const auto& service=public_institutions_.at(institution_id);
    if(const auto* p=service_portfolio(link.kind);p&&has_cabinet(link.country))
        return {0,policy_active(link.country,*p)?service.monthly_slots:0};
    const auto law_level=p2_rule(link.country,institution_id,
         P2ClauseKind::public_institution_level);
    const auto level=law_level?
        static_cast<std::uint8_t>(*law_level):link.level;
    const People slots=(service.monthly_slots/5)*level+
                       ((service.monthly_slots%5)*level)/5;
    return {level,slots};
}

inline P1InstitutionView IntegratedWorld::p1_institution_capacity(
        const std::string& institution_id)const {
    const auto& link=p1_institutions_.at(institution_id);
    const auto& service=public_institutions_.at(institution_id);
    People staff=0;
    if(link.kind!=P1InstitutionKind::education&&!has_cabinet(link.country)) {
        staff=employed_by(service.operator_id);
    } else {
        // An operator can employ workers in multiple regions. Only the
        // non-striking contracts at this sovereign school can staff its seats.
        const auto sovereign=sovereignty_.find(service.region);
        if(sovereign!=sovereignty_.end()&&sovereign->second==link.country) {
            for(const auto& [slice,job]:people_.jobs()) {
                if(job.employer!=service.operator_id||
                   people_.demographic(people_.slice(slice).key.demographic)
                       .region!=service.region)continue;
                const auto unavailable=currently_striking(slice);
                ensure(unavailable<=job.count,"strike exceeds employment");
                staff=phaseb::add_checked(staff,job.count-unavailable);
            }
        }
    }
    const auto [level,slots]=p1_institution_legal_capacity(institution_id);
    People staff_capacity=positive_product(
        staff,service.patients_per_worker);
    if(link.kind==P1InstitutionKind::administration) {
        // The Petite Bourgeoisie's Happy "Middle Managers" trait raises
        // administration productivity, not the legal facility level or
        // fictitious employees. Never exceed real paid site capacity.
        const auto bonus=std::clamp<std::int64_t>(
            p3_trait_modifier_ppm(link.country,"country_bureaucracy_mult"),
            -1'000'000,1'000'000);
        if(bonus>0)
            staff_capacity=phaseb::add_checked(staff_capacity,
                p4_scaled(staff_capacity,bonus,1'000'000));
        else if(bonus<0)
            staff_capacity=p4_scaled(staff_capacity,
                                     1'000'000+bonus,1'000'000);
    }
    const People staffed=std::min(slots,staff_capacity);
    const bool funded=p1_office_funded(link.country,service.operator_id);
    // Irregular conflict can interrupt a real paid institution's reach;
    // it neither destroys equipment nor creates fictional policing staff.
    const People staffed_and_funded=funded?staffed:0;
    const People accessible=p4_scaled(
        staffed_and_funded,
        1'000'000-p5_guerrilla_disruption_ppm(service.region),1'000'000);
    // Existing paid staff/cash remain the upper bound. A country that
    // legally has no schools, police or health institution cannot deliver
    // those public services through a scenario's old orphaned facility.
    People lawful=p4_scaled(
        accessible,p2_institution_factor_ppm(link.country,link.kind),1'000'000);
    if(link.kind==P1InstitutionKind::education) {
        // Unhappy Devout: -10% Education Access. This affects delivered
        // services only; no population, classrooms or tuition are minted.
        const auto penalty=std::clamp<std::int64_t>(
            p3_trait_modifier_ppm(link.country,"state_education_access_add"),
            -1'000'000,0);
        lawful=p4_scaled(lawful,1'000'000+penalty,1'000'000);
    }
    // Apply regional reach to the target's legal/trait-constrained output.
    const auto decree=p1_region_decree_bonus_ppm(
        link.country,service.region,P1DecreeKind::public_service_reach);
    auto improved=std::min(staffed_and_funded,
        phaseb::add_checked(lawful,p4_scaled(lawful,decree,1'000'000)));
    if(const auto* p=service_portfolio(link.kind);p&&has_cabinet(link.country)) {
        if(link.kind==P1InstitutionKind::healthcare)
            improved=std::min(improved,phaseb::add_checked(service.provided,
                stock(service.operator_id,service.region,service.good)));
    }
    return {link.country,institution_id,link.kind,level,
            staff,slots,staffed,improved,funded};
}

inline void IntegratedWorld::p1_vote_no_confidence(
        const std::string& country,const std::vector<std::string>& parties,
        std::int64_t today) {
    require_stage({9});
    ensure(today>=0&&p1_constitutions_.contains(country)&&
           p1_authority(country).assembly_confidence_required&&
           !p4_parliament_dissolved(country)&&
           country_elections_.contains(country)&&
           !p1_coalitions_.at(country).caretaker,
           "P1 only sitting parliamentary cabinets face no confidence");
    const auto& election=legislature_for(country);
    ensure(election.total_seats>0&&
           coalition_seats(parties,election)>election.total_seats/2,
           "P1 no-confidence motion lacks real absolute seat majority");
    if(has_cabinet(country))change_trait(executive_head(country),"negotiator",false);
    p1_lost_confidence_[country]=today;
    p1_coalitions_.at(country).caretaker=true;
    events_.push_back("p1-parliament-no-confidence:"+country);
}
inline bool IntegratedWorld::has_due_p1_government(std::int64_t day)const {
    return p1_pending_.contains(day);
}

inline void IntegratedWorld::schedule_p1_cabinet_daily(
        const std::string& country,const std::string& incumbent_head,
        std::string successor_prime,P1Coalition coalition,
        std::int64_t effective_day,const std::string& legal_basis) {
    require_stage({9});
    ensure(p1_constitutions_.contains(country)&&effective_day>=0&&
           !legal_basis.empty()&&!successor_prime.empty()&&
           governments_.at(country).head_of_state==incumbent_head,
           "P1 invalid cabinet formation");
    if(has_cabinet(country)) {
        ensure(separate_executive(country)?successor_prime!=incumbent_head:
                   successor_prime==incumbent_head,"incompatible executive office");
        if(successor_prime!=executive_head(country))
            ensure(cabinet_candidate(country,successor_prime),"ineligible prime minister");
        ensure(!p1_lost_confidence_.contains(country)||coalition.caretaker||
               successor_prime!=executive_head(country),"ousted premier cannot reappoint self");
    }
    // Share the exact Austrian source/parent/tag check with the staged
    // legal reviews; a generic same-ID attachment cannot block reform.
    if(p2_austrian_enactment_modifier_ppm(
           country,"country_block_government_reform_bool")!=0) {
        const auto* prime=&governments_.at(country).prime_minister;
        const auto* incumbent=&p1_coalition(country);
        // Preserve previously authorized cabinets. Continuity is measured
        // from the one that will hold office immediately before this dated
        // action, not necessarily the one in office today.
        auto prior=p1_pending_.lower_bound(effective_day);
        while(prior!=p1_pending_.begin()) {
            --prior;
            const auto found=prior->second.find(country);
            if(found==prior->second.end()||!found->second.replace_prime)continue;
            prime=&found->second.new_prime;
            incumbent=&found->second.coalition;
            break;
        }
        const auto same_members=[](const auto& offered,const auto& current) {
            return std::is_permutation(offered.begin(),offered.end(),
                                       current.begin(),current.end());
        };
        // A caretaker flag alone cannot disguise a different cabinet.
        ensure(successor_prime==*prime&&
               same_members(coalition.ruling_groups,incumbent->ruling_groups)&&
               same_members(coalition.ruling_parties,incumbent->ruling_parties),
               "P1 government reform blocked by active law");
    }
    if(const auto day=p1_pending_.find(effective_day);day!=p1_pending_.end()) {
        const auto existing=day->second.find(country);
        ensure(existing==day->second.end()||!existing->second.replace_prime,
               "P1 duplicate same-day cabinet transition");
    }
    p1_check_coalition(coalition);
    const auto authority=p1_authority(country);
    if(authority.assembly_confidence_required) {
        ensure(!p4_parliament_dissolved(country),
               "P1 cannot form a parliamentary government from dissolved seats");
        const auto election=country_elections_.find(country);
        ensure(election!=country_elections_.end()&&
               coalition_seats(coalition.ruling_parties,election->second)>=
                   governments_.at(country).quorum,
               "P1 parliamentary cabinet lacks recorded confidence");
    }
    auto& change=p1_pending_[effective_day][country];
    change.country=country;
    change.new_prime=std::move(successor_prime);
    change.coalition=std::move(coalition);
    if(change.legal_basis.empty())change.legal_basis=legal_basis;
    change.replace_prime=true;
    events_.push_back("p1-daily-cabinet-authorized:"+country);
}

inline void IntegratedWorld::schedule_p1_head_succession_daily(
        const std::string& country,const std::string& incumbent,
        std::string successor,std::int64_t effective_day,
        const std::string& legal_basis) {
    require_stage({9});
    const auto& order=p1_constitution(country);
    ensure((order.governance==P1GovernancePrinciple::monarchy||
            order.governance==P1GovernancePrinciple::chiefdom||
            order.governance==P1GovernancePrinciple::theocracy)&&
           governments_.at(country).head_of_state==incumbent&&
           !successor.empty()&&successor!=incumbent&&
           effective_day>=0&&!legal_basis.empty()&&
           !p1_pending_[effective_day].contains(country),
           "P1 head succession needs eligible state office");
    p1_pending_[effective_day].emplace(country,P1GovernmentChange{
        country,std::move(successor),"",p1_coalition(country),legal_basis,
        true,false});
    events_.push_back("p1-daily-head-succession-authorized:"+country);
}

inline void IntegratedWorld::phase_time_apply_p1_government(std::int64_t today) {
    require_stage({0});
    const auto it=p1_pending_.find(today);
    if(it==p1_pending_.end())return;
    for(const auto& [country,change]:it->second) {
        auto& government=governments_.at(country);
        if(change.replace_head)government.head_of_state=change.new_head;
        bool install=change.replace_prime;
        if(install&&has_cabinet(country)) {
            const bool eligible=change.new_prime==executive_head(country)?
                !retired_candidates_.contains(change.new_prime):
                cabinet_candidate(country,change.new_prime);
            const bool confidence=p1_authority(country).assembly_confidence_required;
            if(!eligible||(confidence&&(p4_parliament_dissolved(country)||
                (p1_lost_confidence_.contains(country)&&
                 change.new_prime==executive_head(country))))) {
                install=false;
                events_.push_back("cabinet-formation-lapsed:"+country);
                if(!change.replace_head)continue;
            }
        }
        if(install) {
            government.prime_minister=change.new_prime;
            p1_coalitions_.at(country)=change.coalition;
            if(!change.coalition.caretaker)
                p1_lost_confidence_.erase(country);
        }
        ++government.revision;
        if(has_cabinet(country))refresh_cabinet(country,install||
            (change.replace_head&&!separate_executive(country)));
        events_.push_back("p1-daily-government-effective:"+country);
    }
    p1_pending_.erase(it);
}

} // namespace vic25::phasec
