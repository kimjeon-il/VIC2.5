#pragma once
namespace vic25::phasec {

inline bool IntegratedWorld::separate_executive(const std::string& country)const {
    if(!has_cabinet(country))return true; // legacy two-office mandate
    const auto& order=p1_constitution(country);
    if(order.governance==P1GovernancePrinciple::presidential_republic)return false;
    if(p1_formation_rule(order)!=P1FormationRule::head_appointment)return true;
    if(order.governance==P1GovernancePrinciple::monarchy)
        return !p1_authority(country).direct_executive;
    return cabinets_.at(country).separate_appointee;
}
inline const std::string& IntegratedWorld::executive_head(const std::string& country)const {
    return separate_executive(country)?governments_.at(country).prime_minister:state_head(country);
}
inline bool IntegratedWorld::ministry_enabled(const std::string& country,const Portfolio& p)const {
    if(p.service==P1InstitutionKind::administration)return true;
    const auto law=p2_selected_law(country,std::string(p.domain));
    return law&&*law!=p.abolished;
}
inline bool IntegratedWorld::can_confirm_cabinet(const std::string& country,
                                                  std::int64_t today)const {
    if(!has_cabinet(country)||!p1_coalition(country).caretaker||
       !p1_authority(country).assembly_confidence_required||
       p1_lost_confidence_.contains(country)||p4_parliament_dissolved(country)||
       executive_head(country)==state_head(country)||
       retired_candidates_.contains(executive_head(country))||
       !country_elections_.contains(country))return false;
    const auto due=p1_pending_.find(today);
    if(due!=p1_pending_.end()&&due->second.contains(country))return false;
    const auto& seats=country_election(country).seats;
    People support=0;
    for(const auto& party:p1_coalition(country).ruling_parties) {
        if(!seats.contains(party))return false;
        support=phaseb::add_checked(support,seats.at(party));
    }
    return support>=government(country).quorum;
}
inline bool IntegratedWorld::cabinet_locked(const std::string& country)const {
    if(p1_authority(country).assembly_confidence_required) {
        if(!country_elections_.contains(country))return true;
        const auto& seats=country_election(country).seats;
        People backing=0;
        for(const auto& id:p1_coalition(country).ruling_parties)
            if(seats.contains(id))backing=phaseb::add_checked(backing,seats.at(id));
        if(backing<government(country).quorum)return true;
    }
    return p1_coalition(country).caretaker||
        p2_austrian_enactment_modifier_ppm(country,"country_block_government_reform_bool")!=0||
        (p1_authority(country).assembly_confidence_required&&p4_parliament_dissolved(country));
}
inline bool IntegratedWorld::cabinet_candidate(const std::string& country,
                                               const std::string& person)const {
    const auto& roster=cabinets_.at(country).candidates;
    const auto it=p1_characters_.find(person);
    if(!roster.contains(person)||it==p1_characters_.end()||!it->second.active||
       it->second.politically_exiled||it->second.country!=country||
       !p1_character_available(person)||person==state_head(country)||
       person==executive_head(country))return false;
    const auto& party=roster.at(person).party;
    return party.empty()||(p4_parties_.contains(party)&&p4_parties_.at(party).registered&&
           p4_parties_.at(party).active&&p4_parties_.at(party).country==country);
}
inline MinisterChoice IntegratedWorld::rate_candidate(const std::string& country,
        const Portfolio& p,const std::string& person)const {
    const auto& profile=cabinets_.at(country).candidates.at(person);
    const auto& character=p1_characters_.at(person);
    const auto& e=people_.economic(people_.slice(person_anchors_.at(person)).key.economic);
    const auto& education=people_.education(e.education);
    MinisterChoice v;
    v.person=person;v.group=character.interest_group;v.party=profile.party;
    if(v.party.empty()&&!v.group.empty()) {
        const auto it=p4_official_affiliations_.find({country,v.group});
        if(it!=p4_official_affiliations_.end())v.party=it->second.party;
    }
    const auto& coalition=p1_coalition(country);
    const auto member=[](const auto& list,const auto& key) {
        return !key.empty()&&std::find(list.begin(),list.end(),key)!=list.end();
    };
    v.allied=member(coalition.ruling_parties,v.party)||member(coalition.ruling_groups,v.group);
    v.skill=std::clamp((2*static_cast<int>(education.occupational_skill)+
        static_cast<int>(education.literacy))/3+(profile.specialty==p.id?20:0),0,100);
    const auto policy=p2_selected_law(country,std::string(p.domain));
    const auto preferred=character.law_preferences.find(std::string(p.domain));
    if(policy&&preferred!=character.law_preferences.end())
        v.alignment=politics::bare_law(preferred->second)==*policy?1:-1;
    // Existing staff keep the service running even when the post is vacant.
    // Specialization and direction never lift it above its physical ceiling.
    v.efficiency_ppm=std::clamp(740'000+v.skill*2'400+v.alignment*20'000,700'000,1'000'000);
    return v;
}
inline int IntegratedWorld::minister_efficiency(const std::string& country,const Portfolio& p)const {
    if(!has_cabinet(country))return 1'000'000;
    if(!ministry_enabled(country,p))return 0;
    const auto& holders=cabinets_.at(country).ministers;
    const auto it=holders.find(std::string(p.id));
    if(it==holders.end()||!cabinet_candidate(country,it->second))return 700'000;
    return rate_candidate(country,p,it->second).efficiency_ppm;
}

inline void IntegratedWorld::refresh_cabinet(const std::string& country,bool reform) {
    auto& cabinet=cabinets_.at(country);
    auto& g=governments_.at(country);
    if(!separate_executive(country)) {
        // The historical field remains an alias so pre-existing mandates
        // (tax, treaty, budget) cannot be issued by a phantom premier.
        g.prime_minister=g.head_of_state;
    } else if(g.prime_minister==g.head_of_state) {
        // A switch to a separate office does not invent a lawful successor.
        p1_coalitions_.at(country).caretaker=true;
    }
    std::erase_if(cabinet.ministers,[&](const auto& row){
        const auto* p=portfolio(row.first);
        return !p||!ministry_enabled(country,*p)||!cabinet_candidate(country,row.second);
    });
    // The initial roster represents the outgoing government until the
    // first recorded election. Voluntary orders always need confidence.
    const bool opening=stage_==-1&&commit_id_==0&&!country_elections_.contains(country)&&
        !p1_coalition(country).caretaker;
    if(!opening&&cabinet_locked(country))return;
    if(reform)cabinet.ministers.clear();
    std::set<std::string> taken;
    for(const auto& [office,id]:cabinet.ministers){(void)office;taken.insert(id);}
    // Stable order and person ID break ties. Match specialists first so a
    // general vacancy does not consume another ministry's best candidate.
    for(const bool specialists:{true,false})for(const auto& p:portfolios) {
        const std::string office(p.id);
        if(cabinet.ministers.contains(office)||!ministry_enabled(country,p))continue;
        std::string chosen;
        int best=-1;
        for(const auto& [id,profile]:cabinet.candidates) {
            if(taken.contains(id)||!cabinet_candidate(country,id)||
               (specialists&&profile.specialty!=p.id))continue;
            const auto v=rate_candidate(country,p,id);
            const auto score=v.efficiency_ppm+(v.allied?80'000:0)+
                p1_characters_.at(id).popularity_ppm/50;
            if(score>best){chosen=id;best=score;}
        }
        if(!chosen.empty()) {
            cabinet.ministers.emplace(office,chosen);
            taken.insert(chosen);
            events_.push_back("cabinet-filled:"+country+":"+office+":"+chosen);
        }
    }
}

inline void IntegratedWorld::seed_cabinet(const std::string& country,
        std::map<std::string,MinisterProfile> profiles,bool separate) {
    ensure(stage_==-1&&commit_id_==0&&p1_constitutions_.contains(country)&&
           !has_cabinet(country),"cabinet needs an opening constitution");
    std::set<std::pair<std::string,std::string>> workplaces;
    for(const auto& [id,link]:p1_institutions_) {
        if(link.country!=country)continue;
        const auto& service=public_institutions_.at(id);
        ensure(workplaces.emplace(service.operator_id,service.region).second,
               "cabinet services cannot count the same local staff twice");
    }
    for(const auto& [id,profile]:profiles) {
        ensure(p1_characters_.contains(id)&&p1_characters_.at(id).country==country&&
               p1_character_available(id)&&(profile.specialty.empty()||portfolio(profile.specialty))&&
               (profile.party.empty()||(p4_parties_.contains(profile.party)&&
                p4_parties_.at(profile.party).country==country)),"unbacked cabinet profile");
    }
    cabinets_.emplace(country,Cabinet{separate,std::move(profiles),{}});
    refresh_cabinet(country,true);
}
inline void IntegratedWorld::appoint_minister(const std::string& country,
        const std::string& executive,const std::string& office,const std::string& person,
        std::int64_t today) {
    require_stage({9});
    const auto* p=portfolio(office);
    ensure(today>=0&&has_cabinet(country)&&p&&executive_head(country)==executive&&
           ministry_enabled(country,*p)&&!cabinet_locked(country)&&
           cabinet_candidate(country,person),"ineligible appointment or caretaker cabinet");
    const auto& holders=cabinets_.at(country).ministers;
    for(const auto& [key,id]:holders) {
        (void)key;
        ensure(id!=person,"minister already in office");
    }
    const auto tomorrow=phaseb::add_checked(today,1);
    const OfficeKey key{country,office};
    auto& orders=appointments_[tomorrow];
    ensure(!orders.contains(key)&&std::none_of(orders.begin(),orders.end(),
        [&](const auto& row){return row.second.person==person;}),"duplicate minister order");
    orders.emplace(key,Appointment{executive,person,governments_.at(country).revision});
    events_.push_back("minister-nominated:"+country+":"+office+":"+person);
}
inline void IntegratedWorld::reconcile_cabinet_residents() {
    // Aggregate POP loss does not identify individuals. Only retire a named
    // candidate when its slice no longer has enough places. Keep historical
    // references intact, without retaining a living vote or fabricating a POP.
    for(const auto& [country,cabinet]:cabinets_) {
        for(const auto& [person,profile]:cabinet.candidates) {
            (void)profile;
            if(retired_candidates_.contains(person))continue;
            const auto slice=person_anchors_.at(person);
            auto& places=anchor_counts_.at(slice);
            if(people_.has_slice(slice)&&places<=people_.slice(slice).count)continue;
            ensure(places>0,"invalid resident count");
            --places;
            retired_candidates_.insert(person);
            p1_characters_.at(person).active=false;
            if(separate_executive(country)&&executive_head(country)==person)
                p1_coalitions_.at(country).caretaker=true;
            events_.push_back("cabinet-resident-ended:"+country+":"+person);
        }
    }
    retire_ineligible_ministers();
}
inline void IntegratedWorld::retire_ineligible_ministers() {
    for(auto& [country,cabinet]:cabinets_)
        std::erase_if(cabinet.ministers,[&](const auto& row) {
            if(cabinet_candidate(country,row.second))return false;
            events_.push_back("minister-vacancy:"+country+":"+row.first);
            return true;
        });
}
inline void IntegratedWorld::open_cabinets(std::int64_t today) {
    require_stage({0});
    auto due=appointments_.find(today);
    // Honour lawful pending choices before assigning the remaining pool
    // to unrelated vacancies created overnight.
    if(due!=appointments_.end())for(const auto& [key,a]:due->second) {
        const auto& [country,office]=key;
        auto& holders=cabinets_.at(country).ministers;
        if(executive_head(country)!=a.executive||governments_.at(country).revision!=a.revision||
           cabinet_locked(country)||!ministry_enabled(country,*portfolio(office))||
           !cabinet_candidate(country,a.person)||
           std::any_of(holders.begin(),holders.end(),[&](const auto& item){
               return item.second==a.person&&item.first!=office;
           })) {
            events_.push_back("minister-order-lapsed:"+country+":"+office);
            continue;
        }
        holders[office]=a.person;
        events_.push_back("minister-effective:"+country+":"+office+":"+a.person);
    }
    if(due!=appointments_.end())appointments_.erase(due);
    for(const auto& [country,cabinet]:cabinets_){
        (void)cabinet;
        refresh_cabinet(country,false);
    }
}

inline int IntegratedWorld::service_operation(const std::string& country,
        P1InstitutionKind kind,MinistryView* view)const {
    People capacity=0,served=0;
    if(kind==P1InstitutionKind::administration) {
        for(const auto& [id,office]:p1_offices_) {
            if(p1_institutions_.at(id).country!=country)continue;
            const auto& service=public_institutions_.at(id);
            const auto needed=phaseb::mul_checked(office.levels,office.workers_per_level);
            capacity=phaseb::add_checked(capacity,needed);
            if(!p1_operating_office(id,office)||!p1_office_inputs_available(id,office,0,0))continue;
            served=phaseb::add_checked(served,std::min(needed,
                employed_by(service.operator_id,service.region)));
        }
    } else {
        for(const auto& [id,link]:p1_institutions_) {
            if(link.country!=country||link.kind!=kind)continue;
            const auto& service=public_institutions_.at(id);
            const auto incorporated=p1_region_incorporated(service.region);
            if(!incorporated||*incorporated==(kind==P1InstitutionKind::colonies))continue;
            capacity=phaseb::add_checked(capacity,service.monthly_slots);
            served=phaseb::add_checked(served,p1_institution_capacity(id).usable_slots);
        }
    }
    if(view){view->capacity=capacity;view->served=served;}
    if(!capacity||!served)return 0;
    int lo=0,hi=1'000'000;
    while(lo<hi) {
        const int mid=lo+(hi-lo+1)/2;
        if(compare_nonnegative_ratios(served,capacity,mid,1'000'000)>=0)lo=mid;
        else hi=mid-1;
    }
    return lo;
}

inline MinistryView IntegratedWorld::ministry(const std::string& country,
                                             const std::string& office)const {
    const auto* p=portfolio(office);
    ensure(p&&has_cabinet(country),"unknown portfolio");
    const auto& cabinet=cabinets_.at(country);
    MinistryView v;
    v.id=office;
    v.law=p2_selected_law(country,std::string(p->domain)).value_or("");
    v.enabled=ministry_enabled(country,*p);
    if(!v.enabled)return v;
    if(const auto it=cabinet.ministers.find(office);it!=cabinet.ministers.end()&&
       cabinet_candidate(country,it->second))v.holder=it->second;
    std::set<std::string> occupied;
    for(const auto& [k,id]:cabinet.ministers){(void)k;occupied.insert(id);}
    for(const auto& [day,orders]:appointments_) {
        (void)day;
        for(const auto& [key,a]:orders) {
            if(key.first!=country)continue;
            if(key.second==office)v.pending=a.person;
            occupied.insert(a.person);
        }
    }
    v.efficiency_ppm=minister_efficiency(country,*p);
    v.operation_ppm=service_operation(country,p->service,&v);
    if(p->service==P1InstitutionKind::administration)
        v.operation_ppm=static_cast<int>(p4_scaled(v.operation_ppm,v.efficiency_ppm,1'000'000));
    for(const auto& [id,profile]:cabinet.candidates) {
        (void)profile;
        if(!occupied.contains(id)&&cabinet_candidate(country,id))
            v.choices.push_back(rate_candidate(country,*p,id));
    }
    v.can_replace=!cabinet_locked(country)&&v.pending.empty()&&!v.choices.empty();
    return v;
}

// The catalogue maximum sets a scale, never a player-controlled level.
// Subtracting the zero-service projection keeps flat law effects separate.
inline std::int64_t IntegratedWorld::institutional_effect_ppm(
        const std::string& country,P1InstitutionKind kind,std::string_view key)const {
    const auto* p=service_portfolio(kind);
    if(!p||!has_cabinet(country)||!ministry_enabled(country,*p))return 0;
    const auto law=p2_selected_law(country,std::string(p->domain));
    if(!law)return 0;
    const auto source=p2_catalog_canonical_choice(*law);
    const auto delta=p2_catalog_raw_modifier(source,std::string(key),5)-
                     p2_catalog_raw_modifier(source,std::string(key),0);
    if(!delta)return 0;
    return static_cast<std::int64_t>(std::llround(delta*service_operation(country,kind)));
}

inline void IntegratedWorld::validate_cabinets()const {
    for(const auto& id:retired_candidates_) {
        const auto& person=p1_characters_.at(id);
        ensure(!person.active&&person_anchors_.contains(id)&&has_cabinet(person.country)&&
               cabinets_.at(person.country).candidates.contains(id),"invalid retired candidate");
    }
    if(!cabinets_.empty()) {
        auto remaining=anchor_counts_;
        for(const auto& [person,slice]:person_anchors_)if(!retired_candidates_.contains(person)) {
            ensure(remaining.at(slice)>0,"unbacked living identity");
            --remaining.at(slice);
        }
        for(const auto& [slice,n]:remaining){(void)slice;ensure(n==0,"duplicate voter place");}
    }
    for(const auto& [country,cabinet]:cabinets_) {
        ensure(p1_constitutions_.contains(country)&&
               (separate_executive(country)||state_head(country)==government(country).prime_minister),
               "invalid constitutional executive");
        for(const auto& [id,profile]:cabinet.candidates)
            ensure(p1_characters_.contains(id)&&p1_characters_.at(id).country==country&&
                   (profile.specialty.empty()||portfolio(profile.specialty))&&
                   (profile.party.empty()||(p4_parties_.contains(profile.party)&&
                    p4_parties_.at(profile.party).country==country)),"invalid cabinet candidate");
        std::set<std::string> seen;
        for(const auto& [key,id]:cabinet.ministers)
            ensure(portfolio(key)&&cabinet.candidates.contains(id)&&seen.insert(id).second&&
                   id!=state_head(country)&&id!=executive_head(country),
                   "duplicate or invalid minister");
    }
    for(const auto& [day,orders]:appointments_) {
        std::set<std::string> seen;
        ensure(day>=0&&!orders.empty(),"invalid appointment date");
        for(const auto& [key,a]:orders)
            ensure(has_cabinet(key.first)&&portfolio(key.second)&&!a.executive.empty()&&
                   cabinets_.at(key.first).candidates.contains(a.person)&&
                   a.revision>0&&seen.insert(a.person).second,"invalid pending minister");
    }
}
} // namespace vic25::phasec
