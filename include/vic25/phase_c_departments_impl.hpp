#pragma once
namespace vic25::phasec {

inline bool IntegratedWorld::policy_active(const std::string& country,const Portfolio& p)const {
    if(p.service==P1InstitutionKind::administration)return true;
    const auto law=p2_selected_law(country,std::string(p.domain));
    return law&&*law!=p.abolished;
}
inline bool IntegratedWorld::permits_department(const std::string& country,const Portfolio& p)const {
    if(department(p).parent.empty())return true;
    if(p.id!="welfare")return policy_active(country,p);
    const auto law=p2_selected_law(country,"welfare");
    return law=="wage_subsidies"||law=="old_age_pension";
}
inline bool IntegratedWorld::ministry_enabled(const std::string& country,const Portfolio& p)const {
    return department(p).parent.empty()||
        (independent_.contains({country,std::string(p.id)})&&permits_department(country,p));
}
inline std::string IntegratedWorld::responsible(const std::string& country,const Portfolio& p)const {
    if(ministry_enabled(country,p))return std::string(p.id);
    if(!policy_active(country,p)||(p.id=="welfare"&&
       p2_selected_law(country,"welfare")=="chiefs_distribute_aid"))return {};
    return std::string(department(p).parent);
}
inline std::string IntegratedWorld::official(const std::string& country,const Portfolio& p)const {
    const auto& posts=cabinets_.at(country).ministers;
    const auto it=posts.find(responsible(country,p));
    return it!=posts.end()&&cabinet_candidate(country,it->second)?it->second:std::string{};
}
inline void IntegratedWorld::initialize_careers(const std::string& country) {
    for(const auto& [id,profile]:cabinets_.at(country).candidates) {
        if(retired_candidates_.contains(id))continue;
        if(const auto* post=portfolio(profile.specialty))
            careers_[id].traits.emplace(department(*post).trait);
    }
}
inline void IntegratedWorld::migrate_departments() {
    // V1 had neither public studies nor independent offices. Preserve core
    // incumbents and people; an old specialty is not evidence of tenure.
    for(auto& [country,cabinet]:cabinets_) {
        initialize_careers(country);
        std::erase_if(cabinet.ministers,[](const auto& row) {
            const auto* p=portfolio(row.first);
            return p&&!department(*p).parent.empty();
        });
    }
    for(auto& [day,orders]:appointments_) {
        (void)day;
        std::erase_if(orders,[](const auto& row) {
            const auto* p=portfolio(row.first.second);
            return p&&!department(*p).parent.empty();
        });
    }
    std::erase_if(appointments_,[](const auto& row){return row.second.empty();});
}
inline bool IntegratedWorld::has_trait(const std::string& id,std::string_view trait)const {
    const auto* c=career(id);
    return c&&c->traits.contains(std::string(trait));
}
inline void IntegratedWorld::seed_character_trait(const std::string& id,const std::string& trait) {
    ensure(stage_==-1&&commit_id_==0&&p1_characters_.contains(id)&&has_cabinet(p1_characters_.at(id).country)&&p1_character_available(id)&&
           !trait_label(trait).empty(),"trait requires a real opening character");
    careers_[id].traits.insert(trait);
}
inline void IntegratedWorld::change_trait(const std::string& id,const std::string& trait,bool gain) {
    const auto it=p1_characters_.find(id);
    if(it==p1_characters_.end()||!it->second.active||it->second.politically_exiled||!has_cabinet(it->second.country)||!p1_character_available(id))return;
    if(gain==has_trait(id,trait))return;
    if(gain)careers_[id].traits.insert(trait);
    else careers_.at(id).traits.erase(trait);
    events_.push_back(std::string(gain?"trait-gained:":"trait-lost:")+id+":"+trait);
}
inline void IntegratedWorld::seed_department(const std::string& country,const std::string& id) {
    const auto* p=portfolio(id);
    ensure(stage_==-1&&commit_id_==0&&has_cabinet(country)&&p&&!department(*p).parent.empty()&&
           permits_department(country,*p)&&usable_studies_.contains({country,id})&&
           !independent_.contains({country,id}),"invalid opening ministry");
    independent_.emplace(country,id);
    refresh_cabinet(country,false);
}
inline void IntegratedWorld::order_department(const std::string& country,const std::string& actor,
        const std::string& id,bool establish,std::int64_t today) {
    require_stage({9});
    const auto* p=portfolio(id);
    const OfficeKey key{country,id};
    const auto tomorrow=phaseb::add_checked(today,1);
    ensure(today>=0&&has_cabinet(country)&&p&&!department(*p).parent.empty()&&
           actor==executive_head(country)&&!cabinet_locked(country)&&
           (establish?(!independent_.contains(key)&&permits_department(country,*p)&&
                       usable_studies_.contains(key)):independent_.contains(key))&&
           !(appointments_.contains(tomorrow)&&appointments_.at(tomorrow).contains(key))&&
           !(department_orders_.contains(tomorrow)&&department_orders_.at(tomorrow).contains(key)),
           "department order lacks authority, enacted statute or usable study");
    department_orders_[tomorrow].emplace(key,DepartmentOrder{actor,government(country).revision,establish});
    events_.push_back("department-ordered:"+country+":"+id+(establish?":form":":merge"));
}
inline void IntegratedWorld::advance_careers(std::int64_t today) {
    require_stage({9});
    if(cabinets_.empty()||today<=last_career_day_)return;
    last_career_day_=today;
    for(const auto& [country,cabinet]:cabinets_) {
        for(const auto& [office,id]:cabinet.ministers) {
            if(!cabinet_candidate(country,id))continue;
            auto& days=careers_[id].days[office];
            days=phaseb::add_checked(days,1);
            if(days==365)change_trait(id,std::string(department(*portfolio(office)).trait),true);
            if(days==1095)change_trait(id,"administrator",true);
        }
        // AI may split one active, staffed policy at a time. The same Stage 9
        // mandate, next-day review, and personnel limits apply to both sides.
        if(p1_is_player_country(country)||cabinet_locked(country)||today%30!=0)continue;
        for(const auto& p:portfolios) {
            const OfficeKey key{country,std::string(p.id)};
            if(independent_.contains(key)&&!service_targets(country,p.service)&&
               !(appointments_.contains(today+1)&&appointments_.at(today+1).contains(key))&&
               !(department_orders_.contains(today+1)&&department_orders_.at(today+1).contains(key))) {
                order_department(country,executive_head(country),key.second,false,today);
                break;
            }
            if(department(p).parent.empty()||!permits_department(country,p)||
               !usable_studies_.contains(key)||independent_.contains(key)||
               (department_orders_.contains(today+1)&&department_orders_.at(today+1).contains(key))||
               !service_targets(country,p.service))continue;
            const auto& rule=department(p);
            bool specialist=false;
            for(const auto& [id,profile]:cabinet.candidates) {
                (void)profile;
                if(!has_trait(id,rule.trait)||!cabinet_candidate(country,id)||
                   std::any_of(cabinet.ministers.begin(),cabinet.ministers.end(),
                               [&](const auto& m){return m.second==id;}))continue;
                if(cabinet_penalty(country,key.second,id)<=cabinet_penalty(country))specialist=true;
            }
            if(specialist) {
                order_department(country,executive_head(country),key.second,true,today);
                break;
            }
        }
    }
}
inline int IntegratedWorld::cabinet_penalty(const std::string& country,
        const std::string& office,const std::string& person)const {
    if(!has_cabinet(country))return 0;
    const auto& coalition=p1_coalition(country);
    std::set<std::string> parties;
    std::map<std::string,std::set<std::string>> positions;
    int known=0;
    const auto include=[&](const std::string& post,const std::string& id) {
        if(!cabinet_candidate(country,id))return;
        const auto& character=p1_characters_.at(id);
        const auto party=rate_candidate(country,*portfolio(post),id).party;
        if(!party.empty()){parties.insert(party);++known;}
        for(const auto& [domain,preference]:character.law_preferences)
            if(p2_selected_law(country,domain))positions[domain].insert(politics::bare_law(preference));
    };
    for(const auto& [post,id]:cabinets_.at(country).ministers)if(post!=office)include(post,id);
    if(!person.empty())include(office,person);
    int represented=0,conflicts=0;
    for(const auto& party:coalition.ruling_parties)if(parties.contains(party))++represented;
    for(const auto& [domain,values]:positions) {
        (void)domain;
        if(values.size()>1)++conflicts;
    }
    if(conflicts&&has_trait(executive_head(country),"negotiator"))--conflicts;
    const int available=std::min(known,static_cast<int>(coalition.ruling_parties.size()));
    return std::min(5,available-represented)+std::min(5,conflicts);
}
inline int IntegratedWorld::office_bonus(const std::string& country,const Portfolio& p)const {
    const auto* effect=portfolio_impact(p,{});
    return effect&&has_trait(official(country,p),department(p).trait)?std::abs(effect->delta_ppm):0;
}
inline int IntegratedWorld::administrative_adjustment(const std::string& country,
        const Portfolio& p)const {
    const auto id=official(country,p);
    return (has_trait(id,"corrupt")?corruption_delta:0)+
           (has_trait(id,"administrator")?administrator_delta:0);
}
} // namespace vic25::phasec
